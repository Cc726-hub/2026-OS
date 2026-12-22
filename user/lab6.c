#include "sys.h"
#include <uapi/vm.h>

#if LAB6 && (!LAB7 || LAB8)

static void
check(int ok)
{
    if (!ok) {
        print("LAB6 FAIL\n");
        for (;;) {}
    }
}

static void
test_tree(void)
{
    print("level-1!\n");
    check(syscall(SYS_fork) >= 0);
    print("level-2!\n");
    check(syscall(SYS_fork) >= 0);
    print("level-3!\n");
    while (syscall(SYS_wait, 0) > 0) {}
    if (syscall(SYS_getpid) != 1)
        syscall(SYS_exit, 0);
}

static void
test_memory(void)
{
    long base = brk(0);
    volatile int *heap = (volatile int *)base;
    volatile int *mapped = (volatile int *)mmap(MMAP_BEGIN, USER_PAGE_SIZE);
    volatile int stack = 300;
    long top = base + (long)USER_PAGE_SIZE;
    check(brk(top) == top);
    check((unsigned long)mapped == MMAP_BEGIN);
    *heap = 100;
    *mapped = 200;

    int pid = syscall(SYS_fork);
    check(pid >= 0);
    if (pid == 0) {
        check(*heap == 100 && *mapped == 200 && stack == 300);
        *heap = 101;
        *mapped = 201;
        stack = 301;
        check(munmap((unsigned long)mapped, USER_PAGE_SIZE) == 0);
        check(brk(base) == base);
        syscall(SYS_exit, 1234);
    }
    int status = 0;
    check(syscall(SYS_wait, 1) == -1);
    check(syscall(SYS_wait, &status) == pid && status == 1234);
    check(*heap == 100 && *mapped == 200 && stack == 300);
    check(brk(base) == base && munmap((unsigned long)mapped, USER_PAGE_SIZE) == 0);
    check(syscall(SYS_wait, 0) == -1);
    print("LAB6 fork/wait and memory isolation PASS\n");
}

static void
test_sleep(void)
{
    int pid = syscall(SYS_fork);
    check(pid >= 0);
    if (!pid) {
        print("Ready to sleep!\n");
#if LAB6_TEST
        long before = syscall(SYS_LAB6_TEST, LAB6_TICKS);
        check(syscall(SYS_sleep, 30) == 0);
        check(syscall(SYS_LAB6_TEST, LAB6_TICKS) - before >= 30);
#else
        check(syscall(SYS_sleep, 30) == 0);
#endif
        print("Ready to exit!\n");
        syscall(SYS_exit, 0);
    }
    check(syscall(SYS_wait, 0) == pid);
    print("Child exit!\n");
}

#if LAB6_TEST
static void
test_sleeplock(void)
{
    check(syscall(SYS_LAB6_TEST, LAB6_LOCK_OWNER) == 0);
    int pid = syscall(SYS_fork);
    check(pid >= 0);
    if (!pid) {
        check(syscall(SYS_LAB6_TEST, LAB6_LOCK_WAITER) == 0);
        syscall(SYS_exit, 12);
    }
    check(syscall(SYS_LAB6_TEST, LAB6_LOCK_RELEASE) == 0);
    int status = 0;
    check(syscall(SYS_wait, &status) == pid && status == 12);
    print("LAB6 sleeplock PASS\n");
}

static void
test_orphan(void)
{
    int pid = syscall(SYS_fork);
    check(pid >= 0);
    if (!pid) {
        int grandchild = syscall(SYS_fork);
        check(grandchild >= 0);
        if (!grandchild) {
            syscall(SYS_sleep, 2);
            *(volatile int *)0 = 1;
        }
        syscall(SYS_exit, 23);
    }
    int status[2];
    long first = syscall(SYS_wait, &status[0]);
    long second = syscall(SYS_wait, &status[1]);
    if (first == pid)
        check(status[0] == 23 && second > pid && status[1] == -1);
    else
        check(first > pid && status[0] == -1 && second == pid && status[1] == 23);
    print("LAB6 adoption and user fault PASS\n");
}

static unsigned long
read_time(void)
{
    unsigned long value;
    __asm__ volatile("rdtime %0" : "=r"(value));
    return value;
}

static void
test_preemption(int kernel)
{
    syscall(SYS_LAB6_TEST, LAB6_PROGRESS, 0);
    int pid = syscall(SYS_fork);
    check(pid >= 0);
    if (!pid) {
        syscall(SYS_sleep, 2);
        syscall(SYS_LAB6_TEST, LAB6_PROGRESS, 1);
        syscall(SYS_exit, 0);
    }
    if (kernel) {
        check(syscall(SYS_LAB6_TEST, LAB6_PREEMPT) == 0);
    } else {
#ifdef VISIONFIVE2
        const unsigned long duration = 2000000;
#else
        const unsigned long duration = 5000000;
#endif
        unsigned long start = read_time();
        while (read_time() - start < duration) {}
        check(syscall(SYS_LAB6_TEST, LAB6_PROGRESS, 2) == 1);
    }
    check(syscall(SYS_wait, 0) == pid);
    print(kernel ? "LAB6 kernel timer preemption PASS\n" :
                   "LAB6 user timer preemption PASS\n");
}

static void
test_capacity(void)
{
    for (int i = 0; i < 31; i++) {
        long pid = syscall(SYS_fork);
        check(pid >= 0);
        if (!pid)
            syscall(SYS_exit, 0);
    }
    check(syscall(SYS_fork) == -1);
    for (int i = 0; i < 31; i++)
        check(syscall(SYS_wait, 0) > 0);
    check(syscall(SYS_wait, 0) == -1);
    check(syscall(SYS_LAB6_TEST, LAB6_FORK_OOM) == 0);
    print("LAB6 capacity and fork rollback PASS\n");
}
#endif

void
user_main(void)
{
    check(syscall(SYS_getpid) == 1);
    check(syscall(0x100000006UL) == -1);
    check(syscall(SYS_sleep, 0) == 0 && syscall(SYS_sleep, 1UL << 32) == -1);
    print("proczero: hello world!\n");
    syscall(SYS_print_int, -42);
    print("\n");
#if LAB6_TEST
    long pages = syscall(SYS_LAB6_TEST, LAB6_MEMORY);
#endif
    test_tree();
    test_memory();
    test_sleep();
#if LAB6_TEST
    test_sleeplock();
    test_orphan();
    test_preemption(1);
    test_preemption(0);
    test_capacity();
    check(syscall(SYS_LAB6_TEST, LAB6_MEMORY) == pages);
    print("LAB6 resource recovery PASS\n");
    if (TEST_CASE == 1) {
        int pid = syscall(SYS_fork);
        check(pid >= 0);
        if (!pid) {
            syscall(SYS_sleep, 2);
            print("LAB6 child survived proczero fault\n");
            syscall(SYS_exit, 0);
        }
        *(volatile int *)0 = 1;
    }
#endif
    print("LAB6 PASS\n");
    for (;;)
        syscall(SYS_sleep, 10);
}
#endif
