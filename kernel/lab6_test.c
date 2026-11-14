#include "lab6_test.h"

#if LAB6_TEST
#include <uapi/syscall.h>
#include "printf.h"
#include "riscv.h"
#include "sleeplock.h"
#include "timer.h"

static sleeplock_t test_lock;
static int waiting, progress;

void
lab6_test_init(void)
{
    sleeplock_init(&test_lock, "Lab 6 test");
}

static long
fork_oom(void)
{
    uint32 users = pmem_available(false), tables = pmem_available(true);
    page_node_t *held = 0;
    for (uint32 i = 1; i < users; i++) {
        page_node_t *page = pmem_alloc(false);
        page->next = held;
        held = page;
    }
    int pid = proc_fork();
    while (held) {
        page_node_t *next = held->next;
        pmem_free((uint64)held, false);
        held = next;
    }
    return pid == -1 && pmem_available(false) == users && pmem_available(true) == tables ? 0 : -1;
}

long
lab6_test_syscall(proc_t *p, const uint64 *args)
{
    (void)p;
    switch (args[0]) {
    case LAB6_LOCK_OWNER:
        sleeplock_acquire(&test_lock);
        return sleeplock_holding(&test_lock) ? 0 : -1;
    case LAB6_LOCK_WAITER:
        if (sleeplock_holding(&test_lock))
            return -1;
        __atomic_store_n(&waiting, 1, __ATOMIC_RELEASE);
        sleeplock_acquire(&test_lock);
        if (!sleeplock_holding(&test_lock))
            return -1;
        sleeplock_release(&test_lock);
        return 0;
    case LAB6_LOCK_RELEASE:
        while (!__atomic_load_n(&waiting, __ATOMIC_ACQUIRE))
            timer_wait(1);
        timer_wait(2);
        if (!sleeplock_holding(&test_lock))
            return -1;
        sleeplock_release(&test_lock);
        return 0;
    case LAB6_TICKS:
        return (long)timer_ticks();
    case LAB6_MEMORY:
        return ((long)pmem_available(true) << 32) | pmem_available(false);
    case LAB6_FORK_OOM:
        return fork_oom();
    case LAB6_PREEMPT: {
        /* Wait in S-mode without blocking. On one hart the peer can make
           progress only if the kernel timer handler schedules it. */
        uint64 start = r_time();
        while (!__atomic_load_n(&progress, __ATOMIC_ACQUIRE)) {
            if (r_time() - start >= 10 * TIMER_INTERVAL)
                return -1;
        }
        return 0;
    }
    case LAB6_PROGRESS:
        if (args[1] <= 1)
            __atomic_store_n(&progress, (int)args[1], __ATOMIC_RELEASE);
        return __atomic_load_n(&progress, __ATOMIC_ACQUIRE);
    default:
        return -1;
    }
}
#endif
