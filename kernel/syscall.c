#include "syscall.h"
#include "riscv.h"

syscall_args_t
arch_syscall_decode(const user_regs_t *frame)
{
    syscall_args_t call = { .number = frame->x[17] };
    for (unsigned i = 0; i < 6; i++)
        call.args[i] = frame->x[10 + i];
    return call;
}

void
arch_syscall_return(user_regs_t *frame, long result)
{
    frame->x[10] = (uint64)result;
    frame->epc += 4;
}

void
arch_user_return(uint64 user_satp, uint64 pc)
{
    intr_off();
    __asm__ volatile("fence.i" ::: "memory");
    w_stvec(TRAMPOLINE + (uint64)user_vector - (uint64)trampoline);
    w_sepc(pc);
    uint64 status = r_sstatus();
    status &= ~(SSTATUS_SPP | SSTATUS_SIE | SSTATUS_SUM | SSTATUS_FS | SSTATUS_VS);
    w_sstatus(status | SSTATUS_SPIE);
    uint64 address = TRAMPOLINE + (uint64)user_return - (uint64)trampoline;
    ((void (*)(uint64, uint64))address)(TRAPFRAME, user_satp);
    __builtin_unreachable();
}
