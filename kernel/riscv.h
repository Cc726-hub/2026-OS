#ifndef KERNEL_RISCV_H
#define KERNEL_RISCV_H

#include "types.h"

#define SSTATUS_SIE      (1UL << 1)
#define SSTATUS_SPIE     (1UL << 5)
#define SSTATUS_SPP      (1UL << 8)
#define SSTATUS_VS      (3UL << 9)
#define SSTATUS_FS      (3UL << 13)
#define SSTATUS_SUM     (1UL << 18)
#define SIE_STIE         (1UL << 5)
#define SIE_SEIE         (1UL << 9)
#define SCAUSE_INTERRUPT (1UL << 63)
#define IRQ_S_TIMER      5
#define IRQ_S_EXTERNAL   9
#define MAKE_SATP(root) ((8UL << 60) | ((uint64)(root) >> 12))

static inline uint64 r_sepc(void)
{
    uint64 v;
    __asm__ volatile("csrr %0, sepc" : "=r"(v));
    return v;
}

static inline uint64 r_scause(void)
{
    uint64 v;
    __asm__ volatile("csrr %0, scause" : "=r"(v));
    return v;
}

static inline uint64 r_stval(void)
{
    uint64 v;
    __asm__ volatile("csrr %0, stval" : "=r"(v));
    return v;
}

static inline void w_sepc(uint64 v)
{
    __asm__ volatile("csrw sepc, %0" : : "r"(v) : "memory");
}

static inline uint64
r_time(void)
{
    uint64 value;
    __asm__ volatile("rdtime %0" : "=r"(value));
    return value;
}

static inline uint64
r_sie(void)
{
    uint64 value;
    __asm__ volatile("csrr %0, sie" : "=r"(value));
    return value;
}

static inline uint64
r_stvec(void)
{
    uint64 value;
    __asm__ volatile("csrr %0, stvec" : "=r"(value));
    return value;
}

static inline uint64
r_satp(void)
{
    uint64 value;
    __asm__ volatile("csrr %0, satp" : "=r"(value));
    return value;
}

static inline void
w_sie(uint64 value)
{
    __asm__ volatile("csrw sie, %0" : : "r"(value) : "memory");
}

static inline void
w_stvec(uint64 value)
{
    __asm__ volatile("csrw stvec, %0" : : "r"(value) : "memory");
}

static inline void
w_satp(uint64 value)
{
    __asm__ volatile("csrw satp, %0" : : "r"(value) : "memory");
}

static inline void
sfence_vma(void)
{
    __asm__ volatile("sfence.vma zero, zero" : : : "memory");
}

static inline uint64
r_sstatus(void)
{
    uint64 value;
    __asm__ volatile("csrr %0, sstatus" : "=r"(value));
    return value;
}

static inline void
w_sstatus(uint64 value)
{
    __asm__ volatile("csrw sstatus, %0" : : "r"(value) : "memory");
}

static inline uint64
r_tp(void)
{
    uint64 value;
    __asm__ volatile("mv %0, tp" : "=r"(value));
    return value;
}

static inline void
intr_on(void)
{
    w_sstatus(r_sstatus() | SSTATUS_SIE);
}

static inline void
intr_off(void)
{
    w_sstatus(r_sstatus() & ~SSTATUS_SIE);
}

static inline int
intr_get(void)
{
    return (r_sstatus() & SSTATUS_SIE) != 0;
}

#endif
