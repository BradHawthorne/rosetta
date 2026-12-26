/**
 * @file diskiigs_util.c
 * @brief Utility functions for diskiigs
 *
 * Pure utility functions extracted from the monolithic main.c.
 * No dependencies on diskiigs-specific types or libdisk.
 */

#include "diskiigs_util.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#endif

#define PATH_BUF_SIZE 1024

/*=== Binary data reading ===*/

uint16_t diskutil_read_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

uint16_t diskutil_read_u16_be(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] << 8) | (uint16_t)p[1];
}

uint32_t diskutil_read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

uint32_t diskutil_read_u32_be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

/*=== String/path utilities ===*/

void diskutil_upper_ascii(char *s) {
    if (!s) return;
    for (; *s; s++) {
        if (*s >= 'a' && *s <= 'z') *s = (char)(*s - 32);
    }
}

void diskutil_sanitize_filename(const char *name, char *out, size_t out_size) {
    if (!out || out_size == 0) return;
    out[0] = '\0';
    if (!name) return;
    size_t len = strlen(name);
    if (len >= out_size) len = out_size - 1;
    size_t j = 0;
    for (size_t i = 0; i < len && j < out_size - 1; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c < 32 || c == '"' || c == '<' || c == '>' ||
            c == ':' || c == '/' || c == '\\' || c == '|' ||
            c == '?' || c == '*') {
            out[j++] = '_';
        } else {
            out[j++] = (char)c;
        }
    }
    out[j] = '\0';
}

const char *diskutil_basename(const char *path) {
    if (!path) return path;
    const char *name = path;
    const char *p = strrchr(path, '/');
    if (!p) p = strrchr(path, '\\');
    if (p) name = p + 1;
    return name;
}

char *diskutil_trim_ws(char *s) {
    if (!s) return s;
    while (*s && isspace((unsigned char)*s)) s++;
    if (*s == '\0') return s;
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) end--;
    *end = '\0';
    return s;
}

/*=== Parsing ===*/

bool diskutil_parse_hex_u8(const char *s, uint8_t *out) {
    if (!s || !out) return false;
    char *end = NULL;
    unsigned long v = strtoul(s, &end, 16);
    if (!end || *end != '\0' || v > 0xFF) return false;
    *out = (uint8_t)v;
    return true;
}

bool diskutil_parse_hex_u16(const char *s, uint16_t *out) {
    if (!s || !out) return false;
    char *end = NULL;
    unsigned long v = strtoul(s, &end, 16);
    if (!end || *end != '\0' || v > 0xFFFF) return false;
    *out = (uint16_t)v;
    return true;
}

bool diskutil_parse_u32(const char *s, uint32_t *out) {
    if (!s || !out) return false;
    char *end = NULL;
    unsigned long v = strtoul(s, &end, 0);
    if (!end || *end != '\0') return false;
    *out = (uint32_t)v;
    return true;
}

/*=== Path comparison ===*/

bool diskutil_path_equal(const char *a, const char *b) {
    if (!a || !b) return false;
    size_t ia = 0;
    size_t ib = 0;
    while (a[ia] && b[ib]) {
        unsigned char ca = (unsigned char)a[ia++];
        unsigned char cb = (unsigned char)b[ib++];
        if (ca == '\\') ca = '/';
        if (cb == '\\') cb = '/';
#ifdef _WIN32
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
#endif
        if (ca != cb) return false;
    }
    return a[ia] == '\0' && b[ib] == '\0';
}

bool diskutil_path_canonical(const char *path, char *out, size_t out_size) {
    if (!path || !out || out_size == 0) return false;
    out[0] = '\0';
#ifdef _WIN32
    if (!_fullpath(out, path, out_size)) return false;
    for (size_t i = 0; out[i]; i++) {
        if (out[i] == '\\') out[i] = '/';
        else if (out[i] >= 'A' && out[i] <= 'Z') out[i] = (char)(out[i] - 'A' + 'a');
    }
    return true;
#else
    if (!realpath(path, out)) return false;
    return true;
#endif
}

bool diskutil_ext_matches(const char *ext, const char *suffix) {
    if (!ext || !suffix) return false;
    while (*ext && *suffix) {
        if (tolower((unsigned char)*ext) != tolower((unsigned char)*suffix)) return false;
        ext++;
        suffix++;
    }
    return *ext == '\0' && *suffix == '\0';
}

bool diskutil_path_has_ext(const char *path, const char *ext) {
    if (!path || !ext) return false;
    const char *dot = strrchr(path, '.');
    if (!dot) return false;
    return diskutil_ext_matches(dot + 1, ext);
}

/*=== Output escaping ===*/

void diskutil_json_escape(FILE *f, const char *s) {
    if (!f) return;
    if (!s) {
        fputs("", f);
        return;
    }
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        switch (c) {
            case '\"': fputs("\\\"", f); break;
            case '\\': fputs("\\\\", f); break;
            case '\b': fputs("\\b", f); break;
            case '\f': fputs("\\f", f); break;
            case '\n': fputs("\\n", f); break;
            case '\r': fputs("\\r", f); break;
            case '\t': fputs("\\t", f); break;
            default:
                if (c < 32) fprintf(f, "\\u%04X", c);
                else fputc(c, f);
        }
    }
}

void diskutil_csv_escape(FILE *f, const char *s) {
    if (!f) return;
    if (!s) return;
    for (; *s; s++) {
        if (*s == '\"') fputc('\"', f);
        fputc(*s, f);
    }
}

/*=== Directory creation ===*/

int diskutil_ensure_dir(const char *path) {
#ifdef _WIN32
    int res = _mkdir(path);
#else
    int res = mkdir(path, 0755);
#endif
    if (res == 0 || errno == EEXIST) return 0;
    return -1;
}

int diskutil_ensure_dir_recursive(const char *path) {
    if (!path || !*path) return -1;

    char tmp[PATH_BUF_SIZE];
    size_t len = strlen(path);
    if (len >= sizeof(tmp)) return -1;
    memcpy(tmp, path, len + 1);

    size_t start = 0;
    if (len >= 2 && tmp[1] == ':') start = 2;

    size_t i = start;
    if (start == 2 && (tmp[2] == '\\' || tmp[2] == '/')) i++;
    for (; i < len; i++) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
            if (i == 0) continue;
            char saved = tmp[i];
            tmp[i] = '\0';
            if (diskutil_ensure_dir(tmp) < 0) return -1;
            tmp[i] = saved;
        }
    }
    return diskutil_ensure_dir(tmp);
}

/*=== File I/O ===*/

int diskutil_read_file(const char *path, uint8_t **out_data, size_t *out_size) {
    if (!path || !out_data || !out_size) return -1;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0) {
        fclose(f);
        return -1;
    }
    size_t alloc_size = (size_t)size;
    if (alloc_size == 0) alloc_size = 1;
    uint8_t *data = malloc(alloc_size);
    if (!data) {
        fclose(f);
        return -1;
    }
    if (size > 0 && fread(data, 1, (size_t)size, f) != (size_t)size) {
        fclose(f);
        free(data);
        return -1;
    }
    fclose(f);
    *out_data = data;
    *out_size = (size_t)size;
    return 0;
}

int diskutil_write_file(const char *path, const uint8_t *data, size_t size) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    if (size > 0 && fwrite(data, 1, size, f) != size) {
        fclose(f);
        return -1;
    }
    fclose(f);
    return 0;
}
