#ifndef KERNEL_SLEEPLOCK_H
#define KERNEL_SLEEPLOCK_H

#include <stdbool.h>
#include "spinlock.h"

typedef struct {
    struct spinlock lock;
    const char *name;
    int owner_pid;
} sleeplock_t;

void sleeplock_init(sleeplock_t *lock, const char *name);
bool sleeplock_holding(sleeplock_t *lock);
#if LAB7
bool sleeplock_try_acquire(sleeplock_t *lock);
#endif
void sleeplock_acquire(sleeplock_t *lock);
void sleeplock_release(sleeplock_t *lock);

#endif
