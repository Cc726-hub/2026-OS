#include "disk.h"
#include "console.h"
#include "memlayout.h"
#include "plic.h"
#include "printf.h"
#include "proc.h"
#include "riscv.h"
#include "timer.h"
#include "trap.h"
#include "uart.h"

_Static_assert(sizeof(struct kernel_trapframe) == 288, "trap frame layout");
static uint64 external_count;

void
trap_kernel_init(void)
{
#if LAB9
    console_init();
#endif
    plic_init();
    timer_init();
}

void
trap_kernel_inithart(void)
{
    intr_off();
    w_stvec((uint64)kernel_vector);  /* Direct mode; entry is 4-byte aligned. */
    plic_inithart();
    timer_inithart();
#if LAB6_TEST
    /* Tests measure how long a U-mode busy loop has been running. */
    __asm__ volatile("csrs scounteren, %0" : : "r"(2UL) : "memory");
#endif
    w_sie(SIE_SEIE | SIE_STIE);
}

void
external_interrupt_handler(void)
{
    int irq = plic_claim();
    /* Another hart may already have claimed a pending shared interrupt. */
    if (irq == 0)
        return;
    if (irq == UART_IRQ) {
        __atomic_add_fetch(&external_count, 1, __ATOMIC_RELAXED);
        uart_intr();
    }
#if LAB7
    else if (irq == DISK_IRQ) {
        disk_intr();
    }
#endif
    else {
        plic_complete(irq);
        panic("unexpected PLIC interrupt");
    }
    /* The device has cleared its interrupt source. */
    plic_complete(irq);
}

void
trap_kernel_handler(struct kernel_trapframe *frame)
{
    if (!(frame->sstatus & SSTATUS_SPP) || intr_get())
        panic("invalid kernel trap state");

    if (frame->scause & SCAUSE_INTERRUPT) {
        switch (frame->scause & ~SCAUSE_INTERRUPT) {
        case IRQ_S_EXTERNAL:
            external_interrupt_handler();
            return;
        case IRQ_S_TIMER:
            timer_interrupt_handler();
#if LAB6
            if (myproc())
                proc_yield();
#endif
            return;
        }
    }
    /* Lab 3 handles interrupts. Exceptions retain the fatal Lab 2 diagnostic. */
    early_trap_report(frame->scause, frame->sepc, frame->stval);
}

uint64
trap_external_count(void)
{
    return __atomic_load_n(&external_count, __ATOMIC_RELAXED);
}
