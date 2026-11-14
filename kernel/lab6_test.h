#ifndef KERNEL_LAB6_TEST_H
#define KERNEL_LAB6_TEST_H

#if LAB6_TEST
#include "proc.h"
void lab6_test_init(void);
long lab6_test_syscall(proc_t *p, const uint64 *args);
#endif

#endif
