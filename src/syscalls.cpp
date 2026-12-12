#include <cstdint>
#include <sys/stat.h>

extern "C" {

void* _sbrk(int incr) {
    extern char _end;
    extern char _estack;
    static char* heap_end = &_end;

    char* prev_heap_end = heap_end;
    if (heap_end + incr > &_estack) {
        return reinterpret_cast<void*>(-1);
    }
    heap_end += incr;
    return prev_heap_end;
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
