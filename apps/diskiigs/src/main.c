/**
 * @file main.c
 * @brief diskiigs - Disk Image Tool
 */

#include "rosetta_version.h"
#include "rosetta_build_commit.h"   /* ROS-3: --version names the commit */
#include "libdisk.h"
#include "diskiigs_util.h"
#include "manifest_volume.h"
#include "prodos_bootblock.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#endif


#define PATH_BUF_SIZE 1024
#define DOS33_TRACKS 35
#define DOS33_SECTORS 16
#define DOS33_SECTOR_SIZE 256
#define DOS33_TRACK_SIZE (DOS33_SECTORS * DOS33_SECTOR_SIZE)
#define DOS33_DISK_SIZE (DOS33_TRACKS * DOS33_TRACK_SIZE)
#define DOS32_TRACKS 35
#define DOS32_SECTORS 13
#define DOS32_TRACK_SIZE (DOS32_SECTORS * DOS33_SECTOR_SIZE)
#define DOS32_DISK_SIZE (DOS32_TRACKS * DOS32_TRACK_SIZE)
#define NIB_TRACK_SIZE 0x1A00
#define NIB_TRACK_SIZE_ALT 0x1A80
#define NUFX_MAX_RECORDS 2048
#define NUFX_MAX_THREADS 4096

typedef enum {
    DOS33_LAYOUT_LOGICAL = 0,
    DOS33_LAYOUT_DOS_ORDER = 1
} dos33_layout_t;

struct dos33_entry;
typedef int (*dos33_entry_cb)(const struct dos33_entry *ent, void *ctx);

/* Forward declarations for utility wrappers (implementations moved to diskiigs_util.c) */
static void sanitize_filename(const char *name, char *out, size_t out_size);
static uint16_t read_u16_le(const uint8_t *p);
static uint16_t read_u16_be(const uint8_t *p);
static uint32_t read_u32_le(const uint8_t *p);
static uint32_t read_u32_be(const uint8_t *p);
static void upper_ascii(char *s);
static char *trim_ws(char *s);
static const char *basename_from_path(const char *path);
static bool parse_hex_u8(const char *s, uint8_t *out);
static bool parse_hex_u16(const char *s, uint16_t *out);
static bool parse_u32(const char *s, uint32_t *out);
static bool path_equal_safety(const char *a, const char *b);
static bool path_canonical_for_compare(const char *path, char *out, size_t sz);
static bool ext_matches(const char *ext, const char *suffix);
static bool path_has_ext(const char *path, const char *ext);
static void json_escape(FILE *f, const char *s);
static void csv_escape(FILE *f, const char *s);
static int ensure_dir_recursive(const char *path);
static int read_file(const char *path, uint8_t **d, size_t *s);
static int write_file(const char *path, const uint8_t *d, size_t s);

/* Forward declarations for diskiigs-specific functions */

static bool dos33_detect_layout(const uint8_t *data, size_t size, dos33_layout_t *out_layout);
static bool is_dos32_image(const uint8_t *data, size_t size);
static uint16_t dos33_count_free_sectors(const uint8_t *disk, size_t disk_size, dos33_layout_t layout);
static const uint8_t *dos32_sector_ptr(const uint8_t *disk, size_t disk_size, int track, int sector);
static uint16_t dos32_count_free_sectors(const uint8_t *disk, size_t disk_size);
static int dos33_list_catalog(const uint8_t *disk, size_t disk_size, dos33_layout_t layout,
                              dos33_entry_cb cb, void *ctx);
static int dos32_list_catalog(const uint8_t *disk, size_t disk_size, dos33_entry_cb cb, void *ctx);
static int dos32_extract_all_cb(const struct dos33_entry *ent, void *ctx);

static void print_usage(void) {
    printf("Usage:\n");
    printf("  diskiigs create <disk.2mg|po> [size_blocks] [volume] [--bootable]\n");
    printf("  diskiigs format <disk.2mg|po> [size_blocks] [volume] [--bootable]\n");
    printf("  diskiigs make <output.2mg|po> <file1> [file2 ...]\n");
    printf("  diskiigs convert <input> <output.2mg|po> [--volume NAME] [--map FILE]\n");
    printf("  diskiigs img2-info <file.2mg>\n");
    printf("  diskiigs img2-convert <input.2mg> <output.2mg|po|dsk|do|nib> [--order dos|prodos|auto]\n");
    printf("  diskiigs img2-repack <input.2mg> <output.2mg>\n");
    printf("  diskiigs rwts-scan <image> [--json] [--best-effort]\n");
    printf("  diskiigs rwts-extract <image> <output_dir> [--best-effort]\n");
    printf("  diskiigs protect-scan <woz|nib|2mg> [--json]\n");
    printf("  diskiigs preserve-copy <input> <output.woz> [--allow-lossy]\n");
    printf("  diskiigs softswitch-scan <binary|asm|trace> [--json]\n");
    printf("  diskiigs smartport-info <disk>\n");
    printf("  diskiigs smartport-extract <disk> <output_dir> [--all]\n");
    printf("  diskiigs smartport-build <output.2mg|po> <partition1.po> [partition2.po ...] [--manifest FILE.json]\n");
    printf("  diskiigs smartport-verify <disk> [--json]\n");
    printf("  diskiigs info <disk>\n");
    printf("  diskiigs list <disk> [path] [-l] [-R]\n");
    printf("  diskiigs stat <disk> <path>\n");
    printf("  diskiigs extract <disk> <path> <output> [--rsrc]\n");
    printf("  diskiigs extract-all <disk> <output_dir> [path] [--meta]\n");
    printf("  diskiigs add <disk> <file> [prodos_path] [type] [aux] [--mkdirs]\n");
    printf("  diskiigs add-forked <disk> <data_file|-> <rsrc_file|-> <prodos_path> [type] [aux]\n");
    printf("  diskiigs build --manifest FILE.json -o OUT.po\n");
    printf("  diskiigs verify --manifest FILE.json <disk>\n");
    printf("  diskiigs delete <disk> <path> [-r]\n");
    printf("  diskiigs rename <disk> <old_path> <new_name>\n");
    printf("  diskiigs mkdir <disk> <path>\n");
    printf("  diskiigs dump-block <disk> <block>\n");
    printf("  diskiigs dos33-info <disk.dsk>\n");
    printf("  diskiigs dos33-list <disk.dsk> [-l]\n");
    printf("  diskiigs dos33-extract <disk.dsk> <name> <output>\n");
    printf("  diskiigs dos33-extract-all <disk.dsk> <output_dir> [--meta]\n");
    printf("  diskiigs dos33-convert <disk.dsk> <output.2mg|po> [--volume NAME] [--map FILE]\n");
    printf("  diskiigs dos32-info <disk.dsk>\n");
    printf("  diskiigs dos32-list <disk.dsk> [-l]\n");
    printf("  diskiigs dos32-extract <disk.dsk> <name> <output>\n");
    printf("  diskiigs dos32-extract-all <disk.dsk> <output_dir> [--meta]\n");
    printf("  diskiigs dos32-convert <disk.dsk> <output.2mg|po> [--volume NAME] [--map FILE]\n");
    printf("  diskiigs woz-info <file.woz>\n");
    printf("  diskiigs woz-extract <file.woz> <CHNK> <output>\n");
    printf("  diskiigs woz-extract-track <file.woz> <track> <output.nib>\n");
    printf("  diskiigs woz-scan <file.woz> [--all] [--csv FILE] [--sector-csv FILE] [--export-tracks DIR] [--export-bits DIR]\n");
    printf("  diskiigs woz-convert <file.woz> <output.dsk|do|po> [--order dos|prodos|auto]\n");
    printf("  diskiigs nib-info <file.nib>\n");
    printf("  diskiigs nib-extract-track <file.nib> <track> <output>\n");
    printf("  diskiigs nib-scan <file.nib> [--all] [--csv FILE] [--sector-csv FILE] [--export-tracks DIR]\n");
    printf("  diskiigs nib-convert <file.nib> <output.dsk|do|po> [--order dos|prodos|auto]\n");
    printf("  diskiigs shk-info <file.shk|sdk> [--scan]\n");
    printf("  diskiigs shk-list <file.shk|sdk>\n");
    printf("  diskiigs shk-extract <file.shk|sdk> <output_dir> [--scan] [--scan-only] [--records <file.csv|jsonl>]\n");
    printf("\n");
    printf("Defaults: size=1600 (800K), type=06 (BIN), aux=0000 (hex)\n");
    printf("Map CSV: DOSNAME,PRODOSNAME,TYPE,AUX (TYPE/AUX optional; hex or decimal)\n");
}

/* ROS-004 (external audit 2026-12-25).  The container used to be chosen by a
 * case-sensitive strstr(path, ".2mg") over the WHOLE path, so an in-place
 * 'mkdir disk.2MG SUB' rewrote a 2IMG image as raw ProDOS-order blocks (losing
 * its 64-byte header), and 'mkdir archive.2mg/r.po SUB' wrapped a raw image in
 * a 2IMG header because a DIRECTORY was named .2mg.  For a new image or an
 * explicit conversion the format now comes from the final extension of the
 * basename only, compared case-insensitively. */
static disk_format_t format_for_path(const char *path) {
    if (path && (path_has_ext(basename_from_path(path), "2mg") ||
                 path_has_ext(basename_from_path(path), "2img"))) return DISK_FMT_2MG;
    return DISK_FMT_PO;
}

/* A new image, or an explicit conversion: the output name decides. */
static int save_disk(disk_image_t *disk, const char *path) {
    disk_format_t fmt = format_for_path(path);
    return libdisk_save(disk, path, fmt);
}

/* An in-place mutation (add, delete, rename, mkdir): keep the container the
 * image was loaded in, whatever the file is called. */
static int save_disk_inplace(disk_image_t *disk, const char *path) {
    libdisk_img2_info_t info;
    disk_format_t fmt = (disk && libdisk_get_img2_info(disk, &info) == 0) ? DISK_FMT_2MG : DISK_FMT_PO;
    return libdisk_save(disk, path, fmt);
}

/* Thin wrappers for functions moved to diskiigs_util.c */
static const char *basename_from_path(const char *path) { return diskutil_basename(path); }
static bool parse_hex_u8(const char *s, uint8_t *out) { return diskutil_parse_hex_u8(s, out); }
static bool parse_hex_u16(const char *s, uint16_t *out) { return diskutil_parse_hex_u16(s, out); }
static bool parse_u32(const char *s, uint32_t *out) { return diskutil_parse_u32(s, out); }
static bool path_equal_safety(const char *a, const char *b) { return diskutil_path_equal(a, b); }
static bool path_canonical_for_compare(const char *path, char *out, size_t sz) { return diskutil_path_canonical(path, out, sz); }
static bool ext_matches(const char *ext, const char *suffix) { return diskutil_ext_matches(ext, suffix); }
static bool path_has_ext(const char *path, const char *ext) { return diskutil_path_has_ext(path, ext); }
static void json_escape(FILE *f, const char *s) { diskutil_json_escape(f, s); }
static void csv_escape(FILE *f, const char *s) { diskutil_csv_escape(f, s); }

static size_t nib_track_stride(size_t tracks) {
    if (tracks >= (size_t)DOS33_TRACKS * 4) return 4;
    if (tracks >= (size_t)DOS33_TRACKS * 2) return 2;
    return 1;
}

static int ensure_dir_recursive(const char *path) { return diskutil_ensure_dir_recursive(path); }
static int read_file(const char *path, uint8_t **d, size_t *s) { return diskutil_read_file(path, d, s); }
static int write_file(const char *path, const uint8_t *d, size_t s) { return diskutil_write_file(path, d, s); }

struct woz_chunk {
    char id[5];
    uint32_t size;
    uint32_t offset;
};

static bool woz_header_valid(const uint8_t *data, size_t size, int *out_version) {
    if (!data || size < 12) return false;
    if (memcmp(data, "WOZ", 3) != 0) return false;
    if (data[3] != '1' && data[3] != '2') return false;
    if (out_version) *out_version = (data[3] == '2') ? 2 : 1;
    /* Per WOZ spec: bytes 4-7 are 0xFF 0x0A 0x0D 0x0A (FTP line-conversion
     * detector).  The previous implementation checked bytes 4..6 for
     * 0x0A 0x0D 0x0A, off-by-one from the spec, which caused valid WOZ
     * files to be rejected.  Fixed as part of AUDIT K-9 (2026-04). */
    if (data[4] != 0xFF || data[5] != 0x0A || data[6] != 0x0D || data[7] != 0x0A) return false;
    return true;
}

/* AUDIT_REMEDIATION K-9 (2026-04): WOZ header CRC enforcement.
 *
 * WOZ files carry a CRC32 at offset 8-11 (little-endian) that covers every
 * byte from offset 12 to EOF.  A saved CRC of 0 means "not computed" per
 * the WOZ spec and is accepted.  Otherwise the CRC must match.
 *
 * Defined below crc32_buf(); see ~L1260.
 */
static bool woz_crc_valid(const uint8_t *data, size_t size, bool *out_crc_checked);

static uint32_t read_u32_le(const uint8_t *p) {
    return diskutil_read_u32_le(p);
}

static void write_u16_be(uint8_t *p, uint16_t v) {
    if (!p) return;
    p[0] = (uint8_t)((v >> 8) & 0xFF);
    p[1] = (uint8_t)(v & 0xFF);
}

static void write_u32_be(uint8_t *p, uint32_t v) {
    if (!p) return;
    p[0] = (uint8_t)((v >> 24) & 0xFF);
    p[1] = (uint8_t)((v >> 16) & 0xFF);
    p[2] = (uint8_t)((v >> 8) & 0xFF);
    p[3] = (uint8_t)(v & 0xFF);
}

static void write_u32_le(uint8_t *p, uint32_t v) {
    if (!p) return;
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static int16_t read_s16_le(const uint8_t *p) {
    return (int16_t)read_u16_le(p);
}

static void print_hex_snippet(const uint8_t *data, size_t size, size_t max) {
    if (!data) return;
    size_t n = size < max ? size : max;
    for (size_t i = 0; i < n; i++) {
        printf("%02X", data[i]);
        if (i + 1 < n) printf(" ");
    }
    if (n < size) printf(" ...");
    printf("\n");
}

static void copy_ascii_trim(const uint8_t *src, size_t len, char *out, size_t out_size) {
    if (!out || out_size == 0) return;
    out[0] = '\0';
    if (!src) return;
    size_t j = 0;
    for (size_t i = 0; i < len && j + 1 < out_size; i++) {
        unsigned char c = src[i];
        if (c == 0) break;
        if (!isprint(c)) c = '.';
        out[j++] = (char)c;
    }
    while (j > 0 && out[j - 1] == ' ') j--;
    out[j] = '\0';
}

static void copy_ascii_trim_masked(const uint8_t *src, size_t len, char *out, size_t out_size, uint8_t mask) {
    if (!out || out_size == 0) return;
    out[0] = '\0';
    if (!src) return;
    size_t j = 0;
    for (size_t i = 0; i < len && j + 1 < out_size; i++) {
        unsigned char c = (unsigned char)(src[i] & mask);
        if (c == 0) break;
        if (!isprint(c)) c = '.';
        out[j++] = (char)c;
    }
    while (j > 0 && out[j - 1] == ' ') j--;
    out[j] = '\0';
}

static const char *nufx_class_hint(uint16_t klass) {
    switch (klass) {
        case 0x0000: return "message";
        case 0x0001: return "control";
        case 0x0002: return "data";
        case 0x0003: return "filename";
        default: return "unknown";
    }
}

static const char *nufx_format_hint(uint16_t format) {
    switch (format) {
        case 0x0000: return "stored";
        case 0x0001: return "huffman";
        case 0x0002: return "lzw-1";
        case 0x0003: return "lzw-2";
        case 0x0004: return "unix-12";
        case 0x0005: return "unix-16";
        case 0x0006: return "deflate";
        case 0x0007: return "bzip2";
        case 0x0008: return "zx0";
        default: return "unknown";
    }
}

static const char *nufx_kind_hint(uint16_t klass, uint16_t kind) {
    if (klass == 0x0002) {
        switch (kind) {
            case 0x0000: return "data-fork";
            case 0x0001: return "disk-image";
            case 0x0002: return "resource-fork";
            default: return "data-other";
        }
    }
    if (klass == 0x0003 && kind == 0x0000) return "filename";
    if (klass == 0x0000 && kind == 0x0000) return "message";
    return "other";
}

static bool nufx_read_code(const uint8_t *data, size_t size, size_t *pos,
                           uint64_t *bitbuf, int *bitcount,
                           int code_size, bool msb_first, int *out_code) {
    if (!data || !pos || !bitbuf || !bitcount || !out_code) return false;
    if (msb_first) {
        while (*bitcount < code_size) {
            if (*pos >= size) return false;
            *bitbuf = (*bitbuf << 8) | data[(*pos)++];
            *bitcount += 8;
        }
        int shift = *bitcount - code_size;
        int mask = (1 << code_size) - 1;
        *out_code = (int)((*bitbuf >> shift) & (uint64_t)mask);
        *bitcount -= code_size;
        if (*bitcount == 0) {
            *bitbuf = 0;
        } else {
            uint64_t keep_mask = (1ULL << *bitcount) - 1;
            *bitbuf &= keep_mask;
        }
        return true;
    }

    while (*bitcount < code_size) {
        if (*pos >= size) return false;
        *bitbuf |= (uint64_t)data[(*pos)++] << *bitcount;
        *bitcount += 8;
    }
    int mask = (1 << code_size) - 1;
    *out_code = (int)(*bitbuf & (uint64_t)mask);
    *bitbuf >>= code_size;
    *bitcount -= code_size;
    return true;
}

static int nufx_lzw_expand(int code, const uint16_t *prefix, const uint8_t *suffix,
                           uint8_t *stack, int stack_cap) {
    int len = 0;
    while (code >= 256) {
        if (len >= stack_cap) return -1;
        stack[len++] = suffix[code];
        code = prefix[code];
    }
    if (len >= stack_cap) return -1;
    stack[len++] = (uint8_t)code;
    return len;
}

typedef struct {
    uint16_t prefix[4096];
    uint8_t suffix[4096];
    int next_code;
    int code_size;
    int old_code;
    bool initialized;
} nufx_lzw_state;

static void nufx_lzw_reset(nufx_lzw_state *state) {
    if (!state) return;
    for (int i = 0; i < 256; i++) {
        state->prefix[i] = 0xFFFF;
        state->suffix[i] = (uint8_t)i;
    }
    state->next_code = 257;
    state->code_size = 9;
    state->old_code = -1;
    state->initialized = true;
}

static bool nufx_lzw_decode_chunk(nufx_lzw_state *state,
                                  const uint8_t *in, size_t in_len,
                                  uint8_t *out, size_t out_len,
                                  bool reset_state, bool msb_first,
                                  size_t *out_consumed) {
    if (!state || !in || !out) return false;
    if (out_len == 0) {
        if (out_consumed) *out_consumed = 0;
        return true;
    }

    if (reset_state || !state->initialized) nufx_lzw_reset(state);

    size_t pos = 0;
    uint64_t bitbuf = 0;
    int bitcount = 0;
    size_t out_pos = 0;

    uint8_t stack[4096];
    const int clear_code = 0x100;

    while (out_pos < out_len) {
        int code = -1;
        if (!nufx_read_code(in, in_len, &pos, &bitbuf, &bitcount,
                            state->code_size, msb_first, &code)) {
            return false;
        }

        if (code == clear_code) {
            nufx_lzw_reset(state);
            continue;
        }

        if (state->old_code < 0) {
            if (code > 255) return false;
            out[out_pos++] = (uint8_t)code;
            state->old_code = code;
            continue;
        }

        int stack_len = 0;
        uint8_t first_char = 0;
        if (code < state->next_code) {
            stack_len = nufx_lzw_expand(code, state->prefix, state->suffix, stack, (int)sizeof(stack));
            if (stack_len <= 0) return false;
            first_char = stack[stack_len - 1];
            for (int i = stack_len - 1; i >= 0 && out_pos < out_len; i--) {
                out[out_pos++] = stack[i];
            }
        } else if (code == state->next_code) {
            stack_len = nufx_lzw_expand(state->old_code, state->prefix, state->suffix,
                                        stack, (int)sizeof(stack));
            if (stack_len <= 0) return false;
            first_char = stack[stack_len - 1];
            for (int i = stack_len - 1; i >= 0 && out_pos < out_len; i--) {
                out[out_pos++] = stack[i];
            }
            if (out_pos < out_len) out[out_pos++] = first_char;
        } else {
            return false;
        }

        if (state->next_code < 4096) {
            state->prefix[state->next_code] = (uint16_t)state->old_code;
            state->suffix[state->next_code] = first_char;
            state->next_code++;
            if (state->next_code == (1 << state->code_size) && state->code_size < 12) {
                state->code_size++;
            }
        }
        state->old_code = code;
    }

    if (out_consumed) *out_consumed = pos;
    return out_pos == out_len;
}

static bool nufx_rle_expand(const uint8_t *in, size_t in_len, uint8_t rle_char,
                            uint8_t *out, size_t out_len) {
    if (!in || !out) return false;
    size_t in_pos = 0;
    size_t out_pos = 0;
    while (out_pos < out_len && in_pos < in_len) {
        uint8_t v = in[in_pos++];
        if (v != rle_char) {
            out[out_pos++] = v;
            continue;
        }
        if (in_pos + 1 > in_len) return false;
        uint8_t count = in[in_pos++];
        if (in_pos >= in_len) return false;
        uint8_t value = in[in_pos++];
        if (count == 0) return false;
        if (out_pos + count > out_len) return false;
        memset(out + out_pos, value, count);
        out_pos += count;
    }
    return out_pos == out_len;
}

typedef struct {
    int16_t left;
    int16_t right;
} squeeze_node_t;

static bool squeeze_read_bit(const uint8_t *in, size_t in_len, size_t *pos,
                             uint32_t *bitbuf, int *bitcount, int *out_bit) {
    if (!in || !pos || !bitbuf || !bitcount || !out_bit) return false;
    if (*bitcount <= 0) {
        if (*pos >= in_len) return false;
        *bitbuf = in[(*pos)++];
        *bitcount = 8;
    }
    *out_bit = (int)(*bitbuf & 1U);
    *bitbuf >>= 1;
    (*bitcount)--;
    return true;
}

static bool squeeze_decode_symbol(const squeeze_node_t *nodes, int node_count,
                                  const uint8_t *in, size_t in_len, size_t *pos,
                                  uint32_t *bitbuf, int *bitcount, int *out_sym) {
    if (!nodes || node_count <= 0 || !in || !pos || !bitbuf || !bitcount || !out_sym) return false;
    int node = 0;
    while (node >= 0) {
        if (node >= node_count) return false;
        int bit = 0;
        if (!squeeze_read_bit(in, in_len, pos, bitbuf, bitcount, &bit)) return false;
        int next = bit ? nodes[node].right : nodes[node].left;
        if (next < 0) {
            *out_sym = -next - 1;
            return true;
        }
        node = next;
    }
    return false;
}

static bool nufx_decompress_squeeze(const uint8_t *in, size_t in_len,
                                    uint8_t *out, size_t out_len) {
    if (!in || !out) return false;
    if (out_len == 0) return true;
    if (in_len < 2) return false;

    int16_t numnodes = read_s16_le(in);
    if (numnodes <= 0 || numnodes > 1024) return false;
    size_t table_bytes = (size_t)numnodes * 4;
    if (2 + table_bytes > in_len) return false;

    squeeze_node_t *nodes = calloc((size_t)numnodes, sizeof(*nodes));
    if (!nodes) return false;
    const uint8_t *p = in + 2;
    for (int i = 0; i < numnodes; i++) {
        nodes[i].left = read_s16_le(p);
        nodes[i].right = read_s16_le(p + 2);
        p += 4;
    }

    size_t pos = 2 + table_bytes;
    uint32_t bitbuf = 0;
    int bitcount = 0;
    size_t out_pos = 0;
    int last_char = 0;
    int rep_count = 0;
    bool have_last = false;

    while (out_pos < out_len) {
        if (rep_count > 0) {
            out[out_pos++] = (uint8_t)last_char;
            rep_count--;
            continue;
        }

        int sym = 0;
        if (!squeeze_decode_symbol(nodes, numnodes, in, in_len, &pos, &bitbuf, &bitcount, &sym)) {
            free(nodes);
            return false;
        }
        if (sym == 256) break;

        if (sym == 0x90) {
            int count = 0;
            if (!squeeze_decode_symbol(nodes, numnodes, in, in_len, &pos, &bitbuf, &bitcount, &count)) {
                free(nodes);
                return false;
            }
            if (count == 256) {
                free(nodes);
                return false;
            }
            if (count == 0) {
                out[out_pos++] = 0x90;
                last_char = 0x90;
                have_last = true;
                continue;
            }
            if (!have_last) {
                free(nodes);
                return false;
            }
            rep_count = count - 2;
            if (rep_count < 0) rep_count = 0;
            out[out_pos++] = (uint8_t)last_char;
            continue;
        }

        out[out_pos++] = (uint8_t)sym;
        last_char = sym;
        have_last = true;
    }

    free(nodes);
    return out_pos == out_len;
}

static bool nufx_decompress_lzw1(const uint8_t *in, size_t in_len, uint8_t rle_char,
                                 uint8_t *out, size_t out_len) {
    if (!in || !out) return false;
    size_t pos = 0;
    size_t out_pos = 0;
    nufx_lzw_state state;
    state.initialized = false;

    while (out_pos < out_len) {
        if (pos + 3 > in_len) return false;
        uint16_t rle_len = read_u16_le(in + pos);
        pos += 2;
        uint8_t lzw_flag = in[pos++];
        if (rle_len > 4096) return false;

        uint8_t chunk[4096];
        const uint8_t *chunk_src = NULL;
        size_t chunk_len = 0;

        if (lzw_flag) {
            uint8_t tmp[4096];
            size_t consumed = 0;
            bool ok = nufx_lzw_decode_chunk(&state, in + pos, in_len - pos,
                                            tmp, rle_len, true, false, &consumed);
            if (!ok) {
                state.initialized = false;
                ok = nufx_lzw_decode_chunk(&state, in + pos, in_len - pos,
                                           tmp, rle_len, true, true, &consumed);
            }
            if (!ok) return false;
            pos += consumed;

            if (rle_len == 4096) {
                chunk_src = tmp;
                chunk_len = 4096;
            } else {
                if (!nufx_rle_expand(tmp, rle_len, rle_char, chunk, sizeof(chunk))) return false;
                chunk_src = chunk;
                chunk_len = 4096;
            }
        } else {
            if (pos + rle_len > in_len) return false;
            if (rle_len == 4096) {
                chunk_src = in + pos;
                chunk_len = 4096;
            } else {
                if (!nufx_rle_expand(in + pos, rle_len, rle_char, chunk, sizeof(chunk))) return false;
                chunk_src = chunk;
                chunk_len = 4096;
            }
            pos += rle_len;
        }

        size_t remaining = out_len - out_pos;
        size_t take = chunk_len < remaining ? chunk_len : remaining;
        memcpy(out + out_pos, chunk_src, take);
        out_pos += take;
    }

    return true;
}

static bool nufx_decompress_lzw2(const uint8_t *in, size_t in_len, uint8_t rle_char,
                                 uint8_t *out, size_t out_len) {
    if (!in || !out) return false;
    size_t pos = 0;
    size_t out_pos = 0;
    nufx_lzw_state state;
    state.initialized = false;
    bool order_set = false;
    bool msb_first = false;

    while (out_pos < out_len) {
        if (pos + 2 > in_len) return false;
        uint16_t word = read_u16_le(in + pos);
        pos += 2;
        uint16_t rle_len = (uint16_t)(word & 0x1FFF);
        bool lzw_flag = (word & 0x8000) != 0;
        if (rle_len > 4096) return false;

        uint8_t chunk[4096];
        const uint8_t *chunk_src = NULL;
        size_t chunk_len = 0;

        if (!lzw_flag) {
            nufx_lzw_reset(&state);
            if (pos + rle_len > in_len) return false;
            if (rle_len == 4096) {
                chunk_src = in + pos;
                chunk_len = 4096;
            } else {
                if (!nufx_rle_expand(in + pos, rle_len, rle_char, chunk, sizeof(chunk))) return false;
                chunk_src = chunk;
                chunk_len = 4096;
            }
            pos += rle_len;
        } else {
            if (pos + 2 > in_len) return false;
            uint16_t chunk_bytes = read_u16_le(in + pos);
            pos += 2;
            if (chunk_bytes < 4) return false;
            size_t lzw_len = chunk_bytes - 4;
            if (pos + lzw_len > in_len) return false;
            uint8_t tmp[4096];
            size_t consumed = 0;

            if (!order_set) {
                bool ok = nufx_lzw_decode_chunk(&state, in + pos, lzw_len,
                                                tmp, rle_len, false, false, &consumed);
                if (!ok) {
                    state.initialized = false;
                    ok = nufx_lzw_decode_chunk(&state, in + pos, lzw_len,
                                               tmp, rle_len, false, true, &consumed);
                    if (ok) {
                        order_set = true;
                        msb_first = true;
                    }
                } else {
                    order_set = true;
                    msb_first = false;
                }
                if (!ok) return false;
            } else {
                if (!nufx_lzw_decode_chunk(&state, in + pos, lzw_len,
                                           tmp, rle_len, false, msb_first, &consumed)) {
                    return false;
                }
            }
            pos += lzw_len;

            if (rle_len == 4096) {
                chunk_src = tmp;
                chunk_len = 4096;
            } else {
                if (!nufx_rle_expand(tmp, rle_len, rle_char, chunk, sizeof(chunk))) return false;
                chunk_src = chunk;
                chunk_len = 4096;
            }
        }

        size_t remaining = out_len - out_pos;
        size_t take = chunk_len < remaining ? chunk_len : remaining;
        memcpy(out + out_pos, chunk_src, take);
        out_pos += take;
    }

    return true;
}

static bool nufx_decompress_lzc(const uint8_t *in, size_t in_len,
                                uint8_t *out, size_t out_len, int format_maxbits) {
    if (!in || !out) return false;
    if (out_len == 0) return true;

    size_t pos = 0;
    int maxbits = format_maxbits;
    bool block_mode = true;
    if (in_len >= 3 && in[0] == 0x1F && in[1] == 0x9D) {
        maxbits = in[2] & 0x1F;
        block_mode = (in[2] & 0x80) != 0;
        pos = 3;
    }
    if (maxbits < 9 || maxbits > 16) return false;

    int max_codes = 1 << maxbits;
    uint16_t *prefix = malloc((size_t)max_codes * sizeof(*prefix));
    uint8_t *suffix = malloc((size_t)max_codes * sizeof(*suffix));
    uint8_t *stack = malloc((size_t)max_codes * sizeof(*stack));
    if (!prefix || !suffix || !stack) {
        free(prefix);
        free(suffix);
        free(stack);
        return false;
    }

    for (int i = 0; i < 256; i++) {
        prefix[i] = 0xFFFF;
        suffix[i] = (uint8_t)i;
    }

    const int clear_code = 0x100;
    int next_code = block_mode ? 257 : 256;
    int code_size = 9;
    int old_code = -1;
    uint64_t bitbuf = 0;
    int bitcount = 0;
    size_t out_pos = 0;

    while (out_pos < out_len) {
        int code = -1;
        if (!nufx_read_code(in, in_len, &pos, &bitbuf, &bitcount,
                            code_size, false, &code)) {
            free(prefix);
            free(suffix);
            free(stack);
            return false;
        }

        if (block_mode && code == clear_code) {
            next_code = block_mode ? 257 : 256;
            code_size = 9;
            old_code = -1;
            continue;
        }

        if (old_code < 0) {
            if (code > 255) {
                free(prefix);
                free(suffix);
                free(stack);
                return false;
            }
            out[out_pos++] = (uint8_t)code;
            old_code = code;
            continue;
        }

        int stack_len = 0;
        uint8_t first_char = 0;
        if (code < next_code) {
            stack_len = nufx_lzw_expand(code, prefix, suffix, stack, max_codes);
            if (stack_len <= 0) {
                free(prefix);
                free(suffix);
                free(stack);
                return false;
            }
            first_char = stack[stack_len - 1];
            for (int i = stack_len - 1; i >= 0 && out_pos < out_len; i--) {
                out[out_pos++] = stack[i];
            }
        } else if (code == next_code) {
            stack_len = nufx_lzw_expand(old_code, prefix, suffix, stack, max_codes);
            if (stack_len <= 0) {
                free(prefix);
                free(suffix);
                free(stack);
                return false;
            }
            first_char = stack[stack_len - 1];
            for (int i = stack_len - 1; i >= 0 && out_pos < out_len; i--) {
                out[out_pos++] = stack[i];
            }
            if (out_pos >= out_len) {
                free(prefix);
                free(suffix);
                free(stack);
                return false;
            }
            out[out_pos++] = first_char;
        } else {
            free(prefix);
            free(suffix);
            free(stack);
            return false;
        }

        if (next_code < max_codes) {
            prefix[next_code] = (uint16_t)old_code;
            suffix[next_code] = first_char;
            next_code++;
            if (next_code == (1 << code_size) && code_size < maxbits) {
                code_size++;
            }
        }
        old_code = code;
    }

    free(prefix);
    free(suffix);
    free(stack);
    return true;
}

static uint16_t nufx_crc16_update(uint16_t crc, const uint8_t *data, size_t len) {
    if (!data) return crc;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (int b = 0; b < 8; b++) {
            if (crc & 0x8000) crc = (uint16_t)((crc << 1) ^ 0x1021);
            else crc <<= 1;
        }
    }
    return crc;
}

static bool sig_masked_eq(const uint8_t *p, const char *sig, size_t len) {
    if (!p || !sig) return false;
    for (size_t i = 0; i < len; i++) {
        if ((p[i] & 0x7F) != (uint8_t)sig[i]) return false;
    }
    return true;
}

static bool is_nufile(const uint8_t *p) {
    return sig_masked_eq(p, "NuFile", 6);
}

static bool is_nufx_record(const uint8_t *p) {
    return sig_masked_eq(p, "NuFX", 4);
}

typedef struct {
    uint16_t klass;
    uint16_t format;
    uint16_t kind;
    uint16_t crc16;
    uint32_t comp_len;
    uint32_t uncomp_len;
    size_t data_offset;
} nufx_thread_t;

typedef struct {
    size_t offset;
    size_t next_offset;
    uint16_t header_len;
    uint16_t version;
    uint32_t total_threads;
    uint16_t thread_count;
    uint16_t filename_len;
    size_t name_offset;
    size_t data_offset;
    size_t total_comp;
} nufx_record_t;

static bool nufx_peek_record_header(const uint8_t *data, size_t size, size_t offset,
                                    uint16_t *out_header_len, uint16_t *out_thread_count) {
    if (!data || offset + 12 > size) return false;
    if (!is_nufx_record(data + offset)) return false;
    uint16_t header_len = read_u16_le(data + offset + 6);
    if (header_len < 0x10 || header_len > 0x800) return false;
    if (offset + header_len > size) return false;

    /* NuFX record header: +$06 attrib_count, +$08 version_number, +$0A
     * total_threads (u32), +$0E file_sys_id, +$10 file_sys_info, +$12 access.
     * total_threads was read from +$10, i.e. file_sys_info plus the low word
     * of access -- $00E3003A for a GS/OS ShrinkIt record (':' and $E3) -- so
     * every real record failed the thread-count check, and shk-info reported
     * "Records: 0" for an archive whose master header declares one.  (ceilings
     * Appendix A item 21.)  header_len >= $10 above keeps +$0A..$0D in range. */
    uint32_t total_threads = read_u32_le(data + offset + 0x0A);
    if (total_threads == 0 || total_threads > NUFX_MAX_THREADS) return false;

    uint16_t filename_len = 0;
    if (header_len >= 2 && offset + header_len <= size) {
        filename_len = read_u16_le(data + offset + header_len - 2);
    }
    size_t thread_list = offset + header_len + filename_len;
    size_t thread_bytes = (size_t)total_threads * 16;
    if (thread_list + thread_bytes > size) return false;
    if (out_header_len) *out_header_len = header_len;
    if (out_thread_count) *out_thread_count = (uint16_t)total_threads;
    return true;
}

static size_t nufx_collect_record_offsets(const uint8_t *data, size_t size,
                                          size_t *out, size_t max_out, size_t *out_total) {
    size_t stored = 0;
    size_t total = 0;
    if (!data || size < 12) {
        if (out_total) *out_total = 0;
        return 0;
    }
    for (size_t i = 0; i + 12 <= size; i++) {
        if (!nufx_peek_record_header(data, size, i, NULL, NULL)) continue;
        if (out && stored < max_out) out[stored++] = i;
        total++;
    }
    if (out_total) *out_total = total;
    return stored;
}

static bool nufx_parse_record(const uint8_t *data, size_t size,
                              size_t offset, size_t next_offset,
                              uint16_t header_len, uint16_t thread_count,
                              nufx_record_t *rec, nufx_thread_t *threads,
                              char *name, size_t name_size) {
    if (!data || offset >= size) return false;
    if (!is_nufx_record(data + offset)) return false;
    if (next_offset > size) next_offset = size;

    uint16_t version = 0;
    if (offset + 0x0A <= size) {
        version = read_u16_le(data + offset + 8);
    }
    /* total_threads is the u32 at record +$0A (see nufx_peek_record_header). */
    uint32_t total_threads = thread_count;
    if (offset + 0x0E <= size) {
        total_threads = read_u32_le(data + offset + 0x0A);
    }
    if (total_threads == 0 || total_threads > NUFX_MAX_THREADS) return false;
    thread_count = (uint16_t)total_threads;

    uint16_t filename_len = 0;
    if (header_len >= 2 && offset + header_len <= size) {
        filename_len = read_u16_le(data + offset + header_len - 2);
    }
    size_t name_offset = offset + header_len;
    size_t thread_list = name_offset + filename_len;
    size_t thread_bytes = (size_t)thread_count * 16;
    if (thread_list + thread_bytes > size) return false;

    if (name && name_size) {
        name[0] = '\0';
        if (filename_len > 0 && name_offset + filename_len <= size) {
            copy_ascii_trim_masked(data + name_offset, filename_len, name, name_size, 0x7F);
        }
    }

    size_t total_comp = 0;
    for (size_t i = 0; i < thread_count; i++) {
        const uint8_t *tp = data + thread_list + i * 16;
        uint16_t klass = read_u16_le(tp);
        uint16_t format = read_u16_le(tp + 2);
        uint16_t kind = read_u16_le(tp + 4);
        uint16_t crc16 = read_u16_le(tp + 6);
        uint32_t uncomp_len = read_u32_le(tp + 8);
        uint32_t comp_len = read_u32_le(tp + 12);
        if (SIZE_MAX - total_comp < comp_len) return false;
        total_comp += comp_len;
        if (threads) {
            threads[i].klass = klass;
            threads[i].format = format;
            threads[i].kind = kind;
            threads[i].crc16 = crc16;
            threads[i].comp_len = comp_len;
            threads[i].uncomp_len = uncomp_len;
            threads[i].data_offset = 0;
        }
    }

    size_t data_start = thread_list + thread_bytes;
    if (data_start > next_offset || data_start + total_comp > next_offset) return false;

    if (threads) {
        size_t cursor = data_start;
        for (size_t i = 0; i < thread_count; i++) {
            threads[i].data_offset = cursor;
            cursor += threads[i].comp_len;
        }
    }

    if (name && name_size && name[0] == '\0' && threads) {
        for (size_t i = 0; i < thread_count; i++) {
            if (threads[i].klass != 0x0003 || threads[i].kind != 0x0000) continue;
            size_t len = threads[i].uncomp_len;
            if (len == 0 || len > threads[i].comp_len) len = threads[i].comp_len;
            if (threads[i].data_offset + len > size) continue;
            copy_ascii_trim_masked(data + threads[i].data_offset, len, name, name_size, 0x7F);
            break;
        }
    }

    if (rec) {
        rec->offset = offset;
        rec->next_offset = next_offset;
        rec->header_len = header_len;
        rec->version = version;
        rec->total_threads = total_threads;
        rec->thread_count = thread_count;
        rec->filename_len = filename_len;
        rec->name_offset = name_offset;
        rec->data_offset = data_start;
        rec->total_comp = total_comp;
    }

    return true;
}

static bool nufx_parse_record_with_fallback(const uint8_t *data, size_t size,
                                            const size_t *offsets, size_t offset_count,
                                            size_t index, size_t offset,
                                            uint16_t header_len, uint16_t thread_count,
                                            nufx_record_t *rec, nufx_thread_t *threads,
                                            char *name, size_t name_size) {
    for (size_t j = index + 1; j < offset_count; j++) {
        if (offsets[j] <= offset) continue;
        if (nufx_parse_record(data, size, offset, offsets[j],
                              header_len, thread_count, rec, threads, name, name_size)) {
            return true;
        }
    }
    return nufx_parse_record(data, size, offset, size,
                             header_len, thread_count, rec, threads, name, name_size);
}

static void nufx_make_base_name(const char *record_name, size_t record_index,
                                char *out, size_t out_size) {
    if (!out || out_size == 0) return;
    char tmp[128];
    if (record_name && *record_name) {
        snprintf(tmp, sizeof(tmp), "%s", record_name);
    } else {
        snprintf(tmp, sizeof(tmp), "record_%02zu", record_index);
    }
    sanitize_filename(tmp, out, out_size);
    if (out[0] == '\0') {
        snprintf(out, out_size, "record_%02zu", record_index);
    }
}

/* Ledger DSK-04: the local copy of this predicate read entry_length@+37,
 * entries_per_block@+38 and bit_map_pointer@+41 -- offsets +2 too high, which
 * were self-consistent with an older malformed writer and rejected every
 * genuine ProDOS volume.  libdisk's copy was corrected and this one was not.
 * Deleted; every caller now uses libdisk_prodos_header_valid(). */

static size_t scan_signature(const uint8_t *data, size_t size,
                             const uint8_t *sig, size_t sig_len,
                             size_t *hits, size_t max_hits) {
    if (!data || !sig || sig_len == 0 || size < sig_len) return 0;
    size_t count = 0;
    for (size_t i = 0; i + sig_len <= size; i++) {
        if (memcmp(data + i, sig, sig_len) == 0) {
            if (hits && count < max_hits) hits[count] = i;
            count++;
        }
    }
    return count;
}

static int cmp_size_t_qsort(const void *a, const void *b) {
    const size_t va = *(const size_t *)a;
    const size_t vb = *(const size_t *)b;
    return (va > vb) - (va < vb);
}

static void validate_converted_image(const uint8_t *out, size_t out_size,
                                     bool use13, bool out_prodos, bool custom_order) {
    if (!out) return;
    if (use13) {
        if (!is_dos32_image(out, out_size)) {
            fprintf(stderr, "Warning: output does not look like DOS 3.2 (13-sector)\n");
        }
        return;
    }

    if (custom_order) {
        fprintf(stderr, "Note: custom sector order detected; skipping VTOC validation\n");
        return;
    }

    dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
    if (!dos33_detect_layout(out, out_size, &layout)) {
        fprintf(stderr, "Warning: output does not look like DOS 3.3 (VTOC not found)\n");
        return;
    }
    if (out_prodos && layout == DOS33_LAYOUT_DOS_ORDER) {
        fprintf(stderr, "Warning: output appears DOS order but ProDOS order requested\n");
    }
    if (!out_prodos && layout == DOS33_LAYOUT_LOGICAL) {
        fprintf(stderr, "Warning: output appears ProDOS order but DOS order requested\n");
    }
    if (out_prodos && out_size >= 1024) {
        if (!libdisk_prodos_header_valid(out + 2 * 512, SIZE_140K)) {
            fprintf(stderr, "Note: ProDOS header not detected at block 2\n");
        }
    }
}

static size_t compute_2img_length(const uint8_t *data, size_t size) {
    if (!data || size < 64) return 0;
    if (memcmp(data, "2IMG", 4) != 0) return 0;
    /* Canonical 2IMG layout (header_len u16@8; data_len@28; comment@32; creator@40). */
    uint32_t header_len = read_u16_le(data + 8);
    if (header_len < 64) header_len = 64;
    if (header_len > size) return 0;
    uint32_t data_size = read_u32_le(data + 28);
    uint32_t data_offset = read_u32_le(data + 24);
    if (data_offset == 0) data_offset = header_len;
    uint32_t comment_offset = read_u32_le(data + 32);
    uint32_t comment_len = read_u32_le(data + 36);
    uint32_t creator_offset = read_u32_le(data + 40);
    uint32_t creator_len = read_u32_le(data + 44);

    size_t end = header_len;
    if (data_offset && data_size) {
        size_t data_end = (size_t)data_offset + data_size;
        if (data_end > end) end = data_end;
    }
    if (comment_offset && comment_len) {
        size_t comment_end = (size_t)comment_offset + comment_len;
        if (comment_end > end) end = comment_end;
    }
    if (creator_offset && creator_len) {
        size_t creator_end = (size_t)creator_offset + creator_len;
        if (creator_end > end) end = creator_end;
    }
    if (end > size) return 0;
    return end;
}

typedef struct {
    uint32_t header_len;
    uint32_t format;
    uint32_t flags;
    uint32_t blocks;
    uint32_t data_size;
    uint32_t data_offset;
    uint32_t comment_offset;
    uint32_t comment_length;
    uint32_t creator_offset;
    uint32_t creator_length;
    uint32_t header_crc;
    bool header_crc_present;
} img2_header_t;

typedef struct {
    uint8_t *file_data;
    size_t file_size;
    const uint8_t *payload;
    size_t payload_size;
    bool is_img2;
    uint32_t img2_format;
    uint32_t img2_flags;
} disk_payload_t;

static const char *img2_format_hint(uint32_t format) {
    switch (format) {
        case 0: return "dos-order";
        case 1: return "prodos-order";
        case 2: return "nib";
        default: return "unknown";
    }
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
    if (!data) return 0;
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc = crc32_update(crc, data[i]);
    }
    return ~crc;
}

/* AUDIT_REMEDIATION K-9 body (fwd-declared above woz_header_valid). */
static bool woz_crc_valid(const uint8_t *data, size_t size, bool *out_crc_checked) {
    if (out_crc_checked) *out_crc_checked = false;
    if (!woz_header_valid(data, size, NULL)) return false;
    if (size < 12) return false;
    uint32_t saved_crc = read_u32_le(data + 8);
    if (saved_crc == 0) {
        /* WOZ spec: CRC of 0 means "not computed"; accept without checking. */
        return true;
    }
    if (size <= 12) return false;  /* non-zero CRC requires payload */
    uint32_t calc_crc = crc32_buf(data + 12, size - 12);
    if (calc_crc != saved_crc) return false;
    if (out_crc_checked) *out_crc_checked = true;
    return true;
}

static bool img2_parse_header(const uint8_t *data, size_t size, img2_header_t *out) {
    if (!data || size < 64 || !out) return false;
    if (memcmp(data, "2IMG", 4) != 0) return false;
    uint32_t header_len = read_u16_le(data + 8);   /* 2IMG header_len is u16 at +8 */
    if (header_len < 64) header_len = 64;
    if (header_len > size) return false;
    uint32_t saved_crc = read_u32_le(data + 60);
    if (saved_crc != 0) {
        uint8_t *header_copy = (uint8_t *)malloc(header_len);
        if (!header_copy) return false;
        memcpy(header_copy, data, header_len);
        header_copy[60] = 0;
        header_copy[61] = 0;
        header_copy[62] = 0;
        header_copy[63] = 0;
        uint32_t calc_crc = crc32_buf(header_copy, header_len);
        free(header_copy);
        if (calc_crc != saved_crc) return false;
    }
    /* Canonical 2IMG: format u32@12, flags u32@16, num_blocks@20, data_offset@24, data_len@28. */
    uint32_t format = read_u32_le(data + 12);
    uint32_t flags = read_u32_le(data + 16);
    uint32_t blocks = read_u32_le(data + 20);
    uint32_t data_size = read_u32_le(data + 28);
    uint32_t data_offset = read_u32_le(data + 24);
    if (data_offset == 0) data_offset = header_len;

    if (data_size == 0 && blocks > 0) {
        uint64_t ds = (uint64_t)blocks * 512u;
        if (ds > 0xFFFFFFFFu) return false;  /* block count would overflow 32-bit data_size */
        data_size = (uint32_t)ds;
    }
    if (data_size == 0 && data_offset < size) {
        data_size = (uint32_t)(size - data_offset);
    }
    if (data_offset > size) return false;
    if ((size_t)data_offset + data_size > size) return false;

    out->header_len = header_len;
    out->format = format;
    out->flags = flags;
    out->blocks = blocks;
    out->data_size = data_size;
    out->data_offset = data_offset;
    out->comment_offset = read_u32_le(data + 32);
    out->comment_length = read_u32_le(data + 36);
    out->creator_offset = read_u32_le(data + 40);
    out->creator_length = read_u32_le(data + 44);
    out->header_crc = saved_crc;
    out->header_crc_present = (saved_crc != 0);
    return true;
}

static bool load_disk_payload(const char *path, disk_payload_t *out) {
    if (!path || !out) return false;
    memset(out, 0, sizeof(*out));
    if (read_file(path, &out->file_data, &out->file_size) < 0) return false;
    out->payload = out->file_data;
    out->payload_size = out->file_size;
    out->is_img2 = false;
    out->img2_format = 0;
    out->img2_flags = 0;

    bool looks_img2 = (out->file_size >= 4 && memcmp(out->file_data, "2IMG", 4) == 0);
    if (looks_img2) {
        img2_header_t hdr;
        if (!img2_parse_header(out->file_data, out->file_size, &hdr)) {
            fprintf(stderr, "Invalid 2IMG header/CRC: %s\n", path);
            free(out->file_data);
            memset(out, 0, sizeof(*out));
            return false;
        }
        out->is_img2 = true;
        out->img2_format = hdr.format;
        out->img2_flags = hdr.flags;
        out->payload = out->file_data + hdr.data_offset;
        out->payload_size = hdr.data_size;
    }
    return true;
}

static void free_disk_payload(disk_payload_t *payload) {
    if (!payload) return;
    free(payload->file_data);
    payload->file_data = NULL;
    payload->file_size = 0;
    payload->payload = NULL;
    payload->payload_size = 0;
    payload->is_img2 = false;
    payload->img2_format = 0;
    payload->img2_flags = 0;
}

static void print_img2_header_info(const uint8_t *data, size_t size, const img2_header_t *hdr) {
    if (!hdr) return;
    printf("2IMG: yes\n");
    if (data && size >= 8) {
        char creator[5];
        memcpy(creator, data + 4, 4);
        creator[4] = '\0';
        printf("2IMG Creator: %s\n", creator[0] ? creator : "????");
    }
    printf("2IMG Header Len: %u\n", hdr->header_len);
    printf("2IMG Format: %u (%s)\n", hdr->format, img2_format_hint(hdr->format));
    printf("2IMG Flags: 0x%04X\n", (unsigned int)hdr->flags);
    printf("2IMG Data Offset: %u\n", hdr->data_offset);
    printf("2IMG Data Size: %u\n", hdr->data_size);
    if (hdr->header_crc_present) {
        printf("2IMG Header CRC32: 0x%08X\n", (unsigned int)hdr->header_crc);
    }
    printf("2IMG Comment Len: %u\n", hdr->comment_length);
    if (data && hdr->comment_length > 0) {
        size_t end = (size_t)hdr->comment_offset + hdr->comment_length;
        if (hdr->comment_offset > 0 && end <= size) {
            char preview[81];
            copy_ascii_trim(data + hdr->comment_offset, hdr->comment_length, preview, sizeof(preview));
            printf("2IMG Comment: %s\n", preview[0] ? preview : "(binary)");
        }
    }
}

static size_t compute_woz_length(const uint8_t *data, size_t size) {
    int version = 0;
    if (!woz_header_valid(data, size, &version)) return 0;
    size_t offset = 12;
    while (offset + 8 <= size) {
        uint32_t chunk_size = read_u32_le(data + offset + 4);
        size_t next = offset + 8 + (size_t)chunk_size;
        if (next > size) break;
        offset = next;
    }
    return offset;
}

static const char *nufx_guess_ext(const uint8_t *data, size_t size, size_t *out_len) {
    if (!data || size < 4) return NULL;
    if (memcmp(data, "2IMG", 4) == 0) {
        size_t len = compute_2img_length(data, size);
        if (len > 0 && len <= size) {
            if (out_len) *out_len = len;
            return ".2mg";
        }
    }
    if (memcmp(data, "WOZ1", 4) == 0 || memcmp(data, "WOZ2", 4) == 0) {
        size_t len = compute_woz_length(data, size);
        if (len > 0 && len <= size) {
            if (out_len) *out_len = len;
            return ".woz";
        }
    }
    return NULL;
}

static void nufx_write_record_header(FILE *out, bool json) {
    if (!out || json) return;
    fprintf(out, "record_index,record_name,record_offset,record_version,thread_index,class,format,kind,crc16,comp_len,uncomp_len,data_offset,class_hint,format_hint,kind_hint\n");
}

static void nufx_write_record_row(FILE *out, bool json,
                                  size_t record_index, const char *record_name,
                                  const nufx_record_t *rec, size_t thread_index,
                                  const nufx_thread_t *thread) {
    if (!out || !rec || !thread) return;
    if (json) {
        fprintf(out, "{\"record_index\":%zu,", record_index);
        fprintf(out, "\"record_name\":\"");
        json_escape(out, record_name ? record_name : "");
        fprintf(out, "\",\"record_offset\":%zu", rec->offset);
        fprintf(out, ",\"record_version\":%u", (unsigned int)rec->version);
        fprintf(out, ",\"thread_index\":%zu", thread_index);
        fprintf(out, ",\"class\":%u", (unsigned int)thread->klass);
        fprintf(out, ",\"format\":%u", (unsigned int)thread->format);
        fprintf(out, ",\"kind\":%u", (unsigned int)thread->kind);
        fprintf(out, ",\"crc16\":%u", (unsigned int)thread->crc16);
        fprintf(out, ",\"comp_len\":%u", (unsigned int)thread->comp_len);
        fprintf(out, ",\"uncomp_len\":%u", (unsigned int)thread->uncomp_len);
        fprintf(out, ",\"data_offset\":%zu", thread->data_offset);
        fprintf(out, ",\"class_hint\":\"%s\"", nufx_class_hint(thread->klass));
        fprintf(out, ",\"format_hint\":\"%s\"", nufx_format_hint(thread->format));
        fprintf(out, ",\"kind_hint\":\"%s\"}\n", nufx_kind_hint(thread->klass, thread->kind));
    } else {
        fprintf(out, "%zu,\"", record_index);
        csv_escape(out, record_name ? record_name : "");
        fprintf(out, "\",%zu,%u,%zu,0x%04X,0x%04X,0x%04X,0x%04X,%u,%u,%zu,%s,%s,%s\n",
                rec->offset, (unsigned int)rec->version, thread_index,
                (unsigned int)thread->klass,
                (unsigned int)thread->format,
                (unsigned int)thread->kind,
                (unsigned int)thread->crc16,
                (unsigned int)thread->comp_len,
                (unsigned int)thread->uncomp_len,
                thread->data_offset,
                nufx_class_hint(thread->klass),
                nufx_format_hint(thread->format),
                nufx_kind_hint(thread->klass, thread->kind));
    }
}

static bool print_partition_map(disk_image_t *disk) {
    if (!disk) return false;
    uint32_t total_blocks = libdisk_get_total_blocks(disk);
    if (total_blocks <= SIZE_140K) return false;

    uint8_t block0[512];
    if (libdisk_read_block(disk, 0, block0) < 0) return false;

    uint16_t driver_sig = read_u16_be(block0 + 0);
    if (driver_sig == 0x4552) {
        uint16_t block_size = read_u16_be(block0 + 2);
        uint32_t block_count = read_u32_be(block0 + 4);
        uint16_t driver_count = read_u16_be(block0 + 0x10);
        printf("Driver map: sig=ER block_size=%u blocks=%u drivers=%u\n",
               block_size, block_count, driver_count);
    }

    uint8_t block1[512];
    if (libdisk_read_block(disk, 1, block1) < 0) return false;
    uint16_t map_sig = read_u16_be(block1 + 0);
    if (map_sig != 0x504D) {
        printf("Partition map: none\n");
        return false;
    }

    uint32_t map_entries = read_u32_be(block1 + 4);
    if (map_entries == 0) {
        printf("Partition map: empty\n");
        return false;
    }
    if (map_entries > total_blocks - 1) {
        printf("Partition map: invalid (entries=%u > max=%u)\n", map_entries, total_blocks - 1);
        return false;
    }

    uint32_t max_entries = map_entries;
    uint64_t *range_starts = (uint64_t *)calloc(max_entries, sizeof(*range_starts));
    uint64_t *range_ends = (uint64_t *)calloc(max_entries, sizeof(*range_ends));
    if (!range_starts || !range_ends) {
        free(range_starts);
        free(range_ends);
        printf("Partition map: invalid (out of memory validating map)\n");
        return false;
    }

    printf("Partition map: entries=%u\n", map_entries);
    uint32_t count_prodos = 0;
    uint32_t count_hfs = 0;
    uint32_t count_driver = 0;
    uint32_t count_map = 0;
    uint32_t count_other = 0;
    for (uint32_t i = 0; i < max_entries; i++) {
        uint8_t block[512];
        if (libdisk_read_block(disk, 1 + i, block) < 0) {
            printf("Partition map: invalid (failed reading entry %u)\n", i + 1);
            free(range_starts);
            free(range_ends);
            return false;
        }
        if (read_u16_be(block + 0) != 0x504D) {
            printf("Partition map: invalid (bad signature at entry %u)\n", i + 1);
            free(range_starts);
            free(range_ends);
            return false;
        }

        uint32_t pblock_start = read_u32_be(block + 8);
        uint32_t pblock_count = read_u32_be(block + 0x0C);
        uint32_t lblock_start = read_u32_be(block + 0x50);
        uint32_t lblock_count = read_u32_be(block + 0x54);
        uint32_t flags = read_u32_be(block + 0x58);
        if (pblock_count == 0) {
            printf("Partition map: invalid (entry %u has zero physical block count)\n", i + 1);
            free(range_starts);
            free(range_ends);
            return false;
        }
        if (lblock_count == 0) {
            printf("Partition map: invalid (entry %u has zero logical block count)\n", i + 1);
            free(range_starts);
            free(range_ends);
            return false;
        }
        uint64_t pstart64 = pblock_start;
        uint64_t pend64 = pstart64 + (uint64_t)pblock_count;
        if (pend64 > total_blocks) {
            printf("Partition map: invalid (entry %u physical range %u+%u exceeds disk)\n",
                   i + 1, pblock_start, pblock_count);
            free(range_starts);
            free(range_ends);
            return false;
        }
        uint64_t lend64 = (uint64_t)lblock_start + (uint64_t)lblock_count;
        /* pmLgDataStart is relative to this partition (Inside Macintosh:
         * Devices, SCSI Manager pp. 3-12, 3-15 and 3-26; ledger DSK-08). */
        if (lend64 > pblock_count) {
            printf("Partition map: invalid (entry %u logical range %u+%u inconsistent with physical %u+%u)\n",
                   i + 1, lblock_start, lblock_count, pblock_start, pblock_count);
            free(range_starts);
            free(range_ends);
            return false;
        }
        for (uint32_t j = 0; j < i; j++) {
            if (pstart64 < range_ends[j] && range_starts[j] < pend64) {
                printf("Partition map: invalid (entry %u overlaps entry %u)\n", i + 1, j + 1);
                free(range_starts);
                free(range_ends);
                return false;
            }
        }
        range_starts[i] = pstart64;
        range_ends[i] = pend64;

        char name[33];
        char type[33];
        char type_upper[33];
        copy_ascii_trim(block + 0x10, 32, name, sizeof(name));
        copy_ascii_trim(block + 0x30, 32, type, sizeof(type));
        snprintf(type_upper, sizeof(type_upper), "%s", type);
        upper_ascii(type_upper);

        const char *class_label = "other";
        const char *fs_hint = "";
        if (strstr(type_upper, "PRODOS")) {
            class_label = "prodos";
            count_prodos++;
        } else if (strstr(type_upper, "HFS")) {
            class_label = "hfs";
            count_hfs++;
        } else if (strstr(type_upper, "PARTITION_MAP")) {
            class_label = "map";
            count_map++;
        } else if (strstr(type_upper, "DRIVER")) {
            class_label = "driver";
            count_driver++;
        } else {
            count_other++;
        }

        if (pblock_count >= 3 && pblock_start + 2 < total_blocks) {
            uint8_t vol_hdr[512];
            if (libdisk_read_block(disk, pblock_start + 2, vol_hdr) == 0) {
                if (libdisk_prodos_header_valid(vol_hdr, pblock_count)) {
                    fs_hint = "ProDOS";
                } else {
                    uint16_t sig = read_u16_be(vol_hdr);
                    if (sig == 0x4244) fs_hint = "HFS";
                    else if (sig == 0x482B) fs_hint = "HFS+";
                }
            }
        }

        const char *status = "";
        printf("  %2u: %-16s %-20s p=%u+%u l=%u+%u flags=0x%08X class=%s",
               i + 1,
               name[0] ? name : "(unnamed)",
               type[0] ? type : "(unknown)",
               pblock_start, pblock_count,
               lblock_start, lblock_count,
               flags,
               class_label);
        if (fs_hint && fs_hint[0]) printf(" fs=%s", fs_hint);
        printf("%s\n", status);
    }

    free(range_starts);
    free(range_ends);
    printf("Partition summary: prodos=%u hfs=%u driver=%u map=%u other=%u\n",
           count_prodos, count_hfs, count_driver, count_map, count_other);
    return true;
}

static int woz_list_chunks(const uint8_t *data, size_t size,
                           struct woz_chunk *out, size_t max, size_t *out_count) {
    if (!data || size < 12) return -1;
    size_t offset = 12;
    size_t count = 0;
    while (offset + 8 <= size) {
        struct woz_chunk chunk;
        memset(&chunk, 0, sizeof(chunk));
        memcpy(chunk.id, data + offset, 4);
        chunk.id[4] = '\0';
        chunk.size = read_u32_le(data + offset + 4);
        chunk.offset = (uint32_t)offset + 8;

        if (chunk.offset + chunk.size > size) return -1;

        if (out && count < max) {
            out[count] = chunk;
        }
        count++;
        offset = chunk.offset + chunk.size;
    }

    if (out_count) *out_count = count;
    return 0;
}

static const struct woz_chunk *woz_find_chunk(const struct woz_chunk *chunks, size_t count, const char *id) {
    if (!chunks || !id || strlen(id) != 4) return NULL;
    for (size_t i = 0; i < count; i++) {
        if (memcmp(chunks[i].id, id, 4) == 0) return &chunks[i];
    }
    return NULL;
}

static uint16_t read_u16_le(const uint8_t *p) { return diskutil_read_u16_le(p); }
static uint16_t read_u16_be(const uint8_t *p) { return diskutil_read_u16_be(p); }
static uint32_t read_u32_be(const uint8_t *p) { return diskutil_read_u32_be(p); }

static bool nib_get_track_size(size_t size, size_t *out_track_size, size_t *out_tracks) {
    if (!out_track_size || !out_tracks) return false;
    if (size % NIB_TRACK_SIZE == 0) {
        *out_track_size = NIB_TRACK_SIZE;
        *out_tracks = size / NIB_TRACK_SIZE;
        return true;
    }
    if (size % NIB_TRACK_SIZE_ALT == 0) {
        *out_track_size = NIB_TRACK_SIZE_ALT;
        *out_tracks = size / NIB_TRACK_SIZE_ALT;
        return true;
    }
    return false;
}

static uint8_t decode_4and4(uint8_t a, uint8_t b) {
    return (uint8_t)(((a & 0x55) << 1) | (b & 0x55));
}

static const uint8_t denib_table[256] = {
    [0x96] = 0x00, [0x97] = 0x01, [0x9A] = 0x02, [0x9B] = 0x03,
    [0x9D] = 0x04, [0x9E] = 0x05, [0x9F] = 0x06,
    [0xA6] = 0x07, [0xA7] = 0x08, [0xAB] = 0x09, [0xAC] = 0x0A,
    [0xAD] = 0x0B, [0xAE] = 0x0C, [0xAF] = 0x0D,
    [0xB2] = 0x0E, [0xB3] = 0x0F, [0xB4] = 0x10, [0xB5] = 0x11,
    [0xB6] = 0x12, [0xB7] = 0x13, [0xB9] = 0x14, [0xBA] = 0x15,
    [0xBB] = 0x16, [0xBC] = 0x17, [0xBD] = 0x18, [0xBE] = 0x19,
    [0xBF] = 0x1A, [0xCB] = 0x1B, [0xCD] = 0x1C, [0xCE] = 0x1D,
    [0xCF] = 0x1E, [0xD3] = 0x1F, [0xD6] = 0x20, [0xD7] = 0x21,
    [0xD9] = 0x22, [0xDA] = 0x23, [0xDB] = 0x24, [0xDC] = 0x25,
    [0xDD] = 0x26, [0xDE] = 0x27, [0xDF] = 0x28, [0xE5] = 0x29,
    [0xE6] = 0x2A, [0xE7] = 0x2B, [0xE9] = 0x2C, [0xEA] = 0x2D,
    [0xEB] = 0x2E, [0xEC] = 0x2F, [0xED] = 0x30, [0xEE] = 0x31,
    [0xEF] = 0x32, [0xF2] = 0x33, [0xF3] = 0x34, [0xF4] = 0x35,
    [0xF5] = 0x36, [0xF6] = 0x37, [0xF7] = 0x38, [0xF9] = 0x39,
    [0xFA] = 0x3A, [0xFB] = 0x3B, [0xFC] = 0x3C, [0xFD] = 0x3D,
    [0xFE] = 0x3E, [0xFF] = 0x3F
};

/* Ledger TST-09.  This table used to be the first 32 entries of the 6-AND-2
 * table starting at $AB.  It contained 13 bytes that are not valid 5-and-3
 * disk bytes (B2 B3 B4 B9 BC CB CD CE CF D3 D9 DC E5) and was missing 13
 * that are (EA EB ED EE EF F5 F6 F7 FA FB FD FE FF).  Because
 * decode_5and3_data bails when `v == 0 && nib != 0xAB`, any genuine sector
 * containing $EA or $FF was rejected outright.
 *
 * It is now the exact inverse of the canonical 32-entry 5-and-3 WRITE table,
 * which apps/diskiigs/tests/test_5and3_roundtrip.py has always carried and
 * which that test now checks this table against. */
static const uint8_t denib53_table[256] = {
    [0xAB] = 0x00, [0xAD] = 0x01, [0xAE] = 0x02, [0xAF] = 0x03,
    [0xB5] = 0x04, [0xB6] = 0x05, [0xB7] = 0x06, [0xBA] = 0x07,
    [0xBB] = 0x08, [0xBD] = 0x09, [0xBE] = 0x0A, [0xBF] = 0x0B,
    [0xD6] = 0x0C, [0xD7] = 0x0D, [0xDA] = 0x0E, [0xDB] = 0x0F,
    [0xDD] = 0x10, [0xDE] = 0x11, [0xDF] = 0x12, [0xEA] = 0x13,
    [0xEB] = 0x14, [0xED] = 0x15, [0xEE] = 0x16, [0xEF] = 0x17,
    [0xF5] = 0x18, [0xF6] = 0x19, [0xF7] = 0x1A, [0xFA] = 0x1B,
    [0xFB] = 0x1C, [0xFD] = 0x1D, [0xFE] = 0x1E, [0xFF] = 0x1F
};

static bool decode_6and2_data(const uint8_t *nibs, size_t count, uint8_t *out,
                              bool *out_checksum_ok) {
    if (!nibs || !out || count < 343) return false;
    uint8_t vals[342];
    /* 6-and-2 data is a RUNNING XOR CHAIN: each stored nibble is the XOR of the
     * value it encodes with the PREVIOUS decoded value, so the decoder has to
     * accumulate. Storing the raw denibbled value here (as this did) returned an
     * average of 245 of 256 bytes wrong per sector -- while still reporting
     * checksum_ok, because the XOR of all raw values coincidentally equals the
     * final accumulator, so the checksum test passed on garbage data.
     * Verified against the known DOS 3.3 boot sector constant. */
    uint8_t acc = 0;
    for (size_t i = 0; i < 342; i++) {
        uint8_t v = denib_table[nibs[i]];
        if (v == 0 && nibs[i] != 0x96) return false;
        acc ^= v;
        vals[i] = acc;
    }
    uint8_t chk = denib_table[nibs[342]];
    if (chk == 0 && nibs[342] != 0x96) return false;

    if (out_checksum_ok) *out_checksum_ok = (acc == chk);

    memset(out, 0, 256);
    for (int i = 0; i < 86; i++) {
        uint8_t low = vals[i];
        for (int j = 0; j < 3; j++) {
            int idx = i + (j * 86);
            if (idx >= 256) continue;
            uint8_t hi = vals[86 + idx];
            /* The two low bits are stored REVERSED within each pair. Without the
             * swap every byte lands off by one in bits 0-1. */
            uint8_t two = (uint8_t)((low >> (j * 2)) & 0x03);
            two = (uint8_t)(((two & 1) << 1) | ((two >> 1) & 1));
            out[idx] = (uint8_t)((hi << 2) | two);
        }
    }
    return true;
}

static bool decode_5and3_data(const uint8_t *nibs, size_t count, uint8_t *out,
                              bool *out_checksum_ok) {
    if (!nibs || !out || count < 411) return false;
    uint8_t vals[410];
    /* Same running-XOR chain as 6-and-2 (see decode_6and2_data): the stored nibble
     * is XORed against the previous decoded value, so the decoder must accumulate.
     *
     * UNVERIFIED AGAINST REAL DATA. The reference corpus contains no DOS 3.2 disk,
     * so unlike the 6-and-2 fix -- which was checked against the known DOS 3.3 boot
     * sector constant -- this correction rests on the format's structure alone. The
     * low-bit arrangement below is likewise untested and has been left as it was:
     * 6-and-2 needed its two low bits swapped, and whether 5-and-3 does too cannot
     * be established without a disk to check. Do not treat this path as measured. */
    uint8_t acc = 0;
    for (size_t i = 0; i < 410; i++) {
        uint8_t v = denib53_table[nibs[i]];
        if (v == 0 && nibs[i] != 0xAB) return false;
        acc ^= v;
        vals[i] = acc;
    }
    uint8_t chk = denib53_table[nibs[410]];
    if (chk == 0 && nibs[410] != 0xAB) return false;

    if (out_checksum_ok) *out_checksum_ok = (acc == chk);

    memset(out, 0, 256);
    for (int i = 0; i < 256; i++) {
        int bit_index = i * 3;
        int low = 0;
        for (int b = 0; b < 3; b++) {
            int idx = bit_index + b;
            int group = idx / 5;
            int shift = 4 - (idx % 5);
            int bit = (vals[group] >> shift) & 1;
            low = (low << 1) | bit;
        }
        uint8_t hi = vals[154 + i];
        out[i] = (uint8_t)((hi << 3) | (low & 0x07));
    }
    return true;
}

static int score_nibble_stream(const uint8_t *data, size_t size) {
    if (!data || size < 4) return 0;
    int score = 0;
    for (size_t i = 0; i + 2 < size; i++) {
        if (data[i] == 0xD5 && data[i + 1] == 0xAA) {
            score += 50;
            if (data[i + 2] == 0x96 || data[i + 2] == 0xB5 || data[i + 2] == 0xAD) {
                score += 50;
            }
        }
        if (data[i] & 0x80) score += 1;
    }
    return score;
}

static size_t bitstream_to_bytes(const uint8_t *bits, size_t bit_count,
                                 size_t bit_offset, uint8_t *out, size_t out_cap) {
    size_t out_count = 0;
    size_t pos = bit_offset;
    while (pos + 8 <= bit_count && out_count < out_cap) {
        uint8_t v = 0;
        for (int i = 0; i < 8; i++) {
            size_t bit = pos + (size_t)i;
            uint8_t b = bits[bit >> 3];
            int shift = 7 - (int)(bit & 7);
            v = (uint8_t)((v << 1) | ((b >> shift) & 1));
        }
        out[out_count++] = v;
        pos += 8;
    }
    return out_count;
}

static uint8_t *bitstream_align_to_nibbles(const uint8_t *bits, size_t bit_count,
                                           size_t *out_size, int *out_offset, int *out_score) {
    if (!bits || bit_count < 8) return NULL;
    size_t max_bytes = bit_count / 8;
    if (max_bytes == 0) return NULL;

    uint8_t *best = NULL;
    size_t best_size = 0;
    int best_score = -1;
    int best_offset = 0;

    uint8_t *tmp = malloc(max_bytes);
    if (!tmp) return NULL;

    for (int offset = 0; offset < 8; offset++) {
        size_t count = bitstream_to_bytes(bits, bit_count, (size_t)offset, tmp, max_bytes);
        if (count == 0) continue;
        int score = score_nibble_stream(tmp, count);
        if (score > best_score) {
            uint8_t *copy = malloc(count);
            if (!copy) continue;
            memcpy(copy, tmp, count);
            free(best);
            best = copy;
            best_size = count;
            best_score = score;
            best_offset = offset;
        }
    }

    free(tmp);
    if (out_size) *out_size = best_size;
    if (out_offset) *out_offset = best_offset;
    if (out_score) *out_score = best_score;
    return best;
}

static int decode_track_6and2(const uint8_t *nib, size_t nib_size,
                              uint8_t sectors[16][256], bool present[16],
                              int *out_checksum_ok) {
    if (!nib || nib_size < 256) return 0;
    uint8_t *buf = NULL;
    size_t wrap = nib_size < 512 ? nib_size : 512;
    size_t scan_size = nib_size + wrap;
    buf = malloc(scan_size);
    if (!buf) return 0;
    memcpy(buf, nib, nib_size);
    memcpy(buf + nib_size, nib, wrap);

    int recovered = 0;
    int checksum_ok_count = 0;
    for (size_t i = 0; i + 12 < nib_size; i++) {
        if (buf[i] != 0xD5 || buf[i + 1] != 0xAA || buf[i + 2] != 0x96) continue;
        uint8_t track = decode_4and4(buf[i + 5], buf[i + 6]);
        uint8_t sector = decode_4and4(buf[i + 7], buf[i + 8]);
        (void)track;
        if (sector >= 16) continue;

        size_t search_start = i + 11;
        size_t search_end = i + 400;
        if (search_end > scan_size) search_end = scan_size;
        for (size_t j = search_start; j + 3 + 343 < search_end; j++) {
            if (buf[j] != 0xD5 || buf[j + 1] != 0xAA || buf[j + 2] != 0xAD) continue;
            bool checksum_ok = false;
            uint8_t decoded[256];
            if (!decode_6and2_data(buf + j + 3, 343, decoded, &checksum_ok)) {
                continue;
            }
            if (!present[sector] || checksum_ok) {
                memcpy(sectors[sector], decoded, 256);
                if (!present[sector]) recovered++;
                present[sector] = true;
                if (checksum_ok) checksum_ok_count++;
            }
            break;
        }
    }

    free(buf);
    if (out_checksum_ok) *out_checksum_ok = checksum_ok_count;
    return recovered;
}

static int decode_track_5and3(const uint8_t *nib, size_t nib_size,
                              uint8_t sectors[13][256], bool present[13],
                              int *out_checksum_ok) {
    if (!nib || nib_size < 256) return 0;
    uint8_t *buf = NULL;
    size_t wrap = nib_size < 512 ? nib_size : 512;
    size_t scan_size = nib_size + wrap;
    buf = malloc(scan_size);
    if (!buf) return 0;
    memcpy(buf, nib, nib_size);
    memcpy(buf + nib_size, nib, wrap);

    int recovered = 0;
    int checksum_ok_count = 0;
    for (size_t i = 0; i + 12 < nib_size; i++) {
        if (buf[i] != 0xD5 || buf[i + 1] != 0xAA || buf[i + 2] != 0xB5) continue;
        uint8_t track = decode_4and4(buf[i + 5], buf[i + 6]);
        uint8_t sector = decode_4and4(buf[i + 7], buf[i + 8]);
        (void)track;
        if (sector >= 13) continue;

        size_t search_start = i + 11;
        size_t search_end = i + 500;
        if (search_end > scan_size) search_end = scan_size;
        for (size_t j = search_start; j + 3 + 411 < search_end; j++) {
            if (buf[j] != 0xD5 || buf[j + 1] != 0xAA || buf[j + 2] != 0xAD) continue;
            bool checksum_ok = false;
            uint8_t decoded[256];
            if (!decode_5and3_data(buf + j + 3, 411, decoded, &checksum_ok)) {
                continue;
            }
            if (!present[sector] || checksum_ok) {
                memcpy(sectors[sector], decoded, 256);
                if (!present[sector]) recovered++;
                present[sector] = true;
                if (checksum_ok) checksum_ok_count++;
            }
            break;
        }
    }

    free(buf);
    if (out_checksum_ok) *out_checksum_ok = checksum_ok_count;
    return recovered;
}

struct track_stats {
    int addr_fields;
    int data_fields;
    int unique_sectors;
    int duplicate_sectors;
    int invalid_sectors;
    int missing_sectors;
    int checksum_ok;
    int checksum_bad;
    int epilog_bad;
};

static void init_track_stats(struct track_stats *stats) {
    if (!stats) return;
    memset(stats, 0, sizeof(*stats));
}

static int count_seen(const bool *seen, int count) {
    int total = 0;
    for (int i = 0; i < count; i++) {
        if (seen[i]) total++;
    }
    return total;
}

static void analyze_track_6and2(const uint8_t *nib, size_t nib_size, struct track_stats *out) {
    if (!out) return;
    init_track_stats(out);
    if (!nib || nib_size < 64) {
        out->missing_sectors = DOS33_SECTORS;
        return;
    }

    bool seen[16] = {0};
    size_t wrap = nib_size < 512 ? nib_size : 512;
    size_t scan_size = nib_size + wrap;
    uint8_t *buf = malloc(scan_size);
    if (!buf) {
        out->missing_sectors = DOS33_SECTORS;
        return;
    }
    memcpy(buf, nib, nib_size);
    memcpy(buf + nib_size, nib, wrap);

    for (size_t i = 0; i + 13 < nib_size; i++) {
        if (buf[i] != 0xD5 || buf[i + 1] != 0xAA || buf[i + 2] != 0x96) continue;
        out->addr_fields++;
        uint8_t sector = decode_4and4(buf[i + 7], buf[i + 8]);
        if (sector >= 16) {
            out->invalid_sectors++;
        } else {
            if (seen[sector]) out->duplicate_sectors++;
            seen[sector] = true;
        }
        if (buf[i + 11] != 0xDE || buf[i + 12] != 0xAA || buf[i + 13] != 0xEB) {
            out->epilog_bad++;
        }

        size_t search_start = i + 11;
        size_t search_end = i + 500;
        if (search_end > scan_size) search_end = scan_size;
        for (size_t j = search_start; j + 3 + 343 < search_end; j++) {
            if (buf[j] != 0xD5 || buf[j + 1] != 0xAA || buf[j + 2] != 0xAD) continue;
            out->data_fields++;
            bool checksum_ok = false;
            uint8_t decoded[256];
            if (decode_6and2_data(buf + j + 3, 343, decoded, &checksum_ok)) {
                if (checksum_ok) out->checksum_ok++;
                else out->checksum_bad++;
            } else {
                out->checksum_bad++;
            }
            break;
        }
    }

    out->unique_sectors = count_seen(seen, 16);
    out->missing_sectors = (out->unique_sectors <= 16) ? (16 - out->unique_sectors) : 0;
    free(buf);
}

static void analyze_track_5and3(const uint8_t *nib, size_t nib_size, struct track_stats *out) {
    if (!out) return;
    init_track_stats(out);
    if (!nib || nib_size < 64) {
        out->missing_sectors = DOS32_SECTORS;
        return;
    }

    bool seen[13] = {0};
    size_t wrap = nib_size < 512 ? nib_size : 512;
    size_t scan_size = nib_size + wrap;
    uint8_t *buf = malloc(scan_size);
    if (!buf) {
        out->missing_sectors = DOS32_SECTORS;
        return;
    }
    memcpy(buf, nib, nib_size);
    memcpy(buf + nib_size, nib, wrap);

    for (size_t i = 0; i + 13 < nib_size; i++) {
        if (buf[i] != 0xD5 || buf[i + 1] != 0xAA || buf[i + 2] != 0xB5) continue;
        out->addr_fields++;
        uint8_t sector = decode_4and4(buf[i + 7], buf[i + 8]);
        if (sector >= 13) {
            out->invalid_sectors++;
        } else {
            if (seen[sector]) out->duplicate_sectors++;
            seen[sector] = true;
        }
        if (buf[i + 11] != 0xDE || buf[i + 12] != 0xAA || buf[i + 13] != 0xEB) {
            out->epilog_bad++;
        }

        size_t search_start = i + 11;
        size_t search_end = i + 600;
        if (search_end > scan_size) search_end = scan_size;
        for (size_t j = search_start; j + 3 + 411 < search_end; j++) {
            if (buf[j] != 0xD5 || buf[j + 1] != 0xAA || buf[j + 2] != 0xAD) continue;
            out->data_fields++;
            bool checksum_ok = false;
            uint8_t decoded[256];
            if (decode_5and3_data(buf + j + 3, 411, decoded, &checksum_ok)) {
                if (checksum_ok) out->checksum_ok++;
                else out->checksum_bad++;
            } else {
                out->checksum_bad++;
            }
            break;
        }
    }

    out->unique_sectors = count_seen(seen, 13);
    out->missing_sectors = (out->unique_sectors <= 13) ? (13 - out->unique_sectors) : 0;
    free(buf);
}

static void scan_track_6and2_sectors(const uint8_t *nib, size_t nib_size, uint8_t status[16]) {
    if (!status) return;
    memset(status, 0, 16);
    if (!nib || nib_size < 64) return;

    size_t wrap = nib_size < 512 ? nib_size : 512;
    size_t scan_size = nib_size + wrap;
    uint8_t *buf = malloc(scan_size);
    if (!buf) return;
    memcpy(buf, nib, nib_size);
    memcpy(buf + nib_size, nib, wrap);

    for (size_t i = 0; i + 13 < nib_size; i++) {
        if (buf[i] != 0xD5 || buf[i + 1] != 0xAA || buf[i + 2] != 0x96) continue;
        uint8_t sector = decode_4and4(buf[i + 7], buf[i + 8]);
        if (sector >= 16) continue;
        status[sector] |= 0x01;

        size_t search_start = i + 11;
        size_t search_end = i + 500;
        if (search_end > scan_size) search_end = scan_size;
        for (size_t j = search_start; j + 3 + 343 < search_end; j++) {
            if (buf[j] != 0xD5 || buf[j + 1] != 0xAA || buf[j + 2] != 0xAD) continue;
            bool checksum_ok = false;
            uint8_t decoded[256];
            if (decode_6and2_data(buf + j + 3, 343, decoded, &checksum_ok)) {
                if (checksum_ok) status[sector] |= 0x02;
                else status[sector] |= 0x04;
            } else {
                status[sector] |= 0x04;
            }
            break;
        }
    }

    free(buf);
}

static void scan_track_5and3_sectors(const uint8_t *nib, size_t nib_size, uint8_t status[13]) {
    if (!status) return;
    memset(status, 0, 13);
    if (!nib || nib_size < 64) return;

    size_t wrap = nib_size < 512 ? nib_size : 512;
    size_t scan_size = nib_size + wrap;
    uint8_t *buf = malloc(scan_size);
    if (!buf) return;
    memcpy(buf, nib, nib_size);
    memcpy(buf + nib_size, nib, wrap);

    for (size_t i = 0; i + 13 < nib_size; i++) {
        if (buf[i] != 0xD5 || buf[i + 1] != 0xAA || buf[i + 2] != 0xB5) continue;
        uint8_t sector = decode_4and4(buf[i + 7], buf[i + 8]);
        if (sector >= 13) continue;
        status[sector] |= 0x01;

        size_t search_start = i + 11;
        size_t search_end = i + 600;
        if (search_end > scan_size) search_end = scan_size;
        for (size_t j = search_start; j + 3 + 411 < search_end; j++) {
            if (buf[j] != 0xD5 || buf[j + 1] != 0xAA || buf[j + 2] != 0xAD) continue;
            bool checksum_ok = false;
            uint8_t decoded[256];
            if (decode_5and3_data(buf + j + 3, 411, decoded, &checksum_ok)) {
                if (checksum_ok) status[sector] |= 0x02;
                else status[sector] |= 0x04;
            } else {
                status[sector] |= 0x04;
            }
            break;
        }
    }

    free(buf);
}

static bool stats_better(const struct track_stats *cand, bool has_best,
                         const struct track_stats *best) {
    if (!cand) return false;
    if (!has_best) return true;
    if (cand->unique_sectors != best->unique_sectors) {
        return cand->unique_sectors > best->unique_sectors;
    }
    if (cand->checksum_ok != best->checksum_ok) {
        return cand->checksum_ok > best->checksum_ok;
    }
    if (cand->checksum_bad != best->checksum_bad) {
        return cand->checksum_bad < best->checksum_bad;
    }
    if (cand->addr_fields != best->addr_fields) {
        return cand->addr_fields > best->addr_fields;
    }
    return false;
}

static bool stats_has_anomaly(const struct track_stats *stats, int expected) {
    if (!stats) return false;
    if (stats->missing_sectors > 0) return true;
    if (stats->duplicate_sectors > 0) return true;
    if (stats->invalid_sectors > 0) return true;
    if (stats->checksum_bad > 0) return true;
    if (stats->epilog_bad > 0) return true;
    if (stats->unique_sectors < expected) return true;
    return false;
}

static int cmp_size_t(const void *a, const void *b) {
    const size_t va = *(const size_t *)a;
    const size_t vb = *(const size_t *)b;
    return (va > vb) - (va < vb);
}

static void write_scan_csv_header(FILE *csv, bool include_bits) {
    if (!csv) return;
    if (include_bits) {
        fprintf(csv, "track,addr_fields,data_fields,unique_sectors,missing_sectors,duplicate_sectors,");
        fprintf(csv, "checksum_ok,checksum_bad,epilog_bad,invalid_sectors,bits,length,interleave\n");
    } else {
        fprintf(csv, "track,addr_fields,data_fields,unique_sectors,missing_sectors,duplicate_sectors,");
        fprintf(csv, "checksum_ok,checksum_bad,epilog_bad,invalid_sectors,interleave\n");
    }
}

static void write_scan_csv_row(FILE *csv, int track, const struct track_stats *stats,
                               size_t bits, const char *length_note, const char *interleave) {
    if (!csv || !stats) return;
    if (bits > 0 || length_note) {
        fprintf(csv, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%zu,%s,%s\n",
                track,
                stats->addr_fields,
                stats->data_fields,
                stats->unique_sectors,
                stats->missing_sectors,
                stats->duplicate_sectors,
                stats->checksum_ok,
                stats->checksum_bad,
                stats->epilog_bad,
                stats->invalid_sectors,
                bits,
                length_note ? length_note : "",
                interleave ? interleave : "");
    } else {
        fprintf(csv, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%s\n",
                track,
                stats->addr_fields,
                stats->data_fields,
                stats->unique_sectors,
                stats->missing_sectors,
                stats->duplicate_sectors,
                stats->checksum_ok,
                stats->checksum_bad,
                stats->epilog_bad,
                stats->invalid_sectors,
                interleave ? interleave : "");
    }
}

static void write_sector_csv_header(FILE *csv) {
    if (!csv) return;
    fprintf(csv, "track,sector,present,checksum_ok,checksum_bad\n");
}

static void write_sector_csv_row(FILE *csv, int track, int sector, uint8_t status) {
    if (!csv) return;
    fprintf(csv, "%d,%d,%d,%d,%d\n",
            track,
            sector,
            (status & 0x01) ? 1 : 0,
            (status & 0x02) ? 1 : 0,
            (status & 0x04) ? 1 : 0);
}


struct woz2_track_entry {
    uint16_t start_block;
    uint16_t block_count;
    uint32_t bit_count;
};

static bool woz2_parse_table(const uint8_t *trks, size_t trks_size,
                             struct woz2_track_entry *out, size_t out_count) {
    size_t table_bytes = 160 * 8;
    if (!trks || trks_size < table_bytes || !out || out_count < 160) return false;
    for (size_t i = 0; i < 160; i++) {
        const uint8_t *p = trks + i * 8;
        out[i].start_block = read_u16_le(p);
        out[i].block_count = read_u16_le(p + 2);
        out[i].bit_count = read_u32_le(p + 4);
    }
    return true;
}

static void join_path(const char *base, const char *name, char *out, size_t out_size) {
    if (!out || out_size == 0) return;
    out[0] = '\0';
    if (!base || !*base) {
        snprintf(out, out_size, "%s", name ? name : "");
        return;
    }
    if (!name || !*name) {
        snprintf(out, out_size, "%s", base);
        return;
    }
#ifdef _WIN32
    snprintf(out, out_size, "%s\\%s", base, name);
#else
    snprintf(out, out_size, "%s/%s", base, name);
#endif
}

static int make_parent_dirs(disk_image_t *disk, const char *path) {
    if (!disk || !path) return -1;
    const char *end = path + strlen(path);
    while (end > path && (end[-1] == '/' || end[-1] == '\\')) end--;
    const char *last = end;
    while (last > path && last[-1] != '/' && last[-1] != '\\') last--;
    if (last <= path) return 0;

    size_t len = (size_t)(last - path);
    /* DSK-17: the parent of `OMF/OK.MIN` is `OMF`, not `OMF/` -- libdisk read
     * the empty text after that slash as a name and refused it. */
    while (len > 0 && (path[len - 1] == '/' || path[len - 1] == '\\')) len--;
    if (len >= PATH_BUF_SIZE) return -1;
    char parent[PATH_BUF_SIZE];
    memcpy(parent, path, len);
    parent[len] = '\0';
    if (parent[0] == '\0') return 0;

    if (libdisk_make_dir(disk, parent) < 0) return -1;
    return 0;
}

static void sanitize_filename(const char *name, char *out, size_t out_size) { diskutil_sanitize_filename(name, out, out_size); }

static const uint8_t *dos33_sector_ptr_layout(const uint8_t *disk, size_t disk_size,
                                              int track, int sector, dos33_layout_t layout);

static bool dos33_detect_layout(const uint8_t *data, size_t size, dos33_layout_t *out_layout);

static char *trim_ws(char *s) { return diskutil_trim_ws(s); }
static void upper_ascii(char *s) { diskutil_upper_ascii(s); }

static int dos33_extract_to_prodos_data(const uint8_t *disk_data, size_t disk_size,
                                        const char *output_path,
                                        const char *volume, const char *map_path);
static uint8_t dos33_type_to_prodos(char type_char);
static int dos33_list_catalog(const uint8_t *disk, size_t disk_size, dos33_layout_t layout,
                              dos33_entry_cb cb, void *ctx);
static int dos33_extract_file(const uint8_t *disk, size_t disk_size,
                              dos33_layout_t layout,
                              const struct dos33_entry *ent,
                              uint8_t **out_data, size_t *out_size,
                              uint16_t *out_load_addr);
static int dos33_list_raw(const uint8_t *data, size_t size, dos33_layout_t layout,
                          const char *name, bool long_format);
static int dos33_extract_raw(const uint8_t *data, size_t size, dos33_layout_t layout,
                             const char *name, const char *output);
static int dos33_extract_all_raw(const uint8_t *data, size_t size, dos33_layout_t layout,
                                 const char *out_dir, bool write_meta);

static bool is_dos32_image(const uint8_t *data, size_t size);
static int dos32_list_catalog(const uint8_t *disk, size_t disk_size, dos33_entry_cb cb, void *ctx);
static int dos32_extract_file(const uint8_t *disk, size_t disk_size,
                              const struct dos33_entry *ent,
                              uint8_t **out_data, size_t *out_size,
                              uint16_t *out_load_addr);
static int dos32_list_raw(const uint8_t *data, size_t size,
                          const char *name, bool long_format);
static int dos32_extract_raw(const uint8_t *data, size_t size,
                             const char *name, const char *output);
static int dos32_extract_all_raw(const uint8_t *data, size_t size,
                                 const char *out_dir, bool write_meta);
static int dos32_extract_to_prodos_data(const uint8_t *disk_data, size_t disk_size,
                                        const char *output_path,
                                        const char *volume, const char *map_path);

/* Install the ProDOS boot block at block 0.
 *
 * A created volume was otherwise complete -- formatted, catalogued, `add`
 * placing files correctly -- but block 0 was left ZERO, and block 0 is what the
 * firmware loads and executes. Measured before this existed: a volume carrying
 * PRODOS as a $FF file still reached the IIgs ROM's "Check startup device!",
 * because there was nothing to run. Nothing in the library could fill it. */
static int install_bootblock(disk_image_t *disk) {
    uint8_t blk[PRODOS_BLOCK_SIZE];
    memset(blk, 0, sizeof blk);
    if (PRODOS_BOOTBLOCK_LEN > sizeof blk) return -1;
    memcpy(blk, PRODOS_BOOTBLOCK, PRODOS_BOOTBLOCK_LEN);
    return libdisk_write_block(disk, 0, blk);
}

/* Shared by create and format: strips --bootable out of argv so the positional
 * arguments keep working wherever the flag is placed. */
static bool take_bootable_flag(int *argc, char *argv[]) {
    bool want = false;
    int w = 1;
    for (int r = 1; r < *argc; r++) {
        if (strcmp(argv[r], "--bootable") == 0) { want = true; continue; }
        argv[w++] = argv[r];
    }
    *argc = w;
    return want;
}


/* Opus 5.6 audit (v3.0.1): 'create d.po 800K' used atoi() and made 800
 * blocks.  A plain integer is still a block count; a K or M suffix (case
 * insensitive, optional trailing B) is a size in units of 1024 / 1048576
 * bytes, converted to 512-byte blocks and rounded up. */
static bool parse_block_count(const char *s, uint32_t *out) {
    if (!s || !*s) return false;
    char *end = NULL;
    errno = 0;
    unsigned long v = strtoul(s, &end, 10);
    if (end == s || errno == ERANGE) return false;
    unsigned long mult = 0;
    if (*end == '\0') {
        mult = 0;
    } else {
        char u = (char)toupper((unsigned char)end[0]);
        if (u == 'K') mult = 1024;
        else if (u == 'M') mult = 1024UL * 1024UL;
        else return false;
        end++;
        if (*end == 'B' || *end == 'b') end++;
        if (*end != '\0') return false;
    }
    if (mult) {
        if (v > 0xFFFFFFFFUL / mult) return false;
        unsigned long bytes = v * mult;
        v = (bytes + 511) / 512;
        /* Opus 5.6 audit (v3.0.2): ProDOS 32M volume convention is 65,535 blocks. */
        if (mult == 1024UL * 1024UL && v == 65536UL) {
            v = 65535UL;
        }
    }
    if (v > 0xFFFFFFFFUL) return false;
    *out = (uint32_t)v;
    return true;
}

static int cmd_create(int argc, char *argv[]) {
    bool bootable = take_bootable_flag(&argc, argv);
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    uint32_t blocks = 1600;
    const char *volume = "ROSETTA";
    if (argc > 3 && !parse_block_count(argv[3], &blocks)) {
        fprintf(stderr, "Invalid size '%s' (blocks, or a size such as 800K or 32M)\n", argv[3]);
        return 1;
    }
    if (argc > 4) volume = argv[4];
    if (!libdisk_name_is_valid(volume)) {
        fprintf(stderr, "Invalid ProDOS volume name '%s' "
                "(1-15 chars: ASCII letter, then letters, digits, or '.')\n", volume);
        return 1;
    }

    disk_image_t *disk = libdisk_create(blocks, volume);
    if (!disk) {
        fprintf(stderr, "Failed to create disk\n");
        return 1;
    }

    if (bootable && install_bootblock(disk) < 0) {
        fprintf(stderr, "Failed to install boot block\n");
        libdisk_free(disk);
        return 1;
    }

    if (save_disk(disk, path) < 0) {
        fprintf(stderr, "Failed to save disk\n");
        libdisk_free(disk);
        return 1;
    }

    printf("Created %s (%d blocks)%s\n", path, blocks,
           bootable ? " [bootable: ProDOS boot block installed]" : "");
    libdisk_free(disk);
    return 0;
}

static int cmd_format(int argc, char *argv[]) {
    bool bootable = take_bootable_flag(&argc, argv);
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    uint32_t blocks = 1600;
    const char *volume = "ROSETTA";
    if (argc > 3 && !parse_block_count(argv[3], &blocks)) {
        fprintf(stderr, "Invalid size '%s' (blocks, or a size such as 800K or 32M)\n", argv[3]);
        return 1;
    }
    if (argc > 4) volume = argv[4];
    if (!libdisk_name_is_valid(volume)) {
        fprintf(stderr, "Invalid ProDOS volume name '%s' "
                "(1-15 chars: ASCII letter, then letters, digits, or '.')\n", volume);
        return 1;
    }

    disk_image_t *disk = libdisk_create(blocks, volume);
    if (!disk) {
        fprintf(stderr, "Failed to format disk\n");
        return 1;
    }

    if (bootable && install_bootblock(disk) < 0) {
        fprintf(stderr, "Failed to install boot block\n");
        libdisk_free(disk);
        return 1;
    }

    if (save_disk(disk, path) < 0) {
        fprintf(stderr, "Failed to save disk\n");
        libdisk_free(disk);
        return 1;
    }

    printf("Formatted %s (%d blocks)%s\n", path, blocks,
           bootable ? " [bootable: ProDOS boot block installed]" : "");
    libdisk_free(disk);
    return 0;
}

/* case-insensitive suffix test (no strcasecmp dependency) */
static int suffix_ci(const char *s, const char *suf) {
    size_t ls = strlen(s), lf = strlen(suf);
    if (ls < lf) return 0;
    const char *p = s + (ls - lf);
    for (size_t i = 0; i < lf; i++) {
        char a = p[i], b = suf[i];
        if (a >= 'A' && a <= 'Z') a += 32;
        if (b >= 'A' && b <= 'Z') b += 32;
        if (a != b) return 0;
    }
    return 1;
}

/* Infer a ProDOS file type when the user didn't specify one, so a GS/OS binary
 * lands as a loadable type instead of generic BIN ($06) — closes the footgun
 * where `make`/`add` of an .s16 produced an unbootable $06 file. Extension is
 * authoritative; a content OMF v2.1 header is the fallback. The OMF offsets
 * mirror liblink/include/omf_format.h (VERSION@0x0F, DISPNAME@0x28 == 44). */
static uint8_t infer_prodos_type(const char *path, const uint8_t *data, size_t size) {
    if (suffix_ci(path, ".s16")) return 0xB3;  /* S16: GS/OS application  */
    if (suffix_ci(path, ".omf")) return 0xB1;  /* OBJ: relinkable object  */
    if (suffix_ci(path, ".sys")) return 0xFF;  /* SYS                     */
    if (data && size >= 0x2C) {
        uint8_t version = data[0x0F];
        uint16_t dispname = (uint16_t)(data[0x28] | (data[0x29] << 8));
        if ((version == 1 || version == 2) && dispname == 44) return 0xB3;  /* looks like OMF */
    }
    return 0x06;  /* BIN fallback (unchanged default) */
}

static int cmd_make(int argc, char *argv[]) {
    if (argc < 4) {
        printf("Usage: diskiigs make <output.2mg> <file1> [file2 ...]\n");
        return 1;
    }

    const char *disk_path = argv[2];
    disk_image_t *disk = libdisk_create(1600, "ROSETTA"); /* 800K default */
    if (!disk) {
        fprintf(stderr, "Failed to create disk\n");
        return 1;
    }

    int make_failed = 0;
    for (int i = 3; i < argc; i++) {
        const char *file_path = argv[i];

        uint8_t *data = NULL;
        size_t size = 0;
        if (read_file(file_path, &data, &size) < 0) {
            /* Opus 5.6 audit (v3.0.1): a missing input was skipped and make
             * still wrote the disk and exited 0. */
            fprintf(stderr, "Cannot open %s\n", file_path);
            make_failed = 1;
            continue;
        }

        const char *name = basename_from_path(file_path);
        uint8_t ftype = infer_prodos_type(file_path, data, size);
        if (libdisk_add_file(disk, name, data, size, ftype, 0x0000) < 0) {
            fprintf(stderr, "Failed to add %s to disk\n", name);
            make_failed = 1;
        } else {
            printf("Added %s (type $%02X)\n", name, ftype);
        }
        free(data);
    }

    if (save_disk(disk, disk_path) < 0) {
        fprintf(stderr, "Failed to save disk\n");
        libdisk_free(disk);
        return 1;
    }
    libdisk_free(disk);
    return make_failed ? 1 : 0;
}

static int cmd_convert(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *input = argv[2];
    const char *output = argv[3];
    const char *map_path = NULL;
    const char *volume = NULL;

    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--map") == 0 && i + 1 < argc) {
            map_path = argv[++i];
            continue;
        }
        if (strcmp(argv[i], "--volume") == 0 && i + 1 < argc) {
            volume = argv[++i];
            continue;
        }
        fprintf(stderr, "Unknown argument: %s\n", argv[i]);
        return 1;
    }

    disk_image_t *disk = libdisk_load(input);
    if (disk && libdisk_is_prodos(disk)) {
        if (save_disk(disk, output) < 0) {
            fprintf(stderr, "Failed to save disk\n");
            libdisk_free(disk);
            return 1;
        }
        libdisk_free(disk);
        return 0;
    }
    /* Opus 5.6 audit (v3.0.1): libdisk_load() also accepts a DOS 3.3 sector
     * image (it only reorders sectors), so plain 'convert' copied the raw DOS
     * bytes into the .po and exited 0.  A loaded image that is not a ProDOS
     * volume falls through to the DOS 3.3 / 3.2 converters below. */
    if (disk) libdisk_free(disk);

    disk_payload_t payload = {0};
    if (!load_disk_payload(input, &payload)) {
        fprintf(stderr, "Failed to read disk: %s\n", input);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format == 2) {
        fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
        free_disk_payload(&payload);
        return 1;
    }
    dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
    bool is33 = dos33_detect_layout(payload.payload, payload.payload_size, &layout);
    bool is32 = false;
    if (!is33) is32 = is_dos32_image(payload.payload, payload.payload_size);
    if (!is33 && !is32) {
        fprintf(stderr, "Unsupported disk format\n");
        free_disk_payload(&payload);
        return 1;
    }

    int res = 0;
    if (is33) {
        if (dos33_extract_to_prodos_data(payload.payload, payload.payload_size, output, volume, map_path) < 0) {
            fprintf(stderr, "DOS 3.3 convert failed\n");
            res = 1;
        }
    } else {
        if (dos32_extract_to_prodos_data(payload.payload, payload.payload_size, output, volume, map_path) < 0) {
            fprintf(stderr, "DOS 3.2 convert failed\n");
            res = 1;
        }
    }
    free_disk_payload(&payload);
    if (res != 0) return res;
    return 0;
}

static int cmd_info(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }

    const char *disk_path = argv[2];
    disk_payload_t payload = {0};
    bool have_payload = load_disk_payload(disk_path, &payload);
    img2_header_t img2_hdr = {0};
    bool img2_valid = false;
    if (have_payload && payload.is_img2) {
        img2_valid = img2_parse_header(payload.file_data, payload.file_size, &img2_hdr);
    }

    if (img2_valid && img2_hdr.format == 2) {
        printf("Disk: %s\n", disk_path);
        print_img2_header_info(payload.file_data, payload.file_size, &img2_hdr);
        size_t track_size = 0;
        size_t tracks = 0;
        if (nib_get_track_size(payload.payload_size, &track_size, &tracks)) {
            printf("NIB: yes\n");
            printf("Tracks: %zu\n", tracks);
            printf("Track size: %zu bytes\n", track_size);
            printf("Payload size: %zu bytes\n", payload.payload_size);
        } else {
            printf("NIB: unknown (payload size %zu)\n", payload.payload_size);
        }
        free_disk_payload(&payload);
        return 0;
    }

    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        if (have_payload) free_disk_payload(&payload);
        fprintf(stderr, "Failed to load disk: %s\n", disk_path);
        return 1;
    }

    printf("Disk: %s\n", disk_path);
    printf("Blocks: %u\n", libdisk_get_total_blocks(disk));
    printf("Bytes: %u\n", libdisk_get_total_blocks(disk) * 512u);
    printf("ProDOS: %s\n", libdisk_is_prodos(disk) ? "yes" : "no");
    if (libdisk_is_prodos(disk)) {
        const char *vol = libdisk_get_volume_name(disk);
        printf("Volume: %s\n", (vol && *vol) ? vol : "(none)");
        printf("Free blocks: %u\n", libdisk_get_free_blocks(disk));
    }

    libdisk_img2_info_t img2;
    if (libdisk_get_img2_info(disk, &img2) == 0) {
        printf("2IMG: yes\n");
        printf("2IMG Creator: %s\n", img2.creator[0] ? img2.creator : "????");
        printf("2IMG Header Len: %u\n", img2.header_len);
        printf("2IMG Format: %u (%s)\n", img2.format, img2_format_hint(img2.format));
        printf("2IMG Flags: 0x%04X\n", img2.flags);
        printf("2IMG Data Offset: %u\n", img2.data_offset);
        printf("2IMG Data Size: %u\n", img2.data_size);
        if (img2.header_crc != 0) {
            printf("2IMG Header CRC32: 0x%08X\n", img2.header_crc);
        }
        printf("2IMG Comment Len: %u\n", img2.comment_length);
        uint8_t *comment = NULL;
        size_t comment_len = 0;
        if (libdisk_get_img2_comment(disk, &comment, &comment_len) == 0 && comment_len > 0) {
            char preview[81];
            copy_ascii_trim(comment, comment_len, preview, sizeof(preview));
            printf("2IMG Comment: %s\n", preview[0] ? preview : "(binary)");
            free(comment);
        }
    }

    if (!libdisk_is_prodos(disk)) {
        const uint8_t *raw = NULL;
        size_t raw_size = 0;
        if (have_payload) {
            raw = payload.payload;
            raw_size = payload.payload_size;
        }
        if (raw && raw_size > 0) {
            dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
            bool dos33 = dos33_detect_layout(raw, raw_size, &layout);
            bool dos32 = false;
            printf("DOS33: %s\n", dos33 ? "yes" : "no");
            if (dos33) {
                const uint8_t *vtoc = dos33_sector_ptr_layout(raw, raw_size, 17, 0, layout);
                if (vtoc) {
                    printf("Catalog: T%u S%u\n", vtoc[1], vtoc[2]);
                    printf("DOS Version: %u\n", vtoc[3]);
                    printf("Max Track: %u\n", vtoc[4]);
                    printf("Max Sector: %u\n", vtoc[5]);
                    uint16_t free_sectors = (uint16_t)vtoc[0x30] | ((uint16_t)vtoc[0x31] << 8);
                    uint16_t free_calc = dos33_count_free_sectors(raw, raw_size, layout);
                    printf("Free Sectors: %u (calc %u)\n", free_sectors, free_calc);
                    printf("Layout: %s\n", layout == DOS33_LAYOUT_DOS_ORDER ? "dos-order" : "logical");
                }
            } else {
                dos32 = is_dos32_image(raw, raw_size);
                printf("DOS32: %s\n", dos32 ? "yes" : "no");
                if (dos32) {
                    const uint8_t *vtoc = dos32_sector_ptr(raw, raw_size, 17, 0);
                    if (vtoc) {
                        printf("Catalog: T%u S%u\n", vtoc[1], vtoc[2]);
                        printf("DOS Version: %u\n", vtoc[3]);
                        printf("Max Track: %u\n", vtoc[4]);
                        printf("Max Sector: %u\n", vtoc[5]);
                        uint16_t free_sectors = (uint16_t)vtoc[0x30] | ((uint16_t)vtoc[0x31] << 8);
                        uint16_t free_calc = dos32_count_free_sectors(raw, raw_size);
                        printf("Free Sectors: %u (calc %u)\n", free_sectors, free_calc);
                        printf("Layout: logical\n");
                    }
                }
            }
        }
    }

    if (libdisk_get_total_blocks(disk) > SIZE_140K) {
        bool has_partition_map = print_partition_map(disk);
        if (has_partition_map) {
            printf("Block device: yes (SmartPort/HDV partition map present)\n");
        } else {
            uint8_t block1[512];
            bool has_map_sig = (libdisk_read_block(disk, 1, block1) == 0) &&
                               (read_u16_be(block1 + 0) == 0x504D);
            if (has_map_sig) {
                printf("Block device: no (invalid Apple partition map)\n");
            } else {
                printf("Block device: possible (size > 140K, no Apple partition map detected)\n");
            }
        }
    }

    libdisk_free(disk);
    if (have_payload) free_disk_payload(&payload);
    return 0;
}

static int cmd_smartport_info(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }

    const char *disk_path = argv[2];
    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        fprintf(stderr, "Failed to load disk: %s\n", disk_path);
        return 1;
    }

    uint32_t blocks = libdisk_get_total_blocks(disk);
    printf("Disk: %s\n", disk_path);
    printf("Blocks: %u\n", blocks);
    printf("Bytes: %u\n", blocks * 512u);

    if (blocks <= SIZE_140K) {
        fprintf(stderr, "Not a SmartPort/block-device image (<= 140K)\n");
        libdisk_free(disk);
        return 1;
    }

    uint8_t block1[512];
    if (libdisk_read_block(disk, 1, block1) < 0) {
        fprintf(stderr, "Failed to read partition map block\n");
        libdisk_free(disk);
        return 1;
    }
    if (read_u16_be(block1 + 0) != 0x504D) {
        printf("Partition map: none\n");
        fprintf(stderr, "No Apple partition map detected\n");
        libdisk_free(disk);
        return 1;
    }
    uint32_t map_entries = read_u32_be(block1 + 4);
    if (map_entries == 0) {
        fprintf(stderr, "Partition map is empty\n");
        libdisk_free(disk);
        return 1;
    }
    if (map_entries > blocks - 1) {
        fprintf(stderr, "Partition map entry count out of range: %u > %u\n",
                map_entries, blocks - 1);
        libdisk_free(disk);
        return 1;
    }

    bool has_partition_map = print_partition_map(disk);
    if (!has_partition_map) {
        fprintf(stderr, "No Apple partition map detected\n");
        libdisk_free(disk);
        return 1;
    }

    printf("SmartPort: yes (partition map present)\n");
    libdisk_free(disk);
    return 0;
}

static int cmd_smartport_extract(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }

    const char *disk_path = argv[2];
    const char *out_dir = argv[3];
    bool extract_all = false;
    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--all") == 0) {
            extract_all = true;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            return 1;
        }
    }

    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        fprintf(stderr, "Failed to load disk: %s\n", disk_path);
        return 1;
    }

    uint32_t total_blocks = libdisk_get_total_blocks(disk);
    if (total_blocks <= SIZE_140K) {
        fprintf(stderr, "Not a SmartPort/block-device image (<= 140K)\n");
        libdisk_free(disk);
        return 1;
    }

    if (ensure_dir_recursive(out_dir) < 0) {
        fprintf(stderr, "Failed to create output directory: %s\n", out_dir);
        libdisk_free(disk);
        return 1;
    }

    uint8_t block1[512];
    if (libdisk_read_block(disk, 1, block1) < 0) {
        fprintf(stderr, "Failed to read partition map block\n");
        libdisk_free(disk);
        return 1;
    }
    if (read_u16_be(block1 + 0) != 0x504D) {
        printf("Partition map: none\n");
        fprintf(stderr, "No Apple partition map detected\n");
        libdisk_free(disk);
        return 1;
    }

    uint32_t map_entries = read_u32_be(block1 + 4);
    if (map_entries == 0) {
        fprintf(stderr, "Partition map is empty\n");
        libdisk_free(disk);
        return 1;
    }
    if (map_entries > total_blocks - 1) {
        fprintf(stderr, "Partition map entry count out of range: %u > %u\n",
                map_entries, total_blocks - 1);
        libdisk_free(disk);
        return 1;
    }

    uint32_t max_entries = map_entries;
    if (max_entries == 0) {
        fprintf(stderr, "Partition map entries out of range\n");
        libdisk_free(disk);
        return 1;
    }

    size_t extracted = 0;
    size_t skipped_type = 0;
    size_t skipped_invalid = 0;
    uint64_t *range_starts = (uint64_t *)calloc(max_entries, sizeof(*range_starts));
    uint64_t *range_ends = (uint64_t *)calloc(max_entries, sizeof(*range_ends));
    if (!range_starts || !range_ends) {
        fprintf(stderr, "Out of memory validating partition map\n");
        free(range_starts);
        free(range_ends);
        libdisk_free(disk);
        return 1;
    }

    /* Validate all map entries before writing any output artifacts. */
    for (uint32_t i = 0; i < max_entries; i++) {
        uint8_t pmap[512];
        if (libdisk_read_block(disk, 1 + i, pmap) < 0) {
            fprintf(stderr, "Failed to read partition map entry %u\n", i + 1);
            free(range_starts);
            free(range_ends);
            libdisk_free(disk);
            return 1;
        }
        if (read_u16_be(pmap + 0) != 0x504D) {
            fprintf(stderr, "Invalid partition map signature at entry %u\n", i + 1);
            free(range_starts);
            free(range_ends);
            libdisk_free(disk);
            return 1;
        }

        uint32_t pblock_start = read_u32_be(pmap + 8);
        uint32_t pblock_count = read_u32_be(pmap + 0x0C);
        uint32_t lblock_start = read_u32_be(pmap + 0x50);
        uint32_t lblock_count = read_u32_be(pmap + 0x54);
        char name[33];
        char type[33];
        char type_upper[33];
        copy_ascii_trim(pmap + 0x10, 32, name, sizeof(name));
        copy_ascii_trim(pmap + 0x30, 32, type, sizeof(type));
        snprintf(type_upper, sizeof(type_upper), "%s", type);
        upper_ascii(type_upper);

        bool is_prodos = strstr(type_upper, "PRODOS") != NULL;
        bool is_hfs = strstr(type_upper, "HFS") != NULL;
        bool should_extract = extract_all || is_prodos || is_hfs;
        if (!should_extract) {
            skipped_type++;
        }

        if (pblock_count == 0) {
            fprintf(stderr, "Invalid partition %u (%s): zero physical block count\n",
                    i + 1, type[0] ? type : "(unknown)");
            skipped_invalid++;
            free(range_starts);
            free(range_ends);
            libdisk_free(disk);
            return 1;
        }
        if (lblock_count == 0) {
            fprintf(stderr, "Invalid partition %u (%s): zero logical block count\n",
                    i + 1, type[0] ? type : "(unknown)");
            skipped_invalid++;
            free(range_starts);
            free(range_ends);
            libdisk_free(disk);
            return 1;
        }

        uint64_t pstart64 = pblock_start;
        uint64_t pend64 = pstart64 + (uint64_t)pblock_count;
        if (pblock_start >= total_blocks || pend64 > total_blocks) {
            fprintf(stderr, "Invalid partition %u (%s): block range %u+%u exceeds disk size\n",
                    i + 1, type[0] ? type : "(unknown)", pblock_start, pblock_count);
            skipped_invalid++;
            free(range_starts);
            free(range_ends);
            libdisk_free(disk);
            return 1;
        }
        uint64_t lend64 = (uint64_t)lblock_start + (uint64_t)lblock_count;
        /* Logical data offsets are partition-relative, not disk addresses. */
        if (lend64 > pblock_count) {
            fprintf(stderr,
                    "Invalid partition %u (%s): logical range %u+%u inconsistent with physical %u+%u\n",
                    i + 1, type[0] ? type : "(unknown)",
                    lblock_start, lblock_count, pblock_start, pblock_count);
            skipped_invalid++;
            free(range_starts);
            free(range_ends);
            libdisk_free(disk);
            return 1;
        }
        for (uint32_t j = 0; j < i; j++) {
            if (pstart64 < range_ends[j] && range_starts[j] < pend64) {
                fprintf(stderr, "Invalid partition map: entry %u overlaps entry %u\n", i + 1, j + 1);
                skipped_invalid++;
                free(range_starts);
                free(range_ends);
                libdisk_free(disk);
                return 1;
            }
        }
        range_starts[i] = pstart64;
        range_ends[i] = pend64;
    }
    free(range_starts);
    free(range_ends);

    for (uint32_t i = 0; i < max_entries; i++) {
        uint8_t pmap[512];
        if (libdisk_read_block(disk, 1 + i, pmap) < 0) {
            fprintf(stderr, "Failed to read partition map entry %u\n", i + 1);
            libdisk_free(disk);
            return 1;
        }
        if (read_u16_be(pmap + 0) != 0x504D) {
            fprintf(stderr, "Invalid partition map signature at entry %u\n", i + 1);
            libdisk_free(disk);
            return 1;
        }

        uint32_t pblock_start = read_u32_be(pmap + 8);
        uint32_t pblock_count = read_u32_be(pmap + 0x0C);
        char name[33];
        char type[33];
        char type_upper[33];
        copy_ascii_trim(pmap + 0x10, 32, name, sizeof(name));
        copy_ascii_trim(pmap + 0x30, 32, type, sizeof(type));
        snprintf(type_upper, sizeof(type_upper), "%s", type);
        upper_ascii(type_upper);

        bool is_prodos = strstr(type_upper, "PRODOS") != NULL;
        bool is_hfs = strstr(type_upper, "HFS") != NULL;
        bool should_extract = extract_all || is_prodos || is_hfs;
        if (!should_extract) {
            continue;
        }

#if SIZE_MAX < UINT64_MAX
        /* Only a 32-bit size_t can overflow pblock_count * 512 (a u32 count
         * times 512 always fits 64 bits), so the guard is compiled there only. */
        if ((uint64_t)pblock_count > ((uint64_t)SIZE_MAX / 512u)) {
            fprintf(stderr, "Partition %u is too large to extract safely\n", i + 1);
            libdisk_free(disk);
            return 1;
        }
#endif

        size_t bytes = (size_t)pblock_count * 512u;
        uint8_t *payload = (uint8_t *)malloc(bytes);
        if (!payload) {
            fprintf(stderr, "Out of memory extracting partition %u\n", i + 1);
            libdisk_free(disk);
            return 1;
        }
        for (uint32_t blk = 0; blk < pblock_count; blk++) {
            if (libdisk_read_block(disk, pblock_start + blk, payload + ((size_t)blk * 512u)) < 0) {
                fprintf(stderr, "Failed to read partition %u block %u\n", i + 1, pblock_start + blk);
                free(payload);
                libdisk_free(disk);
                return 1;
            }
        }

        char safe_name[64];
        char safe_type[64];
        char out_name[PATH_BUF_SIZE];
        char out_path[PATH_BUF_SIZE];
        sanitize_filename(name[0] ? name : "unnamed", safe_name, sizeof(safe_name));
        sanitize_filename(type[0] ? type : "unknown", safe_type, sizeof(safe_type));
        if (safe_name[0] == '\0') snprintf(safe_name, sizeof(safe_name), "unnamed");
        if (safe_type[0] == '\0') snprintf(safe_type, sizeof(safe_type), "unknown");
        snprintf(out_name, sizeof(out_name), "part%02u_%s_%s.po", i + 1, safe_name, safe_type);
        join_path(out_dir, out_name, out_path, sizeof(out_path));

        if (write_file(out_path, payload, bytes) < 0) {
            fprintf(stderr, "Failed to write partition image: %s\n", out_path);
            free(payload);
            libdisk_free(disk);
            return 1;
        }
        free(payload);

        printf("Extracted partition %u: %s type=%s blocks=%u+%u -> %s\n",
               i + 1, name[0] ? name : "(unnamed)",
               type[0] ? type : "(unknown)",
               pblock_start, pblock_count, out_path);
        extracted++;
    }

    printf("Partition extract summary: extracted=%zu skipped_type=%zu skipped_invalid=%zu\n",
           extracted, skipped_type, skipped_invalid);
    if (extracted == 0) {
        fprintf(stderr, "No extractable partitions found (use --all to include non-filesystem entries)\n");
        libdisk_free(disk);
        return 1;
    }

    libdisk_free(disk);
    return 0;
}

typedef struct {
    char path[PATH_BUF_SIZE];
    uint32_t blocks;
    uint32_t start_block;
    bool has_explicit_start;
    char name[33];
    char type[33];
    bool has_explicit_name;
    bool has_explicit_type;
} smartport_part_t;

static void smartport_copy_pm_string(uint8_t *dst, size_t dst_len, const char *src) {
    if (!dst || dst_len == 0) return;
    memset(dst, 0, dst_len);
    if (!src) return;
    size_t n = strlen(src);
    if (n > dst_len) n = dst_len;
    memcpy(dst, src, n);
}

static void smartport_make_part_name(const char *path, uint32_t idx, char *out, size_t out_size) {
    if (!out || out_size == 0) return;
    out[0] = '\0';

    const char *base = basename_from_path(path);
    char tmp[128];
    snprintf(tmp, sizeof(tmp), "%s", base ? base : "");
    char *dot = strrchr(tmp, '.');
    if (dot) *dot = '\0';
    sanitize_filename(tmp, out, out_size);
    if (out[0] == '\0') {
        snprintf(out, out_size, "PART%02u", idx + 1);
    }
}

static const char *smartport_detect_part_type(const uint8_t *data, size_t size) {
    if (!data || size < 3 * 512 || (size % 512) != 0) return "Apple_Free";
    uint32_t blocks = (uint32_t)(size / 512);
    if (libdisk_prodos_header_valid(data + (2 * 512), blocks)) {
        return "Apple_PRODOS";
    }
    uint16_t sig = read_u16_be(data + (2 * 512));
    if (sig == 0x4244 || sig == 0x482B) {
        return "Apple_HFS";
    }
    return "Apple_Free";
}

static int smartport_write_pm_entry(FILE *f, uint32_t map_entries,
                                    uint32_t pstart, uint32_t pcount,
                                    const char *name, const char *type,
                                    uint32_t lstart, uint32_t lcount) {
    if (!f) return -1;
    uint8_t blk[512];
    memset(blk, 0, sizeof(blk));
    write_u16_be(blk + 0, 0x504D);
    write_u32_be(blk + 4, map_entries);
    write_u32_be(blk + 8, pstart);
    write_u32_be(blk + 12, pcount);
    smartport_copy_pm_string(blk + 0x10, 32, name);
    smartport_copy_pm_string(blk + 0x30, 32, type);
    write_u32_be(blk + 0x50, lstart);
    write_u32_be(blk + 0x54, lcount);
    write_u32_be(blk + 0x58, 0);
    return fwrite(blk, 1, sizeof(blk), f) == sizeof(blk) ? 0 : -1;
}

static bool smartport_is_absolute_path(const char *path) {
    if (!path || !path[0]) return false;
#ifdef _WIN32
    if ((path[0] == '\\' && path[1] == '\\') || (path[0] == '/' && path[1] == '/')) return true;
    if (((path[0] >= 'A' && path[0] <= 'Z') || (path[0] >= 'a' && path[0] <= 'z')) && path[1] == ':') return true;
    return false;
#else
    return path[0] == '/';
#endif
}

static void smartport_manifest_dir(const char *manifest_path, char *out, size_t out_size) {
    if (!out || out_size == 0) return;
    out[0] = '\0';
    if (!manifest_path) return;
    snprintf(out, out_size, "%s", manifest_path);
    char *slash = strrchr(out, '/');
    char *bslash = strrchr(out, '\\');
    char *sep = slash;
    if (!sep || (bslash && bslash > sep)) sep = bslash;
    if (!sep) {
        snprintf(out, out_size, ".");
        return;
    }
    if (sep == out) {
        sep[1] = '\0';
    } else {
        *sep = '\0';
    }
}

static void smartport_manifest_resolve_path(const char *manifest_dir, const char *in, char *out, size_t out_size) {
    if (!out || out_size == 0) return;
    out[0] = '\0';
    if (!in) return;
    if (smartport_is_absolute_path(in) || !manifest_dir || !manifest_dir[0]) {
        snprintf(out, out_size, "%s", in);
        return;
    }
#ifdef _WIN32
    snprintf(out, out_size, "%s\\%s", manifest_dir, in);
#else
    snprintf(out, out_size, "%s/%s", manifest_dir, in);
#endif
}

static int smartport_manifest_extract_string(const char *obj, const char *key, char *out, size_t out_size) {
    if (!obj || !key || !out || out_size == 0) return 0;
    out[0] = '\0';
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *p = strstr(obj, pattern);
    if (!p) return -1;
    p += strlen(pattern);
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p != ':') return 0;
    p++;
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p != '"') return 0;
    p++;
    size_t j = 0;
    while (*p) {
        char c = *p++;
        if (c == '"') break;
        if (c == '\\') {
            c = *p++;
            if (!c) return 0;
            if (c == 'n') c = '\n';
            else if (c == 'r') c = '\r';
            else if (c == 't') c = '\t';
            else if (c == '"' || c == '\\' || c == '/') {
                /* keep c */
            } else {
                return 0;
            }
        }
        if (j + 1 >= out_size) {   /* EXT-07: refuse, never cut */
            out[0] = '\0';
            return 0;
        }
        out[j++] = c;
    }
    out[j] = '\0';
    return 1;
}

static int smartport_manifest_extract_u32(const char *obj, const char *key, uint32_t *out) {
    if (!obj || !key || !out) return 0;
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *p = strstr(obj, pattern);
    if (!p) return -1;
    p += strlen(pattern);
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p != ':') return 0;
    p++;
    while (*p && isspace((unsigned char)*p)) p++;
    char *end = NULL;
    unsigned long v = strtoul(p, &end, 10);
    if (!end || end == p || v > 0xFFFFFFFFu) return 0;
    *out = (uint32_t)v;
    return 1;
}

static bool smartport_manifest_find_object_end(const char *text, size_t size, size_t start, size_t *out_end) {
    if (!text || start >= size || text[start] != '{') return false;
    int depth = 0;
    bool in_string = false;
    bool escaped = false;
    for (size_t i = start; i < size; i++) {
        char c = text[i];
        if (in_string) {
            if (escaped) {
                escaped = false;
            } else if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                in_string = false;
            }
            continue;
        }
        if (c == '"') {
            in_string = true;
            continue;
        }
        if (c == '{') depth++;
        else if (c == '}') {
            depth--;
            if (depth == 0) {
                if (out_end) *out_end = i;
                return true;
            }
        }
    }
    return false;
}

static bool smartport_manifest_find_array_end(const char *text, size_t size, size_t start, size_t *out_end) {
    if (!text || start >= size || text[start] != '[') return false;
    int depth = 0;
    bool in_string = false;
    bool escaped = false;
    for (size_t i = start; i < size; i++) {
        char c = text[i];
        if (in_string) {
            if (escaped) {
                escaped = false;
            } else if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                in_string = false;
            }
            continue;
        }
        if (c == '"') {
            in_string = true;
            continue;
        }
        if (c == '[') depth++;
        else if (c == ']') {
            depth--;
            if (depth == 0) {
                if (out_end) *out_end = i;
                return true;
            }
        }
    }
    return false;
}

static bool smartport_load_manifest_json(const char *manifest_path,
                                         smartport_part_t **out_parts,
                                         int *out_count,
                                         char *err,
                                         size_t err_size) {
    if (err && err_size) err[0] = '\0';
    if (!manifest_path || !out_parts || !out_count) return false;
    *out_parts = NULL;
    *out_count = 0;

    uint8_t *raw = NULL;
    size_t raw_size = 0;
    if (read_file(manifest_path, &raw, &raw_size) < 0) {
        if (err && err_size) snprintf(err, err_size, "Failed to read manifest: %s", manifest_path);
        return false;
    }
    char *text = (char *)malloc(raw_size + 1);
    if (!text) {
        free(raw);
        if (err && err_size) snprintf(err, err_size, "Out of memory reading manifest");
        return false;
    }
    memcpy(text, raw, raw_size);
    text[raw_size] = '\0';
    free(raw);

    smartport_part_t *parts = NULL;
    int count = 0;
    int cap = 0;
    char manifest_dir[PATH_BUF_SIZE];
    smartport_manifest_dir(manifest_path, manifest_dir, sizeof(manifest_dir));

    const char *parts_key = strstr(text, "\"partitions\"");
    if (!parts_key) {
        free(text);
        if (err && err_size) snprintf(err, err_size, "Manifest missing \"partitions\" array");
        return false;
    }
    const char *arr = strchr(parts_key, '[');
    if (!arr) {
        free(text);
        if (err && err_size) snprintf(err, err_size, "Manifest \"partitions\" is not an array");
        return false;
    }
    size_t arr_start = (size_t)(arr - text);
    size_t arr_end = 0;
    if (!smartport_manifest_find_array_end(text, raw_size, arr_start, &arr_end)) {
        free(text);
        if (err && err_size) snprintf(err, err_size, "Manifest partitions array is unterminated");
        return false;
    }

    for (size_t i = arr_start; i <= arr_end; i++) {
        if (text[i] != '{') continue;
        size_t end = 0;
        if (!smartport_manifest_find_object_end(text, raw_size, i, &end)) continue;
        if (end > arr_end) {
            free(parts);
            free(text);
            if (err && err_size) snprintf(err, err_size, "Manifest object extends beyond partitions array");
            return false;
        }
        size_t len = end - i + 1;
        char *obj = (char *)malloc(len + 1);
        if (!obj) {
            if (err && err_size) snprintf(err, err_size, "Out of memory parsing manifest");
            free(parts);
            free(text);
            return false;
        }
        memcpy(obj, text + i, len);
        obj[len] = '\0';

        char path_val[PATH_BUF_SIZE];
        int got_path = smartport_manifest_extract_string(obj, "path", path_val, sizeof(path_val));
        if (got_path == 1 && path_val[0]) {
            if (count == cap) {
                int new_cap = cap == 0 ? 8 : cap * 2;
                smartport_part_t *tmp = (smartport_part_t *)realloc(parts, (size_t)new_cap * sizeof(*parts));
                if (!tmp) {
                    free(obj);
                    free(parts);
                    free(text);
                    if (err && err_size) snprintf(err, err_size, "Out of memory expanding manifest entries");
                    return false;
                }
                parts = tmp;
                cap = new_cap;
            }
            memset(&parts[count], 0, sizeof(parts[count]));
            smartport_manifest_resolve_path(manifest_dir, path_val, parts[count].path, sizeof(parts[count].path));

            /* EXT-07: extract into the field itself so a long name is refused
             * (got_name == 0) rather than cut into name[33]. */
            int got_name = smartport_manifest_extract_string(
                obj, "name", parts[count].name, sizeof(parts[count].name));
            if (got_name == 0) {
                free(obj);
                free(parts);
                free(text);
                if (err && err_size) snprintf(err, err_size, "Invalid name field in manifest object %d", count + 1);
                return false;
            } else if (got_name == 1 && parts[count].name[0]) {
                parts[count].has_explicit_name = true;
            }

            int got_type = smartport_manifest_extract_string(
                obj, "type", parts[count].type, sizeof(parts[count].type));
            if (got_type == 0) {
                free(obj);
                free(parts);
                free(text);
                if (err && err_size) snprintf(err, err_size, "Invalid type field in manifest object %d", count + 1);
                return false;
            } else if (got_type == 1 && parts[count].type[0]) {
                parts[count].has_explicit_type = true;
            }

            uint32_t start_block = 0;
            int got_start = smartport_manifest_extract_u32(obj, "start_block", &start_block);
            if (got_start == 0) {
                free(obj);
                free(parts);
                free(text);
                if (err && err_size) snprintf(err, err_size, "Invalid start_block field in manifest object %d", count + 1);
                return false;
            } else if (got_start == 1) {
                parts[count].start_block = start_block;
                parts[count].has_explicit_start = true;
            }
            count++;
        }

        free(obj);
        i = end;
    }

    free(text);
    if (count == 0) {
        free(parts);
        if (err && err_size) snprintf(err, err_size, "Manifest has no partition objects with path");
        return false;
    }

    *out_parts = parts;
    *out_count = count;
    return true;
}

static int cmd_smartport_build(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }

    const char *output = argv[2];
    if (!path_has_ext(output, "po") && !path_has_ext(output, "2mg")) {
        fprintf(stderr, "Unsupported output format: %s (expected .po or .2mg)\n", output);
        return 1;
    }

    const char *manifest_path = NULL;
    int positional_count = 0;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--manifest") == 0) {
            if (manifest_path) {
                fprintf(stderr, "Only one --manifest option is supported\n");
                return 1;
            }
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing manifest path after --manifest\n");
                return 1;
            }
            manifest_path = argv[++i];
        } else {
            positional_count++;
        }
    }

    if (manifest_path && positional_count > 0) {
        fprintf(stderr, "Use either positional partition inputs or --manifest, not both\n");
        return 1;
    }
    if (!manifest_path && positional_count == 0) {
        fprintf(stderr, "No partition payload inputs provided\n");
        return 1;
    }

    smartport_part_t *parts = NULL;
    int part_count = 0;
    char manifest_err[256];
    manifest_err[0] = '\0';
    if (manifest_path) {
        if (!smartport_load_manifest_json(manifest_path, &parts, &part_count, manifest_err, sizeof(manifest_err))) {
            fprintf(stderr, "%s\n", manifest_err[0] ? manifest_err : "Failed to parse manifest");
            return 1;
        }
    } else {
        parts = (smartport_part_t *)calloc((size_t)positional_count, sizeof(*parts));
        if (!parts) {
            fprintf(stderr, "Out of memory\n");
            return 1;
        }
        int k = 0;
        for (int i = 3; i < argc; i++) {
            if (strcmp(argv[i], "--manifest") == 0) {
                i++;
                continue;
            }
            snprintf(parts[k].path, sizeof(parts[k].path), "%s", argv[i]);
            k++;
        }
        part_count = positional_count;
    }

    uint64_t payload_blocks = 0;
    for (int i = 0; i < part_count; i++) {
        const char *path = parts[i].path;
        char out_canon[PATH_BUF_SIZE];
        char in_canon[PATH_BUF_SIZE];
        bool out_canon_ok = path_canonical_for_compare(output, out_canon, sizeof(out_canon));
        bool in_canon_ok = path_canonical_for_compare(path, in_canon, sizeof(in_canon));
        bool same_path = false;
        if (out_canon_ok && in_canon_ok) {
            same_path = strcmp(out_canon, in_canon) == 0;
        } else {
            same_path = path_equal_safety(output, path);
        }
        if (same_path) {
            fprintf(stderr, "Output path must differ from all partition input paths: %s\n", output);
            free(parts);
            return 1;
        }
        uint8_t *data = NULL;
        size_t size = 0;
        if (read_file(path, &data, &size) < 0) {
            fprintf(stderr, "Failed to read partition payload: %s\n", path);
            free(parts);
            return 1;
        }
        if (size == 0 || (size % 512u) != 0) {
            fprintf(stderr, "Partition payload must be a non-empty multiple of 512 bytes: %s\n", path);
            free(data);
            free(parts);
            return 1;
        }
        uint64_t blocks64 = size / 512u;
        if (blocks64 > 0xFFFFFFFFu) {
            fprintf(stderr, "Partition payload too large: %s\n", path);
            free(data);
            free(parts);
            return 1;
        }
        parts[i].blocks = (uint32_t)blocks64;
        if (!parts[i].has_explicit_name || parts[i].name[0] == '\0') {
            smartport_make_part_name(path, (uint32_t)i, parts[i].name, sizeof(parts[i].name));
            parts[i].has_explicit_name = true;
        }
        if (!parts[i].has_explicit_type || parts[i].type[0] == '\0') {
            snprintf(parts[i].type, sizeof(parts[i].type), "%s", smartport_detect_part_type(data, size));
            parts[i].has_explicit_type = true;
        }
        payload_blocks += blocks64;
        free(data);
    }

    uint64_t map_entries64 = (uint64_t)part_count + 1u; /* includes map entry itself */
    uint64_t first_part_block64 = 1u + map_entries64;
    uint64_t used_blocks64 = first_part_block64 + payload_blocks;
    uint64_t total_blocks64 = used_blocks64;
    if (total_blocks64 <= SIZE_140K) total_blocks64 = SIZE_800K;
    if (map_entries64 > 0xFFFFFFFFu || total_blocks64 > 0xFFFFFFFFu) {
        fprintf(stderr, "SmartPort image exceeds 32-bit block limits\n");
        free(parts);
        return 1;
    }
    uint32_t map_entries = (uint32_t)map_entries64;
    uint32_t first_part_block = (uint32_t)first_part_block64;
    uint32_t total_blocks = (uint32_t)total_blocks64;
    if ((uint64_t)total_blocks * 512u > 0xFFFFFFFFu) {
        fprintf(stderr, "SmartPort image exceeds 2IMG data size limits\n");
        free(parts);
        return 1;
    }

    bool any_explicit_start = false;
    bool any_implicit_start = false;
    for (int i = 0; i < part_count; i++) {
        if (parts[i].has_explicit_start) any_explicit_start = true;
        else any_implicit_start = true;
    }
    if (any_explicit_start && any_implicit_start) {
        fprintf(stderr, "Manifest start_block must be provided for all partitions or none\n");
        free(parts);
        return 1;
    }

    uint32_t cursor = first_part_block;
    uint64_t max_end = first_part_block64;
    if (!any_explicit_start) {
        for (int i = 0; i < part_count; i++) {
            parts[i].start_block = cursor;
            cursor += parts[i].blocks;
        }
    } else {
        for (int i = 0; i < part_count; i++) {
            if (parts[i].start_block < first_part_block) {
                fprintf(stderr, "Partition %d start_block %u overlaps partition map area (min %u)\n",
                        i + 1, parts[i].start_block, first_part_block);
                free(parts);
                return 1;
            }
            uint64_t end64 = (uint64_t)parts[i].start_block + (uint64_t)parts[i].blocks;
            if (end64 > 0xFFFFFFFFu) {
                fprintf(stderr, "Partition %d exceeds 32-bit block range\n", i + 1);
                free(parts);
                return 1;
            }
            if (end64 > max_end) max_end = end64;
        }
        for (int i = 0; i < part_count; i++) {
            uint64_t s1 = parts[i].start_block;
            uint64_t e1 = s1 + parts[i].blocks;
            for (int j = i + 1; j < part_count; j++) {
                uint64_t s2 = parts[j].start_block;
                uint64_t e2 = s2 + parts[j].blocks;
                if (s1 < e2 && s2 < e1) {
                    fprintf(stderr, "Manifest partitions overlap: entry %d (%u+%u) and %d (%u+%u)\n",
                            i + 1, parts[i].start_block, parts[i].blocks,
                            j + 1, parts[j].start_block, parts[j].blocks);
                    free(parts);
                    return 1;
                }
            }
        }
        if (max_end > used_blocks64) used_blocks64 = max_end;
    }
    total_blocks64 = used_blocks64;
    if (total_blocks64 <= SIZE_140K) total_blocks64 = SIZE_800K;
    total_blocks = (uint32_t)total_blocks64;

    FILE *f = fopen(output, "wb");
    if (!f) {
        fprintf(stderr, "Failed to open output: %s\n", output);
        free(parts);
        return 1;
    }

    int rc = 1;
    if (path_has_ext(output, "2mg")) {
        uint8_t hdr[64];
        memset(hdr, 0, sizeof(hdr));
        /* Canonical 2IMG header: header_len u16@8, version u16@10, format u32@12, flags u32@16,
           num_blocks@20, data_offset@24, data_len@28 (was the +2-skewed blocks@16/size@20 layout). */
        memcpy(hdr + 0, "2IMG", 4);
        memcpy(hdr + 4, "ROSE", 4);
        hdr[8] = 64; hdr[9] = 0;            /* header_len u16 = 64 */
        hdr[10] = 1; hdr[11] = 0;           /* version u16 = 1 */
        write_u32_le(hdr + 12, 1);          /* format = ProDOS */
        write_u32_le(hdr + 16, 0);          /* flags */
        write_u32_le(hdr + 20, total_blocks);
        write_u32_le(hdr + 24, 64);         /* data_offset */
        write_u32_le(hdr + 28, total_blocks * 512u);  /* data_len */
        write_u32_le(hdr + 32, 0);          /* comment_offset */
        write_u32_le(hdr + 36, 0);          /* comment_len */
        write_u32_le(hdr + 40, 0);          /* creator_offset */
        write_u32_le(hdr + 44, 0);          /* creator_len */
        write_u32_le(hdr + 60, 0);
        write_u32_le(hdr + 60, crc32_buf(hdr, sizeof(hdr)));
        if (fwrite(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) {
            fprintf(stderr, "Failed to write 2IMG header\n");
            goto cleanup;
        }
    }

    uint8_t zero_block[512];
    memset(zero_block, 0, sizeof(zero_block));
    if (fwrite(zero_block, 1, sizeof(zero_block), f) != sizeof(zero_block)) {
        fprintf(stderr, "Failed to write driver map block\n");
        goto cleanup;
    }

    if (smartport_write_pm_entry(f, map_entries, 1, map_entries,
                                 "Partition Map", "Apple_partition_map",
                                 0, map_entries) < 0) {
        fprintf(stderr, "Failed to write partition map entry\n");
        goto cleanup;
    }

    for (int i = 0; i < part_count; i++) {
        if (smartport_write_pm_entry(f, map_entries,
                                     parts[i].start_block, parts[i].blocks,
                                     parts[i].name, parts[i].type,
                                     0, parts[i].blocks) < 0) {
            fprintf(stderr, "Failed to write partition entry %d\n", i + 1);
            goto cleanup;
        }
    }

    int *order = (int *)malloc((size_t)part_count * sizeof(*order));
    if (!order) {
        fprintf(stderr, "Out of memory sorting partition layout\n");
        goto cleanup;
    }
    for (int i = 0; i < part_count; i++) order[i] = i;
    for (int i = 0; i < part_count; i++) {
        for (int j = i + 1; j < part_count; j++) {
            if (parts[order[j]].start_block < parts[order[i]].start_block) {
                int t = order[i];
                order[i] = order[j];
                order[j] = t;
            }
        }
    }

    uint64_t current_block = first_part_block64;
    for (int oi = 0; oi < part_count; oi++) {
        int i = order[oi];
        while (current_block < parts[i].start_block) {
            if (fwrite(zero_block, 1, sizeof(zero_block), f) != sizeof(zero_block)) {
                fprintf(stderr, "Failed writing SmartPort inter-partition padding\n");
                free(order);
                goto cleanup;
            }
            current_block++;
        }

        uint8_t *data = NULL;
        size_t size = 0;
        if (read_file(parts[i].path, &data, &size) < 0) {
            fprintf(stderr, "Failed to re-read partition payload: %s\n", parts[i].path);
            free(order);
            goto cleanup;
        }
        size_t expected = (size_t)parts[i].blocks * 512u;
        if (size != expected) {
            fprintf(stderr, "Partition payload size changed during build: %s\n", parts[i].path);
            free(data);
            free(order);
            goto cleanup;
        }
        if (fwrite(data, 1, size, f) != size) {
            fprintf(stderr, "Failed writing partition payload: %s\n", parts[i].path);
            free(data);
            free(order);
            goto cleanup;
        }
        free(data);
        current_block += parts[i].blocks;
    }
    free(order);

    while (current_block < total_blocks64) {
        if (fwrite(zero_block, 1, sizeof(zero_block), f) != sizeof(zero_block)) {
            fprintf(stderr, "Failed writing trailing SmartPort padding\n");
            goto cleanup;
        }
        current_block++;
    }

    for (int i = 0; i < part_count; i++) {
        printf("Partition %d: %s type=%s blocks=%u+%u source=%s\n",
               i + 1, parts[i].name, parts[i].type,
               parts[i].start_block, parts[i].blocks, parts[i].path);
    }
    printf("SmartPort build: wrote %s blocks=%u entries=%u used=%u\n",
           output, total_blocks, map_entries, (unsigned int)(first_part_block + (uint32_t)payload_blocks));
    rc = 0;

cleanup:
    fclose(f);
    if (rc != 0) {
        remove(output);
    }
    free(parts);
    return rc;
}

static int cmd_smartport_verify(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    bool json_mode = false;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) {
            json_mode = true;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            return 1;
        }
    }

    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        if (json_mode) {
            printf("{\"disk\":\"");
            json_escape(stdout, disk_path);
            printf("\",\"valid\":false,\"error\":\"Failed to load disk\"}\n");
        } else {
            fprintf(stderr, "Failed to load disk: %s\n", disk_path);
        }
        return 1;
    }

    bool valid = false;
    char error[256];
    error[0] = '\0';
    uint32_t map_entries = 0;
    uint32_t count_prodos = 0;
    uint32_t count_hfs = 0;
    uint32_t count_driver = 0;
    uint32_t count_map = 0;
    uint32_t count_other = 0;

    uint32_t total_blocks = libdisk_get_total_blocks(disk);
    if (total_blocks <= SIZE_140K) {
        snprintf(error, sizeof(error), "Not a SmartPort/block-device image (<= 140K)");
        goto done;
    }

    uint8_t block1[512];
    if (libdisk_read_block(disk, 1, block1) < 0) {
        snprintf(error, sizeof(error), "Failed to read partition map block");
        goto done;
    }
    if (read_u16_be(block1 + 0) != 0x504D) {
        snprintf(error, sizeof(error), "No Apple partition map detected");
        goto done;
    }
    map_entries = read_u32_be(block1 + 4);
    if (map_entries == 0) {
        snprintf(error, sizeof(error), "Partition map is empty");
        goto done;
    }
    if (map_entries > total_blocks - 1) {
        snprintf(error, sizeof(error), "Partition map entry count out of range: %u > %u",
                 map_entries, total_blocks - 1);
        goto done;
    }

    uint64_t *range_starts = (uint64_t *)calloc(map_entries, sizeof(*range_starts));
    uint64_t *range_ends = (uint64_t *)calloc(map_entries, sizeof(*range_ends));
    if (!range_starts || !range_ends) {
        free(range_starts);
        free(range_ends);
        snprintf(error, sizeof(error), "Out of memory validating partition map");
        goto done;
    }

    for (uint32_t i = 0; i < map_entries; i++) {
        uint8_t pmap[512];
        if (libdisk_read_block(disk, 1 + i, pmap) < 0) {
            snprintf(error, sizeof(error), "Failed to read partition map entry %u", i + 1);
            free(range_starts);
            free(range_ends);
            goto done;
        }
        if (read_u16_be(pmap + 0) != 0x504D) {
            snprintf(error, sizeof(error), "Invalid partition map signature at entry %u", i + 1);
            free(range_starts);
            free(range_ends);
            goto done;
        }

        uint32_t pblock_start = read_u32_be(pmap + 8);
        uint32_t pblock_count = read_u32_be(pmap + 0x0C);
        uint32_t lblock_start = read_u32_be(pmap + 0x50);
        uint32_t lblock_count = read_u32_be(pmap + 0x54);
        char type[33];
        char type_upper[33];
        copy_ascii_trim(pmap + 0x30, 32, type, sizeof(type));
        snprintf(type_upper, sizeof(type_upper), "%s", type);
        upper_ascii(type_upper);

        if (pblock_count == 0) {
            snprintf(error, sizeof(error), "Invalid partition %u: zero physical block count", i + 1);
            free(range_starts);
            free(range_ends);
            goto done;
        }
        if (lblock_count == 0) {
            snprintf(error, sizeof(error), "Invalid partition %u: zero logical block count", i + 1);
            free(range_starts);
            free(range_ends);
            goto done;
        }
        uint64_t pstart64 = pblock_start;
        uint64_t pend64 = pstart64 + (uint64_t)pblock_count;
        if (pblock_start >= total_blocks || pend64 > total_blocks) {
            snprintf(error, sizeof(error), "Invalid partition %u physical range %u+%u exceeds disk",
                     i + 1, pblock_start, pblock_count);
            free(range_starts);
            free(range_ends);
            goto done;
        }
        uint64_t lend64 = (uint64_t)lblock_start + (uint64_t)lblock_count;
        /* Logical data offsets are partition-relative, not disk addresses. */
        if (lend64 > pblock_count) {
            snprintf(error, sizeof(error),
                     "Invalid partition %u logical range %u+%u inconsistent with physical %u+%u",
                     i + 1, lblock_start, lblock_count, pblock_start, pblock_count);
            free(range_starts);
            free(range_ends);
            goto done;
        }
        for (uint32_t j = 0; j < i; j++) {
            if (pstart64 < range_ends[j] && range_starts[j] < pend64) {
                snprintf(error, sizeof(error), "Invalid partition map: entry %u overlaps entry %u", i + 1, j + 1);
                free(range_starts);
                free(range_ends);
                goto done;
            }
        }
        range_starts[i] = pstart64;
        range_ends[i] = pend64;

        if (strstr(type_upper, "PRODOS")) count_prodos++;
        else if (strstr(type_upper, "HFS")) count_hfs++;
        else if (strstr(type_upper, "PARTITION_MAP")) count_map++;
        else if (strstr(type_upper, "DRIVER")) count_driver++;
        else count_other++;
    }
    free(range_starts);
    free(range_ends);
    valid = true;

done:
    if (json_mode) {
        printf("{\"disk\":\"");
        json_escape(stdout, disk_path);
        printf("\",\"blocks\":%u,\"map_entries\":%u,\"valid\":%s",
               total_blocks, map_entries, valid ? "true" : "false");
        if (!valid) {
            printf(",\"error\":\"");
            json_escape(stdout, error[0] ? error : "verification failed");
            printf("\"");
        }
        printf(",\"counts\":{");
        printf("\"prodos\":%u,\"hfs\":%u,\"driver\":%u,\"map\":%u,\"other\":%u",
               count_prodos, count_hfs, count_driver, count_map, count_other);
        printf("}}\n");
    } else {
        printf("Disk: %s\n", disk_path);
        printf("Blocks: %u\n", total_blocks);
        if (valid) {
            printf("Partition map entries: %u\n", map_entries);
            printf("Partition summary: prodos=%u hfs=%u driver=%u map=%u other=%u\n",
                   count_prodos, count_hfs, count_driver, count_map, count_other);
            printf("SmartPort verify: PASS\n");
        } else {
            fprintf(stderr, "%s\n", error[0] ? error : "SmartPort verification failed");
            printf("SmartPort verify: FAIL\n");
        }
    }
    libdisk_free(disk);
    return valid ? 0 : 1;
}

struct list_ctx {
    bool long_format;
    bool recursive;
    bool show_path;
    int failed;
    disk_image_t *disk;
};

static int list_dir(disk_image_t *disk, const char *path, struct list_ctx *lc);

/* EXT-02.  list -R and extract-all recurse BY PATH, which is only sound when
 * the child's path names the child: an entry whose name is not a ProDOS name
 * (the audit's crash inputs carry a $D entry named by NUL bytes, whose path is
 * the empty string -- the volume directory again) or whose children's paths
 * would no longer fit LIBDISK_PATH_MAX (truncation makes a path repeat) is
 * reported and not entered.  Forged links and cycles are refused by libdisk's
 * path resolution. */
static bool can_descend(const libdisk_dirent_t *ent, const char *verb) {
    if (!libdisk_name_is_valid(ent->name)) {
        fprintf(stderr, "diskiigs: cannot %s directory '%s': its entry name is not a "
                "valid ProDOS name (damaged directory)\n", verb, ent->path);
        return false;
    }
    if (strlen(ent->path) + 1 + 15 >= LIBDISK_PATH_MAX) {
        fprintf(stderr, "diskiigs: cannot %s %s: its contents' paths would exceed %d "
                "characters\n", verb, ent->path, LIBDISK_PATH_MAX - 1);
        return false;
    }
    return true;
}

static int list_cb(const libdisk_dirent_t *ent, void *ctx) {
    struct list_ctx *lc = (struct list_ctx *)ctx;
    if (!lc || !ent) return 1;

    const char *display = lc->show_path ? ent->path : ent->name;
    if (lc->long_format) {
        const char *kind = ent->is_dir ? "DIR" : "FILE";
        printf("%-4s %02X %04X %7u %7u %s\n",
               kind, ent->file_type, ent->aux_type,
               ent->size, ent->blocks, display);
    } else {
        printf("%s\n", display);
    }

    if (lc->recursive && ent->is_dir) {
        /* EXT-02: a subdirectory whose link is damaged (libdisk names it and the
         * reason) is reported and skipped; the rest of the tree is still
         * listed and the command exits 1.  libdisk refuses forged links and
         * cycles, so this recursion is bounded by the volume's real tree. */
        if (!can_descend(ent, "list")) {
            lc->failed = 1;
        } else if (libdisk_list(lc->disk, ent->path, list_cb, lc) < 0) {
            fprintf(stderr, "diskiigs: cannot list %s\n", ent->path);
            lc->failed = 1;
        }
    }
    return 0;
}

static int list_dir(disk_image_t *disk, const char *path, struct list_ctx *lc) {
    if (!lc) return -1;
    if (libdisk_list(disk, path, list_cb, lc) < 0) {
        lc->failed = 1;
        return -1;
    }
    return lc->failed ? -1 : 0;
}

/* Block 2 is the HFS master directory block. BD is HFS and H+ is HFS+.
 * GSOS61-09 leaves catalog reads of either out of scope. Partition-map
 * classification stays with the smartport commands. */
static bool payload_is_hfs(const uint8_t *raw, size_t raw_size) {
    if (!raw || raw_size < (2u * 512u) + 2u) return false;
    unsigned sig = ((unsigned)raw[2u * 512u] << 8) | (unsigned)raw[(2u * 512u) + 1u];
    return sig == 0x4244u || sig == 0x482Bu;
}

static int cmd_list(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    const char *path = NULL;
    bool long_format = false;
    bool recursive = false;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "-l") == 0) {
            long_format = true;
        } else if (strcmp(argv[i], "-R") == 0) {
            recursive = true;
        } else if (!path) {
            path = argv[i];
        }
    }

    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        fprintf(stderr, "Failed to load disk: %s\n", disk_path);
        return 1;
    }
    if (!libdisk_is_prodos(disk)) {
        libdisk_free(disk);
        disk_payload_t payload = {0};
        if (!load_disk_payload(disk_path, &payload)) {
            fprintf(stderr, "Failed to read disk: %s\n", disk_path);
            return 1;
        }
        if (payload.is_img2 && payload.img2_format == 2) {
            fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
            free_disk_payload(&payload);
            return 1;
        }
        const uint8_t *raw = payload.payload;
        size_t raw_size = payload.payload_size;
        if (payload_is_hfs(raw, raw_size)) {
            fprintf(stderr, "HFS unsupported\n");
            free_disk_payload(&payload);
            return 1;
        }
        dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
        bool is33 = dos33_detect_layout(raw, raw_size, &layout);
        bool is32 = false;
        if (!is33) is32 = is_dos32_image(raw, raw_size);
        if (!is33 && !is32) {
            fprintf(stderr, "Not a ProDOS, DOS 3.3, or DOS 3.2 volume\n");
            free_disk_payload(&payload);
            return 1;
        }
        if (recursive) {
            fprintf(stderr, "DOS images do not support recursive listing\n");
            free_disk_payload(&payload);
            return 1;
        }

        int res = is33 ? dos33_list_raw(raw, raw_size, layout, path, long_format)
                       : dos32_list_raw(raw, raw_size, path, long_format);
        if (res == -2) {
            fprintf(stderr, "File not found: %s\n", path);
            free_disk_payload(&payload);
            return 1;
        }
        if (res < 0) {
            fprintf(stderr, "Failed to read DOS 3.3 catalog\n");
            free_disk_payload(&payload);
            return 1;
        }
        free_disk_payload(&payload);
        return 0;
    }

    struct list_ctx lc = {0};
    lc.long_format = long_format;
    lc.recursive = recursive;
    lc.show_path = recursive;
    lc.disk = disk;

    if (list_dir(disk, path, &lc) < 0 || lc.failed) {
        fprintf(stderr, "Failed to list directory\n");
        libdisk_free(disk);
        return 1;
    }

    libdisk_free(disk);
    return 0;
}

static void print_prodos_stat(const libdisk_dirent_t *ent) {
    if (!ent) return;
    printf("Path: %s\n", ent->path[0] ? ent->path : ent->name);
    printf("Type: 0x%02X\n", ent->file_type);
    printf("Aux: 0x%04X\n", ent->aux_type);
    printf("Size: %u\n", ent->size);
    printf("Blocks: %u\n", ent->blocks);
    printf("Storage: 0x%X\n", ent->storage_type);
    printf("Access: 0x%02X\n", ent->access);
    printf("Create Date: 0x%04X\n", ent->create_date);
    printf("Create Time: 0x%04X\n", ent->create_time);
    printf("Mod Date: 0x%04X\n", ent->mod_date);
    printf("Mod Time: 0x%04X\n", ent->mod_time);
    printf("Directory: %s\n", ent->is_dir ? "yes" : "no");
}

/* For a ProDOS extended ($5) file, the dir-entry EOF (printed as "Size:" above)
 * is just the 512-byte extended key block -- each fork's REAL length lives in its
 * mini-entry, which the stat above is blind to. So a GS/OS file call that
 * scrambles a fork EOF moves ZERO dir-entry bytes and the differential gate can't
 * see it (file-metadata fork-EOF gap; the exact channel a GS/OS ResourceMgr
 * resource-fork read path consumes). Emit both fork EOFs -- the precise
 * mini-entry lengths libdisk_read_fork parses -- so the snapshot golden pins them.
 * Only called for storage_type $5; ordinary files are untouched. */
static void print_fork_eofs(disk_image_t *disk, const char *path) {
    uint8_t *fdata = NULL;
    size_t   fsize = 0;
    if (libdisk_read_fork(disk, path, LIBDISK_FORK_DATA, &fdata, &fsize, NULL, NULL) == 0) {
        printf("Data fork EOF: %u\n", (unsigned)fsize);
        free(fdata);
        fdata = NULL;
    }
    if (libdisk_read_fork(disk, path, LIBDISK_FORK_RSRC, &fdata, &fsize, NULL, NULL) == 0) {
        printf("Rsrc fork EOF: %u\n", (unsigned)fsize);
        free(fdata);
        fdata = NULL;
    }
}

static int cmd_stat(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    const char *path = argv[3];

    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        fprintf(stderr, "Failed to load disk: %s\n", disk_path);
        return 1;
    }
    if (!libdisk_is_prodos(disk)) {
        libdisk_free(disk);
        disk_payload_t payload = {0};
        if (!load_disk_payload(disk_path, &payload)) {
            fprintf(stderr, "Failed to read disk: %s\n", disk_path);
            return 1;
        }
        if (payload.is_img2 && payload.img2_format == 2) {
            fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
            free_disk_payload(&payload);
            return 1;
        }
        const uint8_t *raw = payload.payload;
        size_t raw_size = payload.payload_size;
        if (payload_is_hfs(raw, raw_size)) {
            fprintf(stderr, "HFS unsupported\n");
            free_disk_payload(&payload);
            return 1;
        }
        dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
        bool is33 = dos33_detect_layout(raw, raw_size, &layout);
        bool is32 = false;
        if (!is33) is32 = is_dos32_image(raw, raw_size);
        if (!is33 && !is32) {
            fprintf(stderr, "Not a ProDOS, DOS 3.3, or DOS 3.2 volume\n");
            free_disk_payload(&payload);
            return 1;
        }
        int res = is33 ? dos33_list_raw(raw, raw_size, layout, path, true)
                       : dos32_list_raw(raw, raw_size, path, true);
        if (res == -2) {
            fprintf(stderr, "File not found: %s\n", path);
            free_disk_payload(&payload);
            return 1;
        }
        if (res < 0) {
            fprintf(stderr, "Failed to read DOS 3.3 catalog\n");
            free_disk_payload(&payload);
            return 1;
        }
        free_disk_payload(&payload);
        return 0;
    }

    libdisk_dirent_t ent;
    if (libdisk_stat(disk, path, &ent) < 0) {
        fprintf(stderr, "Path not found: %s\n", path);
        libdisk_free(disk);
        return 1;
    }
    print_prodos_stat(&ent);
    if (ent.storage_type == 0x05) print_fork_eofs(disk, path);
    libdisk_free(disk);
    return 0;
}

static int cmd_extract(int argc, char *argv[]) {
    const char *disk_path = NULL, *file_path = NULL, *out_path = NULL;
    int which_fork = LIBDISK_FORK_DATA;  /* --rsrc selects the resource fork */
    int positional = 0;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--rsrc") == 0) { which_fork = LIBDISK_FORK_RSRC; continue; }
        if (strcmp(argv[i], "--data") == 0) { which_fork = LIBDISK_FORK_DATA; continue; }
        if (positional == 0) { disk_path = argv[i]; positional = 1; continue; }
        if (positional == 1) { file_path = argv[i]; positional = 2; continue; }
        if (positional == 2) { out_path = argv[i]; positional = 3; continue; }
        fprintf(stderr, "Too many arguments for extract\n");
        return 1;
    }
    if (!disk_path || !file_path || !out_path) {
        print_usage();
        return 1;
    }

    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        fprintf(stderr, "Failed to load disk: %s\n", disk_path);
        return 1;
    }
    if (!libdisk_is_prodos(disk)) {
        if (which_fork == LIBDISK_FORK_RSRC) {
            fprintf(stderr, "--rsrc is only valid for ProDOS extended files\n");
            libdisk_free(disk);
            return 1;
        }
        libdisk_free(disk);
        disk_payload_t payload = {0};
        if (!load_disk_payload(disk_path, &payload)) {
            fprintf(stderr, "Failed to read disk: %s\n", disk_path);
            return 1;
        }
        if (payload.is_img2 && payload.img2_format == 2) {
            fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
            free_disk_payload(&payload);
            return 1;
        }
        const uint8_t *raw = payload.payload;
        size_t raw_size = payload.payload_size;
        if (payload_is_hfs(raw, raw_size)) {
            fprintf(stderr, "HFS unsupported\n");
            free_disk_payload(&payload);
            return 1;
        }
        dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
        bool is33 = dos33_detect_layout(raw, raw_size, &layout);
        bool is32 = false;
        if (!is33) is32 = is_dos32_image(raw, raw_size);
        if (!is33 && !is32) {
            fprintf(stderr, "Not a ProDOS, DOS 3.3, or DOS 3.2 volume\n");
            free_disk_payload(&payload);
            return 1;
        }

        int res = is33 ? dos33_extract_raw(raw, raw_size, layout, file_path, out_path)
                       : dos32_extract_raw(raw, raw_size, file_path, out_path);
        if (res == -2) {
            fprintf(stderr, "File not found: %s\n", file_path);
            free_disk_payload(&payload);
            return 1;
        }
        if (res < 0) {
            fprintf(stderr, "Failed to extract file\n");
            free_disk_payload(&payload);
            return 1;
        }
        free_disk_payload(&payload);
        return 0;
    }

    uint8_t *data = NULL;
    size_t size = 0;
    if (libdisk_read_fork(disk, file_path, which_fork, &data, &size, NULL, NULL) < 0) {
        fprintf(stderr, "Failed to read %s%s\n", file_path,
                which_fork == LIBDISK_FORK_RSRC ? " (resource fork)" : "");
        libdisk_free(disk);
        return 1;
    }

    if (write_file(out_path, data, size) < 0) {
        fprintf(stderr, "Failed to write %s\n", out_path);
        free(data);
        libdisk_free(disk);
        return 1;
    }

    free(data);
    libdisk_free(disk);
    return 0;
}

struct extract_ctx {
    disk_image_t *disk;
    const char *out_dir;
    bool write_meta;
    int failed;
    int damaged;      /* EXT-02: a subdirectory link was refused and skipped */
};

static int extract_dir(disk_image_t *disk, const char *disk_path, const char *out_dir, bool write_meta);

/* Resolution probe: libdisk_list() fails, naming the entry, when a directory's
 * link is forged or cyclic; the callback itself does nothing. */
static int extract_probe_cb(const libdisk_dirent_t *ent, void *ctx) {
    (void)ent;
    (void)ctx;
    return 1;
}

/* GSOS61-08.  `size=` is the length of the DATA fork that was written beside
 * this file.  For an extended ($5) file it used to be the directory entry's
 * EOF, which ProDOS sets to 512 (the extended key block) whatever the forks
 * hold; the real lengths live in the two mini-entries.  An extended file also
 * gets storage_type, rsrc_size and rsrc_file, naming the resource-fork file
 * extract-all now writes. */
static int write_meta_file(const char *out_path, const libdisk_dirent_t *ent,
                           size_t data_size, bool has_rsrc, size_t rsrc_size,
                           const char *rsrc_leaf) {
    if (!out_path || !ent) return -1;
    char meta_path[PATH_BUF_SIZE];
    if (snprintf(meta_path, sizeof(meta_path), "%s.meta", out_path) >= (int)sizeof(meta_path)) {
        return -1;
    }
    FILE *f = fopen(meta_path, "w");
    if (!f) return -1;
    fprintf(f, "name=%s\n", ent->name);
    fprintf(f, "path=%s\n", ent->path);
    fprintf(f, "file_type=0x%02X\n", ent->file_type);
    fprintf(f, "aux_type=0x%04X\n", ent->aux_type);
    fprintf(f, "size=%zu\n", data_size);
    fprintf(f, "blocks=%u\n", ent->blocks);
    if (has_rsrc) {
        fprintf(f, "storage_type=0x%X\n", ent->storage_type);
        fprintf(f, "rsrc_size=%zu\n", rsrc_size);
        fprintf(f, "rsrc_file=%s\n", rsrc_leaf ? rsrc_leaf : "");
    }
    fclose(f);
    return 0;
}

/* The suffix of the host file that receives an extended file's resource fork,
 * matching the Orchard 6.1 inventory walker (prodos_walk.py). */
#define EXTRACT_RSRC_SUFFIX ".rsrc"

static int extract_cb(const libdisk_dirent_t *ent, void *ctx) {
    struct extract_ctx *ec = (struct extract_ctx *)ctx;
    if (!ec || !ent || ec->failed) return 1;

    /* Ledger DSK-06: the DOS 3.3 and 3.2 extract callbacks sanitise; this one
     * fed the raw on-disk name straight to join_path().  A crafted or corrupt
     * entry name is attacker-controlled path text at that point. */
    char safe_leaf[PATH_BUF_SIZE];
    sanitize_filename(ent->name, safe_leaf, sizeof(safe_leaf));
    char out_path[PATH_BUF_SIZE];
    join_path(ec->out_dir, safe_leaf, out_path, sizeof(out_path));

    if (ent->is_dir) {
        /* EXT-02: a subdirectory whose link is damaged is reported (libdisk
         * names it and the reason) and skipped before anything is created on
         * the host; its siblings are still extracted and the command exits 1. */
        if (!can_descend(ent, "extract")) {
            ec->damaged = 1;
            return 0;
        }
        if (libdisk_list(ec->disk, ent->path, extract_probe_cb, NULL) < 0) {
            fprintf(stderr, "diskiigs: cannot extract %s\n", ent->path);
            ec->damaged = 1;
            return 0;
        }
        if (ensure_dir_recursive(out_path) < 0) {
            ec->failed = 1;
            return 1;
        }
        int sub = extract_dir(ec->disk, ent->path, out_path, ec->write_meta);
        if (sub == -2) {
            ec->damaged = 1;          /* damage deeper down; keep going */
            return 0;
        }
        if (sub < 0) {
            ec->failed = 1;
            return 1;
        }
        return 0;
    }

    uint8_t *data = NULL;
    size_t size = 0;
    if (libdisk_read_fork(ec->disk, ent->path, LIBDISK_FORK_DATA, &data, &size, NULL, NULL) < 0) {
        fprintf(stderr, "Failed to read %s\n", ent->path);
        ec->failed = 1;
        return 1;
    }
    if (write_file(out_path, data, size) < 0) {
        free(data);
        ec->failed = 1;
        return 1;
    }
    free(data);

    /* GSOS61-08: an extended ($5) file has a resource fork too.  extract-all
     * wrote only the data fork -- for SYS.RESOURCES, an empty file -- and the
     * resource fork went nowhere, exit 0.  Write it to <name>.rsrc. */
    bool has_rsrc = (ent->storage_type == 0x05);
    size_t rsrc_size = 0;
    char rsrc_leaf[PATH_BUF_SIZE] = {0};
    if (has_rsrc) {
        if (snprintf(rsrc_leaf, sizeof(rsrc_leaf), "%s%s", safe_leaf,
                     EXTRACT_RSRC_SUFFIX) >= (int)sizeof(rsrc_leaf)) {
            ec->failed = 1;
            return 1;
        }
        /* A sibling ProDOS file literally named <NAME>.RSRC would land on the
         * same host path on a case-insensitive file system; refuse rather than
         * overwrite one fork with the other.  (A ProDOS name is at most 15
         * characters, so only shorter names can have such a sibling.) */
        if (strlen(ent->name) + strlen(EXTRACT_RSRC_SUFFIX) <= 15) {
            char sibling[LIBDISK_PATH_MAX + 8];
            snprintf(sibling, sizeof(sibling), "%s%s", ent->path, EXTRACT_RSRC_SUFFIX);
            libdisk_dirent_t other;
            if (libdisk_stat(ec->disk, sibling, &other) == 0) {
                fprintf(stderr, "Cannot extract the resource fork of %s: %s already "
                        "names a file in the same directory\n", ent->path, sibling);
                ec->failed = 1;
                return 1;
            }
        }
        uint8_t *rdata = NULL;
        if (libdisk_read_fork(ec->disk, ent->path, LIBDISK_FORK_RSRC, &rdata, &rsrc_size,
                              NULL, NULL) < 0) {
            fprintf(stderr, "Failed to read the resource fork of %s\n", ent->path);
            ec->failed = 1;
            return 1;
        }
        char rsrc_path[PATH_BUF_SIZE];
        join_path(ec->out_dir, rsrc_leaf, rsrc_path, sizeof(rsrc_path));
        int wr = write_file(rsrc_path, rdata, rsrc_size);
        free(rdata);
        if (wr < 0) {
            ec->failed = 1;
            return 1;
        }
    }

    if (ec->write_meta) {
        if (write_meta_file(out_path, ent, size, has_rsrc, rsrc_size, rsrc_leaf) < 0) {
            ec->failed = 1;
            return 1;
        }
    }
    return 0;
}

static int extract_dir(disk_image_t *disk, const char *disk_path, const char *out_dir, bool write_meta) {
    struct extract_ctx ec = {0};
    ec.disk = disk;
    ec.out_dir = out_dir;
    ec.write_meta = write_meta;
    if (libdisk_list(disk, disk_path, extract_cb, &ec) < 0) return -1;
    if (ec.failed) return -1;
    return ec.damaged ? -2 : 0;   /* -2: everything readable was extracted */
}

static int cmd_extract_all(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    const char *out_dir = argv[3];
    const char *root_path = NULL;
    bool write_meta = false;
    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--meta") == 0) {
            write_meta = true;
        } else if (!root_path) {
            root_path = argv[i];
        }
    }

    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        fprintf(stderr, "Failed to load disk: %s\n", disk_path);
        return 1;
    }
    if (!libdisk_is_prodos(disk)) {
        libdisk_free(disk);
        disk_payload_t payload = {0};
        if (!load_disk_payload(disk_path, &payload)) {
            fprintf(stderr, "Failed to read disk: %s\n", disk_path);
            return 1;
        }
        if (payload.is_img2 && payload.img2_format == 2) {
            fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
            free_disk_payload(&payload);
            return 1;
        }
        const uint8_t *raw = payload.payload;
        size_t raw_size = payload.payload_size;
        if (payload_is_hfs(raw, raw_size)) {
            fprintf(stderr, "HFS unsupported\n");
            free_disk_payload(&payload);
            return 1;
        }
        dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
        bool is33 = dos33_detect_layout(raw, raw_size, &layout);
        bool is32 = false;
        if (!is33) is32 = is_dos32_image(raw, raw_size);
        if (!is33 && !is32) {
            fprintf(stderr, "Not a ProDOS, DOS 3.3, or DOS 3.2 volume\n");
            free_disk_payload(&payload);
            return 1;
        }
        if (root_path && *root_path) {
            fprintf(stderr, "DOS images do not support directory paths\n");
            free_disk_payload(&payload);
            return 1;
        }
        if (ensure_dir_recursive(out_dir) < 0) {
            fprintf(stderr, "Failed to create output directory\n");
            free_disk_payload(&payload);
            return 1;
        }

        int res = is33 ? dos33_extract_all_raw(raw, raw_size, layout, out_dir, write_meta)
                       : dos32_extract_all_raw(raw, raw_size, out_dir, write_meta);
        if (res < 0) {
            fprintf(stderr, "Extract failed\n");
            free_disk_payload(&payload);
            return 1;
        }
        free_disk_payload(&payload);
        return 0;
    }

    if (ensure_dir_recursive(out_dir) < 0) {
        fprintf(stderr, "Failed to create output directory\n");
        libdisk_free(disk);
        return 1;
    }

    int xr = extract_dir(disk, root_path, out_dir, write_meta);
    if (xr < 0) {
        fprintf(stderr, xr == -2 ? "Extract incomplete: damaged directories were skipped\n"
                                 : "Extract failed\n");
        libdisk_free(disk);
        return 1;
    }

    libdisk_free(disk);
    return 0;
}

static int cmd_add(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    const char *file_path = argv[3];
    uint8_t type = 0x06;
    bool type_set = false;   /* did the user pass an explicit type? */
    uint16_t aux = 0x0000;
    const char *prodos_path = NULL;
    bool mkdirs = false;

    int positional = 0;
    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--mkdirs") == 0) {
            mkdirs = true;
            continue;
        }
        if (positional == 0) {
            prodos_path = argv[i];
            positional = 1;
            continue;
        }
        if (positional == 1) {
            if (!parse_hex_u8(argv[i], &type)) {
                fprintf(stderr, "Invalid type (hex expected)\n");
                return 1;
            }
            type_set = true;
            positional = 2;
            continue;
        }
        if (positional == 2) {
            if (!parse_hex_u16(argv[i], &aux)) {
                fprintf(stderr, "Invalid aux (hex expected)\n");
                return 1;
            }
            positional = 3;
            continue;
        }
        fprintf(stderr, "Too many arguments for add\n");
        return 1;
    }

    if (!prodos_path) prodos_path = basename_from_path(file_path);

    uint8_t *data = NULL;
    size_t size = 0;
    if (read_file(file_path, &data, &size) < 0) {
        fprintf(stderr, "Cannot open %s\n", file_path);
        return 1;
    }

    /* If the user didn't give an explicit type, infer it (an .s16 lands as $B3,
     * not generic BIN $06). An explicit type — e.g. the loop.ps1 mint passes B3 —
     * always wins, so the automated path is unchanged. */
    if (!type_set) type = infer_prodos_type(file_path, data, size);

    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        fprintf(stderr, "Failed to load disk: %s\n", disk_path);
        free(data);
        return 1;
    }
    if (!libdisk_is_prodos(disk)) {
        fprintf(stderr, "Not a ProDOS volume\n");
        libdisk_free(disk);
        free(data);
        return 1;
    }

    if (mkdirs) {
        if (make_parent_dirs(disk, prodos_path) < 0) {
            fprintf(stderr, "Failed to create parent directories\n");
            libdisk_free(disk);
            free(data);
            return 1;
        }
    }

    if (libdisk_add_file(disk, prodos_path, data, size, type, aux) < 0) {
        fprintf(stderr, "Failed to add file\n");
        libdisk_free(disk);
        free(data);
        return 1;
    }
    free(data);

    if (save_disk_inplace(disk, disk_path) < 0) {
        fprintf(stderr, "Failed to save disk\n");
        libdisk_free(disk);
        return 1;
    }

    libdisk_free(disk);
    return 0;
}

/* Add a ProDOS extended/forked file ($5): <data_file> becomes the data fork,
 * <rsrc_file> the resource fork. The write-side counterpart to forked-file
 * extraction; lets resource-forked files be deployed onto a ProDOS volume. */
static int cmd_add_forked(int argc, char *argv[]) {
    if (argc < 6) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    const char *data_file = argv[3];
    const char *rsrc_file = argv[4];
    const char *prodos_path = argv[5];
    uint8_t type = 0x06;
    uint16_t aux = 0x0000;
    if (argc > 6 && !parse_hex_u8(argv[6], &type)) {
        fprintf(stderr, "Invalid type (hex expected)\n");
        return 1;
    }
    if (argc > 7 && !parse_hex_u16(argv[7], &aux)) {
        fprintf(stderr, "Invalid aux (hex expected)\n");
        return 1;
    }

    /* "-" for either fork means an empty fork (e.g. a resource-only file like a
     * reziigs-compiled theme has an empty data fork). */
    uint8_t *ddata = NULL, *rdata = NULL;
    size_t dsize = 0, rsize = 0;
    if (strcmp(data_file, "-") != 0 && read_file(data_file, &ddata, &dsize) < 0) {
        fprintf(stderr, "Cannot open %s\n", data_file);
        return 1;
    }
    if (strcmp(rsrc_file, "-") != 0 && read_file(rsrc_file, &rdata, &rsize) < 0) {
        fprintf(stderr, "Cannot open %s\n", rsrc_file);
        free(ddata);
        return 1;
    }

    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        fprintf(stderr, "Failed to load disk: %s\n", disk_path);
        free(ddata);
        free(rdata);
        return 1;
    }
    if (!libdisk_is_prodos(disk)) {
        fprintf(stderr, "Not a ProDOS volume\n");
        libdisk_free(disk);
        free(ddata);
        free(rdata);
        return 1;
    }

    if (libdisk_add_forked_file(disk, prodos_path, ddata, dsize, rdata, rsize, type, aux) < 0) {
        fprintf(stderr, "Failed to add forked file\n");
        libdisk_free(disk);
        free(ddata);
        free(rdata);
        return 1;
    }
    free(ddata);
    free(rdata);

    if (save_disk_inplace(disk, disk_path) < 0) {
        fprintf(stderr, "Failed to save disk\n");
        libdisk_free(disk);
        return 1;
    }

    libdisk_free(disk);
    return 0;
}

static int cmd_delete(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    const char *target = argv[3];
    bool recursive = false;
    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "-r") == 0 || strcmp(argv[i], "--recursive") == 0) {
            recursive = true;
        }
    }

    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        fprintf(stderr, "Failed to load disk: %s\n", disk_path);
        return 1;
    }
    if (!libdisk_is_prodos(disk)) {
        fprintf(stderr, "Not a ProDOS volume\n");
        libdisk_free(disk);
        return 1;
    }

    if (libdisk_delete_path(disk, target, recursive) < 0) {
        fprintf(stderr, "Failed to delete path\n");
        libdisk_free(disk);
        return 1;
    }

    if (save_disk_inplace(disk, disk_path) < 0) {
        fprintf(stderr, "Failed to save disk\n");
        libdisk_free(disk);
        return 1;
    }

    libdisk_free(disk);
    return 0;
}

static int cmd_rename(int argc, char *argv[]) {
    if (argc < 5) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    const char *old_name = argv[3];
    const char *new_name = argv[4];

    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        fprintf(stderr, "Failed to load disk: %s\n", disk_path);
        return 1;
    }
    if (!libdisk_is_prodos(disk)) {
        fprintf(stderr, "Not a ProDOS volume\n");
        libdisk_free(disk);
        return 1;
    }

    if (libdisk_rename_file(disk, old_name, new_name) < 0) {
        fprintf(stderr, "Failed to rename\n");
        libdisk_free(disk);
        return 1;
    }

    if (save_disk_inplace(disk, disk_path) < 0) {
        fprintf(stderr, "Failed to save disk\n");
        libdisk_free(disk);
        return 1;
    }

    libdisk_free(disk);
    return 0;
}

static int cmd_mkdir(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    const char *dir_path = argv[3];

    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        fprintf(stderr, "Failed to load disk: %s\n", disk_path);
        return 1;
    }
    if (!libdisk_is_prodos(disk)) {
        fprintf(stderr, "Not a ProDOS volume\n");
        libdisk_free(disk);
        return 1;
    }

    if (libdisk_make_dir(disk, dir_path) < 0) {
        fprintf(stderr, "Failed to make directory\n");
        libdisk_free(disk);
        return 1;
    }

    if (save_disk_inplace(disk, disk_path) < 0) {
        fprintf(stderr, "Failed to save disk\n");
        libdisk_free(disk);
        return 1;
    }

    libdisk_free(disk);
    return 0;
}

static void dump_hex(const uint8_t *data, size_t size) {
    for (size_t i = 0; i < size; i += 16) {
        printf("%04zx  ", i);
        for (size_t j = 0; j < 16; j++) {
            if (i + j < size) {
                printf("%02X ", data[i + j]);
            } else {
                printf("   ");
            }
        }
        printf(" ");
        for (size_t j = 0; j < 16 && i + j < size; j++) {
            unsigned char c = data[i + j];
            printf("%c", (c >= 32 && c <= 126) ? c : '.');
        }
        printf("\n");
    }
}

static int cmd_dump_block(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    uint32_t block = 0;
    if (!parse_u32(argv[3], &block)) {
        fprintf(stderr, "Invalid block number\n");
        return 1;
    }

    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        fprintf(stderr, "Failed to load disk: %s\n", disk_path);
        return 1;
    }

    uint8_t buf[PRODOS_BLOCK_SIZE];
    if (libdisk_read_block(disk, block, buf) < 0) {
        fprintf(stderr, "Failed to read block\n");
        libdisk_free(disk);
        return 1;
    }
    dump_hex(buf, sizeof(buf));
    libdisk_free(disk);
    return 0;
}

/* DOS 3.3 support */
struct dos33_entry {
    char name[32];
    char type_char;
    uint8_t type_byte;
    bool locked;
    uint16_t sectors;
    uint8_t ts_track;
    uint8_t ts_sector;
};

struct dos33_list_ctx {
    bool long_format;
};

struct dos33_find_ctx {
    const char *name;
    struct dos33_entry *out;
    bool found;
};

struct dos33_extract_ctx {
    const uint8_t *disk;
    size_t disk_size;
    dos33_layout_t layout;
    const char *out_dir;
    bool write_meta;
    int failed;
};

struct dos33_map_entry {
    char dos_name[32];
    char prodos_name[64];
    bool has_type;
    uint8_t type;
    bool has_aux;
    uint16_t aux;
};

struct dos33_map {
    struct dos33_map_entry *entries;
    size_t count;
};

struct dos33_convert_ctx {
    const uint8_t *disk_data;
    size_t disk_size;
    dos33_layout_t layout;
    disk_image_t *out_disk;
    const struct dos33_map *map;
    int failed;
    char used[256][16];
    size_t used_count;
};

static const int dos33_order[16] = {0,7,14,6,13,5,12,4,11,3,10,2,9,1,8,15};
static const int prodos_order[16] = {0,8,1,9,2,10,3,11,4,12,5,13,6,14,7,15};
typedef enum {
    ORDER_EXT = 0,
    ORDER_AUTO,
    ORDER_DOS,
    ORDER_PRODOS
} output_order_t;

static int extract_sector_order_6and2(const uint8_t *nib, size_t nib_size, uint8_t order[16]) {
    if (!order) return 0;
    memset(order, 0xFF, 16);
    if (!nib || nib_size < 64) return 0;
    bool seen[16] = {0};
    int count = 0;
    for (size_t i = 0; i + 13 < nib_size; i++) {
        if (nib[i] != 0xD5 || nib[i + 1] != 0xAA || nib[i + 2] != 0x96) continue;
        uint8_t sector = decode_4and4(nib[i + 7], nib[i + 8]);
        if (sector >= 16) continue;
        if (!seen[sector]) {
            seen[sector] = true;
            order[count++] = sector;
            if (count == 16) break;
        }
    }
    return count;
}

static int score_interleave(const uint8_t *order, int count, const int *pattern) {
    if (!order || !pattern || count <= 0) return 0;
    int best = 0;
    for (int shift = 0; shift < 16; shift++) {
        int matches = 0;
        for (int i = 0; i < count; i++) {
            if (order[i] == (uint8_t)pattern[(i + shift) & 15]) matches++;
        }
        if (matches > best) best = matches;
    }
    return best;
}

static bool order_is_rotation_16(const uint8_t *order, const int *pattern) {
    if (!order || !pattern) return false;
    for (int shift = 0; shift < 16; shift++) {
        bool match = true;
        for (int i = 0; i < 16; i++) {
            if (order[i] != (uint8_t)pattern[(i + shift) & 15]) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

static bool build_order_mapping_16(const uint8_t *order, int pos_for_sector[16]) {
    if (!order || !pos_for_sector) return false;
    int pos0 = -1;
    for (int i = 0; i < 16; i++) pos_for_sector[i] = -1;
    for (int i = 0; i < 16; i++) {
        uint8_t s = order[i];
        if (s >= 16) return false;
        pos_for_sector[s] = i;
        if (s == 0) pos0 = i;
    }
    if (pos0 < 0) return true;
    uint8_t rotated[16];
    for (int i = 0; i < 16; i++) {
        rotated[i] = order[(i + pos0) & 15];
    }
    for (int i = 0; i < 16; i++) pos_for_sector[i] = -1;
    for (int i = 0; i < 16; i++) {
        pos_for_sector[rotated[i]] = i;
    }
    return true;
}

static const char *guess_interleave_16(const uint8_t *order, int count) {
    if (!order || count < 4) return "";
    int score_dos = score_interleave(order, count, dos33_order);
    int score_pro = score_interleave(order, count, prodos_order);
    int threshold = (count * 3) / 4;
    if (score_dos >= threshold && score_dos >= score_pro) return "dos33";
    if (score_pro >= threshold && score_pro > score_dos) return "prodos";
    return "unknown";
}

static int guess_interleave_id_16(const uint8_t *order, int count) {
    const char *name = guess_interleave_16(order, count);
    if (strcmp(name, "dos33") == 0) return 1;
    if (strcmp(name, "prodos") == 0) return 2;
    return 0;
}

static const uint8_t *dos33_sector_ptr_layout(const uint8_t *disk, size_t disk_size,
                                              int track, int sector, dos33_layout_t layout) {
    if (!disk) return NULL;
    if (track < 0 || track >= DOS33_TRACKS) return NULL;
    if (sector < 0 || sector >= DOS33_SECTORS) return NULL;
    int phys_sector = sector;
    if (layout == DOS33_LAYOUT_DOS_ORDER) {
        phys_sector = dos33_order[sector];
    }
    size_t offset = (size_t)track * DOS33_TRACK_SIZE + (size_t)phys_sector * DOS33_SECTOR_SIZE;
    if (offset + DOS33_SECTOR_SIZE > disk_size) return NULL;
    return disk + offset;
}

static const uint8_t *dos32_sector_ptr(const uint8_t *disk, size_t disk_size,
                                       int track, int sector) {
    if (!disk) return NULL;
    if (track < 0 || track >= DOS32_TRACKS) return NULL;
    if (sector < 0 || sector >= DOS32_SECTORS) return NULL;
    size_t offset = (size_t)track * DOS32_TRACK_SIZE + (size_t)sector * DOS33_SECTOR_SIZE;
    if (offset + DOS33_SECTOR_SIZE > disk_size) return NULL;
    return disk + offset;
}

static bool dos33_validate_vtoc(const uint8_t *vtoc) {
    if (!vtoc) return false;
    uint8_t cat_track = vtoc[1];
    uint8_t cat_sector = vtoc[2];
    if (cat_track == 0) return false;
    if (cat_track >= DOS33_TRACKS || cat_sector >= DOS33_SECTORS) return false;
    if (vtoc[4] >= DOS33_TRACKS || vtoc[5] >= DOS33_SECTORS) return false;
    return true;
}

static bool dos32_validate_vtoc(const uint8_t *vtoc) {
    if (!vtoc) return false;
    uint8_t cat_track = vtoc[1];
    uint8_t cat_sector = vtoc[2];
    if (cat_track == 0) return false;
    if (cat_track >= DOS32_TRACKS || cat_sector >= DOS32_SECTORS) return false;
    if (vtoc[4] >= DOS32_TRACKS || vtoc[5] >= DOS32_SECTORS) return false;
    return true;
}

static bool dos33_detect_layout(const uint8_t *data, size_t size, dos33_layout_t *out_layout) {
    if (!data) return false;
    if (size != DOS33_DISK_SIZE) return false;

    const uint8_t *vtoc = dos33_sector_ptr_layout(data, size, 17, 0, DOS33_LAYOUT_LOGICAL);
    if (dos33_validate_vtoc(vtoc)) {
        if (out_layout) *out_layout = DOS33_LAYOUT_LOGICAL;
        return true;
    }

    vtoc = dos33_sector_ptr_layout(data, size, 17, 0, DOS33_LAYOUT_DOS_ORDER);
    if (dos33_validate_vtoc(vtoc)) {
        if (out_layout) *out_layout = DOS33_LAYOUT_DOS_ORDER;
        return true;
    }

    return false;
}

static uint16_t dos33_count_free_sectors(const uint8_t *disk, size_t disk_size, dos33_layout_t layout) {
    const uint8_t *vtoc = dos33_sector_ptr_layout(disk, disk_size, 17, 0, layout);
    if (!vtoc) return 0;
    uint16_t free_count = 0;
    for (int track = 0; track < DOS33_TRACKS; track++) {
        int base = 0x38 + track * 4;
        if (base + 4 > DOS33_SECTOR_SIZE) break;
        uint32_t bitmap = (uint32_t)vtoc[base] |
                          ((uint32_t)vtoc[base + 1] << 8) |
                          ((uint32_t)vtoc[base + 2] << 16) |
                          ((uint32_t)vtoc[base + 3] << 24);
        for (int sector = 0; sector < DOS33_SECTORS; sector++) {
            if (bitmap & (1u << sector)) free_count++;
        }
    }
    return free_count;
}

static uint16_t dos32_count_free_sectors(const uint8_t *disk, size_t disk_size) {
    const uint8_t *vtoc = dos32_sector_ptr(disk, disk_size, 17, 0);
    if (!vtoc) return 0;
    uint16_t free_count = 0;
    for (int track = 0; track < DOS32_TRACKS; track++) {
        int base = 0x38 + track * 4;
        if (base + 4 > DOS33_SECTOR_SIZE) break;
        uint32_t bitmap = (uint32_t)vtoc[base] |
                          ((uint32_t)vtoc[base + 1] << 8) |
                          ((uint32_t)vtoc[base + 2] << 16) |
                          ((uint32_t)vtoc[base + 3] << 24);
        for (int sector = 0; sector < DOS32_SECTORS; sector++) {
            if (bitmap & (1u << sector)) free_count++;
        }
    }
    return free_count;
}

static bool is_dos32_image(const uint8_t *data, size_t size) {
    if (!data) return false;
    if (size != DOS32_DISK_SIZE) return false;
    const uint8_t *vtoc = dos32_sector_ptr(data, size, 17, 0);
    return dos32_validate_vtoc(vtoc);
}

static void dos33_map_free(struct dos33_map *map) {
    if (!map) return;
    free(map->entries);
    map->entries = NULL;
    map->count = 0;
}

static bool parse_u8_auto(const char *s, uint8_t *out) {
    if (!s || !out) return false;
    char *end = NULL;
    unsigned long v = strtoul(s, &end, 0);
    if (!end || *end != '\0' || v > 0xFF) return false;
    *out = (uint8_t)v;
    return true;
}

static bool parse_u16_auto(const char *s, uint16_t *out) {
    if (!s || !out) return false;
    char *end = NULL;
    unsigned long v = strtoul(s, &end, 0);
    if (!end || *end != '\0' || v > 0xFFFF) return false;
    *out = (uint16_t)v;
    return true;
}

static const struct dos33_map_entry *dos33_map_find(const struct dos33_map *map, const char *name) {
    if (!map || !name || map->count == 0) return NULL;
    char upper[32];
    size_t len = strlen(name);
    if (len >= sizeof(upper)) len = sizeof(upper) - 1;
    memcpy(upper, name, len);
    upper[len] = '\0';
    upper_ascii(upper);

    for (size_t i = 0; i < map->count; i++) {
        if (strcmp(map->entries[i].dos_name, upper) == 0) {
            return &map->entries[i];
        }
    }
    return NULL;
}

static int dos33_map_load(const char *path, struct dos33_map *map) {
    if (!map) return -1;
    map->entries = NULL;
    map->count = 0;
    if (!path || !*path) return 0;

    FILE *f = fopen(path, "r");
    if (!f) return -1;

    char line[512];
    while (fgets(line, sizeof(line), f)) {
        char *cur = trim_ws(line);
        if (*cur == '\0' || *cur == '#' || *cur == ';') continue;

        char *fields[4] = {0};
        int field_count = 0;
        fields[field_count++] = cur;
        for (char *p = cur; *p && field_count < 4; p++) {
            if (*p == ',') {
                *p = '\0';
                fields[field_count++] = p + 1;
            }
        }

        for (int i = 0; i < field_count; i++) {
            fields[i] = trim_ws(fields[i]);
        }

        if (!fields[0] || fields[0][0] == '\0') continue;

        struct dos33_map_entry entry;
        memset(&entry, 0, sizeof(entry));
        strncpy(entry.dos_name, fields[0], sizeof(entry.dos_name) - 1);
        upper_ascii(entry.dos_name);

        if (field_count > 1 && fields[1] && fields[1][0]) {
            strncpy(entry.prodos_name, fields[1], sizeof(entry.prodos_name) - 1);
        }

        if (field_count > 2 && fields[2] && fields[2][0]) {
            if (!parse_u8_auto(fields[2], &entry.type)) {
                fclose(f);
                dos33_map_free(map);
                return -1;
            }
            entry.has_type = true;
        }
        if (field_count > 3 && fields[3] && fields[3][0]) {
            if (!parse_u16_auto(fields[3], &entry.aux)) {
                fclose(f);
                dos33_map_free(map);
                return -1;
            }
            entry.has_aux = true;
        }

        struct dos33_map_entry *next = realloc(map->entries, (map->count + 1) * sizeof(*map->entries));
        if (!next) {
            fclose(f);
            dos33_map_free(map);
            return -1;
        }
        map->entries = next;
        map->entries[map->count++] = entry;
    }

    fclose(f);
    return 0;
}



/* Opus 5.6 audit (v3.0.1): DOS 3.x -> ProDOS conversion used to append a
 * NAPS-style "#TTAAAA" suffix, producing names such as HELLO#060800 that
 * ProDOS cannot store (and that libdisk rejects).  The ProDOS name is now the
 * DOS name made legal: upper case, letters/digits/'.' only (anything else
 * becomes '.'), starting with a letter, at most 15 characters.  The DOS type
 * and load address go into the ProDOS file_type and aux_type fields, which
 * the caller already sets.  A name that collides with an earlier one gets a
 * ".n" suffix. */
static int dos_prodos_name(struct dos33_convert_ctx *c, const char *base,
                           char *out, size_t out_size) {
    char name[16];
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)base; *p && n < 15; p++) {
        unsigned char ch = *p;
        if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 'a' + 'A');
        if (!((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '.')) ch = '.';
        name[n++] = (char)ch;
    }
    name[n] = '\0';
    if (n == 0) snprintf(name, sizeof(name), "FILE");
    else if (!(name[0] >= 'A' && name[0] <= 'Z')) {
        if (n < 15) {
            memmove(name + 1, name, n + 1);
            n++;
        } else {
            name[14] = '\0';
            n = 14;
        }
        name[0] = 'A';
    }
    char candidate[16];
    snprintf(candidate, sizeof(candidate), "%s", name);
    for (unsigned suffix = 1; suffix < 1000; suffix++) {
        bool clash = false;
        for (size_t i = 0; i < c->used_count; i++) {
            if (strcmp(c->used[i], candidate) == 0) { clash = true; break; }
        }
        if (!clash) {
            if (c->used_count < 256) {
                snprintf(c->used[c->used_count++], 16, "%s", candidate);
            }
            snprintf(out, out_size, "%s", candidate);
            return 0;
        }
        char tail[8];
        snprintf(tail, sizeof(tail), ".%u", suffix);
        size_t tl = strlen(tail);
        size_t keep = strlen(name);
        if (keep + tl > 15) keep = 15 - tl;
        snprintf(candidate, sizeof(candidate), "%.*s%s", (int)keep, name, tail);
    }
    fprintf(stderr, "DOS convert: cannot make a unique ProDOS name for '%s'\n", base);
    return -1;
}

static int dos33_convert_cb(const struct dos33_entry *entry, void *vctx) {
    struct dos33_convert_ctx *c = (struct dos33_convert_ctx *)vctx;
    if (!entry || !c || c->failed) return 1;

    uint8_t *file_data = NULL;
    size_t file_size = 0;
    uint16_t load_addr = 0;
    if (dos33_extract_file(c->disk_data, c->disk_size, c->layout,
                           entry, &file_data, &file_size, &load_addr) < 0) {
        c->failed = 1;
        return 1;
    }

    const struct dos33_map_entry *map_entry = dos33_map_find(c->map, entry->name);
    uint8_t prodos_type = dos33_type_to_prodos(entry->type_char);
    uint16_t aux = load_addr;

    if (map_entry) {
        if (map_entry->has_type) prodos_type = map_entry->type;
        if (map_entry->has_aux) aux = map_entry->aux;
    }

    const char *base_name = entry->name;
    if (map_entry && map_entry->prodos_name[0]) {
        base_name = map_entry->prodos_name;
    }

    char safe_base[64];
    sanitize_filename(base_name, safe_base, sizeof(safe_base));
    if (safe_base[0] == '\0') {
        strncpy(safe_base, "FILE", sizeof(safe_base) - 1);
        safe_base[sizeof(safe_base) - 1] = '\0';
    }

    char out_name[16];
    if (dos_prodos_name(c, safe_base, out_name, sizeof(out_name)) < 0) {
        free(file_data);
        c->failed = 1;
        return 1;
    }

    int res = libdisk_add_file(c->out_disk, out_name, file_data, file_size, prodos_type, aux);
    free(file_data);
    if (res < 0) {
        c->failed = 1;
        return 1;
    }
    return 0;
}

static int dos32_convert_cb(const struct dos33_entry *entry, void *vctx) {
    struct dos33_convert_ctx *c = (struct dos33_convert_ctx *)vctx;
    if (!entry || !c || c->failed) return 1;

    uint8_t *file_data = NULL;
    size_t file_size = 0;
    uint16_t load_addr = 0;
    if (dos32_extract_file(c->disk_data, c->disk_size,
                           entry, &file_data, &file_size, &load_addr) < 0) {
        c->failed = 1;
        return 1;
    }

    const struct dos33_map_entry *map_entry = dos33_map_find(c->map, entry->name);
    uint8_t prodos_type = dos33_type_to_prodos(entry->type_char);
    uint16_t aux = load_addr;

    if (map_entry) {
        if (map_entry->has_type) prodos_type = map_entry->type;
        if (map_entry->has_aux) aux = map_entry->aux;
    }

    const char *base_name = entry->name;
    if (map_entry && map_entry->prodos_name[0]) {
        base_name = map_entry->prodos_name;
    }

    char safe_base[64];
    sanitize_filename(base_name, safe_base, sizeof(safe_base));
    if (safe_base[0] == '\0') {
        strncpy(safe_base, "FILE", sizeof(safe_base) - 1);
        safe_base[sizeof(safe_base) - 1] = '\0';
    }

    char out_name[16];
    if (dos_prodos_name(c, safe_base, out_name, sizeof(out_name)) < 0) {
        free(file_data);
        c->failed = 1;
        return 1;
    }

    int res = libdisk_add_file(c->out_disk, out_name, file_data, file_size, prodos_type, aux);
    free(file_data);
    if (res < 0) {
        c->failed = 1;
        return 1;
    }
    return 0;
}

static int dos33_extract_to_prodos_data(const uint8_t *disk_data, size_t disk_size,
                                        const char *output_path,
                                        const char *volume, const char *map_path) {
    if (!disk_data || !output_path) return -1;
    dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
    if (!dos33_detect_layout(disk_data, disk_size, &layout)) {
        return -1;
    }

    const char *vol_name = (volume && *volume) ? volume : "DOS33";
    disk_image_t *out_disk = libdisk_create(SIZE_140K, vol_name);
    if (!out_disk) return -1;

    struct dos33_map map = {0};
    if (dos33_map_load(map_path, &map) < 0) {
        libdisk_free(out_disk);
        return -1;
    }

    struct dos33_convert_ctx ctx = {0};
    ctx.disk_data = disk_data;
    ctx.disk_size = disk_size;
    ctx.layout = layout;
    ctx.out_disk = out_disk;
    ctx.map = &map;
    ctx.failed = 0;

    if (dos33_list_catalog(disk_data, disk_size, layout, dos33_convert_cb, &ctx) < 0 || ctx.failed) {
        dos33_map_free(&map);
        libdisk_free(out_disk);
        return -1;
    }

    int save_res = save_disk(out_disk, output_path);
    libdisk_free(out_disk);
    dos33_map_free(&map);
    if (save_res < 0) return -1;
    return 0;
}

static int dos32_extract_to_prodos_data(const uint8_t *disk_data, size_t disk_size,
                                        const char *output_path,
                                        const char *volume, const char *map_path) {
    if (!disk_data || !output_path) return -1;
    if (!is_dos32_image(disk_data, disk_size)) {
        return -1;
    }

    const char *vol_name = (volume && *volume) ? volume : "DOS32";
    disk_image_t *out_disk = libdisk_create(SIZE_140K, vol_name);
    if (!out_disk) return -1;

    struct dos33_map map = {0};
    if (dos33_map_load(map_path, &map) < 0) {
        libdisk_free(out_disk);
        return -1;
    }

    struct dos33_convert_ctx ctx = {0};
    ctx.disk_data = disk_data;
    ctx.disk_size = disk_size;
    ctx.out_disk = out_disk;
    ctx.map = &map;
    ctx.failed = 0;

    if (dos32_list_catalog(disk_data, disk_size, dos32_convert_cb, &ctx) < 0 || ctx.failed) {
        dos33_map_free(&map);
        libdisk_free(out_disk);
        return -1;
    }

    int save_res = save_disk(out_disk, output_path);
    libdisk_free(out_disk);
    dos33_map_free(&map);
    if (save_res < 0) return -1;
    return 0;
}

static char dos33_type_char(uint8_t type_byte) {
    switch (type_byte) {
        case 0x00: return 'T';
        case 0x01: return 'I';
        case 0x02: return 'A';
        case 0x04: return 'B';
        case 0x08: return 'S';
        case 0x10: return 'R';
        case 0x20: return 'a';
        case 0x40: return 'b';
        default: return '?';
    }
}

static uint8_t dos33_type_to_prodos(char type_char) {
    switch (type_char) {
        case 'T': return 0x04;
        case 'I': return 0xFA;
        case 'A': return 0xFC;
        case 'B': return 0x06;
        case 'S': return 0xFF;
        case 'R': return 0xFE;
        default: return 0x00;
    }
}

static void dos33_decode_name(const uint8_t *raw, char *out, size_t out_size) {
    if (!raw || !out || out_size == 0) return;
    size_t len = 0;
    for (size_t i = 0; i < 30 && len < out_size - 1; i++) {
        char c = (char)(raw[i] & 0x7F);
        out[len++] = c;
    }
    out[len] = '\0';
    while (len > 0 && out[len - 1] == ' ') {
        out[len - 1] = '\0';
        len--;
    }
}

static bool dos33_name_matches(const char *a, const char *b) {
    if (!a || !b) return false;
    char na[32];
    char nb[32];
    size_t la = strlen(a);
    size_t lb = strlen(b);
    if (la >= sizeof(na)) la = sizeof(na) - 1;
    if (lb >= sizeof(nb)) lb = sizeof(nb) - 1;
    for (size_t i = 0; i < la; i++) {
        char c = a[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        na[i] = c;
    }
    na[la] = '\0';
    for (size_t i = 0; i < lb; i++) {
        char c = b[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        nb[i] = c;
    }
    nb[lb] = '\0';
    return strcmp(na, nb) == 0;
}

static int dos33_list_catalog(const uint8_t *disk, size_t disk_size, dos33_layout_t layout,
                              dos33_entry_cb cb, void *ctx) {
    if (!disk || !cb) return -1;
    if (disk_size < DOS33_DISK_SIZE) return -1;

    bool visited[DOS33_TRACKS][DOS33_SECTORS] = {{0}};
    const uint8_t *vtoc = dos33_sector_ptr_layout(disk, disk_size, 17, 0, layout);
    if (!vtoc) return -1;
    uint8_t cat_track = vtoc[1];
    uint8_t cat_sector = vtoc[2];

    while (cat_track != 0) {
        if (cat_track >= DOS33_TRACKS || cat_sector >= DOS33_SECTORS) return -1;
        if (visited[cat_track][cat_sector]) return -1;
        visited[cat_track][cat_sector] = true;

        const uint8_t *sector = dos33_sector_ptr_layout(disk, disk_size, cat_track, cat_sector, layout);
        if (!sector) return -1;
        cat_track = sector[1];
        cat_sector = sector[2];

        for (int i = 0; i < 7; i++) {
            int entry_offset = 11 + i * 35;
            const uint8_t *entry = sector + entry_offset;
            if (entry[0] == 0x00 || entry[0] == 0xFF) continue;

            struct dos33_entry ent;
            memset(&ent, 0, sizeof(ent));
            ent.ts_track = entry[0];
            ent.ts_sector = entry[1];
            ent.type_byte = entry[2] & 0x7F;
            ent.locked = (entry[2] & 0x80) != 0;
            ent.type_char = dos33_type_char(ent.type_byte);
            dos33_decode_name(entry + 3, ent.name, sizeof(ent.name));
            ent.sectors = (uint16_t)entry[33] | ((uint16_t)entry[34] << 8);

            if (cb(&ent, ctx) != 0) return 0;
        }
    }
    return 0;
}

static int dos32_list_catalog(const uint8_t *disk, size_t disk_size, dos33_entry_cb cb, void *ctx) {
    if (!disk || !cb) return -1;
    if (disk_size < DOS32_DISK_SIZE) return -1;

    bool visited[DOS32_TRACKS][DOS32_SECTORS] = {{0}};
    const uint8_t *vtoc = dos32_sector_ptr(disk, disk_size, 17, 0);
    if (!vtoc) return -1;
    uint8_t cat_track = vtoc[1];
    uint8_t cat_sector = vtoc[2];

    while (cat_track != 0) {
        if (cat_track >= DOS32_TRACKS || cat_sector >= DOS32_SECTORS) return -1;
        if (visited[cat_track][cat_sector]) return -1;
        visited[cat_track][cat_sector] = true;

        const uint8_t *sector = dos32_sector_ptr(disk, disk_size, cat_track, cat_sector);
        if (!sector) return -1;
        cat_track = sector[1];
        cat_sector = sector[2];

        for (int i = 0; i < 7; i++) {
            int entry_offset = 11 + i * 35;
            const uint8_t *entry = sector + entry_offset;
            if (entry[0] == 0x00 || entry[0] == 0xFF) continue;

            struct dos33_entry ent;
            memset(&ent, 0, sizeof(ent));
            ent.ts_track = entry[0];
            ent.ts_sector = entry[1];
            ent.type_byte = entry[2] & 0x7F;
            ent.locked = (entry[2] & 0x80) != 0;
            ent.type_char = dos33_type_char(ent.type_byte);
            dos33_decode_name(entry + 3, ent.name, sizeof(ent.name));
            ent.sectors = (uint16_t)entry[33] | ((uint16_t)entry[34] << 8);

            if (cb(&ent, ctx) != 0) return 0;
        }
    }
    return 0;
}

static int dos33_extract_file(const uint8_t *disk, size_t disk_size, dos33_layout_t layout,
                              const struct dos33_entry *ent,
                              uint8_t **out_data, size_t *out_size,
                              uint16_t *out_load_addr) {
    if (!disk || !ent || !out_data || !out_size) return -1;
    if (disk_size < DOS33_DISK_SIZE) return -1;

    uint8_t ts_track = ent->ts_track;
    uint8_t ts_sector = ent->ts_sector;
    bool visited[DOS33_TRACKS][DOS33_SECTORS] = {{0}};

    uint8_t *buffer = NULL;
    size_t len = 0;
    size_t cap = 0;
    uint16_t load_addr = 0;
    uint16_t length = 0;
    bool has_length = false;
    bool first_data = true;

    while (ts_track != 0) {
        if (ts_track >= DOS33_TRACKS || ts_sector >= DOS33_SECTORS) {
            free(buffer);
            return -1;
        }
        if (visited[ts_track][ts_sector]) {
            free(buffer);
            return -1;
        }
        visited[ts_track][ts_sector] = true;

        const uint8_t *ts_list = dos33_sector_ptr_layout(disk, disk_size, ts_track, ts_sector, layout);
        if (!ts_list) {
            free(buffer);
            return -1;
        }
        ts_track = ts_list[1];
        ts_sector = ts_list[2];

        for (int i = 0; i < 122; i++) {
            int pair_offset = 12 + i * 2;
            uint8_t data_track = ts_list[pair_offset];
            uint8_t data_sector = ts_list[pair_offset + 1];
            if (data_track == 0) break;

            const uint8_t *sector = dos33_sector_ptr_layout(disk, disk_size, data_track, data_sector, layout);
            if (!sector) {
                free(buffer);
                return -1;
            }

            const uint8_t *payload = sector;
            size_t payload_len = DOS33_SECTOR_SIZE;
            if (ent->type_char == 'B' && first_data) {
                load_addr = (uint16_t)sector[0] | ((uint16_t)sector[1] << 8);
                length = (uint16_t)sector[2] | ((uint16_t)sector[3] << 8);
                has_length = true;
                payload = sector + 4;
                payload_len = DOS33_SECTOR_SIZE - 4;
                first_data = false;
            } else if ((ent->type_char == 'A' || ent->type_char == 'I') && first_data) {
                /* Opus 5.6 audit (v3.0.2): strip 2-byte DOS length header on BASIC files. */
                length = (uint16_t)sector[0] | ((uint16_t)sector[1] << 8);
                has_length = true;
                load_addr = (ent->type_char == 'A') ? 0x0801 : 0x0000;
                payload = sector + 2;
                payload_len = DOS33_SECTOR_SIZE - 2;
                first_data = false;
            }

            if (len + payload_len > cap) {
                size_t new_cap = cap ? cap * 2 : (ent->sectors ? (size_t)ent->sectors * DOS33_SECTOR_SIZE : 4096);
                if (new_cap < len + payload_len) new_cap = len + payload_len;
                uint8_t *next = realloc(buffer, new_cap);
                if (!next) {
                    free(buffer);
                    return -1;
                }
                buffer = next;
                cap = new_cap;
            }
            memcpy(buffer + len, payload, payload_len);
            len += payload_len;
        }
    }

    if (has_length && len > length) len = length;

    *out_data = buffer;
    *out_size = len;
    if (out_load_addr) *out_load_addr = load_addr;
    return 0;
}

static int dos32_extract_file(const uint8_t *disk, size_t disk_size,
                              const struct dos33_entry *ent,
                              uint8_t **out_data, size_t *out_size,
                              uint16_t *out_load_addr) {
    if (!disk || !ent || !out_data || !out_size) return -1;
    if (disk_size < DOS32_DISK_SIZE) return -1;

    uint8_t ts_track = ent->ts_track;
    uint8_t ts_sector = ent->ts_sector;
    bool visited[DOS32_TRACKS][DOS32_SECTORS] = {{0}};

    uint8_t *buffer = NULL;
    size_t len = 0;
    size_t cap = 0;
    uint16_t load_addr = 0;
    uint16_t length = 0;
    bool has_length = false;
    bool first_data = true;

    while (ts_track != 0) {
        if (ts_track >= DOS32_TRACKS || ts_sector >= DOS32_SECTORS) {
            free(buffer);
            return -1;
        }
        if (visited[ts_track][ts_sector]) {
            free(buffer);
            return -1;
        }
        visited[ts_track][ts_sector] = true;

        const uint8_t *ts_list = dos32_sector_ptr(disk, disk_size, ts_track, ts_sector);
        if (!ts_list) {
            free(buffer);
            return -1;
        }
        ts_track = ts_list[1];
        ts_sector = ts_list[2];

        for (int i = 0; i < 122; i++) {
            int pair_offset = 12 + i * 2;
            uint8_t data_track = ts_list[pair_offset];
            uint8_t data_sector = ts_list[pair_offset + 1];
            if (data_track == 0) break;

            const uint8_t *sector = dos32_sector_ptr(disk, disk_size, data_track, data_sector);
            if (!sector) {
                free(buffer);
                return -1;
            }

            const uint8_t *payload = sector;
            size_t payload_len = DOS33_SECTOR_SIZE;
            if (ent->type_char == 'B' && first_data) {
                load_addr = (uint16_t)sector[0] | ((uint16_t)sector[1] << 8);
                length = (uint16_t)sector[2] | ((uint16_t)sector[3] << 8);
                has_length = true;
                payload = sector + 4;
                payload_len = DOS33_SECTOR_SIZE - 4;
                first_data = false;
            } else if ((ent->type_char == 'A' || ent->type_char == 'I') && first_data) {
                /* Opus 5.6 audit (v3.0.2): strip 2-byte DOS length header on BASIC files. */
                length = (uint16_t)sector[0] | ((uint16_t)sector[1] << 8);
                has_length = true;
                load_addr = (ent->type_char == 'A') ? 0x0801 : 0x0000;
                payload = sector + 2;
                payload_len = DOS33_SECTOR_SIZE - 2;
                first_data = false;
            }

            if (len + payload_len > cap) {
                size_t new_cap = cap ? cap * 2 : (ent->sectors ? (size_t)ent->sectors * DOS33_SECTOR_SIZE : 4096);
                if (new_cap < len + payload_len) new_cap = len + payload_len;
                uint8_t *next = realloc(buffer, new_cap);
                if (!next) {
                    free(buffer);
                    return -1;
                }
                buffer = next;
                cap = new_cap;
            }
            memcpy(buffer + len, payload, payload_len);
            len += payload_len;
        }
    }

    if (has_length && len > length) len = length;

    *out_data = buffer;
    *out_size = len;
    if (out_load_addr) *out_load_addr = load_addr;
    return 0;
}

static int dos33_list_cb(const struct dos33_entry *ent, void *ctx) {
    struct dos33_list_ctx *lc = (struct dos33_list_ctx *)ctx;
    if (!ent || !lc) return 1;
    if (lc->long_format) {
        printf("%c %c %5u %s\n",
               ent->type_char,
               ent->locked ? 'L' : ' ',
               ent->sectors,
               ent->name);
    } else {
        printf("%s\n", ent->name);
    }
    return 0;
}

static int dos33_find_cb(const struct dos33_entry *ent, void *ctx);
static int dos33_extract_all_cb(const struct dos33_entry *ent, void *ctx);

static int dos33_list_raw(const uint8_t *data, size_t size, dos33_layout_t layout,
                          const char *name, bool long_format) {
    struct dos33_list_ctx lc = {0};
    lc.long_format = long_format;
    if (name && *name) {
        struct dos33_entry ent;
        memset(&ent, 0, sizeof(ent));
        struct dos33_find_ctx fc = {0};
        fc.name = name;
        fc.out = &ent;
        if (dos33_list_catalog(data, size, layout, dos33_find_cb, &fc) < 0) return -1;
        if (!fc.found) return -2;
        dos33_list_cb(&ent, &lc);
        return 0;
    }
    if (dos33_list_catalog(data, size, layout, dos33_list_cb, &lc) < 0) return -1;
    return 0;
}

static int dos33_extract_raw(const uint8_t *data, size_t size, dos33_layout_t layout,
                             const char *name, const char *output) {
    if (!name || !*name || !output || !*output) return -1;

    struct dos33_entry ent;
    memset(&ent, 0, sizeof(ent));
    struct dos33_find_ctx fc = {0};
    fc.name = name;
    fc.out = &ent;
    if (dos33_list_catalog(data, size, layout, dos33_find_cb, &fc) < 0) return -1;
    if (!fc.found) return -2;

    uint8_t *file_data = NULL;
    size_t file_size = 0;
    if (dos33_extract_file(data, size, layout, &ent, &file_data, &file_size, NULL) < 0) {
        return -1;
    }
    if (write_file(output, file_data, file_size) < 0) {
        free(file_data);
        return -1;
    }
    free(file_data);
    return 0;
}

static int dos33_extract_all_raw(const uint8_t *data, size_t size, dos33_layout_t layout,
                                 const char *out_dir, bool write_meta) {
    struct dos33_extract_ctx ec = {0};
    ec.disk = data;
    ec.disk_size = size;
    ec.layout = layout;
    ec.out_dir = out_dir;
    ec.write_meta = write_meta;
    if (dos33_list_catalog(data, size, layout, dos33_extract_all_cb, &ec) < 0 || ec.failed) return -1;
    return 0;
}

static int dos32_list_raw(const uint8_t *data, size_t size,
                          const char *name, bool long_format) {
    struct dos33_list_ctx lc = {0};
    lc.long_format = long_format;
    if (name && *name) {
        struct dos33_entry ent;
        memset(&ent, 0, sizeof(ent));
        struct dos33_find_ctx fc = {0};
        fc.name = name;
        fc.out = &ent;
        if (dos32_list_catalog(data, size, dos33_find_cb, &fc) < 0) return -1;
        if (!fc.found) return -2;
        dos33_list_cb(&ent, &lc);
        return 0;
    }
    if (dos32_list_catalog(data, size, dos33_list_cb, &lc) < 0) return -1;
    return 0;
}

static int dos32_extract_raw(const uint8_t *data, size_t size,
                             const char *name, const char *output) {
    if (!name || !*name || !output || !*output) return -1;

    struct dos33_entry ent;
    memset(&ent, 0, sizeof(ent));
    struct dos33_find_ctx fc = {0};
    fc.name = name;
    fc.out = &ent;
    if (dos32_list_catalog(data, size, dos33_find_cb, &fc) < 0) return -1;
    if (!fc.found) return -2;

    uint8_t *file_data = NULL;
    size_t file_size = 0;
    if (dos32_extract_file(data, size, &ent, &file_data, &file_size, NULL) < 0) {
        return -1;
    }
    if (write_file(output, file_data, file_size) < 0) {
        free(file_data);
        return -1;
    }
    free(file_data);
    return 0;
}

static int dos32_extract_all_raw(const uint8_t *data, size_t size,
                                 const char *out_dir, bool write_meta) {
    struct dos33_extract_ctx ec = {0};
    ec.disk = data;
    ec.disk_size = size;
    ec.out_dir = out_dir;
    ec.write_meta = write_meta;
    if (dos32_list_catalog(data, size, dos32_extract_all_cb, &ec) < 0 || ec.failed) return -1;
    return 0;
}

static int dos33_find_cb(const struct dos33_entry *ent, void *ctx) {
    struct dos33_find_ctx *fc = (struct dos33_find_ctx *)ctx;
    if (!fc || !ent) return 1;
    if (dos33_name_matches(ent->name, fc->name)) {
        if (fc->out) *fc->out = *ent;
        fc->found = true;
        return 1;
    }
    return 0;
}

static int dos33_extract_all_cb(const struct dos33_entry *ent, void *ctx) {
    struct dos33_extract_ctx *ecx = (struct dos33_extract_ctx *)ctx;
    if (!ent || !ecx || ecx->failed) return 1;

    uint8_t *file_data = NULL;
    size_t file_size = 0;
    uint16_t load_addr = 0;
    if (dos33_extract_file(ecx->disk, ecx->disk_size, ecx->layout,
                           ent, &file_data, &file_size, &load_addr) < 0) {
        ecx->failed = 1;
        return 1;
    }

    char safe_name[64];
    sanitize_filename(ent->name, safe_name, sizeof(safe_name));
    uint8_t prodos_type = dos33_type_to_prodos(ent->type_char);
    char out_name[96];
    snprintf(out_name, sizeof(out_name), "%s#%02X%04X", safe_name, prodos_type, load_addr);

    char out_path[PATH_BUF_SIZE];
    join_path(ecx->out_dir, out_name, out_path, sizeof(out_path));
    if (write_file(out_path, file_data, file_size) < 0) {
        free(file_data);
        ecx->failed = 1;
        return 1;
    }
    free(file_data);

    if (ecx->write_meta) {
        char meta_path[PATH_BUF_SIZE];
        if (snprintf(meta_path, sizeof(meta_path), "%s.meta", out_path) >= (int)sizeof(meta_path)) {
            ecx->failed = 1;
            return 1;
        }
        FILE *f = fopen(meta_path, "w");
        if (!f) {
            ecx->failed = 1;
            return 1;
        }
        fprintf(f, "name=%s\n", ent->name);
        fprintf(f, "type=%c\n", ent->type_char);
        fprintf(f, "locked=%s\n", ent->locked ? "yes" : "no");
        fprintf(f, "sectors=%u\n", ent->sectors);
        fclose(f);
    }
    return 0;
}

static int dos32_extract_all_cb(const struct dos33_entry *ent, void *ctx) {
    struct dos33_extract_ctx *ecx = (struct dos33_extract_ctx *)ctx;
    if (!ent || !ecx || ecx->failed) return 1;

    uint8_t *file_data = NULL;
    size_t file_size = 0;
    uint16_t load_addr = 0;
    if (dos32_extract_file(ecx->disk, ecx->disk_size,
                           ent, &file_data, &file_size, &load_addr) < 0) {
        ecx->failed = 1;
        return 1;
    }

    char safe_name[64];
    sanitize_filename(ent->name, safe_name, sizeof(safe_name));
    uint8_t prodos_type = dos33_type_to_prodos(ent->type_char);
    char out_name[96];
    snprintf(out_name, sizeof(out_name), "%s#%02X%04X", safe_name, prodos_type, load_addr);

    char out_path[PATH_BUF_SIZE];
    join_path(ecx->out_dir, out_name, out_path, sizeof(out_path));
    if (write_file(out_path, file_data, file_size) < 0) {
        free(file_data);
        ecx->failed = 1;
        return 1;
    }
    free(file_data);

    if (ecx->write_meta) {
        char meta_path[PATH_BUF_SIZE];
        if (snprintf(meta_path, sizeof(meta_path), "%s.meta", out_path) >= (int)sizeof(meta_path)) {
            ecx->failed = 1;
            return 1;
        }
        FILE *f = fopen(meta_path, "w");
        if (!f) {
            ecx->failed = 1;
            return 1;
        }
        fprintf(f, "name=%s\n", ent->name);
        fprintf(f, "type=%c\n", ent->type_char);
        fprintf(f, "locked=%s\n", ent->locked ? "yes" : "no");
        fprintf(f, "sectors=%u\n", ent->sectors);
        fclose(f);
    }
    return 0;
}

static int cmd_dos33_list(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    bool long_format = false;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "-l") == 0) long_format = true;
    }

    disk_payload_t payload = {0};
    if (!load_disk_payload(disk_path, &payload)) {
        fprintf(stderr, "Failed to read disk: %s\n", disk_path);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format == 2) {
        fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
        free_disk_payload(&payload);
        return 1;
    }
    const uint8_t *disk_data = payload.payload;
    size_t disk_size = payload.payload_size;
    dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
    if (!dos33_detect_layout(disk_data, disk_size, &layout)) {
        fprintf(stderr, "Unsupported DOS 3.3 size: %zu bytes\n", disk_size);
        free_disk_payload(&payload);
        return 1;
    }

    struct dos33_list_ctx lc = {0};
    lc.long_format = long_format;
    if (dos33_list_catalog(disk_data, disk_size, layout, dos33_list_cb, &lc) < 0) {
        fprintf(stderr, "Failed to read DOS 3.3 catalog\n");
        free_disk_payload(&payload);
        return 1;
    }

    free_disk_payload(&payload);
    return 0;
}

static int cmd_dos33_info(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    disk_payload_t payload = {0};
    if (!load_disk_payload(disk_path, &payload)) {
        fprintf(stderr, "Failed to read disk: %s\n", disk_path);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format == 2) {
        fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
        free_disk_payload(&payload);
        return 1;
    }
    const uint8_t *disk_data = payload.payload;
    size_t disk_size = payload.payload_size;
    dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
    if (!dos33_detect_layout(disk_data, disk_size, &layout)) {
        fprintf(stderr, "Not a DOS 3.3 140K image\n");
        free_disk_payload(&payload);
        return 1;
    }
    const uint8_t *vtoc = dos33_sector_ptr_layout(disk_data, disk_size, 17, 0, layout);
    if (!vtoc) {
        fprintf(stderr, "Failed to read VTOC\n");
        free_disk_payload(&payload);
        return 1;
    }
    printf("Disk: %s\n", disk_path);
    printf("Tracks: %u\n", vtoc[4] + 1);
    printf("Sectors/track: %u\n", vtoc[5] + 1);
    printf("DOS Version: %u\n", vtoc[3]);
    printf("Catalog: T%u S%u\n", vtoc[1], vtoc[2]);
    uint16_t free_sectors = (uint16_t)vtoc[0x30] | ((uint16_t)vtoc[0x31] << 8);
    uint16_t free_calc = dos33_count_free_sectors(disk_data, disk_size, layout);
    printf("Free Sectors: %u (calc %u)\n", free_sectors, free_calc);
    printf("Layout: %s\n", layout == DOS33_LAYOUT_DOS_ORDER ? "dos-order" : "logical");
    free_disk_payload(&payload);
    return 0;
}

static int cmd_dos33_convert(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    const char *out_path = argv[3];
    const char *volume = NULL;
    const char *map_path = NULL;

    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--map") == 0 && i + 1 < argc) {
            map_path = argv[++i];
            continue;
        }
        if (strcmp(argv[i], "--volume") == 0 && i + 1 < argc) {
            volume = argv[++i];
            continue;
        }
        if (!volume && argv[i][0] != '-') {
            volume = argv[i];
            continue;
        }
        fprintf(stderr, "Unknown argument: %s\n", argv[i]);
        return 1;
    }

    disk_payload_t payload = {0};
    if (!load_disk_payload(disk_path, &payload)) {
        fprintf(stderr, "Failed to read disk: %s\n", disk_path);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format == 2) {
        fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
        free_disk_payload(&payload);
        return 1;
    }
    if (dos33_extract_to_prodos_data(payload.payload, payload.payload_size, out_path, volume, map_path) < 0) {
        fprintf(stderr, "DOS 3.3 convert failed\n");
        free_disk_payload(&payload);
        return 1;
    }
    free_disk_payload(&payload);
    return 0;
}

static int cmd_dos33_extract(int argc, char *argv[]) {
    if (argc < 5) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    const char *name = argv[3];
    const char *output = argv[4];

    disk_payload_t payload = {0};
    if (!load_disk_payload(disk_path, &payload)) {
        fprintf(stderr, "Failed to read disk: %s\n", disk_path);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format == 2) {
        fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
        free_disk_payload(&payload);
        return 1;
    }
    const uint8_t *disk_data = payload.payload;
    size_t disk_size = payload.payload_size;
    dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
    if (!dos33_detect_layout(disk_data, disk_size, &layout)) {
        fprintf(stderr, "Unsupported DOS 3.3 size: %zu bytes\n", disk_size);
        free_disk_payload(&payload);
        return 1;
    }

    struct dos33_entry found;
    memset(&found, 0, sizeof(found));
    struct dos33_find_ctx fc = {0};
    fc.name = name;
    fc.out = &found;

    if (dos33_list_catalog(disk_data, disk_size, layout, dos33_find_cb, &fc) < 0) {
        fprintf(stderr, "Failed to read DOS 3.3 catalog\n");
        free_disk_payload(&payload);
        return 1;
    }
    if (!fc.found) {
        fprintf(stderr, "File not found: %s\n", name);
        free_disk_payload(&payload);
        return 1;
    }

    uint8_t *file_data = NULL;
    size_t file_size = 0;
    if (dos33_extract_file(disk_data, disk_size, layout, &found, &file_data, &file_size, NULL) < 0) {
        fprintf(stderr, "Failed to extract file\n");
        free_disk_payload(&payload);
        return 1;
    }

    if (write_file(output, file_data, file_size) < 0) {
        fprintf(stderr, "Failed to write %s\n", output);
        free(file_data);
        free_disk_payload(&payload);
        return 1;
    }

    free(file_data);
    free_disk_payload(&payload);
    return 0;
}

static int cmd_dos33_extract_all(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    const char *out_dir = argv[3];
    bool write_meta = false;
    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--meta") == 0) write_meta = true;
    }

    disk_payload_t payload = {0};
    if (!load_disk_payload(disk_path, &payload)) {
        fprintf(stderr, "Failed to read disk: %s\n", disk_path);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format == 2) {
        fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
        free_disk_payload(&payload);
        return 1;
    }
    const uint8_t *disk_data = payload.payload;
    size_t disk_size = payload.payload_size;
    dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
    if (!dos33_detect_layout(disk_data, disk_size, &layout)) {
        fprintf(stderr, "Unsupported DOS 3.3 size: %zu bytes\n", disk_size);
        free_disk_payload(&payload);
        return 1;
    }

    if (ensure_dir_recursive(out_dir) < 0) {
        fprintf(stderr, "Failed to create output directory\n");
        free_disk_payload(&payload);
        return 1;
    }

    struct dos33_extract_ctx ec = {0};
    ec.disk = disk_data;
    ec.disk_size = disk_size;
    ec.layout = layout;
    ec.out_dir = out_dir;
    ec.write_meta = write_meta;

    if (dos33_list_catalog(disk_data, disk_size, layout, dos33_extract_all_cb, &ec) < 0 || ec.failed) {
        fprintf(stderr, "Extract failed\n");
        free_disk_payload(&payload);
        return 1;
    }

    free_disk_payload(&payload);
    return 0;
}

static int cmd_dos32_info(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    disk_payload_t payload = {0};
    if (!load_disk_payload(disk_path, &payload)) {
        fprintf(stderr, "Failed to read disk: %s\n", disk_path);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format == 2) {
        fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
        free_disk_payload(&payload);
        return 1;
    }
    const uint8_t *disk_data = payload.payload;
    size_t disk_size = payload.payload_size;
    if (!is_dos32_image(disk_data, disk_size)) {
        fprintf(stderr, "Not a DOS 3.2 13-sector image\n");
        free_disk_payload(&payload);
        return 1;
    }
    const uint8_t *vtoc = dos32_sector_ptr(disk_data, disk_size, 17, 0);
    if (!vtoc) {
        fprintf(stderr, "Failed to read VTOC\n");
        free_disk_payload(&payload);
        return 1;
    }
    printf("Disk: %s\n", disk_path);
    printf("Tracks: %u\n", vtoc[4] + 1);
    printf("Sectors/track: %u\n", vtoc[5] + 1);
    printf("DOS Version: %u\n", vtoc[3]);
    printf("Catalog: T%u S%u\n", vtoc[1], vtoc[2]);
    uint16_t free_sectors = (uint16_t)vtoc[0x30] | ((uint16_t)vtoc[0x31] << 8);
    uint16_t free_calc = dos32_count_free_sectors(disk_data, disk_size);
    printf("Free Sectors: %u (calc %u)\n", free_sectors, free_calc);
    printf("Layout: logical\n");
    free_disk_payload(&payload);
    return 0;
}

static int cmd_dos32_list(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    bool long_format = false;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "-l") == 0) long_format = true;
    }

    disk_payload_t payload = {0};
    if (!load_disk_payload(disk_path, &payload)) {
        fprintf(stderr, "Failed to read disk: %s\n", disk_path);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format == 2) {
        fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
        free_disk_payload(&payload);
        return 1;
    }
    const uint8_t *disk_data = payload.payload;
    size_t disk_size = payload.payload_size;
    if (!is_dos32_image(disk_data, disk_size)) {
        fprintf(stderr, "Unsupported DOS 3.2 size: %zu bytes\n", disk_size);
        free_disk_payload(&payload);
        return 1;
    }

    struct dos33_list_ctx lc = {0};
    lc.long_format = long_format;
    if (dos32_list_catalog(disk_data, disk_size, dos33_list_cb, &lc) < 0) {
        fprintf(stderr, "Failed to read DOS 3.2 catalog\n");
        free_disk_payload(&payload);
        return 1;
    }

    free_disk_payload(&payload);
    return 0;
}

static int cmd_dos32_extract(int argc, char *argv[]) {
    if (argc < 5) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    const char *name = argv[3];
    const char *output = argv[4];

    disk_payload_t payload = {0};
    if (!load_disk_payload(disk_path, &payload)) {
        fprintf(stderr, "Failed to read disk: %s\n", disk_path);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format == 2) {
        fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
        free_disk_payload(&payload);
        return 1;
    }
    const uint8_t *disk_data = payload.payload;
    size_t disk_size = payload.payload_size;
    if (!is_dos32_image(disk_data, disk_size)) {
        fprintf(stderr, "Unsupported DOS 3.2 size: %zu bytes\n", disk_size);
        free_disk_payload(&payload);
        return 1;
    }

    struct dos33_entry found;
    memset(&found, 0, sizeof(found));
    struct dos33_find_ctx fc = {0};
    fc.name = name;
    fc.out = &found;

    if (dos32_list_catalog(disk_data, disk_size, dos33_find_cb, &fc) < 0) {
        fprintf(stderr, "Failed to read DOS 3.2 catalog\n");
        free_disk_payload(&payload);
        return 1;
    }
    if (!fc.found) {
        fprintf(stderr, "File not found: %s\n", name);
        free_disk_payload(&payload);
        return 1;
    }

    uint8_t *file_data = NULL;
    size_t file_size = 0;
    if (dos32_extract_file(disk_data, disk_size, &found, &file_data, &file_size, NULL) < 0) {
        fprintf(stderr, "Failed to extract file\n");
        free_disk_payload(&payload);
        return 1;
    }

    if (write_file(output, file_data, file_size) < 0) {
        fprintf(stderr, "Failed to write %s\n", output);
        free(file_data);
        free_disk_payload(&payload);
        return 1;
    }

    free(file_data);
    free_disk_payload(&payload);
    return 0;
}

static int cmd_dos32_extract_all(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    const char *out_dir = argv[3];
    bool write_meta = false;
    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--meta") == 0) write_meta = true;
    }

    disk_payload_t payload = {0};
    if (!load_disk_payload(disk_path, &payload)) {
        fprintf(stderr, "Failed to read disk: %s\n", disk_path);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format == 2) {
        fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
        free_disk_payload(&payload);
        return 1;
    }
    const uint8_t *disk_data = payload.payload;
    size_t disk_size = payload.payload_size;
    if (!is_dos32_image(disk_data, disk_size)) {
        fprintf(stderr, "Unsupported DOS 3.2 size: %zu bytes\n", disk_size);
        free_disk_payload(&payload);
        return 1;
    }

    if (ensure_dir_recursive(out_dir) < 0) {
        fprintf(stderr, "Failed to create output directory\n");
        free_disk_payload(&payload);
        return 1;
    }

    struct dos33_extract_ctx ec = {0};
    ec.disk = disk_data;
    ec.disk_size = disk_size;
    ec.out_dir = out_dir;
    ec.write_meta = write_meta;

    if (dos32_list_catalog(disk_data, disk_size, dos32_extract_all_cb, &ec) < 0 || ec.failed) {
        fprintf(stderr, "Extract failed\n");
        free_disk_payload(&payload);
        return 1;
    }

    free_disk_payload(&payload);
    return 0;
}

static int cmd_dos32_convert(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *disk_path = argv[2];
    const char *out_path = argv[3];
    const char *volume = NULL;
    const char *map_path = NULL;

    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--map") == 0 && i + 1 < argc) {
            map_path = argv[++i];
            continue;
        }
        if (strcmp(argv[i], "--volume") == 0 && i + 1 < argc) {
            volume = argv[++i];
            continue;
        }
        if (!volume && argv[i][0] != '-') {
            volume = argv[i];
            continue;
        }
        fprintf(stderr, "Unknown argument: %s\n", argv[i]);
        return 1;
    }

    disk_payload_t payload = {0};
    if (!load_disk_payload(disk_path, &payload)) {
        fprintf(stderr, "Failed to read disk: %s\n", disk_path);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format == 2) {
        fprintf(stderr, "2MG contains NIB data; use nib-* commands\n");
        free_disk_payload(&payload);
        return 1;
    }
    if (dos32_extract_to_prodos_data(payload.payload, payload.payload_size, out_path, volume, map_path) < 0) {
        fprintf(stderr, "DOS 3.2 convert failed\n");
        free_disk_payload(&payload);
        return 1;
    }
    free_disk_payload(&payload);
    return 0;
}

static int cmd_woz_info(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    /* AUDIT K-9 (2026-04): --force-crc-mismatch lets a known-bad image
     * through with a warning.  Default rejects non-zero CRCs that don't
     * match the file contents. */
    bool force_crc_mismatch = false;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--force-crc-mismatch") == 0) {
            force_crc_mismatch = true;
        }
    }
    disk_payload_t payload = {0};
    if (!load_disk_payload(path, &payload)) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }
    const uint8_t *data = payload.payload;
    size_t size = payload.payload_size;

    int version = 0;
    if (!woz_header_valid(data, size, &version)) {
        fprintf(stderr, "Not a WOZ image\n");
        free_disk_payload(&payload);
        return 1;
    }

    /* AUDIT K-9: verify the header CRC before trusting the image. */
    bool crc_checked = false;
    if (!woz_crc_valid(data, size, &crc_checked)) {
        if (force_crc_mismatch) {
            fprintf(stderr, "Warning: WOZ header CRC mismatch (--force-crc-mismatch given; continuing)\n");
        } else {
            uint32_t saved = size >= 12 ? read_u32_le(data + 8) : 0;
            uint32_t calc  = size > 12 ? crc32_buf(data + 12, size - 12) : 0;
            fprintf(stderr,
                "Error: WOZ header CRC mismatch (stored=0x%08X, computed=0x%08X).\n"
                "       Image may be corrupted.  Pass --force-crc-mismatch to\n"
                "       override if you know the image is intact.\n",
                saved, calc);
            free_disk_payload(&payload);
            return 1;
        }
    }

    printf("File: %s\n", path);
    printf("WOZ Version: %d\n", version);
    printf("Size: %zu bytes\n", size);
    printf("Header CRC: %s\n", crc_checked ? "verified" : "absent (not computed)");

    struct woz_chunk chunks[32];
    size_t count = 0;
    if (woz_list_chunks(data, size, chunks, 32, &count) < 0) {
        fprintf(stderr, "Failed to parse WOZ chunks\n");
        free_disk_payload(&payload);
        return 1;
    }

    printf("Chunks: %zu\n", count);
    for (size_t i = 0; i < count && i < 32; i++) {
        printf("  %s  %u bytes\n", chunks[i].id, chunks[i].size);
    }

    const struct woz_chunk *info = woz_find_chunk(chunks, count, "INFO");
    if (info && info->size >= 36) {
        const uint8_t *p = data + info->offset;
        uint8_t disk_type = p[0];
        uint8_t write_prot = p[1];
        uint8_t sync = p[2];
        uint8_t cleaned = p[3];
        char creator[33];
        copy_ascii_trim(p + 4, 32, creator, sizeof(creator));
        printf("INFO: disk_type=%u write_protected=%u sync=%u cleaned=%u creator=\"%s\"\n",
               disk_type, write_prot, sync, cleaned, creator[0] ? creator : "?");
        printf("INFO raw: ");
        print_hex_snippet(p, info->size, 16);
    }

    const struct woz_chunk *tmap = woz_find_chunk(chunks, count, "TMAP");
    const struct woz_chunk *trks = woz_find_chunk(chunks, count, "TRKS");
    if (tmap && tmap->size >= 160) {
        const uint8_t *p = data + tmap->offset;
        size_t non_ff = 0;
        uint8_t max_track = 0;
        for (size_t i = 0; i < 160 && i < tmap->size; i++) {
            if (p[i] != 0xFF) {
                non_ff++;
                if (p[i] > max_track) max_track = p[i];
            }
        }
        printf("TMAP: entries=160 non-FF=%zu max_track=%u\n", non_ff, max_track);
        printf("TMAP map[0..15]: ");
        print_hex_snippet(p, tmap->size, 16);
    }
    if (trks && trks->size >= 160) {
        const uint8_t *p = data + trks->offset;
        size_t non_ff = 0;
        for (size_t i = 0; i < 160 && i < trks->size; i++) {
            if (p[i] != 0xFF) non_ff++;
        }
        printf("TRKS: track map entries=%zu (non-FF=%zu)\n", (size_t)160, non_ff);
        printf("TRKS map[0..15]: ");
        print_hex_snippet(p, trks->size, 16);
    }

    const struct woz_chunk *meta = woz_find_chunk(chunks, count, "META");
    if (meta && meta->size > 0) {
        const uint8_t *p = data + meta->offset;
        size_t line_count = 0;
        size_t pos = 0;
        printf("META (first lines):\n");
        while (pos < meta->size && line_count < 5) {
            size_t start = pos;
            while (pos < meta->size && p[pos] != '\n') pos++;
            size_t len = pos - start;
            if (len > 0) {
                printf("  ");
                for (size_t i = 0; i < len; i++) {
                    unsigned char c = p[start + i];
                    if (c == '\r') continue;
                    if (!isprint(c)) c = '.';
                    putchar(c);
                }
                printf("\n");
                line_count++;
            }
            pos++;
        }
    }

    free_disk_payload(&payload);
    return 0;
}

static int cmd_woz_extract(int argc, char *argv[]) {
    if (argc < 5) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    const char *chunk_id = argv[3];
    const char *output = argv[4];

    disk_payload_t payload = {0};
    if (!load_disk_payload(path, &payload)) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }
    const uint8_t *data = payload.payload;
    size_t size = payload.payload_size;

    int version = 0;
    if (!woz_header_valid(data, size, &version)) {
        fprintf(stderr, "Not a WOZ image\n");
        free_disk_payload(&payload);
        return 1;
    }

    struct woz_chunk chunks[64];
    size_t count = 0;
    if (woz_list_chunks(data, size, chunks, 64, &count) < 0) {
        fprintf(stderr, "Failed to parse WOZ chunks\n");
        free_disk_payload(&payload);
        return 1;
    }

    const struct woz_chunk *chunk = woz_find_chunk(chunks, count, chunk_id);
    if (!chunk) {
        fprintf(stderr, "Chunk not found: %s\n", chunk_id);
        free_disk_payload(&payload);
        return 1;
    }

    if (write_file(output, data + chunk->offset, chunk->size) < 0) {
        fprintf(stderr, "Failed to write %s\n", output);
        free_disk_payload(&payload);
        return 1;
    }

    free_disk_payload(&payload);
    return 0;
}

static int cmd_woz_extract_track(int argc, char *argv[]) {
    if (argc < 5) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    uint32_t track = 0;
    if (!parse_u32(argv[3], &track)) {
        fprintf(stderr, "Invalid track number\n");
        return 1;
    }
    const char *output = argv[4];

    uint8_t *data = NULL;
    size_t size = 0;
    if (read_file(path, &data, &size) < 0) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }

    int version = 0;
    if (!woz_header_valid(data, size, &version)) {
        fprintf(stderr, "Not a WOZ image\n");
        free(data);
        return 1;
    }

    struct woz_chunk chunks[64];
    size_t count = 0;
    if (woz_list_chunks(data, size, chunks, 64, &count) < 0) {
        fprintf(stderr, "Failed to parse WOZ chunks\n");
        free(data);
        return 1;
    }

    const struct woz_chunk *tmap = woz_find_chunk(chunks, count, "TMAP");
    const struct woz_chunk *trks = woz_find_chunk(chunks, count, "TRKS");
    if (!tmap || !trks) {
        fprintf(stderr, "Missing TMAP/TRKS chunks\n");
        free(data);
        return 1;
    }

    if (track >= DOS33_TRACKS) {
        fprintf(stderr, "Track out of range (0..%d)\n", DOS33_TRACKS - 1);
        free(data);
        return 1;
    }

    const uint8_t *tmap_data = data + tmap->offset;
    const uint8_t *trks_data = data + trks->offset;

    size_t track_size = NIB_TRACK_SIZE;
    size_t track_count = 0;
    struct woz2_track_entry table[160];
    memset(table, 0, sizeof(table));

    if (version == 1) {
        track_count = trks->size / NIB_TRACK_SIZE;
        if (track_count == 0 || trks->size % NIB_TRACK_SIZE != 0) {
            uint8_t max_track = 0;
            for (size_t i = 0; i < 160; i++) {
                if (tmap_data[i] != 0xFF && tmap_data[i] > max_track) {
                    max_track = tmap_data[i];
                }
            }
            if (max_track > 0) {
                track_count = (size_t)max_track + 1;
                if (track_count > 0 && trks->size % track_count == 0) {
                    track_size = trks->size / track_count;
                }
            }
        }
    } else {
        if (!woz2_parse_table(trks_data, trks->size, table, 160)) {
            fprintf(stderr, "Invalid WOZ2 TRKS table\n");
            free(data);
            return 1;
        }
    }

    uint8_t *best_nibs = NULL;
    size_t best_size = 0;
    int best_score = -1;
    int best_align = 0;
    size_t best_bits = 0;

    size_t map_index = (size_t)track * 4;
    for (size_t k = 0; k < 4 && (map_index + k) < tmap->size; k++) {
        uint8_t track_id = tmap_data[map_index + k];
        if (track_id == 0xFF) continue;

        const uint8_t *track_bits = NULL;
        size_t bit_count = 0;
        size_t data_bytes = 0;

        if (version == 1) {
            if (track_id >= track_count) continue;
            size_t off = (size_t)track_id * track_size;
            if (off + track_size > trks->size) continue;
            track_bits = trks_data + off;
            data_bytes = track_size;
            bit_count = track_size * 8;
        } else {
            if (track_id >= 160) continue;
            struct woz2_track_entry ent = table[track_id];
            if (ent.block_count == 0) continue;
            size_t table_bytes = 160 * 8;
            size_t off = table_bytes + (size_t)ent.start_block * 512;
            data_bytes = (size_t)ent.block_count * 512;
            if (off + data_bytes > trks->size) continue;
            track_bits = trks_data + off;
            bit_count = ent.bit_count ? ent.bit_count : (data_bytes * 8);
            /* R7: clamp attacker-controlled bit_count to validated region
             * (see other WOZ2 sites) to prevent ~512MB alloc + OOB read. */
            if (bit_count > data_bytes * 8) bit_count = data_bytes * 8;
        }

        if (!track_bits || bit_count == 0) continue;
        size_t nib_size = 0;
        int align_offset = 0;
        int score = 0;
        uint8_t *nibs = bitstream_align_to_nibbles(track_bits, bit_count, &nib_size, &align_offset, &score);
        if (!nibs || nib_size == 0) {
            free(nibs);
            continue;
        }

        if (score > best_score) {
            free(best_nibs);
            best_nibs = nibs;
            best_size = nib_size;
            best_score = score;
            best_align = align_offset;
            best_bits = bit_count;
        } else {
            free(nibs);
        }
    }

    if (!best_nibs) {
        fprintf(stderr, "No track data found\n");
        free(data);
        return 1;
    }

    if (write_file(output, best_nibs, best_size) < 0) {
        fprintf(stderr, "Failed to write %s\n", output);
        free(best_nibs);
        free(data);
        return 1;
    }

    printf("WOZ track %u: bytes=%zu align=%d score=%d bits=%zu\n",
           track, best_size, best_align, best_score, best_bits);

    free(best_nibs);
    free(data);
    return 0;
}

static int cmd_woz_convert(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    const char *output = argv[3];
    output_order_t order_pref = ORDER_EXT;
    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--order") == 0 && i + 1 < argc) {
            const char *arg = argv[++i];
            if (strcmp(arg, "dos") == 0) order_pref = ORDER_DOS;
            else if (strcmp(arg, "prodos") == 0) order_pref = ORDER_PRODOS;
            else if (strcmp(arg, "auto") == 0) order_pref = ORDER_AUTO;
            else {
                fprintf(stderr, "Unknown order: %s\n", arg);
                return 1;
            }
            continue;
        }
        fprintf(stderr, "Unknown argument: %s\n", argv[i]);
        return 1;
    }

    disk_payload_t payload = {0};
    if (!load_disk_payload(path, &payload)) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }
    const uint8_t *data = payload.payload;
    size_t size = payload.payload_size;

    int version = 0;
    if (!woz_header_valid(data, size, &version)) {
        fprintf(stderr, "Not a WOZ image\n");
        free_disk_payload(&payload);
        return 1;
    }

    struct woz_chunk chunks[64];
    size_t count = 0;
    if (woz_list_chunks(data, size, chunks, 64, &count) < 0) {
        fprintf(stderr, "Failed to parse WOZ chunks\n");
        free_disk_payload(&payload);
        return 1;
    }

    const struct woz_chunk *tmap = woz_find_chunk(chunks, count, "TMAP");
    const struct woz_chunk *trks = woz_find_chunk(chunks, count, "TRKS");
    if (!tmap || !trks) {
        fprintf(stderr, "Missing TMAP/TRKS chunks\n");
        free_disk_payload(&payload);
        return 1;
    }

    const uint8_t *tmap_data = data + tmap->offset;
    const uint8_t *trks_data = data + trks->offset;

    size_t track_size = NIB_TRACK_SIZE;
    size_t track_count = 0;
    struct woz2_track_entry table[160];
    memset(table, 0, sizeof(table));

    if (version == 1) {
        track_count = trks->size / NIB_TRACK_SIZE;
        if (track_count == 0 || trks->size % NIB_TRACK_SIZE != 0) {
            uint8_t max_track = 0;
            for (size_t i = 0; i < 160; i++) {
                if (tmap_data[i] != 0xFF && tmap_data[i] > max_track) {
                    max_track = tmap_data[i];
                }
            }
            if (max_track > 0) {
                track_count = (size_t)max_track + 1;
                if (track_count > 0 && trks->size % track_count == 0) {
                    track_size = trks->size / track_count;
                }
            }
        }
    } else {
        if (!woz2_parse_table(trks_data, trks->size, table, 160)) {
            fprintf(stderr, "Invalid WOZ2 TRKS table\n");
            free_disk_payload(&payload);
            return 1;
        }
    }

    int total16 = 0;
    int total13 = 0;
    int checksum16 = 0;
    int checksum13 = 0;
    int align_hist16[8] = {0};
    int align_hist13[8] = {0};

    struct track_decode {
        int rec16;
        int chk16;
        int align16;
        int interleave16;
        uint8_t order16[16];
        int order16_count;
        bool present16[16];
        uint8_t sectors16[16][256];
        int rec13;
        int chk13;
        int align13;
        bool present13[13];
        uint8_t sectors13[13][256];
    };

    struct track_decode decoded[DOS33_TRACKS];
    memset(decoded, 0, sizeof(decoded));

    for (int track = 0; track < DOS33_TRACKS; track++) {
        int best16 = -1;
        int best13 = -1;
        int best16_chk = 0;
        int best13_chk = 0;
        int best16_align = 0;
        int best16_interleave = 0;
        int best13_align = 0;

        size_t map_index = (size_t)track * 4;
        for (size_t k = 0; k < 4 && (map_index + k) < tmap->size; k++) {
            uint8_t track_id = tmap_data[map_index + k];
            if (track_id == 0xFF) continue;

            const uint8_t *track_bits = NULL;
            size_t bit_count = 0;
            size_t data_bytes = 0;

            if (version == 1) {
                if (track_id >= track_count) continue;
                size_t off = (size_t)track_id * track_size;
                if (off + track_size > trks->size) continue;
                track_bits = trks_data + off;
                data_bytes = track_size;
                bit_count = track_size * 8;
            } else {
                if (track_id >= 160) continue;
                struct woz2_track_entry ent = table[track_id];
                if (ent.block_count == 0) continue;
                size_t table_bytes = 160 * 8;
                size_t off = table_bytes + (size_t)ent.start_block * 512;
                data_bytes = (size_t)ent.block_count * 512;
                if (off + data_bytes > trks->size) continue;
                track_bits = trks_data + off;
                bit_count = ent.bit_count ? ent.bit_count : (data_bytes * 8);
                /* R7: bit_count is attacker-controlled (TRKS entry +4).  The
                 * bitstream readers index bits[bit>>3] up to bit_count-1; clamp
                 * to the validated data_bytes region so a huge bit_count cannot
                 * drive a ~512MB alloc or an OOB read past the file buffer. */
                if (bit_count > data_bytes * 8) bit_count = data_bytes * 8;
            }

            if (!track_bits || bit_count == 0) continue;
            size_t nib_size = 0;
            int align_offset = 0;
            uint8_t *nibs = bitstream_align_to_nibbles(track_bits, bit_count, &nib_size, &align_offset, NULL);
            if (!nibs || nib_size == 0) {
                free(nibs);
                continue;
            }

            uint8_t tmp16[16][256];
            bool present16[16] = {0};
            int chk16 = 0;
            int rec16 = decode_track_6and2(nibs, nib_size, tmp16, present16, &chk16);
            int interleave_id = 0;
            uint8_t order_tmp[16];
            int order_count = 0;
            if (rec16 > 0) {
                order_count = extract_sector_order_6and2(nibs, nib_size, order_tmp);
                interleave_id = guess_interleave_id_16(order_tmp, order_count);
            }
            if (rec16 > best16 || (rec16 == best16 && chk16 > best16_chk)) {
                memcpy(decoded[track].sectors16, tmp16, sizeof(tmp16));
                memcpy(decoded[track].present16, present16, sizeof(present16));
                best16 = rec16;
                best16_chk = chk16;
                best16_align = align_offset;
                best16_interleave = interleave_id;
                if (order_count > 0) {
                    memcpy(decoded[track].order16, order_tmp, sizeof(order_tmp));
                    decoded[track].order16_count = order_count;
                } else {
                    decoded[track].order16_count = 0;
                }
            }

            uint8_t tmp13[13][256];
            bool present13[13] = {0};
            int chk13 = 0;
            int rec13 = decode_track_5and3(nibs, nib_size, tmp13, present13, &chk13);
            if (rec13 > best13 || (rec13 == best13 && chk13 > best13_chk)) {
                memcpy(decoded[track].sectors13, tmp13, sizeof(tmp13));
                memcpy(decoded[track].present13, present13, sizeof(present13));
                best13 = rec13;
                best13_chk = chk13;
                best13_align = align_offset;
            }

            free(nibs);
        }

        decoded[track].rec16 = best16 > 0 ? best16 : 0;
        decoded[track].chk16 = best16_chk;
        decoded[track].align16 = best16_align;
        decoded[track].interleave16 = best16_interleave;
        if (best16 <= 0) decoded[track].order16_count = 0;
        decoded[track].rec13 = best13 > 0 ? best13 : 0;
        decoded[track].chk13 = best13_chk;
        decoded[track].align13 = best13_align;
        total16 += decoded[track].rec16;
        total13 += decoded[track].rec13;
        checksum16 += decoded[track].chk16;
        checksum13 += decoded[track].chk13;
    }

    bool use13 = total13 > total16;
    const char *ext = strrchr(output, '.');
    int interleave_dos = 0;
    int interleave_pro = 0;
    if (!use13) {
        for (int track = 0; track < DOS33_TRACKS; track++) {
            if (decoded[track].interleave16 == 1) interleave_dos++;
            else if (decoded[track].interleave16 == 2) interleave_pro++;
        }
    }
    bool out_prodos = false;
    if (!use13) {
        if (order_pref == ORDER_DOS) out_prodos = false;
        else if (order_pref == ORDER_PRODOS) out_prodos = true;
        else if (order_pref == ORDER_AUTO) out_prodos = (interleave_pro > interleave_dos);
        else out_prodos = (ext && ext_matches(ext, ".po"));
    }
    if (!use13 && ext && (ext_matches(ext, ".po") || ext_matches(ext, ".dsk") || ext_matches(ext, ".do"))) {
        bool ext_prodos = ext_matches(ext, ".po");
        if (ext_prodos != out_prodos) {
            fprintf(stderr, "Warning: output order=%s but extension suggests %s\n",
                    out_prodos ? "prodos" : "dos",
                    ext_prodos ? "prodos" : "dos");
        }
    }
    size_t out_size = use13 ? DOS32_DISK_SIZE : DOS33_DISK_SIZE;
    uint8_t *out = malloc(out_size);
    if (!out) {
        free_disk_payload(&payload);
        return 1;
    }
    memset(out, 0, out_size);

    int custom_orders = 0;
    for (int track = 0; track < DOS33_TRACKS; track++) {
        if (use13) {
            if (decoded[track].rec13 > 0 && decoded[track].align13 >= 0 && decoded[track].align13 < 8) {
                align_hist13[decoded[track].align13]++;
            }
            for (int sector = 0; sector < 13; sector++) {
                if (!decoded[track].present13[sector]) continue;
                size_t off = (size_t)(track * 13 + sector) * 256;
                memcpy(out + off, decoded[track].sectors13[sector], 256);
            }
        } else {
            int pos_for_sector[16];
            bool custom = false;
            if (order_pref == ORDER_AUTO && ext && (ext_matches(ext, ".dsk") || ext_matches(ext, ".do"))) {
                if (decoded[track].order16_count == 16 &&
                    !order_is_rotation_16(decoded[track].order16, dos33_order)) {
                    if (build_order_mapping_16(decoded[track].order16, pos_for_sector)) {
                        custom = true;
                        custom_orders++;
                    }
                }
            }
            if (decoded[track].rec16 > 0 && decoded[track].align16 >= 0 && decoded[track].align16 < 8) {
                align_hist16[decoded[track].align16]++;
            }
            for (int sector = 0; sector < 16; sector++) {
                if (!decoded[track].present16[sector]) continue;
                int dest_sector = out_prodos ? prodos_order[sector] : dos33_order[sector];
                if (custom) dest_sector = pos_for_sector[sector];
                size_t off = (size_t)(track * 16 + dest_sector) * 256;
                memcpy(out + off, decoded[track].sectors16[sector], 256);
            }
        }
    }

    validate_converted_image(out, out_size, use13, out_prodos, custom_orders > 0);

    if (write_file(output, out, out_size) < 0) {
        fprintf(stderr, "Failed to write %s\n", output);
        free(out);
        free_disk_payload(&payload);
        return 1;
    }

    printf("WOZ decode: mode=%s sectors=%d checksum_ok=%d\n",
           use13 ? "13-sector" : "16-sector",
           use13 ? total13 : total16,
           use13 ? checksum13 : checksum16);
    if (!use13) {
        printf("WOZ interleave guess: dos=%d prodos=%d (order=%s)\n",
               interleave_dos, interleave_pro,
               out_prodos ? "prodos" : "dos");
        if (custom_orders > 0) {
            printf("WOZ custom order: tracks=%d\n", custom_orders);
        }
    }
    printf("WOZ align histogram (%s): ", use13 ? "13" : "16");
    for (int i = 0; i < 8; i++) {
        int hist_count = use13 ? align_hist13[i] : align_hist16[i];
        if (hist_count > 0) printf("%d:%d ", i, hist_count);
    }
    printf("\n");

    free(out);
    free_disk_payload(&payload);
    return 0;
}

static int cmd_woz_scan(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    bool verbose = false;
    const char *csv_path = NULL;
    const char *sector_csv_path = NULL;
    const char *export_dir = NULL;
    const char *export_bits_dir = NULL;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--all") == 0) {
            verbose = true;
            continue;
        }
        if (strcmp(argv[i], "--csv") == 0 && i + 1 < argc) {
            csv_path = argv[++i];
            continue;
        }
        if (strcmp(argv[i], "--sector-csv") == 0 && i + 1 < argc) {
            sector_csv_path = argv[++i];
            continue;
        }
        if (strcmp(argv[i], "--export-tracks") == 0 && i + 1 < argc) {
            export_dir = argv[++i];
            continue;
        }
        if (strcmp(argv[i], "--export-bits") == 0 && i + 1 < argc) {
            export_bits_dir = argv[++i];
            continue;
        }
        fprintf(stderr, "Unknown argument: %s\n", argv[i]);
        return 1;
    }

    uint8_t *data = NULL;
    size_t size = 0;
    if (read_file(path, &data, &size) < 0) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }

    int version = 0;
    if (!woz_header_valid(data, size, &version)) {
        fprintf(stderr, "Not a WOZ image\n");
        free(data);
        return 1;
    }

    struct woz_chunk chunks[64];
    size_t count = 0;
    if (woz_list_chunks(data, size, chunks, 64, &count) < 0) {
        fprintf(stderr, "Failed to parse WOZ chunks\n");
        free(data);
        return 1;
    }

    const struct woz_chunk *tmap = woz_find_chunk(chunks, count, "TMAP");
    const struct woz_chunk *trks = woz_find_chunk(chunks, count, "TRKS");
    if (!tmap || !trks) {
        fprintf(stderr, "Missing TMAP/TRKS chunks\n");
        free(data);
        return 1;
    }

    const uint8_t *tmap_data = data + tmap->offset;
    const uint8_t *trks_data = data + trks->offset;

    size_t track_size = NIB_TRACK_SIZE;
    size_t track_count = 0;
    struct woz2_track_entry table[160];
    memset(table, 0, sizeof(table));

    if (version == 1) {
        track_count = trks->size / NIB_TRACK_SIZE;
        if (track_count == 0 || trks->size % NIB_TRACK_SIZE != 0) {
            uint8_t max_track = 0;
            for (size_t i = 0; i < 160; i++) {
                if (tmap_data[i] != 0xFF && tmap_data[i] > max_track) {
                    max_track = tmap_data[i];
                }
            }
            if (max_track > 0) {
                track_count = (size_t)max_track + 1;
                if (track_count > 0 && trks->size % track_count == 0) {
                    track_size = trks->size / track_count;
                }
            }
        }
    } else {
        if (!woz2_parse_table(trks_data, trks->size, table, 160)) {
            fprintf(stderr, "Invalid WOZ2 TRKS table\n");
            free(data);
            return 1;
        }
    }

    struct track_scan {
        struct track_stats stats16;
        struct track_stats stats13;
        int align16;
        int align13;
        size_t bits16;
        size_t bits13;
        bool has16;
        bool has13;
        uint8_t *nibs16;
        size_t nibs16_size;
        uint8_t *nibs13;
        size_t nibs13_size;
        uint8_t *raw16;
        size_t raw16_size;
        uint8_t *raw13;
        size_t raw13_size;
    };

    struct track_scan scans[DOS33_TRACKS];
    memset(scans, 0, sizeof(scans));

    int total16 = 0;
    int total13 = 0;

    for (int track = 0; track < DOS33_TRACKS; track++) {
        struct track_stats best16;
        struct track_stats best13;
        init_track_stats(&best16);
        init_track_stats(&best13);
        int best16_align = 0;
        int best13_align = 0;
        size_t best16_bits = 0;
        size_t best13_bits = 0;
        bool has16 = false;
        bool has13 = false;

        size_t map_index = (size_t)track * 4;
        for (size_t k = 0; k < 4 && (map_index + k) < tmap->size; k++) {
            uint8_t track_id = tmap_data[map_index + k];
            if (track_id == 0xFF) continue;

            const uint8_t *track_bits = NULL;
            size_t bit_count = 0;
            size_t data_bytes = 0;

            if (version == 1) {
                if (track_id >= track_count) continue;
                size_t off = (size_t)track_id * track_size;
                if (off + track_size > trks->size) continue;
                track_bits = trks_data + off;
                data_bytes = track_size;
                bit_count = track_size * 8;
            } else {
                if (track_id >= 160) continue;
                struct woz2_track_entry ent = table[track_id];
                if (ent.block_count == 0) continue;
                size_t table_bytes = 160 * 8;
                size_t off = table_bytes + (size_t)ent.start_block * 512;
                data_bytes = (size_t)ent.block_count * 512;
                if (off + data_bytes > trks->size) continue;
                track_bits = trks_data + off;
                bit_count = ent.bit_count ? ent.bit_count : (data_bytes * 8);
                /* R7: bit_count is attacker-controlled (TRKS entry +4).  The
                 * bitstream readers index bits[bit>>3] up to bit_count-1; clamp
                 * to the validated data_bytes region so a huge bit_count cannot
                 * drive a ~512MB alloc or an OOB read past the file buffer. */
                if (bit_count > data_bytes * 8) bit_count = data_bytes * 8;
            }

            if (!track_bits || bit_count == 0) continue;
            size_t nib_size = 0;
            int align_offset = 0;
        uint8_t *nibs = bitstream_align_to_nibbles(track_bits, bit_count, &nib_size, &align_offset, NULL);
        if (!nibs || nib_size == 0) {
            free(nibs);
            continue;
        }

            struct track_stats cand16;
            struct track_stats cand13;
            analyze_track_6and2(nibs, nib_size, &cand16);
            analyze_track_5and3(nibs, nib_size, &cand13);

            if (stats_better(&cand16, has16, &best16)) {
                best16 = cand16;
                best16_align = align_offset;
                best16_bits = bit_count;
                has16 = true;
                if (export_dir || sector_csv_path || csv_path) {
                    free(scans[track].nibs16);
                    scans[track].nibs16 = malloc(nib_size);
                    if (scans[track].nibs16) {
                        memcpy(scans[track].nibs16, nibs, nib_size);
                        scans[track].nibs16_size = nib_size;
                    } else {
                        scans[track].nibs16_size = 0;
                    }
                }
                if (export_bits_dir) {
                    free(scans[track].raw16);
                    scans[track].raw16 = malloc(data_bytes);
                    if (scans[track].raw16) {
                        memcpy(scans[track].raw16, track_bits, data_bytes);
                        scans[track].raw16_size = data_bytes;
                    } else {
                        scans[track].raw16_size = 0;
                    }
                }
            }
            if (stats_better(&cand13, has13, &best13)) {
                best13 = cand13;
                best13_align = align_offset;
                best13_bits = bit_count;
                has13 = true;
                if (export_dir || sector_csv_path || csv_path) {
                    free(scans[track].nibs13);
                    scans[track].nibs13 = malloc(nib_size);
                    if (scans[track].nibs13) {
                        memcpy(scans[track].nibs13, nibs, nib_size);
                        scans[track].nibs13_size = nib_size;
                    } else {
                        scans[track].nibs13_size = 0;
                    }
                }
                if (export_bits_dir) {
                    free(scans[track].raw13);
                    scans[track].raw13 = malloc(data_bytes);
                    if (scans[track].raw13) {
                        memcpy(scans[track].raw13, track_bits, data_bytes);
                        scans[track].raw13_size = data_bytes;
                    } else {
                        scans[track].raw13_size = 0;
                    }
                }
            }

            free(nibs);
        }

        if (!has16) {
            init_track_stats(&best16);
            best16.missing_sectors = DOS33_SECTORS;
        }
        if (!has13) {
            init_track_stats(&best13);
            best13.missing_sectors = DOS32_SECTORS;
        }

        scans[track].stats16 = best16;
        scans[track].stats13 = best13;
        scans[track].align16 = best16_align;
        scans[track].align13 = best13_align;
        scans[track].bits16 = best16_bits;
        scans[track].bits13 = best13_bits;
        scans[track].has16 = has16;
        scans[track].has13 = has13;

        total16 += best16.unique_sectors;
        total13 += best13.unique_sectors;
    }

    bool use13 = total13 > total16;
    int expected = use13 ? DOS32_SECTORS : DOS33_SECTORS;
    int total_missing = 0;
    int total_dup = 0;
    int total_invalid = 0;
    int total_bad = 0;
    int total_ok = 0;
    int total_epilog = 0;
    int tracks_with_anomalies = 0;

    size_t bit_counts[DOS33_TRACKS];
    size_t bit_count_list[DOS33_TRACKS];
    size_t bit_count_total = 0;
    for (int track = 0; track < DOS33_TRACKS; track++) {
        const struct track_stats *stats = use13 ? &scans[track].stats13 : &scans[track].stats16;
        size_t bits = use13 ? scans[track].bits13 : scans[track].bits16;
        bool has = use13 ? scans[track].has13 : scans[track].has16;
        bit_counts[track] = bits;
        if (has && bits > 0) {
            bit_count_list[bit_count_total++] = bits;
        }

        total_missing += stats->missing_sectors;
        total_dup += stats->duplicate_sectors;
        total_invalid += stats->invalid_sectors;
        total_bad += stats->checksum_bad;
        total_ok += stats->checksum_ok;
        total_epilog += stats->epilog_bad;
        if (stats_has_anomaly(stats, expected)) tracks_with_anomalies++;
    }

    size_t median_bits = 0;
    if (bit_count_total > 0) {
        qsort(bit_count_list, bit_count_total, sizeof(size_t), cmp_size_t);
        median_bits = bit_count_list[bit_count_total / 2];
    }

    int short_tracks = 0;
    int long_tracks = 0;
    for (int track = 0; track < DOS33_TRACKS; track++) {
        size_t bits = bit_counts[track];
        if (median_bits == 0 || bits == 0) continue;
        uint64_t b = (uint64_t)bits;
        uint64_t med = (uint64_t)median_bits;
        if (b * 10 < med * 9) short_tracks++;
        else if (b * 10 > med * 11) long_tracks++;
    }

    FILE *csv = NULL;
    FILE *sector_csv = NULL;
    if (csv_path) {
        csv = fopen(csv_path, "w");
        if (!csv) {
            fprintf(stderr, "Failed to write CSV: %s\n", csv_path);
        } else {
            write_scan_csv_header(csv, true);
        }
    }
    if (sector_csv_path) {
        sector_csv = fopen(sector_csv_path, "w");
        if (!sector_csv) {
            fprintf(stderr, "Failed to write sector CSV: %s\n", sector_csv_path);
        } else {
            write_sector_csv_header(sector_csv);
        }
    }

    if (export_dir) {
        if (ensure_dir_recursive(export_dir) < 0) {
            fprintf(stderr, "Failed to create export dir: %s\n", export_dir);
            export_dir = NULL;
        }
    }
    if (export_bits_dir) {
        if (ensure_dir_recursive(export_bits_dir) < 0) {
            fprintf(stderr, "Failed to create export bits dir: %s\n", export_bits_dir);
            export_bits_dir = NULL;
        }
    }

    printf("WOZ scan: mode=%s sectors=%d checksum_ok=%d checksum_bad=%d missing=%d dup=%d epilog=%d invalid=%d\n",
           use13 ? "13-sector" : "16-sector",
           use13 ? total13 : total16,
           total_ok, total_bad, total_missing, total_dup, total_epilog, total_invalid);
    if (median_bits > 0) {
        printf("Track length median=%zu bits (short=%d long=%d)\n",
               median_bits, short_tracks, long_tracks);
    }
    if (tracks_with_anomalies == 0 && short_tracks == 0 && long_tracks == 0) {
        printf("Protection indicators: none detected\n");
    } else {
        printf("Protection indicators: anomalies=%d length=%d\n",
               tracks_with_anomalies, short_tracks + long_tracks);
    }

    for (int track = 0; track < DOS33_TRACKS; track++) {
        const struct track_stats *stats = use13 ? &scans[track].stats13 : &scans[track].stats16;
        size_t bits = use13 ? scans[track].bits13 : scans[track].bits16;
        const uint8_t *nibs = use13 ? scans[track].nibs13 : scans[track].nibs16;
        size_t nibs_size = use13 ? scans[track].nibs13_size : scans[track].nibs16_size;
        bool anomaly = stats_has_anomaly(stats, expected);
        const char *interleave = "";
        if (!use13 && nibs && nibs_size > 0) {
            uint8_t order[16];
            int order_count = extract_sector_order_6and2(nibs, nibs_size, order);
            interleave = guess_interleave_16(order, order_count);
        }
        const char *len_note = NULL;
        if (median_bits > 0 && bits > 0) {
            uint64_t b = (uint64_t)bits;
            uint64_t med = (uint64_t)median_bits;
            if (b * 10 < med * 9) len_note = "short";
            else if (b * 10 > med * 11) len_note = "long";
        }
        if (csv) {
            write_scan_csv_row(csv, track, stats, bits, len_note, interleave);
        }
        if (sector_csv) {
            if (use13) {
                uint8_t sector_status[13];
                scan_track_5and3_sectors(nibs, nibs_size, sector_status);
                for (int s = 0; s < 13; s++) {
                    write_sector_csv_row(sector_csv, track, s, sector_status[s]);
                }
            } else {
                uint8_t sector_status[16];
                scan_track_6and2_sectors(nibs, nibs_size, sector_status);
                for (int s = 0; s < 16; s++) {
                    write_sector_csv_row(sector_csv, track, s, sector_status[s]);
                }
            }
        }
        if (verbose || anomaly || len_note) {
            printf("Track %02d: addr=%d data=%d uniq=%d miss=%d dup=%d badcs=%d epilog=%d invalid=%d",
                   track,
                   stats->addr_fields,
                   stats->data_fields,
                   stats->unique_sectors,
                   stats->missing_sectors,
                   stats->duplicate_sectors,
                   stats->checksum_bad,
                   stats->epilog_bad,
                   stats->invalid_sectors);
            if (bits > 0) printf(" bits=%zu", bits);
            if (len_note) printf(" len=%s", len_note);
            if (interleave && interleave[0]) printf(" interleave=%s", interleave);
            printf("\n");
        }
        if (export_dir && nibs && nibs_size > 0) {
            char name[PATH_BUF_SIZE];
            snprintf(name, sizeof(name), "%s%cwoz_track_%02d.nib",
                     export_dir,
#ifdef _WIN32
                     '\\',
#else
                     '/',
#endif
                     track);
            if (write_file(name, nibs, nibs_size) < 0) {
                fprintf(stderr, "Failed to write %s\n", name);
            }
        }
        if (export_bits_dir) {
            const uint8_t *raw = use13 ? scans[track].raw13 : scans[track].raw16;
            size_t raw_size = use13 ? scans[track].raw13_size : scans[track].raw16_size;
            if (raw && raw_size > 0) {
                char name[PATH_BUF_SIZE];
                snprintf(name, sizeof(name), "%s%cwoz_track_%02d_bits.bin",
                         export_bits_dir,
#ifdef _WIN32
                         '\\',
#else
                         '/',
#endif
                         track);
                if (write_file(name, raw, raw_size) < 0) {
                    fprintf(stderr, "Failed to write %s\n", name);
                }
            }
        }
    }

    if (csv) fclose(csv);
    if (sector_csv) fclose(sector_csv);
    for (int track = 0; track < DOS33_TRACKS; track++) {
        free(scans[track].nibs16);
        free(scans[track].nibs13);
        free(scans[track].raw16);
        free(scans[track].raw13);
    }
    free(data);
    return 0;
}

static int cmd_nib_info(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    disk_payload_t payload = {0};
    if (!load_disk_payload(path, &payload)) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format != 2) {
        fprintf(stderr, "2MG contains block data; use dos/prodos commands\n");
        free_disk_payload(&payload);
        return 1;
    }

    size_t track_size = 0;
    size_t tracks = 0;
    if (!nib_get_track_size(payload.payload_size, &track_size, &tracks)) {
        fprintf(stderr, "Not a standard NIB size: %zu bytes\n", payload.payload_size);
        free_disk_payload(&payload);
        return 1;
    }
    printf("File: %s\n", path);
    printf("Tracks: %zu\n", tracks);
    printf("Track size: %zu bytes\n", track_size);
    printf("Size: %zu bytes\n", payload.payload_size);
    free_disk_payload(&payload);
    return 0;
}

static int cmd_nib_extract_track(int argc, char *argv[]) {
    if (argc < 5) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    uint32_t track = 0;
    if (!parse_u32(argv[3], &track)) {
        fprintf(stderr, "Invalid track number\n");
        return 1;
    }
    const char *output = argv[4];

    disk_payload_t payload = {0};
    if (!load_disk_payload(path, &payload)) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format != 2) {
        fprintf(stderr, "2MG contains block data; use dos/prodos commands\n");
        free_disk_payload(&payload);
        return 1;
    }
    size_t track_size = 0;
    size_t tracks = 0;
    if (!nib_get_track_size(payload.payload_size, &track_size, &tracks)) {
        fprintf(stderr, "Not a standard NIB size: %zu bytes\n", payload.payload_size);
        free_disk_payload(&payload);
        return 1;
    }
    if (track >= tracks) {
        fprintf(stderr, "Track out of range (0..%zu)\n", tracks ? tracks - 1 : 0);
        free_disk_payload(&payload);
        return 1;
    }

    const uint8_t *track_data = payload.payload + (track * track_size);
    if (write_file(output, track_data, track_size) < 0) {
        fprintf(stderr, "Failed to write %s\n", output);
        free_disk_payload(&payload);
        return 1;
    }
    free_disk_payload(&payload);
    return 0;
}

static int cmd_nib_scan(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    bool verbose = false;
    const char *csv_path = NULL;
    const char *sector_csv_path = NULL;
    const char *export_dir = NULL;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--all") == 0) {
            verbose = true;
            continue;
        }
        if (strcmp(argv[i], "--csv") == 0 && i + 1 < argc) {
            csv_path = argv[++i];
            continue;
        }
        if (strcmp(argv[i], "--sector-csv") == 0 && i + 1 < argc) {
            sector_csv_path = argv[++i];
            continue;
        }
        if (strcmp(argv[i], "--export-tracks") == 0 && i + 1 < argc) {
            export_dir = argv[++i];
            continue;
        }
        fprintf(stderr, "Unknown argument: %s\n", argv[i]);
        return 1;
    }

    disk_payload_t payload = {0};
    if (!load_disk_payload(path, &payload)) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format != 2) {
        fprintf(stderr, "2MG contains block data; use dos/prodos commands\n");
        free_disk_payload(&payload);
        return 1;
    }
    const uint8_t *data = payload.payload;
    size_t size = payload.payload_size;

    size_t track_size = 0;
    size_t tracks = 0;
    if (!nib_get_track_size(size, &track_size, &tracks)) {
        fprintf(stderr, "Not a standard NIB size: %zu bytes\n", size);
        free_disk_payload(&payload);
        return 1;
    }

    size_t track_stride = nib_track_stride(tracks);
    bool half_tracks = (track_stride == 2);
    bool quarter_tracks = (track_stride == 4);
    struct track_scan {
        struct track_stats stats16;
        struct track_stats stats13;
        bool has16;
        bool has13;
        size_t src16;
        size_t src13;
    };
    struct track_scan scans[DOS33_TRACKS];
    memset(scans, 0, sizeof(scans));

    int total16 = 0;
    int total13 = 0;

    for (int track = 0; track < DOS33_TRACKS; track++) {
        struct track_stats best16;
        struct track_stats best13;
        init_track_stats(&best16);
        init_track_stats(&best13);
        bool has16 = false;
        bool has13 = false;
        size_t best16_src = 0;
        size_t best13_src = 0;

        size_t cand_count = track_stride;
        for (size_t c = 0; c < cand_count; c++) {
            size_t src_track = (size_t)track;
            if (track_stride > 1) src_track = (size_t)track * track_stride + c;
            if (src_track >= tracks) continue;
            const uint8_t *track_data = data + (src_track * track_size);

            struct track_stats cand16;
            struct track_stats cand13;
            analyze_track_6and2(track_data, track_size, &cand16);
            analyze_track_5and3(track_data, track_size, &cand13);

            if (stats_better(&cand16, has16, &best16)) {
                best16 = cand16;
                has16 = true;
                best16_src = src_track;
            }
            if (stats_better(&cand13, has13, &best13)) {
                best13 = cand13;
                has13 = true;
                best13_src = src_track;
            }
        }

        if (!has16) {
            init_track_stats(&best16);
            best16.missing_sectors = DOS33_SECTORS;
        }
        if (!has13) {
            init_track_stats(&best13);
            best13.missing_sectors = DOS32_SECTORS;
        }

        scans[track].stats16 = best16;
        scans[track].stats13 = best13;
        scans[track].has16 = has16;
        scans[track].has13 = has13;
        scans[track].src16 = best16_src;
        scans[track].src13 = best13_src;
        total16 += best16.unique_sectors;
        total13 += best13.unique_sectors;
    }

    bool use13 = total13 > total16;
    int expected = use13 ? DOS32_SECTORS : DOS33_SECTORS;
    int total_missing = 0;
    int total_dup = 0;
    int total_invalid = 0;
    int total_bad = 0;
    int total_ok = 0;
    int total_epilog = 0;
    int tracks_with_anomalies = 0;

    for (int track = 0; track < DOS33_TRACKS; track++) {
        const struct track_stats *stats = use13 ? &scans[track].stats13 : &scans[track].stats16;
        total_missing += stats->missing_sectors;
        total_dup += stats->duplicate_sectors;
        total_invalid += stats->invalid_sectors;
        total_bad += stats->checksum_bad;
        total_ok += stats->checksum_ok;
        total_epilog += stats->epilog_bad;
        if (stats_has_anomaly(stats, expected)) tracks_with_anomalies++;
    }

    FILE *csv = NULL;
    FILE *sector_csv = NULL;
    if (csv_path) {
        csv = fopen(csv_path, "w");
        if (!csv) {
            fprintf(stderr, "Failed to write CSV: %s\n", csv_path);
        } else {
            write_scan_csv_header(csv, false);
        }
    }
    if (sector_csv_path) {
        sector_csv = fopen(sector_csv_path, "w");
        if (!sector_csv) {
            fprintf(stderr, "Failed to write sector CSV: %s\n", sector_csv_path);
        } else {
            write_sector_csv_header(sector_csv);
        }
    }

    if (export_dir) {
        if (ensure_dir_recursive(export_dir) < 0) {
            fprintf(stderr, "Failed to create export dir: %s\n", export_dir);
            export_dir = NULL;
        }
    }

    printf("NIB scan: mode=%s sectors=%d checksum_ok=%d checksum_bad=%d missing=%d dup=%d epilog=%d invalid=%d\n",
           use13 ? "13-sector" : "16-sector",
           use13 ? total13 : total16,
           total_ok, total_bad, total_missing, total_dup, total_epilog, total_invalid);
    if (quarter_tracks) {
        printf("Quarter-track candidates: yes (%zu tracks)\n", tracks);
    } else if (half_tracks) {
        printf("Half-track candidates: yes (%zu tracks)\n", tracks);
    }
    if (tracks_with_anomalies == 0) {
        printf("Protection indicators: none detected\n");
    } else {
        printf("Protection indicators: anomalies=%d\n", tracks_with_anomalies);
    }

    for (int track = 0; track < DOS33_TRACKS; track++) {
        const struct track_stats *stats = use13 ? &scans[track].stats13 : &scans[track].stats16;
        bool anomaly = stats_has_anomaly(stats, expected);
        const char *interleave = "";
        if (!use13) {
            size_t src_track = scans[track].src16;
            if (src_track < tracks) {
                const uint8_t *track_data = data + (src_track * track_size);
                uint8_t order[16];
                int count = extract_sector_order_6and2(track_data, track_size, order);
                interleave = guess_interleave_16(order, count);
            }
        }
        if (csv) {
            write_scan_csv_row(csv, track, stats, 0, NULL, interleave);
        }
        if (sector_csv) {
            size_t src_track = use13 ? scans[track].src13 : scans[track].src16;
            if (src_track < tracks) {
                const uint8_t *track_data = data + (src_track * track_size);
                if (use13) {
                    uint8_t sector_status[13];
                    scan_track_5and3_sectors(track_data, track_size, sector_status);
                    for (int s = 0; s < 13; s++) {
                        write_sector_csv_row(sector_csv, track, s, sector_status[s]);
                    }
                } else {
                    uint8_t sector_status[16];
                    scan_track_6and2_sectors(track_data, track_size, sector_status);
                    for (int s = 0; s < 16; s++) {
                        write_sector_csv_row(sector_csv, track, s, sector_status[s]);
                    }
                }
            } else {
                if (use13) {
                    for (int s = 0; s < 13; s++) write_sector_csv_row(sector_csv, track, s, 0);
                } else {
                    for (int s = 0; s < 16; s++) write_sector_csv_row(sector_csv, track, s, 0);
                }
            }
        }
        if (verbose || anomaly) {
            printf("Track %02d: addr=%d data=%d uniq=%d miss=%d dup=%d badcs=%d epilog=%d invalid=%d\n",
                   track,
                   stats->addr_fields,
                   stats->data_fields,
                   stats->unique_sectors,
                   stats->missing_sectors,
                   stats->duplicate_sectors,
                   stats->checksum_bad,
                   stats->epilog_bad,
                   stats->invalid_sectors);
            if (interleave && interleave[0]) {
                printf("  interleave=%s\n", interleave);
            }
        }
        if (export_dir) {
            size_t src_track = use13 ? scans[track].src13 : scans[track].src16;
            if (src_track < tracks) {
                const uint8_t *track_data = data + (src_track * track_size);
                char name[PATH_BUF_SIZE];
                snprintf(name, sizeof(name), "%s%cnib_track_%02d.nib",
                         export_dir,
#ifdef _WIN32
                         '\\',
#else
                         '/',
#endif
                         track);
                if (write_file(name, track_data, track_size) < 0) {
                    fprintf(stderr, "Failed to write %s\n", name);
                }
            }
        }
    }

    if (csv) fclose(csv);
    if (sector_csv) fclose(sector_csv);
    free_disk_payload(&payload);
    return 0;
}

static int cmd_nib_convert(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    const char *output = argv[3];
    output_order_t order_pref = ORDER_EXT;
    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--order") == 0 && i + 1 < argc) {
            const char *arg = argv[++i];
            if (strcmp(arg, "dos") == 0) order_pref = ORDER_DOS;
            else if (strcmp(arg, "prodos") == 0) order_pref = ORDER_PRODOS;
            else if (strcmp(arg, "auto") == 0) order_pref = ORDER_AUTO;
            else {
                fprintf(stderr, "Unknown order: %s\n", arg);
                return 1;
            }
            continue;
        }
        fprintf(stderr, "Unknown argument: %s\n", argv[i]);
        return 1;
    }

    disk_payload_t payload = {0};
    if (!load_disk_payload(path, &payload)) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }
    if (payload.is_img2 && payload.img2_format != 2) {
        fprintf(stderr, "2MG contains block data; use dos/prodos commands\n");
        free_disk_payload(&payload);
        return 1;
    }
    const uint8_t *data = payload.payload;
    size_t size = payload.payload_size;

    size_t track_size = 0;
    size_t tracks = 0;
    if (!nib_get_track_size(size, &track_size, &tracks)) {
        fprintf(stderr, "Not a standard NIB size: %zu bytes\n", size);
        free_disk_payload(&payload);
        return 1;
    }

    size_t track_stride = nib_track_stride(tracks);
    int total16 = 0;
    int total13 = 0;
    int checksum16 = 0;
    int checksum13 = 0;

    struct track_decode {
        int rec16;
        int chk16;
        int interleave16;
        uint8_t order16[16];
        int order16_count;
        bool present16[16];
        uint8_t sectors16[16][256];
        int rec13;
        int chk13;
        bool present13[13];
        uint8_t sectors13[13][256];
    };

    struct track_decode decoded[DOS33_TRACKS];
    memset(decoded, 0, sizeof(decoded));

    for (int track = 0; track < DOS33_TRACKS; track++) {
        int best16 = -1;
        int best13 = -1;
        int best16_chk = 0;
        int best16_interleave = 0;
        int best13_chk = 0;
        size_t cand_count = track_stride;
        for (size_t c = 0; c < cand_count; c++) {
            size_t src_track = (size_t)track;
            if (track_stride > 1) src_track = (size_t)track * track_stride + c;
            if (src_track >= tracks) continue;
            const uint8_t *track_data = data + (src_track * track_size);

            uint8_t tmp16[16][256];
            bool present16[16] = {0};
            int chk16 = 0;
            int rec16 = decode_track_6and2(track_data, track_size, tmp16, present16, &chk16);
            int interleave_id = 0;
            uint8_t order_tmp[16];
            int order_count = 0;
            if (rec16 > 0) {
                order_count = extract_sector_order_6and2(track_data, track_size, order_tmp);
                interleave_id = guess_interleave_id_16(order_tmp, order_count);
            }
            if (rec16 > best16 || (rec16 == best16 && chk16 > best16_chk)) {
                memcpy(decoded[track].sectors16, tmp16, sizeof(tmp16));
                memcpy(decoded[track].present16, present16, sizeof(present16));
                best16 = rec16;
                best16_chk = chk16;
                best16_interleave = interleave_id;
                if (order_count > 0) {
                    memcpy(decoded[track].order16, order_tmp, sizeof(order_tmp));
                    decoded[track].order16_count = order_count;
                } else {
                    decoded[track].order16_count = 0;
                }
            }

            uint8_t tmp13[13][256];
            bool present13[13] = {0};
            int chk13 = 0;
            int rec13 = decode_track_5and3(track_data, track_size, tmp13, present13, &chk13);
            if (rec13 > best13 || (rec13 == best13 && chk13 > best13_chk)) {
                memcpy(decoded[track].sectors13, tmp13, sizeof(tmp13));
                memcpy(decoded[track].present13, present13, sizeof(present13));
                best13 = rec13;
                best13_chk = chk13;
            }
        }
        decoded[track].rec16 = best16 > 0 ? best16 : 0;
        decoded[track].chk16 = best16_chk;
        decoded[track].interleave16 = best16_interleave;
        if (best16 <= 0) decoded[track].order16_count = 0;
        decoded[track].rec13 = best13 > 0 ? best13 : 0;
        decoded[track].chk13 = best13_chk;
        total16 += decoded[track].rec16;
        total13 += decoded[track].rec13;
        checksum16 += decoded[track].chk16;
        checksum13 += decoded[track].chk13;
    }

    bool use13 = total13 > total16;
    const char *ext = strrchr(output, '.');
    int interleave_dos = 0;
    int interleave_pro = 0;
    if (!use13) {
        for (int track = 0; track < DOS33_TRACKS; track++) {
            if (decoded[track].interleave16 == 1) interleave_dos++;
            else if (decoded[track].interleave16 == 2) interleave_pro++;
        }
    }
    bool out_prodos = false;
    if (!use13) {
        if (order_pref == ORDER_DOS) out_prodos = false;
        else if (order_pref == ORDER_PRODOS) out_prodos = true;
        else if (order_pref == ORDER_AUTO) out_prodos = (interleave_pro > interleave_dos);
        else out_prodos = (ext && ext_matches(ext, ".po"));
    }
    if (!use13 && ext && (ext_matches(ext, ".po") || ext_matches(ext, ".dsk") || ext_matches(ext, ".do"))) {
        bool ext_prodos = ext_matches(ext, ".po");
        if (ext_prodos != out_prodos) {
            fprintf(stderr, "Warning: output order=%s but extension suggests %s\n",
                    out_prodos ? "prodos" : "dos",
                    ext_prodos ? "prodos" : "dos");
        }
    }
    size_t out_size = use13 ? DOS32_DISK_SIZE : DOS33_DISK_SIZE;
    uint8_t *out = malloc(out_size);
    if (!out) {
        free_disk_payload(&payload);
        return 1;
    }
    memset(out, 0, out_size);

    int custom_orders = 0;
    for (int track = 0; track < DOS33_TRACKS; track++) {
        if (use13) {
            for (int sector = 0; sector < 13; sector++) {
                if (!decoded[track].present13[sector]) continue;
                size_t off = (size_t)(track * 13 + sector) * 256;
                memcpy(out + off, decoded[track].sectors13[sector], 256);
            }
        } else {
            int pos_for_sector[16];
            bool custom = false;
            if (order_pref == ORDER_AUTO && ext && (ext_matches(ext, ".dsk") || ext_matches(ext, ".do"))) {
                if (decoded[track].order16_count == 16 &&
                    !order_is_rotation_16(decoded[track].order16, dos33_order)) {
                    if (build_order_mapping_16(decoded[track].order16, pos_for_sector)) {
                        custom = true;
                        custom_orders++;
                    }
                }
            }
            for (int sector = 0; sector < 16; sector++) {
                if (!decoded[track].present16[sector]) continue;
                int dest_sector = out_prodos ? prodos_order[sector] : dos33_order[sector];
                if (custom) dest_sector = pos_for_sector[sector];
                size_t off = (size_t)(track * 16 + dest_sector) * 256;
                memcpy(out + off, decoded[track].sectors16[sector], 256);
            }
        }
    }

    validate_converted_image(out, out_size, use13, out_prodos, custom_orders > 0);

    if (write_file(output, out, out_size) < 0) {
        fprintf(stderr, "Failed to write %s\n", output);
        free(out);
        free_disk_payload(&payload);
        return 1;
    }

    printf("NIB decode: mode=%s sectors=%d checksum_ok=%d\n",
           use13 ? "13-sector" : "16-sector",
           use13 ? total13 : total16,
           use13 ? checksum13 : checksum16);
    if (!use13) {
        printf("NIB interleave guess: dos=%d prodos=%d (order=%s)\n",
               interleave_dos, interleave_pro,
               out_prodos ? "prodos" : "dos");
        if (custom_orders > 0) {
            printf("NIB custom order: tracks=%d\n", custom_orders);
        }
    }

    free(out);
    free_disk_payload(&payload);
    return 0;
}

static int cmd_shk_info(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    bool scan = false;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--scan") == 0) {
            scan = true;
            continue;
        }
        fprintf(stderr, "Unknown argument: %s\n", argv[i]);
        return 1;
    }
    uint8_t *data = NULL;
    size_t size = 0;
    if (read_file(path, &data, &size) < 0) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }
    if (size < 6 || !is_nufile(data)) {
        fprintf(stderr, "Not a NuFX/ShrinkIt archive\n");
        free(data);
        return 1;
    }
    printf("File: %s\n", path);
    printf("NuFX: yes\n");
    printf("Size: %zu bytes\n", size);
    printf("Header (first 32 bytes): ");
    print_hex_snippet(data, size, 32);
    size_t offsets[NUFX_MAX_RECORDS];
    size_t total_records = 0;
    size_t record_count = nufx_collect_record_offsets(data, size, offsets, NUFX_MAX_RECORDS, &total_records);
    printf("Records: %zu\n", total_records);
    if (total_records > record_count) {
        printf("Records listed: %zu (truncated)\n", record_count);
    }
    /* The master header's own count (+$08, u32).  Printing it beside the
     * records actually found makes a parser that finds none -- or a
     * damaged archive -- visible instead of a quiet "Records: 0". */
    if (size >= 12) {
        uint32_t declared = read_u32_le(data + 8);
        printf("Declared records: %u\n", (unsigned)declared);
        if ((size_t)declared != total_records) {
            fprintf(stderr, "Warning: the master header declares %u record(s) but %zu "
                    "were found\n", (unsigned)declared, total_records);
        }
    }
    if (scan) {
        size_t hits[16];
        size_t count;
        bool any_hits = false;
        const uint8_t sig_2img[] = {'2','I','M','G'};
        const uint8_t sig_woz1[] = {'W','O','Z','1'};
        const uint8_t sig_woz2[] = {'W','O','Z','2'};
        count = scan_signature(data, size, sig_2img, sizeof(sig_2img), hits, 16);
        if (count > 0) {
            any_hits = true;
            printf("Raw signature hits: 2IMG (%zu)", count);
            for (size_t i = 0; i < count && i < 8; i++) printf(" @0x%zx", hits[i]);
            if (count > 8) printf(" ...");
            printf("\n");
        }
        count = scan_signature(data, size, sig_woz1, sizeof(sig_woz1), hits, 16);
        if (count > 0) {
            any_hits = true;
            printf("Raw signature hits: WOZ1 (%zu)", count);
            for (size_t i = 0; i < count && i < 8; i++) printf(" @0x%zx", hits[i]);
            if (count > 8) printf(" ...");
            printf("\n");
        }
        count = scan_signature(data, size, sig_woz2, sizeof(sig_woz2), hits, 16);
        if (count > 0) {
            any_hits = true;
            printf("Raw signature hits: WOZ2 (%zu)", count);
            for (size_t i = 0; i < count && i < 8; i++) printf(" @0x%zx", hits[i]);
            if (count > 8) printf(" ...");
            printf("\n");
        }
        if (!any_hits) {
            printf("Raw signature hits: none (payloads may be compressed)\n");
        }
    }
    free(data);
    return 0;
}

static int cmd_shk_list(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    uint8_t *data = NULL;
    size_t size = 0;
    if (read_file(path, &data, &size) < 0) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }
    if (size < 6 || !is_nufile(data)) {
        fprintf(stderr, "Not a NuFX/ShrinkIt archive\n");
        free(data);
        return 1;
    }

    size_t offsets[NUFX_MAX_RECORDS];
    size_t total_records = 0;
    size_t record_count = nufx_collect_record_offsets(data, size, offsets, NUFX_MAX_RECORDS, &total_records);
    if (total_records == 0) {
        fprintf(stderr, "No NuFX records found\n");
        free(data);
        return 1;
    }
    if (total_records > record_count) {
        fprintf(stderr, "Note: record list truncated to %zu entries\n", record_count);
    }

    size_t listed_records = 0;
    bool parse_error = false;

    for (size_t i = 0; i < record_count; i++) {
        size_t offset = offsets[i];
        uint16_t header_len = 0;
        uint16_t thread_count = 0;
        if (!nufx_peek_record_header(data, size, offset, &header_len, &thread_count)) {
            fprintf(stderr, "Record %02zu @0x%zx: invalid header\n", i, offset);
            parse_error = true;
            continue;
        }

        nufx_thread_t *threads = NULL;
        if (thread_count > 0) {
            threads = calloc(thread_count, sizeof(*threads));
            if (!threads) {
                fprintf(stderr, "Out of memory\n");
                free(data);
                return 1;
            }
        }

        nufx_record_t rec;
        char name[128];
        name[0] = '\0';
        if (!nufx_parse_record_with_fallback(data, size, offsets, record_count, i,
                                             offset, header_len, thread_count,
                                             &rec, threads, name, sizeof(name))) {
            fprintf(stderr, "Record %02zu @0x%zx: parse failed\n", i, offset);
            parse_error = true;
            free(threads);
            continue;
        }

        printf("Record %02zu @0x%zx name=\"%s\" threads=%u comp=%zu version=%u\n",
               i, offset, name[0] ? name : "(none)",
               (unsigned int)rec.thread_count, rec.total_comp, (unsigned int)rec.version);
        listed_records++;
        for (size_t t = 0; t < rec.thread_count; t++) {
            printf("  thread %02zu: class=0x%04X format=0x%04X kind=0x%04X comp=%u uncomp=%u crc=0x%04X offset=0x%zx\n",
                   t,
                   (unsigned int)threads[t].klass,
                   (unsigned int)threads[t].format,
                   (unsigned int)threads[t].kind,
                   (unsigned int)threads[t].comp_len,
                   (unsigned int)threads[t].uncomp_len,
                   (unsigned int)threads[t].crc16,
                   threads[t].data_offset);
            printf("            class_hint=%s format_hint=%s\n",
                   nufx_class_hint(threads[t].klass),
                   nufx_format_hint(threads[t].format));
            printf("            kind_hint=%s\n",
                   nufx_kind_hint(threads[t].klass, threads[t].kind));
        }

        free(threads);
    }

    free(data);
    if (listed_records == 0) {
        fprintf(stderr, "No parseable NuFX records found\n");
        return 1;
    }
    if (parse_error) {
        fprintf(stderr, "One or more records could not be parsed\n");
        return 1;
    }
    return 0;
}

static size_t shk_extract_records(const uint8_t *data, size_t size, const char *out_dir,
                                  FILE *record_out, bool record_json,
                                  bool *integrity_error) {
    size_t offsets[NUFX_MAX_RECORDS];
    size_t total_records = 0;
    size_t record_count = nufx_collect_record_offsets(data, size, offsets, NUFX_MAX_RECORDS, &total_records);
    if (total_records == 0) return 0;
    if (total_records > record_count) {
        fprintf(stderr, "Note: record list truncated to %zu entries\n", record_count);
    }

    size_t extracted = 0;
#ifdef _WIN32
    const char sep = '\\';
#else
    const char sep = '/';
#endif

    for (size_t i = 0; i < record_count; i++) {
        size_t offset = offsets[i];
        uint16_t header_len = 0;
        uint16_t thread_count = 0;
        if (!nufx_peek_record_header(data, size, offset, &header_len, &thread_count)) {
            if (integrity_error) *integrity_error = true;
            fprintf(stderr, "Warning: invalid record header at offset 0x%zx\n", offset);
            continue;
        }
        if (thread_count == 0) continue;

        nufx_thread_t *threads = calloc(thread_count, sizeof(*threads));
        if (!threads) {
            fprintf(stderr, "Out of memory\n");
            return extracted;
        }

        nufx_record_t rec;
        char name[128];
        name[0] = '\0';
        if (!nufx_parse_record_with_fallback(data, size, offsets, record_count, i,
                                             offset, header_len, thread_count,
                                             &rec, threads, name, sizeof(name))) {
            if (integrity_error) *integrity_error = true;
            fprintf(stderr, "Warning: failed to parse record %zu at offset 0x%zx\n", i, offset);
            free(threads);
            continue;
        }

        char base_name[128];
        nufx_make_base_name(name, i, base_name, sizeof(base_name));

        for (size_t t = 0; t < rec.thread_count; t++) {
            if (threads[t].comp_len == 0) continue;
            if (threads[t].data_offset + threads[t].comp_len > size) {
                if (integrity_error) *integrity_error = true;
                fprintf(stderr, "Warning: record=%zu thread=%zu has out-of-range payload\n", i, t);
                continue;
            }
            if (record_out) {
                nufx_write_record_row(record_out, record_json, i, name, &rec, t, &threads[t]);
            }
            const uint8_t *payload = data + threads[t].data_offset;
            size_t payload_len = threads[t].comp_len;
            const char *ext = NULL;
            uint8_t *decoded = NULL;
            bool decoded_ok = false;
            bool is_data = threads[t].klass == 0x0002;
            bool crc_checked = false;
            bool crc_ok = true;

            if (rec.version == 2 && threads[t].crc16 != 0) {
                uint16_t crc = nufx_crc16_update(0x0000, payload, payload_len);
                crc_checked = true;
                if (crc != threads[t].crc16) {
                    crc_ok = false;
                    if (integrity_error) *integrity_error = true;
                    fprintf(stderr, "Warning: compressed CRC mismatch record=%zu thread=%zu (expected=0x%04X got=0x%04X)\n",
                            i, t, (unsigned int)threads[t].crc16, (unsigned int)crc);
                }
            }

            if (threads[t].format == 0) {
                if (threads[t].uncomp_len > 0 && threads[t].uncomp_len < payload_len) {
                    payload_len = threads[t].uncomp_len;
                }
                ext = nufx_guess_ext(payload, payload_len, &payload_len);
            } else if (is_data && threads[t].uncomp_len > 0) {
                if (threads[t].format == 2) {
                    if (payload_len >= 4) {
                        uint16_t embedded_crc = read_u16_le(payload);
                        uint8_t rle_char = payload[3];
                        size_t src_len = payload_len - 4;
                        decoded = malloc(threads[t].uncomp_len);
                        if (decoded) {
                            decoded_ok = nufx_decompress_lzw1(payload + 4, src_len, rle_char,
                                                              decoded, threads[t].uncomp_len);
                        }
                        if (decoded_ok) {
                            payload = decoded;
                            payload_len = threads[t].uncomp_len;
                            uint16_t crc = nufx_crc16_update(0x0000, payload, payload_len);
                            crc_checked = true;
                            if (crc != embedded_crc) {
                                crc_ok = false;
                                if (integrity_error) *integrity_error = true;
                                fprintf(stderr, "Warning: LZW/1 embedded CRC mismatch record=%zu thread=%zu (expected=0x%04X got=0x%04X)\n",
                                        i, t, (unsigned int)embedded_crc, (unsigned int)crc);
                            }
                        }
                    }
                } else if (threads[t].format == 3) {
                    if (payload_len >= 2) {
                        uint8_t rle_char = payload[1];
                        size_t src_len = payload_len - 2;
                        decoded = malloc(threads[t].uncomp_len);
                        if (decoded) {
                            decoded_ok = nufx_decompress_lzw2(payload + 2, src_len, rle_char,
                                                              decoded, threads[t].uncomp_len);
                        }
                        if (decoded_ok) {
                            payload = decoded;
                            payload_len = threads[t].uncomp_len;
                        }
                    }
                } else if (threads[t].format == 1) {
                    decoded = malloc(threads[t].uncomp_len);
                    if (decoded) {
                        decoded_ok = nufx_decompress_squeeze(payload, payload_len,
                                                            decoded, threads[t].uncomp_len);
                    }
                    if (decoded_ok) {
                        payload = decoded;
                        payload_len = threads[t].uncomp_len;
                    }
                } else if (threads[t].format == 4 || threads[t].format == 5) {
                    decoded = malloc(threads[t].uncomp_len);
                    if (decoded) {
                        int maxbits = threads[t].format == 5 ? 16 : 12;
                        decoded_ok = nufx_decompress_lzc(payload, payload_len,
                                                        decoded, threads[t].uncomp_len, maxbits);
                    }
                    if (decoded_ok) {
                        payload = decoded;
                        payload_len = threads[t].uncomp_len;
                    }
                }
                if (decoded_ok) {
                    ext = nufx_guess_ext(payload, payload_len, &payload_len);
                }
            }

            if (!ext) {
                ext = decoded_ok ? ".bin" : ".cmp";
            }

            char out_path[PATH_BUF_SIZE];
            snprintf(out_path, sizeof(out_path), "%s%c%s_t%02zu_c%04X_f%04X%s",
                     out_dir, sep, base_name, t,
                     (unsigned int)threads[t].klass,
                     (unsigned int)threads[t].format,
                     ext);
            if (threads[t].format == 0 && rec.version >= 3 && threads[t].crc16 != 0) {
                uint16_t crc = nufx_crc16_update(0xFFFF, payload, payload_len);
                crc_checked = true;
                if (crc != threads[t].crc16) {
                    crc_ok = false;
                    if (integrity_error) *integrity_error = true;
                    fprintf(stderr, "Warning: CRC mismatch record=%zu thread=%zu (expected=0x%04X got=0x%04X)\n",
                            i, t, (unsigned int)threads[t].crc16, (unsigned int)crc);
                }
            }
            if (write_file(out_path, payload, payload_len) == 0) {
                printf("Extracted %s (record=%zu thread=%zu size=%zu)\n",
                       out_path, i, t, payload_len);
                if (decoded_ok && rec.version >= 3 && threads[t].crc16 != 0) {
                    uint16_t crc = nufx_crc16_update(0xFFFF, payload, payload_len);
                    crc_checked = true;
                    if (crc != threads[t].crc16) {
                        crc_ok = false;
                        if (integrity_error) *integrity_error = true;
                        fprintf(stderr, "Warning: CRC mismatch record=%zu thread=%zu (expected=0x%04X got=0x%04X)\n",
                                i, t, (unsigned int)threads[t].crc16, (unsigned int)crc);
                    }
                }
                if (crc_checked && !crc_ok) {
                    fprintf(stderr, "Error: extracted data failed CRC for record=%zu thread=%zu\n",
                            i, t);
                    (void)remove(out_path);
                } else {
                    extracted++;
                }
            } else {
                fprintf(stderr, "Failed to write %s\n", out_path);
                if (integrity_error) *integrity_error = true;
            }

            free(decoded);
        }

        free(threads);
    }

    return extracted;
}

static size_t shk_extract_scan(const uint8_t *data, size_t size, const char *out_dir) {
    const uint8_t sig_2img[] = {'2','I','M','G'};
    const uint8_t sig_woz1[] = {'W','O','Z','1'};
    const uint8_t sig_woz2[] = {'W','O','Z','2'};

    size_t hits_2img[256];
    size_t hits_woz1[256];
    size_t hits_woz2[256];
    size_t count_2img = scan_signature(data, size, sig_2img, sizeof(sig_2img), hits_2img, 256);
    size_t count_woz1 = scan_signature(data, size, sig_woz1, sizeof(sig_woz1), hits_woz1, 256);
    size_t count_woz2 = scan_signature(data, size, sig_woz2, sizeof(sig_woz2), hits_woz2, 256);

    if (count_2img == 0 && count_woz1 == 0 && count_woz2 == 0) {
        printf("No embedded 2IMG/WOZ signatures found\n");
        return 0;
    }

    qsort(hits_2img, count_2img, sizeof(size_t), cmp_size_t_qsort);
    qsort(hits_woz1, count_woz1, sizeof(size_t), cmp_size_t_qsort);
    qsort(hits_woz2, count_woz2, sizeof(size_t), cmp_size_t_qsort);

    size_t extracted = 0;
    size_t last_end = 0;

    for (size_t i = 0; i < count_2img; i++) {
        size_t off = hits_2img[i];
        if (off < last_end || off + 64 > size) continue;
        size_t len = compute_2img_length(data + off, size - off);
        if (len == 0) continue;
        char out_path[PATH_BUF_SIZE];
        snprintf(out_path, sizeof(out_path), "%s%cshk_2img_%02zu.2mg",
#ifdef _WIN32
                 out_dir, '\\',
#else
                 out_dir, '/',
#endif
                 extracted);
        if (write_file(out_path, data + off, len) == 0) {
            printf("Extracted 2IMG: %s (offset=0x%zx size=%zu)\n", out_path, off, len);
            extracted++;
            last_end = off + len;
        }
    }

    for (size_t i = 0; i < count_woz1; i++) {
        size_t off = hits_woz1[i];
        if (off < last_end || off + 12 > size) continue;
        size_t len = compute_woz_length(data + off, size - off);
        if (len == 0) continue;
        char out_path[PATH_BUF_SIZE];
        snprintf(out_path, sizeof(out_path), "%s%cshk_woz1_%02zu.woz",
#ifdef _WIN32
                 out_dir, '\\',
#else
                 out_dir, '/',
#endif
                 extracted);
        if (write_file(out_path, data + off, len) == 0) {
            printf("Extracted WOZ1: %s (offset=0x%zx size=%zu)\n", out_path, off, len);
            extracted++;
            last_end = off + len;
        }
    }

    for (size_t i = 0; i < count_woz2; i++) {
        size_t off = hits_woz2[i];
        if (off < last_end || off + 12 > size) continue;
        size_t len = compute_woz_length(data + off, size - off);
        if (len == 0) continue;
        char out_path[PATH_BUF_SIZE];
        snprintf(out_path, sizeof(out_path), "%s%cshk_woz2_%02zu.woz",
#ifdef _WIN32
                 out_dir, '\\',
#else
                 out_dir, '/',
#endif
                 extracted);
        if (write_file(out_path, data + off, len) == 0) {
            printf("Extracted WOZ2: %s (offset=0x%zx size=%zu)\n", out_path, off, len);
            extracted++;
            last_end = off + len;
        }
    }

    if (extracted == 0) {
        printf("No valid embedded images extracted\n");
    }

    return extracted;
}

static int cmd_shk_extract(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    const char *out_dir = argv[3];
    bool scan = false;
    bool scan_only = false;
    const char *records_path = NULL;
    FILE *records_out = NULL;
    bool records_json = false;
    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--scan") == 0) {
            scan = true;
            continue;
        }
        if (strcmp(argv[i], "--scan-only") == 0) {
            scan = true;
            scan_only = true;
            continue;
        }
        if (strcmp(argv[i], "--records") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing path after --records\n");
                return 1;
            }
            records_path = argv[++i];
            continue;
        }
        fprintf(stderr, "Unknown argument: %s\n", argv[i]);
        return 1;
    }
    uint8_t *data = NULL;
    size_t size = 0;
    if (read_file(path, &data, &size) < 0) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }
    if (size < 6 || !is_nufile(data)) {
        fprintf(stderr, "Not a NuFX/ShrinkIt archive\n");
        free(data);
        return 1;
    }
    if (ensure_dir_recursive(out_dir) < 0) {
        fprintf(stderr, "Failed to create output dir: %s\n", out_dir);
        free(data);
        return 1;
    }
    if (records_path) {
        records_json = path_has_ext(records_path, "json") || path_has_ext(records_path, "jsonl");
        records_out = fopen(records_path, "w");
        if (!records_out) {
            fprintf(stderr, "Failed to open records output: %s\n", records_path);
            free(data);
            return 1;
        }
        nufx_write_record_header(records_out, records_json);
    }

    size_t extracted = 0;
    bool integrity_error = false;
    if (!scan_only) {
        extracted += shk_extract_records(data, size, out_dir, records_out, records_json, &integrity_error);
    }
    if (scan) {
        extracted += shk_extract_scan(data, size, out_dir);
    }
    if (integrity_error) {
        fprintf(stderr, "Integrity check failed during extraction\n");
    }
    if (extracted == 0) {
        printf("No payloads extracted\n");
        if (records_out) fclose(records_out);
        free(data);
        return 1;
    }

    if (records_out) fclose(records_out);
    free(data);
    return integrity_error ? 1 : 0;
}

static int cmd_img2_info(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];

    disk_payload_t payload = {0};
    if (!load_disk_payload(path, &payload)) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }
    if (!payload.is_img2) {
        fprintf(stderr, "Not a 2IMG/2MG file: %s\n", path);
        free_disk_payload(&payload);
        return 1;
    }

    img2_header_t hdr = {0};
    if (!img2_parse_header(payload.file_data, payload.file_size, &hdr)) {
        fprintf(stderr, "Invalid 2IMG header/CRC: %s\n", path);
        free_disk_payload(&payload);
        return 1;
    }

    printf("File: %s\n", path);
    print_img2_header_info(payload.file_data, payload.file_size, &hdr);
    printf("Payload format: %s\n", img2_format_hint(hdr.format));

    if (hdr.format == 2) {
        size_t track_size = 0;
        size_t tracks = 0;
        if (nib_get_track_size(payload.payload_size, &track_size, &tracks)) {
            printf("NIB: yes\n");
            printf("Tracks: %zu\n", tracks);
            printf("Track size: %zu bytes\n", track_size);
        } else {
            printf("NIB: unknown (payload size %zu)\n", payload.payload_size);
        }
    } else {
        bool dos32 = is_dos32_image(payload.payload, payload.payload_size);
        dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
        bool dos33 = dos33_detect_layout(payload.payload, payload.payload_size, &layout);
        bool prodos = false;
        if (payload.payload_size >= 3 * 512) {
            const uint8_t *hdr_blk = payload.payload + (2 * 512);
            uint32_t total_blocks = (uint32_t)(payload.payload_size / 512);
            prodos = libdisk_prodos_header_valid(hdr_blk, total_blocks);
        }

        printf("DOS33: %s\n", dos33 ? "yes" : "no");
        if (dos33) {
            printf("DOS33 layout: %s\n",
                   layout == DOS33_LAYOUT_DOS_ORDER ? "dos-order" : "logical");
        }
        printf("DOS32: %s\n", dos32 ? "yes" : "no");
        printf("ProDOS header: %s\n", prodos ? "present" : "not detected");
    }

    free_disk_payload(&payload);
    return 0;
}

static int cmd_img2_convert(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *input = argv[2];
    const char *output = argv[3];

    disk_payload_t payload = {0};
    if (!load_disk_payload(input, &payload)) {
        fprintf(stderr, "Failed to read file: %s\n", input);
        return 1;
    }
    if (!payload.is_img2) {
        fprintf(stderr, "Not a 2IMG/2MG file: %s\n", input);
        free_disk_payload(&payload);
        return 1;
    }

    /* NIB payload conversion path */
    if (payload.img2_format == 2) {
        if (path_has_ext(output, "nib")) {
            if (write_file(output, payload.payload, payload.payload_size) < 0) {
                fprintf(stderr, "Failed to write %s\n", output);
                free_disk_payload(&payload);
                return 1;
            }
            printf("Wrote NIB payload: %s (%zu bytes)\n", output, payload.payload_size);
            free_disk_payload(&payload);
            return 0;
        }
        if (path_has_ext(output, "dsk") || path_has_ext(output, "do") || path_has_ext(output, "po")) {
            free_disk_payload(&payload);
            return cmd_nib_convert(argc, argv);
        }
        fprintf(stderr, "Unsupported output for NIB 2MG payload: %s\n", output);
        free_disk_payload(&payload);
        return 1;
    }

    /* Block payload conversion path */
    if (path_has_ext(output, "nib")) {
        fprintf(stderr, "Cannot convert block 2MG payload directly to NIB\n");
        free_disk_payload(&payload);
        return 1;
    }
    free_disk_payload(&payload);
    return cmd_convert(argc, argv);
}

static int cmd_img2_repack(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *input = argv[2];
    const char *output = argv[3];
    disk_payload_t payload = {0};
    if (!load_disk_payload(input, &payload)) {
        fprintf(stderr, "Failed to read file: %s\n", input);
        return 1;
    }
    if (!payload.is_img2) {
        fprintf(stderr, "Not a 2IMG/2MG file: %s\n", input);
        free_disk_payload(&payload);
        return 1;
    }
    free_disk_payload(&payload);

    disk_image_t *disk = libdisk_load(input);
    if (!disk) {
        fprintf(stderr, "Failed to load disk: %s\n", input);
        return 1;
    }
    if (libdisk_save(disk, output, DISK_FMT_2MG) < 0) {
        fprintf(stderr, "Failed to write repacked image: %s\n", output);
        libdisk_free(disk);
        return 1;
    }
    libdisk_free(disk);
    printf("Repacked 2IMG: %s -> %s\n", input, output);
    return 0;
}

static int rwts_confidence_score(bool dos33, bool dos32, bool prodos,
                                 bool nib_like, size_t payload_size) {
    int score = 0;
    if (dos33) score += 40;
    if (dos32) score += 35;
    if (prodos) score += 35;
    if (nib_like) score += 20;
    if (payload_size == DOS33_DISK_SIZE || payload_size == DOS32_DISK_SIZE) score += 10;
    if (score > 100) score = 100;
    return score;
}

static int cmd_rwts_scan(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    bool json_mode = false;
    bool best_effort = false;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) {
            json_mode = true;
        } else if (strcmp(argv[i], "--best-effort") == 0) {
            best_effort = true;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            return 1;
        }
    }

    disk_payload_t payload = {0};
    if (!load_disk_payload(path, &payload)) {
        if (json_mode) {
            printf("{\"input\":\"");
            json_escape(stdout, path);
            printf("\",\"valid\":false,\"error\":\"Failed to read file\"}\n");
        } else {
            fprintf(stderr, "Failed to read file: %s\n", path);
        }
        return 1;
    }

    bool dos32 = is_dos32_image(payload.payload, payload.payload_size);
    dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
    bool dos33 = dos33_detect_layout(payload.payload, payload.payload_size, &layout);
    bool prodos = false;
    bool nib_like = false;
    size_t track_size = 0;
    size_t tracks = 0;

    if (payload.payload_size >= 3 * 512) {
        uint32_t total_blocks = (uint32_t)(payload.payload_size / 512);
        prodos = libdisk_prodos_header_valid(payload.payload + (2 * 512), total_blocks);
    }
    if (payload.is_img2 && payload.img2_format == 2) {
        nib_like = nib_get_track_size(payload.payload_size, &track_size, &tracks);
    } else if (path_has_ext(path, "nib")) {
        nib_like = nib_get_track_size(payload.payload_size, &track_size, &tracks);
    }

    int confidence = rwts_confidence_score(dos33, dos32, prodos, nib_like, payload.payload_size);
    bool any_signal = dos33 || dos32 || prodos || nib_like;

    if (!any_signal && !best_effort) {
        if (json_mode) {
            printf("{\"input\":\"");
            json_escape(stdout, path);
            printf("\",\"valid\":false,\"error\":\"No recognizable RWTS profile\"}\n");
        } else {
            fprintf(stderr, "No recognizable RWTS profile (use --best-effort to force output)\n");
        }
        free_disk_payload(&payload);
        return 1;
    }

    if (json_mode) {
        printf("{\"input\":\"");
        json_escape(stdout, path);
        printf("\",\"valid\":%s", any_signal ? "true" : "false");
        printf(",\"container\":{\"is_img2\":%s,\"img2_format\":%u}",
               payload.is_img2 ? "true" : "false",
               (unsigned int)payload.img2_format);
        printf(",\"methods\":{");
        printf("\"dos33\":%s,\"dos32\":%s,\"prodos\":%s,\"nibble\":%s",
               dos33 ? "true" : "false",
               dos32 ? "true" : "false",
               prodos ? "true" : "false",
               nib_like ? "true" : "false");
        printf("}");
        if (dos33) {
            printf(",\"dos33_layout\":\"%s\"",
                   layout == DOS33_LAYOUT_DOS_ORDER ? "dos-order" : "logical");
        }
        if (nib_like) {
            printf(",\"tracks\":%zu,\"track_size\":%zu", tracks, track_size);
        }
        printf(",\"confidence\":%d", confidence);
        if (!any_signal && best_effort) {
            printf(",\"warning\":\"best-effort profile only\"");
        }
        printf("}\n");
    } else {
        printf("RWTS profile: %s\n", path);
        printf("  Methods: dos33=%s dos32=%s prodos=%s nibble=%s\n",
               dos33 ? "yes" : "no",
               dos32 ? "yes" : "no",
               prodos ? "yes" : "no",
               nib_like ? "yes" : "no");
        if (dos33) {
            printf("  DOS33 layout: %s\n",
                   layout == DOS33_LAYOUT_DOS_ORDER ? "dos-order" : "logical");
        }
        if (nib_like) {
            printf("  Nibble geometry: tracks=%zu track_size=%zu\n", tracks, track_size);
        }
        printf("  Confidence: %d/100\n", confidence);
        if (!any_signal && best_effort) {
            printf("  Note: no definitive signals, best-effort profile only\n");
        }
    }

    free_disk_payload(&payload);
    return 0;
}

static int cmd_rwts_extract(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    const char *out_dir = argv[3];
    bool best_effort = false;
    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--best-effort") == 0) {
            best_effort = true;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            return 1;
        }
    }

    disk_payload_t payload = {0};
    if (!load_disk_payload(path, &payload)) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }
    dos33_layout_t layout = DOS33_LAYOUT_LOGICAL;
    bool dos33 = dos33_detect_layout(payload.payload, payload.payload_size, &layout);
    bool dos32 = !dos33 && is_dos32_image(payload.payload, payload.payload_size);
    bool prodos = false;
    if (!dos33 && !dos32 && payload.payload_size >= 3 * 512) {
        uint32_t total_blocks = (uint32_t)(payload.payload_size / 512);
        prodos = libdisk_prodos_header_valid(payload.payload + (2 * 512), total_blocks);
    }
    free_disk_payload(&payload);

    if (dos33) {
        char *extract_argv[] = {"diskiigs", "dos33-extract-all", (char *)path, (char *)out_dir, NULL};
        return cmd_dos33_extract_all(4, extract_argv);
    }
    if (dos32) {
        char *extract_argv[] = {"diskiigs", "dos32-extract-all", (char *)path, (char *)out_dir, NULL};
        return cmd_dos32_extract_all(4, extract_argv);
    }
    if (prodos) {
        char *extract_argv[] = {"diskiigs", "extract-all", (char *)path, (char *)out_dir, NULL};
        return cmd_extract_all(4, extract_argv);
    }

    if (!best_effort) {
        fprintf(stderr, "No supported RWTS extraction path detected (use --best-effort for raw payload export)\n");
        return 1;
    }

    if (ensure_dir_recursive(out_dir) < 0) {
        fprintf(stderr, "Failed to create output directory: %s\n", out_dir);
        return 1;
    }
    disk_payload_t raw = {0};
    if (!load_disk_payload(path, &raw)) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }
    char out_path[PATH_BUF_SIZE];
#ifdef _WIN32
    snprintf(out_path, sizeof(out_path), "%s\\rwts_raw_payload.bin", out_dir);
#else
    snprintf(out_path, sizeof(out_path), "%s/rwts_raw_payload.bin", out_dir);
#endif
    int rc = write_file(out_path, raw.payload, raw.payload_size);
    free_disk_payload(&raw);
    if (rc < 0) {
        fprintf(stderr, "Failed to write fallback payload: %s\n", out_path);
        return 1;
    }
    printf("RWTS fallback extracted raw payload: %s\n", out_path);
    return 0;
}

static bool softswitch_opcode_with_abs_addr(uint8_t op) {
    switch (op) {
        case 0x0D: case 0x1D: case 0x19:
        case 0x2D: case 0x3D: case 0x39:
        case 0x4D: case 0x5D: case 0x59:
        case 0x6D: case 0x7D: case 0x79:
        case 0x8D: case 0x9D: case 0x99:
        case 0xAD: case 0xBD: case 0xB9:
        case 0xCD: case 0xDD: case 0xD9:
        case 0xED: case 0xFD: case 0xF9:
        case 0x2C: case 0x4C: case 0x20:
        case 0x8C: case 0x8E: case 0xAC:
        case 0xAE: case 0xEC:
        case 0xCE: case 0xDE:
        case 0xEE: case 0xFE:
        case 0x9C:
            return true;
        default:
            return false;
    }
}

static int hex_nibble_local(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool parse_hex16_local(const uint8_t *p, uint16_t *out) {
    if (!p || !out) return false;
    int n0 = hex_nibble_local(p[0]);
    int n1 = hex_nibble_local(p[1]);
    int n2 = hex_nibble_local(p[2]);
    int n3 = hex_nibble_local(p[3]);
    if (n0 < 0 || n1 < 0 || n2 < 0 || n3 < 0) return false;
    *out = (uint16_t)((n0 << 12) | (n1 << 8) | (n2 << 4) | n3);
    return true;
}

static bool looks_text_payload(const uint8_t *data, size_t size) {
    if (!data || size == 0) return false;
    size_t sample = size < 4096 ? size : 4096;
    size_t printable = 0;
    size_t zeroes = 0;
    for (size_t i = 0; i < sample; i++) {
        uint8_t c = data[i];
        if (c == 0) zeroes++;
        if (c == 9 || c == 10 || c == 13 || (c >= 32 && c <= 126)) printable++;
    }
    if (zeroes > sample / 20) return false;
    return printable * 100 >= sample * 85;
}

static void softswitch_record_event(size_t offset, int reg_index,
                                    size_t counts[16], size_t first_off[16], size_t *total) {
    if (reg_index < 0 || reg_index >= 16 || !counts || !first_off || !total) return;
    counts[reg_index]++;
    if (first_off[reg_index] == SIZE_MAX) first_off[reg_index] = offset;
    (*total)++;
}

static int cmd_softswitch_scan(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    bool json_mode = false;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) {
            json_mode = true;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            return 1;
        }
    }

    uint8_t *data = NULL;
    size_t size = 0;
    if (read_file(path, &data, &size) < 0) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }

    size_t counts[16];
    size_t first_off[16];
    for (int i = 0; i < 16; i++) {
        counts[i] = 0;
        first_off[i] = SIZE_MAX;
    }
    size_t total_events = 0;

    bool text_mode = looks_text_payload(data, size) || path_has_ext(path, "asm") ||
                     path_has_ext(path, "s") || path_has_ext(path, "txt") ||
                     path_has_ext(path, "trace");

    if (text_mode) {
        for (size_t i = 0; i + 4 <= size; i++) {
            uint16_t addr = 0;
            if (data[i] == '$') {
                if (!parse_hex16_local(data + i + 1, &addr)) continue;
            } else {
                if (!parse_hex16_local(data + i, &addr)) continue;
            }
            if (addr >= 0xC0E0 && addr <= 0xC0EF) {
                softswitch_record_event(i, (int)(addr - 0xC0E0), counts, first_off, &total_events);
            }
        }
    } else {
        for (size_t i = 0; i + 2 < size; i++) {
            uint8_t op = data[i];
            if (!softswitch_opcode_with_abs_addr(op)) continue;
            uint16_t addr = (uint16_t)data[i + 1] | ((uint16_t)data[i + 2] << 8);
            if (addr >= 0xC0E0 && addr <= 0xC0EF) {
                softswitch_record_event(i, (int)(addr - 0xC0E0), counts, first_off, &total_events);
            }
        }
    }

    int unique_regs = 0;
    for (int i = 0; i < 16; i++) {
        if (counts[i] > 0) unique_regs++;
    }
    size_t phase_events = 0;
    for (int i = 0; i < 8; i++) phase_events += counts[i];
    size_t drive_selects = counts[0x0A] + counts[0x0B];
    bool timing_sensitive = total_events >= 64;
    bool custom_loader = unique_regs >= 6 || phase_events >= 24;

    if (json_mode) {
        printf("{\"input\":\"");
        json_escape(stdout, path);
        printf("\",\"events\":%zu,\"unique_registers\":%d", total_events, unique_regs);
        printf(",\"flags\":{");
        printf("\"timing_sensitive\":%s,\"custom_loader\":%s,\"drive_select_activity\":%s",
               timing_sensitive ? "true" : "false",
               custom_loader ? "true" : "false",
               drive_selects > 0 ? "true" : "false");
        printf("},\"registers\":[");
        bool first = true;
        for (int i = 0; i < 16; i++) {
            if (counts[i] == 0) continue;
            if (!first) printf(",");
            first = false;
            printf("{\"addr\":\"$C0E%X\",\"count\":%zu", i, counts[i]);
            if (first_off[i] != SIZE_MAX) {
                printf(",\"first_offset\":%zu", first_off[i]);
            }
            printf("}");
        }
        printf("]}\n");
    } else {
        printf("Softswitch scan: %s\n", path);
        printf("  Total events: %zu\n", total_events);
        printf("  Unique registers: %d\n", unique_regs);
        printf("  Flags: timing_sensitive=%s custom_loader=%s drive_select_activity=%s\n",
               timing_sensitive ? "yes" : "no",
               custom_loader ? "yes" : "no",
               drive_selects > 0 ? "yes" : "no");
        for (int i = 0; i < 16; i++) {
            if (counts[i] == 0) continue;
            if (first_off[i] == SIZE_MAX) {
                printf("  $C0E%X: %zu\n", i, counts[i]);
            } else {
                printf("  $C0E%X: %zu (first @ 0x%zx)\n", i, counts[i], first_off[i]);
            }
        }
    }

    free(data);
    return total_events > 0 ? 0 : 1;
}

static int cmd_protect_scan(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }
    const char *path = argv[2];
    bool json_mode = false;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) {
            json_mode = true;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            return 1;
        }
    }

    disk_payload_t payload = {0};
    if (!load_disk_payload(path, &payload)) {
        fprintf(stderr, "Failed to read file: %s\n", path);
        return 1;
    }

    const uint8_t *nib_data = payload.payload;
    size_t nib_size = payload.payload_size;
    if (payload.is_img2 && payload.img2_format != 2) {
        fprintf(stderr, "protect-scan expects WOZ/NIB or 2MG with NIB payload\n");
        free_disk_payload(&payload);
        return 1;
    }
    if (path_has_ext(path, "woz")) {
        char *scan_argv[] = {"diskiigs", "woz-scan", (char *)path, "--all", NULL};
        free_disk_payload(&payload);
        return cmd_woz_scan(4, scan_argv);
    }

    size_t track_size = 0;
    size_t tracks = 0;
    if (!nib_get_track_size(nib_size, &track_size, &tracks)) {
        fprintf(stderr, "Unsupported NIB geometry for protect-scan\n");
        free_disk_payload(&payload);
        return 1;
    }
    /* nib_track_stride() returns a quarter-track INDEX multiplier (1, 2 or 4) --
     * see its two other call sites, which use it only to decide whether an image
     * holds half or quarter tracks. It is NOT a byte count. This function used to
     * do `nib_data + t * stride`, which for a normal 35-track image gives stride=1
     * and therefore analyses 35 windows one BYTE apart -- all of them misaligned
     * views of track 0. That is why every standard nibble image reported ~33
     * checksum-bad tracks and a 20/100 confidence.
     *
     * Tracks are always track_size bytes apart in the file, whatever the stride. */
    size_t stride = nib_track_stride(tracks);
    bool half_tracks = (stride == 2);
    bool quarter_tracks = (stride == 4);
    (void)half_tracks;
    (void)quarter_tracks;
    int anomaly_tracks = 0;
    int weak_tracks = 0;
    int checksum_bad_tracks = 0;
    int duplicate_tracks = 0;
    int missing_tracks = 0;

    for (size_t t = 0; t < tracks; t++) {
        const uint8_t *track = nib_data + t * track_size;
        struct track_stats s16;
        struct track_stats s13;
        analyze_track_6and2(track, track_size, &s16);
        analyze_track_5and3(track, track_size, &s13);
        bool use13 = stats_better(&s13, true, &s16);
        const struct track_stats *best = use13 ? &s13 : &s16;
        int expected = use13 ? DOS32_SECTORS : DOS33_SECTORS;
        if (stats_has_anomaly(best, expected)) anomaly_tracks++;
        if (best->missing_sectors > 0) missing_tracks++;
        if (best->checksum_bad > 0) checksum_bad_tracks++;
        if (best->duplicate_sectors > 0) duplicate_tracks++;
        if (best->addr_fields > 0 && best->data_fields == 0) weak_tracks++;
    }

    bool suspicious = anomaly_tracks > 0 || weak_tracks > 0;
    if (json_mode) {
        printf("{\"input\":\"");
        json_escape(stdout, path);
        printf("\",\"tracks\":%zu,\"suspicious\":%s", tracks, suspicious ? "true" : "false");
        printf(",\"findings\":{");
        printf("\"anomaly_tracks\":%d,", anomaly_tracks);
        printf("\"weak_bit_like_tracks\":%d,", weak_tracks);
        printf("\"checksum_bad_tracks\":%d,", checksum_bad_tracks);
        printf("\"duplicate_sector_tracks\":%d,", duplicate_tracks);
        printf("\"missing_sector_tracks\":%d", missing_tracks);
        printf("}}\n");
    } else {
        printf("Protection scan: %s\n", path);
        printf("  Tracks: %zu\n", tracks);
        printf("  suspicious: %s\n", suspicious ? "yes" : "no");
        printf("  anomaly_tracks: %d\n", anomaly_tracks);
        printf("  weak_bit_like_tracks: %d\n", weak_tracks);
        printf("  checksum_bad_tracks: %d\n", checksum_bad_tracks);
        printf("  duplicate_sector_tracks: %d\n", duplicate_tracks);
        printf("  missing_sector_tracks: %d\n", missing_tracks);
    }

    free_disk_payload(&payload);
    return 0;
}

static int cmd_preserve_copy(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage();
        return 1;
    }
    const char *input = argv[2];
    const char *output = argv[3];
    bool allow_lossy = false;
    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--allow-lossy") == 0) {
            allow_lossy = true;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            return 1;
        }
    }
    if (!path_has_ext(output, "woz")) {
        fprintf(stderr, "preserve-copy output must be .woz\n");
        return 1;
    }
    if (!path_has_ext(input, "woz")) {
        if (!allow_lossy) {
            fprintf(stderr, "Refusing lossy conversion for non-WOZ input (use --allow-lossy)\n");
            return 1;
        }
        fprintf(stderr, "Lossy preserve-copy is not yet implemented for non-WOZ input\n");
        return 1;
    }
    uint8_t *data = NULL;
    size_t size = 0;
    if (read_file(input, &data, &size) < 0) {
        fprintf(stderr, "Failed to read input: %s\n", input);
        return 1;
    }
    if (write_file(output, data, size) < 0) {
        fprintf(stderr, "Failed to write output: %s\n", output);
        free(data);
        return 1;
    }
    free(data);
    printf("Preserved WOZ copy: %s -> %s\n", input, output);
    return 0;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        print_usage();
        return 1;
    }

    if (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
        print_usage();
        return 0;
    }
    if (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-V") == 0) {
        printf("diskiigs %s (Project Rosetta Toolchain)\n", DISKIIGS_VERSION_STRING);
        printf("commit %s\n", ROSETTA_GIT_COMMIT);
        return 0;
    }

    if (strcmp(argv[1], "create") == 0) return cmd_create(argc, argv);
    if (strcmp(argv[1], "format") == 0) return cmd_format(argc, argv);
    if (strcmp(argv[1], "make") == 0) return cmd_make(argc, argv);
    if (strcmp(argv[1], "convert") == 0) return cmd_convert(argc, argv);
    if (strcmp(argv[1], "img2-info") == 0) return cmd_img2_info(argc, argv);
    if (strcmp(argv[1], "img2-convert") == 0) return cmd_img2_convert(argc, argv);
    if (strcmp(argv[1], "img2-repack") == 0) return cmd_img2_repack(argc, argv);
    if (strcmp(argv[1], "rwts-scan") == 0) return cmd_rwts_scan(argc, argv);
    if (strcmp(argv[1], "rwts-extract") == 0) return cmd_rwts_extract(argc, argv);
    if (strcmp(argv[1], "protect-scan") == 0) return cmd_protect_scan(argc, argv);
    if (strcmp(argv[1], "preserve-copy") == 0) return cmd_preserve_copy(argc, argv);
    if (strcmp(argv[1], "softswitch-scan") == 0) return cmd_softswitch_scan(argc, argv);
    if (strcmp(argv[1], "smartport-info") == 0) return cmd_smartport_info(argc, argv);
    if (strcmp(argv[1], "smartport-extract") == 0) return cmd_smartport_extract(argc, argv);
    if (strcmp(argv[1], "smartport-build") == 0) return cmd_smartport_build(argc, argv);
    if (strcmp(argv[1], "smartport-verify") == 0) return cmd_smartport_verify(argc, argv);
    if (strcmp(argv[1], "info") == 0) return cmd_info(argc, argv);
    if (strcmp(argv[1], "list") == 0) return cmd_list(argc, argv);
    if (strcmp(argv[1], "stat") == 0) return cmd_stat(argc, argv);
    if (strcmp(argv[1], "extract") == 0) return cmd_extract(argc, argv);
    if (strcmp(argv[1], "extract-all") == 0) return cmd_extract_all(argc, argv);
    if (strcmp(argv[1], "add") == 0) return cmd_add(argc, argv);
    if (strcmp(argv[1], "add-forked") == 0) return cmd_add_forked(argc, argv);
    if (strcmp(argv[1], "build") == 0) return cmd_manifest_build(argc, argv);
    if (strcmp(argv[1], "verify") == 0) return cmd_manifest_verify(argc, argv);
    if (strcmp(argv[1], "delete") == 0) return cmd_delete(argc, argv);
    if (strcmp(argv[1], "rename") == 0) return cmd_rename(argc, argv);
    if (strcmp(argv[1], "mkdir") == 0) return cmd_mkdir(argc, argv);
    if (strcmp(argv[1], "dump-block") == 0) return cmd_dump_block(argc, argv);
    if (strcmp(argv[1], "dos33-info") == 0) return cmd_dos33_info(argc, argv);
    if (strcmp(argv[1], "dos33-list") == 0) return cmd_dos33_list(argc, argv);
    if (strcmp(argv[1], "dos33-extract") == 0) return cmd_dos33_extract(argc, argv);
    if (strcmp(argv[1], "dos33-extract-all") == 0) return cmd_dos33_extract_all(argc, argv);
    if (strcmp(argv[1], "dos33-convert") == 0) return cmd_dos33_convert(argc, argv);
    if (strcmp(argv[1], "dos32-info") == 0) return cmd_dos32_info(argc, argv);
    if (strcmp(argv[1], "dos32-list") == 0) return cmd_dos32_list(argc, argv);
    if (strcmp(argv[1], "dos32-extract") == 0) return cmd_dos32_extract(argc, argv);
    if (strcmp(argv[1], "dos32-extract-all") == 0) return cmd_dos32_extract_all(argc, argv);
    if (strcmp(argv[1], "dos32-convert") == 0) return cmd_dos32_convert(argc, argv);
    if (strcmp(argv[1], "woz-info") == 0) return cmd_woz_info(argc, argv);
    if (strcmp(argv[1], "woz-extract") == 0) return cmd_woz_extract(argc, argv);
    if (strcmp(argv[1], "woz-extract-track") == 0) return cmd_woz_extract_track(argc, argv);
    if (strcmp(argv[1], "woz-scan") == 0) return cmd_woz_scan(argc, argv);
    if (strcmp(argv[1], "woz-convert") == 0) return cmd_woz_convert(argc, argv);
    if (strcmp(argv[1], "nib-info") == 0) return cmd_nib_info(argc, argv);
    if (strcmp(argv[1], "nib-extract-track") == 0) return cmd_nib_extract_track(argc, argv);
    if (strcmp(argv[1], "nib-scan") == 0) return cmd_nib_scan(argc, argv);
    if (strcmp(argv[1], "nib-convert") == 0) return cmd_nib_convert(argc, argv);
    if (strcmp(argv[1], "shk-info") == 0) return cmd_shk_info(argc, argv);
    if (strcmp(argv[1], "shk-list") == 0) return cmd_shk_list(argc, argv);
    if (strcmp(argv[1], "shk-extract") == 0) return cmd_shk_extract(argc, argv);

    print_usage();
    return 1;
}
