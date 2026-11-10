#ifndef UAPI_VM_H
#define UAPI_VM_H

#define USER_PAGE_SIZE 4096UL
#define USER_VA_MAX (1UL << 38)
#define MMAP_END (USER_VA_MAX - (16 * 256 + 2) * USER_PAGE_SIZE)
#define MMAP_BEGIN (MMAP_END - 64 * 256 * USER_PAGE_SIZE)

#endif
