#include "syscall.h"
#include "disk.h"
#include "printf.h"
#include "riscv.h"
#include "timer.h"
#include "lab6_test.h"
#include <stdint.h>
#include <uapi/syscall.h>

#if !LAB6
static long
sys_hello(proc_t *p, const uint64 *args)
{
    (void)p;
    (void)args;
    printf("proczero: hello world!\n");
    return 0;
}

enum { COPY_ITEMS = 5, PRINT_MAX = 128 };

static long
sys_copyin(proc_t *p, const uint64 *args)
{
    int values[COPY_ITEMS];
    uint64 count = args[1];
    if (count > COPY_ITEMS || uvm_copyin(p->pgtbl, values, args[0], count * sizeof(int)))
        return -1;
    printf("copyin:");
    for (uint64 i = 0; i < count; i++)
        printf(" %d", values[i]);
    printf("\n");
    return 0;
}

static long
sys_copyout(proc_t *p, const uint64 *args)
{
    static const int values[COPY_ITEMS] = {1, 2, 3, 4, 5};
    return uvm_copyout(p->pgtbl, args[0], values, sizeof(values)) ? -1 : COPY_ITEMS;
}
#elif !LAB9
enum { PRINT_MAX = 128 };
#endif

#if !LAB9
static long
sys_print(proc_t *p, const uint64 *args)
{
    char buffer[PRINT_MAX];
    if (uvm_copyin_str(p->pgtbl, buffer, args[0], sizeof(buffer)))
        return -1;
    printf(LAB6 ? "%s" : "%s\n", buffer);
    return 0;
}
#endif

static long
sys_brk(proc_t *p, const uint64 *args)
{
    uint64 top = args[0];
    if (!top)
        return (long)p->heap_top;
#if LAB5_TEST
    uint64 old = p->heap_top;
#endif
    if (uvm_brk(p, top))
        return -1;
#if LAB5_TEST
    printf("brk: old=%p new=%p\n", (void *)old, (void *)top);
#endif
    return (long)p->heap_top;
}

static uint32
mmap_page_count(uint64 length)
{
    if (length > UINT32_MAX || length % PAGE_SIZE)
        return 0;
    return length / PAGE_SIZE;
}

static long
sys_mmap(proc_t *p, const uint64 *args)
{
    uint32 npages = mmap_page_count(args[1]);
    uint64 begin = uvm_mmap(p, args[0], npages, PTE_R | PTE_W);
#if LAB5_TEST
    if (begin)
        printf("mmap: begin=%p pages=%d\n", (void *)begin, (int)npages);
#endif
    return LAB9 && !begin ? -1 : (long)begin;
}

static long
sys_munmap(proc_t *p, const uint64 *args)
{
    uint32 npages = mmap_page_count(args[1]);
    int result = uvm_munmap(p, args[0], npages);
#if LAB5_TEST
    if (!result)
        printf("munmap: begin=%p pages=%d\n", (void *)args[0], (int)npages);
#endif
    return result;
}

#if LAB6
#if !LAB9
static long
sys_print_int(proc_t *p, const uint64 *args)
{
    (void)p;
    printf("%d", (int)args[0]);
    return 0;
}
#endif

static long
sys_getpid(proc_t *p, const uint64 *args)
{
    (void)args;
    return p->pid;
}

static long
sys_fork(proc_t *p, const uint64 *args)
{
    (void)p;
    (void)args;
    return proc_fork();
}

static long
sys_wait(proc_t *p, const uint64 *args)
{
    (void)p;
    return proc_wait(args[0]);
}

static long
sys_exit(proc_t *p, const uint64 *args)
{
    (void)p;
    proc_exit((int)args[0]);
}

static long
sys_sleep(proc_t *p, const uint64 *args)
{
    (void)p;
    if (args[0] > UINT32_MAX)
        return -1;
    timer_wait(args[0]);
    return 0;
}
#endif

#if LAB7 && !LAB9
static long
disk_syscall(proc_t *p, const syscall_args_t *call)
{
    const uint64 *args = call->args;
    switch (call->number) {
    case SYS_alloc_block: return bitmap_alloc_block();
    case SYS_free_block: return bitmap_free_block(args[0]);
    case SYS_alloc_inode: return bitmap_alloc_inode();
    case SYS_free_inode: return bitmap_free_inode(args[0]);
    case SYS_show_bitmap: return fs_show_bitmap(args[0]);
    case SYS_get_block: return fs_get_block(p, args[0]);
    case SYS_read_block: return fs_read_block(p, args[0], args[1]);
    case SYS_write_block: return fs_write_block(p, args[0], args[1]);
    case SYS_put_block: return fs_put_block(p, args[0]);
    case SYS_show_buffer: return fs_show_buffers();
    case SYS_flush_buffer: return fs_flush_buffers(args[0]);
    default: return E_NOSYS;
    }
}
#endif

long
syscall_dispatch(proc_t *p, const syscall_args_t *call)
{
    static long (*const handlers[])(proc_t *, const uint64 *) = {
#if LAB6
#if !LAB9
        [SYS_print_int] = sys_print_int,
#endif
        [SYS_getpid] = sys_getpid,
        [SYS_fork] = sys_fork,
        [SYS_wait] = sys_wait,
        [SYS_exit] = sys_exit,
        [SYS_sleep] = sys_sleep,
#if LAB6_TEST
        [SYS_LAB6_TEST] = lab6_test_syscall,
#endif
#else
        [SYS_HELLO] = sys_hello,
        [SYS_COPYIN] = sys_copyin,
        [SYS_COPYOUT] = sys_copyout,
        [SYS_COPYINSTR] = sys_print,
#endif
        [SYS_BRK] = sys_brk,
        [SYS_MMAP] = sys_mmap,
        [SYS_MUNMAP] = sys_munmap,
#if LAB9
        [SYS_exec] = sys_exec,
        [SYS_open] = sys_open,
        [SYS_close] = sys_close,
        [SYS_read] = sys_read,
        [SYS_write] = sys_write,
        [SYS_lseek] = sys_lseek,
        [SYS_dup] = sys_dup,
        [SYS_fstat] = sys_fstat,
        [SYS_get_dentries] = sys_get_dentries,
        [SYS_mkdir] = sys_mkdir,
        [SYS_chdir] = sys_chdir,
        [SYS_print_cwd] = sys_print_cwd,
        [SYS_link] = sys_link,
        [SYS_unlink] = sys_unlink,
#else
        [SYS_PRINT] = sys_print,
#endif
    };
    uint64 number = call->number;
#if LAB7 && !LAB9
    if (number >= SYS_alloc_block && number <= SYS_flush_buffer)
        return disk_syscall(p, call);
#endif
    if (number >= sizeof(handlers) / sizeof(handlers[0]) || !handlers[number]) {
#if LAB9
        panic("syscall: unknown number");
#else
        return E_NOSYS;
#endif
    }
    return handlers[number](p, call->args);
}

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
