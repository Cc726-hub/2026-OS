#ifndef KERNEL_FS_H
#define KERNEL_FS_H

#include "disk.h"
#include "sleeplock.h"

struct buffer {
    struct buffer *next, *prev;
    uint32 block, refs;
    sleeplock_t lock;
    uint8 *data;
    bool valid;
    struct buffer *user_next;
    uint64 handle;
};

extern struct superblock sb;
void buffer_init(void);
struct buffer *buffer_get(uint32 block);
void buffer_put(struct buffer *buf);
int buffer_read(struct buffer *buf);
int buffer_write(struct buffer *buf, uint8 *page);

#endif
