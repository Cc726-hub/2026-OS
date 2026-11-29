#ifndef KERNEL_DISK_H
#define KERNEL_DISK_H

#if LAB7
#include "proc.h"
#include <uapi/disk.h>

void disk_init(void);
void disk_intr(void);
uint64 disk_blocks(void);
int disk_rw(uint32 block, uint8 *page, bool write);

void fs_init(void);
void fs_release_buffers(proc_t *p);
long bitmap_alloc_block(void);
long bitmap_alloc_inode(void);
long bitmap_free_block(uint64 number);
long bitmap_free_inode(uint64 number);
long fs_show_bitmap(uint64 choice);
long fs_get_block(proc_t *p, uint64 block);
long fs_read_block(proc_t *p, uint64 handle, uint64 dst);
long fs_write_block(proc_t *p, uint64 handle, uint64 src);
long fs_put_block(proc_t *p, uint64 handle);
long fs_show_buffers(void);
long fs_flush_buffers(uint64 count);
#endif

#endif
