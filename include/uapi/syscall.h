#ifndef UAPI_SYSCALL_H
#define UAPI_SYSCALL_H
#if LAB6
#define SYS_brk 1
#define SYS_mmap 2
#define SYS_munmap 3
#define SYS_print_str 4
#define SYS_print_int 5
#define SYS_getpid 6
#define SYS_fork 7
#define SYS_wait 8
#define SYS_exit 9
#define SYS_sleep 10
#if LAB7
#define SYS_alloc_block 11
#define SYS_free_block 12
#define SYS_alloc_inode 13
#define SYS_free_inode 14
#define SYS_show_bitmap 15
#define SYS_get_block 16
#define SYS_read_block 17
#define SYS_write_block 18
#define SYS_put_block 19
#define SYS_show_buffer 20
#define SYS_flush_buffer 21
#endif
#define SYS_BRK SYS_brk
#define SYS_MMAP SYS_mmap
#define SYS_MUNMAP SYS_munmap
#define SYS_PRINT SYS_print_str
#define E_NOSYS (-1L)
#if LAB6_TEST
#define SYS_LAB6_TEST 11
#define LAB6_LOCK_OWNER 0
#define LAB6_LOCK_WAITER 1
#define LAB6_TICKS 2
#define LAB6_MEMORY 3
#define LAB6_FORK_OOM 4
#define LAB6_LOCK_RELEASE 5
#define LAB6_PREEMPT 6
#define LAB6_PROGRESS 7
#endif
#else
#define SYS_HELLO 0
#define SYS_COPYIN 1
#define SYS_COPYOUT 2
#define SYS_COPYINSTR 3
#define SYS_BRK 4
#define SYS_MMAP 5
#define SYS_MUNMAP 6
#define SYS_PRINT 7
#define E_NOSYS (-38L)
#endif
#endif
