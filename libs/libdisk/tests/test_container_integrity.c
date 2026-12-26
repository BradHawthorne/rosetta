/* Disk bytes must remain meaningful to readers other than libdisk itself. */
#include "libdisk.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
static void check(int ok, const char *message) {
    if (!ok) { fprintf(stderr, "FAIL: %s\n", message); failures++; }
}
static void put32(uint8_t *p, uint32_t n) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(n >> (8 * i));
}
static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void check_bitmap(uint32_t blocks) {
    disk_image_t *disk = libdisk_create(blocks, "BITMAP");
    check(disk != NULL, "create bitmap fixture");
    if (!disk) return;
    uint32_t bitmap_blocks = (blocks + 4095) / 4096;
    uint32_t free_count = 0;
    for (uint32_t b = 0; b < bitmap_blocks; ++b) {
        uint8_t bitmap[512];
        if (libdisk_read_block(disk, 6 + b, bitmap) != 0) {
            check(0, "read volume bitmap");
            break;
        }
        for (uint32_t bit = 0; bit < 4096; ++bit) {
            uint32_t block = b * 4096 + bit;
            int available = !!(bitmap[bit / 8] & (0x80u >> (bit % 8)));
            if (block >= 6 + bitmap_blocks && block < blocks) free_count += available;
            else if (available) {
                check(0, block >= blocks ? "nonexistent block is marked free" :
                                          "system block is marked free");
                /* One failure per volume keeps the negative control readable. */
                goto done;
            }
        }
    }
    check(free_count == blocks - 6 - bitmap_blocks, "all usable blocks are free");
    check(free_count == libdisk_get_free_blocks(disk), "bitmap agrees with free count");
done:
    libdisk_free(disk);
}

static void check_metadata(int with_comment) {
    static const uint8_t creator[] = {0x00, 0x23, 0x80, 0xFF, 0x41};
    static const uint8_t comment[] = {'n', 'o', 't', 'e'};
    uint8_t header[64] = {0}, payload[512];
    memset(payload, 0xA6, sizeof(payload));
    memcpy(header, "2IMGTEST", 8);
    header[8] = 64;
    header[10] = 1;
    put32(header + 12, 1);
    put32(header + 20, 1);
    put32(header + 24, 64);
    put32(header + 28, sizeof(payload));
    if (with_comment) {
        put32(header + 32, 64 + sizeof(payload));
        put32(header + 36, sizeof(comment));
    }
    put32(header + 40, 64 + sizeof(payload) + (with_comment ? sizeof(comment) : 0));
    put32(header + 44, sizeof(creator));
    char input[L_tmpnam], output[L_tmpnam];
    if (!tmpnam(input) || !tmpnam(output)) { check(0, "temporary paths"); return; }
    FILE *f = fopen(input, "wb");
    if (!f) { check(0, "create metadata fixture"); return; }
    int written = fwrite(header, 1, sizeof(header), f) == sizeof(header) &&
                  fwrite(payload, 1, sizeof(payload), f) == sizeof(payload);
    if (with_comment) written &= fwrite(comment, 1, sizeof(comment), f) == sizeof(comment);
    written &= fwrite(creator, 1, sizeof(creator), f) == sizeof(creator);
    written &= fclose(f) == 0;
    check(written, "write metadata fixture");
    disk_image_t *disk = libdisk_load(input);
    check(disk != NULL, "load creator metadata fixture");
    if (disk) {
        check(libdisk_save(disk, output, DISK_FMT_2MG) == 0, "save creator metadata");
        libdisk_free(disk);
        f = fopen(output, "rb");
        if (f) {
            uint8_t saved[64], actual[sizeof(creator)], data[512];
            int readable = fread(saved, 1, sizeof(saved), f) == sizeof(saved);
            check(readable, "read output header");
            if (readable) {
                uint32_t offset = get32(saved + 40);
                check(offset == get32(header + 40), "creator offset follows disk data and optional comment");
                check(get32(saved + 44) == sizeof(creator), "creator length preserved");
                check(fread(data, 1, sizeof(data), f) == sizeof(data) &&
                      memcmp(data, payload, sizeof(data)) == 0, "disk payload preserved");
                check(fseek(f, (long)offset, SEEK_SET) == 0 &&
                      fread(actual, 1, sizeof(actual), f) == sizeof(actual) &&
                      memcmp(actual, creator, sizeof(actual)) == 0, "creator bytes reachable through header");
            }
            fclose(f);
        } else check(0, "open saved metadata image");
        disk = libdisk_load(output);
        check(disk != NULL, "reload saved metadata image");
        if (disk) {
            libdisk_img2_info_t info;
            check(libdisk_get_img2_info(disk, &info) == 0 && info.creator_offset != 0 &&
                  info.creator_length == sizeof(creator), "creator survives reload");
            libdisk_free(disk);
        }
    }
    remove(input);
    remove(output);
}

int main(void) {
    check_bitmap(280);
    check_bitmap(281); /* partial bitmap byte */
    check_bitmap(4096); /* exact bitmap block */
    check_bitmap(4097); /* second bitmap block, partial byte */
    check_bitmap(65535); /* maximum ProDOS volume */
    check_metadata(0);
    check_metadata(1);
    if (!failures) puts("PASS: container integrity");
    return failures != 0;
}
