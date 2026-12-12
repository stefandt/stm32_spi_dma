#include "imu_spi_dma.hpp"
#include "stm32f4xx.h"

namespace imu {

namespace {
// RM0090: TEIF and CTEIF occupy the same bits in LISR and LIFCR.
constexpr uint32_t kDmaErrorFlags = DMA_LIFCR_CTEIF0 | DMA_LIFCR_CTEIF3;
constexpr uint32_t kTransferErrorInterruptEnable = 1UL << 2; // DMA_SxCR.TEIE
constexpr uint32_t kClearHalfTransferFlags = (1UL << 4) | (1UL << 26); // CHTIF0, CHTIF3
constexpr uint32_t kClearDmaFlags =
    kDmaErrorFlags | kClearHalfTransferFlags |
    DMA_LIFCR_CTCIF0 | DMA_LIFCR_CDMEIF0 | DMA_LIFCR_CFEIF0 |
    DMA_LIFCR_CTCIF3 | DMA_LIFCR_CDMEIF3 | DMA_LIFCR_CFEIF3;
}

Spi1DmaDriver& Spi1DmaDriver::instance() noexcept {
    static Spi1DmaDriver inst;
    return inst;
}

void Spi1DmaDriver::csLow() noexcept {
    GPIOA->BSRR = (1UL << (4U + 16U)); // Reset PA4
}

void Spi1DmaDriver::csHigh() noexcept {
    GPIOA->BSRR = (1UL << 4U);         // Set PA4
}

void Spi1DmaDriver::disableStreamsAndWait() noexcept {
    DMA2_Stream3->CR &= ~DMA_SxCR_EN;
    DMA2_Stream0->CR &= ~DMA_SxCR_EN;
    while (((DMA2_Stream3->CR & DMA_SxCR_EN) != 0U) ||
           ((DMA2_Stream0->CR & DMA_SxCR_EN) != 0U)) {
    }
}

void Spi1DmaDriver::init(uint8_t first_reg_addr) noexcept {
    tx_buf_.fill(0x00U);
    rx_buf_.fill(0x00U);
    tx_buf_[0] = static_cast<uint8_t>(first_reg_addr | 0x80U); // Read bit set

    // 1. Enable peripheral clocks: GPIOA, DMA2, SPI1, SYSCFG
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_DMA2EN;
    RCC->APB2ENR |= RCC_APB2ENR_SPI1EN | RCC_APB2ENR_SYSCFGEN;
    __DSB();

    // 2. Configure GPIOA:
    //    PA0 -> Input (DRDY)
    //    PA4 -> General purpose output push-pull (Software CS)
    //    PA5 -> AF5 (SPI1_SCK), PA6 -> AF5 (SPI1_MISO), PA7 -> AF5 (SPI1_MOSI)
    GPIOA->MODER &= ~((3UL << 0U) | (3UL << 8U) | (3UL << 10U) | (3UL << 12U) | (3UL << 14U));
    GPIOA->MODER |=  ((1UL << 8U) | (2UL << 10U) | (2UL << 12U) | (2UL << 14U));
    GPIOA->OSPEEDR |= ((3UL << 8U) | (3UL << 10U) | (3UL << 12U) | (3UL << 14U));

    GPIOA->AFR[0] &= ~((0xFUL << 20U) | (0xFUL << 24U) | (0xFUL << 28U));
    GPIOA->AFR[0] |=  ((5UL << 20U) | (5UL << 24U) | (5UL << 28U));

    csHigh();

    // 3. Configure SPI1: Master, Mode 3 (CPOL=1, CPHA=1), Software NSS, fPCLK/4
    SPI1->CR1 = 0U;
    SPI1->CR2 = 0U;
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_CPOL | SPI_CR1_CPHA |
                SPI_CR1_SSM  | SPI_CR1_SSI  | (1UL << SPI_CR1_BR_Pos);
    SPI1->CR2 = SPI_CR2_RXDMAEN | SPI_CR2_TXDMAEN;
    SPI1->CR1 |= SPI_CR1_SPE;

    // 4. Configure DMA2 Stream 0 (Channel 3 -> SPI1_RX) & Stream 3 (Channel 3 -> SPI1_TX)
    disableStreamsAndWait();
    DMA2->LIFCR = kClearDmaFlags;

    DMA2_Stream0->PAR  = reinterpret_cast<uint32_t>(&SPI1->DR);
    DMA2_Stream0->M0AR = reinterpret_cast<uint32_t>(rx_buf_.data());
    DMA2_Stream0->CR   = (3UL << DMA_SxCR_CHSEL_Pos) |
                         (2UL << DMA_SxCR_PL_Pos)    | // High priority
                         DMA_SxCR_MINC | kTransferErrorInterruptEnable |
                         DMA_SxCR_TCIE;                // RX Transfer Complete IRQ

    DMA2_Stream3->PAR  = reinterpret_cast<uint32_t>(&SPI1->DR);
    DMA2_Stream3->M0AR = reinterpret_cast<uint32_t>(tx_buf_.data());
    DMA2_Stream3->CR   = (3UL << DMA_SxCR_CHSEL_Pos) |
                         (1UL << DMA_SxCR_PL_Pos)    |
                         (1UL << DMA_SxCR_DIR_Pos)   | // Memory-to-peripheral
                         DMA_SxCR_MINC | kTransferErrorInterruptEnable;

    // 5. Configure EXTI0 on PA0 (rising edge DRDY)
    SYSCFG->EXTICR[0] &= ~0x000FUL; // Map EXTI0 to PA0
    EXTI->RTSR |= EXTI_RTSR_TR0;
    EXTI->PR    = EXTI_PR_PR0;
    EXTI->IMR  |= EXTI_IMR_MR0;

    // Serialize burst setup, abort and completion across the three handlers.
    NVIC_SetPriority(DMA2_Stream0_IRQn, 2U);
    NVIC_EnableIRQ(DMA2_Stream0_IRQn);
    NVIC_SetPriority(DMA2_Stream3_IRQn, 2U);
    NVIC_EnableIRQ(DMA2_Stream3_IRQn);

    NVIC_SetPriority(EXTI0_IRQn, 2U);
    NVIC_EnableIRQ(EXTI0_IRQn);
}

void Spi1DmaDriver::onDrdyInterrupt() noexcept {
    // Clear EXTI0 pending flag
    EXTI->PR = EXTI_PR_PR0;

    bool expected = false;
    if (!busy_.compare_exchange_strong(expected, true, std::memory_order_acquire)) {
        return; // Previous DMA burst still in flight
    }

    disableStreamsAndWait();

    // Clear all DMA2 Stream 0 and Stream 3 interrupt flags before enabling
    DMA2->LIFCR = kClearDmaFlags;

    // Drain any stale byte in SPI1->DR
    if ((SPI1->SR & SPI_SR_RXNE) != 0U) {
        (void)SPI1->DR;
    }

    DMA2_Stream0->NDTR = kBurstTransferLen;
    DMA2_Stream3->NDTR = kBurstTransferLen;

    csLow();
    __DMB(); // Ensure memory writes complete before DMA peripheral reads tx_buf_

    // Enable RX stream first, then TX stream to start clocking SPI1
    DMA2_Stream0->CR |= DMA_SxCR_EN;
    DMA2_Stream3->CR |= DMA_SxCR_EN;
}

void Spi1DmaDriver::onDmaErrorInterrupt() noexcept {
    if ((DMA2->LISR & kDmaErrorFlags) == 0U) {
        return;
    }
    disableStreamsAndWait();
    DMA2->LIFCR = kClearDmaFlags;
    while ((SPI1->SR & SPI_SR_BSY) != 0U) {
    }
    csHigh();
    // Discard the last byte and clear any SPI overrun (DR read followed by SR read).
    (void)SPI1->DR;
    (void)SPI1->SR;
    busy_.store(false, std::memory_order_release);
}

void Spi1DmaDriver::onDmaRxCompleteInterrupt() noexcept {
    const uint32_t status = DMA2->LISR;
    if ((status & kDmaErrorFlags) != 0U) {
        onDmaErrorInterrupt();
        return;
    }
    if ((status & DMA_LISR_TCIF0) == 0U) {
        return;
    }
    DMA2->LIFCR = DMA_LIFCR_CTCIF0 | DMA_LIFCR_CTCIF3;

    // Ensure SPI1 shift register finished last bit before raising CS
    while ((SPI1->SR & SPI_SR_BSY) != 0U) {
    }
    csHigh();
    __DMB(); // Ensure DMA writes to rx_buf_ are visible to CPU

    auto be16 = [](uint8_t hi, uint8_t lo) noexcept -> int16_t {
        return static_cast<int16_t>((static_cast<uint16_t>(hi) << 8U) | lo);
    };

    // Byte 0 is dummy byte clocked during register address transmission
    latest_sample_.accel_x  = be16(rx_buf_[1],  rx_buf_[2]);
    latest_sample_.accel_y  = be16(rx_buf_[3],  rx_buf_[4]);
    latest_sample_.accel_z  = be16(rx_buf_[5],  rx_buf_[6]);
    latest_sample_.temp     = be16(rx_buf_[7],  rx_buf_[8]);
    latest_sample_.gyro_x   = be16(rx_buf_[9],  rx_buf_[10]);
    latest_sample_.gyro_y   = be16(rx_buf_[11], rx_buf_[12]);
    latest_sample_.gyro_z   = be16(rx_buf_[13], rx_buf_[14]);
    latest_sample_.sequence = ++sample_counter_;

    has_new_sample_.store(true, std::memory_order_release);
    busy_.store(false, std::memory_order_release);
}

bool Spi1DmaDriver::tryReadLatest(ImuRawSample& out) noexcept {
    if (!has_new_sample_.load(std::memory_order_acquire)) {
        return false;
    }

    // Critical section to guarantee atomic snapshot of 16-byte struct
    NVIC_DisableIRQ(DMA2_Stream0_IRQn);
    out = latest_sample_;
    has_new_sample_.store(false, std::memory_order_release);
    NVIC_EnableIRQ(DMA2_Stream0_IRQn);
    return true;
}

} // namespace imu

extern "C" void EXTI0_IRQHandler(void) {
    if ((EXTI->PR & EXTI_PR_PR0) != 0U) {
        imu::Spi1DmaDriver::instance().onDrdyInterrupt();
    }
}

extern "C" void DMA2_Stream0_IRQHandler(void) {
    imu::Spi1DmaDriver::instance().onDmaRxCompleteInterrupt();
}

extern "C" void DMA2_Stream3_IRQHandler(void) {
    imu::Spi1DmaDriver::instance().onDmaErrorInterrupt();
}
