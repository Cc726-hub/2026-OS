#ifndef USER_SYS_H
#define USER_SYS_H
#include <uapi/syscall.h>
long syscall6(long number, long x0, long x1, long x2, long x3, long x4, long x5);
#if LAB6
#define USER_SYSCALL(n, a, b, c, d, e, f, ...) \
    syscall6((n), (long)(a), (long)(b), (long)(c), (long)(d), (long)(e), (long)(f))
#define syscall(n, ...) USER_SYSCALL(n, ##__VA_ARGS__, 0, 0, 0, 0, 0, 0)
#else
long hello(void);
#endif
long brk(unsigned long top);
unsigned long mmap(unsigned long begin, unsigned long length);
long munmap(unsigned long begin, unsigned long length);
long print(const char *text);
#endif
