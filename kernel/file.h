#ifndef KERNEL_FILE_H
#define KERNEL_FILE_H

#include "inode.h"

typedef struct file {
    inode_t *inode;
    bool readable, writable;
    uint32 offset;
    uint32 refs;
} file_t;

void file_init(void);
file_t *file_open(const char *path, uint32 mode);
void file_close(file_t *file);
file_t *file_dup(file_t *file);
long file_read(file_t *file, uint32 len, uint64 dst, bool user);
long file_write(file_t *file, uint32 len, uint64 src, bool user);
long file_seek(file_t *file, uint32 offset, uint32 flag);
void file_stat(file_t *file, file_stat_t *out);
long file_get_dentries(file_t *file, uint32 len, uint64 dst, bool user);

int device_init(void);
bool device_open_check(uint16_t major, uint32 mode);
long device_read(uint16_t major, uint32 len, uint64 dst, bool user);
long device_write(uint16_t major, uint32 len, uint64 src, bool user);

#endif
