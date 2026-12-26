#ifndef UAPI_FS_H
#define UAPI_FS_H

#include <stddef.h>
#include <uapi/disk.h>

#define FS_PATH_BYTES 128
#define FS_FD_LIMIT 10

#define OPEN_CREATE 1U
#define OPEN_READ 2U
#define OPEN_WRITE 4U

#define LSEEK_SET 0U
#define LSEEK_ADD 1U
#define LSEEK_SUB 2U

typedef struct file_stat {
    uint16_t type, nlink;
    uint32_t size, inode_num, offset;
} file_stat_t;

typedef struct dentry {
    char name[MAXLEN_FILENAME];
    uint32_t inode_num;
} dentry_t;

_Static_assert(sizeof(file_stat_t) == 16 && offsetof(file_stat_t, offset) == 12,
               "file status ABI");
_Static_assert(sizeof(dentry_t) == DISK_DENTRY_SIZE, "directory entry ABI");

#endif
