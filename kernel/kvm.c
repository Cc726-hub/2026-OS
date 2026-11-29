#include "mem.h"
#include "memlayout.h"
#include "printf.h"
#include "riscv.h"
#include "proc.h"

pgtbl_t kernel_pgtbl;

static pte_t *
walk(pgtbl_t root, uint64 va, unsigned level, bool alloc)
{
    pte_t *pte = &root[VPN(va, level)];
    if (level == 0)
        return pte;
    if (*pte & PTE_V) {
        if (*pte & (PTE_R | PTE_W | PTE_X))
            panic("vm_getpte: unexpected huge page");
        return walk((pgtbl_t)PTE_TO_PA(*pte), va, level - 1, alloc);
    }
    if (!alloc)
        return 0;
    pgtbl_t child = pmem_try_alloc(true);
    if (!child)
        return 0;
    pte_t *leaf = walk(child, va, level - 1, true);
    if (leaf)
        *pte = PA_TO_PTE(child) | PTE_V;
    else
        pmem_free((uint64)child, true);
    return leaf;
}

pte_t *
vm_getpte(pgtbl_t root, uint64 va, bool alloc)
{
#if LAB7
    if (!root && !alloc)
        root = kernel_pgtbl;
#endif
    if (!root || (uint64)root % PAGE_SIZE || va >= VA_MAX)
        panic("vm_getpte: invalid root or VA");
    return walk(root, va, 2, alloc);
}

/* Return the rounded coverage without ever adding an unchecked length. */
static uint64
mapping_size(uint64 va, uint64 len)
{
    if (va % PAGE_SIZE || va >= VA_MAX || len == 0 || len > VA_MAX - va)
        panic("vm range: invalid VA or length");
    return PAGE_UP(len);
}

bool
vm_try_mappage(pgtbl_t root, uint64 va, uint64 pa, uint64 perm)
{
    uint64 allowed = PTE_R | PTE_W | PTE_X | PTE_U | PTE_G | PTE_A | PTE_D;
    if (va % PAGE_SIZE || pa % PAGE_SIZE || pa >= PA_MAX)
        panic("vm_mappages: invalid page address");
    if ((perm & ~allowed) || !(perm & (PTE_R | PTE_X)) ||
        ((perm & PTE_W) && !(perm & PTE_R)))
        panic("vm_mappages: invalid permissions");
    pte_t *pte = vm_getpte(root, va, true);
    if (!pte)
        return false;
    if ((*pte & PTE_V) && (!(*pte & (PTE_R | PTE_X)) || PTE_TO_PA(*pte) != pa))
        panic("vm_mappages: remap to different PA");
    *pte = PA_TO_PTE(pa) | perm | PTE_V | PTE_A | PTE_D;
    return true;
}

void
vm_mappages(pgtbl_t root, uint64 va, uint64 pa, uint64 len, uint64 perm)
{
    uint64 size = mapping_size(va, len);
    if (pa >= PA_MAX || size > PA_MAX - pa)
        panic("vm_mappages: invalid PA range");
    for (uint64 offset = 0; offset < size; offset += PAGE_SIZE)
        if (!vm_try_mappage(root, va + offset, pa + offset, perm))
            panic("vm_mappages: kernel pool exhausted");
    /* Local TLB only. Callers must arrange remote shootdowns if shared
       active page tables are ever modified while other harts use them. */
    sfence_vma();
}

/* Visit only the branches touched by an unmap in an inactive user table. */
static bool
prune(pgtbl_t root, unsigned level, uint64 begin, uint64 end)
{
    if (level) {
        uint64 span = 1UL << (12 + 9 * level);
        for (uint64 va = begin; va < end;) {
            pte_t *pte = &root[VPN(va, level)];
            uint64 next = (va & ~(span - 1)) + span;
            uint64 limit = next < end ? next : end;
            if (*pte & PTE_V) {
                pgtbl_t child = (pgtbl_t)PTE_TO_PA(*pte);
                if (prune(child, level - 1, va, limit)) {
                    *pte = 0;
                    pmem_free((uint64)child, true);
                }
            }
            va = limit;
        }
    }
    for (unsigned i = 0; i < 512; i++)
        if (root[i] & PTE_V)
            return false;
    return true;
}

void
vm_prune_range(pgtbl_t root, uint64 begin, uint64 end)
{
    (void)prune(root, 2, begin, end);
}

void
vm_unmappages(pgtbl_t root, uint64 va, uint64 len, bool free_pages)
{
    uint64 size = mapping_size(va, len);
    for (uint64 offset = 0; offset < size; offset += PAGE_SIZE) {
        pte_t *pte = vm_getpte(root, va + offset, false);
        if (pte == 0 || !(*pte & PTE_V) || !(*pte & (PTE_R | PTE_X)))
            panic("vm_unmappages: missing leaf");
        uint64 pa = PTE_TO_PA(*pte);
        *pte = 0;
        sfence_vma();
        if (free_pages)
            pmem_free(pa, false);
    }
}

static void
free_level(pgtbl_t root, int level)
{
    for (unsigned i = 0; i < 512; i++) {
        if (!(root[i] & PTE_V))
            continue;
        if (level == 0 || (root[i] & (PTE_R | PTE_W | PTE_X)))
            panic("vm_freewalk: leaf still mapped");
        free_level((pgtbl_t)PTE_TO_PA(root[i]), level - 1);
        root[i] = 0;
    }
    pmem_free((uint64)root, true);
}

void
vm_freewalk(pgtbl_t root)
{
    /* Only for an inactive table whose leaves have already been removed. */
    free_level(root, 2);
}

void
kvm_init(void)
{
    if (kernel_pgtbl != 0)
        panic("kvm_init: already initialized");
    kernel_pgtbl = pmem_alloc(true);
    vm_mappages(kernel_pgtbl, UART_BASE, UART_BASE, PAGE_SIZE, PTE_R | PTE_W);
    vm_mappages(kernel_pgtbl, PLIC_BASE, PLIC_BASE, PLIC_SIZE, PTE_R | PTE_W);
#if LAB7
    vm_mappages(kernel_pgtbl, DISK_BASE, DISK_BASE, PAGE_SIZE, PTE_R | PTE_W);
#endif
    uint64 begin = (uint64)_kernel_start;
    vm_mappages(kernel_pgtbl, begin, begin, (uint64)text_end - begin, PTE_R | PTE_X);
    begin = (uint64)text_end;
    vm_mappages(kernel_pgtbl, begin, begin, (uint64)rodata_end - begin, PTE_R);
    begin = (uint64)rodata_end;
    vm_mappages(kernel_pgtbl, begin, begin, DRAM_END - begin, PTE_R | PTE_W);
    vm_mappages(kernel_pgtbl, TRAMPOLINE, (uint64)trampoline, PAGE_SIZE, PTE_R | PTE_X);
    for (unsigned i = 0; i < (LAB6 ? N_PROC : 1); i++) {
        uint64 stack_pa = (uint64)pmem_alloc(true);
        vm_mappages(kernel_pgtbl, KSTACK(i), stack_pa, PAGE_SIZE, PTE_R | PTE_W);
    }
}

void
kvm_inithart(void)
{
    if (kernel_pgtbl == 0)
        panic("kvm_inithart: missing root");
    sfence_vma();
    w_satp((8UL << 60) | ((uint64)kernel_pgtbl >> 12));
    sfence_vma();
}

static void
print_level(pgtbl_t root, unsigned level)
{
    for (unsigned i = 0; i < 512; i++) {
        pte_t pte = root[i];
        if (!(pte & PTE_V))
            continue;
        for (unsigned n = level; n < 3; n++)
            printf(".. ");
        printf("level=%d index=%d pa=%p flags=%x\n", (int)level, (int)i,
               (void *)PTE_TO_PA(pte), (unsigned)(pte & 1023));
        if (level && !(pte & (PTE_R | PTE_W | PTE_X)))
            print_level((pgtbl_t)PTE_TO_PA(pte), level - 1);
    }
}

void
vm_print(pgtbl_t root)
{
    printf("root pgtbl: pa=%p\n", (void *)root);
    print_level(root, 2);
}
