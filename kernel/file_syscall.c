#include <uapi/syscall.h>
#include "file.h"
#include "printf.h"
#include "syscall.h"

static int
next_fd(proc_t *p)
{
    for (int fd = 0; fd < FS_FD_LIMIT; fd++)
        if (!p->files.fd[fd])
            return fd;
    return -1;
}

static file_t *
get_file(proc_t *p, uint64 fd)
{
    return fd < FS_FD_LIMIT ? p->files.fd[fd] : 0;
}

long
sys_exec(proc_t *p, const uint64 *args)
{
    char path[FS_PATH_BYTES];
    if (uvm_copyin_str(p->pgtbl, path, args[0], sizeof(path)))
        return -1;
    if (!args[1])
        return proc_exec(p, path, 0, 0);

    _Static_assert(EXEC_MAX_ARGS * EXEC_ARG_BYTES <= PAGE_SIZE, "argument scratch page");
    char (*strings)[EXEC_ARG_BYTES] = pmem_try_alloc(true);
    if (!strings)
        return -1;
    const char *argv[EXEC_MAX_ARGS];
    long result = -1;
    for (unsigned i = 0; i <= EXEC_MAX_ARGS; i++) {
        uint64 user_arg;
        if (uvm_copyin(p->pgtbl, &user_arg, args[1] + i * sizeof(user_arg), sizeof(user_arg)))
            break;
        if (!user_arg) {
            result = proc_exec(p, path, argv, i);
            break;
        }
        if (i == EXEC_MAX_ARGS ||
            uvm_copyin_str(p->pgtbl, strings[i], user_arg, EXEC_ARG_BYTES))
            break;
        argv[i] = strings[i];
    }
    pmem_free((uint64)strings, true);
    return result;
}

long
sys_open(proc_t *p, const uint64 *args)
{
    int fd = next_fd(p);
    char path[FS_PATH_BYTES];
    if (fd < 0 || args[1] > UINT32_MAX ||
        uvm_copyin_str(p->pgtbl, path, args[0], sizeof(path)))
        return -1;
    file_t *file = file_open(path, args[1]);
    if (!file)
        return -1;
    p->files.fd[fd] = file;
    return fd;
}

long
sys_close(proc_t *p, const uint64 *args)
{
    file_t *file = get_file(p, args[0]);
    if (!file)
        return -1;
    p->files.fd[args[0]] = 0;
    file_close(file);
    return 0;
}

long
sys_read(proc_t *p, const uint64 *args)
{
    file_t *file = get_file(p, args[0]);
    return file && args[1] <= UINT32_MAX ? file_read(file, args[1], args[2], true) : 0;
}

long
sys_write(proc_t *p, const uint64 *args)
{
    file_t *file = get_file(p, args[0]);
    return file && args[1] <= UINT32_MAX ? file_write(file, args[1], args[2], true) : 0;
}

long
sys_lseek(proc_t *p, const uint64 *args)
{
    file_t *file = get_file(p, args[0]);
    if (!file || args[1] > UINT32_MAX || args[2] > LSEEK_SUB)
        return -1;
    return file_seek(file, args[1], args[2]);
}

long
sys_dup(proc_t *p, const uint64 *args)
{
    file_t *file = get_file(p, args[0]);
    int fd = next_fd(p);
    if (!file || fd < 0)
        return -1;
    p->files.fd[fd] = file_dup(file);
    return fd;
}

long
sys_fstat(proc_t *p, const uint64 *args)
{
    file_t *file = get_file(p, args[0]);
    if (!file)
        return -1;
    file_stat_t info;
    file_stat(file, &info);
    return uvm_copyout(p->pgtbl, args[1], &info, sizeof(info));
}

long
sys_get_dentries(proc_t *p, const uint64 *args)
{
    file_t *file = get_file(p, args[0]);
    if (!file || args[2] > UINT32_MAX)
        return -1;
    return file_get_dentries(file, args[2], args[1], true);
}

long
sys_mkdir(proc_t *p, const uint64 *args)
{
    char path[FS_PATH_BYTES];
    if (uvm_copyin_str(p->pgtbl, path, args[0], sizeof(path)))
        return -1;
    inode_t *ip = path_create(path, INODE_TYPE_DIR, INODE_MAJOR_DEFAULT, INODE_MINOR_DEFAULT);
    if (!ip)
        return -1;
    inode_put(ip);
    return 0;
}

long
sys_chdir(proc_t *p, const uint64 *args)
{
    char path[FS_PATH_BYTES];
    if (uvm_copyin_str(p->pgtbl, path, args[0], sizeof(path)))
        return -1;
    inode_t *ip = path_to_inode(path);
    if (!ip)
        return -1;
    inode_lock(ip);
    bool directory = ip->disk_info.type == INODE_TYPE_DIR && ip->disk_info.nlink;
    inode_unlock(ip);
    if (!directory) {
        inode_put(ip);
        return -1;
    }
    inode_t *old = p->files.cwd;
    p->files.cwd = ip;
    if (old)
        inode_put(old);
    return 0;
}

long
sys_print_cwd(proc_t *p, const uint64 *args)
{
    (void)args;
    char path[FS_PATH_BYTES];
    int offset = inode_to_path(p->files.cwd, path, sizeof(path));
    if (offset < 0)
        return -1;
    printf("%s\n", path + offset);
    return 0;
}

long
sys_link(proc_t *p, const uint64 *args)
{
    char old_path[FS_PATH_BYTES], new_path[FS_PATH_BYTES];
    if (uvm_copyin_str(p->pgtbl, old_path, args[0], sizeof(old_path)) ||
        uvm_copyin_str(p->pgtbl, new_path, args[1], sizeof(new_path)))
        return -1;
    return path_link(old_path, new_path);
}

long
sys_unlink(proc_t *p, const uint64 *args)
{
    char path[FS_PATH_BYTES];
    if (uvm_copyin_str(p->pgtbl, path, args[0], sizeof(path)))
        return -1;
    return path_unlink(path);
}
