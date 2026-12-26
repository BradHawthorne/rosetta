/* Manifest volume builder.  GSOS61-51.
 *
 * diskiigs build --manifest FILE -o OUT
 * diskiigs verify --manifest FILE DISK
 *
 * Files are added in manifest order.  Timestamps come from
 * SOURCE_DATE_EPOCH, which libdisk already honours, so two builds of
 * one manifest are the same bytes.  verify compares type, aux, and
 * both forks, and names the path when they differ.
 */
#include "manifest_volume.h"

#include "diskiigs_util.h"
#include "libdisk.h"
#include "prodos_bootblock.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HOST_PATH_MAX 1024

typedef struct {
    char path[LIBDISK_PATH_MAX];
    char data_rel[HOST_PATH_MAX];
    char rsrc_rel[HOST_PATH_MAX];
    int has_data;
    int has_rsrc;
    int has_path;
    int has_type;
    int has_aux;
    uint8_t type;
    uint16_t aux;
} manifest_file_t;

typedef struct {
    char volume[16];
    uint32_t blocks;
    int bootable;
    int has_volume;
    int has_blocks;
    int has_bootable;
    int has_files;
    manifest_file_t *files;
    size_t count;
    size_t cap;
} manifest_t;

typedef struct {
    const char *p;
    const char *end;
    const char *err;
} js_t;

static void manifest_free(manifest_t *m) {
    free(m->files);
    m->files = NULL;
    m->count = m->cap = 0;
}

static void skip_ws(js_t *j) {
    while (j->p < j->end && isspace((unsigned char)*j->p)) j->p++;
}

static int peekc(js_t *j) {
    skip_ws(j);
    return j->p < j->end ? (unsigned char)*j->p : 0;
}

static int fail_js(js_t *j, const char *msg) {
    j->err = msg;
    return -1;
}

static int eatc(js_t *j, char c) {
    if (peekc(j) != (unsigned char)c) return fail_js(j, "unexpected token");
    j->p++;
    return 0;
}

static int parse_string(js_t *j, char *out, size_t cap) {
    if (eatc(j, '"') < 0) return -1;
    size_t n = 0;
    while (j->p < j->end && *j->p != '"') {
        unsigned char c = (unsigned char)*j->p++;
        if (c == '\\') {
            if (j->p >= j->end) return fail_js(j, "truncated escape");
            char e = *j->p++;
            if (e == '"' || e == '\\' || e == '/') c = (unsigned char)e;
            else if (e == 'n') c = '\n';
            else if (e == 't') c = '\t';
            else if (e == 'r') c = '\r';
            else return fail_js(j, "unsupported escape");
        }
        if (c < 0x20) return fail_js(j, "control character in string");
        if (n + 1 >= cap) return fail_js(j, "string is too long");
        out[n++] = (char)c;
    }
    if (j->p >= j->end || *j->p != '"') return fail_js(j, "unterminated string");
    j->p++;
    out[n] = '\0';
    return 0;
}

static int parse_u32(js_t *j, uint32_t *out) {
    skip_ws(j);
    if (j->p >= j->end || !isdigit((unsigned char)*j->p))
        return fail_js(j, "expected a number");
    unsigned long v = 0;
    while (j->p < j->end && isdigit((unsigned char)*j->p)) {
        v = v * 10u + (unsigned)(*j->p - '0');
        if (v > 65535ul) return fail_js(j, "number is out of range");
        j->p++;
    }
    *out = (uint32_t)v;
    return 0;
}

static int parse_bool(js_t *j, int *out) {
    skip_ws(j);
    if (j->end - j->p >= 4 && memcmp(j->p, "true", 4) == 0) {
        j->p += 4;
        *out = 1;
        return 0;
    }
    if (j->end - j->p >= 5 && memcmp(j->p, "false", 5) == 0) {
        j->p += 5;
        *out = 0;
        return 0;
    }
    return fail_js(j, "expected true or false");
}

static int parse_hex_field(const char *text, int bits, unsigned *out) {
    if (!text || !out) return -1;
    if (text[0] == '$') text++;
    char *end = NULL;
    unsigned long v = strtoul(text, &end, 16);
    unsigned max = bits == 8 ? 0xFFul : 0xFFFFul;
    if (!end || *end != '\0' || text[0] == '\0' || v > max) return -1;
    *out = (unsigned)v;
    return 0;
}

static int add_file_slot(manifest_t *m, manifest_file_t *slot) {
    if (m->count == m->cap) {
        size_t cap = m->cap ? m->cap * 2 : 8;
        manifest_file_t *grown = realloc(m->files, cap * sizeof(*grown));
        if (!grown) return -1;
        m->files = grown;
        m->cap = cap;
    }
    m->files[m->count++] = *slot;
    return 0;
}

static int parse_file_object(js_t *j, manifest_t *m) {
    manifest_file_t slot;
    memset(&slot, 0, sizeof(slot));
    if (eatc(j, '{') < 0) return -1;
    if (peekc(j) == '}') {
        j->p++;
        return fail_js(j, "file entry is empty");
    }
    for (;;) {
        char key[32];
        if (parse_string(j, key, sizeof(key)) < 0) return -1;
        if (eatc(j, ':') < 0) return -1;
        if (strcmp(key, "path") == 0) {
            if (slot.has_path) return fail_js(j, "duplicate path");
            if (parse_string(j, slot.path, sizeof(slot.path)) < 0) return -1;
            slot.has_path = 1;
        } else if (strcmp(key, "data") == 0) {
            if (slot.has_data) return fail_js(j, "duplicate data");
            if (parse_string(j, slot.data_rel, sizeof(slot.data_rel)) < 0) return -1;
            slot.has_data = 1;
        } else if (strcmp(key, "rsrc") == 0) {
            if (slot.has_rsrc) return fail_js(j, "duplicate rsrc");
            if (parse_string(j, slot.rsrc_rel, sizeof(slot.rsrc_rel)) < 0) return -1;
            slot.has_rsrc = 1;
        } else if (strcmp(key, "type") == 0) {
            char text[16];
            unsigned v = 0;
            if (slot.has_type) return fail_js(j, "duplicate type");
            if (parse_string(j, text, sizeof(text)) < 0) return -1;
            if (parse_hex_field(text, 8, &v) < 0) return fail_js(j, "type is not a hex byte");
            slot.type = (uint8_t)v;
            slot.has_type = 1;
        } else if (strcmp(key, "aux") == 0) {
            char text[16];
            unsigned v = 0;
            if (slot.has_aux) return fail_js(j, "duplicate aux");
            if (parse_string(j, text, sizeof(text)) < 0) return -1;
            if (parse_hex_field(text, 16, &v) < 0) return fail_js(j, "aux is not a hex word");
            slot.aux = (uint16_t)v;
            slot.has_aux = 1;
        } else {
            return fail_js(j, "unknown file field");
        }
        if (peekc(j) == ',') {
            j->p++;
            continue;
        }
        break;
    }
    if (eatc(j, '}') < 0) return -1;
    if (!slot.has_path || !slot.has_data || !slot.has_type || !slot.has_aux)
        return fail_js(j, "file entry needs path, data, type and aux");
    if (add_file_slot(m, &slot) < 0) return fail_js(j, "out of memory");
    return 0;
}

static int parse_files(js_t *j, manifest_t *m) {
    if (eatc(j, '[') < 0) return -1;
    if (peekc(j) == ']') {
        j->p++;
        return 0;
    }
    for (;;) {
        if (parse_file_object(j, m) < 0) return -1;
        if (peekc(j) == ',') {
            j->p++;
            continue;
        }
        break;
    }
    return eatc(j, ']');
}

static int parse_manifest_text(const char *text, size_t len, manifest_t *m) {
    js_t j = { text, text + len, NULL };
    memset(m, 0, sizeof(*m));
    m->blocks = 1600;
    memcpy(m->volume, "ROSETTA", 8);
    if (eatc(&j, '{') < 0) goto bad;
    if (peekc(&j) == '}') {
        j.err = "manifest has no files";
        goto bad;
    }
    for (;;) {
        char key[32];
        if (parse_string(&j, key, sizeof(key)) < 0) goto bad;
        if (eatc(&j, ':') < 0) goto bad;
        if (strcmp(key, "volume") == 0) {
            char name[32];
            if (m->has_volume) { j.err = "duplicate volume"; goto bad; }
            if (parse_string(&j, name, sizeof(name)) < 0) goto bad;
            if (!libdisk_name_is_valid(name)) { j.err = "volume name is not a ProDOS name"; goto bad; }
            memcpy(m->volume, name, strlen(name) + 1);
            m->has_volume = 1;
        } else if (strcmp(key, "blocks") == 0) {
            if (m->has_blocks) { j.err = "duplicate blocks"; goto bad; }
            if (parse_u32(&j, &m->blocks) < 0) goto bad;
            if (m->blocks < 280 || m->blocks > 65535) { j.err = "blocks must be 280..65535"; goto bad; }
            m->has_blocks = 1;
        } else if (strcmp(key, "bootable") == 0) {
            if (m->has_bootable) { j.err = "duplicate bootable"; goto bad; }
            if (parse_bool(&j, &m->bootable) < 0) goto bad;
            m->has_bootable = 1;
        } else if (strcmp(key, "files") == 0) {
            if (m->has_files) { j.err = "duplicate files"; goto bad; }
            if (parse_files(&j, m) < 0) goto bad;
            m->has_files = 1;
        } else {
            j.err = "unknown manifest field";
            goto bad;
        }
        if (peekc(&j) == ',') {
            j.p++;
            continue;
        }
        break;
    }
    if (eatc(&j, '}') < 0) goto bad;
    if (peekc(&j) != 0) { j.err = "trailing data after manifest"; goto bad; }
    if (!m->has_files) { j.err = "manifest has no files"; goto bad; }
    return 0;
bad:
    fprintf(stderr, "manifest: %s\n", j.err ? j.err : "parse error");
    manifest_free(m);
    return -1;
}

static int path_same(const char *a, const char *b) {
    while (*a && *b) {
        unsigned char ca = (unsigned char)*a++;
        unsigned char cb = (unsigned char)*b++;
        if (ca >= 'a' && ca <= 'z') ca = (unsigned char)(ca - 32);
        if (cb >= 'a' && cb <= 'z') cb = (unsigned char)(cb - 32);
        if (ca == '\\') ca = '/';
        if (cb == '\\') cb = '/';
        if (ca != cb) return 0;
    }
    return *a == '\0' && *b == '\0';
}

static int validate_prodos_path(const char *path) {
    if (!path || !path[0] || strlen(path) >= LIBDISK_PATH_MAX) return -1;
    const char *p = path;
    int parts = 0;
    while (*p) {
        if (*p == '/' || *p == '\\') return -1;
        const char *start = p;
        while (*p && *p != '/' && *p != '\\') p++;
        size_t n = (size_t)(p - start);
        char seg[16];
        if (n == 0 || n > 15) return -1;
        memcpy(seg, start, n);
        seg[n] = '\0';
        if (!libdisk_name_is_valid(seg)) return -1;
        parts++;
        if (*p == '/' || *p == '\\') {
            p++;
            if (*p == '\0') return -1;
        }
    }
    return parts > 0 ? 0 : -1;
}

static int check_unique(const manifest_t *m) {
    for (size_t i = 0; i < m->count; i++) {
        if (validate_prodos_path(m->files[i].path) < 0) {
            fprintf(stderr, "manifest: %s is not a ProDOS path\n", m->files[i].path);
            return -1;
        }
        for (size_t k = 0; k < i; k++) {
            if (path_same(m->files[i].path, m->files[k].path)) {
                fprintf(stderr, "manifest: %s is listed twice\n", m->files[i].path);
                return -1;
            }
        }
    }
    return 0;
}

static int manifest_dir(const char *manifest_path, char *out, size_t cap) {
    const char *slash = strrchr(manifest_path, '/');
    const char *bslash = strrchr(manifest_path, '\\');
    const char *cut = slash;
    if (bslash && (!cut || bslash > cut)) cut = bslash;
    if (!cut) {
        snprintf(out, cap, ".");
        return 0;
    }
    size_t n = (size_t)(cut - manifest_path);
    if (n + 1 > cap) return -1;
    memcpy(out, manifest_path, n);
    out[n] = '\0';
    if (n == 0) snprintf(out, cap, "/");
    return 0;
}

static int host_is_absolute(const char *path) {
    if (!path || !path[0]) return 0;
    if (path[0] == '/' || path[0] == '\\') return 1;
    return path[1] == ':' && ((path[0] >= 'A' && path[0] <= 'Z') ||
                              (path[0] >= 'a' && path[0] <= 'z'));
}

static int host_join(const char *dir, const char *rel, char *out, size_t cap) {
    if (host_is_absolute(rel) || strcmp(rel, "-") == 0) {
        snprintf(out, cap, "%s", rel);
        return 0;
    }
#ifdef _WIN32
    snprintf(out, cap, "%s\\%s", dir, rel);
#else
    snprintf(out, cap, "%s/%s", dir, rel);
#endif
    return 0;
}

static int read_host_fork(const char *dir, const char *rel, uint8_t **data, size_t *size) {
    *data = NULL;
    *size = 0;
    if (!rel || strcmp(rel, "-") == 0) return 0;
    char full[HOST_PATH_MAX];
    if (host_join(dir, rel, full, sizeof(full)) < 0) return -1;
    if (diskutil_read_file(full, data, size) < 0) {
        fprintf(stderr, "manifest: cannot read %s\n", full);
        return -1;
    }
    return 0;
}

static int ensure_parents(disk_image_t *disk, const char *path) {
    char buf[LIBDISK_PATH_MAX];
    snprintf(buf, sizeof(buf), "%s", path);
    char *slash = strrchr(buf, '/');
    char *bslash = strrchr(buf, '\\');
    if (bslash && (!slash || bslash > slash)) slash = bslash;
    if (!slash) return 0;
    *slash = '\0';
    if (buf[0] == '\0') return 0;
    if (libdisk_make_dir(disk, buf) < 0) {
        fprintf(stderr, "manifest: cannot create directory %s\n", buf);
        return -1;
    }
    return 0;
}

static int install_boot(disk_image_t *disk) {
    uint8_t blk[PRODOS_BLOCK_SIZE];
    memset(blk, 0, sizeof(blk));
    if (PRODOS_BOOTBLOCK_LEN > sizeof(blk)) return -1;
    memcpy(blk, PRODOS_BOOTBLOCK, PRODOS_BOOTBLOCK_LEN);
    return libdisk_write_block(disk, 0, blk);
}

static disk_format_t format_for_output(const char *path) {
    /* ROS-004: decide by the basename's final extension, case-insensitively,
     * not by a substring of the whole path. */
    if (!path) return DISK_FMT_PO;
    if (diskutil_path_has_ext(diskutil_basename(path), "2mg")) return DISK_FMT_2MG;
    return DISK_FMT_PO;
}

static int forks_match(const uint8_t *got, size_t got_n, const uint8_t *want, size_t want_n) {
    if (got_n != want_n) return 0;
    if (want_n == 0) return 1;
    return memcmp(got, want, want_n) == 0;
}

static int verify_disk(disk_image_t *disk, const manifest_t *m, const char *dir) {
    for (size_t i = 0; i < m->count; i++) {
        const manifest_file_t *f = &m->files[i];
        libdisk_dirent_t ent;
        if (libdisk_stat(disk, f->path, &ent) < 0) {
            fprintf(stderr, "verify: %s is not on the volume\n", f->path);
            return -1;
        }
        if (ent.file_type != f->type) {
            fprintf(stderr, "verify: %s type is $%02X, manifest says $%02X\n",
                    f->path, ent.file_type, f->type);
            return -1;
        }
        if (ent.aux_type != f->aux) {
            fprintf(stderr, "verify: %s aux is $%04X, manifest says $%04X\n",
                    f->path, ent.aux_type, f->aux);
            return -1;
        }
        if (f->has_rsrc && ent.storage_type != 0x05) {
            fprintf(stderr, "verify: %s has no resource fork\n", f->path);
            return -1;
        }
        if (!f->has_rsrc && ent.storage_type == 0x05) {
            fprintf(stderr, "verify: %s has a resource fork the manifest did not list\n", f->path);
            return -1;
        }

        uint8_t *want = NULL, *got = NULL;
        size_t want_n = 0, got_n = 0;
        int rc = read_host_fork(dir, f->data_rel, &want, &want_n);
        if (rc == 0)
            rc = libdisk_read_fork(disk, f->path, LIBDISK_FORK_DATA, &got, &got_n, NULL, NULL);
        if (rc == 0 && !forks_match(got, got_n, want, want_n)) {
            fprintf(stderr, "verify: %s data fork does not match %s\n", f->path, f->data_rel);
            rc = -1;
        }
        free(want);
        free(got);
        want = got = NULL;
        if (rc < 0) return -1;

        if (!f->has_rsrc) continue;
        want_n = got_n = 0;
        rc = read_host_fork(dir, f->rsrc_rel, &want, &want_n);
        if (rc == 0)
            rc = libdisk_read_fork(disk, f->path, LIBDISK_FORK_RSRC, &got, &got_n, NULL, NULL);
        if (rc == 0 && !forks_match(got, got_n, want, want_n)) {
            fprintf(stderr, "verify: %s resource fork does not match %s\n", f->path, f->rsrc_rel);
            rc = -1;
        }
        free(want);
        free(got);
        if (rc < 0) return -1;
    }
    return 0;
}

static int load_manifest(const char *path, manifest_t *m, char *dir, size_t dir_cap) {
    uint8_t *raw = NULL;
    size_t raw_n = 0;
    memset(m, 0, sizeof(*m));
    if (diskutil_read_file(path, &raw, &raw_n) < 0) {
        fprintf(stderr, "manifest: cannot read %s\n", path);
        return -1;
    }
    /* The reader does not append a NUL.  Copy so the parser can stop cleanly. */
    char *text = malloc(raw_n + 1);
    if (!text) {
        free(raw);
        fprintf(stderr, "manifest: out of memory\n");
        return -1;
    }
    memcpy(text, raw, raw_n);
    text[raw_n] = '\0';
    free(raw);
    int rc = parse_manifest_text(text, raw_n, m);
    free(text);
    if (rc < 0) return -1;
    if (check_unique(m) < 0) {
        manifest_free(m);
        return -1;
    }
    if (manifest_dir(path, dir, dir_cap) < 0) {
        fprintf(stderr, "manifest: path is too long\n");
        manifest_free(m);
        return -1;
    }
    return 0;
}

/* ProDOS blocks one fork of n bytes takes: its data blocks (at least one),
 * plus a sapling index block past one block, plus a tree's master index and
 * its sub-indexes past 256 blocks (ProDOS 8 Technical Reference, B.3.2). */
static uint32_t fork_blocks(size_t n) {
    uint32_t data = (uint32_t)((n + 511) / 512);
    if (data == 0) return 1;
    if (data == 1) return 1;
    if (data <= 256) return data + 1;
    return data + 1 + (data + 255) / 256;
}

static int build_image(const manifest_t *m, const char *dir, const char *output) {
    disk_image_t *disk = libdisk_create(m->blocks, m->volume);
    if (!disk) {
        fprintf(stderr, "manifest: cannot create a %u-block volume\n", m->blocks);
        return -1;
    }
    for (size_t i = 0; i < m->count; i++) {
        const manifest_file_t *f = &m->files[i];
        uint8_t *data = NULL, *rsrc = NULL;
        size_t data_n = 0, rsrc_n = 0;
        if (ensure_parents(disk, f->path) < 0 ||
            read_host_fork(dir, f->data_rel, &data, &data_n) < 0) {
            free(data);
            libdisk_free(disk);
            return -1;
        }
        int rc;
        if (f->has_rsrc) {
            if (read_host_fork(dir, f->rsrc_rel, &rsrc, &rsrc_n) < 0) {
                free(data);
                libdisk_free(disk);
                return -1;
            }
            rc = libdisk_add_forked_file(disk, f->path, data, data_n, rsrc, rsrc_n,
                                         f->type, f->aux);
        } else {
            rc = libdisk_add_file(disk, f->path, data, data_n, f->type, f->aux);
        }
        if (rc < 0) {
            /* ROS-4: name the likely cause.  A full volume used to report
             * only "cannot add PATH", which reads like a bad path. */
            uint32_t need = fork_blocks(data_n) + (f->has_rsrc ? fork_blocks(rsrc_n) + 1 : 0);
            uint32_t have = libdisk_get_free_blocks(disk);
            if (need > have)
                fprintf(stderr, "manifest: cannot add %s: volume full (needs %u blocks, %u free of %u)\n",
                        f->path, (unsigned)need, (unsigned)have, (unsigned)m->blocks);
            else
                fprintf(stderr, "manifest: cannot add %s\n", f->path);
            free(data);
            free(rsrc);
            libdisk_free(disk);
            return -1;
        }
        free(data);
        free(rsrc);
    }
    if (m->bootable && install_boot(disk) < 0) {
        fprintf(stderr, "manifest: cannot install the boot block\n");
        libdisk_free(disk);
        return -1;
    }
    if (libdisk_save(disk, output, format_for_output(output)) < 0) {
        fprintf(stderr, "manifest: cannot write %s\n", output);
        libdisk_free(disk);
        return -1;
    }
    libdisk_free(disk);
    return 0;
}

int cmd_manifest_build(int argc, char *argv[]) {
    const char *manifest_path = NULL;
    const char *output = NULL;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--manifest") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "build: --manifest needs a file\n");
                return 1;
            }
            manifest_path = argv[i];
            continue;
        }
        if (strcmp(argv[i], "-o") == 0 || strcmp(argv[i], "--output") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "build: -o needs a path\n");
                return 1;
            }
            output = argv[i];
            continue;
        }
        fprintf(stderr, "build: unrecognized argument %s\n", argv[i]);
        return 1;
    }
    if (!manifest_path || !output) {
        fprintf(stderr, "Usage: diskiigs build --manifest FILE -o OUT\n");
        return 1;
    }

    manifest_t manifest;
    char dir[HOST_PATH_MAX];
    if (load_manifest(manifest_path, &manifest, dir, sizeof(dir)) < 0) return 1;
    int rc = build_image(&manifest, dir, output);
    if (rc == 0) {
        disk_image_t *disk = libdisk_load(output);
        if (!disk || !libdisk_is_prodos(disk) || verify_disk(disk, &manifest, dir) < 0) {
            fprintf(stderr, "verify: built image does not match the manifest\n");
            rc = -1;
        }
        libdisk_free(disk);
    }
    manifest_free(&manifest);
    if (rc == 0) printf("Built %s\n", output);
    return rc == 0 ? 0 : 1;
}

int cmd_manifest_verify(int argc, char *argv[]) {
    const char *manifest_path = NULL;
    const char *disk_path = NULL;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--manifest") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "verify: --manifest needs a file\n");
                return 1;
            }
            manifest_path = argv[i];
            continue;
        }
        if (disk_path) {
            fprintf(stderr, "verify: unrecognized argument %s\n", argv[i]);
            return 1;
        }
        disk_path = argv[i];
    }
    if (!manifest_path || !disk_path) {
        fprintf(stderr, "Usage: diskiigs verify --manifest FILE DISK\n");
        return 1;
    }

    manifest_t manifest;
    char dir[HOST_PATH_MAX];
    if (load_manifest(manifest_path, &manifest, dir, sizeof(dir)) < 0) return 1;
    disk_image_t *disk = libdisk_load(disk_path);
    if (!disk) {
        fprintf(stderr, "verify: cannot read %s\n", disk_path);
        manifest_free(&manifest);
        return 1;
    }
    if (!libdisk_is_prodos(disk)) {
        fprintf(stderr, "verify: %s is not a ProDOS volume\n", disk_path);
        libdisk_free(disk);
        manifest_free(&manifest);
        return 1;
    }
    int rc = verify_disk(disk, &manifest, dir);
    libdisk_free(disk);
    manifest_free(&manifest);
    return rc == 0 ? 0 : 1;
}
