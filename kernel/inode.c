#include "inode.h"

#if LAB8
#include "printf.h"
#include "string.h"

static inode_t inode_cache[N_INODE_CACHE];
static struct spinlock cache_lock;
/* Serialize bitmap changes with cache lookup so a recycled number cannot
   acquire the old inode's cached state. */
static sleeplock_t allocation_lock;

void
inode_init(void)
{
    initlock(&cache_lock, "inode cache");
    sleeplock_init(&allocation_lock, "inode allocation");
    for (unsigned i = 0; i < N_INODE_CACHE; i++)
        sleeplock_init(&inode_cache[i].slk, "inode");
}

static uint16_t
load16(const uint8 *p)
{
    return (uint16_t)p[0] | (uint16_t)p[1] << 8;
}

static void
store16(uint8 *p, uint16_t value)
{
    p[0] = value;
    p[1] = value >> 8;
}

void
inode_rw(inode_t *ip, bool write)
{
    if (!sleeplock_holding(&ip->slk))
        panic("inode_rw: unlocked inode");
    uint32 number = ip->inode_num;
    struct buffer *buf = buffer_get(sb.inode_first + number / INODE_PER_BLOCK);
    if (!buf)
        panic("inode_rw: read failed");
    uint8 *p = buf->data + number % INODE_PER_BLOCK * DISK_INODE_SIZE;
    inode_disk_t *disk = &ip->disk_info;
    if (write) {
        store16(p, disk->type);
        store16(p + 2, disk->major);
        store16(p + 4, disk->minor);
        store16(p + 6, disk->nlink);
        fs_store32(p + 8, disk->size);
        for (unsigned i = 0; i < INODE_INDEX_3; i++)
            fs_store32(p + 12 + i * 4, disk->index[i]);
        if (buffer_write(buf, buf->data))
            panic("inode_rw: write failed");
    } else {
        disk->type = load16(p);
        disk->major = load16(p + 2);
        disk->minor = load16(p + 4);
        disk->nlink = load16(p + 6);
        disk->size = fs_load32(p + 8);
        for (unsigned i = 0; i < INODE_INDEX_3; i++)
            disk->index[i] = fs_load32(p + 12 + i * 4);
        ip->valid_info = true;
    }
    buffer_put(buf);
}

static inode_t *
cache_get(uint32 number)
{
    inode_t *empty = 0;
    acquire(&cache_lock);
    for (unsigned i = 0; i < N_INODE_CACHE; i++) {
        inode_t *ip = &inode_cache[i];
        if (ip->ref && !ip->retired && ip->inode_num == number) {
            ip->ref++;
            release(&cache_lock);
            return ip;
        }
        if (!ip->ref && !empty)
            empty = ip;
    }
    if (empty) {
        empty->inode_num = number;
        empty->ref = 1;
        empty->valid_info = false;
        empty->retired = false;
    }
    release(&cache_lock);
    return empty;
}

inode_t *
inode_get(uint32 number)
{
    if (number >= sb.total_inodes)
        return 0;
    sleeplock_acquire(&allocation_lock);
    inode_t *ip = bitmap_inode_used(number) ? cache_get(number) : 0;
    sleeplock_release(&allocation_lock);
    return ip;
}

inode_t *
inode_create(uint16_t type, uint16_t major, uint16_t minor)
{
    if (type > INODE_TYPE_DEVICE)
        return 0;
    sleeplock_acquire(&allocation_lock);
    long number = bitmap_alloc_inode();
    inode_t *ip = number < 0 ? 0 : cache_get(number);
    if (ip) {
        sleeplock_acquire(&ip->slk);
        ip->disk_info = (inode_disk_t){.type = type, .major = major, .minor = minor, .nlink = 1};
        ip->valid_info = true;
        inode_rw(ip, true);
        sleeplock_release(&ip->slk);
    } else if (number >= 0 && bitmap_free_inode(number)) {
        panic("inode_create: cannot release inode number");
    }
    sleeplock_release(&allocation_lock);
    return ip;
}

inode_t *
inode_dup(inode_t *ip)
{
    acquire(&cache_lock);
    if (!ip->ref || ip->retired)
        panic("inode_dup: invalid reference");
    ip->ref++;
    release(&cache_lock);
    return ip;
}

void
inode_lock(inode_t *ip)
{
    sleeplock_acquire(&ip->slk);
    if (!ip->valid_info)
        inode_rw(ip, false);
}

void
inode_unlock(inode_t *ip)
{
    sleeplock_release(&ip->slk);
}

static void
free_block(uint32 block)
{
    if (bitmap_free_block(block))
        panic("inode: cannot free block");
}

static struct buffer *
index_buffer(uint32 block)
{
    if (!fs_data_block(block))
        panic("inode: invalid index block number");
    struct buffer *buf = buffer_get(block);
    if (!buf)
        panic("inode: cannot read index block");
    return buf;
}

static uint32
read_index(uint32 block, uint32 slot)
{
    struct buffer *buf = index_buffer(block);
    uint32 next = fs_load32(buf->data + slot * 4);
    buffer_put(buf);
    return next;
}

static void
free_tree(uint32 block, unsigned depth)
{
    if (!block)
        return;
    if (depth) {
        for (uint32 i = 0; i < INODE_INDEX_ENTRIES; i++) {
            uint32 child = read_index(block, i);
            if (!child)
                break; /* The file and each index are filled from the start. */
            free_tree(child, depth - 1);
        }
    }
    free_block(block);
}

/* Both sleep locks are held, with the slot retired under cache_lock. */
static void
reclaim(inode_t *ip)
{
    inode_disk_t old = ip->disk_info;
    ip->disk_info = (inode_disk_t){0};
    inode_rw(ip, true);
    for (unsigned i = 0; i < INODE_INDEX_3; i++) {
        unsigned depth = (i >= INODE_INDEX_1) + (i >= INODE_INDEX_2);
        free_tree(old.index[i], depth);
    }
    if (bitmap_free_inode(ip->inode_num))
        panic("inode_delete: cannot release inode number");
}

void
inode_delete(inode_t *ip)
{
    if (!sleeplock_holding(&ip->slk) || ip->inode_num == ROOT_INODE)
        panic("inode_delete: invalid inode");
    sleeplock_acquire(&allocation_lock);
    acquire(&cache_lock);
    if (ip->ref != 1 || ip->retired)
        panic("inode_delete: inode has other references");
    ip->retired = true;
    release(&cache_lock);
    reclaim(ip);
    sleeplock_release(&allocation_lock);
}

void
inode_put(inode_t *ip)
{
    acquire(&cache_lock);
    if (ip->ref > 1) {
        ip->ref--;
        release(&cache_lock);
        return;
    }
    release(&cache_lock);
    sleeplock_acquire(&ip->slk);
    if (ip->valid_info && ip->inode_num != ROOT_INODE && !ip->disk_info.nlink) {
        sleeplock_acquire(&allocation_lock);
        acquire(&cache_lock);
        bool last = ip->ref == 1 && !ip->retired;
        if (last)
            ip->retired = true;
        else
            ip->ref--;
        release(&cache_lock);
        if (last)
            reclaim(ip);
        sleeplock_release(&allocation_lock);
        if (!last) {
            sleeplock_release(&ip->slk);
            return;
        }
    }
    /* A vacant slot may be selected immediately, so unlock it first. */
    sleeplock_release(&ip->slk);
    acquire(&cache_lock);
    ip->ref--;
    release(&cache_lock);
}

struct block_path {
    uint32 top, depth, slot[2];
};

static struct block_path
block_path(uint32 logical)
{
    if (logical < INODE_BLOCK_INDEX_1)
        return (struct block_path){.top = logical};
    if (logical < INODE_BLOCK_INDEX_2) {
        logical -= INODE_BLOCK_INDEX_1;
        return (struct block_path){INODE_INDEX_1 + logical / INODE_INDEX_ENTRIES,
                                   1, {logical % INODE_INDEX_ENTRIES}};
    }
    logical -= INODE_BLOCK_INDEX_2;
    return (struct block_path){INODE_INDEX_2, 2,
                               {logical / INODE_INDEX_ENTRIES, logical % INODE_INDEX_ENTRIES}};
}

static uint32
locate_block(inode_t *ip, struct block_path path)
{
    uint32 block = ip->disk_info.index[path.top];
    for (unsigned i = 0; block && i < path.depth; i++)
        block = read_index(block, path.slot[i]);
    return block;
}

/* Fill one empty branch. Allocate new parents before publishing any links so
   running out of space can release every block acquired for this branch. */
static bool
install_block(uint32 *entry, const uint32 *slot, unsigned depth, uint32 data)
{
    if (!depth) {
        *entry = data;
        return true;
    }
    bool fresh = !*entry;
    long block = fresh ? bitmap_alloc_block() : (long)*entry;
    if (block < 0)
        return false;
    uint32 child = fresh ? 0 : read_index(block, *slot);
    uint32 previous = child;
    if (!install_block(&child, slot + 1, depth - 1, data)) {
        if (fresh)
            free_block(block);
        return false;
    }
    if (previous != child) {
        struct buffer *buf = index_buffer(block);
        if (fresh)
            memset(buf->data, 0, BLOCK_SIZE);
        fs_store32(buf->data + *slot * 4, child);
        if (buffer_write(buf, buf->data))
            panic("inode: cannot write index block");
        buffer_put(buf);
    }
    *entry = block;
    return true;
}

uint32
inode_read_data(inode_t *ip, uint32 offset, uint32 len, void *dst, bool user)
{
    if (!sleeplock_holding(&ip->slk))
        panic("inode_read_data: unlocked inode");
    if (ip->disk_info.type != INODE_TYPE_DATA || offset >= ip->disk_info.size)
        return 0;
    if (len > ip->disk_info.size - offset)
        len = ip->disk_info.size - offset;

    uint32 done = 0;
    for (; done < len;) {
        uint32 pos = offset + done;
        uint32 within = pos % BLOCK_SIZE;
        uint32 count = BLOCK_SIZE - within;
        if (count > len - done)
            count = len - done;
        uint32 block = locate_block(ip, block_path(pos / BLOCK_SIZE));
        struct buffer *buf = fs_data_block(block) ? buffer_get(block) : 0;
        if (!buf)
            break;
        int err = 0;
        if (user)
            err = uvm_copyout(myproc()->pgtbl, (uint64)dst + done, buf->data + within, count);
        else
            memcpy((uint8 *)dst + done, buf->data + within, count);
        buffer_put(buf);
        if (err)
            break;
        done += count;
    }
    return done;
}

uint32
inode_write_data(inode_t *ip, uint32 offset, uint32 len, const void *src, bool user)
{
    if (!sleeplock_holding(&ip->slk))
        panic("inode_write_data: unlocked inode");
    uint32 old_size = ip->disk_info.size;
    if (ip->disk_info.type != INODE_TYPE_DATA || offset > old_size ||
        len > INODE_MAX_SIZE - offset || !len)
        return 0;
    uint8 *page = user ? pmem_try_alloc(false) : 0;
    if (user && !page)
        return 0;

    uint32 done = 0;
    while (done < len) {
        uint32 pos = offset + done;
        uint32 within = pos % BLOCK_SIZE;
        uint32 count = BLOCK_SIZE - within;
        if (count > len - done)
            count = len - done;
        if (user && uvm_copyin(myproc()->pgtbl, page, (uint64)src + done, count))
            break;

        struct block_path path = block_path(pos / BLOCK_SIZE);
        bool fresh = !within && pos >= old_size;
        long block = fresh ? bitmap_alloc_block() : (long)locate_block(ip, path);
        struct buffer *buf = block >= 0 && fs_data_block(block) ? buffer_get(block) : 0;
        int err = -1;
        if (buf) {
            if (fresh && count != BLOCK_SIZE)
                memset(buf->data, 0, BLOCK_SIZE);
            memcpy(buf->data + within, user ? page : (const uint8 *)src + done, count);
            err = buffer_write(buf, buf->data);
            buffer_put(buf);
        }
        if (!err && fresh && !install_block(&ip->disk_info.index[path.top], path.slot,
                                           path.depth, block))
            err = -1;
        if (err) {
            if (fresh && block >= 0)
                free_block(block);
            break;
        }
        done += count;
    }
    if (offset + done > old_size) {
        ip->disk_info.size = offset + done;
        inode_rw(ip, true);
    }
    if (page)
        pmem_free((uint64)page, false);
    return done;
}

void
inode_print(inode_t *ip, const char *name)
{
    if (!sleeplock_holding(&ip->slk))
        panic("inode_print: unlocked inode");
    const inode_disk_t *disk = &ip->disk_info;
    printf("inode %s: num=%d type=%d major=%d minor=%d nlink=%d size=0x%x\n",
           name, (int)ip->inode_num, disk->type, disk->major, disk->minor, disk->nlink, disk->size);
    printf("  blocks:");
    for (unsigned i = 0; i < INODE_INDEX_3; i++)
        printf(" %d", (int)disk->index[i]);
    printf("\n");
}
#endif
