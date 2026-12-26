#include "console.h"
#include "file.h"
#include "printf.h"
#include "string.h"

static long
write_console(uint32 len, uint64 src, bool user, bool error)
{
    pgtbl_t root = user ? myproc()->pgtbl : 0;
    char buffer[128];
    uint32 done = 0;
    while (done < len) {
        uint32 count = len - done < sizeof(buffer) ? len - done : sizeof(buffer);
        const char *data = (const char *)(src + done);
        if (user) {
            if (uvm_copyin(root, buffer, src + done, count))
                break;
            data = buffer;
        }
        console_output(data, count, error && !done);
        done += count;
    }
    return done;
}

static long
stdout_write(uint32 len, uint64 src, bool user)
{
    return write_console(len, src, user, false);
}

static long
stderr_write(uint32 len, uint64 src, bool user)
{
    return write_console(len, src, user, true);
}

static long
zero_read(uint32 len, uint64 dst, bool user)
{
    if (!user) {
        memset((void *)dst, 0, len);
        return len;
    }
    static const uint8 zeros[256];
    pgtbl_t root = myproc()->pgtbl;
    uint32 done = 0;
    while (done < len) {
        uint32 count = len - done < sizeof(zeros) ? len - done : sizeof(zeros);
        if (uvm_copyout(root, dst + done, zeros, count))
            break;
        done += count;
    }
    return done;
}

static long
null_read(uint32 len, uint64 dst, bool user)
{
    (void)len;
    (void)dst;
    (void)user;
    return 0;
}

static long
null_write(uint32 len, uint64 src, bool user)
{
    (void)src;
    (void)user;
    return len;
}

static bool
equals(const char *input, uint32 len, const char *question)
{
    for (uint32 i = 0; i < len; i++)
        if (!question[i] || input[i] != question[i])
            return false;
    return !question[len];
}

static long
gpt0_write(uint32 len, uint64 src, bool user)
{
    char request[FS_PATH_BYTES - 1];
    proc_t *p = myproc();
    if (len > sizeof(request))
        return 0;
    if (user) {
        if (uvm_copyin(p->pgtbl, request, src, len))
            return 0;
    } else {
        memcpy(request, (const void *)src, len);
    }
    if (equals(request, len, "Hello")) {
        printf("Hi, I am gpt0!\n");
    } else if (equals(request, len, "Guess who I am")) {
        printf("Your procid is %d and name is %s.\n", p->pid, p->name);
    } else if (equals(request, len, "How many free memory left")) {
        uint32 kernel, user_pages;
        pmem_stat(&kernel, &user_pages);
        printf("We have %d free pages in kernel space, %d free pages in user space!\n",
               (int)kernel, (int)user_pages);
    } else if (equals(request, len, "Good job")) {
        printf("Thanks for your kind words!\n");
    } else {
        printf("Sorry, I can not understand it.\n");
    }
    return len;
}

static const struct {
    const char *path;
    long (*read)(uint32 len, uint64 dst, bool user);
    long (*write)(uint32 len, uint64 src, bool user);
} devices[] = {
    {"/dev/stdin", console_read, 0},
    {"/dev/stdout", 0, stdout_write},
    {"/dev/stderr", 0, stderr_write},
    {"/dev/zero", zero_read, 0},
    {"/dev/null", null_read, null_write},
    {"/dev/gpt0", 0, gpt0_write},
};

#define DEVICE_COUNT (sizeof(devices) / sizeof(devices[0]))

int
device_init(void)
{
    inode_t *dir = path_to_inode("/dev");
    if (!dir)
        dir = path_create("/dev", INODE_TYPE_DIR, INODE_MAJOR_DEFAULT, INODE_MINOR_DEFAULT);
    if (!dir)
        return -1;
    inode_lock(dir);
    bool valid = dir->disk_info.type == INODE_TYPE_DIR;
    inode_unlock(dir);
    inode_put(dir);
    if (!valid)
        return -1;

    for (uint16_t major = 0; major < DEVICE_COUNT; major++) {
        const char *path = devices[major].path;
        inode_t *ip = path_to_inode(path);
        if (!ip)
            ip = path_create(path, INODE_TYPE_DEVICE, major, INODE_MINOR_DEFAULT);
        if (!ip)
            return -1;
        inode_lock(ip);
        valid = ip->disk_info.type == INODE_TYPE_DEVICE && ip->disk_info.major == major;
        inode_unlock(ip);
        inode_put(ip);
        if (!valid)
            return -1;
    }
    return 0;
}

bool
device_open_check(uint16_t major, uint32 mode)
{
    return major < DEVICE_COUNT &&
        (!(mode & OPEN_READ) || devices[major].read) &&
        (!(mode & OPEN_WRITE) || devices[major].write);
}

long
device_read(uint16_t major, uint32 len, uint64 dst, bool user)
{
    return device_open_check(major, OPEN_READ) ? devices[major].read(len, dst, user) : 0;
}

long
device_write(uint16_t major, uint32 len, uint64 src, bool user)
{
    return device_open_check(major, OPEN_WRITE) ? devices[major].write(len, src, user) : 0;
}
