/* Course test 3: relative paths, hard links, and inode reclamation. */
#include "help.h"

void
main(void)
{
    require(sys_print_cwd() == 0 && sys_mkdir("new_workdir") == 0 &&
            sys_chdir("../.././new_workdir") == 0 && sys_print_cwd() == 0,
            "cannot enter new_workdir");
    require(sys_mkdir("./2025_12_22") == 0 && sys_mkdir("2025_12_22/19:00/") == 0 &&
            sys_chdir("./2025_12_22/19:00") == 0 && sys_print_cwd() == 0,
            "cannot enter nested directory");
    require(sys_unlink(".") == -1 && sys_unlink("..") == -1 &&
            sys_unlink("/new_workdir") == -1 && sys_link(".", "/dir-link") == -1,
            "protected directory operation succeeded");
    int first = sys_open("./hello.txt", OPEN_READ | OPEN_WRITE | OPEN_CREATE);
    require(first >= 0 && sys_link("./hello.txt", "/link.txt") == 0 &&
            sys_link("./hello.txt", "/link.txt") == -1, "hard link failed");
    int second = sys_open("../../../link.txt", OPEN_READ | OPEN_WRITE);
    require(second >= 0, "open linked file failed");

    char bytes[32];
    static const char text[] = "hello world!";
    require(sys_write(second, sizeof(text) - 1, text) == sizeof(text) - 1 &&
            sys_read(first, sizeof(bytes), bytes) == sizeof(text) - 1,
            "linked file read/write failed");
    bytes[sizeof(text) - 1] = 0;
    require(same_string(bytes, text), "hard link data differs");
    fprintf(STDOUT, "read data = %s\n", bytes);
    file_stat_t a, b;
    require(sys_fstat(first, &a) == 0 && sys_fstat(second, &b) == 0 &&
            a.inode_num == b.inode_num && a.nlink == 2, "hard link status differs");
    print_fstat(&a, "hello.txt");

    require(sys_chdir("../../..") == 0 && sys_print_cwd() == 0, "cannot return to root");
    int root = sys_open("/", OPEN_READ);
    dentry_t entries[16];
    long len = sys_get_dentries(root, entries, sizeof(entries));
    require(len > 0, "root listing failed");
    print_dentries(entries, len, "root");

    require(sys_unlink("./link.txt") == 0 && sys_fstat(first, &a) == 0 && a.nlink == 1 &&
            sys_unlink("./new_workdir/2025_12_22/19:00/hello.txt") == 0 &&
            sys_unlink("./new_workdir/2025_12_22/19:00") == 0 &&
            sys_unlink("./new_workdir/2025_12_22") == 0 &&
            sys_unlink("./new_workdir") == 0, "unlink failed");
    require(sys_fstat(second, &b) == 0 && !b.nlink &&
            sys_lseek(second, 0, LSEEK_SET) == 0 && sys_read(second, 1, bytes) == 1 &&
            bytes[0] == 'h' && sys_open("/link.txt", OPEN_READ) == -1,
            "unlink did not preserve the open file");
    require(sys_close(first) == 0 && sys_close(second) == 0, "close unlinked file failed");
    long after = sys_get_dentries(root, entries, sizeof(entries));
    require(after == len - 2 * (long)sizeof(dentry_t), "deleted directory entries still listed");
    print_dentries(entries, after, "root");
    require(sys_close(root) == 0, "close root failed");

    long child = sys_fork();
    require(child >= 0, "fork failed");
    if (child == 0) {
        int fd = sys_open("/reap.txt", OPEN_CREATE | OPEN_WRITE);
        require(fd >= 0 && sys_fstat(fd, &a) == 0 &&
                sys_write(fd, sizeof(text), text) == sizeof(text) && sys_unlink("/reap.txt") == 0,
                "could not leave an unlinked file for wait");
        sys_exit(a.inode_num);
    }
    int status = -1;
    require(sys_wait(&status) == child && status > 0, "wait failed");
    int fd = sys_open("/reap.txt", OPEN_CREATE | OPEN_WRITE);
    require(fd >= 0 && sys_fstat(fd, &a) == 0 && (int)a.inode_num == status && !a.size &&
            sys_unlink("/reap.txt") == 0 && sys_close(fd) == 0, "wait did not reclaim the inode");
    sys_exit(0);
}
