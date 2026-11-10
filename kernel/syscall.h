#ifndef KERNEL_SYSCALL_H
#define KERNEL_SYSCALL_H
#include "proc.h"
typedef struct { uint64 number, args[6]; } syscall_args_t;
syscall_args_t arch_syscall_decode(const user_regs_t *frame);
long syscall_dispatch(proc_t *p, const syscall_args_t *call);
void arch_syscall_return(user_regs_t *frame, long result);
void arch_user_return(uint64 user_satp, uint64 pc) __attribute__((noreturn));
#endif
