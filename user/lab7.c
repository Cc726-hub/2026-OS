#include "sys.h"

#if LAB7 && !LAB8
#include <uapi/disk.h>
#include <uapi/vm.h>

#define TEST_BLOCK 5000
static const char pattern[] = "ABCDEFGH";

static void
check(int ok, const char *step)
{
    if (ok)
        return;
    print("LAB7 FAIL ");
    print(step);
    print("\n");
    syscall(SYS_exit, 1);
    for (;;)
        ;
}

static void
check_data(const char *data)
{
    for (unsigned i = 0; i < BLOCK_SIZE; i++) {
        char expected = i < sizeof(pattern) - 1 ? pattern[i] : 0;
        check(data[i] == expected, "block contents");
    }
}

static void
test_cache(void)
{
    char data[BLOCK_SIZE], result[BLOCK_SIZE];
    for (unsigned i = 0; i < BLOCK_SIZE; i++)
        data[i] = i < sizeof(pattern) - 1 ? pattern[i] : 0;

    long handle = syscall(SYS_get_block, TEST_BLOCK);
    check(handle > 0, "get block");
    if (TEST_CASE == 0) {
        check(!syscall(SYS_write_block, handle, data), "write block");
        unsigned long bad = USER_VA_MAX - 2 * BLOCK_SIZE - 16;
        check(syscall(SYS_write_block, handle, bad) == -1, "partial copyin");
    }
    check(!syscall(SYS_read_block, handle, result), "read block");
    check_data(result);
    check(!syscall(SYS_put_block, handle), "put block");
    check(syscall(SYS_put_block, handle) == -1, "stale handle");
    if (TEST_CASE == 1)
        return;

    check(!syscall(SYS_flush_buffer, N_BUFFER), "discard cache pages");
    long handles[8];
    static const int order[] = {0, 3, 7, 2, 4, 1, 5, 6};
    for (unsigned i = 0; i < 5; i++) {
        handles[i] = syscall(SYS_get_block, TEST_BLOCK + order[i]);
        check(handles[i] > 0, "get cache sequence");
    }
    check(!syscall(SYS_read_block, handles[0], result), "reload after flush");
    check_data(result);
    check(syscall(SYS_get_block, TEST_BLOCK) == -1, "duplicate handle");
    print("LAB7 cache held\n");
    syscall(SYS_show_buffer);
    check(!syscall(SYS_put_block, handles[2]) && !syscall(SYS_put_block, handles[0]) &&
          !syscall(SYS_put_block, handles[4]), "put cache sequence");
    print("LAB7 cache released\n");
    syscall(SYS_show_buffer);
    check(!syscall(SYS_flush_buffer, 3), "flush inactive");
    print("LAB7 cache flushed\n");
    syscall(SYS_show_buffer);
    check(!syscall(SYS_put_block, handles[1]) && !syscall(SYS_put_block, handles[3]),
          "release active");

    if (N_BUFFER == 8) {
        for (unsigned i = 0; i < 8; i++) {
            handles[i] = syscall(SYS_get_block, TEST_BLOCK + order[i]);
            check(handles[i] > 0, "fill cache");
        }
        check(syscall(SYS_get_block, TEST_BLOCK + 8) == -1, "all buffers pinned");
        for (unsigned i = 0; i < 8; i++)
            check(!syscall(SYS_put_block, handles[i]), "unpin cache");
        handle = syscall(SYS_get_block, TEST_BLOCK + 8);
        check(handle > 0, "evict LRU buffer");
        print("LAB7 cache evicted\n");
        syscall(SYS_show_buffer);
        check(!syscall(SYS_put_block, handle), "release replacement");
    }
}

static void
test_bitmap(void)
{
    long blocks[20], inodes[20];
    for (int i = 0; i < 20; i++) {
        blocks[i] = syscall(SYS_alloc_block);
        inodes[i] = syscall(SYS_alloc_inode);
        check(blocks[i] > 0 && (!i || blocks[i] == blocks[i - 1] + 1) &&
              inodes[i] == i, "sequential bitmap allocation");
    }
    check(!syscall(SYS_flush_buffer, N_BUFFER) && !syscall(SYS_show_bitmap, 0) &&
          !syscall(SYS_show_bitmap, 1), "show allocated bits from disk");
    for (int i = 0; i < 20; i += 2) {
        check(!syscall(SYS_free_block, blocks[i]) && !syscall(SYS_free_inode, inodes[i]),
              "bitmap free");
    }
    check(syscall(SYS_alloc_block) == blocks[0] && syscall(SYS_alloc_inode) == inodes[0],
          "reuse lowest free bit");
    check(!syscall(SYS_free_block, blocks[0]) && !syscall(SYS_free_inode, inodes[0]),
          "release reused bits");
    for (int i = 1; i < 20; i += 2) {
        check(!syscall(SYS_free_block, blocks[i]) && !syscall(SYS_free_inode, inodes[i]),
              "free remaining bits");
    }
    check(syscall(SYS_free_block, 0) == -1 && syscall(SYS_free_inode, -1) == -1 &&
          syscall(SYS_free_inode, 0) == -1 && syscall(SYS_show_bitmap, 2) == -1,
          "reject invalid bitmap operation");
}

static void
test_processes(void)
{
    long handle = syscall(SYS_get_block, TEST_BLOCK + 10);
    check(handle > 0, "parent handle");
    long child = syscall(SYS_fork);
    check(child >= 0, "fork");
    if (!child) {
        check(syscall(SYS_put_block, handle) == -1, "foreign handle");
        check(syscall(SYS_get_block, TEST_BLOCK + 11) > 0, "child handle");
        syscall(SYS_exit, 42);
    }
    int status;
    check(syscall(SYS_wait, &status) == child && status == 42, "wait child");
    check(!syscall(SYS_put_block, handle), "parent put");
    handle = syscall(SYS_get_block, TEST_BLOCK + 11);
    check(handle > 0 && !syscall(SYS_put_block, handle), "reclaim child buffer");

    for (int i = 0; i < 4; i++) {
        child = syscall(SYS_fork);
        check(child >= 0, "fork allocator");
        if (!child) {
            long inode = syscall(SYS_alloc_inode);
            syscall(SYS_exit, inode);
        }
    }
    unsigned allocated = 0;
    for (int i = 0; i < 4; i++) {
        check(syscall(SYS_wait, &status) > 0 && status >= 0 && status < 4,
              "concurrent allocation");
        check(!(allocated & (1U << status)), "unique concurrent allocation");
        allocated |= 1U << status;
    }
    for (int i = 0; i < 4; i++)
        check(!syscall(SYS_free_inode, i), "free concurrent allocation");
}

static void
test_boundary(void)
{
    long block = syscall(SYS_alloc_block);
    long inode = syscall(SYS_alloc_inode);
    check(block > BIT_PER_BLOCK && inode == BIT_PER_BLOCK, "second bitmap block");
    check(syscall(SYS_alloc_block) == -1 && syscall(SYS_alloc_inode) == -1,
          "stop at last valid bit");
    check(!syscall(SYS_free_block, block) && !syscall(SYS_free_inode, inode),
          "free across bitmap boundary");
    check(syscall(SYS_alloc_block) == block && syscall(SYS_alloc_inode) == inode,
          "reuse last bit");
}

void
user_main(void)
{
    print("hello, world!\n");
    if (TEST_CASE == 2) {
        test_boundary();
        print("LAB7 BITMAP BOUNDARY PASS\n");
    } else {
        if (TEST_CASE == 0)
            test_bitmap();
        test_cache();
        if (TEST_CASE == 1) {
            print("LAB7 REBOOT PASS\n");
        } else {
            test_processes();
            print("LAB7 PASS\n");
        }
    }
    syscall(SYS_exit, 0);
}
#endif
