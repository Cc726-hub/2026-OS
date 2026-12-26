#ifndef KERNEL_SYSCALL_H
#define KERNEL_SYSCALL_H
#include "proc.h"
typedef struct { uint64 number, args[6]; } syscall_args_t;
syscall_args_t arch_syscall_decode(const user_regs_t *frame);
long syscall_dispatch(proc_t *p, const syscall_args_t *call);
void arch_syscall_return(user_regs_t *frame, long result);
void arch_user_return(uint64 user_satp, uint64 pc) __attribute__((noreturn));
#if LAB9
long sys_exec(proc_t *p, const uint64 *args);
long sys_open(proc_t *p, const uint64 *args);
long sys_close(proc_t *p, const uint64 *args);
long sys_read(proc_t *p, const uint64 *args);
long sys_write(proc_t *p, const uint64 *args);
long sys_lseek(proc_t *p, const uint64 *args);
long sys_dup(proc_t *p, const uint64 *args);
long sys_fstat(proc_t *p, const uint64 *args);
long sys_get_dentries(proc_t *p, const uint64 *args);
long sys_mkdir(proc_t *p, const uint64 *args);
long sys_chdir(proc_t *p, const uint64 *args);
long sys_print_cwd(proc_t *p, const uint64 *args);
long sys_link(proc_t *p, const uint64 *args);
long sys_unlink(proc_t *p, const uint64 *args);
#endif
#endif
