#include "boot.h"
#include "disk.h"
#include "param.h"
#include "printf.h"
#include "proc.h"
#include "riscv.h"
#include "lab4_test.h"
#include "string.h"

#if !LAB6
proc_t proczero;
static proc_t *current[NCPU];
static context_t boot_context[NCPU];

proc_t *myproc(void) { return current[r_tp()]; }
void set_current(proc_t *p) { current[r_tp()] = p; }
#endif

pgtbl_t
proc_pgtbl_init(uint64 frame_pa)
{
    pgtbl_t root = pmem_try_alloc(true);
    if (!root)
        return 0;
    if (!vm_try_mappage(root, TRAMPOLINE, (uint64)trampoline, PTE_R | PTE_X) ||
        !vm_try_mappage(root, TRAPFRAME, frame_pa, PTE_R | PTE_W)) {
        uvm_destroy_pgtbl(root);
        return 0;
    }
    return root;
}

static bool
load_first_image(proc_t *p)
{
    uint64 size = (uint64)user_image_end - (uint64)user_image_start;
    if (!size || size > PAGE_SIZE)
        panic("proc_make_first: invalid image size");

    /* The Lab 7 course demo puts two full blocks on the initial stack. */
    uint64 stack_pages = LAB7 ? 3 : 1;
    if (!uvm_alloc_pages(p->pgtbl, USER_ENTRY, USER_HEAP_BASE, PTE_R | PTE_X) ||
        !uvm_alloc_pages(p->pgtbl, USER_STACK_TOP - stack_pages * PAGE_SIZE,
                         USER_STACK_TOP, PTE_R | PTE_W))
        return false;
    /* The kernel initializes the image through its physical-page mapping. */
    pte_t *image_pte = vm_getpte(p->pgtbl, USER_ENTRY, false);
    if (!image_pte || !(*image_pte & PTE_V))
        panic("proc_make_first: image mapping");
    memcpy((void *)PTE_TO_PA(*image_pte), user_image_start, size);
    p->heap_top = USER_HEAP_BASE;
#if LAB9
    p->heap_base = USER_HEAP_BASE;
#endif
    p->ustack_npage = stack_pages;
    p->mmap = 0;
    p->frame->regs.epc = USER_ENTRY;
    p->frame->regs.x[2] = USER_STACK_TOP;
    return true;
}

#if !LAB6
void
proc_make_first(void)
{
    if (r_tp() != boot_hart || proczero.state != UNUSED)
        panic("proc_make_first: invalid caller");
    proc_t *p = &proczero;
    p->frame = pmem_try_alloc(true);
    if (!p->frame)
        panic("proc_make_first: no trapframe page");
    p->pgtbl = proc_pgtbl_init((uint64)p->frame);
    if (!p->pgtbl || !load_first_image(p)) {
        if (p->pgtbl)
            uvm_destroy_pgtbl(p->pgtbl);
        pmem_free((uint64)p->frame, true);
        panic("proc_make_first: insufficient memory");
    }
    p->kstack = KSTACK(0);
    p->context.ra = (uint64)enter_user;
    p->context.sp = p->kstack + PAGE_SIZE;
    p->state = RUNNING;
#if LAB4_TEST
    lab4_test_process(p);
#endif
    printf("proczero: pid=0 hart=%d entry=%p user_sp=%p\n", (int)r_tp(),
           (void *)USER_ENTRY, (void *)USER_STACK_TOP);
    intr_off();
    set_current(p);
    arch_switch(&boot_context[r_tp()], &p->context);
    panic("proc_make_first: unexpected return");
}
#else
static proc_t proc_list[N_PROC];
static proc_t *proczero;
static struct spinlock wait_lock;
static uint64 next_pid = 1;

static struct {
    proc_t *current;
    context_t scheduler;
} cpus[NCPU];

proc_t *
myproc(void)
{
    push_off();
    proc_t *p = cpus[r_tp()].current;
    pop_off();
    return p;
}

void
proc_init(void)
{
    initlock(&wait_lock, "wait");
    for (unsigned i = 0; i < N_PROC; i++) {
        initlock(&proc_list[i].lock, "process");
        proc_list[i].kstack = KSTACK(i);
    }
}

static void __attribute__((noreturn))
proc_return(void)
{
    proc_t *p = myproc();
    release(&p->lock);
#if LAB7
    if (p == proczero) {
        intr_on();
        fs_init();
#if LAB9
        proc_files_init(&p->files);
#endif
    }
#endif
    enter_user();
}

#if !LAB9
static void
#else
void
#endif
proc_release_vm(pgtbl_t root, user_frame_t *frame, mmap_region_t *mmap)
{
    while (mmap) {
        mmap_region_t *next = mmap->next;
        mmap_region_free(mmap);
        mmap = next;
    }
    if (root)
        uvm_destroy_pgtbl(root);
    if (frame)
        pmem_free((uint64)frame, true);
}

/* The caller holds p->lock with the process off CPU and files detached. */
static void
proc_free(proc_t *p)
{
    proc_release_vm(p->pgtbl, p->frame, p->mmap);
    p->mmap = 0;
    p->pgtbl = 0;
    p->frame = 0;
    p->pid = 0;
    p->heap_top = 0;
#if LAB9
    p->heap_base = 0;
#endif
    p->ustack_npage = 0;
    p->exit_code = 0;
    p->sleep_space = 0;
    p->name[0] = '\0';
    p->state = UNUSED;
}

/* Return with the slot locked until the caller initializes or frees it. */
static proc_t *
proc_alloc(void)
{
    for (proc_t *p = proc_list; p < proc_list + N_PROC; p++) {
        acquire(&p->lock);
        if (p->state != UNUSED || p->pid) {
            release(&p->lock);
            continue;
        }
        uint64 pid = __atomic_fetch_add(&next_pid, 1, __ATOMIC_RELAXED);
        if (pid > 0x7fffffffU) {
            release(&p->lock);
            return 0;
        }
        p->pid = (int)pid;
        p->frame = pmem_try_alloc(true);
        if (p->frame)
            p->pgtbl = proc_pgtbl_init((uint64)p->frame);
        if (!p->pgtbl) {
            proc_free(p);
            release(&p->lock);
            return 0;
        }
        p->context = (context_t){.ra = (uint64)proc_return, .sp = p->kstack + PAGE_SIZE};
        return p;
    }
    return 0;
}

void
proc_make_first(void)
{
    if (r_tp() != boot_hart || proczero)
        panic("proc_make_first: invalid caller");
    proc_t *p = proc_alloc();
    if (!p)
        panic("proc_make_first: no process slot");
    if (!load_first_image(p)) {
        proc_free(p);
        release(&p->lock);
        panic("proc_make_first: insufficient memory");
    }
    memcpy(p->name, "proczero", sizeof("proczero"));
    proczero = p;
    p->state = RUNNABLE;
    release(&p->lock);
}

void
proc_scheduler(void)
{
    uint64 hart = r_tp();
    for (;;) {
        /* Deliver pending interrupts between scans. WFI wakes for locally
           enabled interrupts even with the global SIE bit clear. */
        intr_on();
        intr_off();
        bool ran = false;
        for (proc_t *p = proc_list; p < proc_list + N_PROC; p++) {
            acquire(&p->lock);
            if (p->state == RUNNABLE) {
                p->state = RUNNING;
                cpus[hart].current = p;
                arch_switch(&cpus[hart].scheduler, &p->context);
                cpus[hart].current = 0;
                ran = true;
            }
            release(&p->lock);
        }
        if (!ran)
            __asm__ volatile("wfi");
    }
}

static void
proc_sched(proc_t *p)
{
    if (!holding(&p->lock) || p->state == RUNNING || intr_depth() != 1 || intr_get())
        panic("proc_sched: invalid lock, state, or interrupts");
    int enabled = intr_saved();
    arch_switch(&p->context, &cpus[r_tp()].scheduler);
    /* The process may resume on a different hart. */
    intr_restore_saved(enabled);
}

void
proc_yield(void)
{
    proc_t *p = myproc();
    acquire(&p->lock);
    p->state = RUNNABLE;
    proc_sched(p);
    release(&p->lock);
}

void
proc_sleep(const void *space, struct spinlock *condition)
{
    proc_t *p = myproc();
    if (!p || !holding(condition) || intr_depth() != 1)
        panic("proc_sleep: invalid context");
    acquire(&p->lock);
    release(condition);
    p->sleep_space = space;
    p->state = SLEEPING;
    proc_sched(p);
    p->sleep_space = 0;
    release(&p->lock);
    acquire(condition);
}

static void
try_wakeup(proc_t *p, const void *space)
{
    acquire(&p->lock);
    if (p->state == SLEEPING && p->sleep_space == space)
        p->state = RUNNABLE;
    release(&p->lock);
}

void
proc_wakeup(const void *space)
{
    proc_t *self = myproc();
    for (proc_t *p = proc_list; p < proc_list + N_PROC; p++)
        if (p != self)
            try_wakeup(p, space);
}

static bool
copy_regions(proc_t *dst, const proc_t *src)
{
    mmap_region_t **link = &dst->mmap;
    for (const mmap_region_t *node = src->mmap; node; node = node->next) {
        mmap_region_t *copy = mmap_region_alloc();
        if (!copy)
            return false;
        *copy = *node;
        copy->next = 0;
        *link = copy;
        link = &copy->next;
    }
    return true;
}

int
proc_fork(void)
{
    proc_t *parent = myproc();
    proc_t *child = proc_alloc();
    if (!child)
        return -1;
    if (!copy_regions(child, parent) || uvm_copy_pgtbl(parent->pgtbl, child->pgtbl)) {
        proc_free(child);
        release(&child->lock);
        return -1;
    }
    child->heap_top = parent->heap_top;
#if LAB9
    child->heap_base = parent->heap_base;
    proc_files_clone(&child->files, &parent->files);
#endif
    child->ustack_npage = parent->ustack_npage;
    child->frame->regs = parent->frame->regs;
    child->frame->regs.x[10] = 0;
    memcpy(child->name, parent->name, sizeof(child->name));
    int pid = child->pid;
    /* A reserved slot has a PID but remains UNUSED until publication. */
    release(&child->lock);
    acquire(&wait_lock);
    acquire(&child->lock);
    child->parent = parent;
    child->state = RUNNABLE;
    release(&child->lock);
    release(&wait_lock);
    return pid;
}

void
proc_exit(int code)
{
    proc_t *p = myproc();
#if LAB7
    fs_release_buffers(p);
#endif
#if LAB9
    if (p == proczero)
        proc_files_release(&p->files);
#endif
    acquire(&wait_lock);
    bool adopted = false;
    if (p != proczero) {
        for (proc_t *child = proc_list; child < proc_list + N_PROC; child++) {
            if (child->parent == p) {
                child->parent = proczero;
                adopted = true;
            }
        }
    }
    if (adopted)
        try_wakeup(proczero, proczero);
    if (p->parent)
        try_wakeup(p->parent, p->parent);
    acquire(&p->lock);
    p->exit_code = code;
    p->state = ZOMBIE;
    release(&wait_lock);
    proc_sched(p);
    panic("proc_exit: zombie resumed");
}

int
proc_wait(uint64 status)
{
    proc_t *p = myproc();
    acquire(&wait_lock);
    for (;;) {
        bool has_child = false;
        for (proc_t *child = proc_list; child < proc_list + N_PROC; child++) {
            if (child->parent != p)
                continue;
            has_child = true;
            acquire(&child->lock);
            if (child->state == ZOMBIE) {
                int pid = child->pid;
                if (status && uvm_copyout(p->pgtbl, status, &child->exit_code,
                                          sizeof(child->exit_code))) {
                    pid = -1;
                } else {
                    child->parent = 0;
#if LAB9
                    /* The slot stays reserved while the last close can sleep for I/O. */
                    child->state = REAPING;
                    proc_files_t files = child->files;
                    child->files = (proc_files_t){0};
                    release(&child->lock);
                    release(&wait_lock);
                    proc_files_release(&files);
                    acquire(&child->lock);
                    proc_free(child);
                    release(&child->lock);
                    return pid;
#else
                    proc_free(child);
#endif
                }
                release(&child->lock);
                release(&wait_lock);
                return pid;
            }
            release(&child->lock);
        }
        if (!has_child) {
            release(&wait_lock);
            return -1;
        }
        proc_sleep(p, &wait_lock);
    }
}
#endif
