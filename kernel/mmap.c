#include "proc.h"

typedef struct mmap_node {
    mmap_region_t region;
    struct mmap_node *next;
} mmap_node_t;

static mmap_node_t nodes[N_MMAP];
static mmap_node_t *free_nodes;
static struct spinlock pool_lock;

void
mmap_init(void)
{
    initlock(&pool_lock, "mmap nodes");
    for (unsigned i = N_MMAP; i > 0; i--) {
        nodes[i - 1].next = free_nodes;
        free_nodes = &nodes[i - 1];
    }
}

mmap_region_t *
mmap_region_alloc(void)
{
    acquire(&pool_lock);
    mmap_node_t *node = free_nodes;
    if (node)
        free_nodes = node->next;
    release(&pool_lock);
    if (!node)
        return 0;
    node->region = (mmap_region_t){0};
    return &node->region;
}

void
mmap_region_free(mmap_region_t *region)
{
    mmap_node_t *node = (mmap_node_t *)region;
    acquire(&pool_lock);
    node->next = free_nodes;
    free_nodes = node;
    release(&pool_lock);
}

static uint64
region_end(const mmap_region_t *region)
{
    return region->begin + region->npages * PAGE_SIZE;
}

static bool
mmap_range(uint64 begin, uint64 size)
{
    return begin >= MMAP_BEGIN && begin < MMAP_END && begin % PAGE_SIZE == 0 &&
           size != 0 && size <= MMAP_END - begin;
}

uint64
uvm_mmap(proc_t *p, uint64 begin, uint32 npages, uint64 perm)
{
    uint64 size = npages * PAGE_SIZE;
    if ((perm & ~(PTE_R | PTE_W | PTE_X)) || !(perm & (PTE_R | PTE_X)) ||
        ((perm & PTE_W) && !(perm & PTE_R)))
        return 0;

    mmap_region_t *prev = 0, *next = p->mmap;
    if (begin == 0) {
        begin = MMAP_BEGIN;
        while (next && size > next->begin - begin) {
            begin = region_end(next);
            prev = next;
            next = next->next;
        }
    } else {
        while (next && region_end(next) <= begin) {
            prev = next;
            next = next->next;
        }
    }
    if (!mmap_range(begin, size) || (next && begin + size > next->begin))
        return 0;

    bool join_prev = prev && region_end(prev) == begin && prev->perm == perm;
    bool join_next = next && begin + size == next->begin && next->perm == perm;
    mmap_region_t *node = 0;
    if (!join_prev && !join_next) {
        node = mmap_region_alloc();
        if (!node)
            return 0;
    }
    if (!uvm_alloc_pages(p->pgtbl, begin, begin + size, perm)) {
        if (node)
            mmap_region_free(node);
        return 0;
    }

    if (join_prev) {
        prev->npages += npages;
        if (join_next) {
            prev->npages += next->npages;
            prev->next = next->next;
            mmap_region_free(next);
        }
    } else if (join_next) {
        next->begin = begin;
        next->npages += npages;
    } else {
        *node = (mmap_region_t){.begin = begin, .npages = npages, .perm = perm, .next = next};
        if (prev)
            prev->next = node;
        else
            p->mmap = node;
    }
    return begin;
}

int
uvm_munmap(proc_t *p, uint64 begin, uint32 npages)
{
    uint64 size = npages * PAGE_SIZE;
    if (!mmap_range(begin, size))
        return -1;
    uint64 end = begin + size;
    mmap_region_t **link = &p->mmap;
    while (*link && region_end(*link) <= begin)
        link = &(*link)->next;

    /* Validate the entire range before changing the chain or page table. */
    uint64 covered = begin;
    for (mmap_region_t *node = *link; node && node->begin <= covered; node = node->next) {
        covered = region_end(node);
        if (covered >= end)
            break;
    }
    if (covered < end)
        return -1;

    mmap_region_t *first = *link;
    if (first->begin < begin && end < region_end(first)) {
        mmap_region_t *tail = mmap_region_alloc();
        if (!tail)
            return -1;
        *tail = (mmap_region_t){.begin = end, .npages = (region_end(first) - end) / PAGE_SIZE,
                               .perm = first->perm, .next = first->next};
        first->npages = (begin - first->begin) / PAGE_SIZE;
        first->next = tail;
    } else {
        while (*link && (*link)->begin < end) {
            mmap_region_t *node = *link;
            uint64 limit = region_end(node);
            if (node->begin < begin) {
                node->npages = (begin - node->begin) / PAGE_SIZE;
                link = &node->next;
            } else if (limit > end) {
                node->begin = end;
                node->npages = (limit - end) / PAGE_SIZE;
                break;
            } else {
                *link = node->next;
                mmap_region_free(node);
            }
        }
    }
    uvm_free_pages(p->pgtbl, begin, end);
    return 0;
}
