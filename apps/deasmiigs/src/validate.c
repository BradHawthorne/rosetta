/**
 * @file validate.c
 * @brief Round-trip validation implementation
 *
 * Validates disassembly output by reassembling and comparing.
 *
 * Part of Sprint 7.1 - Validation Framework
 */

#include "validate.h"
#include "deasmiigs.h"
#include "disasm_internal.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>

/* Platform compatibility */
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <io.h>
#include <process.h>
#define getpid _getpid
#define popen _popen
#define pclose _pclose
#define mkdir(path, mode) _mkdir(path)
#define PATH_SEP "\\"
#else
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#define PATH_SEP "/"
#endif

#ifdef _MSC_VER
#define strdup _strdup
#endif

/*===========================================================================
 * Simple MD5 Implementation (RFC 1321)
 *===========================================================================*/

/* MD5 context */
typedef struct {
    uint32_t state[4];
    uint32_t count[2];
    uint8_t buffer[64];
} md5_ctx_t;

/* MD5 constants */
static const uint32_t md5_k[64] = {
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee,
    0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
    0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be,
    0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
    0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa,
    0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
    0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed,
    0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
    0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
    0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
    0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05,
    0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
    0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039,
    0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
    0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1,
    0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391
};

static const uint8_t md5_s[64] = {
    7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
    5,  9, 14, 20, 5,  9, 14, 20, 5,  9, 14, 20, 5,  9, 14, 20,
    4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
    6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21
};

#define ROTL32(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static void md5_transform(uint32_t state[4], const uint8_t block[64]) {
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t m[16];

    for (int i = 0; i < 16; i++) {
        m[i] = (uint32_t)block[i * 4] |
               ((uint32_t)block[i * 4 + 1] << 8) |
               ((uint32_t)block[i * 4 + 2] << 16) |
               ((uint32_t)block[i * 4 + 3] << 24);
    }

    for (int i = 0; i < 64; i++) {
        uint32_t f, g;
        if (i < 16) {
            f = (b & c) | (~b & d);
            g = i;
        } else if (i < 32) {
            f = (d & b) | (~d & c);
            g = (5 * i + 1) % 16;
        } else if (i < 48) {
            f = b ^ c ^ d;
            g = (3 * i + 5) % 16;
        } else {
            f = c ^ (b | ~d);
            g = (7 * i) % 16;
        }
        uint32_t temp = d;
        d = c;
        c = b;
        b = b + ROTL32(a + f + md5_k[i] + m[g], md5_s[i]);
        a = temp;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
}

static void md5_init(md5_ctx_t *ctx) {
    ctx->state[0] = 0x67452301;
    ctx->state[1] = 0xefcdab89;
    ctx->state[2] = 0x98badcfe;
    ctx->state[3] = 0x10325476;
    ctx->count[0] = ctx->count[1] = 0;
}

static void md5_update(md5_ctx_t *ctx, const uint8_t *data, size_t len) {
    size_t idx = (ctx->count[0] >> 3) & 0x3F;

    ctx->count[0] += (uint32_t)(len << 3);
    if (ctx->count[0] < (uint32_t)(len << 3)) {
        ctx->count[1]++;
    }
    ctx->count[1] += (uint32_t)(len >> 29);

    size_t part_len = 64 - idx;
    size_t i = 0;

    if (len >= part_len) {
        memcpy(&ctx->buffer[idx], data, part_len);
        md5_transform(ctx->state, ctx->buffer);

        for (i = part_len; i + 63 < len; i += 64) {
            md5_transform(ctx->state, &data[i]);
        }
        idx = 0;
    }

    memcpy(&ctx->buffer[idx], &data[i], len - i);
}

static void md5_final(md5_ctx_t *ctx, uint8_t digest[16]) {
    static const uint8_t padding[64] = { 0x80 };
    uint8_t bits[8];

    for (int i = 0; i < 4; i++) {
        bits[i] = (uint8_t)(ctx->count[0] >> (i * 8));
        bits[i + 4] = (uint8_t)(ctx->count[1] >> (i * 8));
    }

    size_t idx = (ctx->count[0] >> 3) & 0x3F;
    size_t pad_len = (idx < 56) ? (56 - idx) : (120 - idx);

    md5_update(ctx, padding, pad_len);
    md5_update(ctx, bits, 8);

    for (int i = 0; i < 4; i++) {
        digest[i * 4] = (uint8_t)(ctx->state[i]);
        digest[i * 4 + 1] = (uint8_t)(ctx->state[i] >> 8);
        digest[i * 4 + 2] = (uint8_t)(ctx->state[i] >> 16);
        digest[i * 4 + 3] = (uint8_t)(ctx->state[i] >> 24);
    }
}

/*===========================================================================
 * Helper Functions
 *===========================================================================*/

/* Get file size */
static long get_file_size(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;

    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fclose(fp);
    return size;
}

/* Get base name from path */
static const char *get_basename(const char *path) {
    const char *p = strrchr(path, '/');
    const char *q = strrchr(path, '\\');
    if (q > p) p = q;
    return p ? p + 1 : path;
}

/* Remove file extension */
static void remove_extension(char *name) {
    char *dot = strrchr(name, '.');
    if (dot && dot > name) {
        *dot = '\0';
    }
}

/* Get current time in milliseconds */
#ifdef _WIN32
static double get_time_ms(void) {
    LARGE_INTEGER freq, count;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&count);
    return (double)count.QuadPart * 1000.0 / (double)freq.QuadPart;
}
#else
#include <sys/time.h>
static double get_time_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}
#endif

/* Find assembler executable */
static const char *find_assembler(const char *hint) {
#ifdef _WIN32
    static char path[512];
#endif

    if (hint && hint[0]) {
        return hint;
    }

    /* Try relative to current executable location */
#ifdef _WIN32
    /* On Windows, try sibling directory */
    if (GetModuleFileNameA(NULL, path, sizeof(path))) {
        char *slash = strrchr(path, '\\');
        if (slash) {
            size_t prefix_len = (size_t)(slash - path);
            {
                size_t remain = sizeof(path) - prefix_len;
                /* Multi-config (Visual Studio) layout: deasmiigs.exe lives
                 * in apps/deasmiigs/Release/, asmiigs.exe in apps/asmiigs/
                 * Release/.  Two levels up from Release\ then sideways
                 * into asmiigs\Release\.  Pre-fix had only one `..`, so
                 * `--validate` silently fell through to the bare
                 * "asmiigs.exe" fallback and cmd.exe printed "not
                 * recognized as an internal or external command". */
                snprintf(slash, remain, "\\..\\..\\asmiigs\\Release\\asmiigs.exe");
                if (_access(path, 0) == 0) return path;
                snprintf(slash, remain, "\\..\\..\\asmiigs\\Debug\\asmiigs.exe");
                if (_access(path, 0) == 0) return path;
                /* Single-config (Makefiles/Ninja) layout: both exes in
                 * the same per-app build dir (no Release/ split). */
                snprintf(slash, remain, "\\..\\asmiigs\\asmiigs.exe");
                if (_access(path, 0) == 0) return path;
                snprintf(slash, remain, "\\..\\..\\asmiigs\\asmiigs.exe");
                if (_access(path, 0) == 0) return path;
                /* Same-directory fallback (installed binaries side-by-side). */
                snprintf(slash, remain, "\\asmiigs.exe");
                if (_access(path, 0) == 0) return path;
            }
        }
    }
    /* Fallback */
    return "asmiigs.exe";
#else
    /* Resolve siblings from the executable, not the caller's working directory.
     * Validation commonly runs on a file in a temporary/project directory. */
    static char path[4096];
    char executable[4096];
    bool have_executable = false;
#ifdef __APPLE__
    uint32_t executable_size = sizeof(executable);
    if (_NSGetExecutablePath(executable, &executable_size) == 0) {
        char *resolved = realpath(executable, NULL);
        if (resolved) {
            size_t length = strlen(resolved);
            if (length < sizeof(executable)) {
                memcpy(executable, resolved, length + 1);
                have_executable = true;
            }
            free(resolved);
        }
    }
#elif defined(__linux__)
    ssize_t executable_size = readlink("/proc/self/exe", executable,
                                      sizeof(executable) - 1);
    if (executable_size > 0 && (size_t)executable_size < sizeof(executable) - 1) {
        executable[executable_size] = '\0';
        have_executable = true;
    }
#endif
    if (have_executable) {
        char *slash = strrchr(executable, '/');
        if (slash) {
            *slash = '\0';
            const char *siblings[] = {
                "asmiigs",              /* installed tools */
                "../asmiigs/asmiigs",   /* single-config build */
                NULL
            };
            for (int i = 0; siblings[i]; ++i) {
                int length = snprintf(path, sizeof(path), "%s/%s", executable, siblings[i]);
                if (length > 0 && (size_t)length < sizeof(path) && access(path, X_OK) == 0)
                    return path;
            }
        }
    }
    /* Other Unix layouts may provide the assembler through cwd or PATH. */
    const char *paths[] = {
        "./asmiigs",
        "../asmiigs/asmiigs",
        "/usr/local/bin/asmiigs",
        NULL
    };
    for (int i = 0; paths[i]; i++) {
        if (access(paths[i], X_OK) == 0) {
            return paths[i];
        }
    }
    return "asmiigs";
#endif
}

/*===========================================================================
 * Validation API Implementation
 *===========================================================================*/

const char *val_status_string(val_status_t status) {
    switch (status) {
        case VAL_STATUS_PASS:           return "PASS";
        case VAL_STATUS_PASS_SIZE_ONLY: return "PASS_SIZE_ONLY";
        case VAL_STATUS_FAIL_DECOMPILE: return "FAIL_DECOMPILE";
        case VAL_STATUS_FAIL_ASSEMBLE:  return "FAIL_ASSEMBLE";
        case VAL_STATUS_FAIL_SIZE:      return "FAIL_SIZE";
        case VAL_STATUS_FAIL_CONTENT:   return "FAIL_CONTENT";
        case VAL_STATUS_FAIL_NOT_OMF:   return "FAIL_NOT_OMF";
        case VAL_STATUS_FAIL_IO:        return "FAIL_IO";
        case VAL_STATUS_FAIL_TIMEOUT:   return "FAIL_TIMEOUT";
        default:                        return "UNKNOWN";
    }
}

bool val_md5_file(const char *file_path, char *hash_out) {
    FILE *fp = fopen(file_path, "rb");
    if (!fp) {
        hash_out[0] = '\0';
        return false;
    }

    md5_ctx_t ctx;
    md5_init(&ctx);

    uint8_t buffer[8192];
    size_t n;
    while ((n = fread(buffer, 1, sizeof(buffer), fp)) > 0) {
        md5_update(&ctx, buffer, n);
    }
    fclose(fp);

    uint8_t digest[16];
    md5_final(&ctx, digest);

    for (int i = 0; i < 16; i++) {
        snprintf(&hash_out[i * 2], 3, "%02x", digest[i]);
    }
    hash_out[32] = '\0';

    return true;
}

bool val_is_omf(const char *file_path) {
    FILE *fp = fopen(file_path, "rb");
    if (!fp) return false;

    uint8_t header[48];
    size_t n = fread(header, 1, sizeof(header), fp);
    fclose(fp);

    if (n < 48) return false;

    /* Check byte_count in first segment header */
    uint32_t byte_count = header[0] | (header[1] << 8) |
                          (header[2] << 16) | (header[3] << 24);

    if (byte_count < 48) return false;

    /* OMF v2.1 segment header, offsets 0x0E and 0x0F:
     *   +0x0E  NUMLEN   -- width in bytes of every number in the segment body
     *   +0x0F  VERSION  -- 1 or 2
     *
     * This read `header[14]` (NUMLEN) and tested it against {1,2}. asmiigs
     * always writes 4 there (`libs/lib65816/src/omf.c:2261-2262`), so the test
     * always failed and val_is_omf() rejected EVERY OMF this toolchain produces
     * -- reported as "Skipped", with "content_verified": true still in the
     * JSON. The canonical reader has always used the right offsets
     * (`omf.c:1792-1793`: `num_len = hdr[14]; version = hdr[15]`); the comment
     * that used to sit here asserted the opposite and cited that line as
     * agreeing, which is how a previous reader "fixed" it in the wrong
     * direction. Ledger DSM-02. */
    uint8_t version = header[15];   /* VERSION, not NUMLEN */
    if (version != 1 && version != 2) return false;

    return true;
}

bool val_compare_files(const char *file1, const char *file2,
                       uint32_t *first_diff, uint32_t *diff_count) {
    FILE *fp1 = fopen(file1, "rb");
    FILE *fp2 = fopen(file2, "rb");

    if (!fp1 || !fp2) {
        if (fp1) fclose(fp1);
        if (fp2) fclose(fp2);
        return false;
    }

    *first_diff = 0;
    *diff_count = 0;

    uint8_t buf1[4096], buf2[4096];
    uint32_t offset = 0;
    bool found_first = false;
    bool identical = true;

    while (1) {
        size_t n1 = fread(buf1, 1, sizeof(buf1), fp1);
        size_t n2 = fread(buf2, 1, sizeof(buf2), fp2);

        size_t n = (n1 < n2) ? n1 : n2;

        for (size_t i = 0; i < n; i++) {
            if (buf1[i] != buf2[i]) {
                if (!found_first) {
                    *first_diff = offset + (uint32_t)i;
                    found_first = true;
                }
                (*diff_count)++;
                identical = false;
            }
        }

        /* Different lengths */
        if (n1 != n2) {
            identical = false;
            if (!found_first) {
                *first_diff = offset + (uint32_t)n;
            }
            /* Count remaining bytes as differences */
            size_t extra = (n1 > n2) ? (n1 - n2) : (n2 - n1);
            *diff_count += (uint32_t)extra;
        }

        offset += (uint32_t)n;

        if (n1 < sizeof(buf1) && n2 < sizeof(buf2)) {
            break;
        }
    }

    fclose(fp1);
    fclose(fp2);

    return identical;
}

/*---------------------------------------------------------------------------
 * OMF segment-body extraction (raw-binary round-trip support)
 *
 * asmiigs always emits OMF: a segment header (>= 44 bytes) followed by a
 * record stream (CONST / LCONST / DS / reloc / END).  A flat binary can
 * therefore NEVER match the rebuilt file byte-for-byte -- the code lives
 * inside those records, behind a header.  This reconstitutes the segment body
 * (exactly the bytes that would be loaded at ORG) so it can be compared to the
 * original binary directly.
 *
 * Note DS emits zero-fill and contributes length, so the body is frequently
 * larger than the OMF file that encodes it; a naive "find the original bytes
 * contiguously in the OMF" shortcut gives false failures on any source with
 * zero runs.
 *
 * Header offsets are OMF v2.1 (GS/OS Reference, Appendix F):
 *   BYTECNT@$00  NUMLEN@$0E  DISPDATA@$2A
 * Only the first segment is extracted -- asmiigs emits one segment per source
 * file for the flat-binary case.
 *-------------------------------------------------------------------------*/
/* Ledger DSM-17 helpers. */
static size_t val_read_num(const unsigned char *p, unsigned numlen) {
    size_t v = 0;
    for (unsigned i = 0; i < numlen && i < 8; i++) v |= (size_t)p[i] << (i * 8);
    return v;
}

/* Strides an OMF postfix expression to its $00 End, with lib65816's operand
 * widths (omf.c:924-956).  False on a truncated or invalid stream: a body
 * extractor that guesses at a length produces a plausible wrong answer, which
 * is the failure mode this whole entry is about. */
static bool val_expr_stride(const unsigned char *d, size_t n, size_t *io) {
    size_t p = *io;
    while (1) {
        if (p >= n) return false;
        unsigned op = d[p++];
        if (op == 0x00) break;
        if (op <= 0x15 || op == 0x80) continue;
        if (op == 0x81 || op == 0x87) { if (p + 4 > n) return false; p += 4; continue; }
        if (op >= 0x82 && op <= 0x86) {
            if (p >= n) return false;
            size_t nl = d[p++];
            if (p + nl > n) return false;
            p += nl; continue;
        }
        return false;
    }
    *io = p;
    return true;
}

static bool val_extract_omf_body(const char *omf_path, const char *out_path,
                                 char *err, size_t errsz) {
    FILE *fp = fopen(omf_path, "rb");
    if (!fp) {
        snprintf(err, errsz, "Cannot open rebuilt OMF: %s", strerror(errno));
        return false;
    }
    fseek(fp, 0, SEEK_END);
    long fsz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (fsz < 44) {
        fclose(fp);
        snprintf(err, errsz, "Rebuilt OMF too small (%ld bytes)", fsz);
        return false;
    }
    unsigned char *d = malloc((size_t)fsz);
    if (!d) { fclose(fp); snprintf(err, errsz, "Out of memory"); return false; }
    if (fread(d, 1, (size_t)fsz, fp) != (size_t)fsz) {
        free(d); fclose(fp);
        snprintf(err, errsz, "Short read on rebuilt OMF");
        return false;
    }
    fclose(fp);

    unsigned numlen  = d[0x0E] ? d[0x0E] : 4;
    size_t   dispdata = (size_t)d[0x2A] | ((size_t)d[0x2B] << 8);
    if (dispdata < 44 || dispdata >= (size_t)fsz) {
        free(d);
        snprintf(err, errsz, "Bad OMF DISPDATA (%zu)", dispdata);
        return false;
    }

    size_t cap = 65536, len = 0;
    unsigned char *body = malloc(cap);
    if (!body) { free(d); snprintf(err, errsz, "Out of memory"); return false; }

    #define VAL_NEED(n) do {                                             \
        while (len + (n) > cap) {                                        \
            size_t nc = cap * 2;                                         \
            unsigned char *nb = realloc(body, nc);                       \
            if (!nb) { free(body); free(d);                              \
                       snprintf(err, errsz, "Out of memory"); return false; } \
            body = nb; cap = nc;                                         \
        } } while (0)

    size_t p = dispdata;
    bool saw_end = false;
    while (p < (size_t)fsz) {
        unsigned op = d[p];
        if (op == 0x00) { saw_end = true; break; }          /* END */
        if (op <= 0xDF) {                                    /* CONST: op = count */
            size_t n = op;
            if (p + 1 + n > (size_t)fsz) break;
            VAL_NEED(n); memcpy(body + len, d + p + 1, n); len += n; p += 1 + n;
        } else if (op == 0xF1) {                             /* DS: zero fill */
            if (p + 5 > (size_t)fsz) break;
            size_t n = (size_t)d[p+1] | ((size_t)d[p+2] << 8) |
                       ((size_t)d[p+3] << 16) | ((size_t)d[p+4] << 24);
            if (n > (size_t)fsz * 64u + 65536u) break;       /* sanity bound */
            VAL_NEED(n); memset(body + len, 0, n); len += n; p += 5;
        } else if (op == 0xF2) {                             /* LCONST */
            if (p + 5 > (size_t)fsz) break;
            size_t n = (size_t)d[p+1] | ((size_t)d[p+2] << 8) |
                       ((size_t)d[p+3] << 16) | ((size_t)d[p+4] << 24);
            if (p + 5 + n > (size_t)fsz) break;
            VAL_NEED(n); memcpy(body + len, d + p + 5, n); len += n; p += 5 + n;
        } else if (op == 0xE0) {                             /* ALIGN */
            /* Ledger DSM-17: ALIGN and ORG were strided over and their effect on
             * the location counter ignored, so a segment using either produced a
             * body with the gap MISSING -- shorter than the real image, and every
             * byte after the gap shifted.  A byte comparison against such a body
             * reports a difference at the first byte after the first ALIGN.  Pad
             * the extracted body to match. */
            if (p + 1 + numlen > (size_t)fsz) break;
            size_t a = val_read_num(d + p + 1, numlen);
            if (a > 1 && a <= 65536u && (len % a) != 0) {
                size_t pad = a - (len % a);
                VAL_NEED(pad); memset(body + len, 0, pad); len += pad;
            }
            p += 1 + numlen;
        } else if (op == 0xE1) {                             /* ORG */
            if (p + 1 + numlen > (size_t)fsz) break;
            size_t org = val_read_num(d + p + 1, numlen);
            /* Segment-relative: ORG names the offset the next byte occupies.
             * Only a FORWARD org can be honoured by padding; a backward one
             * would need to overwrite already-emitted bytes, which a linear
             * extractor cannot do -- so stop rather than emit a wrong body. */
            if (org > len) {
                size_t pad = org - len;
                if (pad > (size_t)fsz * 64u + 65536u) break;
                VAL_NEED(pad); memset(body + len, 0, pad); len += pad;
            } else if (org < len) {
                break;
            }
            p += 1 + numlen;
        } else if (op == 0xE2) {                             /* RELOC */
            p += 1 + 2 + numlen + numlen;
        } else if (op == 0xE3) {                             /* INTERSEG */
            /* Ledger DSM-17: was `1 + 2 + numlen + 2 + numlen` = 13 with
             * numlen 4, which omits the 2-byte FILE NUMBER.  lib65816's
             * `rd_interseg` (omf.c:1081) reads size(1) shift(1) offset(4)
             * file(2) seg(2) target(4) = 15 with the opcode.  Thirteen bytes
             * left the walk two bytes into the record, so the next `op` read
             * was the high half of the target address -- and the extractor then
             * reported a failure at a bogus offset in a perfectly good file. */
            p += 1 + 2 + numlen + 2 + 2 + numlen;
        } else if (op == 0xF5) {                             /* cRELOC */
            p += 1 + 2 + 2 + 2;
        } else if (op == 0xF6) {                             /* cINTERSEG */
            p += 1 + 2 + 1 + 2 + 2;
        } else if (op == 0xE4 || op == 0xE5) {               /* USING / STRONG */
            /* Ledger DSM-17: every record type below fell to the `else break`,
             * which STOPS EXTRACTION and reports whatever had accumulated as the
             * body.  A truncated body is not a failure the caller can see -- it
             * looks like a short segment.  These records carry no image bytes;
             * they just have to be strided correctly. */
            if (p + 2 > (size_t)fsz) break;
            size_t nl = d[p+1];
            if (p + 2 + nl > (size_t)fsz) break;
            p += 2 + nl;
        } else if (op == 0xE6 || op == 0xEF || op == 0xF4) { /* GLOBAL/LOCAL/ENTRY */
            if (p + 2 > (size_t)fsz) break;
            size_t nl = d[p+1];
            if (p + 2 + nl + 4 > (size_t)fsz) break;
            p += 2 + nl + 4;             /* name + lenattr(2) + type + priv */
        } else if (op == 0xE7 || op == 0xF0) {               /* GEQU / EQU */
            /* Ledger L65-02: namelen name lenattr(2) type(1) priv(1) EXPRESSION. */
            if (p + 2 > (size_t)fsz) break;
            size_t nl = d[p+1];
            size_t q = p + 2 + nl + 4;
            if (q > (size_t)fsz) break;
            if (!val_expr_stride(d, (size_t)fsz, &q)) break;
            p = q;
        } else if (op == 0xE8) {                             /* MEM */
            if (p + 5 > (size_t)fsz) break;
            p += 5;
        } else if (op >= 0xEB && op <= 0xEE) {               /* EXPR family */
            if (p + 2 > (size_t)fsz) break;
            size_t n = d[p+1];
            if (n < 1 || p + 2 + n - 1 > (size_t)fsz) break;
            p += 2 + (n - 1);            /* length counts the op_size byte */
        } else if (op == 0xF3 || op == 0xF7) {               /* LEXPR / SUPER */
            if (p + 5 > (size_t)fsz) break;
            size_t n = (size_t)d[p+1] | ((size_t)d[p+2] << 8) |
                       ((size_t)d[p+3] << 16) | ((size_t)d[p+4] << 24);
            if (n < 1 || p + 5 + n - 1 > (size_t)fsz) break;
            p += 5 + (n - 1);
        } else {
            break;                                           /* unknown: stop */
        }
    }
    #undef VAL_NEED
    free(d);

    if (!saw_end && len == 0) {
        free(body);
        snprintf(err, errsz, "No OMF body records found");
        return false;
    }

    FILE *out = fopen(out_path, "wb");
    if (!out) {
        free(body);
        snprintf(err, errsz, "Cannot write body file: %s", strerror(errno));
        return false;
    }
    size_t wrote = fwrite(body, 1, len, out);
    fclose(out);
    free(body);
    if (wrote != len) {
        snprintf(err, errsz, "Short write on body file");
        return false;
    }
    return true;
}

bool validate_roundtrip(const char *input_file,
                        const val_options_t *options,
                        val_result_t *result) {
    val_options_t opts = VAL_OPTIONS_DEFAULT;
    if (options) {
        opts = *options;
    }

    double start_time = get_time_ms();

    /* Initialize result */
    memset(result, 0, sizeof(*result));
    result->input_file = input_file;

    /* Check input file */
    long input_size = get_file_size(input_file);
    if (input_size < 0) {
        result->status = VAL_STATUS_FAIL_IO;
        snprintf(result->error, sizeof(result->error),
                 "Cannot read input file: %s", strerror(errno));
        return false;
    }
    result->input_size = (uint32_t)input_size;

    /* Ledger DSM-02. A zero-byte input used to reach the comparison with
     * nothing on either side, compare "identical", and report PASS -- and
     * `--format binary` skips the OMF sniff below, so that was the whole gate.
     * An empty file cannot round-trip; it has nothing to round-trip. */
    if (input_size == 0) {
        result->status = VAL_STATUS_FAIL_IO;
        snprintf(result->error, sizeof(result->error),
                 "Input file is empty (0 bytes) -- nothing to validate");
        return false;
    }

    /* Check if OMF.  Skipped for an explicit raw-binary round-trip: a flat
     * Apple II binary has no OMF header by definition, and rejecting it here
     * is what made the byte-identical gate unusable on 6502 targets. */
    if (!opts.binary_input && !val_is_omf(input_file)) {
        result->status = VAL_STATUS_FAIL_NOT_OMF;
        snprintf(result->error, sizeof(result->error),
                 "Input is not a valid OMF file "
                 "(for a flat binary pass --format binary --load <addr>)");
        return false;
    }

    /* Calculate input hash */
    val_md5_file(input_file, result->input_hash);

    /* Setup temporary files */
    char asm_path[512];
    char rebuilt_path[512];
    char list_path[512];

    const char *base = get_basename(input_file);
    char stem[256];
    strncpy(stem, base, sizeof(stem) - 1);
    stem[sizeof(stem) - 1] = '\0';
    remove_extension(stem);

    /* Ledger DSM-16.  `stem` is derived from the INPUT FILENAME and is then
     * interpolated into a string handed to popen(), i.e. to a shell.  Quoting
     * the path is not sufficient protection on either platform:
     *
     *   - Windows: cmd.exe expands `%NAME%` INSIDE double quotes, so an input
     *     called `a%PATH%b.bin` produces a command naming a file that does not
     *     exist, and the validator reports a reassembly failure for a file it
     *     never wrote.  A name containing a literal `"` closes the quoting and
     *     everything after it is read as command text.
     *   - POSIX: /bin/sh does not expand `%`, but a `"` in the name has the same
     *     closing effect and `$` would be expanded.
     *
     * The validator does not need the original name -- it needs a *stable,
     * distinct* one.  Keep only characters that are inert to both shells and to
     * both filesystems; collapse any run of others to a single `_`; and append a
     * short FNV-1a hash of the ORIGINAL stem so that two inputs which sanitise
     * to the same text still get separate temp files.  Empty becomes `input`. */
    {
        uint32_t stem_hash = 2166136261u;
        for (const char *q = stem; *q; q++) {
            stem_hash = (stem_hash ^ (uint8_t)*q) * 16777619u;
        }
        char clean[256];
        size_t w = 0;
        bool last_us = false;
        for (const char *q = stem; *q && w + 1 < sizeof(clean); q++) {
            unsigned char c = (unsigned char)*q;
            bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                      (c >= '0' && c <= '9') || c == '.' || c == '-';
            if (ok) {
                clean[w++] = (char)c;
                last_us = false;
            } else if (!last_us) {
                clean[w++] = '_';
                last_us = true;
            }
        }
        clean[w] = 0;
        /* Leave room for the hash suffix rather than truncating it away. */
        if (w > sizeof(clean) - 12) clean[sizeof(clean) - 12] = 0;
        if (clean[0] == 0) {
            snprintf(stem, sizeof(stem), "input_%08x", (unsigned)stem_hash);
        } else {
            /* EXT-07: the hash suffix keeps a clamped stem unique. */
            snprintf(stem, sizeof(stem), "%.200s_%08x", clean, (unsigned)stem_hash);
        }
    }

    if (opts.output_dir) {
        snprintf(asm_path, sizeof(asm_path), "%s" PATH_SEP "%s.asm",
                 opts.output_dir, stem);
        snprintf(rebuilt_path, sizeof(rebuilt_path), "%s" PATH_SEP "%s_rebuilt.omf",
                 opts.output_dir, stem);
        snprintf(list_path, sizeof(list_path), "%s" PATH_SEP "%s.lst",
                 opts.output_dir, stem);
    } else {
#ifdef _WIN32
        const char *tmp = getenv("TEMP");
        if (!tmp) tmp = getenv("TMP");
        if (!tmp) tmp = ".";
#else
        const char *tmp = "/tmp";
#endif
        /* Ledger DSM-97.  The shared TEMP directory is shared by every
         * process: a name derived only from the input's file name let two
         * validations of same-named inputs (ctest -j2, two corpus runs side
         * by side) write over each other's decompile and rebuilt object.
         * The process id makes the scratch names private.  An explicit
         * output directory keeps the stable names above. */
        unsigned long pid = (unsigned long)getpid();
        snprintf(asm_path, sizeof(asm_path), "%s" PATH_SEP "val_%s_p%lu.asm", tmp, stem, pid);
        snprintf(rebuilt_path, sizeof(rebuilt_path), "%s" PATH_SEP "val_%s_p%lu.omf", tmp, stem, pid);
        snprintf(list_path, sizeof(list_path), "%s" PATH_SEP "val_%s_p%lu.lst", tmp, stem, pid);
    }

    if (opts.verbose) {
        fprintf(stderr, "Validating: %s\n", input_file);
        fprintf(stderr, "  ASM output: %s\n", asm_path);
        fprintf(stderr, "  Rebuilt:    %s\n", rebuilt_path);
    }

    /* Step 1: Disassemble */
    disasm_options_t disasm_opts = {0};
    disasm_opts.input_file = input_file;
    disasm_opts.output_file = asm_path;
    disasm_opts.verbose = false;
    disasm_opts.trace_flow = true;
    disasm_opts.auto_symbols = true;
    /* Honor the caller's CPU/format/load rather than assuming 65816 native.
     * Hardcoding those here silently disassembled every 6502 target as 65816
     * with no load address, so the round-trip could never have matched. */
    disasm_opts.start_native = opts.start_native;
    disasm_opts.start_long_a = opts.start_long_a;
    disasm_opts.start_long_i = opts.start_long_i;
    disasm_opts.cpu_target = (cpu_target_t)opts.cpu_target;
    disasm_opts.detect_data = opts.detect_data;
    /* An opcode the target CPU cannot execute is definitionally not code on
     * that target.  Without this the 6502 disassembly emitted 65816-only
     * instructions (PER/MVN, and 65816 addressing forms of AND/ORA), which the
     * assembler then rightly refused -- so the round-trip could never close. */
    disasm_opts.cpu_strict = true;
    if (opts.binary_input) {
        disasm_opts.input_format = DISASM_INPUT_BINARY;
        disasm_opts.load_address = opts.load_address;
        disasm_opts.entry_point  = opts.entry_point ? opts.entry_point
                                                    : opts.load_address;
    }

    lib65816_init();
    disasm_context_t *ctx = disasm_create(&disasm_opts);
    if (!ctx) {
        result->status = VAL_STATUS_FAIL_DECOMPILE;
        snprintf(result->error, sizeof(result->error),
                 "Failed to create disassembler context");
        lib65816_cleanup();
        return false;
    }

    int disasm_result = disasm_execute(ctx);

    if (ctx->omf) {
        result->segment_count = (uint32_t)ctx->omf->segment_count;
    }

    disasm_free(ctx);
    lib65816_cleanup();

    if (disasm_result != 0) {
        result->status = VAL_STATUS_FAIL_DECOMPILE;
        snprintf(result->error, sizeof(result->error),
                 "Disassembly failed with error %d", disasm_result);
        if (!opts.keep_files) {
            remove(asm_path);
        }
        return false;
    }

    /* Count ASM lines */
    FILE *asm_fp = fopen(asm_path, "r");
    if (asm_fp) {
        char line[512];
        while (fgets(line, sizeof(line), asm_fp)) {
            result->asm_lines++;
        }
        fclose(asm_fp);
    }

    if (opts.verbose) {
        fprintf(stderr, "  Disassembled: %u lines, %u segments\n",
                result->asm_lines, result->segment_count);
    }

    /* Step 2: Reassemble */
    const char *asm_exe = find_assembler(opts.assembler_path);

    /* Windows: cmd.exe strips one outer quote pair from a popen() command
     * line, so a command like `"C:\path\app.exe" "in" -o "out"` becomes
     * `C:\path\app.exe" "in" -o "out` (the closing-quote-of-app eats the
     * opening-quote-of-in).  Wrapping the whole thing in extra quotes
     * survives that strip.  Harmless on POSIX since /bin/sh ignores
     * surrounding quotes around the whole pipeline. */
    /* The assembler must be told the same CPU the disassembler used, or a
     * 6502 source is reassembled as 65816 and the round-trip is meaningless. */
    const char *cpu_name = "65816";
    if (opts.cpu_target == CPU_6502)       cpu_name = "6502";
    else if (opts.cpu_target == CPU_65C02) cpu_name = "65C02";

#ifdef _WIN32
    const char *cmd_fmt = "\"\"%s\" --cpu %s \"%s\" -o \"%s\" -l \"%s\" 2>&1\"";
#else
    const char *cmd_fmt = "\"%s\" --cpu %s \"%s\" -o \"%s\" -l \"%s\" 2>&1";
#endif
    int cmd_needed = snprintf(NULL, 0, cmd_fmt,
                              asm_exe, cpu_name, asm_path, rebuilt_path, list_path);
    if (cmd_needed < 0) {
        result->status = VAL_STATUS_FAIL_ASSEMBLE;
        snprintf(result->error, sizeof(result->error),
                 "Failed to build assembler command");
        if (!opts.keep_files) {
            remove(asm_path);
        }
        return false;
    }

    size_t cmd_size = (size_t)cmd_needed + 1;
    char *cmd = malloc(cmd_size);
    if (!cmd) {
        result->status = VAL_STATUS_FAIL_ASSEMBLE;
        snprintf(result->error, sizeof(result->error),
                 "Out of memory building assembler command");
        if (!opts.keep_files) {
            remove(asm_path);
        }
        return false;
    }

    snprintf(cmd, cmd_size, cmd_fmt,
             asm_exe, cpu_name, asm_path, rebuilt_path, list_path);

    if (opts.verbose) {
        fprintf(stderr, "  Assembling: %s\n", asm_exe);
    }

    FILE *proc = popen(cmd, "r");
    free(cmd);
    if (!proc) {
        result->status = VAL_STATUS_FAIL_ASSEMBLE;
        snprintf(result->error, sizeof(result->error),
                 "Failed to run assembler: %s", strerror(errno));
        if (!opts.keep_files) {
            remove(asm_path);
        }
        return false;
    }

    /* Capture assembler output */
    char output[2048] = {0};
    size_t total = 0;
    char buf[256];
    while (fgets(buf, sizeof(buf), proc)) {
        size_t len = strlen(buf);
        if (total + len >= sizeof(output) - 1) break;
        memcpy(output + total, buf, len);
        total += len;
        output[total] = '\0';
    }

    int asm_result = pclose(proc);

    if (asm_result != 0) {
        result->status = VAL_STATUS_FAIL_ASSEMBLE;
        snprintf(result->error, sizeof(result->error),
                 "Assembly failed: %.200s", output);
        if (!opts.keep_files) {
            remove(asm_path);
            remove(list_path);
        }
        return false;
    }

    /* Step 3: Compare */
    long rebuilt_size = get_file_size(rebuilt_path);
    if (rebuilt_size < 0) {
        result->status = VAL_STATUS_FAIL_ASSEMBLE;
        snprintf(result->error, sizeof(result->error),
                 "Rebuilt file not created");
        if (!opts.keep_files) {
            remove(asm_path);
            remove(list_path);
        }
        return false;
    }
    /* For a raw-binary round-trip the comparison target is the rebuilt OMF's
     * segment BODY, not the OMF file itself. */
    char body_path[600];
    const char *compare_path = rebuilt_path;
    if (opts.binary_input) {
        snprintf(body_path, sizeof(body_path), "%s.bin", rebuilt_path);
        if (!val_extract_omf_body(rebuilt_path, body_path,
                                  result->error, sizeof(result->error))) {
            result->status = VAL_STATUS_FAIL_ASSEMBLE;
            if (!opts.keep_files) {
                remove(asm_path); remove(rebuilt_path); remove(list_path);
            }
            return false;
        }
        compare_path = body_path;
        long body_size = get_file_size(body_path);
        rebuilt_size = (body_size >= 0) ? body_size : rebuilt_size;
    }
    result->rebuilt_size = (uint32_t)rebuilt_size;

    val_md5_file(compare_path, result->rebuilt_hash);

    bool identical = val_compare_files(input_file, compare_path,
                                       &result->first_diff_offset,
                                       &result->diff_count);
    /* Ledger DSM-02: the ONLY place this becomes true. `val_print_json` used to
     * derive "content_verified" from the status, so every early return -- a
     * rejected header most of all -- reported the content as verified while
     * nothing had been read. */
    result->content_compared = true;

    result->elapsed_ms = get_time_ms() - start_time;

    if (opts.verbose) {
        fprintf(stderr, "  Rebuilt: %u bytes (original: %u)\n",
                result->rebuilt_size, result->input_size);
    }

    /* Determine pass/fail */
    if (identical) {
        result->status = VAL_STATUS_PASS;
    } else if (result->input_size != result->rebuilt_size) {
        result->status = VAL_STATUS_FAIL_SIZE;
        snprintf(result->error, sizeof(result->error),
                 "Size mismatch: %u vs %u (%+d bytes)",
                 result->input_size, result->rebuilt_size,
                 (int)result->rebuilt_size - (int)result->input_size);
    } else {
        /* Same size but different content */
        if (opts.compare_exact) {
            result->status = VAL_STATUS_FAIL_CONTENT;
            snprintf(result->error, sizeof(result->error),
                     "%u bytes differ, first at offset 0x%X",
                     result->diff_count, result->first_diff_offset);
        } else {
            /* Size match is considered pass (content may differ due to timestamps) */
            result->status = VAL_STATUS_PASS_SIZE_ONLY;
        }
    }

    /* Cleanup */
    if (!opts.keep_files) {
        remove(asm_path);
        remove(rebuilt_path);
        remove(list_path);
        if (opts.binary_input) {
            remove(body_path);
        }
    }

    return (result->status == VAL_STATUS_PASS ||
            result->status == VAL_STATUS_PASS_SIZE_ONLY);
}

void val_print_result(const val_result_t *result, FILE *fp) {
    fprintf(fp, "\n");
    fprintf(fp, "============================================================\n");
    fprintf(fp, "          VALIDATION RESULT\n");
    fprintf(fp, "============================================================\n");
    fprintf(fp, "File:         %s\n", get_basename(result->input_file));
    fprintf(fp, "Size:         %u bytes\n", result->input_size);
    fprintf(fp, "Hash:         %s\n", result->input_hash);
    fprintf(fp, "\n");

    /* Ledger DSM-02: this said "Skipped". It is a FAILURE -- the round trip did
     * not happen and nothing was compared. `validate_roundtrip()` has always
     * returned false here and main() has always exited 1; only the text lied,
     * which is the worst combination, because the human reading the transcript
     * concluded the file was simply out of scope. */
    if (result->status == VAL_STATUS_FAIL_NOT_OMF ||
        result->status == VAL_STATUS_FAIL_IO) {
        fprintf(fp, "VALIDATION FAILED: %s\n", val_status_string(result->status));
        if (result->error[0]) fprintf(fp, "  %s\n", result->error);
        fprintf(fp, "Nothing was compared.\n");
        fprintf(fp, "============================================================\n");
        return;
    }

    /* Decompile status */
    if (result->status != VAL_STATUS_FAIL_DECOMPILE) {
        fprintf(fp, "Decompile:    PASS (%u lines, %u segments)\n",
                result->asm_lines, result->segment_count);
    } else {
        fprintf(fp, "Decompile:    FAIL\n");
        fprintf(fp, "  Error: %s\n", result->error);
        fprintf(fp, "============================================================\n");
        return;
    }

    /* Assemble status */
    if (result->status != VAL_STATUS_FAIL_ASSEMBLE) {
        fprintf(fp, "Assemble:     PASS (%u bytes)\n", result->rebuilt_size);
    } else {
        fprintf(fp, "Assemble:     FAIL\n");
        fprintf(fp, "  Error: %s\n", result->error);
        fprintf(fp, "============================================================\n");
        return;
    }

    /* Comparison */
    fprintf(fp, "\n");
    fprintf(fp, "COMPARISON\n");
    fprintf(fp, "------------------------------------------------------------\n");
    fprintf(fp, "Original:     %u bytes  %.16s...\n",
            result->input_size, result->input_hash);
    fprintf(fp, "Rebuilt:      %u bytes  %.16s...\n",
            result->rebuilt_size, result->rebuilt_hash);
    fprintf(fp, "Size match:   %s\n",
            (result->input_size == result->rebuilt_size) ? "Yes" : "No");
    fprintf(fp, "Hash match:   %s\n",
            (strcmp(result->input_hash, result->rebuilt_hash) == 0) ? "Yes" : "No");
    fprintf(fp, "\n");

    /* Final status */
    if (result->status == VAL_STATUS_PASS) {
        fprintf(fp, "VALIDATION PASSED\n");
    } else if (result->status == VAL_STATUS_PASS_SIZE_ONLY) {
        fprintf(fp, "VALIDATION PASSED (size-only)\n");
        fprintf(fp, "NOTE: Lenient mode — content differs but size matches.  Re-run without --validate-size-only to enforce exact-byte equality (the default).\n");
        if (result->diff_count > 0) {
            fprintf(fp, "  Diff bytes: %u (first at 0x%X)\n",
                    result->diff_count, result->first_diff_offset);
        }
    } else {
        fprintf(fp, "VALIDATION FAILED: %s\n", val_status_string(result->status));
        if (result->error[0]) {
            fprintf(fp, "  %s\n", result->error);
        }
    }

    fprintf(fp, "\nElapsed: %.1f ms\n", result->elapsed_ms);
    fprintf(fp, "============================================================\n");
}

void val_print_json(const val_result_t *result, FILE *fp) {
    fprintf(fp, "{\n");
    fprintf(fp, "  \"file\": \"%s\",\n", get_basename(result->input_file));
    fprintf(fp, "  \"status\": \"%s\",\n", val_status_string(result->status));
    fprintf(fp, "  \"passed\": %s,\n",
            (result->status == VAL_STATUS_PASS ||
             result->status == VAL_STATUS_PASS_SIZE_ONLY) ? "true" : "false");
    /* Ledger DSM-02: reports whether the bytes were read, not what the status
     * happens to be. A size-only pass compared content and chose to ignore the
     * difference, so it stays false; an early return never compared at all. */
    fprintf(fp, "  \"content_verified\": %s,\n",
            (result->content_compared &&
             result->status != VAL_STATUS_PASS_SIZE_ONLY) ? "true" : "false");
    fprintf(fp, "  \"content_compared\": %s,\n",
            result->content_compared ? "true" : "false");
    fprintf(fp, "  \"size_only\": %s,\n",
            result->status == VAL_STATUS_PASS_SIZE_ONLY ? "true" : "false");
    fprintf(fp, "  \"input_size\": %u,\n", result->input_size);
    fprintf(fp, "  \"rebuilt_size\": %u,\n", result->rebuilt_size);
    fprintf(fp, "  \"input_hash\": \"%s\",\n", result->input_hash);
    fprintf(fp, "  \"rebuilt_hash\": \"%s\",\n", result->rebuilt_hash);
    fprintf(fp, "  \"segment_count\": %u,\n", result->segment_count);
    fprintf(fp, "  \"asm_lines\": %u,\n", result->asm_lines);
    fprintf(fp, "  \"elapsed_ms\": %.1f,\n", result->elapsed_ms);
    if (result->diff_count > 0) {
        fprintf(fp, "  \"first_diff_offset\": %u,\n", result->first_diff_offset);
        fprintf(fp, "  \"diff_count\": %u,\n", result->diff_count);
    }
    if (result->error[0]) {
        /* Escape quotes in error message */
        fprintf(fp, "  \"error\": \"");
        for (const char *p = result->error; *p; p++) {
            if (*p == '"') fprintf(fp, "\\\"");
            else if (*p == '\\') fprintf(fp, "\\\\");
            else if (*p == '\n') fprintf(fp, "\\n");
            else fputc(*p, fp);
        }
        fprintf(fp, "\"\n");
    } else {
        fprintf(fp, "  \"error\": null\n");
    }
    fprintf(fp, "}\n");
}
