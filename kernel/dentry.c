#include "inode.h"

#if LAB8
#include "printf.h"
#include "string.h"

static bool
is_directory(inode_t *ip)
{
    if (!sleeplock_holding(&ip->slk))
        panic("dentry: unlocked inode");
    return ip->disk_info.type == INODE_TYPE_DIR;
}

static unsigned
name_length(const char *name)
{
    unsigned len = 0;
    while (len < MAXLEN_FILENAME && name[len] && name[len] != '/')
        len++;
    return len < MAXLEN_FILENAME && !name[len] ? len : 0;
}

static bool
name_matches(const uint8 *slot, const char *name, unsigned len)
{
    for (unsigned i = 0; i < len; i++)
        if (slot[i] != (uint8)name[i])
            return false;
    return !slot[len];
}

static struct buffer *
directory_buffer(inode_t *ip)
{
    uint32 block = ip->disk_info.index[0];
    return fs_data_block(block) ? buffer_get(block) : 0;
}

static uint8 *
find_slot(struct buffer *buf, const char *name, unsigned len)
{
    for (unsigned offset = 0; offset < BLOCK_SIZE; offset += DISK_DENTRY_SIZE) {
        uint8 *slot = buf->data + offset;
        if (name_matches(slot, name, len))
            return slot;
    }
    return 0;
}

uint32
dentry_search(inode_t *ip, const char *name)
{
    unsigned len = name_length(name);
    if (!is_directory(ip) || !len)
        return INVALID_INODE_NUM;
    struct buffer *buf = directory_buffer(ip);
    if (!buf)
        return INVALID_INODE_NUM;
    uint8 *slot = find_slot(buf, name, len);
    uint32 number = slot ? fs_load32(slot + MAXLEN_FILENAME) : INVALID_INODE_NUM;
    buffer_put(buf);
    return number;
}

uint32
dentry_create(inode_t *ip, uint32 number, const char *name)
{
    unsigned len = name_length(name);
    if (!is_directory(ip) || !len || number >= sb.total_inodes ||
        ip->disk_info.size >= BLOCK_SIZE)
        return INVALID_INODE_NUM;

    bool fresh = !ip->disk_info.index[0];
    long block = fresh ? bitmap_alloc_block() : (long)ip->disk_info.index[0];
    struct buffer *buf = block >= 0 && fs_data_block(block) ? buffer_get(block) : 0;
    uint32 offset = INVALID_INODE_NUM;
    if (buf) {
        if (fresh)
            memset(buf->data, 0, BLOCK_SIZE);
        if (!find_slot(buf, name, len)) {
            uint8 *slot = find_slot(buf, "", 0);
            if (slot) {
                memset(slot, 0, DISK_DENTRY_SIZE);
                memcpy(slot, name, len);
                fs_store32(slot + MAXLEN_FILENAME, number);
                if (buffer_write(buf, buf->data))
                    panic("dentry_create: cannot write directory block");
                offset = slot - buf->data;
            }
        }
        buffer_put(buf);
    }
    if (offset != INVALID_INODE_NUM) {
        ip->disk_info.index[0] = block;
        ip->disk_info.size += DISK_DENTRY_SIZE;
        inode_rw(ip, true);
    } else if (fresh && block >= 0 && bitmap_free_block(block)) {
        panic("dentry_create: cannot release directory block");
    }
    return offset;
}

uint32
dentry_delete(inode_t *ip, const char *name)
{
    unsigned len = name_length(name);
    if (!is_directory(ip) || !len || ip->disk_info.size < DISK_DENTRY_SIZE)
        return INVALID_INODE_NUM;
    struct buffer *buf = directory_buffer(ip);
    if (!buf)
        return INVALID_INODE_NUM;
    uint8 *slot = find_slot(buf, name, len);
    uint32 number = INVALID_INODE_NUM;
    if (slot) {
        number = fs_load32(slot + MAXLEN_FILENAME);
        memset(slot, 0, DISK_DENTRY_SIZE);
        fs_store32(slot + MAXLEN_FILENAME, INVALID_INODE_NUM);
        if (buffer_write(buf, buf->data))
            panic("dentry_delete: cannot write directory block");
    }
    buffer_put(buf);
    if (number != INVALID_INODE_NUM) {
        ip->disk_info.size -= DISK_DENTRY_SIZE;
        inode_rw(ip, true);
    }
    return number;
}

void
dentry_print(inode_t *ip)
{
    if (!is_directory(ip))
        return;
    struct buffer *buf = directory_buffer(ip);
    if (!buf)
        return;
    printf("inode %d dentries:\n", (int)ip->inode_num);
    for (unsigned offset = 0; offset < BLOCK_SIZE; offset += DISK_DENTRY_SIZE) {
        uint8 *slot = buf->data + offset;
        if (!slot[0])
            continue;
        char name[MAXLEN_FILENAME + 1];
        memcpy(name, slot, MAXLEN_FILENAME);
        name[MAXLEN_FILENAME] = 0;
        printf("  offset=%d inode=%d name=%s\n", (int)offset,
               (int)fs_load32(slot + MAXLEN_FILENAME), name);
    }
    buffer_put(buf);
}

#if LAB9
uint32
dentry_search_number(inode_t *ip, uint32 number, char *name)
{
    if (!is_directory(ip) || number >= sb.total_inodes)
        return INVALID_INODE_NUM;
    struct buffer *buf = directory_buffer(ip);
    if (!buf)
        return INVALID_INODE_NUM;
    uint32 found = INVALID_INODE_NUM;
    for (uint32 offset = 0; offset < BLOCK_SIZE; offset += DISK_DENTRY_SIZE) {
        const uint8 *slot = buf->data + offset;
        if (!slot[0] || slot[MAXLEN_FILENAME - 1] ||
            name_matches(slot, ".", 1) || name_matches(slot, "..", 2) ||
            fs_load32(slot + MAXLEN_FILENAME) != number)
            continue;
        memcpy(name, slot, MAXLEN_FILENAME);
        found = offset;
        break;
    }
    buffer_put(buf);
    return found;
}

long
dentry_transmit(inode_t *ip, uint64 dst, uint32 len, bool user)
{
    if (!is_directory(ip))
        return -1;
    if (len < sizeof(dentry_t) || !ip->disk_info.size)
        return 0;
    struct buffer *buf = directory_buffer(ip);
    if (!buf)
        return -1;

    long done = 0;
    pgtbl_t root = user ? myproc()->pgtbl : 0;
    for (unsigned offset = 0; offset < BLOCK_SIZE && len - done >= (long)sizeof(dentry_t);
         offset += DISK_DENTRY_SIZE) {
        const uint8 *slot = buf->data + offset;
        uint32 number = fs_load32(slot + MAXLEN_FILENAME);
        if (!slot[0] || slot[MAXLEN_FILENAME - 1] || number >= sb.total_inodes)
            continue;
        dentry_t entry = {.inode_num = number};
        memcpy(entry.name, slot, sizeof(entry.name));
        if (user) {
            if (uvm_copyout(root, dst + done, &entry, sizeof(entry))) {
                if (!done)
                    done = -1;
                break;
            }
        } else {
            memcpy((void *)(dst + done), &entry, sizeof(entry));
        }
        done += sizeof(entry);
    }
    buffer_put(buf);
    return done;
}
#endif

static const char *
get_element(const char *path, char *name)
{
    while (*path == '/')
        path++;
    const char *start = path;
    while (*path && *path != '/')
        path++;
    size_t len = path - start;
    if (len >= MAXLEN_FILENAME)
        return 0;
    memcpy(name, start, len);
    name[len] = 0;
    while (*path == '/')
        path++;
    return path;
}

static inode_t *
resolve_path(const char *path, char *name, bool parent)
{
    if (!path || !*path)
        return 0;
    inode_t *ip;
    if (*path == '/') {
        ip = inode_get(ROOT_INODE);
    } else {
#if LAB9
        inode_t *cwd = myproc()->files.cwd;
        ip = cwd ? inode_dup(cwd) : 0;
#else
        return 0;
#endif
    }
    while (ip) {
        path = get_element(path, name);
        if (!path || !*name)
            break;
        inode_lock(ip);
#if LAB9
        /* A detached cwd has no live parent entry to follow. */
        if (!ip->disk_info.nlink) {
            inode_unlock(ip);
            inode_put(ip);
            return 0;
        }
#endif
        if (parent && !*path) {
            bool directory = is_directory(ip);
            inode_unlock(ip);
            if (directory)
                return ip;
            inode_put(ip);
            return 0;
        }
        uint32 number = dentry_search(ip, name);
        inode_t *next = inode_get(number);
        inode_unlock(ip);
        inode_put(ip);
        ip = next;
        if (!*path) {
#if LAB9
            if (ip && path[-1] == '/') {
                inode_lock(ip);
                bool directory = is_directory(ip);
                inode_unlock(ip);
                if (!directory) {
                    inode_put(ip);
                    return 0;
                }
            }
#endif
            return ip;
        }
    }
    if (path && !parent)
        return ip;
    if (ip)
        inode_put(ip);
    return 0;
}

inode_t *
path_to_inode(const char *path)
{
    char name[MAXLEN_FILENAME];
    return resolve_path(path, name, false);
}

inode_t *
path_to_parent_inode(const char *path, char *name)
{
    return name ? resolve_path(path, name, true) : 0;
}
#endif
