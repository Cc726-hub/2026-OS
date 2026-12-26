#include "inode.h"
#include "printf.h"
#include "string.h"

/* Changes take the namespace lock, then inode locks from parent to child.
   Lookups take one inode lock at a time and pin the next inode before leaving. */
static sleeplock_t namespace_lock;

void
path_init(void)
{
    sleeplock_init(&namespace_lock, "path namespace");
}

static bool
reserved_name(const char *name)
{
    return name[0] == '.' && (!name[1] || (name[1] == '.' && !name[2]));
}

static bool
trailing_slash(const char *path)
{
    const char *end = path;
    while (*end)
        end++;
    return end != path && end[-1] == '/';
}

static inode_t *
mutation_parent(const char *path, char *name)
{
    inode_t *parent = path_to_parent_inode(path, name);
    if (parent && reserved_name(name)) {
        inode_put(parent);
        return 0;
    }
    return parent;
}

inode_t *
path_create(const char *path, uint16_t type, uint16_t major, uint16_t minor)
{
    if (type != INODE_TYPE_DIR && trailing_slash(path))
        return 0;
    char name[MAXLEN_FILENAME];
    inode_t *ip = 0;
    sleeplock_acquire(&namespace_lock);
    inode_t *parent = mutation_parent(path, name);
    if (!parent)
        goto out;

    inode_lock(parent);
    if (parent->disk_info.size >= BLOCK_SIZE ||
        dentry_search(parent, name) != INVALID_INODE_NUM)
        goto done;
    ip = inode_create(type, major, minor);
    if (!ip)
        goto done;

    inode_lock(ip);
    bool initialized = type != INODE_TYPE_DIR ||
        (dentry_create(ip, ip->inode_num, ".") != INVALID_INODE_NUM &&
         dentry_create(ip, parent->inode_num, "..") != INVALID_INODE_NUM);
    bool added = initialized && dentry_create(parent, ip->inode_num, name) != INVALID_INODE_NUM;
    if (!added)
        ip->disk_info.nlink = 0;
    inode_unlock(ip);
    if (!added) {
        inode_put(ip);
        ip = 0;
    }

done:
    inode_unlock(parent);
    inode_put(parent);
out:
    sleeplock_release(&namespace_lock);
    return ip;
}

int
path_link(const char *old_path, const char *new_path)
{
    if (trailing_slash(new_path))
        return -1;
    int result = -1;
    char name[MAXLEN_FILENAME];
    sleeplock_acquire(&namespace_lock);
    inode_t *ip = path_to_inode(old_path);
    inode_t *parent = ip ? mutation_parent(new_path, name) : 0;
    if (parent && parent != ip) {
        inode_lock(parent);
        inode_lock(ip);
        if (ip->disk_info.type != INODE_TYPE_DIR && ip->disk_info.nlink &&
            ip->disk_info.nlink < UINT16_MAX &&
            dentry_create(parent, ip->inode_num, name) != INVALID_INODE_NUM) {
            ip->disk_info.nlink++;
            inode_rw(ip, true);
            result = 0;
        }
        inode_unlock(ip);
        inode_unlock(parent);
    }
    if (parent)
        inode_put(parent);
    if (ip)
        inode_put(ip);
    sleeplock_release(&namespace_lock);
    return result;
}

int
path_unlink(const char *path)
{
    int result = -1;
    char name[MAXLEN_FILENAME];
    sleeplock_acquire(&namespace_lock);
    inode_t *parent = mutation_parent(path, name);
    if (!parent)
        goto out;

    inode_lock(parent);
    uint32 number = dentry_search(parent, name);
    inode_t *ip = number != ROOT_INODE && number != parent->inode_num ? inode_get(number) : 0;
    if (ip) {
        inode_lock(ip);
        bool directory = ip->disk_info.type == INODE_TYPE_DIR;
        if (ip->disk_info.nlink &&
            (directory ? ip->disk_info.size == 2 * DISK_DENTRY_SIZE : !trailing_slash(path)) &&
            dentry_delete(parent, name) == number) {
            ip->disk_info.nlink--;
            inode_rw(ip, true);
            result = 0;
        }
        inode_unlock(ip);
    }
    inode_unlock(parent);
    inode_put(parent);
    if (ip)
        inode_put(ip);
out:
    sleeplock_release(&namespace_lock);
    return result;
}

int
inode_to_path(inode_t *ip, char *path, size_t len)
{
    if (!ip || len < 2 || len > INT32_MAX)
        return -1;
    size_t start = len - 1;
    path[start] = '\0';
    int result = -1;
    sleeplock_acquire(&namespace_lock);
    inode_t *current = inode_dup(ip);
    while (current) {
        inode_lock(current);
        bool directory = current->disk_info.type == INODE_TYPE_DIR && current->disk_info.nlink;
        if (!directory || current->inode_num == ROOT_INODE) {
            inode_unlock(current);
            if (directory) {
                if (start == len - 1)
                    path[--start] = '/';
                result = start;
            }
            break;
        }
        uint32 number = current->inode_num;
        uint32 up = dentry_search(current, "..");
        inode_unlock(current);
        inode_put(current);
        current = up != number ? inode_get(up) : 0;
        if (!current)
            break;
        char name[MAXLEN_FILENAME];
        inode_lock(current);
        uint32 entry = dentry_search_number(current, number, name);
        inode_unlock(current);
        if (entry == INVALID_INODE_NUM)
            break;
        size_t bytes = 0;
        while (name[bytes])
            bytes++;
        if (bytes + 1 > start)
            break;
        start -= bytes;
        memcpy(path + start, name, bytes);
        path[--start] = '/';
    }
    if (current)
        inode_put(current);
    sleeplock_release(&namespace_lock);
    return result;
}
