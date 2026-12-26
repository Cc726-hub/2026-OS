#ifndef USER_LAB9_HELP_H
#define USER_LAB9_HELP_H

#include <uapi/fs.h>
#include <uapi/vm.h>
#include "sys.h"

enum { STDIN, STDOUT, STDERR };

#define sys_brk(top) syscall(SYS_BRK, top)
#define sys_mmap(start, len) syscall(SYS_MMAP, start, len)
#define sys_munmap(start, len) syscall(SYS_MUNMAP, start, len)
#define sys_fork() syscall(SYS_fork)
#define sys_wait(status) syscall(SYS_wait, status)
#define sys_exec(path, argv) syscall(SYS_exec, path, argv)
#define sys_open(path, mode) syscall(SYS_open, path, mode)
#define sys_close(fd) syscall(SYS_close, fd)
#define sys_read(fd, len, addr) syscall(SYS_read, fd, len, addr)
#define sys_write(fd, len, addr) syscall(SYS_write, fd, len, addr)
#define sys_lseek(fd, offset, flag) syscall(SYS_lseek, fd, offset, flag)
#define sys_dup(fd) syscall(SYS_dup, fd)
#define sys_fstat(fd, status) syscall(SYS_fstat, fd, status)
#define sys_get_dentries(fd, buf, len) syscall(SYS_get_dentries, fd, buf, len)
#define sys_mkdir(path) syscall(SYS_mkdir, path)
#define sys_chdir(path) syscall(SYS_chdir, path)
#define sys_print_cwd() syscall(SYS_print_cwd)
#define sys_link(old_path, new_path) syscall(SYS_link, old_path, new_path)
#define sys_unlink(path) syscall(SYS_unlink, path)

void sys_exit(int code) __attribute__((noreturn));
void require(int condition, const char *message);
int same_string(const char *left, const char *right);
void fprintf(int fd, const char *format, ...);
void print_fstat(const file_stat_t *info, const char *name);
void print_dentries(const dentry_t *entries, long len, const char *name);

#endif
