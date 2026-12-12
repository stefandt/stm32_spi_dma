#include <cerrno>
#include <cstdint>
#include <sys/stat.h>

extern "C" {

void* _sbrk(int incr) {
    extern char _end;
    extern char _estack;
    extern char _Min_Stack_Size;
    // The address of this absolute linker symbol is the stack reservation in bytes.
    const auto heap_limit = reinterpret_cast<uintptr_t>(&_estack) -
                            reinterpret_cast<uintptr_t>(&_Min_Stack_Size);
    const auto heap_start = reinterpret_cast<uintptr_t>(&_end);
    static uintptr_t heap_end = reinterpret_cast<uintptr_t>(&_end);

    // Widen before adding so even INT_MIN and INT_MAX are checked before narrowing.
    const int64_t next = static_cast<int64_t>(heap_end) + incr;
    if (next < static_cast<int64_t>(heap_start) || next > static_cast<int64_t>(heap_limit)) {
        errno = ENOMEM;
        return reinterpret_cast<void*>(-1);
    }
    void* previous = reinterpret_cast<void*>(heap_end);
    heap_end = static_cast<uintptr_t>(next);
    return previous;
}

int _close(int) { return -1; }
int _fstat(int, struct stat* st) {
    st->st_mode = S_IFCHR;
    return 0;
}
int _isatty(int) { return 1; }
int _lseek(int, int, int) { return 0; }
int _read(int, char*, int) { return 0; }
int _write(int, char*, int len) { return len; }
void _exit(int) {
    while (true) {
    }
}
int _kill(int, int) { return -1; }
int _getpid(void) { return 1; }

void __cxa_pure_virtual(void) {
    while (true) {
    }
}

} // extern "C"
