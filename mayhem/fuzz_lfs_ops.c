// Fuzzes littlefs's write path on arbitrary images. Input = u16le image length | image | op script.
// Mount the image (format only if it does not mount, as a real caller does), run the bounded op
// script (3 bytes/op), mkconsistent/gc, remount and walk the result.
#include <stdio.h>
#include "lfs_ram.h"

static void name_of(char *out, size_t n, uint8_t v, int dir) {
    snprintf(out, n, dir ? "d%u/f%u" : "f%u", (v >> 3) & 3, v & 7);
}

static void run_op(lfs_t *lfs, uint8_t op, uint8_t a, uint8_t b) {
    char p1[32], p2[32];
    name_of(p1, sizeof p1, a, b & 1);
    name_of(p2, sizeof p2, b, a & 1);
    uint8_t buf[256];
    lfs_file_t f;
    switch (op % 9) {
    case 0: case 1: { // write (or append) b*16 bytes
        if (lfs_file_open(lfs, &f, p1, LFS_O_WRONLY | LFS_O_CREAT | (op % 9 ? LFS_O_APPEND : LFS_O_TRUNC)) < 0) break;
        size_t len = (size_t)b * 16;
        for (size_t i = 0; i < sizeof buf; i++) buf[i] = (uint8_t)(a + i);
        while (len) {
            size_t c = len < sizeof buf ? len : sizeof buf;
            if (lfs_file_write(lfs, &f, buf, c) < 0) break;
            len -= c;
        }
        lfs_file_close(lfs, &f);
        break; }
    case 2: lfs_remove(lfs, p1); break;
    case 3: lfs_rename(lfs, p1, p2); break;
    case 4: { char d[16]; snprintf(d, sizeof d, "d%u", a & 3); lfs_mkdir(lfs, d); break; }
    case 5:
        if (lfs_file_open(lfs, &f, p1, LFS_O_RDWR) >= 0) {
            lfs_file_truncate(lfs, &f, (lfs_off_t)b * 8);
            lfs_file_read(lfs, &f, buf, sizeof buf);
            lfs_file_close(lfs, &f);
        }
        break;
    case 6: lfs_fs_gc(lfs); break;
    case 7: lfs_fs_mkconsistent(lfs); break;
    default: { struct lfs_info i; lfs_stat(lfs, p1, &i); lfs_setattr(lfs, p1, 0x74, &b, 1); break; }
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2) return -1;
    size_t img = data[0] | (data[1] << 8);
    if (img > RAM_IMAGE_SIZE || img > size - 2) return -1;
    ram_load(data + 2, img);
    const uint8_t *s = data + 2 + img;
    size_t sn = size - 2 - img;
    lfs_t lfs;
    if (lfs_mount(&lfs, &g_cfg) < 0) {
        if (lfs_format(&lfs, &g_cfg) < 0 || lfs_mount(&lfs, &g_cfg) < 0) return 0;
    }
    for (size_t i = 0; i + 3 <= sn && i < 3 * 64; i += 3) run_op(&lfs, s[i], s[i + 1], s[i + 2]);
    lfs_fs_mkconsistent(&lfs);
    lfs_unmount(&lfs);
    if (lfs_mount(&lfs, &g_cfg) >= 0) {
        fs_inspect(&lfs);
        lfs_unmount(&lfs);
    }
    return 0;
}
