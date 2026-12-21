#include "sys.h"

#if !LAB6
#if !LAB4_TEST
void user_lab5(void);
#endif

#if LAB4_TEST
#include "../kernel/platform.h"
extern long user_register_test(void);
static void fail(void) { __asm__ volatile(".word 0"); for (;;) {} }
#endif

void
user_main(void)
{
#if LAB4_TEST
    if (TEST_CASE == 1) *(volatile unsigned long *)0 = 1;
    if (TEST_CASE == 2) *(volatile unsigned long *)KERNEL_BASE = 1;
    if (TEST_CASE == 3) (void)*(volatile unsigned long *)((1UL << 38) - 4096);
    if (TEST_CASE == 4) (void)*(volatile unsigned long *)((1UL << 38) - 8192);
    if (TEST_CASE == 5) *(volatile unsigned long *)((1UL << 38) - 16384) = 1;
    if (TEST_CASE == 6) ((void (*)(void))((1UL << 38) - 12288))();
    if (TEST_CASE == 7) __asm__ volatile("csrr t0, satp");
    if (TEST_CASE == 8) __asm__ volatile(".word 0x00007053"); /* fadd.s */
    if (TEST_CASE == 9) *(volatile unsigned long *)0x1000UL = 1;
    if (user_register_test() != 0) fail();
    if (syscall6(0x7002, 0, 0, 0, 0, 0, 0) != E_NOSYS) fail();
#endif
    if (hello() != 0) for (;;) {}
    if (hello() != 0) for (;;) {}
#if LAB4_TEST
    if (syscall6(0x7003, 0, 0, 0, 0, 0, 0) != E_NOSYS) fail();
#else
    user_lab5();
#endif
    for (;;) {}
}
#endif
