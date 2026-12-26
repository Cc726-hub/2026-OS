#include "sys.h"
#include "syscall_arch.h"
long syscall6(long number, long x0, long x1, long x2, long x3, long x4, long x5)
{
    return arch_syscall6(number, x0, x1, x2, x3, x4, x5);
}
#if !LAB6
long hello(void) { return syscall6(SYS_HELLO, 0, 0, 0, 0, 0, 0); }
#endif

long brk(unsigned long top) { return syscall6(SYS_BRK, top, 0, 0, 0, 0, 0); }

unsigned long
mmap(unsigned long begin, unsigned long length)
{
    return syscall6(SYS_MMAP, begin, length, 0, 0, 0, 0);
}

long
munmap(unsigned long begin, unsigned long length)
{
    return syscall6(SYS_MUNMAP, begin, length, 0, 0, 0, 0);
}

long
print(const char *text)
{
#if LAB9
    unsigned long len = 0;
    while (text[len])
        len++;
    return syscall(SYS_write, 1, len, text);
#else
    return syscall6(SYS_PRINT, (long)text, 0, 0, 0, 0, 0);
#endif
}
