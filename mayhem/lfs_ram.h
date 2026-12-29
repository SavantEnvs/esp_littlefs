// In-RAM block device + lfs_config shared by the harnesses and the selftest.
// esp_littlefs wraps vendored littlefs (src/littlefs); its VFS layer needs ESP-IDF and cannot
// build on host, so the harnesses drive the littlefs core through its public lfs_* API.
#ifndef LFS_RAM_H
#define LFS_RAM_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "lfs.h"

#define RAM_BLOCK_SIZE 512
#define RAM_BLOCK_COUNT 64
#define RAM_IMAGE_SIZE (RAM_BLOCK_SIZE * RAM_BLOCK_COUNT)

static uint8_t g_ram[RAM_IMAGE_SIZE];

static int ram_read(const struct lfs_config *c, lfs_block_t b, lfs_off_t off, void *buf, lfs_size_t size) {
    (void)c;
    if (b >= RAM_BLOCK_COUNT || off + size > RAM_BLOCK_SIZE) return LFS_ERR_IO;
    memcpy(buf, g_ram + (size_t)b * RAM_BLOCK_SIZE + off, size);
    return 0;
}
static int ram_prog(const struct lfs_config *c, lfs_block_t b, lfs_off_t off, const void *buf, lfs_size_t size) {
    (void)c;
    if (b >= RAM_BLOCK_COUNT || off + size > RAM_BLOCK_SIZE) return LFS_ERR_IO;
    memcpy(g_ram + (size_t)b * RAM_BLOCK_SIZE + off, buf, size);
    return 0;
}
static int ram_erase(const struct lfs_config *c, lfs_block_t b) {
    (void)c;
    if (b >= RAM_BLOCK_COUNT) return LFS_ERR_IO;
    memset(g_ram + (size_t)b * RAM_BLOCK_SIZE, 0xff, RAM_BLOCK_SIZE);
    return 0;
}
static int ram_sync(const struct lfs_config *c) { (void)c; return 0; }

static const struct lfs_config g_cfg = {
    .read = ram_read, .prog = ram_prog, .erase = ram_erase, .sync = ram_sync,
    .read_size = 16, .prog_size = 16,
    .block_size = RAM_BLOCK_SIZE, .block_count = RAM_BLOCK_COUNT,
    .block_cycles = 500, .cache_size = 64, .lookahead_size = 16,
};

// Load `n` image bytes; the rest of the device is erased flash (0xff).
static void ram_load(const uint8_t *data, size_t n) {
    memset(g_ram, 0xff, sizeof g_ram);
    if (n) memcpy(g_ram, data, n);
}

static int count_cb(void *p, lfs_block_t b) { (void)b; (*(unsigned *)p)++; return 0; }

// Walk the tree like an embedder listing and reading files. Bounded depth/entries are
// resource limits of the walk (not input filters).
static void walk(lfs_t *lfs, const char *path, int depth, unsigned *budget) {
    lfs_dir_t dir;
    if (lfs_dir_open(lfs, &dir, path) < 0) return;
    struct lfs_info info;
    while (*budget && lfs_dir_read(lfs, &dir, &info) > 0) {
        (*budget)--;
        if (!strcmp(info.name, ".") || !strcmp(info.name, "..")) continue;
        char sub[256];
        if (strlen(path) + strlen(info.name) + 2 > sizeof sub) continue;
        snprintf(sub, sizeof sub, "%s%s%s", path, strcmp(path, "/") ? "/" : "", info.name);
        struct lfs_info st;
        if (lfs_stat(lfs, sub, &st) < 0) continue;
        if (info.type == LFS_TYPE_DIR) {
            if (depth < 6) walk(lfs, sub, depth + 1, budget);
        } else {
            lfs_file_t f;
            if (lfs_file_open(lfs, &f, sub, LFS_O_RDONLY) >= 0) {
                char buf[128];
                int total = 0, r;
                lfs_file_size(lfs, &f);
                while (total < 8192 && (r = lfs_file_read(lfs, &f, buf, sizeof buf)) > 0) total += r;
                lfs_file_seek(lfs, &f, 0, LFS_SEEK_END);
                lfs_file_tell(lfs, &f);
                lfs_file_close(lfs, &f);
            }
            char attr[32];
            lfs_getattr(lfs, sub, 0x74, attr, sizeof attr);
        }
    }
    lfs_dir_tell(lfs, &dir);
    lfs_dir_rewind(lfs, &dir);
    lfs_dir_close(lfs, &dir);
}

static void fs_inspect(lfs_t *lfs) {
    struct lfs_fsinfo fi;
    lfs_fs_stat(lfs, &fi);
    unsigned n = 0;
    lfs_fs_traverse(lfs, count_cb, &n);
    lfs_fs_size(lfs);
    unsigned budget = 256;
    walk(lfs, "/", 0, &budget);
}
#endif
