#include "sys.h"
#include <uapi/vm.h>

#if !LAB4_TEST && !LAB6

static void
check(int ok)
{
    if (!ok) {
        print("LAB5 user FAIL");
        for (;;) {}
    }
}

static void
test_copy(unsigned long base)
{
    /* The five integers straddle two pages at a non-integer-aligned address. */
    unsigned char *data = (unsigned char *)(base + USER_PAGE_SIZE - 3);
    check(syscall6(SYS_COPYOUT, (long)data, 0, 0, 0, 0, 0) == 5);
    for (int i = 0; i < 5; i++)
        check(data[i * 4] == i + 1 && !data[i * 4 + 1] &&
              !data[i * 4 + 2] && !data[i * 4 + 3]);
    check(syscall6(SYS_COPYIN, (long)data, 5, 0, 0, 0, 0) == 0);
    check(syscall6(SYS_COPYIN, (long)data, (1UL << 32) + 5, 0, 0, 0, 0) == -1);
    check(syscall6(SYS_COPYOUT, USER_VA_MAX - USER_PAGE_SIZE, 0, 0, 0, 0, 0) == -1);
    check(syscall6(SYS_COPYOUT, -2, 0, 0, 0, 0, 0) == -1);

    const char text[] = "hello, world";
    for (unsigned i = 0; i < sizeof(text); i++)
        data[i] = text[i];
    check(syscall6(SYS_COPYINSTR, (long)data, 0, 0, 0, 0, 0) == 0);
    check(print("LAB5 copy PASS") == 0);
}

static void
test_heap(void)
{
    unsigned long base = brk(0);
    check(base == 2 * USER_PAGE_SIZE);
    check(brk(base + 1) == (long)base + 1);
    check(brk(base + USER_PAGE_SIZE + 29) == (long)(base + USER_PAGE_SIZE + 29));
    test_copy(base);
    check(brk(base + 7) == (long)base + 7);
    check(syscall6(SYS_COPYOUT, base + USER_PAGE_SIZE, 0, 0, 0, 0, 0) == -1);
    check(brk(base - 1) == -1 && brk(MMAP_BEGIN + 1) == -1 && brk(-1UL) == -1);
    check(brk(0) == (long)base + 7 && brk(base) == (long)base);
    check(print("LAB5 brk PASS") == 0);
}

__attribute__((noinline)) static void
test_stack(void)
{
    volatile char buffer[4 * USER_PAGE_SIZE];
    buffer[0] = 's';
    buffer[1] = '\0';
    buffer[3 * USER_PAGE_SIZE] = 't';
    check(buffer[0] == 's' && buffer[3 * USER_PAGE_SIZE] == 't');
    check(syscall6(SYS_COPYINSTR, (long)buffer, 0, 0, 0, 0, 0) == 0);
    check(print("LAB5 stack PASS") == 0);
}

static void
test_mmap(void)
{
    const unsigned long base = MMAP_BEGIN, pg = USER_PAGE_SIZE;
    check(mmap(base + 4 * pg, 3 * pg) == base + 4 * pg);
    check(mmap(base + 10 * pg, 2 * pg) == base + 10 * pg);
    check(mmap(base + 2 * pg, 2 * pg) == base + 2 * pg);
    check(mmap(base + 12 * pg, pg) == base + 12 * pg);
    check(mmap(base + 7 * pg, 3 * pg) == base + 7 * pg);
    check(mmap(base, 2 * pg) == base);
    check(mmap(0, 10 * pg) == base + 13 * pg);
    check(mmap(base + pg, pg) == 0 && mmap(0, (1UL << 32) + pg) == 0);
    check(mmap(base + 1, pg) == 0 && mmap(0, pg - 1) == 0 && mmap(MMAP_END, pg) == 0);

    volatile unsigned char *data = (unsigned char *)(base + 15 * pg);
    check(data[0] == 0);
    data[0] = 42;
    check(munmap(base + 10 * pg, 5 * pg) == 0);
    check(munmap(base, 10 * pg) == 0);
    check(munmap(base + 17 * pg, 2 * pg) == 0);
    check(munmap(base + 15 * pg, 5 * pg) == -1 && data[0] == 42);
    check(munmap(base + 15 * pg, 2 * pg) == 0);
    check(munmap(base + 19 * pg, 2 * pg) == 0);
    check(munmap(base + 22 * pg, pg) == 0 && munmap(base + 21 * pg, pg) == 0);
    check(mmap(0, pg) == base && munmap(base, pg) == 0);
    check(print("LAB5 mmap PASS") == 0);
}

void
user_lab5(void)
{
    check(syscall6((1UL << 32) + SYS_HELLO, 0, 0, 0, 0, 0, 0) == E_NOSYS);
    test_heap();
    test_stack();
    test_mmap();
#if LAB5_TEST
    if (TEST_CASE == 1)
        *(volatile unsigned char *)(MMAP_END - USER_PAGE_SIZE) = 0;
#endif
    print("LAB5 user PASS");
}

#endif
