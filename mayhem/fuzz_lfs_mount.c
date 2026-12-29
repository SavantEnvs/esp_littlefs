// Fuzzes the littlefs on-flash image parser (as vendored by esp_littlefs): the input IS the flash
// image. Mount it, inspect the filesystem and walk/read every file via the public lfs_* API.
#include <stdio.h>
#include "lfs_ram.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    // The device holds RAM_IMAGE_SIZE bytes; a longer input is not an image of it.
    if (size > RAM_IMAGE_SIZE) return -1;
    ram_load(data, size);
    lfs_t lfs;
    if (lfs_mount(&lfs, &g_cfg) < 0) return -1;
    fs_inspect(&lfs);
    lfs_unmount(&lfs);
    return 0;
}
