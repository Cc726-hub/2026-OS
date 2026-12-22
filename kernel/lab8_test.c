#include "inode.h"

#if LAB8 && LAB8_TEST
#include "printf.h"
#include "string.h"

#define CHECK(condition) do { if (!(condition)) panic("LAB8: " #condition); } while (0)
#define STRESS_CHUNK (4 * PAGE_SIZE + 1110)

static uint8 pattern[STRESS_CHUNK];

static inode_t *
new_inode(uint16_t type)
{
    inode_t *ip = inode_create(type, INODE_MAJOR_DEFAULT, INODE_MINOR_DEFAULT);
    CHECK(ip);
    return ip;
}

static void
discard_inode(inode_t *ip)
{
    inode_lock(ip);
    ip->disk_info.nlink = 0;
    inode_unlock(ip);
    inode_put(ip);
}

static void
test_lifetime(void)
{
    inode_t *dir = new_inode(INODE_TYPE_DIR);
    inode_t *file = new_inode(INODE_TYPE_DATA);
    uint32 dir_number = dir->inode_num, file_number = file->inode_num;
    CHECK(dir_number != ROOT_INODE && dir_number != file_number);
    CHECK(inode_dup(file) == file);
    discard_inode(dir);
    CHECK(!inode_get(dir_number));
    discard_inode(file);
    inode_t *same = inode_get(file_number);
    CHECK(same == file);
    inode_put(same);
    inode_put(file);
    CHECK(!inode_get(file_number));

    file = new_inode(INODE_TYPE_DATA);
    CHECK(file->inode_num == dir_number);
    inode_lock(file);
    CHECK(file->disk_info.nlink == 1 && file->disk_info.size == 0);
    inode_delete(file);
    inode_unlock(file);
    inode_put(file);
    CHECK(!inode_get(dir_number));
    printf("LAB8 inode lifecycle PASS\n");
}

static void
test_file(void)
{
    inode_t *file = new_inode(INODE_TYPE_DATA);
    inode_lock(file);
    const uint32 total = (INODE_BLOCK_INDEX_2 + 2) * BLOCK_SIZE + 19;
    for (uint32 offset = 0; offset < total; offset += BLOCK_SIZE) {
        uint32 len = total - offset;
        if (len > BLOCK_SIZE)
            len = BLOCK_SIZE;
        memset(pattern, 'A' + offset / BLOCK_SIZE % 26, len);
        CHECK(inode_write_data(file, offset, len, pattern, false) == len);
    }
    CHECK(file->disk_info.size == total && file->disk_info.index[INODE_INDEX_2]);
    CHECK(inode_write_data(file, total + 1, 1, pattern, false) == 0);
    CHECK(inode_write_data(file, 1, UINT32_MAX, pattern, false) == 0);
    uint32 number = file->inode_num;
    inode_unlock(file);
    inode_put(file);

    file = inode_get(number);
    CHECK(file);
    inode_lock(file);
    const uint32 boundaries[] = {1, INODE_BLOCK_INDEX_1,
                                INODE_BLOCK_INDEX_1 + INODE_INDEX_ENTRIES, INODE_BLOCK_INDEX_2};
    for (unsigned i = 0; i < sizeof(boundaries) / sizeof(boundaries[0]); i++) {
        char data[4];
        CHECK(inode_read_data(file, boundaries[i] * BLOCK_SIZE - 2, 4, data, false) == 4);
        CHECK(data[0] == 'A' + (boundaries[i] - 1) % 26 && data[0] == data[1]);
        CHECK(data[2] == 'A' + boundaries[i] % 26 && data[2] == data[3]);
    }
    CHECK(inode_read_data(file, total - 2, 4, pattern, false) == 2);
    CHECK(inode_read_data(file, total, 1, pattern, false) == 0);
    CHECK(inode_write_data(file, 1, 4, "EDIT", false) == 4);
    CHECK(inode_read_data(file, 0, 5, pattern, false) == 5);
    CHECK(pattern[0] == 'A' && pattern[1] == 'E' && pattern[4] == 'T');

    uint64 user = USER_STACK_TOP - 16;
    CHECK(inode_read_data(file, 1, 4, (void *)user, true) == 4);
    CHECK(inode_write_data(file, total, 4, (const void *)user, true) == 4);
    CHECK(inode_read_data(file, total, 4, pattern, false) == 4);
    CHECK(pattern[0] == 'E' && pattern[3] == 'T');
    CHECK(inode_write_data(file, total + 4, 1, (const void *)0, true) == 0);
    CHECK(file->disk_info.size == total + 4);
    inode_unlock(file);
    discard_inode(file);
    printf("LAB8 inode data PASS (direct, single and double indirect)\n");
}

static void
test_directory(void)
{
    inode_t *root = path_to_inode("////");
    CHECK(root && root->inode_num == ROOT_INODE);
    inode_lock(root);
    CHECK(dentry_search(root, ".") == ROOT_INODE && dentry_search(root, "..") == ROOT_INODE);
    CHECK(dentry_search(root, "missing") == INVALID_INODE_NUM);
    dentry_print(root);
    inode_unlock(root);
    inode_put(root);

    const char *paths[] = {"/ABCD.txt", "/abcd.txt"};
    for (unsigned i = 0; i < 2; i++) {
        inode_t *file = path_to_inode(paths[i]);
        CHECK(file);
        inode_lock(file);
        char value[10] = {0};
        CHECK(inode_read_data(file, 0, 9, value, false) == 9);
        for (unsigned j = 0; j < 9; j++)
            CHECK(value[j] == (i ? 'a' : 'A') + j);
        printf("LAB8 %s: %s\n", paths[i], value);
        inode_unlock(file);
        inode_put(file);
    }

    inode_t *dir = new_inode(INODE_TYPE_DIR);
    inode_lock(dir);
    char name[] = "entry00";
    for (unsigned i = 0; i < DENTRY_PER_BLOCK; i++) {
        name[5] = '0' + i / 10;
        name[6] = '0' + i % 10;
        CHECK(dentry_create(dir, ROOT_INODE, name) == i * DISK_DENTRY_SIZE);
    }
    CHECK(dentry_create(dir, ROOT_INODE, "overflow") == INVALID_INODE_NUM);
    CHECK(dentry_delete(dir, "entry05") == ROOT_INODE);
    CHECK(dentry_search(dir, "entry06") == ROOT_INODE);
    CHECK(dentry_create(dir, ROOT_INODE, "entry06") == INVALID_INODE_NUM);
    CHECK(dentry_create(dir, ROOT_INODE, "reused") == 5 * DISK_DENTRY_SIZE);
    CHECK(dir->disk_info.size == BLOCK_SIZE);
    inode_unlock(dir);
    discard_inode(dir);
    printf("LAB8 directory entries PASS\n");
}

static void
link_inode(inode_t *dir, inode_t *child, const char *name)
{
    inode_lock(dir);
    CHECK(dentry_create(dir, child->inode_num, name) != INVALID_INODE_NUM);
    inode_unlock(dir);
}

static void
remove_link(inode_t *dir, inode_t *child, const char *name)
{
    inode_lock(dir);
    CHECK(dentry_delete(dir, name) == child->inode_num);
    inode_unlock(dir);
    discard_inode(child);
}

static void
create_tree(void)
{
    inode_t *root = inode_get(ROOT_INODE);
    inode_t *outer = new_inode(INODE_TYPE_DIR);
    inode_t *inner = new_inode(INODE_TYPE_DIR);
    inode_t *file = new_inode(INODE_TYPE_DATA);
    link_inode(root, outer, "AABBC");
    link_inode(outer, inner, "aaabb");
    link_inode(inner, file, "file.txt");
    inode_lock(file);
    const char content[] = "This is file context!";
    CHECK(inode_write_data(file, 0, sizeof(content), content, false) == sizeof(content));
    inode_unlock(file);
    inode_put(file);
    inode_put(inner);
    inode_put(outer);
    inode_put(root);
}

static void
test_path(void)
{
    const char *path = "///AABBC///aaabb/file.txt";
    char name[MAXLEN_FILENAME];
    inode_t *file = path_to_inode(path);
    inode_t *inner = path_to_parent_inode(path, name);
    CHECK(file && inner);
    for (unsigned i = 0; i < sizeof("file.txt"); i++)
        CHECK(name[i] == "file.txt"[i]);
    inode_lock(inner);
    CHECK(dentry_search(inner, name) == file->inode_num);
    inode_unlock(inner);
    CHECK(!path_to_inode("/AABBC/missing"));
    CHECK(!path_to_inode("/AABBC/aaabb/file.txt/child"));
    CHECK(!path_to_parent_inode("/ABCD.txt/child", name));
    CHECK(!path_to_parent_inode("////", name));
    CHECK(!path_to_inode("relative"));
    CHECK(!path_to_inode("/aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));
    inode_lock(file);
    char data[32];
    const char expected[] = "This is file context!";
    CHECK(inode_read_data(file, 0, sizeof(data), data, false) == sizeof(expected));
    for (unsigned i = 0; i < sizeof(expected); i++)
        CHECK(data[i] == expected[i]);
    printf("LAB8 path: %s\n", data);
    inode_unlock(file);

    inode_t *root = inode_get(ROOT_INODE);
    inode_t *outer = path_to_inode("/AABBC");
    CHECK(root && outer);
    remove_link(inner, file, "file.txt");
    remove_link(outer, inner, "aaabb");
    remove_link(root, outer, "AABBC");
    inode_put(root);
    CHECK(!path_to_inode(path));
    printf("LAB8 absolute path and parent lookup PASS\n");
}

static void
test_stress(void)
{
    inode_t *file = new_inode(INODE_TYPE_DATA);
    inode_lock(file);
    for (unsigned i = 0; i < STRESS_CHUNK; i++)
        pattern[i] = 'A' + i % 8;
    uint32 size = STRESS_CHUNK * 10000;
    for (uint32 offset = 0; offset < size; offset += STRESS_CHUNK)
        CHECK(inode_write_data(file, offset, STRESS_CHUNK, pattern, false) == STRESS_CHUNK);
    char tail[8];
    CHECK(inode_read_data(file, size - 8, sizeof(tail), tail, false) == sizeof(tail));
    for (unsigned i = 0; i < sizeof(tail); i++)
        CHECK(tail[i] == pattern[STRESS_CHUNK - 8 + i]);
    inode_unlock(file);
    discard_inode(file);
    printf("LAB8 %d-byte stress PASS\n", (int)size);
}

static void
test_disk_full(void)
{
    uint32 limit = sb.data_blocks == 18 ? INODE_BLOCK_INDEX_1 : INODE_BLOCK_INDEX_2;
    inode_t *file = new_inode(INODE_TYPE_DATA);
    inode_lock(file);
    for (uint32 i = 0; i < limit; i++)
        CHECK(inode_write_data(file, i * BLOCK_SIZE, BLOCK_SIZE, pattern, false) == BLOCK_SIZE);
    CHECK(inode_write_data(file, limit * BLOCK_SIZE, 1, pattern, false) == 0);
    CHECK(file->disk_info.size == limit * BLOCK_SIZE);
    CHECK(!file->disk_info.index[limit == INODE_BLOCK_INDEX_1 ? INODE_INDEX_1 : INODE_INDEX_2]);
    long first = bitmap_alloc_block();
    CHECK(first >= 0);
    if (limit == INODE_BLOCK_INDEX_2) {
        long second = bitmap_alloc_block();
        CHECK(second >= 0 && bitmap_free_block(second) == 0);
    }
    CHECK(bitmap_free_block(first) == 0);
    inode_unlock(file);
    discard_inode(file);
    printf("LAB8 disk full rollback PASS\n");
}

void
lab8_test(void)
{
    switch (TEST_CASE) {
    case 1:
        create_tree();
        printf("LAB8 REBOOT READY\n");
        return;
    case 2:
        test_path();
        break;
    case 3:
        test_stress();
        break;
    case 4:
        test_disk_full();
        break;
    default:
        test_lifetime();
        test_file();
        test_directory();
        create_tree();
        test_path();
        break;
    }
    printf("LAB8 PASS\n");
}
#endif
