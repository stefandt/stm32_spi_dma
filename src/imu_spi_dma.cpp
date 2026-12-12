#include "imu_spi_dma.hpp"
#include "stm32f4xx.h"

// =============================================================================
//  Короткий словник для новачка
// =============================================================================
//
//  Регістр периферії  — комірка пам'яті за фіксованою адресою (наприклад
//                       SPI1->CR1). Запис у неї керує апаратним блоком,
//                       читання повертає його стан. У CMSIS регістри описані
//                       як поля структур: SPI1->CR1, DMA2_Stream0->NDTR тощо.
//  Біт-маска          — константа з одиничним бітом, наприклад SPI_CR1_SPE.
//                       "reg |= MASK" вмикає біт, "reg &= ~MASK" вимикає.
//  DMA stream (потік) — один канал переносу даних у контролері DMA. На
//                       STM32F4 у DMA2 вісім потоків (Stream0..7), кожен
//                       можна під'єднати до одного з восьми "каналів"
//                       (CHSEL) — джерел запитів. Для SPI1 у RM0090:
//                       SPI1_RX = DMA2 Stream0 Channel3,
//                       SPI1_TX = DMA2 Stream3 Channel3.
//  LISR / LIFCR       — регістри прапорців DMA для потоків 0..3
//                       ("Low Interrupt Status/Flag Clear"). Для потоків 4..7
//                       є HISR/HIFCR. Прапорець читається з LISR, а скидається
//                       ЗАПИСОМ одиниці у той самий біт LIFCR (write-1-to-clear).
//  TCIF / TEIF        — Transfer Complete / Transfer Error Interrupt Flag.
//  ISR                — Interrupt Service Routine, обробник переривання.
//  NVIC               — контролер переривань ядра Cortex-M: тут вмикаємо
//                       конкретні IRQ і задаємо їм пріоритети.
// =============================================================================

namespace imu {

namespace {
// Анонімний простір імен = "видимо тільки в цьому .cpp" (аналог static).
//
// Чому тут "сирі" числа, а не макроси CMSIS? У third_party/ лежить
// мінімальний CMSIS, який не містить DMA_SxCR_TEIE і DMA_LIFCR_CHTIFx.
// Значення звірені з RM0090 (розділ DMA): за повного STM32CubeF4 їх можна
// замінити на штатні макроси.

// Прапорці помилки передачі (Transfer Error) для Stream0 і Stream3.
// У LISR біти TEIF0 (3) і TEIF3 (25) стоять на тих самих позиціях, що
// CTEIF0 / CTEIF3 у LIFCR, тому одну маску можна використовувати і для
// перевірки статусу, і для скидання.
constexpr uint32_t kDmaErrorFlags = DMA_LIFCR_CTEIF0 | DMA_LIFCR_CTEIF3;

// Біт TEIE (Transfer Error Interrupt Enable) у регістрі DMA_SxCR.
// ВИПРАВЛЕННЯ (ревю, п. 1.1): раніше був увімкнений лише TCIE. Якщо DMA
// натрапляв на помилку, апаратура сама скидала EN, TC ніколи не приходив,
// переривання не спрацьовувало, і busy_ залишався true назавжди.
constexpr uint32_t kTransferErrorInterruptEnable = 1UL << 2;

// Прапорці "половина передачі" (Half Transfer) для Stream0 (біт 4) і
// Stream3 (біт 26). Ми їх не використовуємо, але скидаємо разом з рештою,
// щоб перед кожним burst регістр статусу був чистим.
constexpr uint32_t kClearHalfTransferFlags = (1UL << 4) | (1UL << 26);

// Усі прапорці обох потоків разом: TC, HT, TE, DME (direct mode error),
// FE (FIFO error). Один запис у LIFCR очищає їх усі.
constexpr uint32_t kClearDmaFlags =
    kDmaErrorFlags | kClearHalfTransferFlags |
    DMA_LIFCR_CTCIF0 | DMA_LIFCR_CDMEIF0 | DMA_LIFCR_CFEIF0 |
    DMA_LIFCR_CTCIF3 | DMA_LIFCR_CDMEIF3 | DMA_LIFCR_CFEIF3;
}

Spi1DmaDriver& Spi1DmaDriver::instance() noexcept {
    // Функціональна статична змінна: створюється один раз при першому
    // виклику. Проєкт збирається з -fno-threadsafe-statics, тому компілятор
    // не генерує блокувань навколо ініціалізації — а блокування у ISR
    // були б неприпустимі (ревю, п. 1.4).
    static Spi1DmaDriver inst;
    return inst;
}

void Spi1DmaDriver::csLow() noexcept {
    // BSRR (Bit Set/Reset Register): запис 1 у біт N встановлює пін N,
    // запис 1 у біт N+16 скидає пін N. Перевага перед ODR: операція
    // атомарна, не потрібно "читати-змінювати-писати", і її не може
    // зіпсувати переривання, яке керує іншим піном того ж порту.
    GPIOA->BSRR = (1UL << (4U + 16U)); // Скинути PA4 -> CS активний (низький)
}

void Spi1DmaDriver::csHigh() noexcept {
    GPIOA->BSRR = (1UL << 4U);         // Встановити PA4 -> CS неактивний
}

void Spi1DmaDriver::disableStreamsAndWait() noexcept {
    // ВИПРАВЛЕННЯ (ревю, п. 1.3). Було: окрема функція на один потік, яку
    // викликали двічі — спершу повністю чекали Stream0 (RX), потім тільки
    // починали гасити Stream3 (TX). Проблеми:
    //   1) час очікування складався, а не перекривався;
    //   2) порядок RX -> TX неправильний для аварійної зупинки посеред
    //      передачі: TX ще дошле байт, а приймати його вже нікому — SPI
    //      виставить прапорець переповнення OVR.
    // Тепер скидаємо EN на обох потоках одразу (TX першим, щоб перестати
    // "годувати" SPI), а потім чекаємо обидва в одному циклі.
    DMA2_Stream3->CR &= ~DMA_SxCR_EN;
    DMA2_Stream0->CR &= ~DMA_SxCR_EN;

    // Скидання EN — не миттєве: DMA спершу завершує поточну транзакцію на
    // шині й лише потім апаратно очищає біт. Поки EN == 1, змінювати NDTR,
    // M0AR, CR заборонено (RM0090), тому чекаємо. У звичайному потоці подій
    // обидва потоки вже вимкнені (після Transfer Complete DMA сам скидає EN),
    // і цикл завершується на першій же ітерації.
    while (((DMA2_Stream3->CR & DMA_SxCR_EN) != 0U) ||
           ((DMA2_Stream0->CR & DMA_SxCR_EN) != 0U)) {
    }
}

void Spi1DmaDriver::init(uint8_t first_reg_addr) noexcept {
    // Готуємо буфери. TX-буфер містить лише адресу регістра з бітом
    // читання (0x80); решта байтів — нулі, вони потрібні тільки для того,
    // щоб SPI (майстер) генерував тактові імпульси, під які датчик
    // віддає дані по лінії MISO.
    tx_buf_.fill(0x00U);
    rx_buf_.fill(0x00U);
    tx_buf_[0] = static_cast<uint8_t>(first_reg_addr | 0x80U);

    // 1. Тактування периферії. На STM32 кожен блок за замовчуванням
    //    вимкнений, доки не ввімкнути його тактовий сигнал у RCC.
    //    GPIOA і DMA2 сидять на шині AHB1, SPI1 і SYSCFG — на APB2.
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_DMA2EN;
    RCC->APB2ENR |= RCC_APB2ENR_SPI1EN | RCC_APB2ENR_SYSCFGEN;
    // Бар'єр: гарантує, що запис у RCC "доїхав" до шини, перш ніж ми
    // почнемо звертатися до регістрів щойно ввімкненої периферії.
    __DSB();

    // 2. GPIOA. MODER має по 2 біти на пін: 00 вхід, 01 вихід,
    //    10 альтернативна функція (AF), 11 аналог.
    //    PA0 -> вхід (DRDY від датчика)
    //    PA4 -> вихід push-pull (програмний CS)
    //    PA5 -> AF5 SPI1_SCK, PA6 -> AF5 SPI1_MISO, PA7 -> AF5 SPI1_MOSI
    //    Спочатку обнуляємо потрібні пари бітів, потім виставляємо значення.
    GPIOA->MODER &= ~((3UL << 0U) | (3UL << 8U) | (3UL << 10U) | (3UL << 12U) | (3UL << 14U));
    GPIOA->MODER |=  ((1UL << 8U) | (2UL << 10U) | (2UL << 12U) | (2UL << 14U));
    // OSPEEDR = 11 "very high speed": короткі фронти для тактової лінії SPI.
    GPIOA->OSPEEDR |= ((3UL << 8U) | (3UL << 10U) | (3UL << 12U) | (3UL << 14U));

    // AFR[0] описує альтернативні функції пінів 0..7, по 4 біти на пін.
    // Для PA5..PA7 це біти 20..31. Номер AF5 = SPI1 (див. datasheet, таблиця
    // "Alternate function mapping").
    GPIOA->AFR[0] &= ~((0xFUL << 20U) | (0xFUL << 24U) | (0xFUL << 28U));
    GPIOA->AFR[0] |=  ((5UL << 20U) | (5UL << 24U) | (5UL << 28U));

    // CS має бути неактивним (високим) ДО ввімкнення SPI, інакше датчик
    // побачить "початок транзакції" з випадковим сміттям на лінії.
    csHigh();

    // 3. SPI1: майстер, режим 3 (CPOL=1: лінія SCK у спокої висока,
    //    CPHA=1: дані фіксуються по другому фронту), програмний NSS
    //    (SSM + SSI, інакше апаратура вирішить, що ми раб і є інший майстер),
    //    дільник BR = 001 -> fPCLK2 / 4.
    //    Увага (ревю, п. 1.5): при PCLK2 = 84 МГц це 21 МГц, що вище
    //    межі 20 МГц для MPU-6000/6500/9250. Без налаштування PLL ядро
    //    працює від HSI 16 МГц, і SPI отримує 4 МГц — у межах норми.
    SPI1->CR1 = 0U;
    SPI1->CR2 = 0U;
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_CPOL | SPI_CR1_CPHA |
                SPI_CR1_SSM  | SPI_CR1_SSI  | (1UL << SPI_CR1_BR_Pos);
    // RXDMAEN / TXDMAEN: SPI сам надсилатиме запити до DMA, коли
    // регістр DR готовий віддати (RXNE) або прийняти (TXE) байт.
    SPI1->CR2 = SPI_CR2_RXDMAEN | SPI_CR2_TXDMAEN;
    // SPE вмикаємо останнім, коли всі параметри вже налаштовані.
    SPI1->CR1 |= SPI_CR1_SPE;

    // 4. DMA2 Stream0 (Channel3 -> SPI1_RX) і Stream3 (Channel3 -> SPI1_TX).
    //    Будь-яке налаштування потоку дозволене лише при EN == 0.
    disableStreamsAndWait();
    DMA2->LIFCR = kClearDmaFlags; // почати з чистих прапорців

    // PAR  — адреса периферійного регістра (SPI1->DR, звідки/куди йдуть байти)
    // M0AR — адреса буфера в пам'яті
    // CR   — CHSEL: канал 3; PL: пріоритет потоку (RX вищий, бо втратити
    //        прийнятий байт гірше, ніж трохи затримати відправку);
    //        MINC: після кожного байта збільшувати адресу в пам'яті;
    //        DIR = 00 (за замовчуванням): периферія -> пам'ять;
    //        TCIE: переривання по завершенню; TEIE: переривання по помилці.
    DMA2_Stream0->PAR  = reinterpret_cast<uint32_t>(&SPI1->DR);
    DMA2_Stream0->M0AR = reinterpret_cast<uint32_t>(rx_buf_.data());
    DMA2_Stream0->CR   = (3UL << DMA_SxCR_CHSEL_Pos) |
                         (2UL << DMA_SxCR_PL_Pos)    | // високий пріоритет
                         DMA_SxCR_MINC | kTransferErrorInterruptEnable |
                         DMA_SxCR_TCIE;                // RX Transfer Complete IRQ

    // TX-потік: DIR = 01 пам'ять -> периферія. TCIE тут НЕ потрібен:
    // завершення TX ще не означає, що SPI отримав останній байт відповіді;
    // "кінець транзакції" визначає RX-потік. А от TEIE потрібен (ревю, п. 1.1):
    // раніше помилку на TX-потоці взагалі ніхто не слухав.
    DMA2_Stream3->PAR  = reinterpret_cast<uint32_t>(&SPI1->DR);
    DMA2_Stream3->M0AR = reinterpret_cast<uint32_t>(tx_buf_.data());
    DMA2_Stream3->CR   = (3UL << DMA_SxCR_CHSEL_Pos) |
                         (1UL << DMA_SxCR_PL_Pos)    |
                         (1UL << DMA_SxCR_DIR_Pos)   | // пам'ять -> периферія
                         DMA_SxCR_MINC | kTransferErrorInterruptEnable;

    // 5. EXTI0 на PA0, зростаючий фронт (DRDY).
    //    EXTI лінія N може бути під'єднана до піна N будь-якого порту
    //    (PA0, PB0, PC0...). Вибір порту робиться у SYSCFG->EXTICR:
    //    4 біти на лінію, значення 0000 = порт A.
    SYSCFG->EXTICR[0] &= ~0x000FUL;
    EXTI->RTSR |= EXTI_RTSR_TR0;  // реагувати на зростаючий фронт
    EXTI->PR    = EXTI_PR_PR0;    // скинути можливий "старий" запит (write-1-to-clear)
    EXTI->IMR  |= EXTI_IMR_MR0;   // зняти маску -> лінія генерує переривання

    // 6. NVIC. Усі три переривання отримують ОДНАКОВИЙ пріоритет 2.
    //    На Cortex-M переривання з однаковим пріоритетом не можуть
    //    витісняти одне одного: поки працює один обробник, інші чекають.
    //    Це свідоме рішення (ревю, п. 1.1): сценарії "запуск burst",
    //    "аварійна зупинка" і "успішне завершення" виконуються строго
    //    послідовно, і нам не потрібні додаткові критичні секції всередині
    //    обробників.
    //    ВИПРАВЛЕННЯ: DMA2_Stream3_IRQn раніше не вмикався зовсім.
    NVIC_SetPriority(DMA2_Stream0_IRQn, 2U);
    NVIC_EnableIRQ(DMA2_Stream0_IRQn);
    NVIC_SetPriority(DMA2_Stream3_IRQn, 2U);
    NVIC_EnableIRQ(DMA2_Stream3_IRQn);

    NVIC_SetPriority(EXTI0_IRQn, 2U);
    NVIC_EnableIRQ(EXTI0_IRQn);
}

void Spi1DmaDriver::onDrdyInterrupt() noexcept {
    // Скидаємо запит EXTI0 одразу. Якщо цього не зробити, після виходу з
    // обробника ядро негайно зайде в нього знову (прапорець "липкий").
    // Запис одиниці у PR очищає біт (write-1-to-clear), тому НЕ "|=".
    EXTI->PR = EXTI_PR_PR0;

    // Атомарно: "якщо busy_ == false, зробити true і повернути true".
    // Якщо попередній burst ще триває (датчик видав DRDY швидше, ніж ми
    // встигли дочитати), просто пропускаємо цей кадр. Це безпечніше, ніж
    // перезапускати DMA посеред передачі.
    bool expected = false;
    if (!busy_.compare_exchange_strong(expected, true, std::memory_order_acquire)) {
        return; // попередній DMA burst ще у польоті
    }

    // Захисна зупинка: у нормі обидва потоки вже вимкнені апаратурою після
    // попереднього TC, але NDTR можна писати лише при EN == 0.
    disableStreamsAndWait();

    // Очищаємо всі прапорці обох потоків. Залишений "старий" TCIF
    // спричинив би хибне переривання одразу після ввімкнення потоку.
    DMA2->LIFCR = kClearDmaFlags;

    // Якщо у регістрі даних SPI завис непрочитаний байт (RXNE), DMA
    // забрав би його як "перший байт" нового кадру, і всі дані зсунулися б
    // на один. Зчитуємо і викидаємо.
    if ((SPI1->SR & SPI_SR_RXNE) != 0U) {
        (void)SPI1->DR;
    }

    // NDTR (Number of Data To Transfer) — скільки одиниць даних перенести.
    // Після завершення потоку він стає 0, тому перед кожним burst його
    // треба виставляти заново (ми не використовуємо circular mode).
    DMA2_Stream0->NDTR = kBurstTransferLen;
    DMA2_Stream3->NDTR = kBurstTransferLen;

    // Початок транзакції: CS вниз. Датчик тепер слухає лінію.
    csLow();
    // DMB (Data Memory Barrier): усі попередні записи у пам'ять (tx_buf_)
    // мають завершитися ДО того, як DMA почне їх читати. На Cortex-M4 без
    // кешу даних це переважно формальність, але так код переноситься на
    // M7 без сюрпризів.
    __DMB();

    // Порядок важливий: спершу RX, потім TX. Щойно TX-потік запише перший
    // байт у SPI1->DR, майстер почне генерувати такти, і відповідь датчика
    // піде у DR. Якщо RX-потік ще не ввімкнений, перший байт буде втрачено.
    DMA2_Stream0->CR |= DMA_SxCR_EN;
    DMA2_Stream3->CR |= DMA_SxCR_EN;
}

void Spi1DmaDriver::onDmaErrorInterrupt() noexcept {
    // ВИПРАВЛЕННЯ (ревю, п. 1.1) — найважливіше у цьому файлі.
    //
    // Проблема, яка була: при помилці передачі (TEIF) DMA апаратно вимикає
    // потік, Transfer Complete ніколи не настає, і busy_ залишається true.
    // Кожен наступний DRDY потрапляв у гілку "burst ще у польоті" і мовчки
    // відкидався — драйвер мертвий до перезавантаження, CS притиснутий до
    // землі, датчик "у транзакції" назавжди.
    //
    // Що робимо тепер: повертаємо ВСЮ апаратуру у стан "між burst" і
    // звільняємо busy_, щоб наступний DRDY запустив нову спробу.

    // Викликатися можемо і з Stream3_IRQHandler, і з RX-обробника. Якщо
    // прапорців помилки немає (наприклад, Stream3 викликали, а помилку
    // вже прибрав інший обробник), робити нічого.
    if ((DMA2->LISR & kDmaErrorFlags) == 0U) {
        return;
    }

    // 1. Зупинити обидва потоки (TX першим), дочекатися підтвердження.
    disableStreamsAndWait();
    // 2. Очистити всі прапорці, зокрема й TCIF0, який міг встигнути
    //    виставитися. Якщо у NVIC залишився відкладений Stream0_IRQ,
    //    його обробник побачить порожній статус і просто вийде.
    DMA2->LIFCR = kClearDmaFlags;
    // 3. Дочекатися, поки SPI дотактує байт, що вже у регістрі зсуву.
    //    Підняти CS посеред байта означає "обірвати" транзакцію — деякі
    //    датчики після цього потребують скидання.
    while ((SPI1->SR & SPI_SR_BSY) != 0U) {
    }
    // 4. Завершити транзакцію для датчика.
    csHigh();
    // 5. Скинути переповнення приймача OVR. За RM0090 послідовність така:
    //    прочитати DR, потім SR. Поки OVR встановлений, SPI ВІДКИДАЄ всі
    //    нові прийняті байти — RX-потік ніколи б не завершився, і ми б
    //    знову зависли, тепер уже без жодної помилки DMA.
    (void)SPI1->DR;
    (void)SPI1->SR;
    // 6. Відкрити шлях наступному DRDY. has_new_sample_ НЕ виставляємо:
    //    зіпсований кадр не повинен потрапити до споживача.
    busy_.store(false, std::memory_order_release);
}

void Spi1DmaDriver::onDmaRxCompleteInterrupt() noexcept {
    // Читаємо статус один раз, щоб перевіряти узгоджений знімок.
    const uint32_t status = DMA2->LISR;

    // ВИПРАВЛЕННЯ (ревю, п. 1.1): TEIE тепер увімкнений і на Stream0, тому
    // сюди можемо потрапити не лише по TC, а й по помилці. Спочатку
    // перевіряємо помилку — вона важливіша за "успіх".
    if ((status & kDmaErrorFlags) != 0U) {
        onDmaErrorInterrupt();
        return;
    }
    // Нема ні помилки, ні TC (наприклад, відкладене переривання після
    // того, як onDmaErrorInterrupt усе прибрав) — виходимо.
    if ((status & DMA_LISR_TCIF0) == 0U) {
        return;
    }
    // Скидаємо TC обох потоків (TX завершився раніше за RX).
    DMA2->LIFCR = DMA_LIFCR_CTCIF0 | DMA_LIFCR_CTCIF3;

    // TC на RX-потоці означає "DMA забрав останній байт з DR", але SPI
    // міг ще не дотактувати останній біт по лінії SCK. Чекаємо BSY == 0,
    // і лише тоді піднімаємо CS. На 4 МГц це щонайбільше ~2 мкс.
    while ((SPI1->SR & SPI_SR_BSY) != 0U) {
    }
    csHigh();
    // Бар'єр: усі записи DMA у rx_buf_ мають бути видимі ядру до того,
    // як ми почнемо їх читати.
    __DMB();

    // Датчик надсилає 16-бітні значення старшим байтом уперед (big-endian).
    // Збираємо uint16, а потім перетворюємо на int16 — це коректно
    // переносить знак (доповняльний код).
    auto be16 = [](uint8_t hi, uint8_t lo) noexcept -> int16_t {
        return static_cast<int16_t>((static_cast<uint16_t>(hi) << 8U) | lo);
    };

    // Байт 0 — сміття, яке датчик видав, поки ми передавали адресу регістра.
    latest_sample_.accel_x  = be16(rx_buf_[1],  rx_buf_[2]);
    latest_sample_.accel_y  = be16(rx_buf_[3],  rx_buf_[4]);
    latest_sample_.accel_z  = be16(rx_buf_[5],  rx_buf_[6]);
    latest_sample_.temp     = be16(rx_buf_[7],  rx_buf_[8]);
    latest_sample_.gyro_x   = be16(rx_buf_[9],  rx_buf_[10]);
    latest_sample_.gyro_y   = be16(rx_buf_[11], rx_buf_[12]);
    latest_sample_.gyro_z   = be16(rx_buf_[13], rx_buf_[14]);
    latest_sample_.sequence = ++sample_counter_;

    // Порядок двох записів нижче важливий. memory_order_release гарантує,
    // що всі записи у latest_sample_ вище стануть видимими ДО того, як
    // інший контекст побачить has_new_sample_ == true. Лише потім
    // звільняємо busy_, дозволяючи наступний burst.
    has_new_sample_.store(true, std::memory_order_release);
    busy_.store(false, std::memory_order_release);
}

bool Spi1DmaDriver::tryReadLatest(ImuRawSample& out) noexcept {
    // Швидка перевірка без вимкнення переривань: якщо нового кадру нема,
    // не витрачаємо час. memory_order_acquire — парний до release у ISR:
    // якщо ми побачили true, то побачимо і весь latest_sample_.
    if (!has_new_sample_.load(std::memory_order_acquire)) {
        return false;
    }

    // Критична секція. Структура ImuRawSample — 16 байтів, її копіювання
    // це кілька інструкцій, і переривання DMA може "вклинитися" посередині,
    // залишивши нам половину старого і половину нового кадру.
    // Достатньо заборонити ЛИШЕ DMA2_Stream0_IRQn: тільки цей обробник
    // пише у latest_sample_. EXTI0 і Stream3 торкаються лише буферів DMA
    // та busy_, тому їх можна не чіпати.
    // (У main.cpp цей виклик додатково обгорнутий у __disable_irq(), тож
    // тут заборона надлишкова, але функція залишається безпечною і при
    // виклику без зовнішньої критичної секції.)
    NVIC_DisableIRQ(DMA2_Stream0_IRQn);
    out = latest_sample_;
    has_new_sample_.store(false, std::memory_order_release);
    NVIC_EnableIRQ(DMA2_Stream0_IRQn);
    return true;
}

} // namespace imu

// =============================================================================
//  Обробники переривань
// =============================================================================
// Імена функцій фіксовані: саме їх очікує таблиця векторів у
// startup/startup_stm32f405xx.s. Там вони оголошені як weak-символи, що
// вказують на Default_Handler (нескінченний цикл). Коли ми визначаємо
// функцію з таким іменем, лінкер підставляє нашу версію.
// extern "C" вимикає C++-манглінг імен, інакше лінкер не знайде символ.

extern "C" void EXTI0_IRQHandler(void) {
    // Перевірка PR — захист від "хибного" входу: на одну лінію EXTI може
    // припадати кілька джерел, і хороша звичка переконатися, що саме наш
    // прапорець встановлений.
    if ((EXTI->PR & EXTI_PR_PR0) != 0U) {
        imu::Spi1DmaDriver::instance().onDrdyInterrupt();
    }
}

extern "C" void DMA2_Stream0_IRQHandler(void) {
    // RX-потік: і Transfer Complete, і Transfer Error (після ревю).
    imu::Spi1DmaDriver::instance().onDmaRxCompleteInterrupt();
}

// ВИПРАВЛЕННЯ (ревю, п. 1.1): обробник TX-потоку. У нього ввімкнене лише
// переривання помилки (TEIE), тому будь-який вхід сюди означає аварію.
extern "C" void DMA2_Stream3_IRQHandler(void) {
    imu::Spi1DmaDriver::instance().onDmaErrorInterrupt();
}
