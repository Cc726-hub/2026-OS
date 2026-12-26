#include "../sys.h"

void
user_main(void)
{
    static const char *const paths[] = {"./test_1", "./test_2", "./test_3", "./test_4"};
    for (unsigned i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
        if (TEST_CASE && i + 1 != TEST_CASE)
            continue;
        const char *const path = paths[i];
        print("LAB9 ");
        print(path + 2);
        print(" START\n");
        long pid = syscall(SYS_fork);
        if (pid == 0) {
            const char *argv[] = {path + 2, "111", "222", "333", 0};
            syscall(SYS_exec, path, argv);
            print("LAB9 exec failed\n");
            syscall(SYS_exit, 1);
        }
        int status;
        if (pid < 0 || syscall(SYS_wait, &status) != pid || status) {
            print("LAB9 FAIL\n");
            for (;;)
                syscall(SYS_sleep, 100);
        }
        print("LAB9 ");
        print(path + 2);
        print(" PASS\n");
    }
    print("LAB9 PASS\n");
    for (;;)
        syscall(SYS_sleep, 100);
}
