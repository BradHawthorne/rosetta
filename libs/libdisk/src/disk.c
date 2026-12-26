/**
 * @file disk.c
 * @brief ProDOS Disk Image Implementation
 */

#include "libdisk.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <errno.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#include <process.h>
#include <windows.h>
#else
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <signal.h>
#endif

/* ProDOS Constants */
#define BLOCK_SIZE 512
#define KEY_BLOCK  2    /* Volume directory key block */
#define MAX_VOL_NAME 15
#define DIR_ENTRY_LEN 39

/* Helper Macros */
#define LO(x) ((x) & 0xFF)
#define HI(x) (((x) >> 8) & 0xFF)

struct disk_image_s {
    uint8_t *data;          /* Raw block data */
    uint32_t total_blocks;
    /* Opus 5.6 audit (v3.0.1): blocks held in 'data' as loaded.  For a
     * multi-partition image (or a 65535-block volume in a 65536-block file)
     * this exceeds the first volume's total_blocks; saves write all of it so
     * the trailing partitions survive an in-place edit. */
    uint32_t image_blocks;
    uint32_t free_blocks;
    char volume_name[16];
    uint32_t bitmap_block;  /* Start of bitmap */
    uint32_t bitmap_size;   /* Size of bitmap in blocks */
    bool is_prodos;
    bool is_img2;
    libdisk_img2_info_t img2;
    uint8_t *img2_comment;
    size_t img2_comment_len;
    uint8_t *img2_creator_data;
    size_t img2_creator_data_len;
    /* ROS-011: preserve non-block-aligned trailing bytes on raw images. */
    uint8_t *raw_trailing;
    size_t raw_trailing_len;
};

static uint16_t read_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint16_t pack_prodos_date(const struct tm *tm) {
    if (!tm) return 0;
    int year = tm->tm_year + 1900;
    int year_offset = year - 1900;
    if (year_offset < 0) year_offset = 0;
    if (year_offset > 127) year_offset = 127;
    int month = tm->tm_mon + 1;
    if (month < 1) month = 1;
    if (month > 12) month = 12;
    int day = tm->tm_mday;
    if (day < 1) day = 1;
    if (day > 31) day = 31;
    return (uint16_t)((year_offset << 9) | (month << 5) | day);
}

/* Ledger DSK-01.  ProDOS packs a time word as `000hhhhh00mmmmmm`: minutes in
 * the low byte (bits 0-5), hours in the high byte (bits 8-12).  This routine
 * returned `(hour << 6) | minute`, putting the hour at bits 6-10 -- so the
 * stored hour read back as hour/4 and the stored minute picked up the hour's
 * low two bits.  EVERY timestamp this library wrote was wrong.
 *
 * The correct layout is stated in this same file, in the volume-header comment
 * that mints the volume creation time -- so the two halves of one file
 * disagreed, and the one with the comment was right. */
static uint16_t pack_prodos_time(const struct tm *tm) {
    if (!tm) return 0;
    int hour = tm->tm_hour;
    int minute = tm->tm_min;
    if (hour < 0) hour = 0;
    if (hour > 23) hour = 23;
    if (minute < 0) minute = 0;
    if (minute > 59) minute = 59;
    return (uint16_t)((hour << 8) | minute);
}

static void prodos_now(uint16_t *out_date, uint16_t *out_time) {
    if (!out_date || !out_time) return;
    /* Reproducible mints: when SOURCE_DATE_EPOCH (UTC seconds) is set, stamp from
       it via gmtime() instead of the wall clock, so the same app mints a
       byte-identical .po -> enables a disk-image golden alongside the SHR golden.
       (The wall-clock create/mod dates were the only nondeterminism in the mint.) */
    const char *sde = getenv("SOURCE_DATE_EPOCH");
    int repro = (sde && *sde);
    time_t now = repro ? (time_t)strtoll(sde, NULL, 10) : time(NULL);
    struct tm *lt = repro ? gmtime(&now) : localtime(&now);
    if (!lt) {
        *out_date = 0;
        *out_time = 0;
        return;
    }
    *out_date = pack_prodos_date(lt);
    *out_time = pack_prodos_time(lt);
}

/* The single implementation (ledger DSK-04).  Takes block 2 directly, which is
 * the shape diskiigs's callers already had; the image-relative wrapper below
 * keeps libdisk's own call sites unchanged. */
bool libdisk_prodos_header_valid(const uint8_t *hdr, uint32_t total_blocks) {
    if (!hdr || total_blocks < 3) return false;
    uint8_t storage = hdr[4] >> 4;
    uint8_t name_len = hdr[4] & 0x0F;
    if (storage != 0x0F) return false;
    if (name_len > 15) return false;
    /* ProDOS volume-directory header: entry_length($27)/entries_per_block($0D) live at
       block-offset 35/36 (entry+$1F/$20), bitmap at 39/40, total_blocks at 41/42. (Previously
       read +2 high, which matched diskiigs's own malformed writer but rejected genuine ProDOS
       volumes like a real GS/OS system disk. Fixed in lockstep with init_volume.) */
    if (hdr[35] != 0x27 || hdr[36] != 13) return false;
    uint16_t bitmap = read_u16_le(hdr + 39);
    if (bitmap == 0 || bitmap >= total_blocks) return false;
    return true;
}

static bool prodos_header_valid(const uint8_t *data, uint32_t total_blocks) {
    if (!data) return false;
    return libdisk_prodos_header_valid(data + (2 * BLOCK_SIZE), total_blocks);
}

static uint32_t crc32_update(uint32_t crc, uint8_t data) {
    crc ^= data;
    for (int i = 0; i < 8; i++) {
        uint32_t mask = (uint32_t)-(int)(crc & 1u);
        crc = (crc >> 1) ^ (0xEDB88320u & mask);
    }
    return crc;
}

static uint32_t crc32_buf(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc = crc32_update(crc, data[i]);
    }
    return ~crc;
}

static void normalize_name(const char *in, char *out, size_t out_size) {
    if (!out || out_size == 0) return;
    out[0] = '\0';
    if (!in) return;
    size_t len = strlen(in);
    if (len >= out_size) len = out_size - 1;
    for (size_t i = 0; i < len; i++) {
        char c = in[i];
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        out[i] = c;
    }
    out[len] = '\0';
}

/* Ledger DSK-06.  `normalize_name()` only upcases and truncates: nothing
 * enforced the ProDOS character set, so `add test.po small.bin "9BAD NAME!"`
 * wrote that name verbatim and `rename ren.po SMALL "../../etc/passwd"` turned
 * the entry into `../../ETC/PASSW`.  `extract-all` on such an image then fails
 * wholesale, and the un-sanitised ProDOS extract path makes it a latent
 * traversal hazard as well.
 *
 * ProDOS 8 Technical Reference: 1-15 characters, first must be a LETTER, the
 * rest letters, digits or '.'.  Case is not significant and is normalised up. */
bool libdisk_name_is_valid(const char *name) {
    if (!name || !name[0]) return false;
    size_t len = strlen(name);
    if (len > 15) return false;
    char c0 = name[0];
    if (!((c0 >= 'A' && c0 <= 'Z') || (c0 >= 'a' && c0 <= 'z'))) return false;
    for (size_t i = 0; i < len; i++) {
        char c = name[i];
        bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                  (c >= '0' && c <= '9') || c == '.';
        if (!ok) return false;
    }
    return true;
}

/* Validate the LEAF of a path: rename and mkdir take `A/B/C`, so validating the
 * whole string would reject legitimate paths. */
static bool libdisk_reject_bad_name(const char *what, const char *path) {
    const char *name = path;
    if (path) {
        const char *slash = strrchr(path, '/');
        if (slash) name = slash + 1;
    }
    if (libdisk_name_is_valid(name)) return false;
    fprintf(stderr,
            "libdisk: error: %s: '%s' is not a valid ProDOS name "
            "(1-15 chars, must start with a letter, then letters/digits/'.')\n",
            what, name ? name : "");
    return true;
}

static const int dos_order[16] = {0,7,14,6,13,5,12,4,11,3,10,2,9,1,8,15};
static const int prodos_order[16] = {0,8,1,9,2,10,3,11,4,12,5,13,6,14,7,15};

static void dos_to_prodos_140k(uint8_t *data) {
    uint8_t temp[143360];
    int prodos_pos[16];
    for (int i = 0; i < 16; i++) {
        prodos_pos[prodos_order[i]] = i;
    }
    for (int track = 0; track < 35; track++) {
        for (int logical = 0; logical < 16; logical++) {
            int physical = dos_order[logical];
            int dst_logical = prodos_pos[physical];
            size_t src_off = (size_t)(track * 16 + logical) * 256;
            size_t dst_off = (size_t)(track * 16 + dst_logical) * 256;
            memcpy(temp + dst_off, data + src_off, 256);
        }
    }
    memcpy(data, temp, sizeof(temp));
}

/*===========================================================================
 * Internal Helpers
 *===========================================================================*/

static void set_block(disk_image_t *disk, uint32_t block, const uint8_t *data) {
    if (block < disk->total_blocks) {
        memcpy(disk->data + (block * BLOCK_SIZE), data, BLOCK_SIZE);
    }
}

static void get_block(disk_image_t *disk, uint32_t block, uint8_t *data) {
    if (block < disk->total_blocks) {
        memcpy(data, disk->data + (block * BLOCK_SIZE), BLOCK_SIZE);
    } else {
        /* Out-of-range block (crafted/corrupt image): zero the caller's buffer
         * rather than leaving it uninitialized. Callers that walk index/master
         * blocks (free_sapling/free_tree/delete_directory_recursive) then read
         * block pointers of 0 and skip them, instead of freeing arbitrary
         * stack-garbage block numbers. */
        memset(data, 0, BLOCK_SIZE);
    }
}

static bool block_in_range(disk_image_t *disk, uint32_t block) {
    if (!disk || !disk->data) return false;
    return block < disk->total_blocks;
}

/* A block that can belong to a FILE.  block_in_range() is right for the raw
 * block API, where block 0 (the boot block) is a legitimate target, and wrong
 * for anything reached through a file's pointers: ProDOS never allocates block
 * 0 to a file, and a ZERO pointer in an index or master index block is a hole
 * (ProDOS 8 and the GS/OS ProDOS FST both return zeros for it).  Treating 0 as
 * in range copied the boot block into every sparse region and read block 0 as
 * an index block for a zero master entry -- /SYSTEM/FSTS/PRO.FST on the GS/OS
 * 6.0.1 system disk, whose file blocks 2 and 3 are holes, came back with the
 * boot block in them. */
static bool file_block_ok(disk_image_t *disk, uint32_t block) {
    return block != 0 && block_in_range(disk, block);
}

/* Validate bitmap access is within bounds */
static bool bitmap_bounds_ok(disk_image_t *disk, uint32_t bitmap_start, uint32_t byte_offset) {
    if (!disk || !disk->data) return false;
    if (disk->bitmap_block == 0 || disk->bitmap_size == 0) return false;

    /* Ensure we don't overflow when computing offset */
    uint64_t total_offset = (uint64_t)bitmap_start + byte_offset;
    uint64_t data_size = (uint64_t)disk->total_blocks * BLOCK_SIZE;

    if (total_offset >= data_size) return false;
    if (byte_offset >= (disk->bitmap_size * BLOCK_SIZE)) return false;

    return true;
}

/* Mark block as used in bitmap */
static void mark_used(disk_image_t *disk, uint32_t block) {
    uint32_t bitmap_start = disk->bitmap_block * BLOCK_SIZE;
    uint32_t byte_offset = block / 8;
    uint8_t bit = 0x80 >> (block % 8);

    if (bitmap_bounds_ok(disk, bitmap_start, byte_offset)) {
        disk->data[bitmap_start + byte_offset] &= ~bit; /* 0 = used in ProDOS */
    }
}

/* Mark block as free in bitmap */
static void mark_free(disk_image_t *disk, uint32_t block) {
    uint32_t bitmap_start = disk->bitmap_block * BLOCK_SIZE;
    uint32_t byte_offset = block / 8;
    uint8_t bit = 0x80 >> (block % 8);

    if (bitmap_bounds_ok(disk, bitmap_start, byte_offset)) {
        if ((disk->data[bitmap_start + byte_offset] & bit) == 0) {
            disk->data[bitmap_start + byte_offset] |= bit; /* 1 = free */
            disk->free_blocks++;
        }
    }
}

/* Check if block is free */
static bool is_free(disk_image_t *disk, uint32_t block) {
    uint32_t bitmap_start = disk->bitmap_block * BLOCK_SIZE;
    uint32_t byte_offset = block / 8;
    uint8_t bit = 0x80 >> (block % 8);

    if (bitmap_bounds_ok(disk, bitmap_start, byte_offset)) {
        return (disk->data[bitmap_start + byte_offset] & bit) != 0;
    }
    return false;
}

/* Allocate a free block. Returns block number, or 0 on failure.
 * Starts at block 2 to skip boot blocks 0-1. */
static uint32_t alloc_block(disk_image_t *disk) {
    for (uint32_t i = 2; i < disk->total_blocks; i++) {
        if (is_free(disk, i)) {
            mark_used(disk, i);
            if (disk->free_blocks > 0) disk->free_blocks--;
            return i;
        }
    }
    return 0; /* Allocation failed — no free blocks */
}

static uint16_t dir_next_block(const uint8_t *buf) {
    return (uint16_t)buf[2] | ((uint16_t)buf[3] << 8);
}

static void entry_get_name(const uint8_t *entry, char *out, size_t out_size) {
    if (!entry || !out || out_size == 0) return;
    uint8_t name_len = entry[0] & 0x0F;
    if (name_len >= out_size) name_len = (uint8_t)(out_size - 1);
    for (uint8_t i = 0; i < name_len; i++) {
        out[i] = (char)entry[1 + i];
    }
    out[name_len] = '\0';
}

static bool entry_name_matches(const uint8_t *entry, const char *name) {
    if (!entry || !name) return false;
    if (entry[0] == 0x00) return false;
    char entry_name[16];
    entry_get_name(entry, entry_name, sizeof(entry_name));
    char norm[16];
    normalize_name(name, norm, sizeof(norm));
    return strcmp(entry_name, norm) == 0;
}

static bool dir_find_entry(disk_image_t *disk, uint32_t dir_block, const char *name,
                           uint32_t *out_block, int *out_offset, uint8_t *out_entry) {
    uint32_t current = dir_block;
    int iterations = 0;
    while (current != 0 && iterations++ < 1024) {
        uint8_t buf[BLOCK_SIZE];
        get_block(disk, current, buf);
        int offset = (current == dir_block) ? 43 : 4;
        while (offset + DIR_ENTRY_LEN <= BLOCK_SIZE) {
            const uint8_t *entry = buf + offset;
            if (entry_name_matches(entry, name)) {
                if (out_block) *out_block = current;
                if (out_offset) *out_offset = offset;
                if (out_entry) memcpy(out_entry, entry, DIR_ENTRY_LEN);
                return true;
            }
            offset += DIR_ENTRY_LEN;
        }
        current = dir_next_block(buf);
    }
    return false;
}

static uint32_t dir_extend(disk_image_t *disk, uint32_t dir_block);

static bool dir_find_free_slot(disk_image_t *disk, uint32_t dir_block,
                               uint32_t *out_block, int *out_offset) {
    uint32_t current = dir_block;
    int iterations = 0;
    while (current != 0 && iterations++ < 1024) {
        uint8_t buf[BLOCK_SIZE];
        get_block(disk, current, buf);
        int offset = (current == dir_block) ? 43 : 4;
        while (offset + DIR_ENTRY_LEN <= BLOCK_SIZE) {
            uint8_t *entry = buf + offset;
            if (entry[0] == 0x00) {
                if (out_block) *out_block = current;
                if (out_offset) *out_offset = offset;
                return true;
            }
            offset += DIR_ENTRY_LEN;
        }
        current = dir_next_block(buf);
    }

    uint32_t new_block = dir_extend(disk, dir_block);
    if (!new_block) return false;

    if (out_block) *out_block = new_block;
    if (out_offset) *out_offset = 4;
    return true;
}

static bool dir_has_free_slot(disk_image_t *disk, uint32_t dir_block) {
    uint32_t current = dir_block;
    int iterations = 0;
    while (current != 0 && iterations++ < 1024) {
        uint8_t buf[BLOCK_SIZE];
        get_block(disk, current, buf);
        int offset = (current == dir_block) ? 43 : 4;
        while (offset + DIR_ENTRY_LEN <= BLOCK_SIZE) {
            uint8_t *entry = buf + offset;
            if (entry[0] == 0x00) {
                return true;
            }
            offset += DIR_ENTRY_LEN;
        }
        current = dir_next_block(buf);
    }
    return false;
}

static void rollback_allocations(disk_image_t *disk, const uint32_t *list, size_t count);
static void dir_update_file_count(disk_image_t *disk, uint32_t dir_block, int delta);

static uint32_t dir_last_block(disk_image_t *disk, uint32_t dir_block) {
    uint32_t current = dir_block;
    int iterations = 0;
    while (current != 0 && iterations++ < 1024) {
        uint8_t buf[BLOCK_SIZE];
        get_block(disk, current, buf);
        uint16_t next = dir_next_block(buf);
        if (next == 0) return current;
        current = next;
    }
    return dir_block;
}

/* Append one empty block to the directory whose key block is `dir_block` and
 * return it (0 on failure).  The single place a directory grows.
 *
 * The VOLUME directory is fixed-size.  ProDOS 8 (MliSrc `xtndir`: "make sure it
 * is a sub directory!!!", else `dirfull`) and the GS/OS ProDOS FST
 * (`extend_subdir`: "is this the root directory?" -> vol_dir_full) both answer
 * a full root with error $49 and never chain another block onto it.  This
 * library used to extend the root like any subdirectory, writing a volume
 * directory stock ProDOS never writes.  There is no opt-in: an image that needs
 * more root entries needs a subdirectory, as it would on real ProDOS. */
static uint32_t dir_extend(disk_image_t *disk, uint32_t dir_block) {
    if (dir_block == KEY_BLOCK) {
        fprintf(stderr,
                "libdisk: error: the volume directory is full (ProDOS error $49); "
                "ProDOS does not extend the volume directory -- use a subdirectory\n");
        return 0;
    }

    uint32_t last = dir_last_block(disk, dir_block);
    uint32_t new_block = alloc_block(disk);
    if (!new_block) return 0;

    uint8_t new_buf[BLOCK_SIZE] = {0};
    new_buf[0] = LO(last);
    new_buf[1] = HI(last);
    set_block(disk, new_block, new_buf);

    uint8_t last_buf[BLOCK_SIZE];
    get_block(disk, last, last_buf);
    last_buf[2] = LO(new_block);
    last_buf[3] = HI(new_block);
    set_block(disk, last, last_buf);

    /* The directory's own entry in its parent records its size: blocks_used
     * + 1 and EOF + $200 per extension block (P8 `xtndir` adds dinctbl
     * {1,0,0,2,0} at entry +$13; the GS/OS FST's update_parent).  The entry
     * is located through the subdirectory header's parent_pointer (+39..40)
     * and parent_entry_number (+41), the same way ProDOS finds it, and only
     * updated if it really is a directory entry whose key block is this
     * directory -- a damaged back-link is left alone rather than followed. */
    uint8_t hdr[BLOCK_SIZE];
    get_block(disk, dir_block, hdr);
    uint32_t pblk = read_u16_le(hdr + 39);
    uint32_t pent = hdr[41];
    uint32_t plen = hdr[42];
    if (file_block_ok(disk, pblk) && pent >= 1 && plen == DIR_ENTRY_LEN &&
        4 + pent * plen <= BLOCK_SIZE) {
        uint8_t pbuf[BLOCK_SIZE];
        get_block(disk, pblk, pbuf);
        uint8_t *e = pbuf + 4 + (pent - 1) * plen;
        if ((e[0] >> 4) == 0x0D && read_u16_le(e + 0x11) == dir_block) {
            uint32_t used = read_u16_le(e + 0x13) + 1;
            uint32_t eof = ((uint32_t)e[0x15] | ((uint32_t)e[0x16] << 8) |
                            ((uint32_t)e[0x17] << 16)) + BLOCK_SIZE;
            e[0x13] = LO(used);
            e[0x14] = HI(used);
            e[0x15] = LO(eof);
            e[0x16] = HI(eof);
            e[0x17] = (uint8_t)(eof >> 16);
            set_block(disk, pblk, pbuf);
        }
    }
    return new_block;
}

static void init_subdir_block(disk_image_t *disk, uint32_t block, const char *name) {
    uint8_t buf[BLOCK_SIZE] = {0};
    size_t name_len = strlen(name);
    if (name_len > 15) name_len = 15;
    buf[4] = (uint8_t)(0xE0 | (uint8_t)name_len); /* Subdirectory header */
    for (size_t i = 0; i < name_len; i++) {
        char c = name[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        buf[5 + i] = (uint8_t)c;
    }
    /* Subdir header shares the volume-header field layout (genuine ProDOS offsets, not the old
       +2-skewed ones): +34 access, +35 entry_length, +36 entries_per_block, +37..38 file_count.
       (+39..40 parent_pointer, +41 parent_entry_num, +42 parent_entry_length are set by the
       caller once the parent slot is known.) */
    /* +20 ($14, header +$10): $75.  ProDOS 8 writes it when it creates a
       subdirectory (MliSrc create: `cmvpass` copies `pass DC.B $75` to
       gbuf+4+$10) and the ProDOS 8 Technical Reference requires it; GS/OS's
       ProDOS FST writes $76 and accepts either.  It was left $00. */
    buf[20] = 0x75;
    buf[34] = 0xC3; /* +34 Access */
    buf[35] = 0x27; /* +35 Entry length */
    buf[36] = 13;   /* +36 Entries per block */
    buf[37] = 0;    /* +37..38 File count */
    buf[38] = 0;
    set_block(disk, block, buf);
}

static int create_directory(disk_image_t *disk, uint32_t parent_dir, const char *name, uint32_t *out_key) {
    if (!disk || !name || !*name) return -1;
    size_t name_len = strlen(name);
    if (name_len == 0 || name_len > 15) return -1;

    uint32_t allocated[2] = {0};
    size_t alloc_count = 0;

    uint32_t key_block = alloc_block(disk);
    if (!key_block) return -1;
    allocated[alloc_count++] = key_block;

    init_subdir_block(disk, key_block, name);

    uint32_t entry_block = 0;
    int entry_offset = 0;
    if (!dir_has_free_slot(disk, parent_dir)) {
        /* dir_extend refuses the volume directory (ProDOS $49). */
        uint32_t new_block = dir_extend(disk, parent_dir);
        if (!new_block) {
            rollback_allocations(disk, allocated, alloc_count);
            return -1;
        }
        allocated[alloc_count++] = new_block;
        entry_block = new_block;
        entry_offset = 4;
    } else {
        if (!dir_find_free_slot(disk, parent_dir, &entry_block, &entry_offset)) {
            rollback_allocations(disk, allocated, alloc_count);
            return -1;
        }
    }

    uint8_t dir_buf[BLOCK_SIZE];
    get_block(disk, entry_block, dir_buf);
    uint8_t entry[DIR_ENTRY_LEN] = {0};
    entry[0] = (uint8_t)(0xD0 | (uint8_t)name_len);
    for (size_t i = 0; i < name_len; i++) {
        char c = name[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        entry[1 + i] = (uint8_t)c;
    }
    entry[0x10] = 0x0F; /* Directory file type */
    entry[0x11] = LO(key_block);
    entry[0x12] = HI(key_block);
    entry[0x13] = 1;
    entry[0x14] = 0;
    /* Directory-entry EOF = 0x200 (one directory block), matching ProDOS for a
     * freshly minted subdirectory (its key block is a single 512-byte block). */
    entry[0x15] = 0x00;
    entry[0x16] = 0x02;
    entry[0x17] = 0x00;
    uint16_t cdate = 0;
    uint16_t ctime = 0;
    prodos_now(&cdate, &ctime);
    entry[0x18] = LO(cdate);
    entry[0x19] = HI(cdate);
    entry[0x1A] = LO(ctime);
    entry[0x1B] = HI(ctime);
    entry[0x1C] = 0x00;
    entry[0x1D] = 0x00;
    entry[0x1E] = 0xC3;
    entry[0x1F] = 0;
    entry[0x20] = 0;
    entry[0x21] = LO(cdate);
    entry[0x22] = HI(cdate);
    entry[0x23] = LO(ctime);
    entry[0x24] = HI(ctime);
    /* Ledger DSK-03: header_pointer at +$25..$26 -- the key block of the
     * directory that OWNS this entry.  The entry is zero-initialised and the
     * writers stopped at +$24, so every file, subdirectory and extended file
     * shipped with header_pointer = 0.  ProDOS 8, GS/OS and CiderPress read
     * that as a damaged entry, and a real ProDOS delete would decrement
     * file_count in the wrong header. */
    entry[0x25] = LO(parent_dir);
    entry[0x26] = HI(parent_dir);

    memcpy(dir_buf + entry_offset, entry, DIR_ENTRY_LEN);
    set_block(disk, entry_block, dir_buf);

    /* Now that the parent slot is known, write the subdir header's parent linkage
       (genuine ProDOS: +39..40 parent_pointer, +41 parent_entry_number,
       +42 parent_entry_length). init_subdir_block left these zeroed. */
    uint8_t hdr_buf[BLOCK_SIZE];
    get_block(disk, key_block, hdr_buf);
    hdr_buf[39] = LO(entry_block);
    hdr_buf[40] = HI(entry_block);
    hdr_buf[41] = (uint8_t)((entry_offset - 4) / DIR_ENTRY_LEN + 1);
    hdr_buf[42] = 0x27; /* +42 parent_entry_length */
    set_block(disk, key_block, hdr_buf);

    dir_update_file_count(disk, parent_dir, 1);
    if (out_key) *out_key = key_block;
    return 0;
}

static void dir_update_file_count(disk_image_t *disk, uint32_t dir_block, int delta) {
    uint8_t head_buf[BLOCK_SIZE];
    get_block(disk, dir_block, head_buf);
    /* file_count is at volume/subdir-header offset +37..+38 (was +39..+40, the +2 skew). */
    uint16_t count = (uint16_t)head_buf[37] | ((uint16_t)head_buf[38] << 8);
    count = (uint16_t)(count + delta);
    head_buf[37] = LO(count);
    head_buf[38] = HI(count);
    set_block(disk, dir_block, head_buf);
}

/*---------------------------------------------------------------------------
 * Subdirectory links (external audit 2026-12-17, ledger EXT-01 / EXT-02).
 *
 * A directory entry with storage type $D names its subdirectory's key block,
 * and nothing in the entry proves the block really is one.  The walkers used
 * to follow the pointer blindly: 'delete -r' on an entry forged to point at
 * block 2 erased the whole volume and exited 0, and 'list -R' / 'extract-all'
 * re-entered an ancestor until the stack overflowed.
 *
 * A genuine subdirectory's key block starts with a subdirectory header
 * (storage $E at +4) whose parent_pointer (+39..40) names the directory block
 * that holds its entry and whose parent_entry_number (+41) is that entry's
 * 1-based slot (ProDOS 8 Technical Reference B.2.3; P8 and the GS/OS FST
 * write both).  subdir_link_ok() checks exactly that.  Two strengths:
 *
 *   strict   (delete -r, which frees blocks): pointer, header, parent_pointer
 *            and parent_entry_number must all agree.
 *   lenient  (path resolution, list, extract, add): the header must be a
 *            subdirectory header, and parent_pointer must name the entry's
 *            block or be 0 -- images written before libdisk stamped the
 *            linkage carry 0 there, and reading them must keep working.
 *
 * The header check alone cannot see a cycle through a lenient (0) back-link,
 * so every walker also refuses to re-enter a directory it is already inside:
 * path resolution keeps the key blocks it has passed through, and the
 * recursive delete marks every directory block it visits.
 *-------------------------------------------------------------------------*/
static void canonicalize_path(disk_image_t *disk, const char *in, char *out, size_t out_size);
#define DIR_MAX_DEPTH 64          /* nesting a recursive delete will walk */
#define DIR_PATH_MAX_KEYS 128     /* LIBDISK_PATH_MAX / 2: components in a path */

static bool subdir_link_ok(disk_image_t *disk, const uint8_t *entry,
                           uint32_t entry_block, int entry_offset, bool strict,
                           uint32_t *out_key, char *why, size_t why_size) {
    uint32_t key = (uint32_t)entry[0x11] | ((uint32_t)entry[0x12] << 8);
    if (out_key) *out_key = key;
    if ((entry[0] >> 4) != 0x0D) {
        snprintf(why, why_size, "is not a directory entry (storage $%X)", entry[0] >> 4);
        return false;
    }
    if (key <= KEY_BLOCK || !block_in_range(disk, key)) {
        snprintf(why, why_size, "names key block %u, %s", (unsigned)key,
                 key == KEY_BLOCK ? "the volume directory"
                                  : (key < KEY_BLOCK ? "a boot block" : "past the end of the volume"));
        return false;
    }
    uint8_t buf[BLOCK_SIZE];
    get_block(disk, key, buf);
    if ((buf[4] >> 4) != 0x0E) {
        snprintf(why, why_size, "names block %u, which holds no subdirectory header "
                 "(storage $%X, want $E)", (unsigned)key, buf[4] >> 4);
        return false;
    }
    uint32_t parent = read_u16_le(buf + 39);
    if (parent == 0 && !strict) return true;    /* unlinked legacy header */
    if (parent != entry_block) {
        snprintf(why, why_size, "names block %u, whose header gives its parent as "
                 "block %u, not block %u", (unsigned)key, (unsigned)parent,
                 (unsigned)entry_block);
        return false;
    }
    if (strict) {
        unsigned slot = (unsigned)((entry_offset - 4) / DIR_ENTRY_LEN + 1);
        if (buf[41] != slot || buf[42] != DIR_ENTRY_LEN) {
            snprintf(why, why_size, "names block %u, whose header gives its parent entry "
                     "as %u (length %u), not %u", (unsigned)key, (unsigned)buf[41],
                     (unsigned)buf[42], slot);
            return false;
        }
    }
    return true;
}

/* Path resolution: step from directory *cur into the subdirectory entry named
 * seg, refusing a forged link or a directory already on this path.  'shown'
 * is the path text up to and including seg, for the message.  Returns false
 * silently when there is no such directory entry (the callers' "not found"),
 * and with a message when the entry exists but its link is bad. */
static bool step_into_subdir(disk_image_t *disk, uint32_t *cur, const char *seg,
                             const char *shown, size_t shown_len,
                             uint32_t *keys, size_t *nkeys) {
    uint32_t eb = 0;
    int eo = 0;
    uint8_t entry[DIR_ENTRY_LEN];
    if (!dir_find_entry(disk, *cur, seg, &eb, &eo, entry)) return false;
    if ((entry[0] >> 4) != 0x0D) return false;
    char why[160];
    uint32_t key = 0;
    if (!subdir_link_ok(disk, entry, eb, eo, false, &key, why, sizeof(why))) {
        fprintf(stderr, "libdisk: error: %.*s: damaged directory link: %s\n",
                (int)shown_len, shown, why);
        return false;
    }
    for (size_t i = 0; i < *nkeys; i++) {
        if (keys[i] == key) {
            fprintf(stderr, "libdisk: error: %.*s: directory cycle: block %u is "
                    "already open above it on this path\n",
                    (int)shown_len, shown, (unsigned)key);
            return false;
        }
    }
    if (*nkeys >= DIR_PATH_MAX_KEYS) return false;
    keys[(*nkeys)++] = key;
    *cur = key;
    return true;
}

/* EXT-06 (external audit 2026-12-17).  ProDOS reads '/MYVOL/SUB' as SUB in the
 * volume directory of volume MYVOL; libdisk used to drop the slash and look
 * for a folder called MYVOL, so 'mkdir img /MYVOL/SUB' silently built
 * MYVOL/SUB.  The rule, recorded in the ledger:
 *
 *   - a path that starts with '/' (or '\') and whose first component equals
 *     the volume name, ignoring case, is absolute: that component is dropped
 *     and the rest is taken from the volume directory ('/MYVOL' alone is the
 *     volume directory);
 *   - if the volume directory also holds an entry with that name, the path is
 *     ambiguous -- before this rule it meant that entry -- and is refused with
 *     a message naming both spellings; NULL is returned;
 *   - anything else is returned unchanged: paths without a leading slash and
 *     '/OTHER/...' paths stay volume-relative (SYSTEM/START, /LEAD/X), which
 *     is how the tree's documents and tests write them. */
static const char *volume_relative(disk_image_t *disk, const char *path) {
    if (!disk || !path || (path[0] != '/' && path[0] != '\\')) return path;
    const char *p = path;
    while (*p == '/' || *p == '\\') p++;
    const char *e = p;
    while (*e && *e != '/' && *e != '\\') e++;
    size_t n = (size_t)(e - p);
    size_t vn = strlen(disk->volume_name);
    if (n == 0 || n != vn || n > MAX_VOL_NAME) return path;
    for (size_t i = 0; i < n; i++) {
        char a = p[i], b = disk->volume_name[i];
        if (a >= 'a' && a <= 'z') a = (char)(a - 32);
        if (b >= 'a' && b <= 'z') b = (char)(b - 32);
        if (a != b) return path;
    }
    while (*e == '/' || *e == '\\') e++;
    char comp[MAX_VOL_NAME + 1];
    memcpy(comp, p, n);
    comp[n] = '\0';
    if (dir_find_entry(disk, KEY_BLOCK, comp, NULL, NULL, NULL)) {
        fprintf(stderr,
                "libdisk: error: '%s' is ambiguous: %s is the volume name and also an "
                "entry in the volume directory.  Write '%s' (no leading '/') for that "
                "entry, or '%s' for the path from the volume directory\n",
                path, disk->volume_name, p, *e ? e : "/");
        return NULL;
    }
    return e;
}

static bool resolve_directory(disk_image_t *disk, const char *path,
                              uint32_t *out_dir, char *out_name, size_t name_size) {
    if (!disk || !path || !out_dir || !out_name) return false;
    *out_dir = KEY_BLOCK;
    uint32_t keys[DIR_PATH_MAX_KEYS];
    size_t nkeys = 0;

    path = volume_relative(disk, path);
    if (!path) return false;
    const char *p = path;
    while (*p == '/' || *p == '\\') p++;
    const char *segment = p;

    while (*p) {
        if (*p == '/' || *p == '\\') {
            size_t seg_len = (size_t)(p - segment);
            char seg[16];
            if (seg_len == 0) {
                p++;
                segment = p;
                continue;
            }
            /* Reject (don't silently truncate) an over-long intermediate
             * segment, matching resolve_dir_path: a >15-char component names no
             * legal ProDOS directory, so resolution must fail. */
            if (seg_len >= sizeof(seg)) return false;
            memcpy(seg, segment, seg_len);
            seg[seg_len] = '\0';

            if (!step_into_subdir(disk, out_dir, seg, path, (size_t)(p - path),
                                  keys, &nkeys)) return false;

            p++;
            segment = p;
            continue;
        }
        p++;
    }

    /* ROS-001 (external audit 2026-12-25).  The final component used to be
     * silently truncated to the 15-character ProDOS maximum, while an
     * intermediate component of the same length was already rejected.  So
     * 'delete img ABCDEFGHIJKLMNOP -r' resolved to ABCDEFGHIJKLMNO and removed
     * that directory and its contents.  A component longer than 15 characters
     * names no legal ProDOS entry: reject it, as the intermediate segments
     * and resolve_dir_path already do, for every operation that resolves a
     * path (lookup, stat, read, delete, recursive delete, rename, add). */
    size_t name_len = strlen(segment);
    if (name_len > 15 || name_len >= name_size) {
        if (name_len > 15) {
            fprintf(stderr,
                    "libdisk: error: '%s': name component '%s' is %zu characters; "
                    "a ProDOS name is at most 15\n",
                    path, segment, name_len);
        }
        return false;
    }
    memcpy(out_name, segment, name_len);
    out_name[name_len] = '\0';
    return true;
}

static bool resolve_dir_path(disk_image_t *disk, const char *path, uint32_t *out_dir) {
    if (!disk || !out_dir) return false;
    *out_dir = KEY_BLOCK;
    uint32_t keys[DIR_PATH_MAX_KEYS];
    size_t nkeys = 0;

    if (!path || !*path) return true;
    path = volume_relative(disk, path);
    if (!path) return false;

    const char *p = path;
    while (*p == '/' || *p == '\\') p++;
    if (*p == '\0') return true;

    while (*p) {
        const char *start = p;
        while (*p && *p != '/' && *p != '\\') p++;
        size_t seg_len = (size_t)(p - start);
        if (seg_len == 0) {
            while (*p == '/' || *p == '\\') p++;
            continue;
        }
        if (seg_len > 15) return false;

        char seg[16];
        memcpy(seg, start, seg_len);
        seg[seg_len] = '\0';

        if (!step_into_subdir(disk, out_dir, seg, path, (size_t)(p - path),
                              keys, &nkeys)) return false;

        while (*p == '/' || *p == '\\') p++;
    }

    return true;
}

static bool find_entry_by_path(disk_image_t *disk, const char *path,
                               uint32_t *out_entry_block, int *out_entry_offset,
                               uint8_t *out_entry) {
    if (!disk || !path) return false;
    uint32_t dir_block = KEY_BLOCK;
    char leaf_name[16];
    if (!resolve_directory(disk, path, &dir_block, leaf_name, sizeof(leaf_name))) return false;
    if (leaf_name[0] == '\0') return false;
    return dir_find_entry(disk, dir_block, leaf_name, out_entry_block, out_entry_offset, out_entry);
}

static void rollback_allocations(disk_image_t *disk, const uint32_t *list, size_t count) {
    if (!disk || !list) return;
    for (size_t i = 0; i < count; i++) {
        mark_free(disk, list[i]);
    }
}

/* Initialize ProDOS Volume */
static void init_volume(disk_image_t *disk, const char *name) {
    /* 1. Calculate bitmap size */
    /* 1 bit per block. Total bits = total_blocks. Bytes = (blocks+7)/8. Blocks = (bytes+511)/512 */
    uint32_t bitmap_bytes = (disk->total_blocks + 7) / 8;
    disk->bitmap_size = (bitmap_bytes + 511) / 512;
    disk->bitmap_block = 6; /* Standard bitmap location */
    
    /* 2. Only real blocks are free. Unused bits in the final bitmap byte and
     * block must be zero, so external ProDOS allocators never see phantom
     * blocks past the end of the volume (ledger DSK-10). */
    uint32_t bitmap_offset = disk->bitmap_block * BLOCK_SIZE;
    memset(disk->data + bitmap_offset, 0, disk->bitmap_size * BLOCK_SIZE);
    memset(disk->data + bitmap_offset, 0xFF, disk->total_blocks / 8);
    if (disk->total_blocks % 8) {
        disk->data[bitmap_offset + disk->total_blocks / 8] =
            (uint8_t)(0xFFu << (8 - disk->total_blocks % 8));
    }
    
    /* 3. Mark system blocks as used (0, 1, Key(2), Directory, Bitmap) */
    /* Boot blocks */
    mark_used(disk, 0);
    mark_used(disk, 1);
    
    /* Volume Directory Key Block */
    mark_used(disk, 2);
    
    /* Volume Directory (alloc 4 blocks initially) */
    mark_used(disk, 3);
    mark_used(disk, 4);
    mark_used(disk, 5);
    
    /* Bitmap blocks */
    for (uint32_t i = 0; i < disk->bitmap_size; i++) {
        mark_used(disk, disk->bitmap_block + i);
    }
    
    /* 4. Setup Volume Directory Header (Block 2) */
    uint8_t vol_header[BLOCK_SIZE] = {0};
    
    /* +0: prev block (0) */
    /* +2: next block (3) */
    vol_header[2] = 0x03;
    vol_header[3] = 0x00;
    
    /* +4: Storage Type ($F = Vol Header) | Name Length */
    size_t name_len = strlen(name);
    if (name_len > 15) name_len = 15;
    vol_header[4] = 0xF0 | (uint8_t)name_len;
    
    /* +5: Name (uppercase) */
    for (size_t i = 0; i < name_len; i++) {
        char c = name[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        vol_header[5+i] = c;
    }
    
    /* Genuine ProDOS volume-directory header layout (block-relative; entry begins at +4, is
       $27=39 bytes, ending exactly at +42 so the first file entry is at +43). Field offsets
       VERIFIED byte-for-byte against a real GS/OS 6.0.1 system disk:
         +20..+21 reserved · +22..+25 creation date/time · +32 version · +33 min_version ·
         +34 access · +35 entry_length($27) · +36 entries_per_block($0D) ·
         +37..+38 file_count · +39..+40 bit_map_pointer · +41..+42 total_blocks.
       (These were each +2 too high before — self-consistent with the old reader but NOT what
       real ProDOS/GS/OS reads. Kept in lockstep with prodos_header_valid.) */
    /* +20..+21: Reserved.  +22..+25: volume creation date/time, packed in the
       real ProDOS bit layout (date = yyyyyyymmmmddddd, time = 000hhhhh00mmmmmm).
       Deterministic: prodos_now() stamps from SOURCE_DATE_EPOCH when set (the
       reproducible-mint seam) and only falls back to the wall clock otherwise,
       so a disk-image golden built with SOURCE_DATE_EPOCH stays byte-identical.
       (Was hard-coded zeros -> minted GS/OS volumes showed a blank Finder date.) */
    {
        uint16_t vcdate = 0, vctime = 0;
        prodos_now(&vcdate, &vctime);
        vol_header[22] = LO(vcdate);
        vol_header[23] = HI(vcdate);
        vol_header[24] = LO(vctime);
        vol_header[25] = HI(vctime);
    }
    /* +32: Version (0) · +33: Min Version (0) */
    /* +34: Access ($C3 = Destroy/Rename/Write/Read) */
    vol_header[34] = 0xC3;
    /* +35: Entry Length ($27 = 39 bytes) */
    vol_header[35] = 0x27;
    /* +36: Entries per block (13) */
    vol_header[36] = 13;
    /* +37..+38: File Count (0) */
    /* +39..+40: Bit Map Pointer */
    vol_header[39] = LO(disk->bitmap_block);
    vol_header[40] = HI(disk->bitmap_block);
    /* +41..+42: Total Blocks */
    vol_header[41] = LO(disk->total_blocks);
    vol_header[42] = HI(disk->total_blocks);
    
    set_block(disk, 2, vol_header);
    
    /* Link remaining directory blocks */
    uint8_t dir_block[BLOCK_SIZE];
    
    /* Block 3 -> 4 */
    memset(dir_block, 0, BLOCK_SIZE);
    dir_block[0] = 0x02; /* Prev */
    dir_block[2] = 0x04; /* Next */
    set_block(disk, 3, dir_block);
    
    /* Block 4 -> 5 */
    memset(dir_block, 0, BLOCK_SIZE);
    dir_block[0] = 0x03;
    dir_block[2] = 0x05;
    set_block(disk, 4, dir_block);
    
    /* Block 5 -> 0 (End) */
    memset(dir_block, 0, BLOCK_SIZE);
    dir_block[0] = 0x04;
    dir_block[2] = 0x00;
    set_block(disk, 5, dir_block);
    
    /* Update struct */
    if (!name) name = "NEW.DISK";
#ifdef _MSC_VER
    strncpy_s(disk->volume_name, sizeof(disk->volume_name), name, _TRUNCATE);
#else
    strncpy(disk->volume_name, name, 15);
    disk->volume_name[15] = '\0';
#endif
    disk->free_blocks = disk->total_blocks - (6 + disk->bitmap_size);
}

/*===========================================================================
 * Public API
 *===========================================================================*/

disk_image_t* libdisk_create(uint32_t blocks, const char *volume_name) {
    if (blocks < 280 || blocks > 65535) return NULL; /* ProDOS 16-bit block limit */

    disk_image_t *disk = calloc(1, sizeof(disk_image_t));
    if (!disk) return NULL;

    disk->total_blocks = blocks;
    disk->data = calloc(blocks, BLOCK_SIZE);
    
    if (!disk->data) {
        free(disk);
        return NULL;
    }
    
    init_volume(disk, volume_name ? volume_name : "NEW.DISK");
    disk->is_prodos = true;
    
    return disk;
}

disk_image_t* libdisk_load(const char *path) {
    if (!path) return NULL;

    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;

    fseek(fp, 0, SEEK_END);
    long file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (file_size <= 0) {
        fclose(fp);
        return NULL;
    }

    uint8_t *file_data = malloc((size_t)file_size);
    if (!file_data) {
        fclose(fp);
        return NULL;
    }

    if (fread(file_data, 1, (size_t)file_size, fp) != (size_t)file_size) {
        fclose(fp);
        free(file_data);
        return NULL;
    }
    fclose(fp);

    size_t data_offset = 0;
    uint32_t total_blocks = 0;
    uint32_t format = 1;
    uint32_t img2_flags = 0;
    uint32_t img2_header_len = 0;
    uint32_t img2_data_size = 0;
    uint32_t img2_comment_offset = 0;
    uint32_t img2_comment_length = 0;
    uint32_t img2_creator_offset = 0;
    uint32_t img2_creator_length = 0;
    uint32_t img2_header_crc = 0;
    char img2_creator[5] = {0};
    bool is_img2 = false;

    if ((size_t)file_size >= 64 && memcmp(file_data, "2IMG", 4) == 0) {
        is_img2 = true;
        memcpy(img2_creator, file_data + 4, 4);
        img2_creator[4] = '\0';
        uint32_t header_len = read_u16_le(file_data + 8);   /* 2IMG header_len is a u16 at +8 (version u16 at +10) */
        if (header_len < 64) header_len = 64;
        if (header_len > (uint32_t)file_size) {
            free(file_data);
            return NULL;
        }
        img2_header_len = header_len;

        if (header_len >= 64) {
            uint32_t saved = read_u32_le(file_data + 60);
            img2_header_crc = saved;
            uint8_t *header_copy = malloc(header_len);
            if (!header_copy) {
                free(file_data);
                return NULL;
            }
            memcpy(header_copy, file_data, header_len);
            header_copy[60] = 0;
            header_copy[61] = 0;
            header_copy[62] = 0;
            header_copy[63] = 0;
            uint32_t calc = crc32_buf(header_copy, header_len);
            free(header_copy);
            /* Ledger DSK-07.  $3C..$3F are RESERVED by the published 2IMG spec
             * and required to be zero.  Rosetta writes its own CRC32 there --
             * a non-standard extension -- and this used to HARD-REJECT any
             * image whose reserved bytes were non-zero and did not match that
             * algorithm.  An image from another tool that used the space was
             * refused outright rather than warned about, which is an
             * interoperability failure introduced by our own extension.  Warn
             * and load; the CRC is a nicety, the image is the data. */
            if (saved != 0 && calc != saved) {
                fprintf(stderr,
                        "libdisk: warning: 2IMG reserved bytes $3C..$3F hold "
                        "$%08X, which is not this tool's header CRC ($%08X) -- "
                        "loading anyway (the 2IMG spec reserves them)\n",
                        saved, calc);
            }
        }

        /* Canonical 2IMG header layout (little-endian, per the published spec):
             +12 format(u32, 0=DOS/1=ProDOS/2=NIB) · +16 flags(u32) · +20 num_blocks(u32) ·
             +24 data_offset(u32) · +28 data_len(u32) · +32 comment_off · +36 comment_len ·
             +40 creator_off · +44 creator_len.
           Previously num_blocks was read from +16 (the FLAGS field) and data_len from +20 (num_blocks),
           so any ProDOS 2IMG with flags==0 — e.g. 800K GS/OS System Tools/Fonts disks and the CiderPress
           reference 2mg images — collapsed total_blocks and failed ProDOS validation. Fixed in lockstep
           with the writer below. */
        format = read_u32_le(file_data + 12);
        img2_flags = read_u32_le(file_data + 16);
        total_blocks = read_u32_le(file_data + 20);
        uint32_t offset_field = read_u32_le(file_data + 24);
        uint32_t data_bytes = read_u32_le(file_data + 28);
        img2_data_size = data_bytes;
        data_offset = offset_field ? offset_field : header_len;
        if (header_len >= 0x24) img2_comment_offset = read_u32_le(file_data + 32);
        if (header_len >= 0x28) img2_comment_length = read_u32_le(file_data + 36);
        if (header_len >= 0x2C) img2_creator_offset = read_u32_le(file_data + 40);
        if (header_len >= 0x30) img2_creator_length = read_u32_le(file_data + 44);

        if (total_blocks == 0 && data_bytes > 0) {
            total_blocks = data_bytes / 512;
        }
        if (total_blocks == 0) {
            total_blocks = (uint32_t)(((size_t)file_size - data_offset) / 512);
        }
    } else {
        total_blocks = (uint32_t)((size_t)file_size / 512);
        data_offset = 0;
    }

    if (total_blocks == 0) {
        free(file_data);
        return NULL;
    }

    size_t data_bytes_calc = (size_t)total_blocks * 512;
    if (data_offset + data_bytes_calc > (size_t)file_size) {
        free(file_data);
        return NULL;
    }

    disk_image_t *disk = calloc(1, sizeof(disk_image_t));
    if (!disk) {
        free(file_data);
        return NULL;
    }

    disk->data = malloc(data_bytes_calc);
    if (!disk->data) {
        free(file_data);
        free(disk);
        return NULL;
    }
    memcpy(disk->data, file_data + data_offset, data_bytes_calc);

    disk->img2_comment = NULL;
    disk->img2_comment_len = 0;
    disk->img2_creator_data = NULL;
    disk->img2_creator_data_len = 0;
    disk->raw_trailing = NULL;
    disk->raw_trailing_len = 0;
    if (!is_img2 && (size_t)file_size > data_offset + data_bytes_calc) {
        size_t tlen = (size_t)file_size - (data_offset + data_bytes_calc);
        disk->raw_trailing = (uint8_t *)malloc(tlen);
        if (!disk->raw_trailing) {
            free(disk->data); free(file_data); free(disk); return NULL;
        }
        memcpy(disk->raw_trailing, file_data + data_offset + data_bytes_calc, tlen);
        disk->raw_trailing_len = tlen;
    }
    if (is_img2) {
        if (img2_comment_offset && img2_comment_length &&
            (uint64_t)img2_comment_offset + img2_comment_length <= (uint64_t)file_size) {
            disk->img2_comment = malloc(img2_comment_length);
            if (disk->img2_comment) {
                memcpy(disk->img2_comment, file_data + img2_comment_offset, img2_comment_length);
                disk->img2_comment_len = img2_comment_length;
            }
        }
        if (img2_creator_offset && img2_creator_length &&
            (uint64_t)img2_creator_offset + img2_creator_length <= (uint64_t)file_size) {
            disk->img2_creator_data = malloc(img2_creator_length);
            if (disk->img2_creator_data) {
                memcpy(disk->img2_creator_data, file_data + img2_creator_offset, img2_creator_length);
                disk->img2_creator_data_len = img2_creator_length;
            }
        }
    }

    free(file_data);

    disk->total_blocks = total_blocks;
    disk->is_prodos = prodos_header_valid(disk->data, disk->total_blocks);
    disk->is_img2 = is_img2;
    memset(&disk->img2, 0, sizeof(disk->img2));
    if (is_img2) {
        disk->img2.present = true;
        memcpy(disk->img2.creator, img2_creator, sizeof(disk->img2.creator));
        disk->img2.header_len = img2_header_len;
        disk->img2.format = format;
        disk->img2.flags = img2_flags;
        disk->img2.blocks = total_blocks;
        disk->img2.data_size = img2_data_size ? img2_data_size : (uint32_t)data_bytes_calc;
        disk->img2.data_offset = (uint32_t)data_offset;
        disk->img2.comment_offset = img2_comment_offset;
        disk->img2.comment_length = img2_comment_length;
        disk->img2.creator_offset = img2_creator_offset;
        disk->img2.creator_length = img2_creator_length;
        disk->img2.header_crc = img2_header_crc;
    }

    if (format == 0 && data_bytes_calc == 143360) {
        dos_to_prodos_140k(disk->data);
        disk->is_prodos = prodos_header_valid(disk->data, disk->total_blocks);
        if (disk->is_img2) disk->img2.format = 1;
    }
    if (disk->is_prodos && total_blocks > 2) {
        uint32_t vol_offset = 2 * BLOCK_SIZE;
        uint8_t name_len = disk->data[vol_offset + 4] & 0x0F;
        if (name_len > 15) name_len = 15;
        for (uint8_t i = 0; i < name_len; i++) {
            char c = (char)disk->data[vol_offset + 5 + i];
            disk->volume_name[i] = c;
        }
        disk->volume_name[name_len] = '\0';

        /* Prefer the volume header's total_blocks (the authoritative volume size) over the
           file-size-derived count: a genuine "32MB" ProDOS volume is 65535 blocks living in a
           65536-block (33,554,432-byte) file — one block of trailing padding. Reading the count
           from the file would over-report by that block and walk a phantom final block. Clamp to
           the file-derived size so a truncated/oversized image can't push us past the buffer. */
        uint16_t hdr_blocks = read_u16_le(disk->data + vol_offset + 41);
        disk->image_blocks = disk->total_blocks;
        if (hdr_blocks >= 3 && hdr_blocks <= disk->total_blocks)
            disk->total_blocks = hdr_blocks;

        disk->bitmap_block = read_u16_le(disk->data + vol_offset + 39);
        uint32_t bitmap_bytes = (disk->total_blocks + 7) / 8;
        disk->bitmap_size = (bitmap_bytes + 511) / 512;

        /* Validate bitmap block is within disk bounds */
        if (disk->bitmap_block >= disk->total_blocks ||
            disk->bitmap_block + disk->bitmap_size > disk->total_blocks) {
            disk->bitmap_block = 0;
            disk->bitmap_size = 0;
            disk->is_prodos = false;
        }

        disk->free_blocks = 0;
        if (disk->is_prodos) {
            for (uint32_t i = 0; i < disk->total_blocks; i++) {
                if (is_free(disk, i)) disk->free_blocks++;
            }
        }
    } else {
        disk->volume_name[0] = '\0';
        disk->bitmap_block = 0;
        disk->bitmap_size = 0;
        disk->free_blocks = 0;
    }

    return disk;
}

void libdisk_free(disk_image_t *disk) {
    if (disk) {
        free(disk->data);
        free(disk->img2_comment);
        free(disk->img2_creator_data);
        free(disk->raw_trailing);
        free(disk);
    }
}

/* Ledger DSK-07.  2IMG flags bit 31 is the LOCKED bit.  It was read, stored and
 * written back out, and never once consulted -- so `diskiigs add` on a locked
 * image succeeded and rewrote the header with the bit still set, which is worse
 * than ignoring the bit entirely: the image claims to be write-protected and is
 * not.  Refuse to write a locked image unless the caller opts out. */
#define IMG2_FLAG_LOCKED 0x80000000u

static bool libdisk_locked_write_allowed(void) {
    const char *v = getenv("ROSETTA_DISK_FORCE");
    return v && v[0] && strcmp(v, "0") != 0;
}

/* ROS-002 helpers: transactional image writes. */

/* Flush the operating system's cache for this file to stable storage
 * (fflush() has already emptied the C library buffers). */
static int libdisk_sync_file(FILE *fp) {
#ifdef _WIN32
    return _commit(_fileno(fp));
#else
    int fd = fileno(fp);
    int rc;
    do {
        rc = fsync(fd);
    } while (rc != 0 && errno == EINTR);
    return rc;
#endif
}

/* Create a new, uniquely named file in the same directory as the destination,
 * so the later replacement never crosses a filesystem boundary.  Exclusive
 * creation means an existing file is never overwritten or followed through a
 * symlink. */
static FILE *libdisk_open_temp_beside(const char *path, char **out_tmp) {
    static unsigned counter = 0;
    size_t len = strlen(path);
    size_t cap = len + 48;
    char *tmp = (char *)malloc(cap);
    if (!tmp) return NULL;
#ifdef _WIN32
    unsigned long pid = (unsigned long)_getpid();
#else
    unsigned long pid = (unsigned long)getpid();
#endif
    for (unsigned attempt = 0; attempt < 1000; attempt++) {
        int fd;
        snprintf(tmp, cap, "%s.rstmp-%lu-%u", path, pid, counter++);
#ifdef _WIN32
        fd = _open(tmp, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, 0600);
#else
        fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, 0666);
#endif
        if (fd >= 0) {
            FILE *fp;
#ifdef _WIN32
            fp = _fdopen(fd, "wb");
            if (!fp) { _close(fd); remove(tmp); free(tmp); return NULL; }
#else
            fp = fdopen(fd, "wb");
            if (!fp) { close(fd); remove(tmp); free(tmp); return NULL; }
#endif
            *out_tmp = tmp;
            return fp;
        }
        if (errno != EEXIST) break;
    }
    free(tmp);
    return NULL;
}

/* Atomically replace the destination with the temporary file (same directory). */
static int libdisk_replace_file(const char *tmp, const char *path) {
#ifdef _WIN32
    /* MoveFileEx replaces an existing destination in one operation; the
     * write-through flag asks for the directory change to reach the disk. */
    if (MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return 0;
    return -1;
#else
    struct stat st;
    /* Keep the destination's permission bits, which "wb" on the destination
     * used to keep. */
    if (stat(path, &st) == 0) (void)chmod(tmp, st.st_mode & 07777);
    return rename(tmp, path);
#endif
}

int libdisk_save(disk_image_t *disk, const char *path, disk_format_t fmt) {
    if (disk && disk->img2.present && (disk->img2.flags & IMG2_FLAG_LOCKED) &&
        !libdisk_locked_write_allowed()) {
        fprintf(stderr,
                "libdisk: error: 2IMG image is marked LOCKED (flags bit 31) -- "
                "refusing to write it.  Set ROSETTA_DISK_FORCE=1 to override.\n");
        return -1;
    }

    if (!disk || !path) return -1;

    /* ROS-009 / ROS-010 / Opus #1: resolve symlinks, refuse non-regular files,
     * read-only targets, and hard links; stage temp file beside resolved target. */
    char *resolved_path = NULL;
    const char *dest_path = path;
#ifdef _WIN32
    {
        DWORD attrs = GetFileAttributesA(path);
        if (attrs != INVALID_FILE_ATTRIBUTES) {
            if (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_DEVICE)) {
                fprintf(stderr, "libdisk: error: '%s' is not a regular file\n", path);
                return -1;
            }
            if (attrs & FILE_ATTRIBUTE_REPARSE_POINT) {
                HANDLE h = CreateFileA(path, GENERIC_WRITE,
                                       FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                       NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
                if (h == INVALID_HANDLE_VALUE) {
                    fprintf(stderr, "libdisk: error: cannot open symlink target for '%s'\n", path);
                    return -1;
                }
                if (GetFileType(h) != FILE_TYPE_DISK) {
                    CloseHandle(h);
                    fprintf(stderr, "libdisk: error: '%s' target is not a regular file\n", path);
                    return -1;
                }
                char buf[MAX_PATH * 4];
                DWORD n = GetFinalPathNameByHandleA(h, buf, (DWORD)sizeof(buf), FILE_NAME_NORMALIZED);
                CloseHandle(h);
                if (n == 0 || n >= sizeof(buf)) {
                    fprintf(stderr, "libdisk: error: cannot resolve symlink target for '%s'\n", path);
                    return -1;
                }
                const char *clean = (strncmp(buf, "\\\\?\\", 4) == 0) ? (buf + 4) : buf;
                resolved_path = _strdup(clean);
                if (!resolved_path) return -1;
                dest_path = resolved_path;
                attrs = GetFileAttributesA(dest_path);
                if (attrs == INVALID_FILE_ATTRIBUTES) {
                    fprintf(stderr, "libdisk: error: target '%s' does not exist\n", dest_path);
                    free(resolved_path); return -1;
                }
            }
            if (attrs & FILE_ATTRIBUTE_READONLY) {
                fprintf(stderr, "libdisk: error: '%s' is read-only; refusing to overwrite\n", dest_path);
                free(resolved_path); return -1;
            }
        }
    }
#else
    {
        struct stat lst;
        if (lstat(path, &lst) == 0) {
            if (S_ISLNK(lst.st_mode)) {
                resolved_path = realpath(path, NULL);
                if (!resolved_path) {
                    fprintf(stderr, "libdisk: error: cannot resolve symlink '%s': %s\n",
                            path, strerror(errno));
                    return -1;
                }
                dest_path = resolved_path;
                if (lstat(dest_path, &lst) != 0) {
                    fprintf(stderr, "libdisk: error: cannot stat symlink target '%s': %s\n",
                            dest_path, strerror(errno));
                    free(resolved_path); return -1;
                }
            }
            if (!S_ISREG(lst.st_mode)) {
                fprintf(stderr, "libdisk: error: '%s' is not a regular file; refusing to replace it\n",
                        dest_path);
                free(resolved_path); return -1;
            }
            if (lst.st_nlink > 1) {
                fprintf(stderr, "libdisk: error: '%s' has %lu hard links; refusing to break hard links on save\n",
                        dest_path, (unsigned long)lst.st_nlink);
                free(resolved_path); return -1;
            }
            if ((lst.st_mode & 0222) == 0 || access(dest_path, W_OK) != 0) {
                fprintf(stderr, "libdisk: error: '%s' is read-only or not writable; refusing to overwrite\n",
                        dest_path);
                free(resolved_path); return -1;
            }
        }
    }
#endif

    /* ROS-002: serialize into a temporary file beside the destination, then
     * replace the destination in one step (see the helpers above). */
    char *tmp_path = NULL;
    FILE *fp = libdisk_open_temp_beside(dest_path, &tmp_path);
    if (!fp) {
        fprintf(stderr, "libdisk: error: cannot create a temporary file beside '%s': %s\n",
                dest_path, strerror(errno));
        free(resolved_path);
        return -1;
    }

    int result = 0;
#ifndef _WIN32
    /* A process file-size limit (RLIMIT_FSIZE) or a full disk makes write()
     * fail, but exceeding RLIMIT_FSIZE also raises SIGXFSZ, whose default
     * action kills the process before the temporary file can be removed.
     * Ignore SIGXFSZ while the image is written, unless the caller installed
     * its own handler, and restore the previous disposition afterwards.
     * With SIGXFSZ ignored, write()/fflush()/fclose() simply fail with EFBIG
     * and no signal is left pending.  This is plain POSIX and works on both
     * Linux and macOS (macOS has no sigtimedwait(), which the earlier
     * block-and-drain approach relied on). */
    bool xfsz_ignored = false;
    struct sigaction xfsz_prev;
    {
        struct sigaction sa;
        if (sigaction(SIGXFSZ, NULL, &sa) == 0 && sa.sa_handler == SIG_DFL) {
            struct sigaction ign;
            memset(&ign, 0, sizeof(ign));
            ign.sa_handler = SIG_IGN;
            sigemptyset(&ign.sa_mask);
            ign.sa_flags = 0;
            if (sigaction(SIGXFSZ, &ign, &xfsz_prev) == 0) {
                xfsz_ignored = true;
            }
        }
    }
#endif

    if (fmt == DISK_FMT_2MG) {
        uint32_t header_len = 64;
        uint32_t data_offset = header_len;
        uint32_t blocks = disk->image_blocks > disk->total_blocks
                              ? disk->image_blocks : disk->total_blocks;
        uint32_t bytes = blocks * 512;
        uint32_t format = 1;
        uint32_t flags = 0;
        char creator[4] = {'R','O','S','E'};

        if (disk->is_img2 && disk->img2.present) {
            format = disk->img2.format;
            flags = disk->img2.flags;
            if (disk->img2.creator[0]) {
                memcpy(creator, disk->img2.creator, 4);
            }
        }

        uint32_t comment_offset = 0;
        uint32_t comment_length = 0;
        uint32_t creator_offset = 0;
        uint32_t creator_length = 0;

        if (disk->img2_comment && disk->img2_comment_len > 0) {
            comment_offset = data_offset + bytes;
            comment_length = (uint32_t)disk->img2_comment_len;
        }
        if (disk->img2_creator_data && disk->img2_creator_data_len > 0) {
            /* Comments are optional; their absent offset is zero, not the
             * end of the disk payload. Otherwise creator-only metadata is
             * appended correctly but becomes unreachable after a reload. */
            creator_offset = data_offset + bytes + comment_length;
            creator_length = (uint32_t)disk->img2_creator_data_len;
        }

        /* Canonical 2IMG header (matches the corrected reader above + the published spec):
           +8 header_len(u16) +10 version(u16=1) +12 format(u32) +16 flags(u32) +20 num_blocks(u32)
           +24 data_offset(u32) +28 data_len(u32) +32 comment_off +36 comment_len +40 creator_off +44 creator_len. */
        uint8_t header[64] = {0};
        memcpy(header, "2IMG", 4);
        memcpy(header + 4, creator, 4);
        header[8] = LO(header_len); header[9] = HI(header_len);   /* header_len: u16 */
        header[10] = 0x01; header[11] = 0x00;                     /* version: u16 = 1 */

        header[12] = LO(format); header[13] = HI(format);
        header[14] = (uint8_t)(format >> 16); header[15] = (uint8_t)(format >> 24);

        header[16] = LO(flags); header[17] = HI(flags);
        header[18] = (uint8_t)(flags >> 16); header[19] = (uint8_t)(flags >> 24);

        header[20] = LO(blocks); header[21] = HI(blocks);
        header[22] = (uint8_t)(blocks >> 16); header[23] = (uint8_t)(blocks >> 24);

        header[24] = LO(data_offset); header[25] = HI(data_offset);
        header[26] = (uint8_t)(data_offset >> 16); header[27] = (uint8_t)(data_offset >> 24);

        header[28] = LO(bytes); header[29] = HI(bytes);
        header[30] = (uint8_t)(bytes >> 16); header[31] = (uint8_t)(bytes >> 24);

        header[32] = LO(comment_offset); header[33] = HI(comment_offset);
        header[34] = (uint8_t)(comment_offset >> 16); header[35] = (uint8_t)(comment_offset >> 24);

        header[36] = LO(comment_length); header[37] = HI(comment_length);
        header[38] = (uint8_t)(comment_length >> 16); header[39] = (uint8_t)(comment_length >> 24);

        header[40] = LO(creator_offset); header[41] = HI(creator_offset);
        header[42] = (uint8_t)(creator_offset >> 16); header[43] = (uint8_t)(creator_offset >> 24);

        header[44] = LO(creator_length); header[45] = HI(creator_length);
        header[46] = (uint8_t)(creator_length >> 16); header[47] = (uint8_t)(creator_length >> 24);

        uint32_t crc = crc32_buf(header, sizeof(header));
        header[60] = LO(crc);
        header[61] = HI(crc);
        header[62] = (uint8_t)(crc >> 16);
        header[63] = (uint8_t)(crc >> 24);

        if (fwrite(header, 1, 64, fp) != 64) {
            result = -1;
        }

        if (result == 0) {
            uint32_t save_blocks = disk->image_blocks > disk->total_blocks
                                      ? disk->image_blocks : disk->total_blocks;
            size_t written = fwrite(disk->data, BLOCK_SIZE, save_blocks, fp);
            if (written != save_blocks) {
                result = -1;
            }
        }
        if (result == 0 && comment_length > 0) {
            if (fwrite(disk->img2_comment, 1, comment_length, fp) != comment_length) {
                result = -1;
            }
        }
        if (result == 0 && creator_length > 0) {
            if (fwrite(disk->img2_creator_data, 1, creator_length, fp) != creator_length) {
                result = -1;
            }
        }
    } else {
        /* Write blocks (PO order is linear) */
        if (result == 0) {
            uint32_t save_blocks = disk->image_blocks > disk->total_blocks
                                      ? disk->image_blocks : disk->total_blocks;
            size_t written = fwrite(disk->data, BLOCK_SIZE, save_blocks, fp);
            if (written != save_blocks) {
                result = -1;
            }
        }
        if (result == 0 && disk->raw_trailing && disk->raw_trailing_len > 0) {
            if (fwrite(disk->raw_trailing, 1, disk->raw_trailing_len, fp) != disk->raw_trailing_len) {
                result = -1;
            }
        }
    }

    /* ROS-002 (external audit 2026-12-25).  The image used to be written
     * straight into the destination opened with "wb", which truncated the
     * original before the first byte of the new image was written, and
     * fclose()'s result was ignored, so a write that failed while the buffer
     * was flushed (a full disk, a file-size limit) still returned success.
     * Now every write, fflush(), the flush to stable storage and fclose() are
     * checked; only a completely written temporary file replaces the
     * destination, and on any failure the temporary file is removed and the
     * original is left byte-for-byte as it was. */
    if (result == 0 && fflush(fp) != 0) result = -1;
    if (result == 0 && libdisk_sync_file(fp) != 0) result = -1;
    if (fclose(fp) != 0) result = -1;
    if (result != 0) {
        fprintf(stderr, "libdisk: error: writing '%s' failed: %s; the original file is unchanged\n",
                dest_path, strerror(errno));
        remove(tmp_path);
        free(tmp_path);
        free(resolved_path);
#ifndef _WIN32
        if (xfsz_ignored) {
            (void)sigaction(SIGXFSZ, &xfsz_prev, NULL);
        }
#endif
        return -1;
    }
    if (libdisk_replace_file(tmp_path, dest_path) != 0) {
        fprintf(stderr, "libdisk: error: cannot replace '%s' with the new image: %s; "
                "the original file is unchanged\n", dest_path, strerror(errno));
        remove(tmp_path);
        free(tmp_path);
        free(resolved_path);
#ifndef _WIN32
        if (xfsz_ignored) {
            (void)sigaction(SIGXFSZ, &xfsz_prev, NULL);
        }
#endif
        return -1;
    }
    free(tmp_path);
    free(resolved_path);
#ifndef _WIN32
    if (xfsz_ignored) {
        (void)sigaction(SIGXFSZ, &xfsz_prev, NULL);
    }
#endif
    return 0;
}

/* Find a free entry in the directory and write file header */
/* Simplified: Only root dir, seedling files (no sapling/tree support yet) */
/* Total blocks a single fork of `size` bytes consumes (key/index blocks + data),
 * matching libdisk_add_file's seedling/sapling/tree sizing. */
static uint32_t fork_total_blocks(size_t size) {
    uint32_t data_blocks = (uint32_t)((size + 511) / 512);
    if (size <= 512) return 1;                        /* seedling: 1 key block       */
    if (size <= 128 * 1024) return data_blocks + 1;   /* sapling: 1 index + data      */
    uint32_t index_blocks = (data_blocks + 255) / 256;
    return data_blocks + index_blocks + 1;            /* tree: master + index + data  */
}

/* Write one ProDOS fork ($1 seedling / $2 sapling / $3 tree) of `size` bytes,
 * allocating+filling all blocks and appending each to allocated[*ac] (caller
 * pre-sizes for rollback). Returns the fork's WHOLE-byte storage type ($01/$02/
 * $03 — the form a mini-entry stores, NOT the dir-entry nibble), key block, and
 * total blocks. 0 on success, -1 on allocation failure (caller rolls back). This
 * mirrors libdisk_add_file's fork layout; it is kept separate so that the proven
 * single-fork writer stays byte-identical and only the forked writer uses this. */
static int write_fork(disk_image_t *disk, const uint8_t *data, size_t size,
                      uint8_t *out_storage, uint32_t *out_key,
                      uint32_t *out_total, uint32_t *allocated, size_t *ac) {
    uint32_t data_blocks = (uint32_t)((size + 511) / 512);
    uint8_t  storage;
    uint32_t total, index_blocks = 0;
    if (size <= 512) { storage = 0x01; total = 1; }
    else if (size <= 128 * 1024) { storage = 0x02; total = data_blocks + 1; }
    else {
        storage = 0x03;
        index_blocks = (data_blocks + 255) / 256;
        if (index_blocks > 256) return -1;
        total = data_blocks + index_blocks + 1;
    }

    uint32_t key_block = alloc_block(disk);
    if (!key_block) return -1;
    allocated[(*ac)++] = key_block;

    if (storage == 0x01) {
        uint8_t block_buf[BLOCK_SIZE] = {0};
        if (size) memcpy(block_buf, data, size);
        set_block(disk, key_block, block_buf);
    } else if (storage == 0x02) {
        uint8_t index_data[BLOCK_SIZE] = {0};
        size_t remaining = size, data_offset = 0;
        int idx = 0;
        while (remaining > 0) {
            uint32_t db = alloc_block(disk);
            if (!db) return -1;
            allocated[(*ac)++] = db;
            index_data[idx] = LO(db);
            index_data[idx + 256] = HI(db);
            idx++;
            size_t chunk = (remaining > 512) ? 512 : remaining;
            uint8_t block_buf[BLOCK_SIZE] = {0};
            memcpy(block_buf, data + data_offset, chunk);
            set_block(disk, db, block_buf);
            remaining -= chunk;
            data_offset += chunk;
        }
        set_block(disk, key_block, index_data);
    } else {
        uint8_t master_index[BLOCK_SIZE] = {0};
        size_t remaining = size, data_offset = 0;
        int master_idx = 0;
        for (uint32_t ib = 0; ib < index_blocks; ib++) {
            uint32_t idx_block = alloc_block(disk);
            if (!idx_block) return -1;
            allocated[(*ac)++] = idx_block;
            master_index[master_idx] = LO(idx_block);
            master_index[master_idx + 256] = HI(idx_block);
            master_idx++;
            uint8_t index_data[BLOCK_SIZE] = {0};
            for (int j = 0; j < 256 && remaining > 0; j++) {
                uint32_t db = alloc_block(disk);
                if (!db) return -1;
                allocated[(*ac)++] = db;
                index_data[j] = LO(db);
                index_data[j + 256] = HI(db);
                size_t chunk = (remaining > 512) ? 512 : remaining;
                uint8_t block_buf[BLOCK_SIZE] = {0};
                memcpy(block_buf, data + data_offset, chunk);
                set_block(disk, db, block_buf);
                remaining -= chunk;
                data_offset += chunk;
            }
            set_block(disk, idx_block, index_data);
        }
        set_block(disk, key_block, master_index);
    }

    *out_storage = storage;
    *out_key = key_block;
    *out_total = total;
    return 0;
}

int libdisk_add_file(disk_image_t *disk, const char *filename,
                     const uint8_t *data, size_t size,
                     uint8_t type, uint16_t aux_type) {
    if (!disk || !disk->is_prodos || !filename || !data) return -1;
    if (libdisk_reject_bad_name("add", filename)) return -1;   /* DSK-06 */
    /* ProDOS stores a single fork's EOF in 3 bytes (entry +0x15..0x17), so the
     * maximum representable file size is 0xFFFFFF. Reject anything larger up
     * front rather than silently truncating the EOF and losing data on
     * read-back. */
    if (size > 0xFFFFFF) return -1;

    uint32_t dir_block = KEY_BLOCK;
    char leaf_name[16];
    if (!resolve_directory(disk, filename, &dir_block, leaf_name, sizeof(leaf_name))) return -1;
    if (leaf_name[0] == '\0') return -1;

    if (dir_find_entry(disk, dir_block, leaf_name, NULL, NULL, NULL)) return -1;

    uint32_t data_blocks = (uint32_t)((size + 511) / 512);
    uint32_t total_blocks = 0;
    uint8_t storage_type = 0x10;
    uint32_t index_blocks = 0;

    if (size <= 512) {
        storage_type = 0x10;
        total_blocks = 1;
    } else if (size <= 128 * 1024) {
        storage_type = 0x20;
        total_blocks = data_blocks + 1;
    } else {
        storage_type = 0x30;
        index_blocks = (data_blocks + 255) / 256;
        if (index_blocks > 256) return -1;
        total_blocks = data_blocks + index_blocks + 1;
    }

    uint32_t total_needed = total_blocks;
    if (!dir_has_free_slot(disk, dir_block)) {
        total_needed += 1;
    }
    if (total_needed > disk->free_blocks) return -1;

    uint32_t *allocated = calloc(total_blocks, sizeof(uint32_t));
    if (!allocated) return -1;
    size_t alloc_count = 0;

    uint32_t key_block = 0;

    if (storage_type == 0x10) {
        key_block = alloc_block(disk);
        if (!key_block) { free(allocated); return -1; }
        allocated[alloc_count++] = key_block;

        uint8_t block_buf[BLOCK_SIZE] = {0};
        memcpy(block_buf, data, size);
        set_block(disk, key_block, block_buf);
    } else if (storage_type == 0x20) {
        key_block = alloc_block(disk);
        if (!key_block) { free(allocated); return -1; }
        allocated[alloc_count++] = key_block;

        uint8_t index_data[BLOCK_SIZE] = {0};
        size_t remaining = size;
        size_t data_offset = 0;
        int idx = 0;

        while (remaining > 0) {
            uint32_t db = alloc_block(disk);
            if (!db) {
                rollback_allocations(disk, allocated, alloc_count);
                free(allocated);
                return -1;
            }
            allocated[alloc_count++] = db;

            index_data[idx] = LO(db);
            index_data[idx + 256] = HI(db);
            idx++;

            size_t chunk = (remaining > 512) ? 512 : remaining;
            uint8_t block_buf[BLOCK_SIZE] = {0};
            memcpy(block_buf, data + data_offset, chunk);
            set_block(disk, db, block_buf);

            remaining -= chunk;
            data_offset += chunk;
        }

        set_block(disk, key_block, index_data);
    } else {
        key_block = alloc_block(disk);
        if (!key_block) { free(allocated); return -1; }
        allocated[alloc_count++] = key_block;

        uint8_t master_index[BLOCK_SIZE] = {0};
        size_t remaining = size;
        size_t data_offset = 0;
        int master_idx = 0;

        for (uint32_t ib = 0; ib < index_blocks; ib++) {
            uint32_t idx_block = alloc_block(disk);
            if (!idx_block) {
                rollback_allocations(disk, allocated, alloc_count);
                free(allocated);
                return -1;
            }
            allocated[alloc_count++] = idx_block;
            master_index[master_idx] = LO(idx_block);
            master_index[master_idx + 256] = HI(idx_block);
            master_idx++;

            uint8_t index_data[BLOCK_SIZE] = {0};
            for (int j = 0; j < 256 && remaining > 0; j++) {
                uint32_t db = alloc_block(disk);
                if (!db) {
                    rollback_allocations(disk, allocated, alloc_count);
                    free(allocated);
                    return -1;
                }
                allocated[alloc_count++] = db;
                index_data[j] = LO(db);
                index_data[j + 256] = HI(db);

                size_t chunk = (remaining > 512) ? 512 : remaining;
                uint8_t block_buf[BLOCK_SIZE] = {0};
                memcpy(block_buf, data + data_offset, chunk);
                set_block(disk, db, block_buf);

                remaining -= chunk;
                data_offset += chunk;
            }

            set_block(disk, idx_block, index_data);
        }

        set_block(disk, key_block, master_index);
    }

    uint32_t entry_block = 0;
    int entry_offset = 0;
    if (!dir_find_free_slot(disk, dir_block, &entry_block, &entry_offset)) {
        rollback_allocations(disk, allocated, alloc_count);
        free(allocated);
        return -1;
    }

    uint8_t dir_buf[BLOCK_SIZE];
    get_block(disk, entry_block, dir_buf);
    uint8_t entry[DIR_ENTRY_LEN] = {0};
    size_t name_len = strlen(leaf_name);
    if (name_len > 15) name_len = 15;

    entry[0] = (uint8_t)(storage_type | (uint8_t)name_len);
    for (size_t i = 0; i < name_len; i++) {
        char c = leaf_name[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        entry[1 + i] = (uint8_t)c;
    }

    entry[0x10] = type;
    entry[0x11] = LO(key_block);
    entry[0x12] = HI(key_block);
    entry[0x13] = LO(total_blocks);
    entry[0x14] = HI(total_blocks);
    entry[0x15] = LO(size);
    entry[0x16] = HI(size);
    entry[0x17] = LO(size >> 16);
    uint16_t cdate = 0;
    uint16_t ctime = 0;
    prodos_now(&cdate, &ctime);
    entry[0x18] = LO(cdate);
    entry[0x19] = HI(cdate);
    entry[0x1A] = LO(ctime);
    entry[0x1B] = HI(ctime);
    entry[0x1C] = 0x00;
    entry[0x1D] = 0x00;
    entry[0x1E] = 0xC3;
    entry[0x1F] = LO(aux_type);
    entry[0x20] = HI(aux_type);
    entry[0x21] = LO(cdate);
    entry[0x22] = HI(cdate);
    entry[0x23] = LO(ctime);
    entry[0x24] = HI(ctime);
    /* Ledger DSK-03: header_pointer at +$25..$26 -- the key block of the
     * directory that OWNS this entry.  The entry is zero-initialised and the
     * writers stopped at +$24, so every file, subdirectory and extended file
     * shipped with header_pointer = 0.  ProDOS 8, GS/OS and CiderPress read
     * that as a damaged entry, and a real ProDOS delete would decrement
     * file_count in the wrong header. */
    entry[0x25] = LO(dir_block);
    entry[0x26] = HI(dir_block);

    memcpy(dir_buf + entry_offset, entry, DIR_ENTRY_LEN);
    set_block(disk, entry_block, dir_buf);

    dir_update_file_count(disk, dir_block, 1);
    free(allocated);
    return 0;
}

int libdisk_add_forked_file(disk_image_t *disk, const char *filename,
                            const uint8_t *data_fork, size_t data_size,
                            const uint8_t *rsrc_fork, size_t rsrc_size,
                            uint8_t type, uint16_t aux_type) {
    if (!disk || !disk->is_prodos || !filename) return -1;
    if (libdisk_reject_bad_name("add", filename)) return -1;   /* DSK-06 */
    if (data_size && !data_fork) return -1;
    if (rsrc_size && !rsrc_fork) return -1;
    /* Each fork's EOF is a 3-byte field in its extended mini-entry, so a single
     * fork cannot exceed 0xFFFFFF bytes without silent truncation. */
    if (data_size > 0xFFFFFF || rsrc_size > 0xFFFFFF) return -1;

    uint32_t dir_block = KEY_BLOCK;
    char leaf_name[16];
    if (!resolve_directory(disk, filename, &dir_block, leaf_name, sizeof(leaf_name))) return -1;
    if (leaf_name[0] == '\0') return -1;
    if (dir_find_entry(disk, dir_block, leaf_name, NULL, NULL, NULL)) return -1;

    /* data fork + resource fork + one extended key block. */
    uint32_t total_blocks = fork_total_blocks(data_size) + fork_total_blocks(rsrc_size) + 1;

    uint32_t total_needed = total_blocks;
    if (!dir_has_free_slot(disk, dir_block)) total_needed += 1;
    if (total_needed > disk->free_blocks) return -1;

    uint32_t *allocated = calloc(total_blocks, sizeof(uint32_t));
    if (!allocated) return -1;
    size_t alloc_count = 0;

    uint8_t  data_storage = 0, rsrc_storage = 0;
    uint32_t data_key = 0, rsrc_key = 0, data_total = 0, rsrc_total = 0;

    if (write_fork(disk, data_fork, data_size, &data_storage, &data_key,
                   &data_total, allocated, &alloc_count) < 0 ||
        write_fork(disk, rsrc_fork, rsrc_size, &rsrc_storage, &rsrc_key,
                   &rsrc_total, allocated, &alloc_count) < 0) {
        rollback_allocations(disk, allocated, alloc_count);
        free(allocated);
        return -1;
    }

    /* Extended key block: data-fork mini-entry at $000, resource fork at $100.
     * Mini-entry = +$00 storage (whole byte), +$01..02 key block, +$03..04
     * blocks used, +$05..07 EOF (3-byte LE). Matches what libdisk_read_file's
     * storage==$5 path decodes and what real ProDOS/GS/OS writes. */
    uint32_t ext_key = alloc_block(disk);
    if (!ext_key) {
        rollback_allocations(disk, allocated, alloc_count);
        free(allocated);
        return -1;
    }
    allocated[alloc_count++] = ext_key;

    uint8_t ekb[BLOCK_SIZE] = {0};
    ekb[0x000] = data_storage;
    ekb[0x001] = LO(data_key);
    ekb[0x002] = HI(data_key);
    ekb[0x003] = LO(data_total);
    ekb[0x004] = HI(data_total);
    ekb[0x005] = (uint8_t)(data_size & 0xFF);
    ekb[0x006] = (uint8_t)((data_size >> 8) & 0xFF);
    ekb[0x007] = (uint8_t)((data_size >> 16) & 0xFF);
    ekb[0x100] = rsrc_storage;
    ekb[0x101] = LO(rsrc_key);
    ekb[0x102] = HI(rsrc_key);
    ekb[0x103] = LO(rsrc_total);
    ekb[0x104] = HI(rsrc_total);
    ekb[0x105] = (uint8_t)(rsrc_size & 0xFF);
    ekb[0x106] = (uint8_t)((rsrc_size >> 8) & 0xFF);
    ekb[0x107] = (uint8_t)((rsrc_size >> 16) & 0xFF);
    set_block(disk, ext_key, ekb);

    uint32_t entry_block = 0;
    int entry_offset = 0;
    if (!dir_find_free_slot(disk, dir_block, &entry_block, &entry_offset)) {
        rollback_allocations(disk, allocated, alloc_count);
        free(allocated);
        return -1;
    }

    uint8_t dir_buf[BLOCK_SIZE];
    get_block(disk, entry_block, dir_buf);
    uint8_t entry[DIR_ENTRY_LEN] = {0};
    size_t name_len = strlen(leaf_name);
    if (name_len > 15) name_len = 15;

    entry[0] = (uint8_t)(0x50 | (uint8_t)name_len);   /* storage type $5 | name len */
    for (size_t i = 0; i < name_len; i++) {
        char c = leaf_name[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        entry[1 + i] = (uint8_t)c;
    }

    entry[0x10] = type;
    entry[0x11] = LO(ext_key);
    entry[0x12] = HI(ext_key);
    entry[0x13] = LO(total_blocks);
    entry[0x14] = HI(total_blocks);
    /* ProDOS sets an extended file's directory EOF to 512 (the extended key
     * block); each fork's real length lives in its mini-entry. Verified against
     * real GS/OS System disks (e.g. WHATS.NEW: dir EOF 512, data fork 2325). */
    entry[0x15] = 0x00;
    entry[0x16] = 0x02;
    entry[0x17] = 0x00;
    uint16_t cdate = 0;
    uint16_t ctime = 0;
    prodos_now(&cdate, &ctime);
    entry[0x18] = LO(cdate);
    entry[0x19] = HI(cdate);
    entry[0x1A] = LO(ctime);
    entry[0x1B] = HI(ctime);
    entry[0x1C] = 0x00;
    entry[0x1D] = 0x00;
    entry[0x1E] = 0xC3;
    entry[0x1F] = LO(aux_type);
    entry[0x20] = HI(aux_type);
    entry[0x21] = LO(cdate);
    entry[0x22] = HI(cdate);
    entry[0x23] = LO(ctime);
    entry[0x24] = HI(ctime);
    /* Ledger DSK-03: header_pointer at +$25..$26 -- the key block of the
     * directory that OWNS this entry.  The entry is zero-initialised and the
     * writers stopped at +$24, so every file, subdirectory and extended file
     * shipped with header_pointer = 0.  ProDOS 8, GS/OS and CiderPress read
     * that as a damaged entry, and a real ProDOS delete would decrement
     * file_count in the wrong header. */
    entry[0x25] = LO(dir_block);
    entry[0x26] = HI(dir_block);

    memcpy(dir_buf + entry_offset, entry, DIR_ENTRY_LEN);
    set_block(disk, entry_block, dir_buf);

    dir_update_file_count(disk, dir_block, 1);
    free(allocated);
    return 0;
}

static uint32_t entry_file_size(const uint8_t *entry) {
    uint32_t size = entry[0x15] | ((uint32_t)entry[0x16] << 8) | ((uint32_t)entry[0x17] << 16);
    return size;
}

static void free_seedling(disk_image_t *disk, const uint8_t *entry) {
    uint16_t block = (uint16_t)entry[0x11] | ((uint16_t)entry[0x12] << 8);
    if (block) mark_free(disk, block);
}

static void free_sapling(disk_image_t *disk, const uint8_t *entry) {
    uint16_t key_block = (uint16_t)entry[0x11] | ((uint16_t)entry[0x12] << 8);
    if (!key_block) return;

    uint8_t index_data[BLOCK_SIZE];
    get_block(disk, key_block, index_data);

    uint32_t size = entry_file_size(entry);
    uint32_t data_blocks = (uint32_t)((size + 511) / 512);

    /* Ledger DSK-05.  A ProDOS sapling has ONE 512-byte index block = 256
     * data-block pointers (lo at index_data[i], hi at index_data[i+256]), so
     * 128 KB is its maximum.  `read_fork_data()` was given exactly this guard
     * (see its `fork_size > 256u * BLOCK_SIZE` check, covered by
     * tests/test_sapling_oob.c); the DELETE path never got it.  An image
     * declaring a sapling with EOF $FFFFFF drove data_blocks to 32768, walked
     * ~32 KB past a 512-byte stack buffer and called mark_free() on stack
     * garbage -- `Illegal instruction`, exit 132 under UBSan.
     *
     * Clamp rather than reject: delete must still free the blocks a truncated
     * or over-declared entry really owns, and the index block cannot describe
     * more than 256 of them however large the EOF claims to be. */
    if (data_blocks > 256u) data_blocks = 256u;

    for (uint32_t i = 0; i < data_blocks; i++) {
        uint16_t block = (uint16_t)index_data[i] | ((uint16_t)index_data[i + 256] << 8);
        if (block) mark_free(disk, block);
    }
    mark_free(disk, key_block);
}

static void free_tree(disk_image_t *disk, const uint8_t *entry) {
    uint16_t master_block = (uint16_t)entry[0x11] | ((uint16_t)entry[0x12] << 8);
    if (!master_block) return;

    uint8_t master[BLOCK_SIZE];
    get_block(disk, master_block, master);

    uint32_t size = entry_file_size(entry);
    uint32_t data_blocks = (uint32_t)((size + 511) / 512);
    uint32_t index_blocks = (data_blocks + 255) / 256;

    /* Ledger DSK-05, same shape one level up: the master index block is also
     * 512 bytes = 256 index-block pointers, so a declared EOF of $FFFFFF drove
     * index_blocks to 128 -- in range here, but the bound is what makes that
     * true rather than a coincidence of the 3-byte EOF field's width.  State
     * it, so a future wider size field cannot reintroduce the read. */
    if (index_blocks > 256u) index_blocks = 256u;

    for (uint32_t i = 0; i < index_blocks; i++) {
        uint16_t idx_block = (uint16_t)master[i] | ((uint16_t)master[i + 256] << 8);
        if (!idx_block) continue;
        uint8_t index_data[BLOCK_SIZE];
        get_block(disk, idx_block, index_data);

        for (uint32_t j = 0; j < 256 && data_blocks > 0; j++) {
            uint16_t block = (uint16_t)index_data[j] | ((uint16_t)index_data[j + 256] << 8);
            if (block) mark_free(disk, block);
            if (data_blocks > 0) data_blocks--;
        }
        mark_free(disk, idx_block);
    }

    mark_free(disk, master_block);
}

/* Ledger DSK-02.  An extended (forked) file, storage type $05, keeps its two
 * forks behind an EXTENDED KEY BLOCK: two 256-byte mini-entries, data at
 * offset 0 and resource at offset 256, each carrying its own storage type,
 * key block and EOF.
 *
 * `libdisk_delete_file()` and `delete_directory_recursive()` both dispatched on
 * types $01/$02/$03 only, so type $05 fell through: no fork blocks, no index
 * blocks and no extended key block were freed -- while the directory entry was
 * still cleared and file_count decremented.  The blocks became permanently
 * unreachable.  `libdisk_add_forked_file()` writes such files, so the library
 * could create what it could not delete.  Measured: an 11-block forked file
 * deleted with rc=0 left `Free blocks` unchanged and 11 blocks orphaned.
 *
 * A mini-entry is not a directory entry, so rather than duplicate the
 * seedling/sapling/tree walks this synthesises the three fields those walks
 * read -- key block at +$11..$12 and EOF at +$15..$17 -- and reuses them.  One
 * walk, not two copies that can drift (cf. DSK-04). */
static void free_fork_mini_entry(disk_image_t *disk, const uint8_t *mini) {
    uint8_t storage = mini[0] & 0x0F;
    if (storage == 0) return;                    /* absent fork */

    uint8_t pseudo[DIR_ENTRY_LEN];
    memset(pseudo, 0, sizeof(pseudo));
    pseudo[0x11] = mini[1];                      /* key block lo */
    pseudo[0x12] = mini[2];                      /* key block hi */
    pseudo[0x15] = mini[5];                      /* EOF lo  */
    pseudo[0x16] = mini[6];                      /* EOF mid */
    pseudo[0x17] = mini[7];                      /* EOF hi  */

    if (storage == 0x01)      free_seedling(disk, pseudo);
    else if (storage == 0x02) free_sapling(disk, pseudo);
    else if (storage == 0x03) free_tree(disk, pseudo);
}

static void free_extended(disk_image_t *disk, const uint8_t *entry) {
    uint16_t ext_key = (uint16_t)entry[0x11] | ((uint16_t)entry[0x12] << 8);
    if (!ext_key) return;

    uint8_t ekb[BLOCK_SIZE];
    get_block(disk, ext_key, ekb);

    free_fork_mini_entry(disk, ekb + 0x000);     /* data fork     */
    free_fork_mini_entry(disk, ekb + 0x100);     /* resource fork */
    mark_free(disk, ext_key);                    /* the key block itself */
}

int libdisk_delete_file(disk_image_t *disk, const char *filename) {
    if (!disk || !disk->is_prodos || !filename) return -1;

    uint32_t dir_block = KEY_BLOCK;
    char leaf_name[16];
    if (!resolve_directory(disk, filename, &dir_block, leaf_name, sizeof(leaf_name))) return -1;
    if (leaf_name[0] == '\0') return -1;

    uint32_t entry_block = 0;
    int entry_offset = 0;
    uint8_t entry[DIR_ENTRY_LEN];
    if (!dir_find_entry(disk, dir_block, leaf_name, &entry_block, &entry_offset, entry)) return -1;

    uint8_t storage = entry[0] >> 4;
    if (storage == 0x0D || storage == 0x0E || storage == 0x0F) {
        return -1;
    }
    /* Opus 5.6 audit (v3.0.1): a locked file (destroy-enable bit 7 of the
     * access byte clear) was deleted anyway.  ProDOS refuses with $4E. */
    if ((entry[0x1E] & 0x80) == 0) {
        fprintf(stderr, "libdisk: error: delete: '%s' is locked (destroy access disabled)\n",
                leaf_name);
        return -1;
    }
    if (storage == 0x01) {
        free_seedling(disk, entry);
    } else if (storage == 0x02) {
        free_sapling(disk, entry);
    } else if (storage == 0x03) {
        free_tree(disk, entry);
    } else if (storage == 0x05) {
        free_extended(disk, entry);              /* ledger DSK-02 */
    }

    uint8_t dir_buf[BLOCK_SIZE];
    get_block(disk, entry_block, dir_buf);
    dir_buf[entry_offset] = 0x00;
    set_block(disk, entry_block, dir_buf);

    dir_update_file_count(disk, dir_block, -1);
    return 0;
}

int libdisk_rename_file(disk_image_t *disk, const char *old_name, const char *new_name) {
    if (!disk || !disk->is_prodos || !old_name || !new_name) return -1;
    /* DSK-06.  A rename target is a LEAF by contract, so it is validated
     * WHOLE -- not leaf-of-path like add/mkdir.  `rename SMALL
     * "../../etc/passwd"` used to store the whole string truncated to 15,
     * giving an entry literally named `../../ETC/PASSW`; validating only the
     * leaf would accept it, because `passwd` is a perfectly good name. */
    if (!libdisk_name_is_valid(new_name)) {
        fprintf(stderr,
                "libdisk: error: rename: '%s' is not a valid ProDOS name "
                "(1-15 chars, must start with a letter, then letters/digits/'.')\n",
                new_name);
        return -1;
    }

    uint32_t dir_block = KEY_BLOCK;
    char leaf_old[16];
    if (!resolve_directory(disk, old_name, &dir_block, leaf_old, sizeof(leaf_old))) return -1;
    if (leaf_old[0] == '\0') return -1;

    char leaf_new[16];
    normalize_name(new_name, leaf_new, sizeof(leaf_new));
    if (leaf_new[0] == '\0') return -1;

    if (dir_find_entry(disk, dir_block, leaf_new, NULL, NULL, NULL)) return -1;

    uint32_t entry_block = 0;
    int entry_offset = 0;
    uint8_t entry[DIR_ENTRY_LEN];
    if (!dir_find_entry(disk, dir_block, leaf_old, &entry_block, &entry_offset, entry)) return -1;

    /* Opus 5.6 audit (v3.0.1): a locked file (rename-enable bit 6 of the
     * access byte clear) was renamed anyway. */
    if ((entry[0x1E] & 0x40) == 0) {
        fprintf(stderr, "libdisk: error: rename: '%s' is locked (rename access disabled)\n",
                leaf_old);
        return -1;
    }

    size_t name_len = strlen(leaf_new);
    if (name_len > 15) name_len = 15;
    entry[0] = (entry[0] & 0xF0) | (uint8_t)name_len;
    for (size_t i = 0; i < name_len; i++) {
        entry[1 + i] = (uint8_t)leaf_new[i];
    }
    for (size_t i = name_len; i < 15; i++) {
        entry[1 + i] = 0x00;
    }

    /* ROS-005 (external audit 2026-12-25).  Renaming a subdirectory changed
     * only its entry in the parent directory; the subdirectory's own header
     * (storage $E, at +4 name length, +5.. name in its key block) kept the old
     * name, so the two records disagreed.  Check the subdirectory header
     * before changing anything, then give it the same new name.  Both blocks
     * are part of the in-memory image, which libdisk_save writes as one
     * transaction. */
    uint32_t sub_key = 0;
    uint8_t sub_buf[BLOCK_SIZE];
    bool is_subdir = ((entry[0] >> 4) == 0x0D);
    if (is_subdir) {
        /* ROS-012: validate strict parent linkage before mutating either block. */
        char why[160];
        if (!subdir_link_ok(disk, entry, entry_block, entry_offset, true,
                            &sub_key, why, sizeof(why))) {
            fprintf(stderr, "libdisk: error: rename: directory '%s' %s\n",
                    leaf_old, why);
            return -1;
        }
        get_block(disk, sub_key, sub_buf);
    }

    uint8_t dir_buf[BLOCK_SIZE];
    get_block(disk, entry_block, dir_buf);
    memcpy(dir_buf + entry_offset, entry, DIR_ENTRY_LEN);
    set_block(disk, entry_block, dir_buf);

    if (is_subdir) {
        sub_buf[4] = (uint8_t)(0xE0 | (uint8_t)name_len);
        for (size_t i = 0; i < name_len; i++) {
            sub_buf[5 + i] = (uint8_t)leaf_new[i];
        }
        for (size_t i = name_len; i < 15; i++) {
            sub_buf[5 + i] = 0x00;
        }
        set_block(disk, sub_key, sub_buf);
    }

    return 0;
}

int libdisk_make_dir(disk_image_t *disk, const char *path) {
    if (!disk || !disk->is_prodos || !path) return -1;
    /* DSK-06, DSK-17: validate EVERY component before creating any.  The
     * leaf-only check read `OMF/` as the empty name '' and refused it, and let
     * an invalid intermediate component (`1BAD/X`) through to the directory. */
    {
        const char *q = path;
        bool any = false;
        while (*q) {
            while (*q == '/' || *q == '\\') q++;
            if (!*q) break;
            const char *st = q;
            while (*q && *q != '/' && *q != '\\') q++;
            char comp[64];
            size_t cl = (size_t)(q - st);
            if (cl >= sizeof(comp)) cl = sizeof(comp) - 1;
            memcpy(comp, st, cl);
            comp[cl] = '\0';
            if (!libdisk_name_is_valid(comp)) {
                fprintf(stderr,
                        "libdisk: error: mkdir: '%s' is not a valid ProDOS name "
                        "(1-15 chars, must start with a letter, then letters/digits/'.')\n",
                        comp);
                return -1;
            }
            any = true;
        }
        if (!any) {
            fprintf(stderr, "libdisk: error: mkdir: empty path\n");
            return -1;
        }
    }

    uint32_t current_dir = KEY_BLOCK;
    uint32_t keys[DIR_PATH_MAX_KEYS];
    size_t nkeys = 0;
    path = volume_relative(disk, path);      /* EXT-06: '/<volume>' is the root */
    if (!path) return -1;
    const char *p = path;
    while (*p == '/' || *p == '\\') p++;

    while (*p) {
        const char *start = p;
        while (*p && *p != '/' && *p != '\\') p++;
        size_t seg_len = (size_t)(p - start);
        if (seg_len == 0) {
            while (*p == '/' || *p == '\\') p++;
            continue;
        }
        if (seg_len > 15) return -1;

        char seg[16];
        memcpy(seg, start, seg_len);
        seg[seg_len] = '\0';

        uint8_t entry[DIR_ENTRY_LEN];
        if (dir_find_entry(disk, current_dir, seg, NULL, NULL, entry)) {
            if ((entry[0] >> 4) != 0x0D) return -1;
            /* EXT-01: an existing component is followed only through a valid link. */
            if (!step_into_subdir(disk, &current_dir, seg, path, (size_t)(p - path),
                                  keys, &nkeys)) return -1;
        } else {
            uint32_t new_dir = 0;
            if (create_directory(disk, current_dir, seg, &new_dir) < 0) return -1;
            current_dir = new_dir;
        }

        while (*p == '/' || *p == '\\') p++;
    }

    return 0;
}

/* EXT-01, phase 1 of a recursive delete: walk the tree WITHOUT changing it and
 * prove every subdirectory link is genuine (strict), that no directory block is
 * reached twice (a cycle, or two directories sharing a block), and that the
 * nesting stays within DIR_MAX_DEPTH.  Only a tree that passes is deleted, so
 * a refusal leaves the image exactly as it was.  'path' holds the tree's
 * volume-relative path for the message and is extended in place. */
static int delete_tree_check(disk_image_t *disk, uint32_t dir_block, int depth,
                             uint8_t *seen, char *path, size_t path_size) {
    if (depth > DIR_MAX_DEPTH) {
        fprintf(stderr, "libdisk: error: delete: %s: nested more than %d directories "
                "deep; refusing the recursive delete\n", path, DIR_MAX_DEPTH);
        return -1;
    }
    uint32_t current = dir_block;
    while (current != 0) {
        if (!block_in_range(disk, current)) {
            fprintf(stderr, "libdisk: error: delete: %s: directory block chain leaves "
                    "the volume (block %u)\n", path, (unsigned)current);
            return -1;
        }
        if (seen[current >> 3] & (1u << (current & 7))) {
            fprintf(stderr, "libdisk: error: delete: %s: directory block %u is reached "
                    "twice (a directory cycle or a shared block); refusing the "
                    "recursive delete\n", path, (unsigned)current);
            return -1;
        }
        seen[current >> 3] |= (uint8_t)(1u << (current & 7));
        uint8_t buf[BLOCK_SIZE];
        get_block(disk, current, buf);
        int offset = (current == dir_block) ? 43 : 4;
        for (; offset + DIR_ENTRY_LEN <= BLOCK_SIZE; offset += DIR_ENTRY_LEN) {
            const uint8_t *entry = buf + offset;
            if (entry[0] == 0x00) continue;
            /* Opus 5.6 audit (v3.0.1): a recursive delete must not destroy a
             * locked file or directory inside the tree either. */
            if ((entry[0x1E] & 0x80) == 0) {
                char lname[16];
                entry_get_name(entry, lname, sizeof(lname));
                fprintf(stderr, "libdisk: error: delete: %s/%s is locked (destroy access "
                        "disabled); refusing the recursive delete (nothing was changed)\n",
                        path, lname);
                return -1;
            }
            if ((entry[0] >> 4) != 0x0D) continue;
            char name[16];
            entry_get_name(entry, name, sizeof(name));
            size_t len = strlen(path);
            if (len + 1 + strlen(name) + 1 > path_size) {
                fprintf(stderr, "libdisk: error: delete: %s/%s: path too long\n", path, name);
                return -1;
            }
            snprintf(path + len, path_size - len, "/%s", name);
            char why[160];
            uint32_t key = 0;
            if (!subdir_link_ok(disk, entry, current, offset, true, &key, why, sizeof(why))) {
                fprintf(stderr, "libdisk: error: delete: %s: damaged directory link: %s; "
                        "refusing the recursive delete (nothing was changed)\n", path, why);
                return -1;
            }
            if (delete_tree_check(disk, key, depth + 1, seen, path, path_size) < 0) return -1;
            path[len] = '\0';
        }
        current = dir_next_block(buf);
    }
    return 0;
}

/* Phase 2: free a tree delete_tree_check() has already proved sound. */
static int delete_directory_recursive(disk_image_t *disk, uint32_t dir_block, int depth) {
    /* Recursion-depth bail.  Unreachable after delete_tree_check, kept as the
     * last line of defence; its error now propagates instead of being dropped. */
    if (depth > DIR_MAX_DEPTH) return -1;

    uint32_t current = dir_block;
    int iterations = 0;
    while (current != 0 && iterations++ < 1024) {
        uint8_t buf[BLOCK_SIZE];
        get_block(disk, current, buf);
        int offset = (current == dir_block) ? 43 : 4;
        while (offset + DIR_ENTRY_LEN <= BLOCK_SIZE) {
            uint8_t entry[DIR_ENTRY_LEN];
            memcpy(entry, buf + offset, DIR_ENTRY_LEN);
            if (entry[0] != 0x00) {
                uint8_t storage = entry[0] >> 4;
                if (storage == 0x0D) {
                    uint16_t key = (uint16_t)entry[0x11] | ((uint16_t)entry[0x12] << 8);
                    if (key && delete_directory_recursive(disk, key, depth + 1) < 0) {
                        return -1;
                    }
                } else if (storage == 0x01) {
                    free_seedling(disk, entry);
                } else if (storage == 0x02) {
                    free_sapling(disk, entry);
                } else if (storage == 0x03) {
                    free_tree(disk, entry);
                } else if (storage == 0x05) {
                    /* Ledger DSK-02: the identical gap lived here too, so
                     * deleting a DIRECTORY containing a forked file leaked its
                     * blocks even after the single-file path was fixed. */
                    free_extended(disk, entry);
                }
                memset(buf + offset, 0, DIR_ENTRY_LEN);
            }
            offset += DIR_ENTRY_LEN;
        }
        set_block(disk, current, buf);
        current = dir_next_block(buf);
    }

    current = dir_block;
    iterations = 0;
    while (current != 0 && iterations++ < 1024) {
        uint8_t buf[BLOCK_SIZE];
        get_block(disk, current, buf);
        uint16_t next = dir_next_block(buf);
        mark_free(disk, current);
        current = next;
    }
    return 0;
}

int libdisk_delete_path(disk_image_t *disk, const char *path, bool recursive) {
    if (!disk || !disk->is_prodos || !path) return -1;

    uint32_t dir_block = KEY_BLOCK;
    char leaf_name[16];
    if (!resolve_directory(disk, path, &dir_block, leaf_name, sizeof(leaf_name))) return -1;
    if (leaf_name[0] == '\0') return -1;

    uint32_t entry_block = 0;
    int entry_offset = 0;
    uint8_t entry[DIR_ENTRY_LEN];
    if (!dir_find_entry(disk, dir_block, leaf_name, &entry_block, &entry_offset, entry)) return -1;

    uint8_t storage = entry[0] >> 4;
    if (storage == 0x0D) {
        if (!recursive) return -1;
        if ((entry[0x1E] & 0x80) == 0) {
            fprintf(stderr, "libdisk: error: delete: '%s' is locked (destroy access disabled)\n",
                    leaf_name);
            return -1;
        }
        /* EXT-01: prove the directory itself and its whole tree first. */
        char shown[LIBDISK_PATH_MAX + 2];
        canonicalize_path(disk, path, shown, sizeof(shown));
        char why[160];
        uint32_t key = 0;
        if (!subdir_link_ok(disk, entry, entry_block, entry_offset, true, &key,
                            why, sizeof(why))) {
            fprintf(stderr, "libdisk: error: delete: %s: damaged directory link: %s; "
                    "refusing the recursive delete (nothing was changed)\n", shown, why);
            return -1;
        }
        uint8_t *seen = (uint8_t *)calloc((disk->total_blocks + 7) / 8 + 1, 1);
        if (!seen) return -1;
        int ok = delete_tree_check(disk, key, 0, seen, shown, sizeof(shown));
        free(seen);
        if (ok < 0) return -1;
        if (delete_directory_recursive(disk, key, 0) < 0) return -1;
    } else {
        return libdisk_delete_file(disk, path);
    }

    uint8_t dir_buf[BLOCK_SIZE];
    get_block(disk, entry_block, dir_buf);
    memset(dir_buf + entry_offset, 0, DIR_ENTRY_LEN);
    set_block(disk, entry_block, dir_buf);
    dir_update_file_count(disk, dir_block, -1);
    return 0;
}

const char* libdisk_get_volume_name(disk_image_t *disk) {
    if (!disk) return NULL;
    return disk->volume_name;
}

uint32_t libdisk_get_free_blocks(disk_image_t *disk) {
    if (!disk) return 0;
    return disk->free_blocks;
}

uint32_t libdisk_get_total_blocks(disk_image_t *disk) {
    if (!disk) return 0;
    return disk->total_blocks;
}

bool libdisk_is_prodos(disk_image_t *disk) {
    if (!disk) return false;
    return disk->is_prodos;
}

int libdisk_read_block(disk_image_t *disk, uint32_t block, uint8_t *out) {
    if (!disk || !out) return -1;
    if (!block_in_range(disk, block)) return -1;
    get_block(disk, block, out);
    return 0;
}

/* The write twin of libdisk_read_block. Added so a boot block can be installed
 * at block 0: everything else about a created volume was already correct, but
 * block 0 was left zero and there was no supported way to fill it, which made
 * every image this library produced unbootable. Deliberately raw -- it does no
 * filesystem bookkeeping, so it is for structures OUTSIDE the file system
 * (block 0) and not a shortcut around libdisk_add_file. */
int libdisk_write_block(disk_image_t *disk, uint32_t block, const uint8_t *in) {
    if (!disk || !in) return -1;
    if (!block_in_range(disk, block)) return -1;
    set_block(disk, block, in);
    return 0;
}

static void build_entry_path(const char *base_path, const char *name,
                             char *out, size_t out_size) {
    if (!out || out_size == 0) return;
    out[0] = '\0';
    if (!name) return;
    if (base_path && *base_path) {
        snprintf(out, out_size, "%s/%s", base_path, name);
    } else {
        snprintf(out, out_size, "%s", name);
    }
}

static void canonicalize_path(disk_image_t *disk, const char *in, char *out, size_t out_size) {
    if (!out || out_size == 0) return;
    out[0] = '\0';
    if (!in) return;
    in = volume_relative(disk, in);          /* EXT-06: shown without the volume */
    if (!in) return;

    const char *p = in;
    while (*p == '/' || *p == '\\') p++;

    size_t len = strlen(p);
    while (len > 0 && (p[len - 1] == '/' || p[len - 1] == '\\')) {
        len--;
    }

    if (len >= out_size) len = out_size - 1;
    for (size_t i = 0; i < len; i++) {
        char c = p[i];
        if (c == '\\') c = '/';
        out[i] = c;
    }
    out[len] = '\0';
}

int libdisk_list(disk_image_t *disk, const char *path, libdisk_dirent_cb cb, void *ctx) {
    if (!disk || !disk->is_prodos || !cb) return -1;

    uint32_t dir_block = KEY_BLOCK;
    if (!resolve_dir_path(disk, path, &dir_block)) return -1;

    char base_path[LIBDISK_PATH_MAX];
    canonicalize_path(disk, path, base_path, sizeof(base_path));

    uint32_t current = dir_block;
    int iterations = 0;
    /* Bound the directory-chain walk: a crafted/corrupt image whose next-block
     * pointers form a cycle must not spin forever. 1024 blocks far exceeds any
     * real ProDOS directory. */
    while (current != 0 && iterations++ < 1024) {
        uint8_t buf[BLOCK_SIZE];
        get_block(disk, current, buf);
        int offset = (current == dir_block) ? 43 : 4;
        while (offset + DIR_ENTRY_LEN <= BLOCK_SIZE) {
            const uint8_t *entry = buf + offset;
            if (entry[0] != 0x00) {
                uint8_t storage = entry[0] >> 4;
                if (storage != 0x0E && storage != 0x0F) {
                    libdisk_dirent_t ent;
                    memset(&ent, 0, sizeof(ent));
                    entry_get_name(entry, ent.name, sizeof(ent.name));
                    build_entry_path(base_path, ent.name, ent.path, sizeof(ent.path));
                    ent.storage_type = storage;
                    ent.file_type = entry[0x10];
                    ent.aux_type = (uint16_t)entry[0x1F] | ((uint16_t)entry[0x20] << 8);
                    ent.blocks = (uint32_t)entry[0x13] | ((uint32_t)entry[0x14] << 8);
                    ent.size = entry_file_size(entry);
                    ent.create_date = read_u16_le(entry + 0x18);
                    ent.create_time = read_u16_le(entry + 0x1A);
                    ent.access = entry[0x1E];
                    ent.mod_date = read_u16_le(entry + 0x21);
                    ent.mod_time = read_u16_le(entry + 0x23);
                    ent.is_dir = (storage == 0x0D);
                    if (cb(&ent, ctx) != 0) {
                        return 0;
                    }
                }
            }
            offset += DIR_ENTRY_LEN;
        }
        current = dir_next_block(buf);
    }
    return 0;
}

int libdisk_stat(disk_image_t *disk, const char *path, libdisk_dirent_t *out) {
    if (!disk || !disk->is_prodos || !path || !*path || !out) return -1;

    uint8_t entry[DIR_ENTRY_LEN];
    if (!find_entry_by_path(disk, path, NULL, NULL, entry)) return -1;

    memset(out, 0, sizeof(*out));
    entry_get_name(entry, out->name, sizeof(out->name));
    canonicalize_path(disk, path, out->path, sizeof(out->path));
    out->storage_type = entry[0] >> 4;
    out->file_type = entry[0x10];
    out->aux_type = (uint16_t)entry[0x1F] | ((uint16_t)entry[0x20] << 8);
    out->blocks = (uint32_t)entry[0x13] | ((uint32_t)entry[0x14] << 8);
    out->size = entry_file_size(entry);
    out->create_date = read_u16_le(entry + 0x18);
    out->create_time = read_u16_le(entry + 0x1A);
    out->access = entry[0x1E];
    out->mod_date = read_u16_le(entry + 0x21);
    out->mod_time = read_u16_le(entry + 0x23);
    out->is_dir = (out->storage_type == 0x0D);
    return 0;
}

/* Read one ProDOS fork (seedling $1 / sapling $2 / tree $3) of `fork_size` bytes,
 * whose key/index/master block is `key_block`, into a freshly malloc'd buffer.
 * Shared by ordinary files and by each fork of an extended ($5) file. */
static int read_fork_data(disk_image_t *disk, uint8_t fork_storage,
                          uint32_t key_block, uint32_t fork_size, uint8_t **out_buf) {
    uint8_t *buffer = malloc(fork_size > 0 ? fork_size : 1);
    if (!buffer) return -1;
    if (fork_size == 0) { *out_buf = buffer; return 0; }

    uint32_t remaining = fork_size;
    uint32_t data_blocks = (fork_size + 511) / 512;

    /* Sparse-file rule (see file_block_ok): a zero KEY pointer with a non-zero
     * EOF is damage, not a hole -- no ProDOS writer leaves a seedling without
     * its data block or a sapling/tree without its index/master block -- so it
     * is refused rather than read from the boot block.  A zero pointer INSIDE
     * an index or master index block is a hole and reads as zeros. */
    if (fork_storage == 0x01) {
        if (!file_block_ok(disk, key_block)) { free(buffer); return -1; }
        uint8_t block_buf[BLOCK_SIZE];
        get_block(disk, key_block, block_buf);
        memcpy(buffer, block_buf, remaining > BLOCK_SIZE ? BLOCK_SIZE : remaining);
    } else if (fork_storage == 0x02) {
        /* R8: a ProDOS sapling has a SINGLE 512-byte index block = 256 data-block
         * pointers (lo at index_data[i], hi at index_data[i+256]) → max 256*512 =
         * 128 KB. A crafted image can declare storage-type sapling with a 3-byte
         * EOF > 128 KB; data_blocks would then exceed 256 and i+256 would read
         * past the 512-byte index_data buffer (stack OOB). Reject any declared
         * sapling whose size exceeds the sapling maximum before walking the index. */
        if (fork_size > 256u * BLOCK_SIZE) { free(buffer); return -1; }
        if (!file_block_ok(disk, key_block)) { free(buffer); return -1; }
        uint8_t index_data[BLOCK_SIZE];
        get_block(disk, key_block, index_data);
        uint32_t offset = 0;
        for (uint32_t i = 0; i < data_blocks && remaining > 0; i++) {
            uint16_t block = (uint16_t)index_data[i] | ((uint16_t)index_data[i + 256] << 8);
            uint8_t block_buf[BLOCK_SIZE] = {0};
            if (file_block_ok(disk, block)) get_block(disk, block, block_buf);
            uint32_t chunk = (remaining > BLOCK_SIZE) ? BLOCK_SIZE : remaining;
            memcpy(buffer + offset, block_buf, chunk);
            offset += chunk; remaining -= chunk;
        }
    } else if (fork_storage == 0x03) {
        if (!file_block_ok(disk, key_block)) { free(buffer); return -1; }
        uint8_t master[BLOCK_SIZE];
        get_block(disk, key_block, master);
        uint32_t index_blocks = (data_blocks + 255) / 256;
        uint32_t offset = 0;
        for (uint32_t i = 0; i < index_blocks && remaining > 0; i++) {
            uint16_t idx_block = (uint16_t)master[i] | ((uint16_t)master[i + 256] << 8);
            /* A zero master entry is a 128 KB hole (256 data blocks). */
            if (!file_block_ok(disk, idx_block)) {
                for (uint32_t j = 0; j < 256 && remaining > 0; j++) {
                    uint32_t chunk = (remaining > BLOCK_SIZE) ? BLOCK_SIZE : remaining;
                    memset(buffer + offset, 0, chunk);
                    offset += chunk; remaining -= chunk;
                }
                continue;
            }
            uint8_t index_data[BLOCK_SIZE];
            get_block(disk, idx_block, index_data);
            for (uint32_t j = 0; j < 256 && remaining > 0; j++) {
                uint16_t block = (uint16_t)index_data[j] | ((uint16_t)index_data[j + 256] << 8);
                uint8_t block_buf[BLOCK_SIZE] = {0};
                if (file_block_ok(disk, block)) get_block(disk, block, block_buf);
                uint32_t chunk = (remaining > BLOCK_SIZE) ? BLOCK_SIZE : remaining;
                memcpy(buffer + offset, block_buf, chunk);
                offset += chunk; remaining -= chunk;
            }
        }
    } else {
        free(buffer); return -1;
    }

    *out_buf = buffer;
    return 0;
}

int libdisk_read_fork(disk_image_t *disk, const char *path, int which_fork,
                      uint8_t **out_data, size_t *out_size,
                      uint8_t *out_type, uint16_t *out_aux) {
    if (!disk || !disk->is_prodos || !path || !out_data || !out_size) return -1;

    uint8_t entry[DIR_ENTRY_LEN];
    if (!find_entry_by_path(disk, path, NULL, NULL, entry)) return -1;

    uint8_t storage = entry[0] >> 4;
    if (storage == 0x0D || storage == 0x0E || storage == 0x0F) return -1;

    uint8_t  *buffer = NULL;
    uint32_t  size, key_block;
    uint8_t   read_storage;

    if (storage == 0x05) {
        /* Extended (forked) file: the dir key_pointer is the EXTENDED KEY BLOCK
         * ($000-$0FF = data-fork mini-entry, $100-$1FF = resource fork). A
         * mini-entry is +$00 storage_type (the WHOLE byte $1/$2/$3 — NOT nibble-
         * packed like a dir entry), +$01..02 key_block (LE), +$03..04 blocks_used,
         * +$05..07 EOF (3-byte LE). NOTE the dir-entry EOF is unreliable for an
         * extended file; the real fork length is the mini-entry EOF. which_fork
         * selects the mini-entry: DATA at $000, RESOURCE at $100 (same layout). */
        uint32_t ext_key = (uint32_t)entry[0x11] | ((uint32_t)entry[0x12] << 8);
        if (!file_block_ok(disk, ext_key)) return -1;   /* never the boot block */
        uint8_t ekb[BLOCK_SIZE];
        get_block(disk, ext_key, ekb);
        uint32_t base = (which_fork == LIBDISK_FORK_RSRC) ? 0x100 : 0x000;
        read_storage = ekb[base + 0x00] & 0x0F;   /* whole-byte storage type ($1/$2/$3) */
        key_block    = (uint32_t)ekb[base + 0x01] | ((uint32_t)ekb[base + 0x02] << 8);
        size         = (uint32_t)ekb[base + 0x05] | ((uint32_t)ekb[base + 0x06] << 8)
                     | ((uint32_t)ekb[base + 0x07] << 16);
    } else {
        /* Plain file: data fork only. A resource-fork request has no fork. */
        if (which_fork == LIBDISK_FORK_RSRC) return -1;
        read_storage = storage;
        size      = entry_file_size(entry);
        key_block = (uint32_t)entry[0x11] | ((uint32_t)entry[0x12] << 8);
    }

    if (read_fork_data(disk, read_storage, key_block, size, &buffer) < 0) return -1;

    *out_data = buffer;
    *out_size = size;
    if (out_type) *out_type = entry[0x10];
    if (out_aux) *out_aux = (uint16_t)entry[0x1F] | ((uint16_t)entry[0x20] << 8);
    return 0;
}

int libdisk_read_file(disk_image_t *disk, const char *path,
                      uint8_t **out_data, size_t *out_size,
                      uint8_t *out_type, uint16_t *out_aux) {
    /* Backward-compatible: the data fork is what callers have always received. */
    return libdisk_read_fork(disk, path, LIBDISK_FORK_DATA,
                             out_data, out_size, out_type, out_aux);
}

int libdisk_get_img2_info(disk_image_t *disk, libdisk_img2_info_t *out) {
    if (!disk || !out) return -1;
    if (!disk->is_img2 || !disk->img2.present) return -1;
    *out = disk->img2;
    return 0;
}

int libdisk_get_img2_comment(disk_image_t *disk, uint8_t **out_data, size_t *out_size) {
    if (!disk || !out_data || !out_size) return -1;
    if (!disk->img2_comment || disk->img2_comment_len == 0) return -1;
    uint8_t *buf = malloc(disk->img2_comment_len);
    if (!buf) return -1;
    memcpy(buf, disk->img2_comment, disk->img2_comment_len);
    *out_data = buf;
    *out_size = disk->img2_comment_len;
    return 0;
}
