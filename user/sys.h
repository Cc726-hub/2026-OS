#ifndef USER_SYS_H
#define USER_SYS_H
#include <uapi/syscall.h>
long syscall6(long number, long x0, long x1, long x2, long x3, long x4, long x5);
long hello(void);
long brk(unsigned long top);
unsigned long mmap(unsigned long begin, unsigned long length);
long munmap(unsigned long begin, unsigned long length);
long print(const char *text);
#endif
