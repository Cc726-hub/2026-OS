#include "disk.h"

#if LAB7
#include "fs.h"
#include "inode.h"
#include "printf.h"
#include "string.h"
#if LAB9
#include "file.h"
#endif

struct superblock sb;

static uint32
count_blocks(uint32 count, uint32 per_block)
{
    return count / per_block + (count % per_block != 0);
}

static void
sb_print(void)
{
    printf("disk layout information:\n");
    printf("superblock: block[0], magic=0x%x\n", sb.magic);
    printf("inode bitmap: block[%d - %d]\n", (int)sb.inode_bitmap_first,
           (int)(sb.inode_first - 1));
    printf("inode region: block[%d - %d]\n", (int)sb.inode_first,
           (int)(sb.data_bitmap_first - 1));
    printf("data bitmap: block[%d - %d]\n", (int)sb.data_bitmap_first,
           (int)(sb.data_first - 1));
    printf("data region: block[%d - %d]\n", (int)sb.data_first, (int)(sb.total_blocks - 1));
    printf("block size = %d Byte, total blocks = %d, total inodes = %d\n",
           (int)sb.block_size, (int)sb.total_blocks, (int)sb.total_inodes);
}

void
fs_init(void)
{
    buffer_init();
    struct buffer *buf = buffer_get(0);
    if (!buf)
        panic("fs: cannot read superblock");
    memcpy(&sb, buf->data, sizeof(sb));
    buffer_put(buf);

    if (sb.magic != FS_MAGIC || sb.block_size != BLOCK_SIZE ||
        !sb.total_inodes || sb.total_inodes > INT32_MAX || !sb.data_blocks ||
        sb.inode_bitmap_first != 1 ||
        sb.inode_bitmap_blocks != count_blocks(sb.total_inodes, BIT_PER_BLOCK) ||
        sb.inode_first != 1 + sb.inode_bitmap_blocks ||
        sb.inode_blocks != count_blocks(sb.total_inodes, INODE_PER_BLOCK) ||
        sb.data_bitmap_first != sb.inode_first + sb.inode_blocks ||
        sb.data_bitmap_blocks != count_blocks(sb.data_blocks, BIT_PER_BLOCK) ||
        sb.data_first != sb.data_bitmap_first + sb.data_bitmap_blocks ||
        sb.total_blocks != (uint64)sb.data_first + sb.data_blocks ||
        sb.total_blocks > INT32_MAX || sb.total_blocks > disk_blocks())
        panic("fs: invalid superblock");
    sb_print();
#if LAB8
    inode_init();
    inode_t *root = inode_get(ROOT_INODE);
    if (!root)
        panic("fs: missing Lab 8 root inode");
    inode_lock(root);
    if (root->disk_info.type != INODE_TYPE_DIR || !root->disk_info.nlink ||
        dentry_search(root, ".") != ROOT_INODE || dentry_search(root, "..") != ROOT_INODE)
        panic("fs: invalid Lab 8 root directory");
    inode_unlock(root);
    inode_put(root);
#if LAB8_TEST
    lab8_test();
#endif
#if LAB9
    path_init();
    file_init();
    if (device_init())
        panic("fs: cannot initialize /dev");
#endif
#endif
}

struct bitmap {
    uint32 first, count, base;
};

static struct bitmap
bitmap_region(bool inode)
{
    if (inode)
        return (struct bitmap){sb.inode_bitmap_first, sb.total_inodes, 0};
    return (struct bitmap){sb.data_bitmap_first, sb.data_blocks, sb.data_first};
}

static uint32
bits_in_block(uint32 remaining)
{
    return remaining < BIT_PER_BLOCK ? remaining : BIT_PER_BLOCK;
}

static long
bitmap_alloc(bool inode)
{
    struct bitmap map = bitmap_region(inode);
    for (uint32 offset = 0; offset < map.count; offset += BIT_PER_BLOCK) {
        struct buffer *buf = buffer_get(map.first + offset / BIT_PER_BLOCK);
        if (!buf)
            return -1;
        uint32 limit = bits_in_block(map.count - offset);
        for (uint32 bit = 0; bit < limit; bit++) {
            uint8 *byte = &buf->data[bit / 8];
            if (*byte == 0xff) {
                bit += 7;
                continue;
            }
            uint8 mask = 1U << (bit % 8);
            if (*byte & mask)
                continue;
            *byte |= mask;
            int result = buffer_write(buf, buf->data);
            buffer_put(buf);
            return result ? -1 : (long)(map.base + offset + bit);
        }
        buffer_put(buf);
    }
    return -1;
}

static long
bitmap_free(bool inode, uint64 number)
{
    struct bitmap map = bitmap_region(inode);
    if (number < map.base || number - map.base >= map.count)
        return -1;
    uint32 index = number - map.base;
    struct buffer *buf = buffer_get(map.first + index / BIT_PER_BLOCK);
    if (!buf)
        return -1;
    uint32 bit = index % BIT_PER_BLOCK;
    uint8 *byte = &buf->data[bit / 8];
    uint8 mask = 1U << (bit % 8);
    int result = -1;
    if (*byte & mask) {
        *byte &= ~mask;
        result = buffer_write(buf, buf->data);
    }
    buffer_put(buf);
    return result;
}

long bitmap_alloc_block(void) { return bitmap_alloc(false); }
long bitmap_alloc_inode(void) { return bitmap_alloc(true); }
long bitmap_free_block(uint64 number) { return bitmap_free(false, number); }
long bitmap_free_inode(uint64 number) { return bitmap_free(true, number); }

#if LAB8
bool
bitmap_inode_used(uint32 number)
{
    uint32 block = sb.inode_bitmap_first + number / BIT_PER_BLOCK;
    uint32 bit = number % BIT_PER_BLOCK;
    struct buffer *buf = buffer_get(block);
    if (!buf)
        return false;
    bool used = buf->data[bit / 8] & (1U << (bit % 8));
    buffer_put(buf);
    return used;
}
#endif

long
fs_show_bitmap(uint64 choice)
{
    if (choice > 1)
        return -1;
    struct bitmap map = bitmap_region(choice);
    printf("%s bitmap allocated bits:\n", choice ? "inode" : "data");
    for (uint32 offset = 0; offset < map.count; offset += BIT_PER_BLOCK) {
        struct buffer *buf = buffer_get(map.first + offset / BIT_PER_BLOCK);
        if (!buf)
            return -1;
        uint32 limit = bits_in_block(map.count - offset);
        for (uint32 bit = 0; bit < limit; bit++) {
            uint8 byte = buf->data[bit / 8];
            if (!byte) {
                bit += 7;
                continue;
            }
            if (byte & (1U << (bit % 8)))
                printf("%d ", (int)(map.base + offset + bit));
        }
        buffer_put(buf);
    }
    printf("over!\n");
    return 0;
}
#endif
