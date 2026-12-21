#include "boot.h"
#include "param.h"
#include "printf.h"
#include "proc.h"
#include "riscv.h"
#include "lab4_test.h"
#include "string.h"

proc_t proczero;
static proc_t *current[NCPU];
static context_t boot_context[NCPU];

proc_t *myproc(void) { return current[r_tp()]; }
void set_current(proc_t *p) { current[r_tp()] = p; }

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

void
proc_make_first(void)
{
    if (r_tp() != boot_hart || proczero.state != UNUSED)
        panic("proc_make_first: invalid caller");
    uint64 size = (uint64)user_image_end - (uint64)user_image_start;
    if (!size || size > PAGE_SIZE)
        panic("proc_make_first: invalid image size");

    proc_t *p = &proczero;
    p->pid = 0;
    p->frame = pmem_try_alloc(true);
    if (!p->frame)
        panic("proc_make_first: no trapframe page");
    p->pgtbl = proc_pgtbl_init((uint64)p->frame);
    if (!p->pgtbl ||
        !uvm_alloc_pages(p->pgtbl, USER_ENTRY, USER_HEAP_BASE, PTE_R | PTE_X) ||
        !uvm_alloc_pages(p->pgtbl, USER_STACK_TOP - PAGE_SIZE, USER_STACK_TOP, PTE_R | PTE_W)) {
        if (p->pgtbl)
            uvm_destroy_pgtbl(p->pgtbl);
        pmem_free((uint64)p->frame, true);
        panic("proc_make_first: insufficient memory");
    }
    /* The kernel initializes the image through its physical-page mapping. */
    pte_t *image_pte = vm_getpte(p->pgtbl, USER_ENTRY, false);
    if (!image_pte || !(*image_pte & PTE_V))
        panic("proc_make_first: image mapping");
    memcpy((void *)PTE_TO_PA(*image_pte), user_image_start, size);
    p->heap_top = USER_HEAP_BASE;
    p->ustack_npage = 1;
    p->mmap = 0;
    p->frame->regs.epc = USER_ENTRY;
    p->frame->regs.x[2] = USER_STACK_TOP;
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
