#include "printf.h"
#include "proc.h"
#include "riscv.h"
#include "syscall.h"
#include "timer.h"
#include "trap.h"
#include "lab4_test.h"

void
user_trap(void)
{
    w_stvec((uint64)kernel_vector);
    proc_t *p = myproc();
    if (!p || intr_get() || (p->frame->regs.status & SSTATUS_SPP))
        panic("user_trap: invalid state");
    uint64 cause = r_scause();
#if LAB4_TEST
    lab4_test_trap(p, cause);
#endif
    if (cause == 8) {
        syscall_args_t call = arch_syscall_decode(&p->frame->regs);
#if LAB6
        /* fork copies this PC. Nested kernel interrupts use kernel_vector. */
        p->frame->regs.epc += 4;
        intr_on();
        long result = syscall_dispatch(p, &call);
        intr_off();
        p->frame->regs.x[10] = (uint64)result;
#else
        long result = syscall_dispatch(p, &call);
        arch_syscall_return(&p->frame->regs, result);
#endif
    } else if (cause == (SCAUSE_INTERRUPT | IRQ_S_TIMER)) {
        timer_interrupt_handler();
#if LAB6
        proc_yield();
#endif
    } else if (cause == (SCAUSE_INTERRUPT | IRQ_S_EXTERNAL)) {
        external_interrupt_handler();
#if !LAB4_TEST
    } else if ((cause == 13 || cause == 15) && uvm_ustack_grow(p, r_stval()) == 0) {
        /* Keep the saved PC so the repaired load/store executes again. */
        printf("stack: pages=%d fault=%p\n", (int)p->ustack_npage, (void *)r_stval());
#endif
    } else {
        printf("USER TRAP pid=%d hart=%d scause=%d sepc=%p stval=%p\n",
               p->pid, (int)r_tp(), (int)cause,
               (void *)p->frame->regs.epc, (void *)r_stval());
#if LAB4_TEST
        panic("unexpected user trap");
#elif LAB6
        proc_exit(-1);
#else
        p->state = FAULTED;
        set_current(0);
        intr_on();
        for (;;)
            __asm__ volatile("wfi");
#endif
    }
    enter_user();
}

void
enter_user(void)
{
    intr_off();
    proc_t *p = myproc();
    if (!p || p->state != RUNNING)
        panic("enter_user: no running process");
    p->frame->kernel_satp = r_satp();
    p->frame->kernel_sp = p->kstack + PAGE_SIZE;
    p->frame->kernel_entry = (uint64)user_trap;
    p->frame->kernel_hart = r_tp();
    arch_user_return(MAKE_SATP(p->pgtbl), p->frame->regs.epc);
}
