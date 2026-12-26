#ifndef KERNEL_INODE_H
#define KERNEL_INODE_H

#if LAB8
#include "fs.h"
#include <uapi/fs.h>

#define N_INODE_CACHE 64

typedef struct inode_disk {
    uint16_t type, major, minor, nlink;
    uint32 size;
    uint32 index[INODE_INDEX_3];
} inode_disk_t;

typedef struct inode {
    inode_disk_t disk_info;
    sleeplock_t slk;
    uint32 inode_num, ref;
    bool valid_info;
    bool retired;
} inode_t;

/* Cache operations return unlocked references. Data and directory operations
   require a locked inode. Drop each reference with inode_put after unlocking. */
void inode_init(void);
inode_t *inode_get(uint32 inode_num);
inode_t *inode_create(uint16_t type, uint16_t major, uint16_t minor);
inode_t *inode_dup(inode_t *ip);
void inode_lock(inode_t *ip);
void inode_unlock(inode_t *ip);
void inode_put(inode_t *ip);
void inode_delete(inode_t *ip);
void inode_rw(inode_t *ip, bool write);
uint32 inode_read_data(inode_t *ip, uint32 offset, uint32 len, void *dst, bool user);
uint32 inode_write_data(inode_t *ip, uint32 offset, uint32 len, const void *src, bool user);
void inode_print(inode_t *ip, const char *name);

uint32 dentry_search(inode_t *ip, const char *name);
uint32 dentry_create(inode_t *ip, uint32 inode_num, const char *name);
uint32 dentry_delete(inode_t *ip, const char *name);
void dentry_print(inode_t *ip);
inode_t *path_to_inode(const char *path);
inode_t *path_to_parent_inode(const char *path, char *name);

#if LAB9
uint32 dentry_search_number(inode_t *ip, uint32 number, char *name);
long dentry_transmit(inode_t *ip, uint64 dst, uint32 len, bool user);
void path_init(void);
int inode_to_path(inode_t *ip, char *path, size_t len);
inode_t *path_create(const char *path, uint16_t type, uint16_t major, uint16_t minor);
int path_link(const char *old_path, const char *new_path);
int path_unlink(const char *path);
#endif

bool bitmap_inode_used(uint32 number);
void lab8_test(void);

static inline uint32
fs_load32(const uint8 *p)
{
    return (uint32)p[0] | (uint32)p[1] << 8 |
           (uint32)p[2] << 16 | (uint32)p[3] << 24;
}

static inline void
fs_store32(uint8 *p, uint32 value)
{
    for (unsigned i = 0; i < 4; i++)
        p[i] = value >> (8 * i);
}

static inline bool
fs_data_block(uint32 block)
{
    return block >= sb.data_first && block < sb.total_blocks;
}
#endif
#endif
