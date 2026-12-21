#include "lab4_test.h"
#if LAB4_TEST
#include "boot.h"
#include "memlayout.h"
#include "printf.h"
#include "riscv.h"
#include "syscall.h"

static uint64 user_timers, user_external, hello_count;

static void check(bool ok, const char *message)
{
    if (!ok) panic(message);
}

static pte_t leaf(pgtbl_t root, uint64 va)
{
    pte_t *pte = vm_getpte(root, va, false);
    return pte ? *pte : 0;
}

void
lab4_test_process(proc_t *p)
{
    /* Only the test image uses rdtime to wait for real U-mode interrupts. */
    __asm__ volatile("csrw scounteren, %0" : : "r"(2UL) : "memory");
    uint64 mask = PTE_V | PTE_R | PTE_W | PTE_X | PTE_U;
    check((leaf(p->pgtbl, USER_ENTRY) & mask) == (PTE_V | PTE_R | PTE_X | PTE_U),
          "test: image flags");
    check((leaf(p->pgtbl, USER_STACK_TOP - PAGE_SIZE) & mask) ==
          (PTE_V | PTE_R | PTE_W | PTE_U), "test: user stack flags");
    check((leaf(p->pgtbl, TRAPFRAME) & mask) == (PTE_V | PTE_R | PTE_W),
          "test: frame flags");
    pte_t user_tramp = leaf(p->pgtbl, TRAMPOLINE);
    pte_t kernel_tramp = leaf(kernel_pgtbl, TRAMPOLINE);
    check(user_tramp == kernel_tramp && (user_tramp & mask) == (PTE_V | PTE_R | PTE_X),
          "test: trampoline mismatch");
    check(PTE_TO_PA(leaf(p->pgtbl, TRAPFRAME)) == (uint64)p->frame,
          "test: frame physical mapping");
    check(!(leaf(p->pgtbl, 0) & PTE_V) &&
          !(leaf(p->pgtbl, (uint64)_kernel_start) & PTE_V) &&
          !(leaf(p->pgtbl, UART_BASE) & PTE_V) &&
          !(leaf(p->pgtbl, PLIC_BASE) & PTE_V) &&
          !(leaf(p->pgtbl, KSTACK(0)) & PTE_V), "test: kernel exposed to user");
    check(!(leaf(kernel_pgtbl, KSTACK(0) - PAGE_SIZE) & PTE_V),
          "test: missing kernel stack guard");
    check((leaf(kernel_pgtbl, KSTACK(0)) & mask) == (PTE_V | PTE_R | PTE_W),
          "test: kernel stack flags");
    check(p->frame->regs.x[2] % 16 == 0 && p->context.sp % 16 == 0,
          "test: unaligned stack");
    check(p->heap_top == 0x2000 && p->ustack_npage == 1,
          "test: PCB initial state");
    printf("LAB4 mappings PASS: isolated user table, shared trampoline, guarded kernel stack\n");
}

void
lab4_test_trap(proc_t *p, uint64 cause)
{
    check(r_tp() == boot_hart && r_satp() == MAKE_SATP(kernel_pgtbl),
          "test: wrong hart or kernel satp");
    uint64 sp;
    __asm__ volatile("mv %0, sp" : "=r"(sp));
    check(sp >= p->kstack && sp < p->kstack + PAGE_SIZE && sp % 16 == 0,
          "test: not on process kernel stack");
    check(!(p->frame->regs.status & SSTATUS_SPP), "test: trap was not from user");
    if (cause == (SCAUSE_INTERRUPT | IRQ_S_TIMER)) {
        if (++user_timers == 5)
            printf("LAB4 user timer PASS count=5\n");
    }
    if (cause == (SCAUSE_INTERRUPT | IRQ_S_EXTERNAL) && ++user_external == 1)
        printf("LAB4 user external PASS\n");
    if (cause != 8) return;
    syscall_args_t request = arch_syscall_decode(&p->frame->regs);
    if (request.number == 0x7001) {
        for (unsigned reg = 1; reg < 32; reg++) {
            if (reg == 2 || reg == 17 || reg == 31) continue;
            check(p->frame->regs.x[reg] == 0x100UL + reg,
                  "test: integer frame lost at ecall");
        }
        check(p->frame->regs.x[31] == p->frame->regs.x[2], "test: user stack changed");
        printf("LAB4 ecall frame PASS: all integer registers, gp/tp and ABI args\n");
    } else if (request.number == 0x7002) {
        check(request.args[0] == 0 && user_timers >= 5,
              "test: user register/BSS/data checks failed");
        printf("LAB4 user registers PASS: ecall returns -1, timer preserves context\n");
    } else if (request.number == 0x7003) {
        check(request.args[0] == 0 && hello_count == 2,
              "test: hello result/count");
        printf("LAB4 TEST PASS hart=%d: two hello returns are zero\n", (int)r_tp());
    } else if (request.number == 0) {
        hello_count++;
    }
}
#endif
