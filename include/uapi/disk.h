#ifndef UAPI_DISK_H
#define UAPI_DISK_H

#include <stdint.h>

#define BLOCK_SIZE 4096U
#define SECTOR_SIZE 512U
#define FS_MAGIC 0x12341234U
#define BIT_PER_BLOCK (8U * BLOCK_SIZE)
#define DISK_INODE_SIZE 64U
#define INODE_PER_BLOCK (BLOCK_SIZE / DISK_INODE_SIZE)

#define ROOT_INODE 0U
#define INVALID_INODE_NUM UINT32_MAX
#define INODE_TYPE_DATA 0U
#define INODE_TYPE_DIR 1U
#define INODE_TYPE_DEVICE 2U
#define INODE_MAJOR_DEFAULT 1U
#define INODE_MINOR_DEFAULT 1U
#define INODE_INDEX_1 10U
#define INODE_INDEX_2 12U
#define INODE_INDEX_3 13U
#define INODE_INDEX_ENTRIES (BLOCK_SIZE / 4U)
#define INODE_BLOCK_INDEX_1 INODE_INDEX_1
#define INODE_BLOCK_INDEX_2 (INODE_INDEX_1 + 2 * INODE_INDEX_ENTRIES)
#define INODE_BLOCK_INDEX_3 (INODE_BLOCK_INDEX_2 + INODE_INDEX_ENTRIES * INODE_INDEX_ENTRIES)
#define INODE_MAX_SIZE UINT32_MAX
#define MAXLEN_FILENAME 60U
#define DISK_DENTRY_SIZE 64U
#define DENTRY_PER_BLOCK (BLOCK_SIZE / DISK_DENTRY_SIZE)

struct superblock {
    uint32_t magic, block_size, total_blocks, total_inodes;
    uint32_t inode_bitmap_first, inode_bitmap_blocks;
    uint32_t inode_first, inode_blocks;
    uint32_t data_bitmap_first, data_bitmap_blocks;
    uint32_t data_first, data_blocks;
};

_Static_assert(sizeof(struct superblock) == 48, "on-disk superblock layout");

#endif
