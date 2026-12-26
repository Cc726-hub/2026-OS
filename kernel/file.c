#include "file.h"
#include "printf.h"

#define N_FILE 128

static file_t files[N_FILE];
static struct spinlock file_table_lock;

void
file_init(void)
{
    initlock(&file_table_lock, "file table");
}

static file_t *
file_alloc(void)
{
    acquire(&file_table_lock);
    for (file_t *file = files; file < files + N_FILE; file++) {
        if (!file->refs) {
            file->refs = 1;
            release(&file_table_lock);
            return file;
        }
    }
    release(&file_table_lock);
    return 0;
}

file_t *
file_open(const char *path, uint32 mode)
{
    bool read = mode & OPEN_READ;
    bool write = mode & OPEN_WRITE;
    bool create = mode & OPEN_CREATE;
    if ((!read && !write) || (mode & ~(OPEN_READ | OPEN_WRITE | OPEN_CREATE)))
        return 0;
    file_t *file = file_alloc();
    if (!file)
        return 0;

    inode_t *ip = path_to_inode(path);
    if (!ip && create) {
        ip = path_create(path, INODE_TYPE_DATA, INODE_MAJOR_DEFAULT, INODE_MINOR_DEFAULT);
        if (!ip)
            ip = path_to_inode(path);
    }
    file->inode = ip;
    if (ip) {
        inode_lock(ip);
        uint16_t type = ip->disk_info.type;
        bool allowed = type == INODE_TYPE_DATA ||
            (type == INODE_TYPE_DIR && read && !write && !create) ||
            (type == INODE_TYPE_DEVICE && !create && device_open_check(ip->disk_info.major, mode));
        inode_unlock(ip);
        if (allowed) {
            file->readable = read;
            file->writable = write;
            return file;
        }
    }
    file_close(file);
    return 0;
}

file_t *
file_dup(file_t *file)
{
    acquire(&file_table_lock);
    if (!file->refs)
        panic("file_dup: unused file");
    file->refs++;
    release(&file_table_lock);
    return file;
}

void
file_close(file_t *file)
{
    acquire(&file_table_lock);
    if (!file->refs)
        panic("file_close: unused file");
    if (--file->refs) {
        release(&file_table_lock);
        return;
    }
    inode_t *ip = file->inode;
    *file = (file_t){0};
    release(&file_table_lock);
    if (ip)
        inode_put(ip);
}

static bool
valid_range(uint64 addr, uint32 len, bool user)
{
    return !user || (addr < VA_MAX && len <= VA_MAX - addr);
}

long
file_read(file_t *file, uint32 len, uint64 dst, bool user)
{
    if (!file->readable || !len || !valid_range(dst, len, user))
        return 0;
    inode_t *ip = file->inode;
    inode_lock(ip);
    long done = 0;
    switch (ip->disk_info.type) {
    case INODE_TYPE_DATA:
        done = inode_read_data(ip, file->offset, len, (void *)dst, user);
        file->offset += done;
        break;
    case INODE_TYPE_DIR:
        done = dentry_transmit(ip, dst, len, user);
        break;
    case INODE_TYPE_DEVICE: {
        uint16_t major = ip->disk_info.major;
        inode_unlock(ip);
        return device_read(major, len, dst, user);
    }
    }
    inode_unlock(ip);
    return done > 0 ? done : 0;
}

long
file_write(file_t *file, uint32 len, uint64 src, bool user)
{
    if (!file->writable || !len || !valid_range(src, len, user))
        return 0;
    inode_t *ip = file->inode;
    inode_lock(ip);
    long done = 0;
    switch (ip->disk_info.type) {
    case INODE_TYPE_DATA:
        done = inode_write_data(ip, file->offset, len, (const void *)src, user);
        file->offset += done;
        break;
    case INODE_TYPE_DEVICE: {
        uint16_t major = ip->disk_info.major;
        inode_unlock(ip);
        return device_write(major, len, src, user);
    }
    }
    inode_unlock(ip);
    return done;
}

long
file_seek(file_t *file, uint32 offset, uint32 flag)
{
    if (flag > LSEEK_SUB)
        return -1;
    inode_t *ip = file->inode;
    inode_lock(ip);
    long result = -1;
    if (ip->disk_info.type == INODE_TYPE_DATA) {
        uint64 next = offset;
        if (flag == LSEEK_ADD)
            next += file->offset;
        if (flag == LSEEK_SUB)
            next = offset < file->offset ? file->offset - offset : 0;
        file->offset = next < ip->disk_info.size ? next : ip->disk_info.size;
        result = file->offset;
    }
    inode_unlock(ip);
    return result;
}

void
file_stat(file_t *file, file_stat_t *out)
{
    inode_t *ip = file->inode;
    inode_lock(ip);
    *out = (file_stat_t){
        .type = ip->disk_info.type, .nlink = ip->disk_info.nlink,
        .size = ip->disk_info.size, .inode_num = ip->inode_num, .offset = file->offset,
    };
    inode_unlock(ip);
}

long
file_get_dentries(file_t *file, uint32 len, uint64 dst, bool user)
{
    if (!file->readable || (len && !valid_range(dst, len, user)))
        return -1;
    inode_t *ip = file->inode;
    inode_lock(ip);
    long done = dentry_transmit(ip, dst, len, user);
    inode_unlock(ip);
    return done;
}
