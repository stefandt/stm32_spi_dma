#include <cerrno>
#include <cstdint>
#include <sys/stat.h>

// =============================================================================
//  Системні виклики для newlib (бібліотека C на "голому залізі")
// =============================================================================
// Стандартна бібліотека (malloc, printf, ...) написана так, ніби під нею є
// операційна система: їй потрібні функції на кшталт _sbrk (виділити пам'ять),
// _write (вивести байти), _exit тощо. На мікроконтролері ОС немає, тому ці
// функції мусимо надати ми. Більшість тут — заглушки, і лише _sbrk робить
// справжню роботу: керує кучею (heap) для malloc / new.
//
// extern "C" — щоб імена не були "помангловані" компілятором C++ і newlib
// (написана на C) знайшла їх при лінкуванні.

extern "C" {

// Карта SRAM, яку задає лінкер-скрипт (linker/STM32F405RGTx_FLASH.ld):
//
//   0x20000000  +------------------+
//               | .data, .bss      |   глобальні змінні
//   _end        +------------------+   <- початок кучі
//               | heap (росте ^)   |
//               |        ...       |
//               | stack (росте v)  |
//   _estack     +------------------+   <- вершина стека = кінець SRAM
//   0x20020000
//
// Куча росте вгору від _end, стек — вниз від _estack. Якщо вони
// зустрінуться, програма тихо зіпсує власні дані.

void* _sbrk(int incr) {
    // Ці "змінні" насправді не мають значення — нам потрібні лише їхні
    // АДРЕСИ, які задає лінкер. &_end = перша вільна адреса після .bss,
    // &_estack = кінець SRAM.
    extern char _end;
    extern char _estack;
    // _Min_Stack_Size у лінкер-скрипті оголошений як абсолютний символ
    // (_Min_Stack_Size = 0x1000;). У такого символа "адреса" і є значенням,
    // тому reinterpret_cast<uintptr_t>(&_Min_Stack_Size) == 0x1000.
    extern char _Min_Stack_Size;

    // ВИПРАВЛЕННЯ (ревю, п. 1.2).
    // Було: межа кучі = &_estack. Тобто куча могла дорости до самої
    // вершини стека і зайняти всю область, зарезервовану під стек.
    // Колізія не виявлялася: malloc "успішно" повертав пам'ять, яку
    // наступний виклик функції затирав своїм кадром стека.
    // Стало: межа кучі = _estack - _Min_Stack_Size. Зарезервовані 4 КБ
    // стека куча зайняти не може; malloc повертає nullptr замість
    // пошкодження пам'яті.
    const auto heap_limit = reinterpret_cast<uintptr_t>(&_estack) -
                            reinterpret_cast<uintptr_t>(&_Min_Stack_Size);
    const auto heap_start = reinterpret_cast<uintptr_t>(&_end);
    // Поточна "вершина" кучі. static — зберігається між викликами.
    static uintptr_t heap_end = reinterpret_cast<uintptr_t>(&_end);

    // incr може бути і від'ємним (newlib іноді повертає пам'ять).
    // Рахуємо у 64 бітах, щоб ані INT_MAX, ані INT_MIN не дали
    // переповнення до того, як ми перевіримо межі.
    const int64_t next = static_cast<int64_t>(heap_end) + incr;
    if (next < static_cast<int64_t>(heap_start) || next > static_cast<int64_t>(heap_limit)) {
        // Контракт sbrk: при невдачі повернути (void*)-1 і виставити errno.
        // malloc побачить це і поверне nullptr.
        errno = ENOMEM;
        return reinterpret_cast<void*>(-1);
    }
    void* previous = reinterpret_cast<void*>(heap_end);
    heap_end = static_cast<uintptr_t>(next);
    return previous;
}

// Решта — мінімальні заглушки, щоб лінкер не скаржився на відсутні символи.
// Файлових дескрипторів у нас немає, тому все "закрити" неможливо (-1),
// а будь-який "файл" ми оголошуємо символьним пристроєм (S_IFCHR) — так
// newlib не намагається буферизувати його як звичайний файл.
int _close(int) { return -1; }
int _fstat(int, struct stat* st) {
    st->st_mode = S_IFCHR;
    return 0;
}
int _isatty(int) { return 1; }
int _lseek(int, int, int) { return 0; }
int _read(int, char*, int) { return 0; }
// _write нічого не виводить, лише повідомляє "усе записано". Для printf
// через UART або SWO (ITM) саме тут треба відправляти байти.
int _write(int, char*, int len) { return len; }
// На мікроконтролері "вийти з програми" нікуди — зависаємо, щоб
// відлагоджувач показав, де ми опинилися.
void _exit(int) {
    while (true) {
    }
}
int _kill(int, int) { return -1; }
int _getpid(void) { return 1; }

// Викликається, якщо з конструктора/деструктора викликали чисту
// віртуальну функцію. Нормально сюди потрапляти не повинні.
void __cxa_pure_virtual(void) {
    while (true) {
    }
}

} // extern "C"
