/* Course test 1: argument passing and console streams. */
#include "help.h"

static char input[FS_PATH_BYTES];
static volatile int initialized = 9;

void
main(int argc, char *argv[])
{
    require(!input[0] && initialized == 9, "ELF .bss or .data initialization failed");
    initialized++;
    require(initialized == 10, "ELF .data write failed");
    require(!argv[argc] && !((uintptr_t)argv & 15), "invalid ELF argument vector");
    if (argc == EXEC_MAX_ARGS) {
        for (int i = 0; i < argc; i++) {
            for (unsigned j = 0; j < EXEC_ARG_BYTES - 1; j++)
                require(argv[i][j] == 'x', "bad argument at the stack boundary");
            require(!argv[i][EXEC_ARG_BYTES - 1], "missing argument terminator");
        }
        sys_exit(0);
    }
    require(argc == 4 && same_string(argv[0], "test_1") &&
            same_string(argv[1], "111") && same_string(argv[2], "222") &&
            same_string(argv[3], "333"), "bad course arguments");
    fprintf(STDOUT, "get %d argument:\n", argc);
    for (int i = 0; i < argc; i++)
        fprintf(STDOUT, "arg %d = %s\n", i, argv[i]);

    long heap = sys_brk(0);
    require(heap > 0 && sys_brk(heap - 1) == -1, "brk crossed the loaded image");
    require(sys_exec("/ABCD.txt", argv) == -1 && initialized == 10,
            "failed exec damaged the current image");
    long child = sys_fork();
    require(child >= 0, "fork failed");
    if (child == 0) {
        char longest[EXEC_ARG_BYTES];
        const char *args[EXEC_MAX_ARGS + 2];
        for (unsigned i = 0; i < sizeof(longest) - 1; i++)
            longest[i] = 'x';
        longest[sizeof(longest) - 1] = 0;
        for (unsigned i = 0; i <= EXEC_MAX_ARGS; i++)
            args[i] = longest;
        args[EXEC_MAX_ARGS + 1] = 0;
        require(sys_exec("./test_1", args) == -1, "exec accepted too many arguments");
        args[EXEC_MAX_ARGS] = 0;
        sys_exec("./test_1", args);
        require(0, "exec rejected 32 maximum-length arguments");
    }
    int status = 1;
    require(sys_wait(&status) == child && !status, "maximum argument exec failed");

    fprintf(STDOUT, "INPUT: ");
    long len = sys_read(STDIN, sizeof(input), input);
    require(len > 0, "stdin returned no data");
    fprintf(STDOUT, "OUTPUT: ");
    require(sys_write(STDOUT, len, input) == len && sys_write(STDERR, len, input) == len,
            "writing standard streams failed");
    sys_exit(0);
}
