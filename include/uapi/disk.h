#ifndef UAPI_DISK_H
#define UAPI_DISK_H

#include <stdint.h>

#define BLOCK_SIZE 4096U
#define SECTOR_SIZE 512U
#define FS_MAGIC 0x12341234U
#define BIT_PER_BLOCK (8U * BLOCK_SIZE)
#define INODE_PER_BLOCK 64U

struct superblock {
    uint32_t magic, block_size, total_blocks, total_inodes;
    uint32_t inode_bitmap_first, inode_bitmap_blocks;
    uint32_t inode_first, inode_blocks;
    uint32_t data_bitmap_first, data_bitmap_blocks;
    uint32_t data_first, data_blocks;
};

_Static_assert(sizeof(struct superblock) == 48, "on-disk superblock layout");

#endif
