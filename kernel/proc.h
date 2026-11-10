#ifndef KERNEL_PROC_H
#define KERNEL_PROC_H
#include "context.h"
#include "uvm.h"

#define USER_ENTRY 0x1000UL
#define USER_HEAP_BASE (USER_ENTRY + PAGE_SIZE)
#define TRAMPOLINE (VA_MAX - PAGE_SIZE)
#define TRAPFRAME (TRAMPOLINE - PAGE_SIZE)
#define USER_STACK_TOP TRAPFRAME
#define KSTACK(id) (TRAPFRAME - ((uint64)(id) + 1) * 2 * PAGE_SIZE)

/* User traps share the integer prefix with Lab 3's kernel trap frame. */
typedef struct { uint64 x[32], epc, status; } user_regs_t;
typedef struct {
    user_regs_t regs;
    uint64 kernel_satp, kernel_sp, kernel_entry, kernel_hart;
} user_frame_t;
_Static_assert(offsetof(user_frame_t, regs.epc) == 256, "user PC offset");
_Static_assert(offsetof(user_frame_t, regs.status) == 264, "user status offset");
_Static_assert(offsetof(user_frame_t, kernel_satp) == 272, "user satp offset");
_Static_assert(offsetof(user_frame_t, kernel_sp) == 280, "user kernel sp offset");
_Static_assert(offsetof(user_frame_t, kernel_entry) == 288, "user entry offset");
_Static_assert(offsetof(user_frame_t, kernel_hart) == 296, "user hart offset");
_Static_assert(sizeof(user_frame_t) == 304, "user frame size");

typedef enum { UNUSED, RUNNING, FAULTED } proc_state_t;
typedef struct proc {
    int pid;
    proc_state_t state;
    pgtbl_t pgtbl;
    uint64 heap_top, ustack_npage;
    mmap_region_t *mmap;
    user_frame_t *frame;
    uint64 kstack;
    context_t context;
} proc_t;
extern proc_t proczero;
proc_t *myproc(void);
void set_current(proc_t *p);
pgtbl_t proc_pgtbl_init(uint64 frame_pa);
void proc_make_first(void);
void enter_user(void) __attribute__((noreturn));
void user_trap(void) __attribute__((noreturn));
extern char trampoline[], user_vector[], user_return[];
extern uint8 user_image_start[], user_image_end[];
#endif
