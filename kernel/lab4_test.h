#ifndef KERNEL_LAB4_TEST_H
#define KERNEL_LAB4_TEST_H
#if LAB4_TEST
#include "proc.h"
void lab4_test_process(proc_t *p);
void lab4_test_trap(proc_t *p, uint64 cause);
#endif
#endif
