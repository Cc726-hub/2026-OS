/* Course test 2: regular files, descriptors, and directory entries. */
#include "help.h"

void
main(void)
{
    file_stat_t info;
    char *buffer = (char *)sys_mmap(MMAP_BEGIN, USER_PAGE_SIZE);
    require((uintptr_t)buffer == MMAP_BEGIN, "mmap failed");
    int root = sys_open("/", OPEN_READ);
    require(root >= 0, "open root failed");
    int copy = sys_dup(root);
    require(copy >= 0 && sys_fstat(copy, &info) == 0 && info.type == INODE_TYPE_DIR,
            "duplicated directory descriptor is invalid");
    print_fstat(&info, "root");
    require(sys_close(copy) == 0, "close duplicated descriptor failed");

    int abc = sys_open("/ABC.txt", OPEN_READ | OPEN_WRITE | OPEN_CREATE);
    require(abc >= 0, "create ABC.txt failed");
    static const char tail[] = "498:ABCDEFGHIJKLMNOPQRST 499:ABCDEFGHIJKLMNOPQRST ";
    require(sys_fstat(abc, &info) == 0, "fstat ABC.txt failed");
    if (info.size) {
        require(info.size == 12390 && sys_lseek(abc, 12340, LSEEK_SET) == 12340 &&
                sys_read(abc, 50, buffer) == 50, "persistent ABC.txt metadata differs");
        buffer[50] = 0;
        require(same_string(buffer, tail) && sys_lseek(abc, 0, LSEEK_SET) == 0,
                "persistent ABC.txt data differs");
        fprintf(STDOUT, "ABC.txt persisted\n");
    }
    for (int i = 0; i < 500; i++)
        fprintf(abc, "%d:ABCDEFGHIJKLMNOPQRST ", i);
    require(sys_fstat(abc, &info) == 0 && info.size == 12390 && info.offset == info.size,
            "ABC.txt size or offset is wrong");
    print_fstat(&info, "ABC.txt");
    require(sys_lseek(abc, 50, LSEEK_SUB) == 12340 &&
            sys_read(abc, 50, buffer) == 50, "read ABC.txt tail failed");
    buffer[50] = 0;
    require(same_string(buffer, tail), "ABC.txt tail differs");
    fprintf(STDOUT, "read data = %s\n", buffer);

    long len = sys_get_dentries(root, buffer, USER_PAGE_SIZE);
    require(len > 0 && len % sizeof(dentry_t) == 0, "get_dentries failed");
    print_dentries((dentry_t *)buffer, len, "root");
    require(sys_get_dentries(root, buffer, sizeof(dentry_t) - 1) == 0 &&
            sys_get_dentries(root, buffer, sizeof(dentry_t) + 1) == sizeof(dentry_t),
            "get_dentries returned a partial entry");

    copy = sys_dup(abc);
    require(copy >= 0 && sys_lseek(copy, UINT32_MAX, LSEEK_ADD) == 12390 &&
            sys_lseek(copy, UINT32_MAX, LSEEK_SUB) == 0, "lseek clamp failed");
    long child = sys_fork();
    require(child >= 0, "fork failed");
    if (child == 0) {
        require(sys_read(copy, 2, buffer) == 2 && buffer[0] == '0' && buffer[1] == ':',
                "child did not inherit the shared offset");
        sys_exit(0);
    }
    int status = 1;
    require(sys_wait(&status) == child && !status &&
            sys_fstat(abc, &info) == 0 && info.offset == 2, "fork and dup did not share offset");
    require(sys_read(copy, 1, 0) == 0 && sys_read(abc, 1, buffer) == 1 && buffer[0] == 'A',
            "failed copy advanced the shared offset");

    int filled[FS_FD_LIMIT];
    unsigned count = 0;
    while (count < FS_FD_LIMIT) {
        int fd = sys_dup(root);
        if (fd < 0)
            break;
        filled[count++] = fd;
    }
    require(count == FS_FD_LIMIT - 6 && sys_open("/should-not-exist", OPEN_CREATE | OPEN_WRITE) == -1,
            "per-process descriptor limit failed");
    while (count)
        require(sys_close(filled[--count]) == 0, "close failed");
    require(sys_open("/should-not-exist", OPEN_READ) == -1, "failed open created a file");
    require(sys_close(copy) == 0 && sys_close(abc) == 0 && sys_close(root) == 0 &&
            sys_munmap(buffer, USER_PAGE_SIZE) == 0, "close or munmap failed");
    sys_exit(0);
}
