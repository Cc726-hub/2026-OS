#include "lab5_test.h"

#if LAB5_TEST
#include "boot.h"
#include "param.h"
#include "printf.h"
#include "proc.h"
#include "riscv.h"
#include "string.h"

static void
check(bool ok, const char *message)
{
    if (!ok)
        panic(message);
}

static mmap_region_t *borrowed[N_MMAP];
static unsigned pool_phase, pool_ready, pool_done;

void
lab5_test_pool(void)
{
    unsigned hart = (unsigned)r_tp();
    for (unsigned i = hart - FIRST_HART; i < N_MMAP; i += NCPU - FIRST_HART)
        check((borrowed[i] = mmap_region_alloc()) != 0, "lab5 pool: missing node");
    __atomic_add_fetch(&pool_ready, 1, __ATOMIC_ACQ_REL);
    if (hart == boot_hart) {
        while (__atomic_load_n(&pool_ready, __ATOMIC_ACQUIRE) != NCPU - FIRST_HART) {}
        check(!mmap_region_alloc(), "lab5 pool: capacity");
        for (unsigned i = 0; i < N_MMAP; i++)
            for (unsigned j = 0; j < i; j++)
                check(borrowed[i] != borrowed[j], "lab5 pool: duplicate node");
        __atomic_store_n(&pool_phase, 1, __ATOMIC_RELEASE);
    }
    while (!__atomic_load_n(&pool_phase, __ATOMIC_ACQUIRE)) {}
    for (unsigned i = hart - FIRST_HART; i < N_MMAP; i += NCPU - FIRST_HART)
        mmap_region_free(borrowed[i]);
    __atomic_add_fetch(&pool_done, 1, __ATOMIC_ACQ_REL);
    if (hart == boot_hart) {
        while (__atomic_load_n(&pool_done, __ATOMIC_ACQUIRE) != NCPU - FIRST_HART) {}
        for (unsigned i = 0; i < N_MMAP; i++)
            check((borrowed[i] = mmap_region_alloc()) != 0, "lab5 pool: lost node");
        for (unsigned i = 0; i < N_MMAP; i++)
            mmap_region_free(borrowed[i]);
        printf("LAB5 node pool PASS (%d harts)\n", NCPU - FIRST_HART);
    }
}

static pte_t
leaf(pgtbl_t root, uint64 va)
{
    pte_t *pte = vm_getpte(root, va, false);
    return pte ? *pte : 0;
}

static page_node_t *
hold_pages(bool kernel, uint32 leave)
{
    uint32 count = pmem_available(kernel);
    page_node_t *head = 0;
    while (count > leave) {
        page_node_t *page = pmem_alloc(kernel);
        page->next = head;
        head = page;
        count--;
    }
    return head;
}

static void
release_pages(page_node_t *head, bool kernel)
{
    while (head) {
        page_node_t *next = head->next;
        pmem_free((uint64)head, kernel);
        head = next;
    }
}

static void
test_oom(proc_t *p, pgtbl_t dest)
{
    uint64 addr = MMAP_BEGIN + PAGE_SIZE;
    uint32 tables = pmem_available(true);
    page_node_t *held = hold_pages(false, 1);
    check(uvm_brk(p, USER_HEAP_BASE + 2 * PAGE_SIZE) == -1 &&
          p->heap_top == USER_HEAP_BASE && !leaf(p->pgtbl, USER_HEAP_BASE),
          "lab5 OOM: heap rollback");
    check(uvm_ustack_grow(p, USER_STACK_TOP - 3 * PAGE_SIZE) == -1 &&
          p->ustack_npage == 1 && !leaf(p->pgtbl, USER_STACK_TOP - 3 * PAGE_SIZE),
          "lab5 OOM: stack rollback");
    check(!uvm_mmap(p, addr, 2, PTE_R | PTE_W) && !p->mmap && !leaf(p->pgtbl, addr),
          "lab5 OOM: mmap rollback");
    pte_t frame = leaf(dest, TRAPFRAME);
    check(uvm_copy_pgtbl(p->pgtbl, dest) == -1 && leaf(dest, TRAPFRAME) == frame &&
          !leaf(dest, USER_ENTRY) && pmem_available(false) == 1 &&
          pmem_available(true) == tables, "lab5 OOM: copy rollback");
    release_pages(held, false);

    uint32 user_pages = pmem_available(false);
    held = hold_pages(true, 1);
    /* The requested range straddles a 2 MiB page-table boundary. */
    check(!uvm_mmap(p, addr, 2, PTE_R | PTE_W) && !p->mmap && !leaf(p->pgtbl, addr) &&
          pmem_available(true) == 1 && pmem_available(false) == user_pages,
          "lab5 OOM: page-table rollback");
    check(uvm_copy_pgtbl(p->pgtbl, dest) == -1 && !leaf(dest, USER_ENTRY) &&
          leaf(dest, TRAPFRAME) == frame && pmem_available(true) == 1 &&
          pmem_available(false) == user_pages, "lab5 OOM: intermediate table rollback");
    release_pages(held, true);
    printf("LAB5 page allocation rollback PASS\n");
}

static void
test_regions(proc_t *p)
{
    uint64 base = MMAP_BEGIN;
    check(uvm_mmap(p, base, 3, PTE_R) == base &&
          uvm_mmap(p, base + 3 * PAGE_SIZE, 1, PTE_R | PTE_W) == base + 3 * PAGE_SIZE &&
          p->mmap->npages == 3 && p->mmap->next, "lab5 mmap: permission boundary");

    for (unsigned i = 0; i < N_MMAP - 2; i++)
        check((borrowed[i] = mmap_region_alloc()) != 0, "lab5 mmap: reserve nodes");
    check(uvm_munmap(p, base + PAGE_SIZE, 1) == -1 &&
          p->mmap->npages == 3 && leaf(p->pgtbl, base + PAGE_SIZE),
          "lab5 mmap: split rollback");
    check(!uvm_mmap(p, base + 5 * PAGE_SIZE, 1, PTE_R), "lab5 mmap: node exhaustion");
    check(uvm_mmap(p, base + 4 * PAGE_SIZE, 1, PTE_R | PTE_W) == base + 4 * PAGE_SIZE,
          "lab5 mmap: merge with no free node");
    for (unsigned i = 0; i < N_MMAP - 2; i++)
        mmap_region_free(borrowed[i]);
    check(uvm_munmap(p, base + 2 * PAGE_SIZE, 2) == 0 && p->mmap->npages == 2 &&
          p->mmap->next->begin == base + 4 * PAGE_SIZE, "lab5 mmap: cross-node cut");
    check(uvm_munmap(p, base, 5) == -1 && leaf(p->pgtbl, base),
          "lab5 mmap: hole rollback");
    printf("LAB5 mmap metadata PASS\n");
}

void
lab5_test_vm(void)
{
    uint32 kernel_pages = pmem_available(true), user_pages = pmem_available(false);
    uint64 frame1 = (uint64)pmem_alloc(true), frame2 = (uint64)pmem_alloc(true);
    proc_t p = {.pgtbl = proc_pgtbl_init(frame1), .heap_top = USER_HEAP_BASE, .ustack_npage = 1};
    pgtbl_t dest = proc_pgtbl_init(frame2);
    check(p.pgtbl && dest &&
          uvm_alloc_pages(p.pgtbl, USER_ENTRY, USER_HEAP_BASE, PTE_R | PTE_X) &&
          uvm_alloc_pages(p.pgtbl, USER_STACK_TOP - PAGE_SIZE, USER_STACK_TOP, PTE_R | PTE_W),
          "lab5 VM: setup");
    test_oom(&p, dest);
    test_regions(&p);
    check(!uvm_brk(&p, USER_HEAP_BASE + PAGE_SIZE) &&
          !uvm_ustack_grow(&p, USER_STACK_TOP - 4 * PAGE_SIZE),
          "lab5 VM: source heap/stack");

    uint64 edge = USER_HEAP_BASE + PAGE_SIZE - 4;
    char buffer[4] = {0};
    check(uvm_copyout(p.pgtbl, edge, "abc", 4) == 0 &&
          uvm_copyin_str(p.pgtbl, buffer, edge, 4) == 0 && buffer[2] == 'c' &&
          uvm_copyin_str(p.pgtbl, buffer, edge, 3) == -1 &&
          uvm_copyin_str(p.pgtbl, buffer, edge, 0) == -1 &&
          uvm_copyin(p.pgtbl, buffer, -1UL, 0) == 0 &&
          uvm_copyin(p.pgtbl, buffer, edge + 1, 4) == -1 &&
          uvm_copyout(p.pgtbl, USER_ENTRY, buffer, 1) == -1 &&
          uvm_copyin(p.pgtbl, buffer, TRAPFRAME, 1) == -1,
          "lab5 VM: copy bounds/permissions");

    check(uvm_copy_pgtbl(p.pgtbl, dest) == 0 &&
          PTE_TO_PA(leaf(dest, TRAPFRAME)) == frame2 &&
          PTE_TO_PA(leaf(dest, TRAMPOLINE)) == (uint64)trampoline,
          "lab5 VM: copy/special pages");
    const uint64 addresses[] = {USER_ENTRY, USER_HEAP_BASE, MMAP_BEGIN,
                                MMAP_BEGIN + 4 * PAGE_SIZE, USER_STACK_TOP - 4 * PAGE_SIZE};
    for (unsigned i = 0; i < sizeof(addresses) / sizeof(addresses[0]); i++) {
        pte_t a = leaf(p.pgtbl, addresses[i]), b = leaf(dest, addresses[i]);
        check((a & PTE_V) && (a & 1023) == (b & 1023) && PTE_TO_PA(a) != PTE_TO_PA(b),
              "lab5 VM: independent leaf and flags");
    }
    check(uvm_copyout(p.pgtbl, edge, "xyz", 4) == 0 &&
          uvm_copyin_str(dest, buffer, edge, 4) == 0 && buffer[0] == 'a' && buffer[2] == 'c',
          "lab5 VM: independent contents");
    check(uvm_munmap(&p, MMAP_BEGIN, 2) == 0 &&
          uvm_munmap(&p, MMAP_BEGIN + 4 * PAGE_SIZE, 1) == 0 && !p.mmap,
          "lab5 VM: release nodes");
    uvm_destroy_pgtbl(dest);
    uvm_destroy_pgtbl(p.pgtbl);
    pmem_free(frame2, true);
    pmem_free(frame1, true);
    check(pmem_available(true) == kernel_pages && pmem_available(false) == user_pages,
          "lab5 VM: leaked pages");
    printf("LAB5 page table copy/destroy PASS\n");
}
#endif
