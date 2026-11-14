#include "param.h"
#include "printf.h"
#include "riscv.h"
#include "spinlock.h"
#include "types.h"

struct cpu_interrupt_state {
    int nesting;
    int was_enabled;
};

static struct cpu_interrupt_state cpu_states[NCPU];

static uint32
cpuid(void)
{
    return (uint32)r_tp();
}

static struct cpu_interrupt_state *
current_cpu_state(void)
{
    return &cpu_states[cpuid()];
}

void
initlock(struct spinlock *lock, const char *name)
{
    lock->locked = 0;
    lock->name = name;
    lock->owner = -1;
}

int
holding(struct spinlock *lock)
{
    return __atomic_load_n(&lock->locked, __ATOMIC_RELAXED) != 0 &&
           __atomic_load_n(&lock->owner, __ATOMIC_RELAXED) == (int)cpuid();
}

void
acquire(struct spinlock *lock)
{
    push_off();
    if (holding(lock))
        panic("acquire: recursive spinlock");

    while (__atomic_exchange_n(&lock->locked, 1, __ATOMIC_ACQUIRE) != 0) {
        __asm__ volatile("nop");
    }

    __atomic_store_n(&lock->owner, (int)cpuid(), __ATOMIC_RELAXED);
}

void
release(struct spinlock *lock)
{
    if (!holding(lock))
        panic("release: spinlock not held");

    __atomic_store_n(&lock->owner, -1, __ATOMIC_RELAXED);
    __atomic_store_n(&lock->locked, 0, __ATOMIC_RELEASE);
    pop_off();
}

void
push_off(void)
{
    int old_state = intr_get();
    struct cpu_interrupt_state *state;

    intr_off();
    state = current_cpu_state();
    if (state->nesting == 0) {
        state->was_enabled = old_state;
    }
    state->nesting++;
}

void
pop_off(void)
{
    struct cpu_interrupt_state *state = current_cpu_state();

    if (intr_get() || state->nesting < 1)
        panic("pop_off: invalid interrupt state");

    state->nesting--;
    if (state->nesting == 0 && state->was_enabled) {
        intr_on();
    }
}

/* These accessors are used with interrupts off across a context switch. */
int intr_depth(void) { return current_cpu_state()->nesting; }
int intr_saved(void) { return current_cpu_state()->was_enabled; }
void intr_restore_saved(int enabled) { current_cpu_state()->was_enabled = enabled; }
