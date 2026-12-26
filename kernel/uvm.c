#include "proc.h"
#include "printf.h"
#include "string.h"

_Static_assert(PAGE_SIZE == USER_PAGE_SIZE && VA_MAX == USER_VA_MAX,
               "user/kernel virtual address layout");

static uint8 *
user_pointer(pgtbl_t root, uint64 va, uint64 perm)
{
    if (va >= VA_MAX)
        return 0;
    pte_t *pte = vm_getpte(root, va, false);
    uint64 needed = PTE_V | PTE_U | perm;
    if (!pte || (*pte & needed) != needed)
        return 0;
    return (uint8 *)(PTE_TO_PA(*pte) + va % PAGE_SIZE);
}

static uint64
page_chunk(uint64 va, uint64 remaining)
{
    uint64 available = PAGE_SIZE - va % PAGE_SIZE;
    return available < remaining ? available : remaining;
}

int
uvm_copyin(pgtbl_t root, void *dst, uint64 src, uint32 len)
{
    if (len && (src >= VA_MAX || len > VA_MAX - src))
        return -1;
    for (uint64 offset = 0; offset < len;) {
        uint8 *page = user_pointer(root, src + offset, PTE_R);
        if (!page)
            return -1;
        uint64 bytes = page_chunk(src + offset, len - offset);
        memcpy((uint8 *)dst + offset, page, bytes);
        offset += bytes;
    }
    return 0;
}

int
uvm_copyout(pgtbl_t root, uint64 dst, const void *src, uint32 len)
{
    if (len && (dst >= VA_MAX || len > VA_MAX - dst))
        return -1;
    for (uint64 offset = 0; offset < len;) {
        uint8 *page = user_pointer(root, dst + offset, PTE_W);
        if (!page)
            return -1;
        uint64 bytes = page_chunk(dst + offset, len - offset);
        memcpy(page, (const uint8 *)src + offset, bytes);
        offset += bytes;
    }
    return 0;
}

int
uvm_copyin_str(pgtbl_t root, char *dst, uint64 src, uint32 maxlen)
{
    for (uint64 offset = 0; offset < maxlen;) {
        uint8 *page = user_pointer(root, src, PTE_R);
        if (!page)
            return -1;
        uint64 bytes = page_chunk(src, maxlen - offset);
        for (uint64 i = 0; i < bytes; i++) {
            dst[offset++] = (char)page[i];
            if (!page[i])
                return 0;
        }
        src += bytes;
    }
    return -1;
}

void
uvm_free_pages(pgtbl_t root, uint64 begin, uint64 end)
{
    if (begin == end)
        return;
    vm_unmappages(root, begin, end - begin, true);
    vm_prune_range(root, begin, end);
}

bool
uvm_alloc_pages(pgtbl_t root, uint64 begin, uint64 end, uint64 perm)
{
    for (uint64 va = begin; va < end; va += PAGE_SIZE) {
        void *page = pmem_try_alloc(false);
        if (page && vm_try_mappage(root, va, (uint64)page, perm | PTE_U))
            continue;
        if (page)
            pmem_free((uint64)page, false);
        uvm_free_pages(root, begin, va);
        return false;
    }
    return true;
}

int
uvm_brk(proc_t *p, uint64 top)
{
#if LAB9
    uint64 base = p->heap_base;
#else
    uint64 base = USER_HEAP_BASE;
#endif
    if (top < base || top > MMAP_BEGIN)
        return -1;
    uint64 old = PAGE_UP(p->heap_top);
    uint64 end = PAGE_UP(top);
    if (end > old && !uvm_alloc_pages(p->pgtbl, old, end, PTE_R | PTE_W))
        return -1;
    if (end < old)
        uvm_free_pages(p->pgtbl, end, old);
    p->heap_top = top;
    return 0;
}

int
uvm_ustack_grow(proc_t *p, uint64 fault_addr)
{
    uint64 old = USER_STACK_TOP - p->ustack_npage * PAGE_SIZE;
    if (fault_addr < MMAP_END || fault_addr >= old)
        return -1;
    uint64 begin = PAGE_DOWN(fault_addr);
    if (!uvm_alloc_pages(p->pgtbl, begin, old, PTE_R | PTE_W))
        return -1;
    p->ustack_npage = (USER_STACK_TOP - begin) / PAGE_SIZE;
    return 0;
}

/* A copied table starts with only the caller's own special mappings. */
static bool
release_leaves(pgtbl_t root, unsigned level, bool keep_special)
{
    bool empty = true;
    for (unsigned i = 0; i < 512; i++) {
        pte_t pte = root[i];
        if (!(pte & PTE_V))
            continue;
        uint64 pa = PTE_TO_PA(pte);
        if (level) {
            if (pte & (PTE_R | PTE_W | PTE_X))
                panic("uvm: unexpected huge page");
            if (!release_leaves((pgtbl_t)pa, level - 1, keep_special)) {
                empty = false;
                continue;
            }
            pmem_free(pa, true);
        } else if (pte & PTE_U) {
            pmem_free(pa, false);
        } else if (keep_special) {
            empty = false;
            continue;
        }
        root[i] = 0;
    }
    return empty;
}

void
uvm_destroy_pgtbl(pgtbl_t root)
{
    release_leaves(root, 2, false);
    pmem_free((uint64)root, true);
}

static bool
copy_level(pgtbl_t source, pgtbl_t dest, unsigned level, uint64 base)
{
    for (unsigned i = 0; i < 512; i++) {
        pte_t pte = source[i];
        if (!(pte & PTE_V))
            continue;
        uint64 va = base + ((uint64)i << (12 + 9 * level));
        uint64 pa = PTE_TO_PA(pte);
        if (level) {
            if (pte & (PTE_R | PTE_W | PTE_X))
                panic("uvm_copy: unexpected huge page");
            if (!copy_level((pgtbl_t)pa, dest, level - 1, va))
                return false;
        } else if (pte & PTE_U) {
            void *page = pmem_try_alloc(false);
            if (!page)
                return false;
            uint64 perm = pte & (PTE_R | PTE_W | PTE_X | PTE_U | PTE_G);
            if (!vm_try_mappage(dest, va, (uint64)page, perm)) {
                pmem_free((uint64)page, false);
                return false;
            }
            memcpy(page, (const void *)pa, PAGE_SIZE);
        }
    }
    return true;
}

int
uvm_copy_pgtbl(pgtbl_t old, pgtbl_t new)
{
    if (copy_level(old, new, 2, 0))
        return 0;
    release_leaves(new, 2, true);
    return -1;
}
