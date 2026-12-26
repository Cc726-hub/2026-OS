/* Course test 4: device files. */
#include "help.h"

void
main(void)
{
    dentry_t entries[10];
    int dir = sys_open("dev", OPEN_READ);
    long len = sys_get_dentries(dir, entries, sizeof(entries));
    require(len == 8 * (long)sizeof(dentry_t) && sys_close(dir) == 0,
            "cannot list /dev");
    print_dentries(entries, len, "dev");
    require(sys_chdir("dev") == 0 && sys_open("stdin", OPEN_WRITE) == -1 &&
            sys_open("stdout", OPEN_READ) == -1 && sys_open("zero", OPEN_WRITE) == -1,
            "device access mode was not enforced");

    int zero = sys_open("zero", OPEN_READ);
    uint32_t words[32];
    for (unsigned i = 0; i < 32; i++)
        words[i] = UINT32_MAX;
    require(zero >= 0 && sys_read(zero, sizeof(words), words) == sizeof(words) &&
            sys_close(zero) == 0, "/dev/zero read failed");
    for (unsigned i = 0; i < 32; i++) {
        require(words[i] == 0, "/dev/zero returned nonzero data");
        fprintf(STDOUT, "%d ", (int)words[i]);
    }
    fprintf(STDOUT, "\n");

    int null = sys_open("null", OPEN_READ | OPEN_WRITE);
    require(null >= 0 && sys_write(null, sizeof(words), words) == sizeof(words) &&
            sys_read(null, sizeof(words), words) == 0 && sys_close(null) == 0,
            "/dev/null I/O failed");
    int gpt = sys_open("gpt0", OPEN_WRITE);
    require(gpt >= 0, "open gpt0 failed");
    for (int i = 1; i <= 4; i++) {
        char request[FS_PATH_BYTES];
        fprintf(STDOUT, "Q%d: ", i);
        len = sys_read(STDIN, sizeof(request), request);
        require(len > 1 && request[len - 1] == '\n', "incomplete console line");
        fprintf(STDOUT, "A%d: ", i);
        require(sys_write(gpt, len - 1, request) == len - 1, "gpt0 write failed");
    }
    require(sys_close(gpt) == 0, "close gpt0 failed");
    sys_exit(0);
}
