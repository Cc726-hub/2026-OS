#include "sleeplock.h"

#if LAB6
#include "printf.h"
#include "proc.h"

void
sleeplock_init(sleeplock_t *lock, const char *name)
{
    initlock(&lock->lock, "sleeplock");
    lock->name = name;
    lock->owner_pid = 0;
}

bool
sleeplock_holding(sleeplock_t *lock)
{
    proc_t *p = myproc();
    acquire(&lock->lock);
    bool held = p && lock->owner_pid == p->pid;
    release(&lock->lock);
    return held;
}

void
sleeplock_acquire(sleeplock_t *lock)
{
    proc_t *p = myproc();
    if (!p || intr_depth())
        panic("sleeplock_acquire: invalid context");
    acquire(&lock->lock);
    if (lock->owner_pid == p->pid)
        panic("sleeplock_acquire: recursive lock");
    while (lock->owner_pid)
        proc_sleep(lock, &lock->lock);
    lock->owner_pid = p->pid;
    release(&lock->lock);
}

void
sleeplock_release(sleeplock_t *lock)
{
    proc_t *p = myproc();
    acquire(&lock->lock);
    if (!p || lock->owner_pid != p->pid)
        panic("sleeplock_release: lock not held");
    lock->owner_pid = 0;
    proc_wakeup(lock);
    release(&lock->lock);
}

#if LAB7
bool
sleeplock_try_acquire(sleeplock_t *lock)
{
    proc_t *p = myproc();
    if (!p || intr_depth())
        panic("sleeplock_try_acquire: invalid context");
    acquire(&lock->lock);
    bool available = !lock->owner_pid;
    if (available)
        lock->owner_pid = p->pid;
    release(&lock->lock);
    return available;
}
#endif
#endif
