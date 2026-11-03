#include "boot.h"
#include "param.h"
#include "printf.h"
#include "proc.h"
#include "riscv.h"
#include "lab4_test.h"

proc_t proczero;
static proc_t *current[NCPU];
static context_t boot_context[NCPU];

proc_t *myproc(void) { return current[r_tp()]; }
void set_current(proc_t *p) { current[r_tp()] = p; }

pgtbl_t
proc_pgtbl_init(uint64 frame_pa)
{
    pgtbl_t root = pmem_alloc(true);
    vm_mappages(root, TRAMPOLINE, (uint64)trampoline, PAGE_SIZE, PTE_R | PTE_X);
    vm_mappages(root, TRAPFRAME, frame_pa, PAGE_SIZE, PTE_R | PTE_W);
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
    p->frame = pmem_alloc(true);
    p->pgtbl = proc_pgtbl_init((uint64)p->frame);
    uint8 *image = pmem_alloc(false);
    for (uint64 i = 0; i < size; i++)
        image[i] = user_image_start[i];
    vm_mappages(p->pgtbl, USER_ENTRY, (uint64)image, PAGE_SIZE,
                PTE_R | PTE_W | PTE_X | PTE_U);
    uint64 stack = (uint64)pmem_alloc(false);
    vm_mappages(p->pgtbl, USER_STACK_TOP - PAGE_SIZE, stack, PAGE_SIZE,
                PTE_R | PTE_W | PTE_U);
    p->heap_top = USER_ENTRY + PAGE_SIZE;
    p->ustack_npage = 1;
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
