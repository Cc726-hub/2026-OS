#include "file.h"
#include "printf.h"

void
proc_files_init(proc_files_t *files)
{
    files->cwd = inode_get(ROOT_INODE);
    files->fd[0] = file_open("/dev/stdin", OPEN_READ);
    files->fd[1] = file_open("/dev/stdout", OPEN_WRITE);
    files->fd[2] = file_open("/dev/stderr", OPEN_WRITE);
    if (!files->cwd || !files->fd[0] || !files->fd[1] || !files->fd[2])
        panic("proc_files_init: missing standard files");
}

void
proc_files_clone(proc_files_t *dst, const proc_files_t *src)
{
    for (unsigned i = 0; i < FS_FD_LIMIT; i++)
        if (src->fd[i])
            dst->fd[i] = file_dup(src->fd[i]);
    if (src->cwd)
        dst->cwd = inode_dup(src->cwd);
}

void
proc_files_release(proc_files_t *files)
{
    for (unsigned i = 0; i < FS_FD_LIMIT; i++) {
        if (files->fd[i]) {
            file_close(files->fd[i]);
            files->fd[i] = 0;
        }
    }
    if (files->cwd) {
        inode_put(files->cwd);
        files->cwd = 0;
    }
}
