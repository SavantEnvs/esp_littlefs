// Known-answer functional tests of the littlefs core on the in-RAM device. Prints PASS/FAIL per test.
#include <stdio.h>
#include "lfs_ram.h"

static int fails;
#define CHECK(name, cond) do { int ok_ = !!(cond); printf("%s %s\n", ok_ ? "PASS" : "FAIL", name); if (!ok_) fails++; } while (0)

int main(void) {
    lfs_t lfs;
    lfs_file_t f;
    char buf[64];
    struct lfs_info info;

    CHECK("format", lfs_format(&lfs, &g_cfg) == 0);
    CHECK("mount", lfs_mount(&lfs, &g_cfg) == 0);
    CHECK("mkdir", lfs_mkdir(&lfs, "sub") == 0);
    CHECK("write_open", lfs_file_open(&lfs, &f, "sub/hello.txt", LFS_O_WRONLY | LFS_O_CREAT) == 0);
    CHECK("write", lfs_file_write(&lfs, &f, "hello littlefs", 14) == 14);
    CHECK("close", lfs_file_close(&lfs, &f) == 0);
    CHECK("stat_size", lfs_stat(&lfs, "sub/hello.txt", &info) == 0 && info.size == 14 && info.type == LFS_TYPE_REG);
    CHECK("stat_dir", lfs_stat(&lfs, "sub", &info) == 0 && info.type == LFS_TYPE_DIR);
    CHECK("unmount", lfs_unmount(&lfs) == 0);

    CHECK("remount", lfs_mount(&lfs, &g_cfg) == 0);
    memset(buf, 0, sizeof buf);
    CHECK("read_open", lfs_file_open(&lfs, &f, "sub/hello.txt", LFS_O_RDONLY) == 0);
    CHECK("read_content", lfs_file_read(&lfs, &f, buf, sizeof buf) == 14 && !memcmp(buf, "hello littlefs", 14));
    lfs_file_close(&lfs, &f);

    CHECK("rename", lfs_rename(&lfs, "sub/hello.txt", "world.txt") == 0);
    CHECK("renamed_gone", lfs_stat(&lfs, "sub/hello.txt", &info) == LFS_ERR_NOENT);
    CHECK("renamed_there", lfs_stat(&lfs, "world.txt", &info) == 0 && info.size == 14);

    // big file (multi-block CTZ list), verify every byte
    int ok = lfs_file_open(&lfs, &f, "big", LFS_O_WRONLY | LFS_O_CREAT) == 0;
    for (int i = 0; ok && i < 3000; i++) { uint8_t b = (uint8_t)(i * 7); ok = lfs_file_write(&lfs, &f, &b, 1) == 1; }
    CHECK("big_write", ok && lfs_file_close(&lfs, &f) == 0);
    ok = lfs_file_open(&lfs, &f, "big", LFS_O_RDONLY) == 0 && lfs_file_size(&lfs, &f) == 3000;
    for (int i = 0; ok && i < 3000; i++) { uint8_t b = 0; ok = lfs_file_read(&lfs, &f, &b, 1) == 1 && b == (uint8_t)(i * 7); }
    lfs_file_close(&lfs, &f);
    CHECK("big_read", ok);

    CHECK("truncate", lfs_file_open(&lfs, &f, "big", LFS_O_RDWR) == 0 && lfs_file_truncate(&lfs, &f, 100) == 0
                      && lfs_file_size(&lfs, &f) == 100 && lfs_file_close(&lfs, &f) == 0);

    // directory listing order: ".", "..", then names sorted
    lfs_dir_t d;
    const char *want[] = {".", "..", "big", "sub", "world.txt"};
    ok = lfs_dir_open(&lfs, &d, "/") == 0;
    for (int i = 0; ok && i < 5; i++) ok = lfs_dir_read(&lfs, &d, &info) == 1 && !strcmp(info.name, want[i]);
    ok = ok && lfs_dir_read(&lfs, &d, &info) == 0;
    lfs_dir_close(&lfs, &d);
    CHECK("dir_listing", ok);

    CHECK("remove_dir", lfs_remove(&lfs, "sub") == 0);
    CHECK("remove_file", lfs_remove(&lfs, "world.txt") == 0 && lfs_stat(&lfs, "world.txt", &info) == LFS_ERR_NOENT);
    CHECK("mkdir_exists", lfs_mkdir(&lfs, "big") == LFS_ERR_EXIST);
    CHECK("fs_stat", ({ struct lfs_fsinfo fi; lfs_fs_stat(&lfs, &fi) == 0 && fi.disk_version == 0x00020001 && fi.block_size == 512; }));
    lfs_unmount(&lfs);

    // a blank (erased) device is not a littlefs image
    ram_load(NULL, 0);
    CHECK("mount_blank_fails", lfs_mount(&lfs, &g_cfg) == LFS_ERR_CORRUPT);

    printf("selftest failures: %d\n", fails);
    return fails != 0;
}
