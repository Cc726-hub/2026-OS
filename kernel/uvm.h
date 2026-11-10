#ifndef KERNEL_UVM_H
#define KERNEL_UVM_H

#include "mem.h"
#include <uapi/vm.h>

#define N_MMAP 256

typedef struct mmap_region {
    uint64 begin;
    uint32 npages;
    uint64 perm;
    struct mmap_region *next;
} mmap_region_t;

struct proc;
void mmap_init(void);
mmap_region_t *mmap_region_alloc(void);
void mmap_region_free(mmap_region_t *region);
uint64 uvm_mmap(struct proc *p, uint64 begin, uint32 npages, uint64 perm);
int uvm_munmap(struct proc *p, uint64 begin, uint32 npages);

int uvm_copyin(pgtbl_t root, void *dst, uint64 src, uint32 len);
int uvm_copyout(pgtbl_t root, uint64 dst, const void *src, uint32 len);
int uvm_copyin_str(pgtbl_t root, char *dst, uint64 src, uint32 maxlen);
bool uvm_alloc_pages(pgtbl_t root, uint64 begin, uint64 end, uint64 perm);
void uvm_free_pages(pgtbl_t root, uint64 begin, uint64 end);
int uvm_brk(struct proc *p, uint64 top);
int uvm_ustack_grow(struct proc *p, uint64 fault_addr);
int uvm_copy_pgtbl(pgtbl_t old, pgtbl_t new);
void uvm_destroy_pgtbl(pgtbl_t root);

#endif
