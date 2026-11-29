#include "disk.h"

#if LAB7
#include "fs.h"
#include "printf.h"
#include "string.h"

#define NO_BLOCK UINT32_MAX
_Static_assert(BLOCK_SIZE == PAGE_SIZE, "one page per buffer");
_Static_assert(N_BUFFER > 0, "cache needs at least one buffer");

static struct spinlock cache_lock;
static struct buffer cache[N_BUFFER], active, inactive;
static uint64 next_handle = 1;

static void
unlink(struct buffer *buf)
{
    buf->prev->next = buf->next;
    buf->next->prev = buf->prev;
}

static void
insert_after(struct buffer *prev, struct buffer *buf)
{
    buf->next = prev->next;
    buf->prev = prev;
    prev->next->prev = buf;
    prev->next = buf;
}

void
buffer_init(void)
{
    initlock(&cache_lock, "buffer cache");
    active.next = active.prev = &active;
    inactive.next = inactive.prev = &inactive;
    for (unsigned i = 0; i < N_BUFFER; i++) {
        struct buffer *buf = &cache[i];
        buf->block = NO_BLOCK;
        sleeplock_init(&buf->lock, "disk buffer");
        insert_after(inactive.prev, buf);
    }
}

static struct buffer *
find(struct buffer *head, uint32 block)
{
    for (struct buffer *buf = head->next; buf != head; buf = buf->next)
        if (buf->block == block)
            return buf;
    return 0;
}

static void
unpin(struct buffer *buf)
{
    acquire(&cache_lock);
    if (--buf->refs == 0) {
        unlink(buf);
        insert_after(&inactive, buf);
    }
    release(&cache_lock);
}

struct buffer *
buffer_get(uint32 block)
{
    acquire(&cache_lock);
    struct buffer *buf = find(&active, block);
    if (!buf)
        buf = find(&inactive, block);
    if (buf) {
        unlink(buf);
        insert_after(&active, buf);
    } else {
        buf = inactive.prev;
        if (buf == &inactive) {
            release(&cache_lock);
            return 0;
        }
        unlink(buf);
        buf->block = block;
        buf->valid = false;
        insert_after(active.prev, buf);
    }
    buf->refs++;
    release(&cache_lock);

    /* Calls may arrive holding another buffer from SYS_get_block. */
    if (myproc()->disk_buffers) {
        if (!sleeplock_try_acquire(&buf->lock)) {
            unpin(buf);
            return 0;
        }
    } else {
        sleeplock_acquire(&buf->lock);
    }
    if (buffer_read(buf)) {
        buffer_put(buf);
        return 0;
    }
    return buf;
}

void
buffer_put(struct buffer *buf)
{
    sleeplock_release(&buf->lock);
    unpin(buf);
}

int
buffer_read(struct buffer *buf)
{
    if (!sleeplock_holding(&buf->lock))
        panic("buffer_read: buffer unlocked");
    if (buf->valid)
        return 0;
    if (!buf->data)
        buf->data = pmem_try_alloc(false);
    if (!buf->data || disk_rw(buf->block, buf->data, false))
        return -1;
    buf->valid = true;
    return 0;
}

int
buffer_write(struct buffer *buf, uint8 *page)
{
    if (!sleeplock_holding(&buf->lock))
        panic("buffer_write: buffer unlocked");
    if (disk_rw(buf->block, page, true)) {
        buf->valid = false;
        return -1;
    }
    if (page != buf->data)
        memcpy(buf->data, page, BLOCK_SIZE);
    buf->valid = true;
    return 0;
}

long
fs_get_block(proc_t *p, uint64 block)
{
    if (block >= sb.total_blocks)
        return -1;
    struct buffer *buf = buffer_get(block);
    if (!buf)
        return -1;
    buf->handle = __atomic_fetch_add(&next_handle, 1, __ATOMIC_RELAXED);
    buf->user_next = p->disk_buffers;
    p->disk_buffers = buf;
    return (long)buf->handle;
}

static struct buffer **
find_handle(proc_t *p, uint64 handle)
{
    struct buffer **link = &p->disk_buffers;
    while (*link && (*link)->handle != handle)
        link = &(*link)->user_next;
    return link;
}

long
fs_read_block(proc_t *p, uint64 handle, uint64 dst)
{
    struct buffer *buf = *find_handle(p, handle);
    if (!buf || buffer_read(buf))
        return -1;
    return uvm_copyout(p->pgtbl, dst, buf->data, BLOCK_SIZE);
}

long
fs_write_block(proc_t *p, uint64 handle, uint64 src)
{
    struct buffer *buf = *find_handle(p, handle);
    if (!buf)
        return -1;
    uint8 *page = pmem_try_alloc(false);
    if (!page)
        return -1;
    int result = uvm_copyin(p->pgtbl, page, src, BLOCK_SIZE);
    if (!result)
        result = buffer_write(buf, page);
    pmem_free((uint64)page, false);
    return result;
}

long
fs_put_block(proc_t *p, uint64 handle)
{
    struct buffer **link = find_handle(p, handle);
    struct buffer *buf = *link;
    if (!buf)
        return -1;
    *link = buf->user_next;
    buf->user_next = 0;
    buf->handle = 0;
    buffer_put(buf);
    return 0;
}

void
fs_release_buffers(proc_t *p)
{
    while (p->disk_buffers)
        fs_put_block(p, p->disk_buffers->handle);
}

static void
print_list(const char *label, struct buffer *head)
{
    unsigned unused = 0;
    printf("%s:", label);
    for (struct buffer *buf = head->next; buf != head; buf = buf->next) {
        if (buf->block == NO_BLOCK)
            unused++;
        else
            printf(" %d(%d)", (int)buf->block, (int)buf->refs);
    }
    if (unused)
        printf(" unused=%d", (int)unused);
    printf("\n");
}

long
fs_show_buffers(void)
{
    acquire(&cache_lock);
    print_list("active", &active);
    print_list("inactive", &inactive);
    release(&cache_lock);
    return 0;
}

long
fs_flush_buffers(uint64 count)
{
    if (count > UINT32_MAX)
        return -1;
    acquire(&cache_lock);
    for (struct buffer *buf = inactive.prev; count && buf != &inactive; buf = buf->prev) {
        if (!buf->data)
            continue;
        pmem_free((uint64)buf->data, false);
        buf->data = 0;
        buf->block = NO_BLOCK;
        buf->valid = false;
        count--;
    }
    release(&cache_lock);
    return 0;
}
#endif
