/**
 * @file linker.c
 * @brief Main Linker Implementation
 */

#include "linkiigs.h"
#include "rosetta_version.h"   /* one source of truth for the version */
#include "liblink.h"
#include "lib65816_omf.h"  /* I-EXPR: omf_expr_eval deferred-expression machine */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>

/* Forward declarations for tool/expressload writing */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((unused))
#endif
static int link_write_tool(link_context_t *ctx, const char *path,
                           uint16_t tool_num, uint16_t version);
static int link_write_expressload(const liblink_omf_file_t *omf, const char *path,
                                  uint32_t base_address);
static int link_write_prodos_meta(const char *omf_path, const char *leaf_name,
                                  uint16_t file_type, uint32_t aux_type,
                                  uint32_t size_bytes, uint16_t tool_number);
static const char *link_path_leaf(const char *path);

/* Forward declaration for binary output from input segments */
static int write_binary_from_input_segments(link_context_t *ctx, const char *path);
static uint32_t segment_extent(const liblink_segment_t *seg);

/*===========================================================================
 * Incremental Linking Support
 *===========================================================================*/

#define LINK_CACHE_MAGIC "linkiigs-cache-v2"
#define LINK_CACHE_SCHEMA_VERSION 2u
#define LINK_FNV_OFFSET 14695981039346656037ULL
#define LINK_FNV_PRIME 1099511628211ULL

static void link_hash_update(uint64_t *hash, const void *data, size_t len) {
    const uint8_t *bytes = (const uint8_t*)data;
    for (size_t i = 0; i < len; i++) {
        *hash ^= (uint64_t)bytes[i];
        *hash *= LINK_FNV_PRIME;
    }
}

static void link_hash_u64(uint64_t *hash, uint64_t value) {
    link_hash_update(hash, &value, sizeof(value));
}

static void link_hash_str(uint64_t *hash, const char *str) {
    uint8_t zero = 0;
    if (!str) {
        link_hash_update(hash, &zero, 1);
        return;
    }
    link_hash_update(hash, str, strlen(str));
    link_hash_update(hash, &zero, 1);
}

static void link_build_output_path(char *out, size_t out_sz,
                                   const char *base, const char *ext) {
    const char *slash;
    const char *bslash;
    const char *sep;
    const char *dot;
    size_t base_len;

    if (!out || out_sz == 0) return;
    if (!base || !*base) base = "a.out";

    slash = strrchr(base, '/');
    bslash = strrchr(base, '\\');
    sep = slash;
    if (bslash && (!sep || bslash > sep)) sep = bslash;

    dot = strrchr(base, '.');
    if (dot && sep && dot < sep) dot = NULL;

    base_len = dot ? (size_t)(dot - base) : strlen(base);
    if (base_len + strlen(ext) + 1 > out_sz) {
        base_len = out_sz - strlen(ext) - 1;
    }

    memcpy(out, base, base_len);
    out[base_len] = '\0';
    strncat(out, ext, out_sz - base_len - 1);
}

static bool link_debug_split_mapping(const char *spec,
                                     char *input, size_t input_sz,
                                     char *debug, size_t debug_sz) {
    const char *equals;
    size_t input_len;
    size_t debug_len;

    if (!spec || !*spec || !input || input_sz == 0 || !debug || debug_sz == 0) {
        return false;
    }

    equals = strchr(spec, '=');
    if (!equals || equals == spec || equals[1] == '\0') {
        return false;
    }

    input_len = (size_t)(equals - spec);
    debug_len = strlen(equals + 1);
    if (input_len >= input_sz) input_len = input_sz - 1;
    if (debug_len >= debug_sz) debug_len = debug_sz - 1;

    memcpy(input, spec, input_len);
    input[input_len] = '\0';
    memcpy(debug, equals + 1, debug_len);
    debug[debug_len] = '\0';
    return true;
}

static bool link_debug_names_equal(const char *lhs, const char *rhs) {
    return lhs && rhs && liblink_strcasecmp(lhs, rhs) == 0;
}

static bool link_debug_find_override(const link_options_t *opts,
                                     const char *input_path,
                                     const char *actual_path,
                                     const char *member_key,
                                     char *debug_path,
                                     size_t debug_path_sz) {
    int i;

    if (!opts || !debug_path || debug_path_sz == 0) return false;

    for (i = 0; i < opts->debug_input_count; i++) {
        char mapped_input[1024];
        char mapped_debug[1024];

        if (!link_debug_split_mapping(opts->debug_inputs[i],
                                      mapped_input, sizeof(mapped_input),
                                      mapped_debug, sizeof(mapped_debug))) {
            continue;
        }

        if ((input_path && link_debug_names_equal(mapped_input, input_path)) ||
            (actual_path && link_debug_names_equal(mapped_input, actual_path)) ||
            (member_key && link_debug_names_equal(mapped_input, member_key))) {
            liblink_strcpy(debug_path, mapped_debug, debug_path_sz);
            return true;
        }
    }

    return false;
}

static void link_build_archive_member_key(char *out, size_t out_sz,
                                          const char *archive_path,
                                          const char *segment_name) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!archive_path || !*archive_path || !segment_name || !*segment_name) return;
    snprintf(out, out_sz, "%s::%s", archive_path, segment_name);
}

static bool link_stat_file(const char *path, uint64_t *size_out, uint64_t *mtime_out) {
    if (!path) return false;
#ifdef _WIN32
    struct _stat64 st;
    if (_stat64(path, &st) != 0) return false;
    if (size_out) *size_out = (uint64_t)st.st_size;
    if (mtime_out) *mtime_out = (uint64_t)st.st_mtime;
#else
    struct stat st;
    if (stat(path, &st) != 0) return false;
    if (size_out) *size_out = (uint64_t)st.st_size;
    if (mtime_out) *mtime_out = (uint64_t)st.st_mtime;
#endif
    return true;
}

static bool link_file_exists(const char *path) {
    return link_stat_file(path, NULL, NULL);
}

/* Opus 5.6 audit (v3.0.1): size and mtime alone miss an object rebuilt
 * within the same second at the same size, and --incremental then returned
 * the previous output.  Mix in an FNV-1a hash of the file's bytes. */
static bool link_hash_file_contents(uint64_t *hash, const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    uint64_t h = 1469598103934665603ULL;
    unsigned char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) {
        for (size_t i = 0; i < n; i++) {
            h ^= buf[i];
            h *= 1099511628211ULL;
        }
    }
    bool ok = !ferror(fp);
    fclose(fp);
    if (!ok) return false;
    link_hash_u64(hash, h);
    return true;
}

static bool link_hash_file(uint64_t *hash, const char *path) {
    uint64_t size = 0, mtime = 0;
    link_hash_str(hash, path);
    if (!link_stat_file(path, &size, &mtime)) return false;
    link_hash_u64(hash, size);
    link_hash_u64(hash, mtime);
    if (!link_hash_file_contents(hash, path)) return false;
    return true;
}

static bool link_compute_incremental_signature(const link_options_t *opts, uint64_t *out_sig) {
    if (!opts || !out_sig) return false;

    uint64_t hash = LINK_FNV_OFFSET;
    bool ok = true;

    link_hash_str(&hash, LINK_CACHE_MAGIC);
    link_hash_str(&hash, LINKIIGS_VERSION_STRING);

    link_hash_str(&hash, opts->output_file);
    link_hash_str(&hash, opts->map_file);
    link_hash_str(&hash, opts->debug_info_file);
    link_hash_str(&hash, opts->output_segname);
    link_hash_u64(&hash, opts->output_segname_set);
    link_hash_u64(&hash, opts->default_org_set);
    link_hash_u64(&hash, opts->default_org);

    link_hash_u64(&hash, opts->generate_map);
    link_hash_u64(&hash, opts->map_json);
    link_hash_u64(&hash, opts->emit_debug_info);
    link_hash_u64(&hash, opts->strip_symbols);
    link_hash_u64(&hash, opts->gc_sections);
    link_hash_u64(&hash, opts->base_address);
    link_hash_u64(&hash, opts->file_type);
    link_hash_u64(&hash, opts->aux_type);
    link_hash_u64(&hash, opts->output_format);
    link_hash_u64(&hash, opts->use_expressload);
    link_hash_u64(&hash, opts->loadname_segments);   /* LNK-38 */
    link_hash_u64(&hash, opts->mpw_library_order);   /* LNK-41 */
    link_hash_u64(&hash, opts->omf1);                /* LNK-70 */
    link_hash_u64(&hash, opts->tool_number);
    link_hash_u64(&hash, opts->bank_size);
    link_hash_u64(&hash, opts->warn_bank_cross);
    link_hash_u64(&hash, opts->cpu_target);
    link_hash_u64(&hash, opts->rom_mode);
    link_hash_u64(&hash, opts->rom_size);
    link_hash_u64(&hash, opts->rom_fill);
    /* auto_bank_advance changes placement (bank-cross advance vs error), so a
     * relink that only toggles it must NOT be reported up-to-date. */
    link_hash_u64(&hash, opts->auto_bank_advance);

    /* Ledger LNK-09.  `--load-file` strips the GLOBAL/ENTRY/EXPR records a final
     * GS/OS load file must not carry, so it changes the OUTPUT -- but it was not
     * hashed.  Linking `--incremental`, then again with `--incremental
     * --load-file`, printed "Incremental: up-to-date, skipping link" and handed
     * back the previous RELINKABLE object; `--verify` then failed on the six
     * symbol records a load file must not have.  This is the L-2 hazard (a stale
     * cache producing silently wrong output) arriving through a new option,
     * which is the argument for hashing every output-affecting input rather than
     * an enumerated subset.
     *
     * The environment gates are hashed for the same reason: they change the
     * output and are invisible to the option struct. */
    link_hash_u64(&hash, opts->load_file);
    {
        const char *ev[] = { "LINK_ALLOW_UNRESOLVED",
                             "ROSETTA_LINK_BEST_EFFORT",
                             "ROSETTA_LINK_ALLOW_DUPLICATE", NULL };
        for (int i = 0; ev[i]; i++) {
            link_hash_str(&hash, ev[i]);
            link_hash_str(&hash, getenv(ev[i]));
        }
    }

    /* Linker script: fold both the path and the file's stat (size+mtime), the
     * same freshness proxy used for input files, so editing the script invalidates
     * the cache. */
    link_hash_str(&hash, opts->script_file);
    if (opts->script_file && *opts->script_file) {
        if (!link_hash_file(&hash, opts->script_file)) ok = false;
    }

    /* ORCA-Link -lseg output-segment groups: their names and KIND words change
     * how input segments are grouped/emitted. */
    link_hash_u64(&hash, (uint64_t)opts->load_seg_count);
    for (int i = 0; i < opts->load_seg_count && opts->load_segs; i++) {
        link_hash_str(&hash, opts->load_segs[i].name);
        link_hash_u64(&hash, opts->load_segs[i].kind);
        link_hash_u64(&hash, opts->load_segs[i].kind_set);   /* LNK-28 */
        link_hash_u64(&hash, opts->load_segs[i].org_set);
        link_hash_u64(&hash, opts->load_segs[i].org);
    }

    /* Per-object load-segment assignment + obj(SYMS) selector lists: these steer
     * which segments land in which output group, so they affect the output. */
    link_hash_u64(&hash, (uint64_t)opts->input_desc_count);
    for (int i = 0; i < opts->input_desc_count && opts->input_descs; i++) {
        const link_input_desc_t *d = &opts->input_descs[i];
        link_hash_u64(&hash, (uint64_t)d->load_seg_index);
        link_hash_u64(&hash, (uint64_t)d->selector_count);
        link_hash_u64(&hash, d->org_set);    /* LNK-63 */
        link_hash_u64(&hash, d->org);
        for (int j = 0; j < d->selector_count && d->selectors; j++) {
            link_hash_str(&hash, d->selectors[j]);
        }
    }

    link_hash_u64(&hash, (uint64_t)opts->input_file_count);
    for (int i = 0; i < opts->input_file_count; i++) {
        const char *path = opts->input_files[i];
        if (!link_hash_file(&hash, path)) ok = false;
        if (opts->emit_debug_info && path && *path) {
            char sidecar_path[1024];
            link_build_output_path(sidecar_path, sizeof(sidecar_path), path, ".dbg");
            if (link_file_exists(sidecar_path) && !link_hash_file(&hash, sidecar_path)) {
                ok = false;
            }
        }
    }

    link_hash_u64(&hash, (uint64_t)opts->debug_input_count);
    for (int i = 0; i < opts->debug_input_count; i++) {
        char mapped_input[1024];
        char mapped_debug[1024];
        link_hash_str(&hash, opts->debug_inputs[i]);
        if (link_debug_split_mapping(opts->debug_inputs[i],
                                     mapped_input, sizeof(mapped_input),
                                     mapped_debug, sizeof(mapped_debug))) {
            if (!link_hash_file(&hash, mapped_debug)) ok = false;
        }
    }

    link_hash_u64(&hash, (uint64_t)opts->library_path_count);
    for (int i = 0; i < opts->library_path_count; i++) {
        link_hash_str(&hash, opts->library_paths[i]);
    }

    link_hash_u64(&hash, (uint64_t)opts->library_count);
    if (opts->library_count > 0) {
        liblink_search_paths_t *paths = liblink_paths_create();
        if (paths) {
            for (int i = 0; i < opts->library_path_count; i++) {
                liblink_paths_add(paths, opts->library_paths[i]);
            }
            liblink_paths_add(paths, ".");

            for (int i = 0; i < opts->library_count; i++) {
                const char *libname = opts->libraries[i];
                link_hash_str(&hash, libname);
                liblink_archive_t *archive = liblink_find_library(paths, libname);
                if (archive && archive->filename) {
                    if (!link_hash_file(&hash, archive->filename)) ok = false;
                } else {
                    ok = false;
                }
                if (archive) {
                    liblink_archive_close(archive);
                }
            }
            liblink_paths_free(paths);
        } else {
            ok = false;
        }
    }

    *out_sig = hash;
    return ok;
}

/* ROS-008: incremental cache record storing schema version, tool version,
 * input signature, and content digests of produced outputs/sidecars. */
typedef struct {
    uint64_t input_sig;
    uint64_t out_hash;
    bool     has_map;
    uint64_t map_hash;
    bool     has_dbg;
    uint64_t dbg_hash;
} link_cache_record_t;

static bool link_file_digest_only(const char *path, uint64_t *out_hash) {
    if (!path || !out_hash) return false;
    uint64_t h = LINK_FNV_OFFSET;
    if (!link_hash_file_contents(&h, path)) return false;
    *out_hash = h;
    return true;
}

static void link_invalidate_default_cache(const char *output_file) {
    if (!output_file || !*output_file) return;
    size_t len = strlen(output_file) + 16;
    char *cpath = (char *)malloc(len);
    if (!cpath) return;
    snprintf(cpath, len, "%s.linkcache", output_file);
    (void)remove(cpath);
    free(cpath);
}

static bool link_cache_read(const char *path, link_cache_record_t *rec_out) {
    if (!path || !rec_out) return false;
    memset(rec_out, 0, sizeof(*rec_out));
    FILE *fp = fopen(path, "r");
    if (!fp) return false;

    char line[128];
    if (!fgets(line, sizeof(line), fp) ||
        strncmp(line, LINK_CACHE_MAGIC, strlen(LINK_CACHE_MAGIC)) != 0) {
        fclose(fp); return false;
    }
    if (!fgets(line, sizeof(line), fp) ||
        strtoul(line, NULL, 10) != LINK_CACHE_SCHEMA_VERSION) {
        fclose(fp); return false;
    }
    if (!fgets(line, sizeof(line), fp)) { fclose(fp); return false; }
    line[strcspn(line, "\r\n")] = '\0';
    if (strcmp(line, LINKIIGS_VERSION_STRING) != 0) { fclose(fp); return false; }
    if (!fgets(line, sizeof(line), fp)) { fclose(fp); return false; }
    rec_out->input_sig = strtoull(line, NULL, 16);
    if (!fgets(line, sizeof(line), fp)) { fclose(fp); return false; }
    rec_out->out_hash = strtoull(line, NULL, 16);
    unsigned has_map = 0, has_dbg = 0;
    unsigned long long mh = 0, dh = 0;
    if (!fgets(line, sizeof(line), fp) ||
        sscanf(line, "%u %llX", &has_map, &mh) != 2) { fclose(fp); return false; }
    rec_out->has_map = (has_map != 0); rec_out->map_hash = (uint64_t)mh;
    if (!fgets(line, sizeof(line), fp) ||
        sscanf(line, "%u %llX", &has_dbg, &dh) != 2) { fclose(fp); return false; }
    rec_out->has_dbg = (has_dbg != 0); rec_out->dbg_hash = (uint64_t)dh;
    fclose(fp);
    return true;
}

static void link_cache_write(const link_options_t *opts, uint64_t sig) {
    if (!opts || !opts->incremental_cache || !opts->output_file) return;
    uint64_t out_hash = 0, map_hash = 0, dbg_hash = 0;
    bool has_map = (opts->generate_map && opts->map_file);
    bool has_dbg = (opts->emit_debug_info && opts->debug_info_file);
    if (!link_file_digest_only(opts->output_file, &out_hash)) return;
    if (has_map && !link_file_digest_only(opts->map_file, &map_hash)) return;
    if (has_dbg && !link_file_digest_only(opts->debug_info_file, &dbg_hash)) return;
    FILE *fp = fopen(opts->incremental_cache, "w");
    if (!fp) return;
    fprintf(fp, "%s\n%u\n%s\n%016llX\n%016llX\n%u %016llX\n%u %016llX\n",
            LINK_CACHE_MAGIC, LINK_CACHE_SCHEMA_VERSION, LINKIIGS_VERSION_STRING,
            (unsigned long long)sig, (unsigned long long)out_hash,
            has_map ? 1u : 0u, (unsigned long long)map_hash,
            has_dbg ? 1u : 0u, (unsigned long long)dbg_hash);
    fclose(fp);
}

static bool link_incremental_up_to_date(const link_options_t *opts, uint64_t sig) {
    link_cache_record_t cached;
    if (!opts || !opts->incremental_cache) return false;
    if (!link_cache_read(opts->incremental_cache, &cached)) return false;
    if (cached.input_sig != sig) return false;
    uint64_t out_hash = 0;
    if (!link_file_digest_only(opts->output_file, &out_hash)) return false;
    if (out_hash != cached.out_hash) return false;
    if (opts->generate_map && opts->map_file) {
        uint64_t map_hash = 0;
        if (!cached.has_map || !link_file_digest_only(opts->map_file, &map_hash)) return false;
        if (map_hash != cached.map_hash) return false;
    }
    if (opts->emit_debug_info && opts->debug_info_file) {
        uint64_t dbg_hash = 0;
        if (!cached.has_dbg || !link_file_digest_only(opts->debug_info_file, &dbg_hash)) return false;
        if (dbg_hash != cached.dbg_hash) return false;
    }
    return true;
}

/*===========================================================================
 * Iteration 57: Lowercase Lookup Table
 *===========================================================================*/

static const uint8_t g_link_tolower[256] = {
    0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,
    32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,
    64,'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o',
    'p','q','r','s','t','u','v','w','x','y','z',91,92,93,94,95,
    96,'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o',
    'p','q','r','s','t','u','v','w','x','y','z',123,124,125,126,127,
    128,129,130,131,132,133,134,135,136,137,138,139,140,141,142,143,
    144,145,146,147,148,149,150,151,152,153,154,155,156,157,158,159,
    160,161,162,163,164,165,166,167,168,169,170,171,172,173,174,175,
    176,177,178,179,180,181,182,183,184,185,186,187,188,189,190,191,
    192,193,194,195,196,197,198,199,200,201,202,203,204,205,206,207,
    208,209,210,211,212,213,214,215,216,217,218,219,220,221,222,223,
    224,225,226,227,228,229,230,231,232,233,234,235,236,237,238,239,
    240,241,242,243,244,245,246,247,248,249,250,251,252,253,254,255
};

#define LINK_TOLOWER(c) (g_link_tolower[(uint8_t)(c)])

/*===========================================================================
 * Internal Structures
 *===========================================================================*/

/* Input segment from an object file */
typedef struct {
    liblink_omf_file_t     *source_file;
    liblink_segment_t  *source_seg;
    uint32_t        assigned_addr;
    bool            placed;
    bool            gc_marked;      /* Sprint 3.2: GC reachability mark */
    int             load_seg_index; /* ORCA-Link-compatible -lseg: target output load segment */
    uint32_t        out_offset;     /* byte offset within that output load segment */
    liblink_segment_t *out_seg;     /* the output segment it landed in (LOOPA-11) */
    uint32_t        orig_index;     /* insertion order: the placement order
                                     * inside a load segment (LNK-66) */
    uint32_t        pos_org;        /* LNK-63: a later `-org` placed this input here */
    bool            pos_org_set;
} link_input_segment_t;

/* Symbol reference for linking */
typedef struct {
    char            name[64];
    uint32_t        value;
    uint16_t        segment;
    bool            defined;
    bool            exported;
    bool            external;
    bool            is_absolute;
    uint32_t        hash_cache;  /* Iteration 53: Cached raw hash value */
    const liblink_omf_file_t *scope; /* LNK-26: the object file a private
                                      * GLOBAL belongs to; NULL = public */
    bool            harvested;   /* LNK-44: defined only by an unselected
                                  * obj(SEG) segment; a placed definition
                                  * replaces it */
    bool            expr_only;   /* LNK-50: imported only by an expression
                                  * record; it may pull a library member, but
                                  * a name no symbol defines (a segment name,
                                  * LNK-21) is the expression's to report */
    uint32_t        mpw_touch;   /* LNK-60: when a reference last looked the
                                  * name up (MPW moves it to its chain head) */
    int             mpw_visited; /* LNK-60: the pass that last took it */
    uint32_t        mpw_first;   /* LNK-60: when a reference first entered it */
} link_symbol_t;

#define LINK_DEBUG_PATH_MAX 512
#define LINK_DEBUG_NAME_MAX 128
#define LINK_DEBUG_TYPE_MAX 32

#define LINK_DEBUG_LINE_FLAG_STMT           0x01u
#define LINK_DEBUG_LINE_FLAG_PROLOGUE_END   0x02u
#define LINK_DEBUG_LINE_FLAG_EPILOGUE_BEGIN 0x04u
#define LINK_DEBUG_LINE_FLAG_END_SEQUENCE   0x08u

typedef struct {
    char path[LINK_DEBUG_PATH_MAX];
} link_debug_file_t;

typedef struct {
    liblink_segment_t *source_seg;
    uint32_t offset;
    uint32_t file_index;
    uint32_t line;
    uint16_t column;
    uint16_t flags;
} link_debug_line_t;

typedef struct {
    char name[LINK_DEBUG_NAME_MAX];
    char type[LINK_DEBUG_TYPE_MAX];
    liblink_segment_t *source_seg;
    uint32_t offset;
    uint32_t absolute_addr;
    int file_index;
    uint32_t line;
    bool exported;
    bool has_absolute_addr;
} link_debug_symbol_t;

static unsigned link_cpu_rank(cpu_target_t target) {
    switch (target) {
        case CPU_6502:
            return 1;
        case CPU_65C02:
            return 2;
        case CPU_65816:
            return 3;
        case CPU_EXT32:
        case CPU_ALL:
            return 4;
        default:
            return 0;
    }
}

static cpu_target_t link_decode_segment_cpu_requirement(uint16_t raw) {
    switch ((cpu_target_t)raw) {
        case CPU_6502:
        case CPU_65C02:
        case CPU_65816:
        case CPU_EXT32:
            return (cpu_target_t)raw;
        default:
            return 0;
    }
}

static uint16_t link_merge_segment_cpu_requirement(uint16_t current_raw,
                                                   uint16_t incoming_raw) {
    cpu_target_t current = link_decode_segment_cpu_requirement(current_raw);
    cpu_target_t incoming = link_decode_segment_cpu_requirement(incoming_raw);

    if (link_cpu_rank(incoming) > link_cpu_rank(current)) {
        return (uint16_t)incoming;
    }

    return (uint16_t)current;
}

static bool link_segment_cpu_supported(cpu_target_t required, cpu_target_t target) {
    if (required == 0 || target == CPU_ALL) {
        return true;
    }

    return link_cpu_rank(required) <= link_cpu_rank(target);
}

/* Symbol hash table for O(1) lookup (Iteration 46) */
/* Dynamic resizing added in Iteration 48 */
#define LINK_HASH_INITIAL  127
#define LINK_HASH_LOAD_THRESHOLD 0.75

typedef struct link_hash_entry {
    struct link_hash_entry *next;
    size_t symbol_index;
} link_hash_entry_t;

/* Dynamic hash table structure */
typedef struct {
    link_hash_entry_t **buckets;
    size_t              bucket_count;
    size_t              entry_count;
} link_hash_table_t;

/* djb2 hash - case insensitive, takes modulus separately for resizing */
/* Ledger LNK-13: symbol identity is case-insensitive by default and
 * case-SENSITIVE under --case-sensitive.
 *
 * Neither policy is right on its own.  Folding case makes `_Exit` and `_exit`
 * one symbol, and ORCA's own C library ships both -- along with
 * ~Format_X/~Format_x, ~Format_P/~Format_p and ~Scan_P/~Scan_p -- so ORCALib
 * cannot be linked at all without the sensitive policy.  But asmiigs defaults
 * to a case-INSENSITIVE symbol table (apps/asmiigs/src/main.c:
 * `options.case_sensitive = false`, ORCA/M's `CASE OFF`), and under that
 * default a label can be folded into an identically-named segment before it is
 * ever written out: `MAIN START` + `EXPORT main` emits a GEQU named `MAIN`,
 * which a sensitive linker will not match against an `IMPORT main`.  A
 * sensitive linker is therefore only correct over objects assembled with -c.
 *
 * So the flag mirrors the assembler's, and defaults the same way.  Segment
 * names, linker-script keywords and debug file paths keep their unconditional
 * case-insensitive comparisons; those are not C symbols. */
static unsigned int link_symbol_hash_raw(const char *name, bool case_sensitive) {
    unsigned int hash = 5381;
    unsigned char c;
    while ((c = (unsigned char)*name++)) {
        hash = ((hash << 5) + hash) + (case_sensitive ? c : LINK_TOLOWER(c));
    }
    return hash;
}

/* Prime numbers for hash table sizes (Iteration 48) */
static const size_t g_hash_primes[] = {
    127, 257, 521, 1031, 2053, 4099, 8209, 16411, 32771, 65537
};
#define HASH_PRIME_COUNT (sizeof(g_hash_primes)/sizeof(g_hash_primes[0]))

static size_t next_hash_prime(size_t current) {
    for (size_t i = 0; i < HASH_PRIME_COUNT; i++) {
        if (g_hash_primes[i] > current) {
            return g_hash_primes[i];
        }
    }
    return current * 2 + 1;  /* Fallback for very large tables */
}

/* Forward declarations for hash table management */
static bool link_hash_init(link_hash_table_t *ht, size_t initial_size);
static void link_hash_free(link_hash_table_t *ht);
static bool link_hash_resize(link_hash_table_t *ht, link_symbol_t *symbols, size_t symbol_count);
static bool link_hash_insert_with_hash(link_hash_table_t *ht, uint32_t hash, size_t index, link_symbol_t *symbols);

/*===========================================================================
 * Linker Context Structure
 *===========================================================================*/

struct link_context_s {
    link_options_t      options;

    /* Input files */
    liblink_omf_file_t        **input_omfs;
    /* LNK-74: per input_omfs entry, the ORCA library source file a member
     * came from, ((library + 1) << 16) | dictionary file number; 0 if none. */
    uint32_t                   *input_file_key;
    int                 input_count;
    int                 input_omf_capacity;

    /* Combined segments */
    link_input_segment_t    *segments;
    size_t              segment_count;
    size_t              segment_capacity;

    /* LNK-45: segments an obj(SEG) selector dropped (not placed), with the
     * object they came from, so an INTERSEG into one can bind by name. */
    liblink_segment_t        **dropped_segs;
    const liblink_omf_file_t **dropped_files;
    /* LNK-38 load-segment descriptors built by link_group_by_loadname
     * (heap; the -lseg descriptors from main are static). */
    link_lseg_desc_t   *owned_load_segs;
    char               *owned_load_pool;
    size_t              dropped_count;
    size_t              dropped_capacity;

    /* Symbol table */
    link_symbol_t      *symbols;
    size_t              symbol_count;
    size_t              symbol_capacity;
    uint32_t            mpw_touch_seq;   /* LNK-60 */
    uint32_t            mpw_seg_base;    /* LNK-60: the stamp before this segment */

    /* Dynamic symbol hash table (Iteration 46/48) */
    link_hash_table_t   symbol_hash;

    /* Output */
    liblink_omf_file_t         *output;

    /* State */
    int                 error_count;
    bool                body_named;     /* single-segment output took its name
                                         * from the first segment that has data */
    int                 warning_count;
    uint32_t            current_addr;

    /* Global segment renumbering (avoid cross-file seg_num collisions) */
    uint16_t            next_global_seg_num;

    /* Incremental linking */
    uint64_t            incremental_sig;
    bool                incremental_sig_valid;

    /* Linker script */
    link_script_t       script;

    /* Debug sidecar data */
    link_debug_file_t  *debug_files;
    size_t              debug_file_count;
    size_t              debug_file_capacity;
    link_debug_line_t  *debug_lines;
    size_t              debug_line_count;
    size_t              debug_line_capacity;
    link_debug_symbol_t *debug_symbols;
    size_t               debug_symbol_count;
    size_t               debug_symbol_capacity;
};

/* Ledger LNK-07.  A symbol defined by two objects used to be resolved
 * first-wins with the warning gated behind --verbose, while generate_output()
 * re-emitted one $E6 per INPUT symbol and looked the value up BY NAME -- so the
 * second object's symbol shipped with the first object's address.  Two objects
 * both defining `ENTRY dup` linked with rc=0 and produced `GLOBAL sym=dup
 * val=$000000` twice, while the second `dup` was really at $000004.  Any relink
 * against that output binds to the wrong address, non-deterministically by
 * record order.
 *
 * A conflicting definition is an error.  ROSETTA_LINK_ALLOW_DUPLICATE=1 restores
 * first-wins for anyone who deliberately relies on it -- but it has to be asked
 * for, and the warning is printed either way. */
/* LNK-45: remember a segment an obj(SEG) selector dropped. */
static void link_note_dropped(link_context_t *ctx, liblink_segment_t *seg,
                              const liblink_omf_file_t *file) {
    for (size_t d = 0; d < ctx->dropped_count; d++)
        if (ctx->dropped_segs[d] == seg) return;
    if (ctx->dropped_count == ctx->dropped_capacity) {
        size_t cap = ctx->dropped_capacity ? ctx->dropped_capacity * 2 : 64;
        liblink_segment_t **s = (liblink_segment_t **)realloc(ctx->dropped_segs, cap * sizeof(*s));
        if (!s) return;
        ctx->dropped_segs = s;
        const liblink_omf_file_t **f =
            (const liblink_omf_file_t **)realloc((void *)ctx->dropped_files, cap * sizeof(*f));
        if (!f) return;
        ctx->dropped_files = f;
        ctx->dropped_capacity = cap;
    }
    ctx->dropped_segs[ctx->dropped_count] = seg;
    ctx->dropped_files[ctx->dropped_count] = file;
    ctx->dropped_count++;
}

static void link_report_duplicate(link_context_t *ctx, const char *name,
                                  uint32_t first_value, uint32_t dup_value,
                                  uint16_t first_seg, uint16_t dup_seg)
{
    /* The SAME definition reached here twice -- the -lseg descriptor path and
     * the plain path both collect from a segment that appears in both -- which
     * is not a conflict.  Only a definition that actually disagrees is. */
    if (first_value == dup_value && first_seg == dup_seg) return;

    const char *v = getenv("ROSETTA_LINK_ALLOW_DUPLICATE");
    bool allow = v && v[0] && strcmp(v, "0") != 0;
    fprintf(stderr,
            "linkiigs: %s: symbol '%s' is defined twice (first at $%06X, again at $%06X)%s\n",
            allow ? "warning" : "error", name,
            (unsigned)first_value, (unsigned)dup_value,
            allow ? " -- keeping the first"
                  : " -- set ROSETTA_LINK_ALLOW_DUPLICATE=1 to keep the first");
    if (!allow) ctx->error_count++;
}


static void link_warn_untagged_segment_opcodes(link_context_t *ctx,
                                               const liblink_segment_t *seg) {
    if (!ctx || !seg || ctx->options.cpu_target == CPU_ALL ||
        ctx->options.cpu_target == CPU_65816) {
        return;
    }

    for (size_t offset = 0; offset < seg->data_len; ) {
        uint8_t opcode = seg->data[offset];
        if (!lib65816_validate_opcode_for_cpu(opcode, ctx->options.cpu_target)) {
            const opcode_info_t *info = lib65816_get_opcode(opcode);
            fprintf(stderr, "Warning: Segment '%s' offset $%04zX: "
                    "%s ($%02X) not valid for %s\n",
                    seg->seg_name, offset,
                    info->name, opcode,
                    lib65816_cpu_name(ctx->options.cpu_target));
            ctx->warning_count++;
        }

        /* Best-effort stepping for legacy untagged inputs. */
        const opcode_info_t *info = lib65816_get_opcode(opcode);
        offset += info->base_size > 0 ? info->base_size : 1;
    }
}

static bool link_debug_reserve_files(link_context_t *ctx, size_t needed) {
    size_t new_cap;
    link_debug_file_t *files;

    if (!ctx) return false;
    if (needed <= ctx->debug_file_capacity) return true;

    new_cap = ctx->debug_file_capacity ? ctx->debug_file_capacity * 2 : 8;
    while (new_cap < needed) new_cap *= 2;

    files = (link_debug_file_t *)liblink_realloc_safe(
        ctx->debug_files, new_cap * sizeof(link_debug_file_t));
    if (!files) return false;

    ctx->debug_files = files;
    ctx->debug_file_capacity = new_cap;
    return true;
}

static bool link_debug_reserve_lines(link_context_t *ctx, size_t needed) {
    size_t new_cap;
    link_debug_line_t *lines;

    if (!ctx) return false;
    if (needed <= ctx->debug_line_capacity) return true;

    new_cap = ctx->debug_line_capacity ? ctx->debug_line_capacity * 2 : 128;
    while (new_cap < needed) new_cap *= 2;

    lines = (link_debug_line_t *)liblink_realloc_safe(
        ctx->debug_lines, new_cap * sizeof(link_debug_line_t));
    if (!lines) return false;

    ctx->debug_lines = lines;
    ctx->debug_line_capacity = new_cap;
    return true;
}

static bool link_debug_reserve_symbols(link_context_t *ctx, size_t needed) {
    size_t new_cap;
    link_debug_symbol_t *symbols;

    if (!ctx) return false;
    if (needed <= ctx->debug_symbol_capacity) return true;

    new_cap = ctx->debug_symbol_capacity ? ctx->debug_symbol_capacity * 2 : 128;
    while (new_cap < needed) new_cap *= 2;

    symbols = (link_debug_symbol_t *)liblink_realloc_safe(
        ctx->debug_symbols, new_cap * sizeof(link_debug_symbol_t));
    if (!symbols) return false;

    ctx->debug_symbols = symbols;
    ctx->debug_symbol_capacity = new_cap;
    return true;
}

static int link_debug_find_or_add_file(link_context_t *ctx, const char *path) {
    size_t i;

    if (!ctx || !path || !*path) return -1;

    for (i = 0; i < ctx->debug_file_count; i++) {
        if (strcmp(ctx->debug_files[i].path, path) == 0) {
            return (int)i;
        }
    }

    if (!link_debug_reserve_files(ctx, ctx->debug_file_count + 1)) {
        return -1;
    }

    memset(&ctx->debug_files[ctx->debug_file_count], 0, sizeof(ctx->debug_files[0]));
    liblink_strcpy(ctx->debug_files[ctx->debug_file_count].path, path,
                   sizeof(ctx->debug_files[ctx->debug_file_count].path));
    ctx->debug_file_count++;
    return (int)(ctx->debug_file_count - 1);
}

static bool link_debug_add_line(link_context_t *ctx, liblink_segment_t *source_seg,
                                uint32_t offset, uint32_t file_index,
                                uint32_t line, uint16_t column, uint16_t flags) {
    link_debug_line_t *entry;

    if (!ctx || !source_seg) return false;
    if (!link_debug_reserve_lines(ctx, ctx->debug_line_count + 1)) return false;

    if (ctx->debug_line_count > 0) {
        const link_debug_line_t *prev = &ctx->debug_lines[ctx->debug_line_count - 1];
        if (prev->source_seg == source_seg &&
            prev->offset == offset &&
            prev->file_index == file_index &&
            prev->line == line &&
            prev->column == column &&
            prev->flags == flags) {
            return true;
        }
    }

    entry = &ctx->debug_lines[ctx->debug_line_count++];
    memset(entry, 0, sizeof(*entry));
    entry->source_seg = source_seg;
    entry->offset = offset;
    entry->file_index = file_index;
    entry->line = line;
    entry->column = column;
    entry->flags = flags;
    return true;
}

static bool link_debug_add_symbol(link_context_t *ctx, const char *name,
                                  const char *type, liblink_segment_t *source_seg,
                                  uint32_t offset, uint32_t absolute_addr,
                                  bool has_absolute_addr, int file_index,
                                  uint32_t line, bool exported) {
    link_debug_symbol_t *entry;

    if (!ctx || !name || !*name) return false;
    if (!link_debug_reserve_symbols(ctx, ctx->debug_symbol_count + 1)) return false;

    entry = &ctx->debug_symbols[ctx->debug_symbol_count++];
    memset(entry, 0, sizeof(*entry));
    liblink_strcpy(entry->name, name, sizeof(entry->name));
    if (type && *type) {
        liblink_strcpy(entry->type, type, sizeof(entry->type));
    } else {
        liblink_strcpy(entry->type, "LABEL", sizeof(entry->type));
    }
    entry->source_seg = source_seg;
    entry->offset = offset;
    entry->absolute_addr = absolute_addr;
    entry->has_absolute_addr = has_absolute_addr;
    entry->file_index = file_index;
    entry->line = line;
    entry->exported = exported;
    return true;
}

static bool link_debug_parse_u32(const char *text, uint32_t *value) {
    char *end = NULL;
    unsigned long parsed;

    if (!text || !*text || !value) return false;

    if (*text == '$') {
        parsed = strtoul(text + 1, &end, 16);
    } else {
        parsed = strtoul(text, &end, 0);
    }

    if (!end || end == text || (*end != '\0' && !isspace((unsigned char)*end))) {
        return false;
    }

    *value = (uint32_t)parsed;
    return true;
}

static bool link_debug_parse_key_u32(const char *text, const char *key,
                                     bool required, uint32_t *value) {
    const char *pos;
    char token[64];
    size_t len;

    if (!value) return false;
    pos = strstr(text, key);
    if (!pos) return !required;

    pos += strlen(key);
    while (*pos && isspace((unsigned char)*pos)) pos++;
    len = strcspn(pos, " \t\r\n");
    if (len == 0 || len >= sizeof(token)) return false;
    memcpy(token, pos, len);
    token[len] = '\0';
    return link_debug_parse_u32(token, value);
}

static bool link_debug_extract_quoted(const char *text, char *out, size_t out_sz,
                                      const char **after_out) {
    const char *start;
    const char *end;
    size_t len;

    if (!text || !out || out_sz == 0) return false;

    start = strchr(text, '"');
    if (!start) return false;
    end = strchr(start + 1, '"');
    if (!end) return false;

    len = (size_t)(end - (start + 1));
    if (len >= out_sz) len = out_sz - 1;
    memcpy(out, start + 1, len);
    out[len] = '\0';
    if (after_out) *after_out = end + 1;
    return true;
}

static uint16_t link_debug_parse_line_flags(const char *text) {
    uint16_t flags = 0;

    if (!text) return 0;
    if (strstr(text, " stmt")) flags |= LINK_DEBUG_LINE_FLAG_STMT;
    if (strstr(text, " prologue_end")) flags |= LINK_DEBUG_LINE_FLAG_PROLOGUE_END;
    if (strstr(text, " epilogue_begin")) flags |= LINK_DEBUG_LINE_FLAG_EPILOGUE_BEGIN;
    if (strstr(text, " end_sequence")) flags |= LINK_DEBUG_LINE_FLAG_END_SEQUENCE;
    return flags;
}

typedef struct {
    link_context_t *ctx;
    const liblink_omf_file_t *omf;
    const uint16_t *old_seg_nums;
    int *file_map;
    size_t file_map_count;
    liblink_segment_t *current_segment;
} link_debug_parse_state_t;

static bool link_debug_set_file_map(link_debug_parse_state_t *state,
                                    uint32_t local_file_id, int global_file_id) {
    size_t old_count;
    size_t new_count;
    int *file_map;

    if (!state) return false;
    if (local_file_id < state->file_map_count) {
        state->file_map[local_file_id] = global_file_id;
        return true;
    }

    old_count = state->file_map_count;
    new_count = local_file_id + 1;
    file_map = (int *)realloc(state->file_map, new_count * sizeof(int));
    if (!file_map) return false;

    state->file_map = file_map;
    for (size_t i = old_count; i < new_count; i++) {
        state->file_map[i] = -1;
    }
    state->file_map_count = new_count;
    state->file_map[local_file_id] = global_file_id;
    return true;
}

static int link_debug_lookup_file(const link_debug_parse_state_t *state, uint32_t local_file_id) {
    if (!state || local_file_id >= state->file_map_count) return -1;
    return state->file_map[local_file_id];
}

static liblink_segment_t *link_debug_find_input_segment(const link_debug_parse_state_t *state,
                                                        const char *seg_name,
                                                        uint32_t old_seg_num) {
    size_t i;

    if (!state || !state->omf) return NULL;

    if (old_seg_num != 0 && state->old_seg_nums) {
        for (i = 0; i < state->omf->segment_count; i++) {
            if (state->old_seg_nums[i] == (uint16_t)old_seg_num) {
                return state->omf->segments[i];
            }
        }
    }

    if (seg_name && *seg_name) {
        /* OMF segment names are not case-normalized; match case-insensitively
         * so debug sidecars from different asmiigs invocations still resolve. */
        for (i = 0; i < state->omf->segment_count; i++) {
            if (liblink_strcasecmp(state->omf->segments[i]->seg_name, seg_name) == 0) {
                return state->omf->segments[i];
            }
        }
    }

    return NULL;
}

/* True when both names reach the same file.  The output need not exist yet;
 * an existing input cannot be it then, which is the answer wanted. */
static bool link_same_file_path(const char *a, const char *b) {
    if (!a || !b || !*a || !*b) return false;
#ifdef _WIN32
    char fa[1024], fb[1024];
    if (!_fullpath(fa, a, sizeof(fa)) || !_fullpath(fb, b, sizeof(fb))) return false;
    for (char *p = fa; *p; p++) if (*p == '/') *p = '\\';
    for (char *p = fb; *p; p++) if (*p == '/') *p = '\\';
    return _stricmp(fa, fb) == 0;
#else
    struct stat sa, sb;
    if (stat(a, &sa) != 0 || stat(b, &sb) != 0) return false;
    return sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
#endif
}

static int link_debug_load_sidecar(link_context_t *ctx, const char *object_path,
                                   const char *debug_path_override,
                                   const liblink_omf_file_t *omf,
                                   const uint16_t *old_seg_nums) {
    enum {
        LINK_DEBUG_SECTION_NONE = 0,
        LINK_DEBUG_SECTION_FILES,
        LINK_DEBUG_SECTION_LINES,
        LINK_DEBUG_SECTION_SYMBOLS
    } section = LINK_DEBUG_SECTION_NONE;
    link_debug_parse_state_t state;
    char sidecar_path[1024];
    char line[512];
    FILE *fp;

    if (!ctx || !ctx->options.emit_debug_info || !object_path || !omf) return 0;

    if (debug_path_override && *debug_path_override) {
        liblink_strcpy(sidecar_path, debug_path_override, sizeof(sidecar_path));
    } else {
        link_build_output_path(sidecar_path, sizeof(sidecar_path), object_path, ".dbg");
    }
    if (!link_file_exists(sidecar_path)) return 0;

    /* Ledger LNK-16: `-g t.omf -o t.s16` names its own sidecar t.dbg, which
     * is the object's.  Reading it and then writing over it lost the object's
     * line table with exit 0, so the next link emitted no lines at all. */
    if (link_same_file_path(sidecar_path, ctx->options.debug_info_file)) {
        fprintf(stderr, "Error: the linked debug sidecar %s would overwrite the input "
                        "debug sidecar of %s; name another with --debug-file\n",
                ctx->options.debug_info_file, object_path);
        ctx->error_count++;
        return 0;
    }

    fp = fopen(sidecar_path, "r");
    if (!fp) return -1;

    memset(&state, 0, sizeof(state));
    state.ctx = ctx;
    state.omf = omf;
    state.old_seg_nums = old_seg_nums;

    while (fgets(line, sizeof(line), fp)) {
        char *cursor = line;

        while (*cursor && isspace((unsigned char)*cursor)) cursor++;
        if (*cursor == '\0' || *cursor == '\n' || *cursor == '\r' ||
            *cursor == ';' || *cursor == '#') {
            continue;
        }

        if (*cursor == '.') {
            if (strncmp(cursor, ".debug_files", 12) == 0) {
                section = LINK_DEBUG_SECTION_FILES;
            } else if (strncmp(cursor, ".debug_lines", 12) == 0) {
                section = LINK_DEBUG_SECTION_LINES;
            } else if (strncmp(cursor, ".debug_symbols", 14) == 0) {
                section = LINK_DEBUG_SECTION_SYMBOLS;
            } else {
                section = LINK_DEBUG_SECTION_NONE;
            }
            continue;
        }

        if (section == LINK_DEBUG_SECTION_FILES && strncmp(cursor, "file ", 5) == 0) {
            char path[LINK_DEBUG_PATH_MAX];
            const char *after = NULL;
            uint32_t local_file_id = 0;
            int global_file_id;

            if (!link_debug_parse_key_u32(cursor, "file ", true, &local_file_id)) continue;
            if (!link_debug_extract_quoted(cursor, path, sizeof(path), &after)) continue;

            global_file_id = link_debug_find_or_add_file(ctx, path);
            if (global_file_id >= 0) {
                link_debug_set_file_map(&state, local_file_id, global_file_id);
            }
            (void)after;
            continue;
        }

        if (section == LINK_DEBUG_SECTION_LINES) {
            if (strncmp(cursor, "segment ", 8) == 0) {
                char seg_name[LIBLINK_MAX_SEGMENT_NAME];
                uint32_t seg_num = 0;

                if (!link_debug_extract_quoted(cursor, seg_name, sizeof(seg_name), NULL)) {
                    state.current_segment = NULL;
                    continue;
                }
                (void)link_debug_parse_key_u32(cursor, "num ", false, &seg_num);
                state.current_segment =
                    link_debug_find_input_segment(&state, seg_name, seg_num);
                continue;
            }

            if (state.current_segment) {
                uint32_t addr = 0;
                uint32_t local_file_id = 0;
                uint32_t line_no = 0;
                uint32_t column = 0;
                int global_file_id;

                if (!link_debug_parse_key_u32(cursor, "addr ", true, &addr)) continue;
                if (!link_debug_parse_key_u32(cursor, "file ", true, &local_file_id)) continue;
                if (!link_debug_parse_key_u32(cursor, "line ", true, &line_no)) continue;
                (void)link_debug_parse_key_u32(cursor, "column ", false, &column);

                global_file_id = link_debug_lookup_file(&state, local_file_id);
                if (global_file_id < 0) continue;

                link_debug_add_line(ctx, state.current_segment, addr,
                                    (uint32_t)global_file_id, line_no,
                                    (uint16_t)column, link_debug_parse_line_flags(cursor));
            }
            continue;
        }

        if (section == LINK_DEBUG_SECTION_SYMBOLS && strncmp(cursor, "symbol ", 7) == 0) {
            char name[LINK_DEBUG_NAME_MAX];
            char type[LINK_DEBUG_TYPE_MAX] = "";
            char seg_name[LIBLINK_MAX_SEGMENT_NAME] = "";
            uint32_t addr = 0;
            uint32_t local_file_id = 0;
            uint32_t line_no = 0;
            uint32_t seg_num = 0;
            int global_file_id = -1;
            liblink_segment_t *source_seg = NULL;
            const char *after_name = NULL;
            const char *type_pos;
            const char *segment_pos;

            if (!link_debug_extract_quoted(cursor, name, sizeof(name), &after_name)) {
                continue;
            }
            if (!link_debug_parse_key_u32(after_name, "addr ", true, &addr)) continue;

            type_pos = strstr(after_name, "type ");
            if (type_pos) {
                type_pos += 5;
                size_t len = strcspn(type_pos, " \t\r\n");
                if (len >= sizeof(type)) len = sizeof(type) - 1;
                memcpy(type, type_pos, len);
                type[len] = '\0';
            }

            segment_pos = strstr(after_name, "segment ");
            if (segment_pos && link_debug_extract_quoted(segment_pos, seg_name, sizeof(seg_name), NULL)) {
                (void)link_debug_parse_key_u32(after_name, "segnum ", false, &seg_num);
                source_seg = link_debug_find_input_segment(&state, seg_name, seg_num);
            }

            if (link_debug_parse_key_u32(after_name, "file ", false, &local_file_id)) {
                global_file_id = link_debug_lookup_file(&state, local_file_id);
            }
            (void)link_debug_parse_key_u32(after_name, "line ", false, &line_no);

            link_debug_add_symbol(ctx, name, type, source_seg, addr, addr,
                                  source_seg == NULL, global_file_id, line_no,
                                  strstr(after_name, " export") != NULL);
        }
    }

    free(state.file_map);
    fclose(fp);
    return 0;
}

static bool link_debug_resolve_segment_address(const link_context_t *ctx,
                                               const liblink_segment_t *source_seg,
                                               uint32_t *base_addr) {
    size_t i;

    if (!ctx || !source_seg || !base_addr) return false;

    for (i = 0; i < ctx->segment_count; i++) {
        if (ctx->segments[i].source_seg == source_seg) {
            *base_addr = ctx->segments[i].assigned_addr;
            return true;
        }
    }

    return false;
}

static void link_debug_write_flag_words(FILE *fp, uint16_t flags) {
    if (!fp) return;
    if (flags & LINK_DEBUG_LINE_FLAG_STMT) fputs(" stmt", fp);
    if (flags & LINK_DEBUG_LINE_FLAG_PROLOGUE_END) fputs(" prologue_end", fp);
    if (flags & LINK_DEBUG_LINE_FLAG_EPILOGUE_BEGIN) fputs(" epilogue_begin", fp);
    if (flags & LINK_DEBUG_LINE_FLAG_END_SEQUENCE) fputs(" end_sequence", fp);
}

/* LOOPA-11.  A linked sidecar names segments by the number they carry IN THE
 * FILE, which is what the System Loader and the fork's LOADMAP report.  The
 * ExpressLoad and Tool writers put ~ExpressLoad first and renumber the load
 * segments that have data 2..N+1 in order (LOOPA-02, link_write_expressload);
 * every other format keeps the segment's own number.  0 = not in the file. */
static uint16_t link_output_file_segnum(const link_context_t *ctx,
                                        const liblink_segment_t *seg) {
    if (!ctx || !seg || !ctx->output) return 0;
    if (ctx->options.output_format != LINK_OUTPUT_EXPRESSLOAD &&
        ctx->options.output_format != LINK_OUTPUT_TOOL) {
        return seg->seg_num;
    }
    uint32_t next = 2;
    for (size_t i = 0; i < ctx->output->segment_count; i++) {
        const liblink_segment_t *s = ctx->output->segments[i];
        if (!s || !s->data || s->data_len == 0) continue;
        if (s == seg) return next > 0xFFFFu ? 0 : (uint16_t)next;
        next++;
    }
    return 0;
}

/* Where a byte of an input segment sits in the output: the output segment and
 * the offset within it.  False when the input segment was not emitted. */
static bool link_debug_resolve_output(const link_context_t *ctx,
                                      const liblink_segment_t *source_seg,
                                      uint32_t offset,
                                      const liblink_segment_t **out_seg,
                                      uint32_t *out_offset) {
    if (!ctx || !source_seg) return false;
    for (size_t i = 0; i < ctx->segment_count; i++) {
        const link_input_segment_t *iseg = &ctx->segments[i];
        if (iseg->source_seg != source_seg || !iseg->out_seg) continue;
        if (link_output_file_segnum(ctx, iseg->out_seg) == 0) return false;
        *out_seg = iseg->out_seg;
        *out_offset = iseg->out_offset + offset;
        return true;
    }
    return false;
}

typedef struct {
    uint32_t address;
    const link_debug_line_t *entry;
    uint16_t segnum;                /* file segment number (LOOPA-11) */
    uint32_t seg_offset;            /* offset within that output segment */
} link_debug_line_out_t;

typedef struct {
    uint32_t address;
    char name[LINK_DEBUG_NAME_MAX];
    char type[LINK_DEBUG_TYPE_MAX];
    int file_index;
    uint32_t line;
    bool exported;
    uint16_t segnum;                /* 0 = absolute (an equate, or not emitted) */
    uint32_t seg_offset;
} link_debug_symbol_out_t;

static int link_debug_compare_lines(const void *lhs, const void *rhs) {
    const link_debug_line_out_t *a = (const link_debug_line_out_t *)lhs;
    const link_debug_line_out_t *b = (const link_debug_line_out_t *)rhs;

    if (a->segnum < b->segnum) return -1;
    if (a->segnum > b->segnum) return 1;
    if (a->seg_offset < b->seg_offset) return -1;
    if (a->seg_offset > b->seg_offset) return 1;
    if (a->entry->file_index < b->entry->file_index) return -1;
    if (a->entry->file_index > b->entry->file_index) return 1;
    if (a->entry->line < b->entry->line) return -1;
    if (a->entry->line > b->entry->line) return 1;
    return 0;
}

static int link_debug_compare_symbols(const void *lhs, const void *rhs) {
    const link_debug_symbol_out_t *a = (const link_debug_symbol_out_t *)lhs;
    const link_debug_symbol_out_t *b = (const link_debug_symbol_out_t *)rhs;

    if (a->address < b->address) return -1;
    if (a->address > b->address) return 1;
    return strcmp(a->name, b->name);
}

static bool link_debug_has_symbol_output(const link_debug_symbol_out_t *entries,
                                         size_t count, const char *name,
                                         uint32_t address) {
    size_t i;

    if (!entries || !name) return false;
    for (i = 0; i < count; i++) {
        if (entries[i].address == address && strcmp(entries[i].name, name) == 0) {
            return true;
        }
    }
    return false;
}

static link_input_segment_t* find_segment_by_num(link_context_t *ctx, uint16_t seg_num);
static bool link_name_is_data_local(link_context_t *ctx, const char *name);   /* LNK-72 */
static bool link_name_is_data_area(link_context_t *ctx, const char *name);    /* LNK-72 */

static int link_write_debug_file(link_context_t *ctx) {
    link_debug_line_out_t *line_entries = NULL;
    link_debug_symbol_out_t *symbol_entries = NULL;
    size_t resolved_line_count = 0;
    size_t resolved_symbol_count = 0;
    FILE *fp = NULL;

    if (!ctx || !ctx->options.emit_debug_info || !ctx->options.debug_info_file) {
        return 0;
    }

    if (ctx->debug_line_count > 0) {
        line_entries = (link_debug_line_out_t *)calloc(ctx->debug_line_count, sizeof(*line_entries));
        if (!line_entries) return -1;
        for (size_t i = 0; i < ctx->debug_line_count; i++) {
            uint32_t base_addr = 0;
            const liblink_segment_t *out_seg = NULL;
            uint32_t seg_offset = 0;
            if (!link_debug_resolve_segment_address(ctx, ctx->debug_lines[i].source_seg, &base_addr) ||
                !link_debug_resolve_output(ctx, ctx->debug_lines[i].source_seg,
                                           ctx->debug_lines[i].offset, &out_seg, &seg_offset)) {
                continue;
            }
            line_entries[resolved_line_count].address = base_addr + ctx->debug_lines[i].offset;
            line_entries[resolved_line_count].entry = &ctx->debug_lines[i];
            line_entries[resolved_line_count].segnum = link_output_file_segnum(ctx, out_seg);
            line_entries[resolved_line_count].seg_offset = seg_offset;
            resolved_line_count++;
        }
        if (resolved_line_count > 1) {
            qsort(line_entries, resolved_line_count, sizeof(*line_entries), link_debug_compare_lines);
        }
    }

    symbol_entries = (link_debug_symbol_out_t *)calloc(ctx->debug_symbol_count + ctx->symbol_count,
                                                       sizeof(*symbol_entries));
    if (!symbol_entries) {
        free(line_entries);
        return -1;
    }

    for (size_t i = 0; i < ctx->debug_symbol_count; i++) {
        uint32_t address = ctx->debug_symbols[i].absolute_addr;
        if (!ctx->debug_symbols[i].has_absolute_addr) {
            uint32_t base_addr = 0;
            if (!link_debug_resolve_segment_address(ctx, ctx->debug_symbols[i].source_seg, &base_addr)) {
                continue;
            }
            address = base_addr + ctx->debug_symbols[i].offset;
        }

        if (link_debug_has_symbol_output(symbol_entries, resolved_symbol_count,
                                         ctx->debug_symbols[i].name, address)) {
            continue;
        }

        symbol_entries[resolved_symbol_count].address = address;
        liblink_strcpy(symbol_entries[resolved_symbol_count].name,
                       ctx->debug_symbols[i].name,
                       sizeof(symbol_entries[resolved_symbol_count].name));
        liblink_strcpy(symbol_entries[resolved_symbol_count].type,
                       ctx->debug_symbols[i].type,
                       sizeof(symbol_entries[resolved_symbol_count].type));
        symbol_entries[resolved_symbol_count].file_index = ctx->debug_symbols[i].file_index;
        symbol_entries[resolved_symbol_count].line = ctx->debug_symbols[i].line;
        symbol_entries[resolved_symbol_count].exported = ctx->debug_symbols[i].exported;
        if (!ctx->debug_symbols[i].has_absolute_addr) {
            const liblink_segment_t *out_seg = NULL;
            uint32_t seg_offset = 0;
            if (link_debug_resolve_output(ctx, ctx->debug_symbols[i].source_seg,
                                          ctx->debug_symbols[i].offset, &out_seg, &seg_offset)) {
                symbol_entries[resolved_symbol_count].segnum = link_output_file_segnum(ctx, out_seg);
                symbol_entries[resolved_symbol_count].seg_offset = seg_offset;
            }
        }
        resolved_symbol_count++;
    }

    for (size_t i = 0; i < ctx->symbol_count; i++) {
        if (!ctx->symbols[i].defined) continue;
        if (link_debug_has_symbol_output(symbol_entries, resolved_symbol_count,
                                         ctx->symbols[i].name, ctx->symbols[i].value)) {
            continue;
        }

        symbol_entries[resolved_symbol_count].address = ctx->symbols[i].value;
        liblink_strcpy(symbol_entries[resolved_symbol_count].name,
                       ctx->symbols[i].name,
                       sizeof(symbol_entries[resolved_symbol_count].name));
        liblink_strcpy(symbol_entries[resolved_symbol_count].type,
                       "LABEL", sizeof(symbol_entries[resolved_symbol_count].type));
        symbol_entries[resolved_symbol_count].file_index = -1;
        symbol_entries[resolved_symbol_count].line = 0;
        symbol_entries[resolved_symbol_count].exported = ctx->symbols[i].exported;
        /* A symbol from an object built without -g: its value is the input
         * segment's assigned address plus its offset (assign_addresses). */
        if (!ctx->symbols[i].is_absolute && ctx->symbols[i].segment > 0) {
            link_input_segment_t *iseg = find_segment_by_num(ctx, ctx->symbols[i].segment);
            const liblink_segment_t *out_seg = NULL;
            uint32_t seg_offset = 0;
            if (iseg && ctx->symbols[i].value >= iseg->assigned_addr &&
                ctx->symbols[i].value - iseg->assigned_addr < segment_extent(iseg->source_seg) &&
                link_debug_resolve_output(ctx, iseg->source_seg,
                                          ctx->symbols[i].value - iseg->assigned_addr,
                                          &out_seg, &seg_offset)) {
                symbol_entries[resolved_symbol_count].segnum = link_output_file_segnum(ctx, out_seg);
                symbol_entries[resolved_symbol_count].seg_offset = seg_offset;
            }
        }
        resolved_symbol_count++;
    }

    if (resolved_symbol_count > 1) {
        qsort(symbol_entries, resolved_symbol_count, sizeof(*symbol_entries),
              link_debug_compare_symbols);
    }

    fp = fopen(ctx->options.debug_info_file, "w");
    if (!fp) {
        free(line_entries);
        free(symbol_entries);
        return -1;
    }

    fprintf(fp, ".debug_info\n");
    fprintf(fp, "  producer \"Rosetta linkiigs %s\"\n", LINKIIGS_VERSION_STRING);
    fprintf(fp, "  output \"%s\"\n", ctx->options.output_file ? ctx->options.output_file : "a.out");
    fprintf(fp, "  cpu \"%s\"\n", lib65816_cpu_name(ctx->options.cpu_target));

    fprintf(fp, "\n.debug_files\n");
    for (size_t i = 0; i < ctx->debug_file_count; i++) {
        fprintf(fp, "  file %zu \"%s\"\n", i, ctx->debug_files[i].path);
    }

    /* LOOPA-11.  The segments of the file, by the number the file gives them.
     * `org` is the header ORG (0 = relocatable: the loader picks the base);
     * a flat binary or IIX image has no header, and its org is the address
     * the image is built for.  Lines below are OFFSETS within these
     * segments, the same shape as an object sidecar, so one reader serves
     * both and a relocated segment is placed by adding its runtime base. */
    {
        bool flat = ctx->options.output_format == LINK_OUTPUT_BINARY ||
                    ctx->options.output_format == LINK_OUTPUT_IIX;
        fprintf(fp, "\n.debug_segments\n");
        for (size_t i = 0; ctx->output && i < ctx->output->segment_count; i++) {
            const liblink_segment_t *s = ctx->output->segments[i];
            uint16_t num = link_output_file_segnum(ctx, s);
            if (!s || num == 0) continue;
            uint32_t org = flat && ctx->options.load_seg_count == 0
                         ? ctx->options.base_address : s->org;
            fprintf(fp, "  segment %u \"%s\" org $%06X length $%06X kind $%04X%s\n",
                    (unsigned)num, s->seg_name,
                    (unsigned)org, (unsigned)s->data_len, (unsigned)s->kind_attr,
                    (!flat && s->org == 0) ? " relocatable" : "");
        }
    }

    /* The extent each input segment that carries line rows occupies in the
     * output.  Without it a PC in code that has no lines (the runtime, a
     * library member built without -g) merged into the same output segment
     * reads as part of the last line before it.  A reader attributes a PC to
     * a line only inside one of these ranges. */
    fprintf(fp, "\n.debug_ranges\n");
    for (size_t i = 0; i < ctx->segment_count; i++) {
        const link_input_segment_t *iseg = &ctx->segments[i];
        uint16_t num;
        bool has_lines = false;
        if (!iseg->out_seg || (num = link_output_file_segnum(ctx, iseg->out_seg)) == 0) continue;
        for (size_t k = 0; k < ctx->debug_line_count && !has_lines; k++)
            has_lines = ctx->debug_lines[k].source_seg == iseg->source_seg;
        if (!has_lines) continue;
        fprintf(fp, "  range segnum %u start $%06X end $%06X \"%s\"\n", (unsigned)num,
                (unsigned)iseg->out_offset,
                (unsigned)(iseg->out_offset + segment_extent(iseg->source_seg)),
                iseg->source_seg->seg_name);
    }

    fprintf(fp, "\n.debug_lines\n");
    for (size_t i = 0; i < resolved_line_count; i++) {
        const link_debug_line_t *entry = line_entries[i].entry;
        if (i == 0 || line_entries[i - 1].segnum != line_entries[i].segnum) {
            const char *name = "";
            for (size_t k = 0; ctx->output && k < ctx->output->segment_count; k++) {
                if (link_output_file_segnum(ctx, ctx->output->segments[k]) == line_entries[i].segnum) {
                    name = ctx->output->segments[k]->seg_name;
                    break;
                }
            }
            fprintf(fp, "  segment \"%s\" num %u\n", name, (unsigned)line_entries[i].segnum);
        }
        fprintf(fp, "  addr $%06X file %u line %u column %u",
                line_entries[i].seg_offset, entry->file_index,
                entry->line, entry->column);
        link_debug_write_flag_words(fp, entry->flags);
        fputc('\n', fp);
    }

    fprintf(fp, "\n.debug_symbols\n");
    for (size_t i = 0; i < resolved_symbol_count; i++) {
        fprintf(fp, "  symbol \"%s\" type %s addr $%06X",
                symbol_entries[i].name,
                symbol_entries[i].type[0] ? symbol_entries[i].type : "LABEL",
                symbol_entries[i].address);
        if (symbol_entries[i].file_index >= 0) {
            fprintf(fp, " file %d", symbol_entries[i].file_index);
        }
        if (symbol_entries[i].line > 0) {
            fprintf(fp, " line %u", symbol_entries[i].line);
        }
        if (symbol_entries[i].exported) {
            fputs(" export", fp);
        }
        if (symbol_entries[i].segnum) {
            fprintf(fp, " segnum %u offset $%06X", (unsigned)symbol_entries[i].segnum,
                    symbol_entries[i].seg_offset);
        }
        fputc('\n', fp);
    }

    fclose(fp);
    free(line_entries);
    free(symbol_entries);
    return 0;
}

/*===========================================================================
 * Context Creation/Destruction
 *===========================================================================*/

link_context_t* link_create(const link_options_t *options) {
    if (!options) return NULL;

    link_context_t *ctx = (link_context_t*)liblink_alloc_zero(sizeof(link_context_t));
    if (!ctx) return NULL;

    ctx->options = *options;

    /* Allocate input file array */
    /* Allocate enough for direct inputs + library-extracted files */
    ctx->input_omf_capacity = options->input_file_count + 256;
    ctx->input_omfs = (liblink_omf_file_t**)liblink_alloc_zero(ctx->input_omf_capacity * sizeof(liblink_omf_file_t*));
    ctx->input_file_key = (uint32_t*)liblink_alloc_zero(ctx->input_omf_capacity * sizeof(uint32_t));
    if (!ctx->input_omfs || !ctx->input_file_key) {
        free(ctx->input_omfs);
        free(ctx->input_file_key);
        free(ctx);
        return NULL;
    }

    /* Allocate segment array */
    ctx->segment_capacity = 64;
    ctx->segments = (link_input_segment_t*)liblink_alloc_zero(ctx->segment_capacity * sizeof(link_input_segment_t));
    if (!ctx->segments) {
        free(ctx->input_omfs);
        free(ctx->input_file_key);
        free(ctx);
        return NULL;
    }

    /* Allocate symbol array */
    ctx->symbol_capacity = 256;
    ctx->symbols = (link_symbol_t*)liblink_alloc_zero(ctx->symbol_capacity * sizeof(link_symbol_t));
    if (!ctx->symbols) {
        free(ctx->segments);
        free(ctx->input_omfs);
        free(ctx->input_file_key);
        free(ctx);
        return NULL;
    }

    /* Create output OMF */
    ctx->output = liblink_omf_file_create();
    if (ctx->output) ctx->output->image_base = options->base_address;   /* LNK-29 */
    if (!ctx->output) {
        free(ctx->symbols);
        free(ctx->segments);
        free(ctx->input_omfs);
        free(ctx->input_file_key);
        free(ctx);
        return NULL;
    }

    /* Initialize dynamic hash table (Iteration 48) */
    if (!link_hash_init(&ctx->symbol_hash, LINK_HASH_INITIAL)) {
        liblink_omf_file_free(ctx->output);
        free(ctx->symbols);
        free(ctx->segments);
        free(ctx->input_omfs);
        free(ctx->input_file_key);
        free(ctx);
        return NULL;
    }

    ctx->current_addr = options->base_address;
    ctx->next_global_seg_num = 1;

    return ctx;
}

void link_free(link_context_t *ctx) {
    if (!ctx) return;

    /* Free input files */
    for (int i = 0; i < ctx->input_count; i++) {
        liblink_omf_file_free(ctx->input_omfs[i]);
    }
    free(ctx->input_omfs);
    free(ctx->input_file_key);

    /* Free dynamic hash table (Iteration 48) */
    link_hash_free(&ctx->symbol_hash);

    free(ctx->debug_files);
    free(ctx->debug_lines);
    free(ctx->debug_symbols);
    free(ctx->segments);
    free(ctx->dropped_segs);
    free((void *)ctx->dropped_files);
    free(ctx->symbols);
    free(ctx->owned_load_segs);
    free(ctx->owned_load_pool);
    liblink_omf_file_free(ctx->output);
    free(ctx);
}

/*===========================================================================
 * Dynamic Hash Table Implementation (Iteration 48)
 *===========================================================================*/

static bool link_hash_init(link_hash_table_t *ht, size_t initial_size) {
    ht->bucket_count = initial_size;
    ht->entry_count = 0;
    ht->buckets = (link_hash_entry_t**)liblink_alloc_zero(initial_size * sizeof(link_hash_entry_t*));
    return ht->buckets != NULL;
}

static void link_hash_free(link_hash_table_t *ht) {
    if (!ht->buckets) return;
    for (size_t i = 0; i < ht->bucket_count; i++) {
        link_hash_entry_t *entry = ht->buckets[i];
        while (entry) {
            link_hash_entry_t *next = entry->next;
            free(entry);
            entry = next;
        }
    }
    free(ht->buckets);
    ht->buckets = NULL;
    ht->bucket_count = 0;
    ht->entry_count = 0;
}

static bool link_hash_resize(link_hash_table_t *ht, link_symbol_t *symbols, size_t symbol_count) {
    size_t new_size = next_hash_prime(ht->bucket_count);
    link_hash_entry_t **new_buckets = (link_hash_entry_t**)liblink_alloc_zero(new_size * sizeof(link_hash_entry_t*));
    if (!new_buckets) return false;

    /* Free old entries and rebuild */
    for (size_t i = 0; i < ht->bucket_count; i++) {
        link_hash_entry_t *entry = ht->buckets[i];
        while (entry) {
            link_hash_entry_t *next = entry->next;
            free(entry);
            entry = next;
        }
    }
    free(ht->buckets);

    ht->buckets = new_buckets;
    ht->bucket_count = new_size;
    ht->entry_count = 0;

    /* Re-insert all symbols using cached hash (Iteration 53) */
    for (size_t i = 0; i < symbol_count; i++) {
        unsigned int bucket = symbols[i].hash_cache % new_size;  /* Use cached hash */
        link_hash_entry_t *entry = (link_hash_entry_t*)liblink_alloc_zero(sizeof(link_hash_entry_t));
        if (!entry) return false;
        entry->symbol_index = i;
        entry->next = new_buckets[bucket];
        new_buckets[bucket] = entry;
        ht->entry_count++;
    }

    return true;
}

/* Iteration 53: Accept precomputed hash to avoid recomputation */
static bool link_hash_insert_with_hash(link_hash_table_t *ht, uint32_t hash, size_t index, link_symbol_t *symbols) {
    /* Check load factor and resize if needed */
    double load = (double)ht->entry_count / (double)ht->bucket_count;
    if (load > LINK_HASH_LOAD_THRESHOLD) {
        if (!link_hash_resize(ht, symbols, ht->entry_count)) {
            return false;  /* Resize failed, but continue anyway */
        }
    }

    unsigned int bucket = hash % ht->bucket_count;  /* Use precomputed hash */
    link_hash_entry_t *entry = (link_hash_entry_t*)liblink_alloc_zero(sizeof(link_hash_entry_t));
    if (!entry) return false;

    entry->symbol_index = index;
    entry->next = ht->buckets[bucket];
    ht->buckets[bucket] = entry;
    ht->entry_count++;
    return true;
}

/*===========================================================================
 * Symbol Table
 *===========================================================================*/

/* Ledger LNK-26.  An OMF GLOBAL with the private flag is known only inside
 * its own object file -- the scope the KIND private attribute gives a segment
 * name (LNK-23) -- so several files may each define a private label of one
 * name (GS/OS: three CDEVs' `main PROC`, ATalk's `disp_table PROC`).  Such a
 * symbol is kept in the one table with `scope` naming its file; a public
 * symbol has scope NULL.  A reference from a file sees that file's private
 * label first, then the public one. */
static link_symbol_t* find_symbol_scoped(link_context_t *ctx, const char *name,
                                         const liblink_omf_file_t *scope) {
    /* O(1) hash lookup with dynamic table (Iteration 46/48) */
    link_hash_table_t *ht = &ctx->symbol_hash;
    unsigned int bucket =
        link_symbol_hash_raw(name, ctx->options.case_sensitive) % ht->bucket_count;
    link_hash_entry_t *entry = ht->buckets[bucket];
    link_symbol_t *folded = NULL;

    while (entry) {
        /* LNK-13: the comparison must match the hash above, or a symbol lands
         * in a bucket its own lookup will not search. */
        const char *have = ctx->symbols[entry->symbol_index].name;
        if (ctx->symbols[entry->symbol_index].scope == scope &&
            (ctx->options.case_sensitive ? strcmp(have, name)
                                 : liblink_strcasecmp(have, name)) == 0) {
            /* Ledger LNK-55: names that differ only in case can both be
             * defined (CASE ON sources); the exact spelling wins. */
            if (ctx->options.case_sensitive || strcmp(have, name) == 0)
                return &ctx->symbols[entry->symbol_index];
            if (!folded) folded = &ctx->symbols[entry->symbol_index];
        }
        entry = entry->next;
    }
    return folded;
}

static link_symbol_t* find_symbol(link_context_t *ctx, const char *name) {
    return find_symbol_scoped(ctx, name, NULL);
}

/* The symbol a reference from object file `from` means. */
static link_symbol_t* find_ref(link_context_t *ctx, const char *name,
                               const liblink_omf_file_t *from) {
    if (from) {
        link_symbol_t *own = find_symbol_scoped(ctx, name, from);
        if (own && own->defined && !own->harvested) return own;
        /* Ledger LNK-45: an own (file-private) name harvested from a segment
         * an obj(SEG) selector dropped is not linked; a public definition
         * wins (MM/mm.asm's private `XSearch PROC` vs Patch2's `Export
         * XSearch`).  With none, the harvested one is still the answer. */
        if (own && own->defined) {
            link_symbol_t *pub = find_symbol_scoped(ctx, name, NULL);
            return (pub && pub->defined) ? pub : own;
        }
    }
    return find_symbol_scoped(ctx, name, NULL);
}

static link_symbol_t* add_symbol_new(link_context_t *ctx, const char *name,
                                     const liblink_omf_file_t *scope);

static link_symbol_t* add_symbol_scoped(link_context_t *ctx, const char *name,
                                        const liblink_omf_file_t *scope) {
    /* Check if exists */
    link_symbol_t *existing = find_symbol_scoped(ctx, name, scope);
    if (existing) return existing;
    return add_symbol_new(ctx, name, scope);
}

/* Ledger LNK-55.  The symbol a definition of `name` lands in.  GS.OS/Loader/
 * Loader.a is CASE ON and defines both `load_segment` (ExpressLoad.a) and
 * `Load_Segment PROC` (Segments.a); asmiigs keeps them apart, and Apple's
 * LinkIIGS linked them.  Folding case (LNK-13) made the second a duplicate.
 * A folded match already defined under another spelling is another symbol;
 * an undefined one (an import's placeholder) takes the defining spelling, so
 * a later definition spelled the placeholder's way gets its own symbol. */
static link_symbol_t* link_symbol_for_def(link_context_t *ctx, const char *name,
                                          const liblink_omf_file_t *scope) {
    link_symbol_t *s = find_symbol_scoped(ctx, name, scope);
    if (!s) return add_symbol_new(ctx, name, scope);
    if (ctx->options.case_sensitive || strcmp(s->name, name) == 0) return s;
    if (s->defined && !s->external && !s->harvested)
        return add_symbol_new(ctx, name, scope);
    if (!s->defined) liblink_strcpy(s->name, name, sizeof(s->name));
    return s;
}

static link_symbol_t* add_symbol_new(link_context_t *ctx, const char *name,
                                     const liblink_omf_file_t *scope) {

    /* Iteration 53: Compute hash once for insert and caching */
    uint32_t hash = link_symbol_hash_raw(name, ctx->options.case_sensitive);

    /* Expand symbol array if needed */
    if (ctx->symbol_count >= ctx->symbol_capacity) {
        size_t new_cap = ctx->symbol_capacity * 2;
        link_symbol_t *new_syms = (link_symbol_t*)liblink_realloc_safe(ctx->symbols,
                                      new_cap * sizeof(link_symbol_t));
        if (!new_syms) return NULL;
        ctx->symbols = new_syms;
        ctx->symbol_capacity = new_cap;
    }

    /* Add to dynamic hash table using precomputed hash (Iteration 53) */
    if (!link_hash_insert_with_hash(&ctx->symbol_hash, hash, ctx->symbol_count, ctx->symbols)) {
        /* Hash insert failed but we can still add symbol */
    }

    link_symbol_t *sym = &ctx->symbols[ctx->symbol_count++];
    memset(sym, 0, sizeof(link_symbol_t));
    liblink_strcpy(sym->name, name, sizeof(sym->name));
    sym->hash_cache = hash;  /* Iteration 53: Cache precomputed hash */
    sym->scope = scope;
    return sym;
}

static link_symbol_t* add_symbol(link_context_t *ctx, const char *name) {
    return add_symbol_scoped(ctx, name, NULL);
}

/* Ledger LNK-50.  LNK-03 registered the names a segment's extern_refs
 * import, so resolve_libraries() pulls the members defining them.  A name an
 * expression record carries (EXPR, ZEXPR, BEXPR, RELEXPR, LEXPR) reached
 * neither: a library member whose RELEXPR names another member -- the
 * Installer's GString.lib, `brl GStrCompareNoCase1` in GStrCompare (asmiigs
 * ASM-156) -- left that member unpulled and the name undefined.  Walk each
 * expression's name-bearing pushes ($82 weak, $83 label, $84 length, $85
 * type, $86 count) and register the names the same way -- except a name
 * its own file defines, which binds there (a private ENTRY, LNK-26). */
static bool link_omf_defines(const liblink_omf_file_t *omf, const char *name) {
    for (size_t s = 0; omf && s < omf->segment_count; s++)
        for (size_t k = 0; k < omf->segments[s]->symbol_count; k++)
            if (omf->segments[s]->symbols[k].exported &&
                liblink_strcasecmp(omf->segments[s]->symbols[k].name, name) == 0)
                return true;
    return false;
}

/* The names expression record `xr` carries, one per call: `*pos` starts at
 * 0; returns false when there are no more. */
static bool link_expr_next_name(const liblink_segment_t *seg, const liblink_expr_ref_t *xr,
                                size_t *pos, char name[256]) {
    uint8_t numlen = seg->numlen ? seg->numlen : 4;
    size_t p = *pos;
    while (p < xr->expr_len) {
        uint8_t op = xr->expr_bytes[p++];
        if (op == 0x00) break;
        if (op >= 0x82 && op <= 0x86) {
            size_t n = seg->lablen ? seg->lablen
                     : (p < xr->expr_len ? xr->expr_bytes[p++] : 0);
            if (n == 0 || p + n > xr->expr_len) break;
            memcpy(name, xr->expr_bytes + p, n);
            name[n] = '\0';
            p += n;
            while (n > 0 && name[n - 1] == ' ') name[--n] = '\0';
            if (n) { *pos = p; return true; }
        } else if (op == 0x81 || op == 0x87) {
            p += numlen;
        }
    }
    *pos = xr->expr_len;
    return false;
}

/* Ledger LNK-60.  MPW LinkIIGS moves a name to the head of its hash chain
 * when a segment references it.  A segment touches each name once, at its
 * first reference: `read` names setup_curr_mark, curr_mark, save_curr_mark in
 * that order (and curr_mark again later), and Apple's MSDOS.FST takes bucket
 * 139 as save_curr_mark, curr_mark, setup_curr_mark. */
static void link_mpw_touch(link_context_t *ctx, link_symbol_t *lsym) {
    if (lsym && lsym->mpw_touch <= ctx->mpw_seg_base) {
        lsym->mpw_touch = ++ctx->mpw_touch_seq;
        if (!lsym->mpw_first) lsym->mpw_first = lsym->mpw_touch;
    }
}

/* Ledger LNK-72.  ORCA Linker pass1 reads a USING ($E4) as a strong
 * reference to the data area's name, so it loads the library member that
 * holds the area. */
static void link_register_usings(link_context_t *ctx, const liblink_segment_t *seg) {
    for (size_t u = 0; u < seg->using_count; u++) {
        link_symbol_t *lsym = seg->usings[u].name[0] ? add_symbol(ctx, seg->usings[u].name) : NULL;
        if (lsym && !lsym->defined) {
            lsym->external = true;
            lsym->expr_only = false;
        }
    }
}

static void link_register_expr_names(link_context_t *ctx, const liblink_omf_file_t *omf,
                                     const liblink_segment_t *seg) {
    for (size_t r = 0; r < seg->expr_ref_count; r++) {
        char name[256];
        size_t pos = 0;
        while (link_expr_next_name(seg, &seg->expr_refs[r], &pos, name)) {
            link_symbol_t *lsym = !link_omf_defines(omf, name) ? add_symbol(ctx, name) : NULL;
            if (lsym && !lsym->defined && !lsym->external) {
                lsym->external = true;
                lsym->expr_only = true;
            }
        }
    }
}

/* Ledger LNK-60.  Stamp the names SEG references, in record order (patch
 * offset; simple and expression references merged), each once. */
/* EXT-07: name holds a whole OMF label (<= 255) -- a cut name resolved
 * through find_ref() could bind a different symbol. */
typedef struct { uint32_t offset; uint32_t order; char name[256]; } link_mpw_ref_t;

static int link_mpw_ref_cmp(const void *a, const void *b) {
    const link_mpw_ref_t *x = (const link_mpw_ref_t *)a, *y = (const link_mpw_ref_t *)b;
    if (x->offset != y->offset) return x->offset < y->offset ? -1 : 1;
    return x->order < y->order ? -1 : (x->order > y->order);
}

static void link_mpw_stamp_segment(link_context_t *ctx, const liblink_omf_file_t *omf,
                                   const liblink_segment_t *seg) {
    size_t cap = seg->extern_ref_count + 4 * seg->expr_ref_count, n = 0;
    if (!cap) return;
    link_mpw_ref_t *refs = (link_mpw_ref_t *)calloc(cap, sizeof(*refs));
    if (!refs) return;
    for (size_t j = 0; j < seg->extern_ref_count && n < cap; j++) {
        const char *rname = seg->extern_refs[j].name;
        if (!rname || !rname[0]) continue;
        refs[n].offset = seg->extern_refs[j].offset;
        refs[n].order = (uint32_t)n;
        snprintf(refs[n].name, sizeof(refs[n].name), "%s", rname);
        n++;
    }
    for (size_t r = 0; r < seg->expr_ref_count; r++) {
        char name[256];
        size_t pos = 0;
        while (link_expr_next_name(seg, &seg->expr_refs[r], &pos, name)) {
            if (link_omf_defines(omf, name)) continue;
            if (n == cap) {
                link_mpw_ref_t *grown = (link_mpw_ref_t *)realloc(refs, 2 * cap * sizeof(*refs));
                if (!grown) break;
                refs = grown;
                cap *= 2;
            }
            refs[n].offset = seg->expr_refs[r].patch_offset;
            refs[n].order = (uint32_t)n;
            snprintf(refs[n].name, sizeof(refs[n].name), "%s", name);
            n++;
        }
    }
    qsort(refs, n, sizeof(*refs), link_mpw_ref_cmp);
    ctx->mpw_seg_base = ctx->mpw_touch_seq;
    for (size_t k = 0; k < n; k++) {
        link_symbol_t *lsym = find_ref(ctx, refs[k].name, omf);
        if (lsym && !lsym->defined && lsym->external)
            link_mpw_touch(ctx, lsym);
    }
    free(refs);
}

/*===========================================================================
 * Input File Loading
 *===========================================================================*/

/*
 * Fast file existence check (Iteration 50)
 * Uses stat/access instead of fopen/fclose for 10-15x speedup
 */
#ifdef _WIN32
#include <io.h>
#define file_exists(path) (_access(path, 0) == 0)
#else
#include <unistd.h>
#define file_exists(path) (access(path, R_OK) == 0)
#endif

/**
 * @brief Try to find a file in library search paths
 * @param ctx Link context
 * @param filename Filename to search for
 * @param result Buffer to receive full path (at least 1024 bytes)
 * @return Pointer to result on success, NULL if not found
 */
static const char* search_library_paths(link_context_t *ctx, const char *filename, char *result) {
    /* First try the path as-is (Iteration 50: use stat instead of fopen) */
    if (file_exists(filename)) {
        return filename;  /* Direct path works */
    }

    /* Try each library path */
    for (int i = 0; i < ctx->options.library_path_count; i++) {
        const char *libpath = ctx->options.library_paths[i];
        if (!libpath) continue;

        /* Build full path: libpath/filename */
        size_t len = strlen(libpath);
        if (len == 0) continue;

        /* Check if we need a separator */
        char sep = '/';
#ifdef _WIN32
        sep = '\\';
#endif
        bool need_sep = (libpath[len-1] != '/' && libpath[len-1] != '\\');

        if (need_sep) {
            snprintf(result, 1024, "%s%c%s", libpath, sep, filename);
        } else {
            snprintf(result, 1024, "%s%s", libpath, filename);
        }

        /* Iteration 50: use stat instead of fopen for existence check */
        if (file_exists(result)) {
            if (ctx->options.verbose) {
                printf("  Found '%s' in library path: %s\n", filename, libpath);
            }
            return result;
        }
    }

    return NULL;  /* Not found in any library path */
}

/* Ledger LNK-04: forward declaration -- load_input_files() calls this above its
 * definition, which sits next to the other archive-path helpers. */
static void renumber_and_remap_intersegs(link_context_t *ctx,
                                         liblink_omf_file_t *omf,
                                         uint16_t *old_seg_nums);
/* GSOS61-43: defined below, called from both ingest paths. */
static void link_note_body_name(link_context_t *ctx, const liblink_segment_t *seg);

static int load_input_files(link_context_t *ctx) {
    char resolved_path[1024];

    /* Use the ORCA-Link-compatible descriptor list (-lseg / obj(SYMS)) when present; otherwise
     * fall back to the flat input_files[] list (single ~LINKED segment, all segments). */
    int use_descs = (ctx->options.input_desc_count > 0);
    int n_inputs = use_descs ? ctx->options.input_desc_count : ctx->options.input_file_count;

    /* Read+number each input file ONCE.  ORCA-Link-compatible `obj(SEGA)` / `obj(SEGB)` selectors from
     * the same file (the kernel reads scm.obj ~18 times across -lseg groups) must share
     * ONE global segment numbering — otherwise an INTERSEG ref gets renumbered in a later
     * re-read while its target was added from an earlier read, producing "unknown segment N"
     * and dropping the relocation.  Cache by path; descriptors then only SELECT segments. */
    const char *omf_cache_path[512];
    liblink_omf_file_t *omf_cache_file[512];
    uint8_t *omf_cache_added[512];
    int omf_cache_count = 0;

    for (int i = 0; i < n_inputs; i++) {
        const link_input_desc_t *desc = use_descs ? &ctx->options.input_descs[i] : NULL;
        const char *path = use_descs ? desc->path : ctx->options.input_files[i];
        int          desc_lseg       = use_descs ? desc->load_seg_index : 0;
        const char **desc_selectors  = use_descs ? desc->selectors      : NULL;
        int          desc_sel_count   = use_descs ? desc->selector_count : 0;
        const char *actual_path = path;
        char debug_override[1024];

        /* Cache lookup: reuse an already-read+numbered OMF for the same path. */
        liblink_omf_file_t *omf = NULL;
        uint8_t *seg_added = NULL;
        bool fresh_read = false;
        for (int c = 0; c < omf_cache_count; c++) {
            if (strcmp(omf_cache_path[c], path) == 0) {
                omf = omf_cache_file[c]; seg_added = omf_cache_added[c]; break;
            }
        }
        if (!omf) {
            fresh_read = true;
            /* Try direct read first */
            omf = liblink_omf_file_read(path);
            /* If direct read fails, try library paths */
            if (!omf && ctx->options.library_path_count > 0) {
                actual_path = search_library_paths(ctx, path, resolved_path);
                if (actual_path && actual_path != path) {
                    omf = liblink_omf_file_read(actual_path);
                }
            }
        }

        if (!omf) {
            fprintf(stderr, "Error: Cannot read input file: %s\n", path);
            if (ctx->options.library_path_count > 0) {
                fprintf(stderr, "  (also searched %d library path(s))\n",
                        ctx->options.library_path_count);
            }
            ctx->error_count++;
            continue;
        }

        /* Ledger LNK-05: a damaged object came back as a NON-NULL file with a
         * short segment list, and nothing looked at `has_error` -- grepping for
         * it across apps/linkiigs found exactly one hit, inside
         * `link_get_error()`, which `main.c` never calls. So a truncated input
         * linked to an empty program with rc=0 and no message: `head -c 100`
         * of a 147-byte object produced a 63-byte output holding only the empty
         * `~MAIN` segment. A 128-byte all-zero file and crafted
         * BYTECNT=$FFFFFFF0 / DISPNAME=$FFFF inputs did the same.
         *
         * Refuse the input instead. Linking part of an object is never what the
         * caller asked for, and the missing part is invisible in the output. */
        if (omf->has_error) {
            fprintf(stderr, "linkiigs: error: %s: %s\n", path,
                    omf->error[0] ? omf->error : "damaged object file");
            ctx->error_count++;
            if (fresh_read) liblink_omf_file_free(omf);   /* not cached yet (LSan) */
            continue;
        }

        /* Ledger LNK-libsel.  A LIBRARY named with segment selectors -- MPW
         * LinkIIgs's `-lib CLib -lseg $1000:CDev FolderPriv.obj
         * CLib(@main,@~globals,@~arrays)` -- is searched as a library: the
         * members the link needs, pulled by the -l search into the load
         * segment.  Taken for an object, it placed no member (each is named
         * after its routine, not main) but harvested every member's exports,
         * so the -l search never pulled SaveDB and the load file's JSL SaveDB
         * was an INTERSEG to a segment that is not there. */
        if (desc_sel_count > 0) {
            bool is_library = false;
            for (size_t si = 0; si < omf->segment_count; si++)
                if ((omf->segments[si]->kind & 0x1F) == 0x08) { is_library = true; break; }
            if (is_library) {
                const char *base = strrchr(path, '/');
                const char *base2 = strrchr(path, '\\');
                if (!base || (base2 && base2 > base)) base = base2;
                base = base ? base + 1 : path;
                bool searched = false;
                for (int l = 0; l < ctx->options.library_count; l++) {
                    const char *ln = ctx->options.libraries[l];
                    const char *lb = strrchr(ln, '/');
                    const char *lb2 = strrchr(ln, '\\');
                    if (!lb || (lb2 && lb2 > lb)) lb = lb2;
                    lb = lb ? lb + 1 : ln;
                    if (liblink_strcasecmp(lb, base) == 0) { searched = true; break; }
                }
                if (!searched)
                    fprintf(stderr, "Warning: %s: a library named with segment selectors "
                            "is searched only through -l; no -l names it\n", path);
                if (ctx->options.verbose)
                    printf("  %s: library with selectors, searched by -l\n", path);
                if (fresh_read) liblink_omf_file_free(omf);
                continue;
            }
        }

        /* Ledger LNK-08: liblink drops a relocation whose patch site lies
         * outside the segment data.  Dropping is the right READ behaviour --
         * the alternative is trusting an offset that would make the GS/OS
         * loader write past the segment -- but linking from a TRUNCATED
         * relocation set is not.  The old code kept going AND
         * generate_output() re-emitted the bogus record, so a cRELOC offset
         * patched to $FFFF in a 25-byte segment linked with rc=0, no
         * diagnostic, and shipped `cRELOC size=4 shift=0 off=$FFFF`. */
        {
            size_t dropped = 0;
            for (size_t si = 0; si < omf->segment_count; si++)
                dropped += omf->segments[si]->dropped_relocs;
            const char *be0 = getenv("ROSETTA_LINK_BEST_EFFORT");
            bool be_on = be0 && be0[0] && strcmp(be0, "0") != 0;
            if (dropped > 0 && !be_on) {
                fprintf(stderr,
                        "linkiigs: error: %s: %zu relocation record(s) name a patch "
                        "site outside their segment -- refusing to link a truncated "
                        "relocation set. Set ROSETTA_LINK_BEST_EFFORT=1 to link anyway.\n",
                        path, dropped);
                ctx->error_count++;
                if (fresh_read) liblink_omf_file_free(omf);   /* not cached yet (LSan) */
                continue;
            }
        }

        /* Ledger LNK-10: a record-parse failure makes liblink discard every
         * relocation, interseg and symbol it had parsed and re-read the record
         * stream as raw data.  Linking that produces an object that looks fine
         * and has no relocations -- corrupting one CONST length byte gave rc=0
         * and a 253-byte output.  ROSETTA_LINK_BEST_EFFORT=1 restores the old
         * behaviour for anyone who deliberately wants the salvage. */
        {
            size_t degraded = 0;
            for (size_t si = 0; si < omf->segment_count; si++)
                degraded += omf->segments[si]->parse_degraded ? 1 : 0;
            const char *be = getenv("ROSETTA_LINK_BEST_EFFORT");
            bool best_effort = be && be[0] && strcmp(be, "0") != 0;
            if (degraded > 0 && !best_effort) {
                fprintf(stderr,
                        "linkiigs: error: %s: %zu segment(s) failed to parse and were "
                        "read as raw data -- their relocations and symbols are gone. "
                        "Set ROSETTA_LINK_BEST_EFFORT=1 to link anyway.\n",
                        path, degraded);
                ctx->error_count++;
                if (fresh_read) liblink_omf_file_free(omf);   /* not cached yet (LSan) */
                continue;
            }
        }

        /* Register + renumber ONLY on a fresh read; cache hits reuse the one numbering. */
        uint16_t *old_seg_nums = NULL;   /* set on fresh read; used by the debug sidecar below */
        if (fresh_read) {
            ctx->input_omfs[ctx->input_count++] = omf;

            /* Build per-file segment renumbering map (old seg_num -> new global seg_num),
             * ONCE per file.  Build the COMPLETE remap table, THEN fix up INTERSEG refs
             * (a forward ref to a not-yet-numbered segment needs the whole table first). */
            if (omf->segment_count > 0) {
                old_seg_nums = (uint16_t *)calloc(omf->segment_count, sizeof(uint16_t));
                if (!old_seg_nums) {
                    for (int c = 0; c < omf_cache_count; c++) free(omf_cache_added[c]);
                    return -1;
                }
            }
            /* Ledger LNK-04: this used to be an inline two-pass remap here, and
             * only here -- the archive path had no equivalent. Same helper now. */
            renumber_and_remap_intersegs(ctx, omf, old_seg_nums);
            /* Register in the read-once cache so other -lseg selectors reuse this numbering. */
            if (omf_cache_count < 512) {
                omf_cache_path[omf_cache_count]  = path;
                omf_cache_file[omf_cache_count]  = omf;
                seg_added = (uint8_t *)calloc(omf->segment_count ? omf->segment_count : 1, 1);
                omf_cache_added[omf_cache_count] = seg_added;
                omf_cache_count++;
            }
        }

        /* Add segments from this file.  LNK-63: a positional -org belongs to
         * the first segment this input places. */
        bool pos_org_pending = use_descs && desc->org_set;
        for (size_t s = 0; s < omf->segment_count; s++) {
            /* ORCA-Link-compatible obj(SYM,...): include ONLY segments whose name is in the
             * selector list (case-insensitive). Dropped segments are not added and
             * their symbols are not harvested — references to them resolve by name
             * against another object (the closed install-unit assumption) or warn. */
            if (desc_sel_count > 0) {
                int sel = 0;
                for (int k = 0; k < desc_sel_count; k++) {
                    /* Ledger LNK-57: `obj(@name)` names the segment `name`, as
                     * `obj(name)` does.  make.os builds every SCM and GQuit load
                     * segment so (scm.obj(@start_seg0), gquit.obj(@seg_e1)); with
                     * the `@` kept, neither object placed a segment. */
                    const char *want = desc_selectors[k];
                    if (want[0] == '@') want++;
                    if (liblink_strcasecmp(omf->segments[s]->seg_name, want) == 0) {
                        sel = 1; break;
                    }
                }
                if (!sel) {
                    /* Not selected for PLACEMENT, but harvest its EXPORTED globals so
                     * cross-segment references still resolve. scm.obj keeps its record-field
                     * equates (id/s_flags/entry_size) + fst_entry_size in the ~MAIN segment,
                     * which make.os never places (no selector names it) — yet placed segments
                     * reference them. ORCA-Link harvests every input obj's globals
                     * regardless of placement; match that. Exports only; no content placed.
                     * (Only reached for selector links, so non-selector golden corpus is unaffected.) */
                    liblink_segment_t *dseg = omf->segments[s];
                    link_note_dropped(ctx, dseg, omf);
                    for (size_t j = 0; j < dseg->symbol_count; j++) {
                        liblink_omf_symbol_t *osym = &dseg->symbols[j];
                        if (!osym->exported) continue;
                        link_symbol_t *lsym = add_symbol_scoped(ctx, osym->name,
                                                                osym->is_private ? omf : NULL);
                        /* Ledger LNK-44: never over any definition.  The placed path
                         * leaves `external` set on a name imported before it was
                         * defined, so the old test `!(defined && !external)` let a
                         * later harvest replace a placed definition: Patch2's InitSeg
                         * imports SetPort, qd.asm.obj places it, and env.asm.obj's
                         * unselected SetPort then took it over. */
                        if (lsym && !lsym->defined) {
                            lsym->harvested = true;
                            lsym->defined  = true;
                            lsym->exported = true;
                            lsym->value    = osym->value;
                            lsym->is_absolute = osym->is_absolute;
                            lsym->segment  = dseg->seg_num;
                            lsym->external = false;
                        }
                    }
                    continue;
                }
            }
            /* Guard against adding the same file+segment twice (two -lseg groups naming it). */
            if (seg_added && seg_added[s]) continue;
            if (seg_added) seg_added[s] = 1;
            if (ctx->segment_count >= ctx->segment_capacity) {
                size_t new_cap = ctx->segment_capacity * 2;
                link_input_segment_t *new_segs = (link_input_segment_t*)liblink_realloc_safe(ctx->segments,
                                                new_cap * sizeof(link_input_segment_t));
                if (!new_segs) {
                    free(old_seg_nums);
                    for (int c = 0; c < omf_cache_count; c++) free(omf_cache_added[c]);
                    return -1;
                }
                ctx->segments = new_segs;
                ctx->segment_capacity = new_cap;
            }

            link_input_segment_t *iseg = &ctx->segments[ctx->segment_count++];
            iseg->source_file = omf;
            iseg->source_seg = omf->segments[s];
            iseg->assigned_addr = 0;
            iseg->placed = false;
            iseg->load_seg_index = desc_lseg;
            iseg->out_offset = 0;
            iseg->pos_org = pos_org_pending ? desc->org : 0;
            iseg->pos_org_set = pos_org_pending;
            pos_org_pending = false;
            iseg->orig_index = (uint32_t)(ctx->segment_count - 1);  /* #7: -lseg member order */
            link_note_body_name(ctx, iseg->source_seg);

            /* Collect symbols from this segment (seg_num already renumbered) */
            liblink_segment_t *seg = iseg->source_seg;
            for (size_t j = 0; j < seg->symbol_count; j++) {
                liblink_omf_symbol_t *osym = &seg->symbols[j];
                /* LOCAL records define segment-local names; they do not
                 * declare imports. Only exports and explicit imports belong
                 * in the global table. Actual EXPR imports are collected below. */
                if (!osym->exported && !osym->imported) continue;
                link_symbol_t *lsym = osym->exported   /* LNK-55 */
                                                        ? link_symbol_for_def(ctx, osym->name, osym->is_private ? omf : NULL)
                                                        : add_symbol_scoped(ctx, osym->name, NULL);
                if (lsym) {
                    if (osym->exported) {
                        /* Ledger LNK-44.  A name harvested from an UNSELECTED
                         * obj(SEG) segment is a fallback, not a definition the
                         * selectors chose: Patch2 links tl.asm.obj(TLMEMROUTINES,...)
                         * then Locator.pch.obj(TLVERSION), and tl.asm's unselected
                         * TLVersion, harvested first, refused the selected one
                         * ("defined twice") or, allowed, bound references to a
                         * segment never placed.  A placed definition replaces it. */
                        if (lsym->defined && !lsym->external && lsym->harvested) {
                            lsym->harvested = false;
                            lsym->defined = true;
                            lsym->exported = true;
                            lsym->value = osym->value;
                            lsym->is_absolute = osym->is_absolute;
                            lsym->segment = seg->seg_num;
                        } else if (lsym->defined && !lsym->external) {
                            /* Ledger LNK-07: not first-wins-and-be-quiet. */
                            link_report_duplicate(ctx, osym->name,
                                                  lsym->value, osym->value,
                                                  lsym->segment, seg->seg_num);
                        } else {
                            lsym->defined = true;
                            lsym->exported = true;
                            lsym->value = osym->value;
                            lsym->is_absolute = osym->is_absolute;
                            lsym->segment = seg->seg_num;  /* Uses renumbered seg_num */
                        }
                    } else if (!lsym->defined) {
                        lsym->external = true;
                        lsym->expr_only = false;
                    }
                }
            }

            /* Ledger LNK-03. The loop above walks `seg->symbols[]` -- OMF GLOBAL
             * $E6 / ENTRY $F4 / LOCAL $EF records. IMPORTS do not arrive there.
             * They arrive in `seg->extern_refs[]`, which is the ONLY form
             * asmiigs emits for EXTERN, and nothing added them to ctx->symbols.
             *
             * `resolve_libraries()` then scanned ctx->symbols for
             * `external && !defined`, found nothing, and pulled no archive
             * member: the library was located, opened, and never queried. A
             * spec-shaped `my.lib` whose LIBDICT names `libfn` linked as
             * `Opened library: my` followed by
             * `error: unresolved external symbol 'libfn'`.
             *
             * Registering the imports here is what makes `resolve_libraries()`,
             * the GC roots and the pre-relocation undefined check all live --
             * they were each correct, and each looking at an empty set. */
            for (size_t j = 0; j < seg->extern_ref_count; j++) {
                const char *rname = seg->extern_refs[j].name;
                if (!rname || !rname[0]) continue;
                link_symbol_t *lsym = add_symbol(ctx, rname);
                if (lsym && !lsym->defined) {
                    lsym->external = true;
                    lsym->expr_only = false;
                }
            }
            link_register_usings(ctx, seg);   /* LNK-72 */
            link_register_expr_names(ctx, omf, seg);   /* LNK-50 */
            link_mpw_stamp_segment(ctx, omf, seg);     /* LNK-60 */
        }

        if (fresh_read) {
            debug_override[0] = '\0';
            (void)link_debug_find_override(&ctx->options, path, actual_path, NULL,
                                           debug_override, sizeof(debug_override));
            if (link_debug_load_sidecar(ctx, actual_path,
                                        debug_override[0] ? debug_override : NULL,
                                        omf, old_seg_nums) < 0) {
                fprintf(stderr, "Warning: Cannot load debug info sidecar for %s\n", actual_path);
            }
            free(old_seg_nums);
        }

        if (ctx->options.verbose) {
            if (actual_path != path) {
                printf("Loaded: %s -> %s (%zu segments)\n", path, actual_path, omf->segment_count);
            } else {
                printf("Loaded: %s (%zu segments)\n", path, omf->segment_count);
            }
        }
    }

    /* CI sanitizers (LeakSanitizer): the per-file "segments already added"
     * arrays of the read-once cache are local to this function. */
    for (int c = 0; c < omf_cache_count; c++) free(omf_cache_added[c]);
    return ctx->error_count > 0 ? -1 : 0;
}

/*===========================================================================
 * Library Resolution (Sprint 3.1)
 *
 * Searches specified libraries for undefined symbols and extracts
 * the segments that define them.
 *===========================================================================*/

/**
 * @brief Add a segment from an OMF file to the linker context
 */
/* Ledger LNK-04.  Assign global segment numbers to every segment of one input
 * file, then rewrite that file's INTERSEG targets through the completed table.
 *
 * It has to be TWO passes over the whole file: a reference from segment 1 to
 * segment 3 cannot be rewritten until 3 has its new number. `load_input_files()`
 * did exactly this inline; `add_segment_from_omf()` -- the ONLY path archive
 * members take -- renumbered each segment and omitted the remap entirely, so a
 * pulled member's INTERSEG targets kept the archive's local numbering and, after
 * global renumbering, aliased an unrelated segment.
 *
 * Factored out so the two paths cannot drift again. `old_seg_nums`, when given,
 * receives the pre-renumber numbers for the debug sidecar.
 */
static void renumber_and_remap_intersegs(link_context_t *ctx,
                                         liblink_omf_file_t *omf,
                                         uint16_t *old_seg_nums) {
    /* Ledger Appendix B LNK-11: OMF segment numbers are 16-bit.  A 256-entry
     * map left INTERSEG targets numbered 256+ stale after renumbering: the link
     * failed on a valid object, or, with 256+ segments, silently named another
     * segment.  Segment t of this file becomes base + t, so each target is
     * remapped against the still-old numbers first (searching from the last
     * segment, so a duplicated number resolves as the old map did), then the
     * segments are renumbered.  No map, no cap, no allocation. */
    const uint16_t base = ctx->next_global_seg_num;
    for (size_t s = 0; s < omf->segment_count; s++) {
        liblink_segment_t *seg = omf->segments[s];
        for (size_t r = 0; r < seg->interseg_count; r++) {
            uint16_t old_target = seg->intersegs[r].seg_num;
            for (size_t t = omf->segment_count; t-- > 0; ) {
                if (omf->segments[t]->seg_num == old_target) {
                    seg->intersegs[r].seg_num = (uint16_t)(base + t);
                    break;
                }
            }
        }
    }
    for (size_t s = 0; s < omf->segment_count; s++) {
        liblink_segment_t *seg = omf->segments[s];
        if (old_seg_nums) old_seg_nums[s] = seg->seg_num;
        seg->seg_num = ctx->next_global_seg_num++;
    }
}

/* GSOS61-43.  With no -lseg and no --segname, the output segment takes the
 * name of the first input segment that contains data.  The assembler's
 * empty leading ~MAIN is not that segment.  ~LINKED remains the fallback
 * when every placed segment is empty.
 * Ledger LNK-30.  That name is the segment's LOADNAME -- the load segment it
 * goes into -- as MPW LinkIIGS names it: Apple's Applesoft.obj (ROMASOFT
 * PROC, LOADNAME `main`) links to Applesoft.rel's load segment `main`.  A
 * segment with a blank LOADNAME (ORCA objects) gives its own name. */
static void link_note_body_name(link_context_t *ctx, const liblink_segment_t *seg) {
    if (!ctx || !seg || ctx->body_named || ctx->options.output_segname_set) return;
    if (ctx->options.load_seg_count > 0) return;
    if (seg->data_len == 0 || !seg->seg_name[0]) return;
    /* LNK-70: APW 1.0 names the load segment by LOADNAME alone -- blank when
     * the objects' LOADNAME is blank (Apple's BusyBox: SEGNAME ten spaces). */
    if (ctx->options.omf1)
        ctx->options.output_segname = seg->load_name;
    else
        ctx->options.output_segname = seg->load_name[0] ? seg->load_name : seg->seg_name;
    ctx->body_named = true;
}

static bool add_segment_from_omf(link_context_t *ctx, liblink_omf_file_t *omf, liblink_segment_t *seg) {
    if (ctx->segment_count >= ctx->segment_capacity) {
        size_t new_cap = ctx->segment_capacity * 2;
        link_input_segment_t *new_segs = (link_input_segment_t*)liblink_realloc_safe(ctx->segments,
                                        new_cap * sizeof(link_input_segment_t));
        if (!new_segs) return false;
        ctx->segments = new_segs;
        ctx->segment_capacity = new_cap;
    }

    /* Ledger LNK-04: numbering is done for the WHOLE file by
     * renumber_and_remap_intersegs() before this is called, so that INTERSEG
     * targets can be rewritten through a complete table. Renumbering here as
     * well would double-advance the counter and undo that mapping. */

    link_input_segment_t *iseg = &ctx->segments[ctx->segment_count++];
    iseg->source_file = omf;
    iseg->source_seg = seg;
    iseg->load_seg_index = 0;
    iseg->out_offset = 0;
    iseg->pos_org = 0;
    iseg->pos_org_set = false;
    iseg->assigned_addr = 0;
    iseg->orig_index = (uint32_t)(ctx->segment_count - 1);  /* #7: insertion order */
    iseg->placed = false;
    link_note_body_name(ctx, seg);

    /* Collect symbols from this segment */
    for (size_t j = 0; j < seg->symbol_count; j++) {
        liblink_omf_symbol_t *osym = &seg->symbols[j];
        /* Match the direct-object path: an unreferenced LOCAL in a pulled
         * archive member must not become an unresolved external symbol. */
        if (!osym->exported && !osym->imported) continue;
        link_symbol_t *lsym = osym->exported   /* LNK-55 */
                                                ? link_symbol_for_def(ctx, osym->name, osym->is_private ? omf : NULL)
                                                : add_symbol_scoped(ctx, osym->name, NULL);
        if (lsym) {
            if (osym->exported) {
                if (lsym->defined && !lsym->external) {
                    /* Ledger LNK-07: not first-wins-and-be-quiet. */
                    link_report_duplicate(ctx, osym->name,
                                          lsym->value, osym->value,
                                          lsym->segment, seg->seg_num);
                } else {
                    lsym->defined = true;
                    lsym->exported = true;
                    lsym->value = osym->value;
                    lsym->is_absolute = osym->is_absolute;
                    lsym->segment = seg->seg_num;
                    lsym->external = false;  /* No longer external */
                }
            } else if (!lsym->defined) {
                lsym->external = true;
                lsym->expr_only = false;
            }
        }
    }

    /* Ledger LNK-03, on the archive path too: a pulled member's own imports must
     * enter the symbol table, or a member that depends on another member never
     * triggers the transitive resolution loop in resolve_libraries(). */
    for (size_t j = 0; j < seg->extern_ref_count; j++) {
        const char *rname = seg->extern_refs[j].name;
        if (!rname || !rname[0]) continue;
        link_symbol_t *lsym = add_symbol(ctx, rname);
        if (lsym && !lsym->defined) {
            lsym->external = true;
            lsym->expr_only = false;
        }
    }
    link_register_usings(ctx, seg);            /* LNK-72 */
    link_register_expr_names(ctx, omf, seg);   /* LNK-50 */
    link_mpw_stamp_segment(ctx, omf, seg);     /* LNK-60 */

    return true;
}

/**
 * @brief Resolve undefined symbols from libraries
 *
 * Iterates through undefined symbols and searches specified libraries
 * for definitions. Extracts and links segments containing those definitions.
 */
/* LNK-26.  Imports are registered as public names while the files load, before
 * every private definition is known.  A public name that is undefined, and that
 * every reference reaches as a private label of the referencing file, is not an
 * external: clear it, so libraries are not searched for it and it is not
 * reported undefined.  Run after loading and again after library resolution. */
static void settle_private_refs(link_context_t *ctx) {
    bool any_private = false;
    for (size_t i = 0; i < ctx->symbol_count && !any_private; i++)
        any_private = ctx->symbols[i].scope != NULL;
    if (!any_private) return;
    bool *needed = (bool *)calloc(ctx->symbol_count ? ctx->symbol_count : 1, sizeof(bool));
    if (!needed) return;
    for (size_t i = 0; i < ctx->segment_count; i++) {
        const link_input_segment_t *iseg = &ctx->segments[i];
        const liblink_segment_t *seg = iseg->source_seg;
        for (size_t j = 0; j < seg->extern_ref_count + seg->symbol_count; j++) {
            const char *n;
            if (j < seg->extern_ref_count) {
                n = seg->extern_refs[j].name;
            } else {
                const liblink_omf_symbol_t *o = &seg->symbols[j - seg->extern_ref_count];
                if (o->exported || !o->imported) continue;
                n = o->name;
            }
            if (!n || !n[0]) continue;
            link_symbol_t *own = find_symbol_scoped(ctx, n, iseg->source_file);
            if (own && own->defined) continue;
            link_symbol_t *pub = find_symbol(ctx, n);
            if (pub) needed[pub - ctx->symbols] = true;
        }
    }
    for (size_t i = 0; i < ctx->symbol_count; i++) {
        link_symbol_t *sym = &ctx->symbols[i];
        if (!sym->scope && sym->external && !sym->defined && !needed[i])
            sym->external = false;
    }
    free(needed);
}

/* Ledger LNK-40.  With a canonical (Apple / ORCA) LIBDICT a library symbol
 * pulls ONE segment, as MPW LinkIIGS does.  An INTERSEG in that segment whose
 * target is not in the extracted file names another segment of the library
 * by its library number (asmiigs writes a reference to another module of the
 * same source as a cINTERSEG by number; MakeLibIIGS renumbers members from 2).
 * Left alone, the target was stale: the link either failed ("unknown segment")
 * or, when the number happened to match a global segment, silently addressed
 * the wrong bytes.  Each such target is pulled from the same library (once;
 * the map records library number -> global number) and the record rewritten. */
typedef struct {
    uint16_t *lib;
    uint16_t *glob;
    size_t count, cap;
} link_libseg_map_t;

static int libseg_map_find(const link_libseg_map_t *m, uint16_t lib) {
    for (size_t i = 0; i < m->count; i++)
        if (m->lib[i] == lib) return (int)m->glob[i];
    return -1;
}

static bool libseg_map_add(link_libseg_map_t *m, uint16_t lib, uint16_t glob) {
    if (m->count == m->cap) {
        size_t cap = m->cap ? m->cap * 2 : 16;
        uint16_t *a = (uint16_t *)realloc(m->lib, cap * sizeof(uint16_t));
        if (!a) return false;
        m->lib = a;
        uint16_t *b = (uint16_t *)realloc(m->glob, cap * sizeof(uint16_t));
        if (!b) return false;
        m->glob = b;
        m->cap = cap;
    }
    m->lib[m->count] = lib;
    m->glob[m->count] = glob;
    m->count++;
    return true;
}

typedef struct {
    liblink_interseg_t *rec;
    uint16_t target;
} link_libseg_pending_t;

/* Ledger LNK-41.  Under MPW library order an outside INTERSEG target is not
 * pulled at once: it waits, under the target segment's name, for the hash
 * scan to reach its bucket, as the label reference an MPW object carries
 * would. */
typedef struct {
    liblink_interseg_t *rec;    /* NULL: an expression name (LNK-51) */
    uint16_t target;
    int lib;
    bool done;
    char name[LIBLINK_ARCHIVE_MAX_NAME];
    const liblink_omf_file_t *scope;   /* LNK-51: alias a private name here */
    uint32_t touch;                    /* LNK-60: reference stamp */
} link_deferred_t;

typedef struct {
    link_deferred_t *items;
    size_t count, cap;
} link_deferred_list_t;

/* Number, record, add and close one OMF extracted from `archive`.  Returns 0,
 * or -1 after reporting.  `old_seg_nums` (may be NULL) receives the library
 * numbers, as renumber_and_remap_intersegs() gives them. */
static int link_ingest_library_omf(link_context_t *ctx, liblink_archive_t *archive,
                                   const char *libname, link_libseg_map_t *map,
                                   liblink_omf_file_t *omf, uint16_t *old_seg_nums,
                                   int depth, link_deferred_list_t *deferred, int lib,
                                   uint16_t known_file);

/* LNK-51: once library segment `target` is linked, make its private label
 * `name` visible in `scope`, the member whose expression names it. */
static void link_alias_private_glob(link_context_t *ctx, int glob, const char *name,
                                    const liblink_omf_file_t *scope);
static void link_alias_private(link_context_t *ctx, link_libseg_map_t *map, uint16_t target,
                               const char *name, const liblink_omf_file_t *scope) {
    link_alias_private_glob(ctx, libseg_map_find(map, target), name, scope);
}

/* LNK-74: the same, given the linked segment's global number. */
static void link_alias_private_glob(link_context_t *ctx, int glob, const char *name,
                                    const liblink_omf_file_t *scope) {
    if (glob < 0 || !scope) return;
    for (size_t k = 0; k < ctx->symbol_count; k++) {
        link_symbol_t *d = &ctx->symbols[k];
        if (!d->scope || !d->defined || d->segment != (uint16_t)glob ||
            liblink_strcasecmp(d->name, name) != 0)
            continue;
        link_symbol_t src = *d;
        link_symbol_t *alias = add_symbol_scoped(ctx, name, scope);
        if (!alias) return;
        alias->defined = true;
        alias->exported = true;
        alias->external = false;
        alias->value = src.value;
        alias->is_absolute = src.is_absolute;
        alias->segment = src.segment;
        return;
    }
}

/* Pull the library segment that the dictionary of `archive` names for `name`,
 * referenced from member `omf` of dictionary file `file_num`: a public entry,
 * or one private to that same file (ORCA Linker 2.0.3 seg.asm NextLibrarySeg /
 * symbol.asm NeedSegment).  Shared by LNK-51 (expression names) and LNK-74
 * (USING names).  Returns 0, or -1 on an extraction error. */
static int link_pull_member_name(link_context_t *ctx, liblink_archive_t *archive,
                                 const char *libname, link_libseg_map_t *map,
                                 liblink_omf_file_t *omf, uint16_t file_num,
                                 int depth, link_deferred_list_t *deferred, int lib,
                                 const char *name) {
    if (liblink_archive_is_orca_dict(archive)) {
        /* LNK-74.  An ORCA MakeLib library: its segments have SEGNUM 0, so the
         * dictionary entry's file offset names the segment (seg.asm
         * NextLibrarySeg), and a private entry is taken for a reference from a
         * segment of the same source file (symbol.asm NeedSegment). */
        uint16_t efile = 0;
        bool epriv = false, loaded = false;
        liblink_omf_file_t *dep = liblink_archive_extract_orca_entry(archive, name, file_num,
                                                                     &efile, &epriv, &loaded);
        if (!dep && !loaded) {
            if (!liblink_archive_get_error(archive)) return 0;
            fprintf(stderr, "Error: library '%s': cannot extract the segment defining '%s': %s\n",
                    libname, name, liblink_archive_get_error(archive));
            ctx->error_count++;
            return -1;
        }
        if (epriv) {
            link_symbol_t *pub = find_symbol_scoped(ctx, name, NULL);
            if (pub && !pub->defined) pub->external = false;
        }
        int glob = -1;
        if (dep) {
            if (ctx->input_count < ctx->input_omf_capacity)
                ctx->input_omfs[ctx->input_count++] = dep;
            if (link_ingest_library_omf(ctx, archive, libname, map, dep, NULL, depth + 1,
                                        NULL, lib, efile) < 0)
                return -1;
            if (dep->segment_count) glob = dep->segments[0]->seg_num;
        } else if (epriv) {
            for (size_t k = 0; k < ctx->symbol_count && glob < 0; k++) {
                const link_symbol_t *d = &ctx->symbols[k];
                if (d->scope && d->defined && liblink_strcasecmp(d->name, name) == 0)
                    glob = d->segment;
            }
        }
        if (epriv) link_alias_private_glob(ctx, glob, name, omf);
        return 0;
    }
    const liblink_archive_symbol_t *as = NULL;
    for (size_t i = 0; i < archive->symbol_count && !as; i++) {
        const liblink_archive_symbol_t *c = &archive->symbols[i];
        if ((ctx->options.case_sensitive ? strcmp(c->name, name)
                                         : liblink_strcasecmp(c->name, name)) != 0)
            continue;
        if (!c->is_private || (file_num && c->file_num == file_num)) as = c;
    }
    if (!as) return 0;
    if (as->is_private) {
        /* LNK-50 registered the name as a public import; it is not one. */
        link_symbol_t *pub = find_symbol_scoped(ctx, name, NULL);
        if (pub && !pub->defined) pub->external = false;
    }
    if (libseg_map_find(map, as->segment_num) < 0) {
        if (deferred) {
            if (deferred->count == deferred->cap) {
                size_t ncap = deferred->cap ? deferred->cap * 2 : 16;
                link_deferred_t *grown = (link_deferred_t *)realloc(
                    deferred->items, ncap * sizeof(link_deferred_t));
                if (!grown) return -1;
                deferred->items = grown;
                deferred->cap = ncap;
            }
            link_deferred_t *d = &deferred->items[deferred->count++];
            memset(d, 0, sizeof(*d));
            d->target = as->segment_num;
            d->lib = lib;
            d->scope = as->is_private ? omf : NULL;
            snprintf(d->name, sizeof(d->name), "%s", name);
            d->touch = ++ctx->mpw_touch_seq;   /* LNK-60 */
            return 0;
        }
        liblink_omf_file_t *dep = liblink_archive_extract_segment(archive, as->segment_num);
        if (!dep) {
            fprintf(stderr, "Error: library '%s': cannot extract the segment "
                    "defining '%s'\n", libname, name);
            ctx->error_count++;
            return -1;
        }
        if (ctx->input_count < ctx->input_omf_capacity)
            ctx->input_omfs[ctx->input_count++] = dep;
        if (link_ingest_library_omf(ctx, archive, libname, map, dep, NULL,
                                    depth + 1, NULL, lib, 0) < 0)
            return -1;
    }
    if (as->is_private) link_alias_private(ctx, map, as->segment_num, name, omf);
    return 0;
}

/* Ledger LNK-51.  A library member's expression record naming a label of
 * another member.  MPW AsmIIGS writes GString.lib's `brl GStrCompareNoCase1`
 * as a RELEXPR naming GSTRCOMPARENOCASE1, a private GLOBAL (ENTRY) of segment
 * GSTRCOMPARENOCASE, which Apple's GSOString.lib dictionary indexes as private
 * to file 1.  The dictionary entry -- public, or private to this member's own
 * file -- names the segment to pull, as LNK-40's INTERSEG closure does: with
 * the MPW scan (`deferred`) it waits for the name's bucket, as LNK-41's
 * INTERSEG does (Apple's INSTALLER links GSTRCOMPARENOCASE after MIN, not after
 * GSTRCOMPARE); without, now.  A private label is then aliased into this
 * member's scope, where its reference looks it up. */
static int link_pull_expr_names(link_context_t *ctx, liblink_archive_t *archive,
                                const char *libname, link_libseg_map_t *map,
                                liblink_omf_file_t *omf, uint16_t file_num,
                                int depth, link_deferred_list_t *deferred, int lib) {
    if (!archive) return 0;
    for (size_t s = 0; s < omf->segment_count; s++) {
        liblink_segment_t *seg = omf->segments[s];
        for (size_t r = 0; r < seg->expr_ref_count; r++) {
            char name[256];
            size_t pos = 0;
            while (link_expr_next_name(seg, &seg->expr_refs[r], &pos, name)) {
                if (link_omf_defines(omf, name)) continue;
                link_symbol_t *have = find_ref(ctx, name, omf);
                if (have && have->defined) continue;
                if (link_pull_member_name(ctx, archive, libname, map, omf, file_num, depth,
                                          deferred, lib, name) < 0)
                    return -1;
            }
        }
        /* Ledger LNK-74.  A USING names a data area the same way: ORCA Linker
         * pass1 makes it a reference, and NeedSegment pulls the dictionary
         * entry, public or private to this member's file (SysLib's ~IOCOM and
         * ~GSOSIO are private to IO.A, used by ~PUT2, ~PUTS, SYSCHAROUT). */
        for (size_t u = 0; u < seg->using_count; u++) {
            const char *name = seg->usings[u].name;
            if (!name[0] || link_omf_defines(omf, name)) continue;
            link_symbol_t *have = find_ref(ctx, name, omf);
            if (have && have->defined) continue;
            if (link_pull_member_name(ctx, archive, libname, map, omf, file_num, depth,
                                      deferred, lib, name) < 0)
                return -1;
        }
        /* LNK-74: a plain reference naming an entry private to this member's
         * ORCA file (a public one the library scan finds). */
        for (size_t r = 0; file_num && r < seg->extern_ref_count; r++) {
            const char *name = seg->extern_refs[r].name;
            if (!name[0] || link_omf_defines(omf, name) ||
                liblink_archive_find_symbol(archive, name)) continue;
            link_symbol_t *have = find_ref(ctx, name, omf);
            if (have && have->defined) continue;
            bool mine = false;
            for (size_t i = 0; i < archive->symbol_count && !mine; i++)
                mine = archive->symbols[i].is_private &&
                       archive->symbols[i].file_num == file_num &&
                       liblink_strcasecmp(archive->symbols[i].name, name) == 0;
            if (mine && liblink_archive_is_orca_dict(archive) &&
                link_pull_member_name(ctx, archive, libname, map, omf, file_num, depth,
                                      deferred, lib, name) < 0)
                return -1;
        }
    }
    return 0;
}

static int link_ingest_library_omf(link_context_t *ctx, liblink_archive_t *archive,
                                   const char *libname, link_libseg_map_t *map,
                                   liblink_omf_file_t *omf, uint16_t *old_seg_nums,
                                   int depth, link_deferred_list_t *deferred, int lib,
                                   uint16_t known_file) {
    link_libseg_pending_t *pending = NULL;
    size_t npending = 0, cap = 0;
    uint16_t *olds = old_seg_nums;
    int rc = 0;
    if (depth > 256) {
        fprintf(stderr, "Error: library '%s': INTERSEG closure is too deep\n", libname);
        ctx->error_count++;
        return -1;
    }
    /* Targets outside this file, collected before renumbering changes them. */
    for (size_t s = 0; s < omf->segment_count; s++) {
        liblink_segment_t *seg = omf->segments[s];
        for (size_t r = 0; r < seg->interseg_count; r++) {
            liblink_interseg_t *rec = &seg->intersegs[r];
            bool inside = false;
            if (rec->file_num > 1) continue;
            for (size_t t = 0; t < omf->segment_count; t++)
                if (omf->segments[t]->seg_num == rec->seg_num) inside = true;
            if (inside) continue;
            if (npending == cap) {
                cap = cap ? cap * 2 : 8;
                link_libseg_pending_t *grown = (link_libseg_pending_t *)realloc(
                    pending, cap * sizeof(*pending));
                if (!grown) { free(pending); return -1; }
                pending = grown;
            }
            pending[npending].rec = rec;
            pending[npending].target = rec->seg_num;
            npending++;
        }
    }
    if (!olds && omf->segment_count)
        olds = (uint16_t *)calloc(omf->segment_count, sizeof(uint16_t));
    renumber_and_remap_intersegs(ctx, omf, olds);
    for (size_t s = 0; s < omf->segment_count; s++) {
        if (olds && !libseg_map_add(map, olds[s], omf->segments[s]->seg_num)) rc = -1;
        add_segment_from_omf(ctx, omf, omf->segments[s]);
    }
    /* LNK-51: the dictionary file this member came from. */
    /* LNK-74: the caller knows it when the dictionary entry named it (an ORCA
     * library's SEGNUMs are all 0, so the segment number cannot say). */
    uint16_t member_file = known_file;
    for (size_t s = 0; olds && s < omf->segment_count && !member_file; s++)
        for (size_t i = 0; i < archive->symbol_count; i++)
            if (archive->symbols[i].segment_num == olds[s]) {
                member_file = archive->symbols[i].file_num;
                break;
            }
    if (olds != old_seg_nums) free(olds);
    if (known_file)
        for (int i = 0; i < ctx->input_count; i++)
            if (ctx->input_omfs[i] == omf)
                ctx->input_file_key[i] = ((uint32_t)(lib + 1) << 16) | known_file;
    for (size_t i = 0; i < npending && rc == 0; i++) {
        int glob = libseg_map_find(map, pending[i].target);
        if (glob < 0 && deferred) {
            /* LNK-41: wait for the hash scan. */
            if (deferred->count == deferred->cap) {
                size_t ncap = deferred->cap ? deferred->cap * 2 : 16;
                link_deferred_t *grown = (link_deferred_t *)realloc(
                    deferred->items, ncap * sizeof(link_deferred_t));
                if (!grown) { rc = -1; break; }
                deferred->items = grown;
                deferred->cap = ncap;
            }
            link_deferred_t *d = &deferred->items[deferred->count++];
            memset(d, 0, sizeof(*d));
            d->rec = pending[i].rec;
            d->target = pending[i].target;
            d->lib = lib;
            /* LNK-60: an INTERSEG target is entered once, at its first
             * sighting; a later INTERSEG to it does not move it (make.MSDos:
             * Apple takes find_volume, INTERSEG'd by process_path, before
             * mount_volume, first INTERSEG'd by chk_swapped and again later by
             * setup_params).  A label reference moves its name (see the scan). */
            d->touch = 0;
            for (size_t k = 0; k + 1 < deferred->count; k++) {
                const link_deferred_t *e = &deferred->items[k];
                if (!e->done && e->rec && e->lib == lib && e->target == d->target) {
                    d->touch = e->touch;
                    break;
                }
            }
            if (!d->touch) d->touch = ++ctx->mpw_touch_seq;
            for (size_t j = 0; j < archive->segment_count; j++)
                if (!archive->segments[j].is_libdict &&
                    archive->segments[j].segment_num == pending[i].target) {
                    snprintf(d->name, sizeof(d->name), "%s", archive->segments[j].name);
                    break;
                }
            /* The label MPW's object would name is the symbol at the target
             * offset (GSTRCOMPARE's reference is GSTRCOMPARENOCASE1, $0C into
             * GSTRCOMPARENOCASE); the segment name is the fallback. */
            {
                liblink_omf_file_t *peek = liblink_archive_extract_segment(archive,
                                                                           pending[i].target);
                if (peek) {
                    for (size_t t = 0; t < peek->segment_count; t++) {
                        liblink_segment_t *ps = peek->segments[t];
                        for (size_t k = 0; k < ps->symbol_count; k++)
                            if (!ps->symbols[k].is_absolute && !ps->symbols[k].imported &&
                                ps->symbols[k].value == d->rec->seg_offset) {
                                snprintf(d->name, sizeof(d->name), "%s", ps->symbols[k].name);
                                goto named;
                            }
                    }
                named:
                    liblink_omf_file_free(peek);
                }
            }
            continue;
        }
        if (glob < 0) {
            size_t matches = 0;
            for (size_t j = 0; j < archive->segment_count; j++)
                if (archive->segments[j].segment_num == pending[i].target)
                    matches += archive->segments[j].is_libdict ? 2 : 1;
            if (matches != 1) {
                fprintf(stderr, "Error: library '%s': INTERSEG target segment %u is %s\n",
                        libname, (unsigned)pending[i].target,
                        matches ? "ambiguous" : "not in the library");
                ctx->error_count++;
                rc = -1;
                break;
            }
            liblink_omf_file_t *dep = liblink_archive_extract_segment(archive, pending[i].target);
            if (!dep) {
                fprintf(stderr, "Error: library '%s': cannot extract segment %u: %s\n",
                        libname, (unsigned)pending[i].target,
                        liblink_archive_get_error(archive) ? liblink_archive_get_error(archive) : "");
                ctx->error_count++;
                rc = -1;
                break;
            }
            if (ctx->input_count < ctx->input_omf_capacity)
                ctx->input_omfs[ctx->input_count++] = dep;
            if (link_ingest_library_omf(ctx, archive, libname, map, dep, NULL, depth + 1,
                                        NULL, lib, 0) < 0) {
                rc = -1;
                break;
            }
            glob = libseg_map_find(map, pending[i].target);
            if (glob < 0) { rc = -1; break; }
        }
        pending[i].rec->seg_num = (uint16_t)glob;
    }
    free(pending);
    if (rc == 0)
        rc = link_pull_expr_names(ctx, archive, libname, map, omf, member_file, depth,
                                  deferred, lib);
    return rc;
}

/* Pull the library segment that defines `name` from archives[lib].  Returns
 * 1 when something was pulled, 0 when the library does not define it, -1 on
 * an extraction error (reported). */
static int link_pull_library_symbol(link_context_t *ctx, liblink_archive_t **archives,
                                    link_libseg_map_t *segmaps,
                                    link_deferred_list_t *deferred, int lib,
                                    const char *name) {
    if (!archives[lib] || !liblink_archive_has_symbol(archives[lib], name)) return 0;
    liblink_omf_file_t *extracted = liblink_archive_extract_for_symbol(archives[lib], name);
    if (!extracted) {
        if (liblink_archive_get_error(archives[lib])) {
            fprintf(stderr, "Error: Cannot extract '%s' from library '%s': %s\n",
                    name, ctx->options.libraries[lib],
                    liblink_archive_get_error(archives[lib]));
            ctx->error_count++;
            return -1;
        }
        return 0;
    }
    uint16_t *old_seg_nums = NULL;
    char member_key[1024];
    /* LNK-74: an ORCA dictionary's entry names the member's source file. */
    uint16_t orca_file = 0;
    if (liblink_archive_is_orca_dict(archives[lib])) {
        const liblink_archive_symbol_t *ps = liblink_archive_find_symbol(archives[lib], name);
        if (ps) orca_file = ps->file_num;
    }
    char debug_override[1024];

    if (ctx->options.verbose) {
        printf("  Resolved '%s' from library %s\n",
               name, ctx->options.libraries[lib]);
    }

    /* Add extracted OMF to input list */
    if (ctx->input_count < ctx->input_omf_capacity) {
        ctx->input_omfs[ctx->input_count++] = extracted;
    }

    if (extracted->segment_count > 0) {
        old_seg_nums = (uint16_t *)calloc(extracted->segment_count,
                                          sizeof(uint16_t));
    }

    /* Ledger LNK-04: number the WHOLE member and rewrite
     * its INTERSEG targets through the completed table
     * BEFORE adding any of its segments -- the same two-pass
     * shape `load_input_files()` uses for a plain object.
     * Doing it per segment, as this used to, left every
     * cross-segment reference pointing at the archive's local
     * numbering. */
    /* LNK-40: and close it over the library segments its
     * INTERSEGs name. */
    (void)link_ingest_library_omf(ctx, archives[lib],
                                  ctx->options.libraries[lib],
                                  &segmaps[lib], extracted,
                                  old_seg_nums, 0, deferred, lib, orca_file);

    member_key[0] = '\0';
    debug_override[0] = '\0';
    if (extracted->segment_count > 0) {
        link_build_archive_member_key(member_key, sizeof(member_key),
                                      archives[lib]->filename,
                                      extracted->segments[0]->seg_name);
    }
    (void)link_debug_find_override(&ctx->options,
                                   archives[lib]->filename,
                                   archives[lib]->filename,
                                   member_key[0] ? member_key : NULL,
                                   debug_override,
                                   sizeof(debug_override));
    if (link_debug_load_sidecar(ctx, archives[lib]->filename,
                                debug_override[0] ? debug_override : NULL,
                                extracted, old_seg_nums) < 0) {
        fprintf(stderr,
                "Warning: Cannot load debug info sidecar for library input %s\n",
                archives[lib]->filename);
    }
    free(old_seg_nums);

    return 1;
}

/* Ledger LNK-41.  MPW LinkIIGS's undefined-symbol table: 512 buckets,
 * h = h*2 + c over the uppercase name (16-bit), bucket h mod 512.  Measured on
 * Apple's Installer `main` (Disk_1/INSTALLER), whose 16 GSOString segments lie
 * exactly in this order. */
static unsigned link_mpw_bucket(const char *name) {
    unsigned v = 0;
    for (const unsigned char *c = (const unsigned char *)name; *c; ++c)
        v = (v * 2u + (unsigned)toupper(*c)) & 0xFFFFu;
    return v % 512u;
}

/* Resolve a deferred INTERSEG target: from the map, or by pulling it. */
static int link_resolve_deferred(link_context_t *ctx, liblink_archive_t **archives,
                                 link_libseg_map_t *segmaps,
                                 link_deferred_list_t *deferred, size_t index) {
    link_deferred_t *d = &deferred->items[index];
    int lib = d->lib;
    liblink_archive_t *archive = archives[lib];
    d->done = true;
    int glob = libseg_map_find(&segmaps[lib], d->target);
    if (glob < 0) {
        size_t matches = 0;
        for (size_t j = 0; j < archive->segment_count; j++)
            if (archive->segments[j].segment_num == d->target)
                matches += archive->segments[j].is_libdict ? 2 : 1;
        uint16_t target = d->target;
        if (matches != 1) {
            fprintf(stderr, "Error: library '%s': INTERSEG target segment %u is %s\n",
                    ctx->options.libraries[lib], (unsigned)target,
                    matches ? "ambiguous" : "not in the library");
            ctx->error_count++;
            return -1;
        }
        liblink_omf_file_t *dep = liblink_archive_extract_segment(archive, target);
        if (!dep) {
            fprintf(stderr, "Error: library '%s': cannot extract segment %u\n",
                    ctx->options.libraries[lib], (unsigned)target);
            ctx->error_count++;
            return -1;
        }
        if (ctx->input_count < ctx->input_omf_capacity)
            ctx->input_omfs[ctx->input_count++] = dep;
        if (link_ingest_library_omf(ctx, archive, ctx->options.libraries[lib], &segmaps[lib],
                                    dep, NULL, 0, deferred, lib, 0) < 0)
            return -1;
        d = &deferred->items[index];      /* the list may have grown */
        glob = libseg_map_find(&segmaps[lib], target);
        if (glob < 0) return -1;
    }
    if (!d->rec) {      /* LNK-51: an expression name */
        if (d->scope) link_alias_private(ctx, &segmaps[lib], d->target, d->name, d->scope);
        return 1;
    }
    d->rec->seg_num = (uint16_t)glob;
    return 1;
}

static int resolve_libraries(link_context_t *ctx) {
    if (ctx->options.library_count == 0) {
        return 0;  /* No libraries to search */
    }

    /* Build search paths from -L options */
    liblink_search_paths_t *paths = liblink_paths_create();
    if (!paths) {
        fprintf(stderr, "Error: Failed to create library search paths\n");
        return -1;
    }

    for (int i = 0; i < ctx->options.library_path_count; i++) {
        liblink_paths_add(paths, ctx->options.library_paths[i]);
    }

    /* Also add current directory as implicit search path */
    liblink_paths_add(paths, ".");

    if (ctx->options.verbose) {
        printf("\nLibrary resolution:\n");
        printf("  Search paths: %d\n", ctx->options.library_path_count + 1);
        printf("  Libraries: %d\n", ctx->options.library_count);
    }

    /* Track which libraries we've opened */
    liblink_archive_t **archives = calloc(ctx->options.library_count, sizeof(liblink_archive_t*));
    link_libseg_map_t *segmaps = calloc(ctx->options.library_count, sizeof(link_libseg_map_t));
    if (!archives || !segmaps) {
        free(archives);
        free(segmaps);
        liblink_paths_free(paths);
        return -1;
    }

    /* Open all specified libraries */
    for (int i = 0; i < ctx->options.library_count; i++) {
        const char *libname = ctx->options.libraries[i];
        char library_error[512];
        archives[i] = liblink_find_library_with_error(paths, libname,
                                                     library_error, sizeof(library_error));

        if (!archives[i]) {
            if (library_error[0]) {
                fprintf(stderr, "Error: Invalid library '%s': %s\n", libname,
                        library_error);
                ctx->error_count++;
            } else {
                fprintf(stderr, "Warning: Library not found: %s\n", libname);
            }
        } else {
            /* LNK-13: the archive index must compare names the same way
             * the symbol table does, or a name found by one is missed by
             * the other. */
            liblink_archive_set_case_sensitive(archives[i],
                                               ctx->options.case_sensitive);
            if (ctx->options.verbose) {
                printf("  Opened library: %s\n", libname);
            }
        }
    }

    /* Keep resolving until no more changes (handle transitive dependencies) */
    bool changed = true;
    int iterations = 0;
    const int max_iterations = 100;  /* Prevent infinite loops */
    link_deferred_list_t deferred = {0};
    const bool mpw_order = ctx->options.mpw_library_order;

    while (changed && iterations < max_iterations) {
        changed = false;
        iterations++;

        if (mpw_order) {
            /* LNK-41: one pass scans the buckets in ascending order.
             * Ledger LNK-60: MPW LinkIIGS moves a name to the head of its chain
             * whenever a reference looks it up, so within a bucket the most
             * recently referenced name is taken first, and a name referenced
             * while the bucket is scanned waits for the next pass.  A deferred
             * INTERSEG target is the label reference an Apple object would
             * carry, so it shares that order.  (make.MSDos: Apple's MSDOS.FST
             * takes bucket 505 as user_cache, cp_device_flag, num_seq_blks,
             * last referenced by read_write_setup, setup_params and read.)
             * Unstamped entries keep LNK-41's order: deferred targets, then
             * names, the latest inserted first. */
            for (unsigned bucket = 0; bucket < 512; bucket++) {
                const uint32_t scan_start = ctx->mpw_touch_seq;
                const size_t ndef = deferred.count;
                const size_t nsym = ctx->symbol_count;
                for (;;) {
                    /* rank: (touch, deferred-before-name, index), highest first */
                    int kind = -1;
                    size_t pick = 0;
                    uint32_t best = 0;
                    for (size_t i = 0; i < ndef; i++) {
                        const link_deferred_t *d = &deferred.items[i];
                        if (d->done || link_mpw_bucket(d->name) != bucket) continue;
                        /* An expression name (LNK-51, no INTERSEG record) is
                         * a label reference: it carries its name's stamp, which
                         * each referencing segment sets once. */
                        if (d->touch > scan_start) continue;
                        uint32_t key = d->touch;
                        if (!d->rec) {
                            const link_symbol_t *s = find_symbol_scoped(ctx, d->name, NULL);
                            if (s && s->mpw_touch) key = s->mpw_touch;
                        }
                        if (kind < 0 || key > best ||
                            (key == best && (kind == 1 || i > pick))) {
                            kind = 0; pick = i; best = key;
                        }
                    }
                    for (size_t i = 0; i < nsym && i < ctx->symbol_count; i++) {
                        const link_symbol_t *s = &ctx->symbols[i];
                        if (!s->external || s->defined || s->mpw_first > scan_start ||
                            s->mpw_visited == iterations ||
                            link_mpw_bucket(s->name) != bucket) continue;
                        if (kind < 0 || s->mpw_touch > best ||
                            (s->mpw_touch == best && kind == 1 && i > pick)) {
                            kind = 1; pick = i; best = s->mpw_touch;
                        }
                    }
                    if (kind < 0) break;
                    if (kind == 0) {
                        if (link_resolve_deferred(ctx, archives, segmaps, &deferred, pick) > 0)
                            changed = true;
                        continue;
                    }
                    char name[sizeof(ctx->symbols[pick].name)];
                    snprintf(name, sizeof(name), "%s", ctx->symbols[pick].name);
                    ctx->symbols[pick].mpw_visited = iterations;
                    for (int lib = 0; lib < ctx->options.library_count; lib++) {
                        int got = link_pull_library_symbol(ctx, archives, segmaps,
                                                           &deferred, lib, name);
                        if (got > 0) { changed = true; break; }
                    }
                }
            }
            continue;
        }

        /* Find undefined symbols */
        for (size_t i = 0; i < ctx->symbol_count; i++) {
            if (!ctx->symbols[i].external || ctx->symbols[i].defined) {
                continue;  /* Not an undefined external */
            }

            const char *name = ctx->symbols[i].name;
            /* LNK-72: a data-area local, or a data area's name, is defined. */
            if (link_name_is_data_local(ctx, name) || link_name_is_data_area(ctx, name))
                continue;

            /* Search each library for this symbol */
            for (int lib = 0; lib < ctx->options.library_count; lib++) {
                if (link_pull_library_symbol(ctx, archives, segmaps, NULL, lib, name) > 0) {
                    changed = true;
                    break;  /* Found it, move to next undefined symbol */
                }
            }
        }
    }
    free(deferred.items);

    if (iterations >= max_iterations) {
        fprintf(stderr, "Warning: Library resolution exceeded maximum iterations\n");
    }

    /* Close all archives */
    for (int i = 0; i < ctx->options.library_count; i++) {
        if (archives[i]) {
            liblink_archive_close(archives[i]);
        }
        free(segmaps[i].lib);
        free(segmaps[i].glob);
    }
    free(archives);
    free(segmaps);
    liblink_paths_free(paths);

    return ctx->error_count > 0 ? -1 : 0;
}

/*===========================================================================
 * Dead Code Elimination (Sprint 3.2)
 *
 * Removes unreferenced segments to reduce output size.
 * Segments are "roots" if they:
 *   1. Contain exported symbols
 *   2. Are CODE segments (potential entry points)
 *   3. Are referenced by INTERSEG relocations from marked segments
 *===========================================================================*/

/**
 * @brief Find segment index by segment number (for GC)
 */
static int gc_find_segment_idx(link_context_t *ctx, uint16_t seg_num) {
    for (size_t i = 0; i < ctx->segment_count; i++) {
        if (ctx->segments[i].source_seg->seg_num == seg_num) {
            return (int)i;
        }
    }
    return -1;
}

/**
 * @brief Mark a segment and its dependencies as reachable
 */
static void gc_mark_segment(link_context_t *ctx, size_t seg_idx) {
    if (seg_idx >= ctx->segment_count) return;
    if (ctx->segments[seg_idx].gc_marked) return;  /* Already marked */

    ctx->segments[seg_idx].gc_marked = true;

    /* Follow INTERSEG references from this segment */
    liblink_segment_t *seg = ctx->segments[seg_idx].source_seg;
    for (size_t i = 0; i < seg->interseg_count; i++) {
        uint16_t target_seg_num = seg->intersegs[i].seg_num;
        int target_idx = gc_find_segment_idx(ctx, target_seg_num);
        if (target_idx >= 0) {
            gc_mark_segment(ctx, (size_t)target_idx);
        }
    }
}

/**
 * @brief Perform dead code elimination
 * @return Number of segments eliminated
 */
static int gc_eliminate_dead_segments(link_context_t *ctx) {
    if (ctx->segment_count == 0) return 0;

    /* Clear all GC marks */
    for (size_t i = 0; i < ctx->segment_count; i++) {
        ctx->segments[i].gc_marked = false;
    }

    /* Mark root segments */
    for (size_t i = 0; i < ctx->segment_count; i++) {
        liblink_segment_t *seg = ctx->segments[i].source_seg;
        uint16_t kind = seg->kind_attr & 0x1F;

        /* Mark CODE segments as roots (potential entry points) */
        if (kind == LIBLINK_KIND_CODE) {
            gc_mark_segment(ctx, i);
            continue;
        }

        /* Mark segments with exported symbols as roots */
        for (size_t j = 0; j < seg->symbol_count; j++) {
            if (seg->symbols[j].exported) {
                gc_mark_segment(ctx, i);
                break;
            }
        }
    }

    /* Also mark segments referenced by symbols */
    for (size_t i = 0; i < ctx->symbol_count; i++) {
        if (ctx->symbols[i].defined && ctx->symbols[i].exported) {
            int seg_idx = gc_find_segment_idx(ctx, ctx->symbols[i].segment);
            if (seg_idx >= 0) {
                gc_mark_segment(ctx, (size_t)seg_idx);
            }
        }
    }

    /* Remove unmarked segments (iterate backwards to preserve indices) */
    int eliminated = 0;
    size_t eliminated_bytes = 0;

    for (size_t i = ctx->segment_count; i > 0; i--) {
        size_t idx = i - 1;
        if (!ctx->segments[idx].gc_marked) {
            liblink_segment_t *seg = ctx->segments[idx].source_seg;

            if (ctx->options.verbose) {
                printf("  GC: Removing unreferenced segment '%s' (%u bytes)\n",
                       seg->seg_name, seg->bytecnt);
            }

            eliminated_bytes += seg->bytecnt;

            /* Shift remaining segments */
            for (size_t j = idx; j < ctx->segment_count - 1; j++) {
                ctx->segments[j] = ctx->segments[j + 1];
            }
            ctx->segment_count--;
            eliminated++;
        }
    }

    if (eliminated > 0 && ctx->options.verbose) {
        printf("  GC: Eliminated %d segment(s), %zu bytes\n", eliminated, eliminated_bytes);
    }

    return eliminated;
}

/*===========================================================================
 * Segment Sorting
 *===========================================================================*/

/* Ledger LNK-66: input segments are placed in input order, inside the load
 * segment each one is assigned to.  Neither original sorts them.  ORCA/M 2.0
 * pp. 184-185: subroutines "are taken from this file in the order encountered,
 * linked, and then placed in the load module"; p. 331: an ORG before a later
 * START is met by inserting zeros "performed by the link editor", so the
 * segment stays where it was written.  MPW LinkIIGS: GSFirmware/Serial/
 * Serial.make links C1SEG ($FFC100), C2SEG ($FFC200) and SERIAL ($FF0000)
 * with no -lseg, and MakeBinIIgs's Serial, Serial.2 and Serial.3 are dup'd to
 * C1xx.bin, C2xx.bin and Serial.bin: declaration order.  LNK-56 (Apple's GS.OS
 * -lseg groups) and LNK-64 (Apple's Installer: a data module between code
 * modules) measured the same.  The kind rank and ORG sort that stood here, and
 * the ROSETTA_HDR_XSEG switch that turned them off, are gone. */
static int compare_segments(const void *a, const void *b) {
    const link_input_segment_t *seg_a = (const link_input_segment_t *)a;
    const link_input_segment_t *seg_b = (const link_input_segment_t *)b;

    /* Load-segment groups (-lseg, or one per LOADNAME) stay contiguous, in
     * group order.  All inputs are in group 0 for a single-segment link. */
    if (seg_a->load_seg_index != seg_b->load_seg_index)
        return seg_a->load_seg_index - seg_b->load_seg_index;

    /* qsort is not stable: the insertion index is the order. */
    if (seg_a->orig_index < seg_b->orig_index) return -1;
    if (seg_a->orig_index > seg_b->orig_index) return 1;
    return 0;
}

static void sort_segments(link_context_t *ctx) {
    if (ctx->segment_count > 1) {
        qsort(ctx->segments, ctx->segment_count, sizeof(link_input_segment_t), compare_segments);

        if (ctx->options.verbose) {
            printf("Segment order after sorting:\n");
            for (size_t i = 0; i < ctx->segment_count; i++) {
                liblink_segment_t *seg = ctx->segments[i].source_seg;
                printf("  %zu: %s (kind=%02X, org=$%06X)\n",
                       i + 1, seg->seg_name, seg->kind_attr, seg->org);
            }
        }
    }
}

/*===========================================================================
 * Segment Lookup Table (Iteration 48)
 * O(1) lookup by segment number instead of O(n) search
 *===========================================================================*/

/* Sized to the FULL uint16_t segment-number domain (seg_num is uint16_t
 * everywhere in liblink, so 0..65535). The former 4096-entry table silently
 * dropped inter-segment relocations and skipped symbol folding for any link
 * whose global segment count/number exceeded 4096 — corrupting the output with
 * no error. Covering the whole domain (static-asserted below) means every u16
 * seg_num indexes the table directly, so none can ever be dropped. */
#define SEG_LOOKUP_SIZE 65536  /* == UINT16_MAX + 1: every possible seg_num */
_Static_assert(SEG_LOOKUP_SIZE > UINT16_MAX, "lookup must cover every u16 seg_num");

static size_t g_seg_lookup[SEG_LOOKUP_SIZE];
static bool g_seg_lookup_valid[SEG_LOOKUP_SIZE];

static void build_segment_lookup(link_context_t *ctx) {
    /* Clear lookup table */
    memset(g_seg_lookup_valid, 0, sizeof(g_seg_lookup_valid));

    /* Build index: segment number -> array index */
    for (size_t i = 0; i < ctx->segment_count; i++) {
        uint16_t seg_num = ctx->segments[i].source_seg->seg_num;
        g_seg_lookup[seg_num] = i;          /* SEG_LOOKUP_SIZE covers all u16 */
        g_seg_lookup_valid[seg_num] = true;
    }
}

static link_input_segment_t* find_segment_by_num(link_context_t *ctx, uint16_t seg_num) {
    if (g_seg_lookup_valid[seg_num]) {  /* every u16 is in range */
        return &ctx->segments[g_seg_lookup[seg_num]];
    }
    return NULL;
}

/*===========================================================================
 * Address Assignment
 *===========================================================================*/

/*===========================================================================
 * Linker Script Parsing
 *===========================================================================*/

static int parse_linker_script(const char *path, link_script_t *script) {
    FILE *fp = fopen(path, "r");
    if (!fp) {
        fprintf(stderr, "Error: Cannot open linker script '%s': %s\n",
                path, strerror(errno));
        return -1;
    }

    script->count = 0;
    char line[512];
    int line_num = 0;

    while (fgets(line, sizeof(line), fp)) {
        line_num++;

        /* Strip comments (# to end of line) */
        char *comment = strchr(line, '#');
        if (comment) *comment = '\0';

        /* Skip blank lines */
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '\0' || *p == '\n' || *p == '\r') continue;

        /* Parse: SECTION <name> AT <address> */
        /* Also accept: OUTPUT, FORMAT, ENTRY as no-ops for compatibility */
        char keyword[64], name[256], at_kw[16];
        uint32_t addr = 0;

        if (sscanf(p, "%63s", keyword) != 1) continue;

        if (liblink_strcasecmp(keyword, "OUTPUT") == 0 ||
            liblink_strcasecmp(keyword, "FORMAT") == 0 ||
            liblink_strcasecmp(keyword, "ENTRY") == 0) {
            continue;  /* Ignore — these are handled by CLI options */
        }

        if (liblink_strcasecmp(keyword, "SECTION") != 0) {
            fprintf(stderr, "Warning: %s:%d: Unknown directive '%s', skipping\n",
                    path, line_num, keyword);
            continue;
        }

        if (sscanf(p, "%*s %255s %15s", name, at_kw) != 2 ||
            liblink_strcasecmp(at_kw, "AT") != 0) {
            fprintf(stderr, "Error: %s:%d: Expected 'SECTION <name> AT <address>'\n",
                    path, line_num);
            fclose(fp);
            return -1;
        }

        /* Find the address token after "AT" */
        char *at_pos = strstr(p, at_kw);
        if (!at_pos) { fclose(fp); return -1; }
        at_pos += strlen(at_kw);
        while (*at_pos == ' ' || *at_pos == '\t') at_pos++;

        /* Parse address: $BB:OOOO or $BBOOOO or 0xBBOOOO */
        if (*at_pos == '$') {
            at_pos++;
            /* Check for bank:offset format ($BB:OOOO) */
            char *colon = strchr(at_pos, ':');
            if (colon && (colon - at_pos) <= 2) {
                uint32_t bank = (uint32_t)strtol(at_pos, NULL, 16);
                uint32_t offset = (uint32_t)strtol(colon + 1, NULL, 16);
                addr = (bank << 16) | (offset & 0xFFFF);
            } else {
                addr = (uint32_t)strtol(at_pos, NULL, 16);
            }
        } else {
            addr = (uint32_t)strtol(at_pos, NULL, 0);
        }

        if (script->count >= LINK_SCRIPT_MAX_SECTIONS) {
            fprintf(stderr, "Error: %s:%d: Too many SECTION directives (max %d)\n",
                    path, line_num, LINK_SCRIPT_MAX_SECTIONS);
            fclose(fp);
            return -1;
        }

        strncpy(script->sections[script->count].name, name, 255);
        script->sections[script->count].name[255] = '\0';
        script->sections[script->count].address = addr;
        script->count++;
    }

    fclose(fp);
    return 0;
}

/* Look up a segment name in the linker script; return address or -1 if not found.
 * Case-insensitive to match the rest of the linker (segment names in OMF are
 * arbitrary case but scripts are hand-edited). */
static int64_t script_lookup(const link_script_t *script, const char *seg_name) {
    if (!script || script->count == 0) return -1;
    for (int i = 0; i < script->count; i++) {
        if (liblink_strcasecmp(script->sections[i].name, seg_name) == 0) {
            return (int64_t)script->sections[i].address;
        }
    }
    return -1;
}

/*===========================================================================
 * Address Assignment
 *===========================================================================*/

/* OMF LENGTH is the whole segment in memory, RESSPC included: ORCA/M 2.0
 * Appendix B (p. 489) defines RESSPC as zero bytes "at the end" of the segment
 * and LENGTH as the "total number of bytes occupied by the segment", and APW's
 * own objects carry it that way (BusyBox UG.ROOT initGlobals: 56 data bytes,
 * RESSPC 56, LENGTH 112).  Ledger LNK-69: adding RESSPC to LENGTH again
 * counted it twice.  A LENGTH smaller than the kept bytes plus RESSPC cannot
 * be that total; such a header (Rosetta's own writer before LNK-69 wrote
 * LENGTH = data bytes) keeps the earlier reading, LENGTH then RESSPC.
 * Readers may retain only initialized bytes. Preserve the old data_len fallback
 * for in-memory producers, but never let reserve space overlap the next input.
 * assign_addresses validates the wide sum before any narrowed use below. */
static uint64_t segment_extent_wide(const liblink_segment_t *seg) {
    uint64_t whole = (uint64_t)seg->data_len + seg->resspc;
    if (seg->length >= whole) return seg->length;
    return (seg->data_len > seg->length ? seg->data_len : seg->length)
           + (uint64_t)seg->resspc;
}

static uint32_t segment_extent(const liblink_segment_t *seg) {
    return (uint32_t)segment_extent_wide(seg);
}

/* Interior reserved ranges become zero-filled gaps when inputs are combined.
 * The final reserved range remains RESSPC; do not count both representations. */
/* The 65816 addresses $000000-$FFFFFF.  An ORG, a placement address or a
 * placement gap past that is refused before any allocation (EXT-03). */
enum { LINK_ADDR_SPACE = 0x1000000u };

static bool output_pad_to(liblink_segment_t *out, uint32_t end) {
    static const uint8_t zeros[4096] = {0};
    while (out->data_len < end) {
        size_t count = end - out->data_len;
        if (count > sizeof(zeros)) count = sizeof(zeros);
        if (!liblink_segment_append(out, zeros, count)) return false;
    }
    return true;
}

/* Refuse an address or an address + length that leaves the 24-bit space. */
static bool link_in_24bit(uint32_t addr, uint32_t length, const char *what,
                          const char *name) {
    if ((uint64_t)addr + (uint64_t)length > (uint64_t)LINK_ADDR_SPACE) {
        fprintf(stderr,
                "linkiigs: error: %s '%s' is assigned $%08X with length $%X -- "
                "that leaves the 65816's 24-bit address space ($000000-$FFFFFF)\n",
                what, name, (unsigned)addr, (unsigned)length);
        return false;
    }
    return true;
}

static int assign_addresses(link_context_t *ctx) {
    for (size_t i = 0; i < ctx->segment_count; ++i) {
        const liblink_segment_t *seg = ctx->segments[i].source_seg;
        if (segment_extent_wide(seg) > UINT32_MAX) {
            fprintf(stderr, "Error: segment '%s' LENGTH + RESSPC extent overflows\n", seg->seg_name);
            ctx->error_count++;
            return -1;
        }
    }

    /* Bug 324: DISABLED — DPSTACK bank-0 placement breaks builds with
     * large toolbox globals (sf_globals=2171 bytes etc.) that use kind $12
     * but don't actually need bank 0 placement. Needs a redesign to only
     * relocate small, genuine DP segments. */
    if (0 && ctx->options.rom_mode && ctx->options.base_address >= 0x10000) {
        uint32_t dp_addr = 0x2400;

        for (size_t i = 0; i < ctx->segment_count; i++) {
            link_input_segment_t *iseg = &ctx->segments[i];
            liblink_segment_t *seg = iseg->source_seg;

            if ((seg->kind & 0x1F) == LIBLINK_KIND_DPSTACK && segment_extent(seg) > 0) {
                /* Page-align for correct DP offset computation */
                dp_addr = (dp_addr + 0xFF) & ~(uint32_t)0xFF;

                if (dp_addr + segment_extent(seg) > 0x10000) {
                    fprintf(stderr, "Error: DPSTACK segments exceed bank 0 capacity ($%06X)\n",
                            dp_addr + segment_extent(seg));
                    ctx->error_count++;
                    return -1;
                }

                iseg->assigned_addr = dp_addr;
                iseg->placed = true;

                if (ctx->options.verbose) {
                    printf("  %s: $%06X (DPSTACK → bank 0)\n",
                           seg->seg_name, iseg->assigned_addr);
                }

                dp_addr += segment_extent(seg);
            }
        }
    }

    /* EXT-03: --base is parsed to its exact unsigned value (no clamp, no
     * wrap); a value the 65816 cannot address is refused here, quoted. */
    if (ctx->options.base_address >= LINK_ADDR_SPACE) {
        fprintf(stderr, "linkiigs: error: --base $%08X is outside the 65816's 24-bit "
                "address space ($000000-$FFFFFF)\n", (unsigned)ctx->options.base_address);
        ctx->error_count++;
        return -1;
    }
    ctx->current_addr = ctx->options.base_address;

    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *iseg = &ctx->segments[i];
        liblink_segment_t *seg = iseg->source_seg;
        bool has_explicit_org = (seg->org != 0);
        uint32_t saved_addr = ctx->current_addr;  /* Save for ROM mode */

        /* Bug 324: Skip DPSTACK segments already placed in bank 0 */
        if (iseg->placed) continue;

        /* Check linker script for section placement.
         * Track running offset per section so multiple segments with the
         * same name get concatenated, not overlapped. */
        int64_t script_addr = script_lookup(&ctx->script, seg->seg_name);
        if (script_addr >= 0) {
            /* Find the highest end address of any previously placed segment
             * with the same name, so we concatenate rather than overlap */
            uint32_t section_next = (uint32_t)script_addr;
            for (size_t j = 0; j < i; j++) {
                link_input_segment_t *prev = &ctx->segments[j];
                if (prev->placed &&
                    strcmp(prev->source_seg->seg_name, seg->seg_name) == 0) {
                    uint32_t prev_end = prev->assigned_addr + segment_extent(prev->source_seg);
                    if (prev_end > section_next) {
                        section_next = prev_end;
                    }
                }
            }
            ctx->current_addr = section_next;
            has_explicit_org = true;  /* Treat as ORG for ROM mode sparse placement */
            if (ctx->options.verbose) {
                printf("  (script: section '%s' at $%06X)\n", seg->seg_name, ctx->current_addr);
            }
        }
        /* Respect ORG directive if set */
        else if (has_explicit_org) {
            /* Segment has explicit ORG - place at that address */
            if (ctx->options.verbose) {
                printf("  (ORG $%06X specified for segment '%s')\n", seg->org, seg->seg_name);
            }
            ctx->current_addr = seg->org;
        }

        /* Handle alignment without wrapping the placement cursor. */
        if (seg->align > 1) {
            uint32_t pad = (seg->align - (ctx->current_addr % seg->align)) % seg->align;
            if ((uint64_t)ctx->current_addr + pad > UINT32_MAX) {
                fprintf(stderr, "Error: segment '%s' alignment overflows address space\n", seg->seg_name);
                return -1;
            }
            ctx->current_addr += pad;
        }

        /* Bug 302: Page-align DPSTACK segments.
         * Runtime sets TCD = seg_addr & $FF00 (page-aligned). DP operands
         * are 1-byte offsets from TCD. If the segment doesn't start on a
         * page boundary, variables near the end spill into the next page
         * and (addr & $FF) produces wrong DP offsets. */
        if ((seg->kind & 0x1F) == LIBLINK_KIND_DPSTACK) {
            if (ctx->current_addr > UINT32_MAX - 0xFFu) {
                fprintf(stderr, "Error: segment '%s' page alignment overflows address space\n", seg->seg_name);
                return -1;
            }
            uint32_t page_aligned = (ctx->current_addr + 0xFF) & ~(uint32_t)0xFF;
            if (page_aligned != ctx->current_addr) {
                if (ctx->options.verbose) {
                    printf("  (page-aligning DPSTACK '%s': $%06X -> $%06X)\n",
                           seg->seg_name, ctx->current_addr, page_aligned);
                }
                ctx->current_addr = page_aligned;
            }
        }

        /* Sprint 3.4: Check if segment would cross bank boundary */
        uint32_t bank_size = ctx->options.bank_size;
        if (bank_size == 0) bank_size = 0x10000;  /* Default 64KB */

        if ((uint64_t)ctx->current_addr + segment_extent(seg) > UINT32_MAX) {
            fprintf(stderr, "Error: segment '%s' placement extent overflows address space\n", seg->seg_name);
            ctx->error_count++;
            return -1;
        }
        uint32_t start_bank = ctx->current_addr / bank_size;
        uint32_t end_addr = ctx->current_addr + (segment_extent(seg) ? segment_extent(seg) - 1 : 0);
        uint32_t end_bank = end_addr / bank_size;

        /* Phase 19: Auto-advance non-bank-relative segments to the next
         * bank boundary if they'd cross.  Matches ORCA-Link / shipped
         * GS/OS-Link behavior — a segment ≤ bank_size is a valid 65816
         * single-bank segment, the linker just needs to find a bank that
         * fits it.  Pre-fix the linker errored even though there was
         * unused space starting at the next bank base. */
        if (ctx->options.auto_bank_advance &&
            start_bank != end_bank && segment_extent(seg) > 0 &&
            segment_extent(seg) <= bank_size &&
            !(seg->kind_attr & LIBLINK_ATTR_BANK_RELATIVE) &&
            !ctx->options.rom_mode &&
            !has_explicit_org) {
            uint64_t next_bank = ((uint64_t)start_bank + 1) * bank_size;
            if (next_bank + segment_extent(seg) > UINT32_MAX) {
                fprintf(stderr, "Error: segment '%s' bank advance overflows address space\n", seg->seg_name);
                return -1;
            }
            uint32_t next_bank_base = (uint32_t)next_bank;
            /* Auto-advancing relocates the segment and inserts up to ~64KB of
             * fill, shifting every later segment's load address.  Surface this
             * unconditionally and bump warning_count so a validation harness
             * keying on warning/error counts can detect the layout change (the
             * byte-identical charter depends on noticing silent relocations). */
            fprintf(stderr, "Warning: auto-bank-advance '%s': $%06X -> $%06X "
                            "(%u bytes); later segments shifted\n",
                    seg->seg_name, ctx->current_addr, next_bank_base, segment_extent(seg));
            ctx->warning_count++;
            ctx->current_addr = next_bank_base;
            start_bank = ctx->current_addr / bank_size;
            end_addr = ctx->current_addr + (segment_extent(seg) ? segment_extent(seg) - 1 : 0);
            end_bank = end_addr / bank_size;
        }

        if (start_bank != end_bank && segment_extent(seg) > 0) {
            if (seg->kind_attr & LIBLINK_ATTR_BANK_RELATIVE) {
                /* Bank-relative segments are explicitly allowed to cross */
                if (ctx->options.verbose) {
                    printf("  Note: Bank-relative segment '%s' crosses bank boundary\n",
                           seg->seg_name);
                }
            } else if (ctx->options.rom_mode) {
                /* ROM mode uses flat 24-bit addressing (JSL/RTL, relative branches).
                 * Bank crossings are harmless — suppress warnings. */
                if (ctx->options.verbose) {
                    printf("  Note: Segment '%s' crosses bank boundary ($%06X - $%06X) [ROM mode]\n",
                           seg->seg_name, ctx->current_addr, end_addr);
                }
            } else if (ctx->options.warn_bank_cross) {
                fprintf(stderr, "Warning: Segment '%s' crosses bank boundary ($%06X - $%06X)\n",
                        seg->seg_name, ctx->current_addr, end_addr);
                fprintf(stderr, "  Segment spans banks $%02X and $%02X (bank size: $%X)\n",
                        start_bank, end_bank, bank_size);
                ctx->warning_count++;
            } else {
                fprintf(stderr, "Error: Segment '%s' crosses bank boundary ($%06X - $%06X)\n",
                        seg->seg_name, ctx->current_addr, end_addr);
                fprintf(stderr, "  Segment spans banks $%02X and $%02X (bank size: $%X)\n",
                        start_bank, end_bank, bank_size);
                ctx->error_count++;
            }
        }

        /* EXT-03: refuse an ORG / placement outside $000000-$FFFFFF before any
         * later gap is allocated. */
        if (!link_in_24bit(ctx->current_addr, segment_extent(seg), "segment",
                           seg->seg_name)) {
            ctx->error_count++;
            return -1;
        }

        /* Assign address */
        iseg->assigned_addr = ctx->current_addr;
        iseg->placed = true;

        if (ctx->options.verbose) {
            printf("  %s: $%06X - $%06X (%u bytes)\n",
                   seg->seg_name,
                   iseg->assigned_addr,
                   iseg->assigned_addr + (segment_extent(seg) ? segment_extent(seg) - 1 : 0),
                   segment_extent(seg));
        }

        /* In ROM mode with explicit ORG, don't advance current_addr
         * This allows segments to be placed at absolute addresses
         * without affecting subsequent segment placement */
        if (ctx->options.rom_mode && has_explicit_org) {
            ctx->current_addr = saved_addr;  /* Restore to continue sequential placement for non-ORG segments */
        } else {
            ctx->current_addr += segment_extent(seg);
        }
    }

    /* Build segment lookup table (Iteration 48) */
    build_segment_lookup(ctx);

    /* Update symbol values with segment addresses - O(symbols) instead of O(symbols * segments) */
    for (size_t i = 0; i < ctx->symbol_count; i++) {
        link_symbol_t *sym = &ctx->symbols[i];
        if (sym->defined && !sym->is_absolute && sym->segment > 0) {
            link_input_segment_t *iseg = find_segment_by_num(ctx, sym->segment);
            if (iseg) {
                sym->value += iseg->assigned_addr;
            }
        }
    }

    return 0;
}

/*===========================================================================
 * Segment Overlap Detection (Iteration 48: Sweep-Line Algorithm)
 * O(n log n) instead of O(n²)
 *===========================================================================*/

/* Event for sweep-line algorithm */
typedef struct {
    uint32_t addr;
    int      type;    /* 0 = segment start, 1 = segment end */
    size_t   seg_idx;
} sweep_event_t;

static int sweep_event_cmp(const void *a, const void *b) {
    const sweep_event_t *ea = (const sweep_event_t*)a;
    const sweep_event_t *eb = (const sweep_event_t*)b;
    if (ea->addr != eb->addr) return (ea->addr < eb->addr) ? -1 : 1;
    /* Process starts before ends at same address */
    return ea->type - eb->type;
}

static int check_segment_overlaps(link_context_t *ctx) {
    int overlap_count = 0;

    /* Count valid segments */
    size_t valid_count = 0;
    for (size_t i = 0; i < ctx->segment_count; i++) {
        if (ctx->segments[i].placed && segment_extent(ctx->segments[i].source_seg) > 0) {
            valid_count++;
        }
    }

    if (valid_count < 2) return 0;  /* Can't have overlaps with < 2 segments */

    /* Build event list (2 events per segment: start and end) */
    sweep_event_t *events = (sweep_event_t*)malloc(valid_count * 2 * sizeof(sweep_event_t));
    if (!events) {
        fprintf(stderr,
            "Error: out of memory allocating overlap-check event list (%zu segments)\n",
            valid_count);
        return -1;
    }

    size_t event_count = 0;
    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *seg = &ctx->segments[i];
        if (!seg->placed || segment_extent(seg->source_seg) == 0) continue;

        uint32_t start = seg->assigned_addr;
        uint32_t end = start + segment_extent(seg->source_seg) - 1;

        events[event_count].addr = start;
        events[event_count].type = 0;  /* Start */
        events[event_count].seg_idx = i;
        event_count++;

        events[event_count].addr = end;
        events[event_count].type = 1;  /* End */
        events[event_count].seg_idx = i;
        event_count++;
    }

    /* Sort events by address */
    qsort(events, event_count, sizeof(sweep_event_t), sweep_event_cmp);

    /* Sweep through events tracking active segments */
    size_t *active = (size_t*)malloc(valid_count * sizeof(size_t));
    size_t active_count = 0;

    if (!active) {
        free(events);
        return 0;
    }

    for (size_t e = 0; e < event_count; e++) {
        sweep_event_t *ev = &events[e];

        if (ev->type == 0) {
            /* Segment start - check for overlaps with all active segments */
            link_input_segment_t *new_seg = &ctx->segments[ev->seg_idx];
            uint32_t new_start = new_seg->assigned_addr;
            uint32_t new_end = new_start + segment_extent(new_seg->source_seg) - 1;

            for (size_t a = 0; a < active_count; a++) {
                link_input_segment_t *act_seg = &ctx->segments[active[a]];
                uint32_t act_start = act_seg->assigned_addr;
                uint32_t act_end = act_start + segment_extent(act_seg->source_seg) - 1;

                /* They must overlap since both are active at this point */
                uint32_t overlap_start = new_start > act_start ? new_start : act_start;
                uint32_t overlap_end = new_end < act_end ? new_end : act_end;

                /* In ROM mode, overlaps are warnings (later segment overwrites earlier) */
                if (ctx->options.rom_mode) {
                    fprintf(stderr, "Warning: Segment overlap in ROM mode (later wins):\n");
                    fprintf(stderr, "  '%s' at $%06X - $%06X\n",
                            act_seg->source_seg->seg_name, act_start, act_end);
                    fprintf(stderr, "  '%s' at $%06X - $%06X (overwrites)\n",
                            new_seg->source_seg->seg_name, new_start, new_end);
                    fprintf(stderr, "  Overlap region: $%06X - $%06X (%u bytes)\n",
                            overlap_start, overlap_end, overlap_end - overlap_start + 1);
                    ctx->warning_count++;
                } else {
                    fprintf(stderr, "Error: Segment overlap detected:\n");
                    fprintf(stderr, "  '%s' at $%06X - $%06X\n",
                            act_seg->source_seg->seg_name, act_start, act_end);
                    fprintf(stderr, "  '%s' at $%06X - $%06X\n",
                            new_seg->source_seg->seg_name, new_start, new_end);
                    fprintf(stderr, "  Overlap region: $%06X - $%06X (%u bytes)\n",
                            overlap_start, overlap_end, overlap_end - overlap_start + 1);
                    ctx->error_count++;
                }
                overlap_count++;
            }

            /* Add to active set */
            active[active_count++] = ev->seg_idx;
        } else {
            /* Segment end - remove from active set */
            for (size_t a = 0; a < active_count; a++) {
                if (active[a] == ev->seg_idx) {
                    active[a] = active[--active_count];
                    break;
                }
            }
        }
    }

    free(active);
    free(events);
    return overlap_count;
}

/*===========================================================================
 * Relocation Processing
 *===========================================================================*/

/*
 * compute_dp_offset - Compute correct 1-byte DP operand for DPSTACK segments.
 *
 * Bug 302 fix: The linker previously used (addr & 0xFF) for all 1-byte
 * relocations. This works only when the DPSTACK segment starts at a page
 * boundary ($xx00). When it doesn't (e.g., segment at $67F6 with DP set
 * to $6700), variables at offsets > $0A land on the next page ($68xx) and
 * (addr & 0xFF) produces a wrong DP offset.
 *
 * Fix: For DPSTACK targets, compute (addr - dp_base) where dp_base is the
 * page-aligned segment address. This matches the runtime TCD value that the
 * kernel sets via: LDA #segment_addr; AND #$FF00; TCD.
 */
static uint8_t compute_dp_offset(uint32_t target_addr,
                                 link_input_segment_t *target_iseg) {
    if (target_iseg &&
        (target_iseg->source_seg->kind & 0x1F) == LIBLINK_KIND_DPSTACK) {
        uint32_t seg_start = target_iseg->assigned_addr;
        uint32_t seg_end = seg_start + segment_extent(target_iseg->source_seg);
        /* Only apply DP base correction when target is within this segment.
         * find_segment_by_num() can return wrong segment when multiple files
         * share the same segment number — the range check filters those out. */
        if (target_addr >= seg_start && target_addr < seg_end) {
            /* 65816 TCD is 16-bit; runtime does: LDA #seg; AND #$FF00; TCD.
             * DP offset = (uint16_t)addr - (uint16_t)(seg_start & $FF00). */
            uint16_t dp_base = (uint16_t)(seg_start & 0xFF00);
            uint16_t dp_offset = (uint16_t)target_addr - dp_base;
            if (dp_offset > 0xFF) {
                fprintf(stderr, "warning: DP offset $%X exceeds page boundary "
                        "(addr $%06X, DP base $%04X, segment '%s')\n",
                        (unsigned)dp_offset, target_addr, (unsigned)dp_base,
                        target_iseg->source_seg->seg_name);
            }
            return (uint8_t)dp_offset;
        }
    }
    /* Non-DPSTACK or target outside segment range: use low byte */
    return (uint8_t)(target_addr & 0xFF);
}

/*===========================================================================
 * I-EXPR: deferred general-expression apply (always; ledger LNK-67).
 *
 * Each liblink_expr_ref_t captured by the reader carries an OMF expression byte
 * stream + a placeholder patch site. process_relocations() evaluates it with
 * omf_expr_eval() using a resolve callback into the link symbol table, runs the
 * per-record-type semantic check, then either writes the absolute result via the
 * existing size-1/2/3/4 signed writer or — when the result is a single
 * relocatable symbol — emits a load-time 0x83-equivalent reloc (so the System
 * Loader fixes the bank byte), mirroring the resolved-extern path at :3408.
 *===========================================================================*/

typedef struct {
    link_context_t *ctx;
    link_input_segment_t *iseg;  /* LNK-23: the segment carrying the expression */
    uint32_t        pc;          /* absolute address of the patch site */
    uint32_t        seg_base;    /* assigned address of the carrying segment */
    char            undefined[256]; /* LNK-18: first name the expression
                                     * referenced that nothing defines */
} expr_env_ud_t;

/* Ledger LNK-23.  A segment's name is a label for its first byte.  MPW
 * AsmIIGS writes a PROC as a private segment (KIND $4000) and addresses it
 * through its own name: Apple's Applesoft.obj has no GLOBAL records and 741
 * `PushLabel ROMASOFT + n` expressions.  The OMF private attribute keeps the
 * name inside its object file, so several files may each have a private
 * segment of the same name (GS/OS CDEVs' `main proc`, ATalk's `disp_table
 * proc`).  Only a name nothing else defines comes here:
 *   1. a segment of that name in the referencing object file;
 *   2. else the one non-private segment of that name in any other file
 *      (two candidates are ambiguous and stay undefined);
 *   3. a private segment of another file never matches. */
static bool seg_name_equals(const link_context_t *ctx, const char *seg_name, const char *name) {
    char trimmed[LIBLINK_MAX_SEGMENT_NAME + 1];
    size_t n = strlen(seg_name);
    while (n && seg_name[n - 1] == ' ') n--;          /* blank-padded names */
    if (n >= sizeof(trimmed)) return false;
    memcpy(trimmed, seg_name, n);
    trimmed[n] = '\0';
    return ctx->options.case_sensitive ? strcmp(trimmed, name) == 0
                                       : liblink_strcasecmp(trimmed, name) == 0;
}

static link_input_segment_t *find_segment_label(link_context_t *ctx,
                                                const link_input_segment_t *from,
                                                const char *name) {
    if (!from || !name || !*name) return NULL;
    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *c = &ctx->segments[i];
        if (c->source_file == from->source_file &&
            seg_name_equals(ctx, c->source_seg->seg_name, name))
            return c;
    }
    link_input_segment_t *found = NULL;
    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *c = &ctx->segments[i];
        if (c->source_file == from->source_file) continue;
        if (c->source_seg->kind_attr & LIBLINK_ATTR_PRIVATE) continue;
        if (!seg_name_equals(ctx, c->source_seg->seg_name, name)) continue;
        if (found && found->source_seg != c->source_seg) return NULL;   /* ambiguous */
        found = c;
    }
    return found;
}

/* Ledger LNK-68.  A bare reference -- an EXPR whose whole expression is one
 * label, which liblink turns into an extern_ref -- looked its name up in the
 * symbol table only, while the same name inside any other expression also
 * resolved as a segment name (LNK-23, expr_resolve_cb).  So one label had two
 * meanings by record shape: Apple's BusyBox (APW 1.0, European disk 0788)
 * references the segment `drawThisWindow` four times, and the two shifted
 * `PEA` halves linked while the two bare `DC A` words were "Undefined symbol
 * 'drawThisWindow'".  Under ORCA/APW a segment name is a symbol: ORCA Linker
 * 2.0.3 pass1.asm DoPass1 calls DefineSegment for every segment ("put the
 * segment in the symbol table": type N, private when KIND has $4000).  This is
 * the one answer for both shapes: the symbol table first, then LNK-23's
 * segment-name rule (same file first; one public segment of another file;
 * ambiguous or another file's private segment stays undefined). */
typedef struct {
    bool                  is_absolute;
    uint16_t              segment;  /* renumbered seg_num; 0 when absolute */
    uint32_t              value;    /* ABSOLUTE after placement */
    link_input_segment_t *tseg;     /* defining input segment, NULL if absolute */
} link_ref_target_t;

/*---------------------------------------------------------------------------
 * Ledger LNK-72.  ORCA data areas and USING (ORCA Linker 2.2.0).
 *
 * A LOCAL ($EF) or EQU ($F0) record defines its name only inside a data area:
 * symbol.asm Define returns without defining a local when dataNumber is 0,
 * and seg.asm gives a number only to a segment of type 1 (DATA).  A reference
 * reaches such a local only from a segment that named the area in a USING
 * record ($E4) before it: pass2.asm Using sets dataAreas[n] (error 8 "Data
 * area not found" when the name is no data area), the flags are cleared at
 * each segment (pass2.asm 694), and GetSymbolValue otherwise flags the name
 * "Unresolved reference" (error 6).  GetSymbolValue takes the referencing
 * file's own symbol first, then one that is not private.  Which of two other
 * files' public symbols it meets first is hash-chain order; here a global
 * wins over another file's local (inference_only).
 *-------------------------------------------------------------------------*/
typedef struct {
    const liblink_omf_symbol_t *sym;
    link_input_segment_t       *area;   /* the data area defining it */
} link_data_local_t;

/* Ledger LNK-74.  Are two input files one source file?  ORCA Linker numbers
 * a library member's file as its dictionary file number + lastFileNumber
 * (seg.asm NextLibrarySeg), so members of one ORCA library source file share
 * private names and data areas as the segments of one object file do. */
static bool link_same_file(const link_context_t *ctx, const liblink_omf_file_t *a,
                           const liblink_omf_file_t *b) {
    if (a == b) return true;
    if (!a || !b) return false;
    uint32_t ka = 0, kb = 0;
    for (int i = 0; i < ctx->input_count; i++) {
        if (ctx->input_omfs[i] == a) ka = ctx->input_file_key[i];
        if (ctx->input_omfs[i] == b) kb = ctx->input_file_key[i];
    }
    return ka && ka == kb;
}

static bool link_is_data_area(const link_input_segment_t *s) {
    return (s->source_seg->kind & 0xFF) == LIBLINK_KIND_DATA;   /* seg.asm vf1 */
}

static bool link_name_eq(const link_context_t *ctx, const char *a, const char *b) {
    return ctx->options.case_sensitive ? strcmp(a, b) == 0 : liblink_strcasecmp(a, b) == 0;
}

/* The data-area local `name` a reference from file `from` sees: the file's
 * own, else the first that is not private. */
static bool link_find_data_local(link_context_t *ctx, const char *name,
                                 const liblink_omf_file_t *from, link_data_local_t *out) {
    link_data_local_t pub = {0};
    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *s = &ctx->segments[i];
        if (!link_is_data_area(s)) continue;
        const liblink_segment_t *seg = s->source_seg;
        for (size_t j = 0; j < seg->symbol_count; j++) {
            const liblink_omf_symbol_t *o = &seg->symbols[j];
            if (!o->is_local || !link_name_eq(ctx, o->name, name)) continue;
            if (from && link_same_file(ctx, s->source_file, from)) { out->sym = o; out->area = s; return true; }
            if (!o->is_private && !pub.sym) { pub.sym = o; pub.area = s; }
        }
    }
    if (!pub.sym) return false;
    *out = pub;
    return true;
}

/* Is `name` a local of any data area?  Such a name is defined (pass1
 * Resolved): it pulls no library member, and whether a reference may use it
 * is settled at the reference. */
static bool link_name_is_data_local(link_context_t *ctx, const char *name) {
    for (size_t i = 0; i < ctx->segment_count; i++) {
        const link_input_segment_t *s = &ctx->segments[i];
        if (!link_is_data_area(s)) continue;
        for (size_t j = 0; j < s->source_seg->symbol_count; j++)
            if (s->source_seg->symbols[j].is_local &&
                link_name_eq(ctx, s->source_seg->symbols[j].name, name))
                return true;
    }
    return false;
}

/* The data area a USING in `from` names: one of its own file, else one that
 * is not private (pass2 Using resolves the name as any reference does). */
static link_input_segment_t *link_using_area(link_context_t *ctx,
                                             const link_input_segment_t *from,
                                             const char *name) {
    link_input_segment_t *pub = NULL;
    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *s = &ctx->segments[i];
        if (!link_is_data_area(s) || !seg_name_equals(ctx, s->source_seg->seg_name, name))
            continue;
        if (from && link_same_file(ctx, s->source_file, from->source_file)) return s;
        if (!pub && !(s->source_seg->kind_attr & LIBLINK_ATTR_PRIVATE)) pub = s;
    }
    return pub;
}

/* Has `from` named `area` in a USING at or before body offset `at`? */
static bool link_segment_uses(link_context_t *ctx, const link_input_segment_t *from,
                              const link_input_segment_t *area, uint32_t at) {
    if (!from) return false;
    const liblink_segment_t *seg = from->source_seg;
    for (size_t u = 0; u < seg->using_count; u++)
        if (seg->usings[u].pos <= at && link_using_area(ctx, from, seg->usings[u].name) == area)
            return true;
    return false;
}

static const liblink_omf_file_t *link_symbol_file(link_context_t *ctx, const link_symbol_t *sym) {
    if (sym->scope) return sym->scope;
    link_input_segment_t *s = sym->segment ? find_segment_by_num(ctx, sym->segment) : NULL;
    return s ? s->source_file : NULL;
}

/* Does a data-area local take the reference from `iseg` to `name` rather than
 * `sym`?  The referencing file's own definition first; a local of another
 * file only when no global defines the name. */
static bool link_data_local_wins(link_context_t *ctx, const link_input_segment_t *iseg,
                                 const char *name, const link_symbol_t *sym,
                                 link_data_local_t *dl) {
    const liblink_omf_file_t *from = iseg ? iseg->source_file : NULL;
    if (!link_find_data_local(ctx, name, from, dl)) return false;
    bool sym_ok = sym && sym->defined;
    if (from && link_same_file(ctx, dl->area->source_file, from))
        return !(sym_ok && link_same_file(ctx, link_symbol_file(ctx, sym), from));
    return !sym_ok;
}

/* The reference's target when a data-area local takes it; false when the
 * segment has not named the area in a USING before `at` (error 6). */
static bool link_data_local_target(link_context_t *ctx, const link_input_segment_t *iseg,
                                   const link_data_local_t *dl, uint32_t at,
                                   link_ref_target_t *t) {
    if (!link_segment_uses(ctx, iseg, dl->area, at)) return false;
    t->is_absolute = dl->sym->is_absolute;
    t->segment = dl->area->source_seg->seg_num;
    t->value = dl->sym->is_absolute ? dl->sym->value
                                    : dl->area->assigned_addr + dl->sym->value;
    t->tseg = dl->sym->is_absolute ? NULL : dl->area;
    return true;
}

/* After an unresolved-reference error: say why when the name is a local of a
 * data area the segment did not name in a USING. */
static void link_note_using_miss(link_context_t *ctx, const link_input_segment_t *iseg,
                                 const char *name) {
    link_data_local_t dl;
    if (!link_find_data_local(ctx, name, iseg ? iseg->source_file : NULL, &dl)) return;
    fprintf(stderr, "  note: '%s' is a local of data area '%s', which segment '%s' "
            "does not name in a USING before this reference (ORCA Linker: "
            "Unresolved reference)\n", name, dl.area->source_seg->seg_name,
            iseg ? iseg->source_seg->seg_name : "?");
}

static bool link_extern_target(link_context_t *ctx, link_input_segment_t *iseg,
                               const char *name, uint32_t at, link_ref_target_t *t) {
    memset(t, 0, sizeof(*t));
    link_symbol_t *sym = find_ref(ctx, name, iseg ? iseg->source_file : NULL);
    link_data_local_t dl;
    if (link_data_local_wins(ctx, iseg, name, sym, &dl))      /* LNK-72 */
        return link_data_local_target(ctx, iseg, &dl, at, t);
    if (sym && sym->defined) {
        t->is_absolute = sym->is_absolute;
        t->segment = sym->segment;
        t->value = sym->value;
        t->tseg = (!sym->is_absolute && sym->segment > 0)
                  ? find_segment_by_num(ctx, sym->segment) : NULL;
        return true;
    }
    link_input_segment_t *ls = find_segment_label(ctx, iseg, name);
    if (!ls) return false;
    t->segment = ls->source_seg->seg_num;
    t->value = ls->assigned_addr;
    t->tseg = ls;
    return true;
}

/* LNK-68: may `name` still resolve as a segment name at its references?  The
 * pre-relocation check defers to them; each reference that cannot is
 * reported there ("unresolved external symbol"), which fails the link. */
static bool link_name_is_some_segment(link_context_t *ctx, const char *name) {
    for (size_t i = 0; i < ctx->segment_count; i++)
        if (seg_name_equals(ctx, ctx->segments[i].source_seg->seg_name, name))
            return true;
    return false;
}

/* LNK-72: is `name` the name of a placed data area? */
static bool link_name_is_data_area(link_context_t *ctx, const char *name) {
    for (size_t i = 0; i < ctx->segment_count; i++)
        if (link_is_data_area(&ctx->segments[i]) &&
            seg_name_equals(ctx, ctx->segments[i].source_seg->seg_name, name))
            return true;
    return false;
}

/* LNK-72: ORCA Linker pass2 Using -- a USING that names no data area is
 * error 8 "Data area not found", level 2 (util.asm erLev): a warning. */
static void link_check_usings(link_context_t *ctx) {
    for (size_t i = 0; i < ctx->segment_count; i++) {
        const link_input_segment_t *s = &ctx->segments[i];
        for (size_t u = 0; u < s->source_seg->using_count; u++) {
            const char *n = s->source_seg->usings[u].name;
            if (link_using_area(ctx, s, n)) continue;
            fprintf(stderr, "Warning: USING '%s' in segment '%s' names no data area "
                    "(ORCA Linker: Data area not found)\n", n, s->source_seg->seg_name);
            ctx->warning_count++;
        }
    }
}

/* Ledger LNK-45.  An INTERSEG names a segment of its own object by number;
 * asmiigs writes one for a reference to another PROC of the same file.  When
 * an obj(SEG) selector dropped that segment, the reference meant the NAME
 * there: Patch2 selects some of :::mm:mm.asm.obj's modules and links its own
 * patched XSearch, which the selected ones must reach.  Find the dropped
 * segment's exported name at (or nearest below) the offset and bind to its
 * placed definition.  Returns the target segment and offset, or NULL with
 * `name` set to what was looked for ("" if the segment was not dropped). */
static link_input_segment_t *link_resolve_dropped(link_context_t *ctx,
                                                  link_input_segment_t *from,
                                                  uint16_t seg_num, uint32_t seg_offset,
                                                  uint32_t *out_offset,
                                                  bool *abs_out, uint32_t *abs_value,
                                                  char *name, size_t name_cap) {
    if (name_cap) name[0] = '\0';
    *abs_out = false;
    for (size_t d = 0; d < ctx->dropped_count; d++) {
        liblink_segment_t *dseg = ctx->dropped_segs[d];
        if (dseg->seg_num != seg_num) continue;
        if (from && ctx->dropped_files[d] != from->source_file) continue;
        const liblink_omf_symbol_t *best = NULL;
        for (size_t j = 0; j < dseg->symbol_count; j++) {
            const liblink_omf_symbol_t *o = &dseg->symbols[j];
            if (!o->exported || o->is_absolute || o->value > seg_offset) continue;
            if (!best || o->value > best->value) best = o;
        }
        if (!best) {
            if (name_cap) snprintf(name, name_cap, "%s", dseg->seg_name);
            return NULL;
        }
        if (name_cap) snprintf(name, name_cap, "%s", best->name);
        link_symbol_t *sym = find_ref(ctx, best->name, from ? from->source_file : NULL);
        if (!sym || !sym->defined || sym->harvested) return NULL;
        if (sym->is_absolute) {
            /* Patch2/tl.asm: `export UserDummyTable:equ` / `UserDummyTable
             * equ $FE01EF` -- the ROM's table, not tl.asm's dropped PROC. */
            *abs_out = true;
            *abs_value = sym->value + (seg_offset - best->value);
            return NULL;
        }
        if (sym->segment == 0) return NULL;
        link_input_segment_t *t = find_segment_by_num(ctx, sym->segment);
        if (!t) return NULL;
        /* sym->value is absolute after placement (see the extern path). */
        *out_offset = sym->value - t->assigned_addr + (seg_offset - best->value);
        return t;
    }
    return NULL;
}

static void expr_resolve_cb(void *ud, const char *name,
                            int32_t *value, uint8_t *reloc,
                            uint16_t *seg, uint8_t *defined) {
    expr_env_ud_t *e = (expr_env_ud_t *)ud;
    link_symbol_t *sym = find_ref(e->ctx, name, e->iseg ? e->iseg->source_file : NULL);
    link_input_segment_t *lseg = NULL;
    link_data_local_t dl;
    link_ref_target_t dt;
    if (name && link_data_local_wins(e->ctx, e->iseg, name, sym, &dl)) {   /* LNK-72 */
        memset(&dt, 0, sizeof(dt));
        if (link_data_local_target(e->ctx, e->iseg, &dl, e->pc - e->seg_base, &dt)) {
            *value   = (int32_t)dt.value;
            *reloc   = !dt.is_absolute;
            *seg     = dt.segment;
            *defined = 1;
        } else {
            *defined = 0;
            if (!e->undefined[0])
                snprintf(e->undefined, sizeof(e->undefined), "%s", name);
        }
        return;
    }
    if (sym && sym->defined) {
        *value   = (int32_t)sym->value;   /* already the ABSOLUTE address */
        *reloc   = !sym->is_absolute;
        *seg     = sym->segment;
        *defined = 1;
    } else if ((lseg = find_segment_label(e->ctx, e->iseg, name)) != NULL) {
        *value   = (int32_t)lseg->assigned_addr;
        *reloc   = 1;
        *seg     = lseg->source_seg->seg_num;
        *defined = 1;
    } else {
        *defined = 0;
        if (!e->undefined[0] && name)
            snprintf(e->undefined, sizeof(e->undefined), "%s", name);
    }
}

/* Ledger LNK-73.  The length/type attributes of `name` for a $84/$85/$86
 * operator.  ORCA Linker GetSymbolValue picks the symbol the same way a
 * value reference does (the file's own, else the first public one) and reads
 * the symLength/symType Define stored from the GLOBAL/GEQU/LOCAL/EQU record;
 * a segment name is Defined by DefineSegment with length 0 and type 'N'. */
static int expr_attr_cb(void *ud, const char *name, uint8_t op, int32_t *value) {
    expr_env_ud_t *e = (expr_env_ud_t *)ud;
    link_context_t *ctx = e->ctx;
    const liblink_omf_file_t *from = e->iseg ? e->iseg->source_file : NULL;
    int32_t v = 0; uint8_t rl = 0; uint16_t sg = 0; uint8_t def = 0;
    char saved[sizeof(e->undefined)];
    memcpy(saved, e->undefined, sizeof(saved));
    expr_resolve_cb(ud, name, &v, &rl, &sg, &def);
    if (op == 0x86) memcpy(e->undefined, saved, sizeof(saved));   /* weak */
    if (!def) return 0;
    if (op == 0x86) return 1;
    link_symbol_t *sym = find_ref(ctx, name, from);
    link_data_local_t dl;
    const liblink_omf_symbol_t *o = NULL;
    if (link_data_local_wins(ctx, e->iseg, name, sym, &dl)) {
        o = dl.sym;
    } else if (sym && sym->defined) {
        const liblink_omf_symbol_t *pub = NULL;
        for (size_t i = 0; i < ctx->segment_count && !o; i++) {
            const link_input_segment_t *s = &ctx->segments[i];
            const liblink_segment_t *seg = s->source_seg;
            for (size_t j = 0; j < seg->symbol_count; j++) {
                const liblink_omf_symbol_t *c = &seg->symbols[j];
                if (c->is_local || c->imported || c->is_entry ||
                    !link_name_eq(ctx, c->name, name)) continue;
                if (from && s->source_file == from) { o = c; break; }
                if (!c->is_private && !pub) pub = c;
            }
        }
        if (!o) o = pub;
    }
    if (o) {
        *value = op == 0x84 ? (int32_t)o->length_attr : (int32_t)o->type_attr;
        return 1;
    }
    if (find_segment_label(ctx, e->iseg, name)) {
        *value = op == 0x84 ? 0 : 'N';
        return 1;
    }
    return -1;
}

static uint32_t expr_output_address(link_context_t *ctx,
                                    link_input_segment_t *target,
                                    uint32_t offset);
static bool link_same_load_segment(const link_context_t *ctx,
                                  const link_input_segment_t *src,
                                  const link_input_segment_t *dst);

/* ASM-SYMDIFF-ABS: in a flat binary every segment sits at its assigned address,
 * so the difference of two labels is the real distance whichever PROCs hold
 * them.  Ledger ASM-71: so it is for two input segments placed in one OMF load
 * segment, as long as the output moves both by the same amount -- the
 * evaluator subtracts assigned addresses, and a grouped link packs its members
 * densely.  Two load segments are placed independently by the loader, so a
 * distance between them stays an error. */
static bool expr_segments_share_layout_cb(void *ud, uint16_t seg_a, uint16_t seg_b) {
    expr_env_ud_t *e = (expr_env_ud_t *)ud;
    link_context_t *ctx = e->ctx;
    if (ctx->options.output_format == LINK_OUTPUT_BINARY) return true;
    link_input_segment_t *a = find_segment_by_num(ctx, seg_a);
    link_input_segment_t *b = find_segment_by_num(ctx, seg_b);
    if (!a || !b || !link_same_load_segment(ctx, a, b)) return false;
    return expr_output_address(ctx, a, 0) - a->assigned_addr ==
           expr_output_address(ctx, b, 0) - b->assigned_addr;
}

static uint32_t expr_get_pc_cb(void *ud)      { return ((expr_env_ud_t *)ud)->pc; }
static uint32_t expr_get_segbase_cb(void *ud) { return ((expr_env_ud_t *)ud)->seg_base; }

/* A grouped OMF output packs its inputs densely; their source ORGs are not
 * holes in that output. Use the same layout as generate_output_multiseg when
 * checking branch distances and the declared BEXPR placement. */
/* Ledger LNK-56.  Where an input starts inside its -lseg load segment, given
 * the packed offset `off` reached so far.  ALIGN first (LNK-49).  The group's
 * first input that carries its own ORG anchors the group: it starts where it
 * is packed, and `*anchor` becomes its ORG less that offset.  A later ORG'd
 * input in the same bank whose ORG lies ahead of the packed offset starts at
 * that ORG; generate_output_multiseg zero-fills the gap only when bytes follow.
 * GS.OS Init1.Src's `init_1_header PROC org init_1_org-header_length` is 37
 * bytes, and Apple's GS.OS holds zeros up to $30 before init_1_start (ORG
 * init_1_org); packing them end to end broke `init_1_end-init_1_start`. */
typedef struct { bool anchored; uint32_t anchor; } link_group_layout_t;

static uint32_t link_group_start(const link_input_segment_t *part,
                                 link_group_layout_t *lay, uint32_t off) {
    const liblink_segment_t *seg = part->source_seg;
    if (seg->align > 1) {
        uint64_t up = ((uint64_t)off + seg->align - 1) / seg->align * seg->align;
        if (up <= UINT32_MAX) off = (uint32_t)up;
    }
    if (seg->org == 0) return off;
    if (!lay->anchored) {
        lay->anchored = true;
        lay->anchor = seg->org - off;
        return off;
    }
    if (seg->org >= lay->anchor && (seg->org >> 16) == (lay->anchor >> 16) &&
        seg->org - lay->anchor > off)
        off = seg->org - lay->anchor;
    return off;
}

static uint32_t expr_output_address(link_context_t *ctx,
                                    link_input_segment_t *target,
                                    uint32_t offset) {
    if (ctx->options.load_seg_count <= 0 ||
        ctx->options.output_format == LINK_OUTPUT_BINARY ||
        ctx->options.output_format == LINK_OUTPUT_IIX)
        return target->assigned_addr + offset;
    uint32_t base = 0, packed = 0;
    bool first = true;
    link_group_layout_t lay = { false, 0 };
    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *part = &ctx->segments[i];
        if (part->load_seg_index != target->load_seg_index) continue;
        if (first) { base = part->assigned_addr; first = false; }
        packed = link_group_start(part, &lay, packed);   /* LNK-56 */
        if (part == target) return base + packed + offset;
        packed += segment_extent(part->source_seg);
    }
    return target->assigned_addr + offset;
}

/* The first input segment of TARGET's output (load) segment: its offset 0 is
 * the output segment's start, which a load-time relocation counts from. */
static link_input_segment_t *expr_group_first(link_context_t *ctx,
                                              link_input_segment_t *target) {
    /* No load-segment map: every input segment is in the one output segment. */
    if (ctx->options.load_seg_count <= 0)
        return ctx->segment_count ? &ctx->segments[0] : target;
    for (size_t i = 0; i < ctx->segment_count; i++)
        if (ctx->segments[i].load_seg_index == target->load_seg_index)
            return &ctx->segments[i];
    return target;
}

static inline uint32_t reloc_apply_shift(uint32_t value, int8_t rshift);

/* ORCA-Link pass2.asm BExpr, RelExpr and ZExpr constrain the bytes omitted
 * by the record's width. RELEXPR emits a displacement, not an address reloc. */
static bool expr_semantic_check(link_context_t *ctx, link_input_segment_t *iseg,
                                const liblink_expr_ref_t *xr,
                                omf_expr_cell_t *cell, uint32_t pc) {
    const char *seg_name = iseg->source_seg->seg_name;
    uint8_t width = xr->op_size;
    uint32_t value = (uint32_t)cell->value;
    uint32_t mask = width < 4 ? UINT32_MAX << (width * 8) : 0;
    link_input_segment_t *target = cell->reloc
        ? (cell->seg_known ? find_segment_by_num(ctx, cell->seg_num) : iseg) : NULL;
    bool fixed = ctx->options.output_format == LINK_OUTPUT_BINARY;
    bool same_group = target && (fixed || ctx->options.load_seg_count <= 0 ||
                                 target->load_seg_index == iseg->load_seg_index);
    switch (xr->record_type) {
    case 0xEC: { /* ZEXPR: all truncated bytes must be zero. */
        /* Ledger LNK-61.  ORCA Linker's ZExpr refuses any relocatable value,
         * but Apple's MPW link of SCSI.MANAGER took one: SCSIM.Misc's
         * `sta <cyareg_hold` (an import, a dc.b in SCSIM.Variables) reads $97,
         * its offset in the one load segment, with a one-byte cRELOC.  So a
         * relocatable ZEXPR links when its target is in the same output
         * segment and that offset fits the field; the relocation is emitted
         * as for EXPR.  An absolute value too wide, a target in another load
         * segment, or an offset past the field is still refused. */
        bool fits = !cell->reloc && (value & mask) == 0;
        /* Only the one-byte direct-page field (asmiigs's only ZEXPR, ASM-75)
         * has Apple's evidence; a wider relocatable ZEXPR is refused as before. */
        if (cell->reloc && target && same_group && width == 1) {
            uint32_t placed = expr_output_address(ctx, target,
                                                  cell->relocation_value - target->assigned_addr);
            placed = reloc_apply_shift(placed, cell->relocation_shift);
            uint32_t base = fixed ? 0 : expr_output_address(ctx, expr_group_first(ctx, target), 0);
            fits = ((placed - base) & mask) == 0;
        }
        if (!fits) {
            fprintf(stderr, "error: ZEXPR ($EC) requires a %u-byte value (absolute, or "
                    "an offset in the same output segment) in segment '%s'\n",
                    (unsigned)width, seg_name);
            return false;
        }
        break;
    }
    case 0xED: { /* BEXPR: every truncated byte must match the record PC. */
        uint32_t site = expr_output_address(ctx, iseg, xr->patch_offset);
        uint32_t placed = value;
        if (target) {
            placed = expr_output_address(ctx, target,
                                         cell->relocation_value - target->assigned_addr);
            if (cell->relocation_shift != 0) {
                /* Ledger LNK-71.  ORCA Linker 2.0.3 BExpr (pass2.asm 71-76) checks
                 * loadOrg + value for a relocatable expression, and its Evaluate
                 * shifts the value relative to the load segment (Shift keeps the
                 * operand's relocatable flag): `lda #^Other` compares the segment's
                 * own bank, not the bank byte of the placed address. */
                uint32_t base = fixed ? 0 : expr_output_address(ctx, expr_group_first(ctx, target), 0);
                placed = base + reloc_apply_shift(placed - base, cell->relocation_shift);
            }
        }
        if ((cell->reloc && !target) || ((placed ^ site) & mask) != 0 ||
            (cell->reloc && !same_group && width < 3)) {
            fprintf(stderr, "error: BEXPR ($ED) %u-byte target $%08X violates "
                    "site $%08X or output-segment constraint in segment '%s'\n",
                    (unsigned)width, (unsigned)placed, (unsigned)site, seg_name);
            return false;
        }
        break;
    }
    case 0xEE: { /* RELEXPR: target - (record PC + its four-byte origin). */
        if (cell->reloc && !same_group) {
            /* The loader places each load segment independently, so no
             * displacement between two of them is knowable here. */
            fprintf(stderr, "error: RELEXPR ($EE) in segment '%s' branches to "
                    "segment '%s', which is in a different load segment\n",
                    seg_name, target ? target->source_seg->seg_name : "?");
            return false;
        }
        if (cell->relocation_shifted || (!cell->reloc && !fixed)) {
            fprintf(stderr, "error: RELEXPR ($EE) requires an unshifted target "
                    "in the same output segment (absolute targets require a fixed "
                    "binary) in segment '%s'\n", seg_name);
            return false;
        }
        if (target) {
            value = expr_output_address(ctx, target,
                                        cell->relocation_value - target->assigned_addr);
            pc = expr_output_address(ctx, iseg, xr->patch_offset);
        }
        /* Ledger ASM-65.  Bcc, BRL and PER add their displacement to the PC
         * within the program bank, so a target in another bank is reached
         * only modulo 64K: the branch lands in the wrong bank even though the
         * 16-bit displacement "fits".  A relocatable load segment cannot span
         * banks; a fixed binary can, so this is the case to refuse (the BRL
         * path below refuses it the same way). */
        if (fixed && width <= 2 &&
            ((value ^ (pc + xr->origin)) & 0xFF0000u) != 0) {
            fprintf(stderr, "error: RELEXPR ($EE) in segment '%s' is not inside "
                    "one bank ($%06X -> $%06X)\n", seg_name,
                    (unsigned)((pc + xr->origin) & 0xFFFFFFu),
                    (unsigned)(value & 0xFFFFFFu));
            return false;
        }
        uint32_t displacement = value - (pc + xr->origin);
        int32_t signed_disp = (int32_t)displacement;
        /* ORCA allows BRL to wrap within its program bank. Its analogous
         * three-byte form permits either sign extension of omitted bytes. */
        if ((width == 1 && (signed_disp < -128 || signed_disp > 127)) ||
            (width == 2 && (signed_disp < -65536 || signed_disp > 65535)) ||
            (width == 3 && (signed_disp < -16777216 || signed_disp > 16777215))) {
            fprintf(stderr, "error: RELEXPR ($EE) displacement %ld out of "
                    "%u-byte range in segment '%s'\n", (long)signed_disp,
                    (unsigned)width, seg_name);
            return false;
        }
        cell->value = (int32_t)displacement;
        cell->reloc = 0;  /* common output load base has cancelled */
        break;
    }
    default:
        break;
    }
    return true;
}

/* R1 hardening: a patch site [offset, offset+size) must lie wholly inside the
 * segment data buffer.  The OMF offset is a 32-bit value and size a small byte;
 * computing "offset + size <= data_len" in 32-bit unsigned WRAPS for offsets
 * near 0xFFFFFFFF, letting a crafted .omf bypass the guard and write far past
 * the (<64 KB) heap buffer.  Do the arithmetic in size_t (64-bit) so the sum
 * cannot wrap below data_len, and reject offset > data_len up front. */
static inline bool reloc_site_in_bounds(uint32_t offset, uint8_t size,
                                        size_t data_len) {
    size_t off = (size_t)offset;
    if (off > data_len) return false;
    return (data_len - off) >= (size_t)size;
}

/* R13: the OMF shift is a signed byte read raw from foreign input. Applying it
 * as `target_addr << rshift` (or `>> -rshift`) is UB when |rshift| >= 32 (shift
 * count >= the 32-bit operand width). Clamp the shift to a safe range so an
 * attacker-controlled shift byte cannot trigger UB / emit silently-wrong bytes:
 * any out-of-range shift saturates the result to 0 (no meaningful 32-bit value
 * survives a >=32-bit shift anyway). Mirrors relocation.c's range check. */
static inline uint32_t reloc_apply_shift(uint32_t value, int8_t rshift) {
    if (rshift >= 0) {
        return (rshift < 32) ? (value << rshift) : 0u;
    }
    int s = -(int)rshift;
    return (s < 32) ? (value >> s) : 0u;
}

/* Ledger LNK-52.  GSOS61-36 read a 2-byte fixup whose preceding byte is $82
 * as a BRL displacement: asmiigs wrote a cross-segment BRL as a 2-byte
 * INTERSEG (or extern reference) on its operand.  Since ASM-156 it writes a
 * RELEXPR naming the target, as MPW AsmIIGS does, so a 2-byte INTERSEG is an
 * address whatever byte precedes it.  The sniff misread Apple's HFS.FST
 * table (`DC.W i_devname+offset2+terminate_flag` = $8219, then `DC.W
 * ih_ref_num`): it wrote a displacement and dropped the relocation. */

static bool link_same_load_segment(const link_context_t *ctx,
                                  const link_input_segment_t *src,
                                  const link_input_segment_t *dst) {
    if (!src || !dst) return false;
    if (ctx->options.load_seg_count <= 0) return true;
    return src->load_seg_index == dst->load_seg_index;
}

static int process_relocations(link_context_t *ctx) {
    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *iseg = &ctx->segments[i];
        liblink_segment_t *seg = iseg->source_seg;
        uint32_t seg_addr = iseg->assigned_addr;

        /* Process intra-segment relocations */
        for (size_t r = 0; r < seg->reloc_count; r++) {
            liblink_reloc_t *reloc = &seg->relocs[r];
            uint32_t target_addr = seg_addr + reloc->value;
            uint32_t patch_offset = reloc->offset;

            /* Apply relocation to data.  The OMF shift is a SIGNED byte (R1)
             * (positive = left, negative = right by |shift|); apply it
             * consistently across all widths.  Previously the 2/3/4-byte cases
             * ignored the shift entirely (only the 1-byte case shifted), so a
             * high-word patch with a non-zero shift was written wrong.  For
             * Rosetta-emitted OMF (shift == 0) this is a no-op. */
            if (reloc_site_in_bounds(patch_offset, reloc->size, seg->data_len)) {
                int8_t rshift = (int8_t)reloc->shift;
                uint32_t shifted = reloc_apply_shift(target_addr, rshift);  /* R13 */
                switch (reloc->size) {
                    case 1:
                        if (reloc->shift == 0) {
                            seg->data[patch_offset] = compute_dp_offset(target_addr, iseg);
                        } else {
                            seg->data[patch_offset] = (uint8_t)(shifted & 0xFF);
                        }
                        break;
                    case 2:
                        liblink_write_u16_le(seg->data + patch_offset, (uint16_t)(shifted & 0xFFFF));
                        break;
                    case 3:
                        liblink_write_u24_le(seg->data + patch_offset, shifted & 0xFFFFFF);
                        break;
                    case 4:
                        liblink_write_u32_le(seg->data + patch_offset, shifted);
                        break;
                }
            }
        }

        /* Process inter-segment relocations (Iteration 48: O(1) lookup) */
        for (size_t r = 0; r < seg->interseg_count; r++) {
            liblink_interseg_t *is = &seg->intersegs[r];

            /* Find target segment using lookup table */
            uint32_t target_addr = 0;
            link_input_segment_t *target_seg = find_segment_by_num(ctx, is->seg_num);
            char dropped_name[64] = "";
            if (!target_seg) {
                /* Ledger LNK-45: into a selector-dropped segment, bind by name
                 * and rewrite the record so the output relocation agrees. */
                uint32_t new_off = 0, abs_value = 0;
                bool abs = false;
                link_input_segment_t *t = link_resolve_dropped(ctx, iseg, is->seg_num, is->seg_offset,
                                                               &new_off, &abs, &abs_value,
                                                               dropped_name, sizeof(dropped_name));
                if (t) {
                    is->seg_num = t->source_seg->seg_num;
                    is->seg_offset = new_off;
                    target_seg = t;
                } else if (abs) {
                    /* An absolute name: write its value, keep no relocation. */
                    if (reloc_site_in_bounds(is->offset, is->size, seg->data_len)) {
                        uint32_t v = reloc_apply_shift(abs_value, (int8_t)is->shift);
                        for (uint8_t b = 0; b < is->size && b < 4; b++)
                            seg->data[is->offset + b] = (uint8_t)(v >> (8 * b));
                    }
                    is->size = 0;
                    continue;
                }
            }
            if (target_seg) {
                target_addr = target_seg->assigned_addr + is->seg_offset;
            } else if (dropped_name[0]) {
                fprintf(stderr, "error: INTERSEG relocation into '%s', whose segment an obj(SEG) selector "
                        "dropped, and no linked object defines it\n", dropped_name);
                {
                    const char *allow = getenv("LINK_ALLOW_UNRESOLVED");
                    if (!(allow && *allow && *allow != '0')) ctx->error_count++;
                }
                continue;
            } else {
                fprintf(stderr, "error: INTERSEG relocation references unknown segment %u, skipping\n",
                        (unsigned)is->seg_num);
                /* A dropped reloc is a wrong byte in the shipped image.
                 * BUGFIX 2026-07-22: was counted only under opt-IN
                 * LINK_FAIL_ON_RELOC, so a corrupted image linked "successfully"
                 * (exit 0). Now a hard error by default, matching the unresolved
                 * -external site; LINK_ALLOW_UNRESOLVED=1 downgrades + forces
                 * output. Message promoted warning -> error to match. */
                {
                    const char *allow = getenv("LINK_ALLOW_UNRESOLVED");
                    if (!(allow && *allow && *allow != '0')) ctx->error_count++;
                }
                continue;
            }

            uint32_t patch_offset = is->offset;
            if (reloc_site_in_bounds(patch_offset, is->size, seg->data_len)) {  /* R1 */
                /* The OMF shift is a SIGNED byte (positive = left, negative =
                 * right by |shift|).  Mirror the intra-seg path: branch on the
                 * sign instead of treating the byte as an unsigned right-shift
                 * count.  $1A-$25 SUPER intersegs carry shift==-16 (bank byte). */
                int8_t isshift = (int8_t)is->shift;
                uint32_t shifted = reloc_apply_shift(target_addr, isshift);  /* R13 */
                switch (is->size) {
                    case 1:
                        if (is->shift == 0) {
                            seg->data[patch_offset] = compute_dp_offset(target_addr, target_seg);
                        } else {
                            seg->data[patch_offset] = (uint8_t)(shifted & 0xFF);
                        }
                        break;
                    case 2:
                        liblink_write_u16_le(seg->data + patch_offset,
                                    (uint16_t)(shifted & 0xFFFF));
                        break;
                    case 3:
                        liblink_write_u24_le(seg->data + patch_offset,
                                    shifted & 0xFFFFFF);
                        break;
                    case 4:
                        liblink_write_u32_le(seg->data + patch_offset, shifted);
                        break;
                }
            }
        }

        /* Process external references (imported symbol resolution) */
        for (size_t r = 0; r < seg->extern_ref_count; r++) {
            liblink_extern_ref_t *ref = &seg->extern_refs[r];

            /* Look up symbol in global table; else a segment name (LNK-68) */
            link_ref_target_t tgt;
            if (!link_extern_target(ctx, iseg, ref->name, ref->offset, &tgt)) {
                fprintf(stderr, "error: unresolved external symbol '%s' at offset 0x%X in segment\n",
                        ref->name, ref->offset);
                link_note_using_miss(ctx, iseg, ref->name);   /* LNK-72 */
                /* An unresolved external is a hard error: the image is broken.
                 * BUGFIX 2026-07-22: this was counted only under an opt-IN env
                 * (LINK_FAIL_ON_RELOC), so by default the linker printed
                 * "error:" yet exited 0 and wrote a broken OMF -- any build
                 * script running `linkiigs && next` proceeded on a bad binary.
                 * Now fail by default; LINK_ALLOW_UNRESOLVED=1 downgrades to a
                 * warning and forces partial output (the BRK #$FF trap below
                 * makes calling the unresolved site fault cleanly). */
                {
                    const char *allow = getenv("LINK_ALLOW_UNRESOLVED");
                    if (!(allow && *allow && *allow != '0')) ctx->error_count++;
                }
                /* Write BRK #$FF (trap sentinel) at the patch site so that
                 * calling unresolved code causes an immediate, diagnosable
                 * fault rather than a silent jump to garbage.  BRK signature
                 * $FF distinguishes from syscall BRK #$00. */
                uint32_t trap_off = ref->offset;
                if (trap_off < seg->data_len)
                    seg->data[trap_off] = 0x00;         /* BRK opcode */
                if (trap_off + 1 < seg->data_len)
                    seg->data[trap_off + 1] = 0xFF;     /* signature: unresolved */
                continue;
            }

            /* sym->value is already the symbol's ABSOLUTE address: the
             * post-placement pass above (sym->value += iseg->assigned_addr) folds
             * the defining segment's placed address into it. So use it directly —
             * do NOT add assigned_addr again (that double-counts). sym_seg is still
             * needed for the DP-base check in the size-1 shift==0 case. */
            link_input_segment_t *sym_seg = tgt.is_absolute ? NULL : tgt.tseg;
            uint32_t target_addr = tgt.value;
            uint32_t patch_offset = ref->offset;
            if (reloc_site_in_bounds(patch_offset, ref->size, seg->data_len)) {  /* R1 */
                /* OMF shift is a SIGNED byte; mirror the intra-seg/interseg
                 * signed-branch instead of an unsigned right-shift. */
                int8_t rfshift = (int8_t)ref->shift;
                uint32_t shifted = reloc_apply_shift(target_addr, rfshift);  /* R13 */
                switch (ref->size) {
                    case 1:
                        if (ref->shift == 0) {
                            seg->data[patch_offset] = compute_dp_offset(target_addr, sym_seg);
                        } else {
                            seg->data[patch_offset] = (uint8_t)(shifted & 0xFF);
                        }
                        break;
                    case 2:
                        liblink_write_u16_le(seg->data + patch_offset,
                                    (uint16_t)(shifted & 0xFFFF));
                        break;
                    case 3:
                        liblink_write_u24_le(seg->data + patch_offset,
                                    shifted & 0xFFFFFF);
                        break;
                    case 4:
                        liblink_write_u32_le(seg->data + patch_offset, shifted);
                        break;
                }
            }
        }

        /* I-EXPR: deferred general-expression apply pass.  Ledger LNK-67: always
         * on; ROSETTA_EVAL_EXPR=0, which left placeholder zeros, is gone. */
        {
            for (size_t r = 0; r < seg->expr_ref_count; r++) {
                liblink_expr_ref_t *xr = &seg->expr_refs[r];
                uint32_t patch_offset = xr->patch_offset;
                if (!reloc_site_in_bounds(patch_offset, xr->op_size, seg->data_len)) {
                    fprintf(stderr, "error: OMF expression patch lies outside segment '%s'\n",
                            seg->seg_name);
                    ctx->error_count++;
                    continue;
                }

                expr_env_ud_t eud = {
                    .ctx      = ctx,
                    .iseg     = iseg,
                    .pc       = seg_addr + patch_offset,
                    .seg_base = seg_addr,
                };
                omf_expr_env_t env = {
                    .ud               = &eud,
                    .resolve_symbol   = expr_resolve_cb,
                    .get_pc           = expr_get_pc_cb,
                    .get_segdisp_base = expr_get_segbase_cb,
                    .segments_share_layout = expr_segments_share_layout_cb,
                    .resolve_attribute = expr_attr_cb,   /* LNK-73 */
                };
                omf_expr_cell_t cell;
                int st = omf_expr_eval_in_segment(xr->expr_bytes, xr->expr_len,
                                                  &env, seg->seg_num, &cell);
                if (st == OMF_EXPR_ERR_UNDEFINED && eud.undefined[0]) {
                    /* LNK-18: name it, as the EXPR import path does. */
                    fprintf(stderr, "Error: Undefined symbol '%s' (expression "
                            "record $%02X at offset 0x%X in segment '%s')\n",
                            eud.undefined, xr->record_type, patch_offset,
                            seg->seg_name);
                    link_note_using_miss(ctx, iseg, eud.undefined);   /* LNK-72 */
                    ctx->error_count++;
                    continue;
                }
                if (st != OMF_EXPR_OK) {
                    /* Fail loud: leave the placeholder zeros and report (the
                     * link fails). status<0 distinguishes the cause. */
                    fprintf(stderr, "error: unresolved/invalid OMF expression "
                            "record $%02X (status %d) at offset 0x%X in segment "
                            "'%s'\n", xr->record_type, st, patch_offset,
                            seg->seg_name);
                    ctx->error_count++;
                    continue;
                }
                if (!expr_semantic_check(ctx, iseg, xr, &cell, eud.pc)) {
                    ctx->error_count++;
                    continue;
                }

                /* If the result is a single relocatable symbol, emit a load-time
                 * reloc so the System Loader fixes the bank byte (mirrors the
                 * resolved-extern path at :3408). Otherwise write the absolute
                 * value through the existing signed size-1/2/3/4 writer. */
                if (cell.reloc) {
                    /* The evaluator retains the address before its selector
                     * shift. Relocations are relative to the defining input
                     * segment here; output layout later rebases that segment.
                     * Subtracting the global link base from the already shifted
                     * value loses carries and breaks independently loaded groups. */
                    link_input_segment_t *target = cell.seg_known
                        ? find_segment_by_num(ctx, cell.seg_num) : iseg;
                    if (!target) {
                        fprintf(stderr, "error: OMF expression references unknown segment %u "
                                "(record $%02X at offset 0x%X in segment '%s')\n",
                                (unsigned)cell.seg_num, xr->record_type, patch_offset,
                                seg->seg_name);
                        ctx->error_count++;
                        continue;
                    }
                    uint32_t target_offset = cell.relocation_value - target->assigned_addr;
                    bool added = target == iseg
                        ? liblink_segment_add_reloc(seg, xr->op_size,
                              (uint8_t)cell.relocation_shift, patch_offset, target_offset)
                        : liblink_segment_add_interseg(seg, xr->op_size,
                              (uint8_t)cell.relocation_shift, patch_offset, 1,
                              target->source_seg->seg_num, target_offset);
                    if (!added) {
                        fprintf(stderr, "error: cannot retain OMF expression relocation\n");
                        ctx->error_count++;
                        continue;
                    }
                }
                uint32_t v = (uint32_t)cell.value;
                switch (xr->op_size) {
                    case 1: seg->data[patch_offset] = (uint8_t)(v & 0xFF); break;
                    case 2: liblink_write_u16_le(seg->data + patch_offset, (uint16_t)(v & 0xFFFF)); break;
                    case 3: liblink_write_u24_le(seg->data + patch_offset, v & 0xFFFFFF); break;
                    case 4: liblink_write_u32_le(seg->data + patch_offset, v); break;
                    default: break;
                }
            }
        }
    }

    return 0;
}

/*===========================================================================
 * Binary Output (Direct from Input Segments)
 *===========================================================================*/

/**
 * Write flat binary output directly from input segments.
 * Each segment is placed at its assigned address.
 * For ROM generation, this preserves segment separation.
 */
static int write_binary_from_input_segments(link_context_t *ctx, const char *path) {
    if (!ctx || !path || ctx->segment_count == 0) return -1;

    /* Find address range across all segments with actual data */
    uint32_t min_addr = UINT32_MAX;
    uint32_t max_addr = 0;
    bool has_data = false;

    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *iseg = &ctx->segments[i];
        liblink_segment_t *seg = iseg->source_seg;

        /* Skip segments with no data */
        if (!seg || segment_extent(seg) == 0) continue;

        uint32_t seg_start = iseg->assigned_addr;
        uint32_t seg_end = seg_start + segment_extent(seg);

        if (seg_start < min_addr) min_addr = seg_start;
        if (seg_end > max_addr) max_addr = seg_end;
        has_data = true;
    }

    if (!has_data || min_addr >= max_addr) {
        fprintf(stderr, "Error: No data to write\n");
        return -1;
    }

    /* ROM mode: output from address 0 with specified size and fill byte */
    uint32_t output_base = 0;
    size_t total_size;
    uint8_t fill_byte = 0x00;

    if (ctx->options.rom_mode) {
        output_base = 0;
        /* Use rom_size if specified, otherwise use highest address */
        if (ctx->options.rom_size > 0) {
            total_size = ctx->options.rom_size;
            /* A ROM smaller than the program used to be written anyway, each
             * overflowing segment truncated (reported only under --verbose) and
             * a segment placed wholly past the end dropped.  Refuse instead:
             * an image missing part of its code looks finished. */
            if (max_addr > total_size) {
                for (size_t i = 0; i < ctx->segment_count; i++) {
                    link_input_segment_t *iseg = &ctx->segments[i];
                    liblink_segment_t *seg = iseg->source_seg;
                    if (!seg || segment_extent(seg) == 0) continue;
                    uint32_t seg_end = iseg->assigned_addr + segment_extent(seg);
                    if (seg_end > total_size) {
                        fprintf(stderr,
                                "Error: segment '%s' occupies $%06X-$%06X, past the end of the "
                                "%zu-byte ROM (--rom-size); no output written\n",
                                seg->seg_name, iseg->assigned_addr, seg_end - 1, total_size);
                        break;
                    }
                }
                return -1;
            }
        } else {
            total_size = max_addr;
        }
        fill_byte = ctx->options.rom_fill;

        if (ctx->options.verbose) {
            printf("ROM output: $%06X - $%06zX (%zu bytes, fill=$%02X)\n",
                   output_base, total_size - 1, total_size, fill_byte);
        }
    } else {
        /* Normal mode: output from min_addr to max_addr */
        output_base = min_addr;
        total_size = max_addr - min_addr;

        if (ctx->options.verbose) {
            printf("Binary output: $%06X - $%06X (%zu bytes)\n",
                   min_addr, max_addr - 1, total_size);
        }
    }

    uint8_t *buffer = malloc(total_size);
    if (!buffer) {
        fprintf(stderr, "Error: Out of memory for binary output (%zu bytes)\n", total_size);
        return -1;
    }

    /* Fill buffer with fill byte */
    memset(buffer, fill_byte, total_size);

    /* Copy each segment's data to its proper location */
    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *iseg = &ctx->segments[i];
        liblink_segment_t *seg = iseg->source_seg;

        if (!seg || seg->data_len == 0) continue;

        uint32_t offset = iseg->assigned_addr - output_base;

        /* The image is sized to cover every segment (checked above for an
         * explicit --rom-size), so overflow here is an internal inconsistency:
         * fail rather than truncate. */
        if (offset + seg->data_len > total_size) {
            fprintf(stderr, "Error: segment '%s' at $%06X extends beyond the %zu-byte output; "
                    "no output written\n", seg->seg_name, iseg->assigned_addr, total_size);
            free(buffer);
            return -1;
        }
        memcpy(buffer + offset, seg->data, seg->data_len);

        if (ctx->options.verbose) {
            printf("  %s: offset $%06X, %zu bytes\n",
                   seg->seg_name, offset, seg->data_len);
        }
    }

    /* Write to file */
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        free(buffer);
        fprintf(stderr, "Error: Cannot create file: %s\n", path);
        return -1;
    }

    size_t written = fwrite(buffer, 1, total_size, fp);
    fclose(fp);
    free(buffer);

    if (written != total_size) {
        fprintf(stderr, "Error: Write error: wrote %zu of %zu bytes\n", written, total_size);
        return -1;
    }

    return 0;
}

/*===========================================================================
 * IIX Output (WozIX Executable Format)
 *===========================================================================*/

/**
 * IIX header (32 bytes):
 *   $00: ix_magic      (2) — $A258
 *   $02: ix_version    (1) — 1
 *   $03: ix_flags      (1) — IX_RELOC=1 if relocations present
 *   $04: ix_code_off   (2) — offset to code section (always 32)
 *   $06: ix_code_size  (2) — code section size in bytes
 *   $08: ix_data_off   (2) — offset to data section
 *   $0A: ix_data_size  (2) — data section size in bytes
 *   $0C: ix_bss_size   (2) — BSS size (zero-filled, not in file)
 *   $0E: ix_entry      (2) — entry point offset within code
 *   $10: ix_stack_size (2) — suggested stack size (default 4096)
 *   $12: ix_reloc_off  (2) — offset to relocation table
 *   $14: ix_reloc_count(2) — number of relocation entries
 *   $16: ix_symtab_off (2) — offset to symbol table (0 if none)
 *   $18: ix_symtab_count(2) — symbol count (0 if none)
 *   $1A: reserved      (6)
 */

#define IIX_MAGIC       0xA258
#define IIX_VERSION     1
#define IIX_HDR_SIZE    32
#define IIX_FLAG_RELOC  0x01

static int write_iix_from_input_segments(link_context_t *ctx, const char *path) {
    if (!ctx || !path || ctx->segment_count == 0) return -1;

    /* Separate segments into code and data by kind.
     * Code = KIND_CODE (0x0000), Data = KIND_DATA (0x0001).
     * Everything else goes into code. */
    uint32_t code_start = UINT32_MAX, code_end = 0;
    uint32_t data_start = UINT32_MAX, data_end = 0;

    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *iseg = &ctx->segments[i];
        liblink_segment_t *seg = iseg->source_seg;
        if (!seg || segment_extent(seg) == 0) continue;

        uint32_t s = iseg->assigned_addr;
        uint32_t e = s + segment_extent(seg);

        if ((seg->kind & 0x001F) == LIBLINK_KIND_DATA) {
            if (s < data_start) data_start = s;
            if (e > data_end) data_end = e;
        } else {
            if (s < code_start) code_start = s;
            if (e > code_end) code_end = e;
        }
    }

    /* If no explicit data segments, everything is code */
    bool has_code = (code_start < code_end);
    bool has_data = (data_start < data_end);

    if (!has_code && !has_data) {
        fprintf(stderr, "Error: No code or data segments for IIX output\n");
        return -1;
    }

    /* If no code but has data, treat data as code */
    if (!has_code) {
        code_start = data_start;
        code_end = data_end;
        data_start = data_end = 0;
        has_data = false;
    }

    uint32_t base_addr = code_start;  /* Lowest code address = load base */
    uint32_t code_size = code_end - code_start;
    uint32_t data_size = has_data ? (data_end - data_start) : 0;

    /* IIX header uses 16-bit size/offset fields; reject programs that
     * would silently truncate on write. */
    if (code_size > 0xFFFFu || data_size > 0xFFFFu ||
        (uint32_t)IIX_HDR_SIZE + code_size + data_size > 0xFFFFu) {
        fprintf(stderr,
            "Error: IIX output too large (code=%u data=%u, 16-bit format limit)\n",
            code_size, data_size);
        return -1;
    }

    /* Allocate flat buffers */
    uint8_t *code_buf = calloc(1, code_size);
    uint8_t *data_buf = has_data ? calloc(1, data_size) : NULL;
    if (!code_buf || (has_data && !data_buf)) {
        free(code_buf);
        free(data_buf);
        return -1;
    }

    /* Collect relocations (offsets within code+data that need patching) */
    uint16_t *relocs = NULL;
    size_t reloc_count = 0;
    size_t reloc_cap = 0;

    /* Copy segment data into flat buffers and collect relocations */
    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *iseg = &ctx->segments[i];
        liblink_segment_t *seg = iseg->source_seg;
        if (!seg || seg->data_len == 0) continue;

        bool is_data_seg = ((seg->kind & 0x001F) == LIBLINK_KIND_DATA);
        uint32_t seg_base = iseg->assigned_addr;

        if (is_data_seg && has_data) {
            uint32_t off = seg_base - data_start;
            if (off + seg->data_len <= data_size) {
                memcpy(data_buf + off, seg->data, seg->data_len);
            }
        } else {
            uint32_t off = seg_base - code_start;
            if (off + seg->data_len <= code_size) {
                memcpy(code_buf + off, seg->data, seg->data_len);
            }
        }

        /* Collect relocation entries from this segment */
        uint32_t seg_offset_in_output = seg_base - base_addr;
        if (is_data_seg && has_data) {
            seg_offset_in_output = code_size + (seg_base - data_start);
        }

        for (size_t r = 0; r < seg->reloc_count; r++) {
            uint32_t reloc_off_full = seg_offset_in_output + seg->relocs[r].offset;
            if (reloc_off_full > 0xFFFFu) {
                fprintf(stderr,
                    "Error: IIX reloc offset $%X exceeds 16-bit range (segment %s)\n",
                    reloc_off_full, seg->seg_name[0] ? seg->seg_name : "<anon>");
                free(code_buf); free(data_buf); free(relocs);
                return -1;
            }
            uint16_t reloc_off = (uint16_t)reloc_off_full;
            /* Grow array if needed */
            if (reloc_count >= reloc_cap) {
                size_t new_cap = reloc_cap ? reloc_cap * 2 : 256;
                uint16_t *tmp = realloc(relocs, new_cap * sizeof(uint16_t));
                if (!tmp) {
                    fprintf(stderr, "Error: Out of memory growing IIX reloc table\n");
                    free(code_buf); free(data_buf); free(relocs);
                    return -1;
                }
                relocs = tmp;
                reloc_cap = new_cap;
            }
            relocs[reloc_count++] = reloc_off;
        }
    }

    /* Find entry point relative to code base.
     * Look for common entry symbols; default to 0 (start of code). */
    uint16_t entry_offset = 0;
    static const char *entry_names[] = { "_start", "start", "_main", "main", NULL };
    for (const char **ep = entry_names; *ep; ep++) {
        for (size_t i = 0; i < ctx->symbol_count; i++) {
            if (ctx->symbols[i].exported &&
                liblink_strcasecmp(ctx->symbols[i].name, *ep) == 0) {
                entry_offset = (uint16_t)(ctx->symbols[i].value - base_addr);
                goto found_entry;
            }
        }
    }
    found_entry: ;

    /* Build header */
    uint8_t header[IIX_HDR_SIZE];
    memset(header, 0, sizeof(header));

    uint16_t code_off = IIX_HDR_SIZE;
    uint16_t data_off = IIX_HDR_SIZE + (uint16_t)code_size;
    uint16_t reloc_off_val = data_off + (uint16_t)data_size;

    header[0] = IIX_MAGIC & 0xFF;
    header[1] = (IIX_MAGIC >> 8) & 0xFF;
    header[2] = IIX_VERSION;
    header[3] = (reloc_count > 0) ? IIX_FLAG_RELOC : 0;
    header[4] = code_off & 0xFF;           header[5] = (code_off >> 8) & 0xFF;
    header[6] = code_size & 0xFF;          header[7] = (code_size >> 8) & 0xFF;
    header[8] = data_off & 0xFF;           header[9] = (data_off >> 8) & 0xFF;
    header[10] = data_size & 0xFF;         header[11] = (data_size >> 8) & 0xFF;
    header[12] = 0; header[13] = 0;        /* bss_size = 0 for now */
    header[14] = entry_offset & 0xFF;      header[15] = (entry_offset >> 8) & 0xFF;
    header[16] = 0x00; header[17] = 0x10;  /* stack_size = 4096 */
    header[18] = reloc_off_val & 0xFF;     header[19] = (reloc_off_val >> 8) & 0xFF;
    header[20] = reloc_count & 0xFF;       header[21] = (reloc_count >> 8) & 0xFF;
    /* symtab_off and symtab_count = 0 (bytes 22-25) */

    /* Write output */
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        free(code_buf); free(data_buf); free(relocs);
        fprintf(stderr, "Error: Cannot create IIX file: %s\n", path);
        return -1;
    }

    fwrite(header, 1, IIX_HDR_SIZE, fp);
    fwrite(code_buf, 1, code_size, fp);
    if (has_data && data_buf) {
        fwrite(data_buf, 1, data_size, fp);
    }
    if (reloc_count > 0 && relocs) {
        /* Write relocation table as array of little-endian 16-bit offsets */
        for (size_t i = 0; i < reloc_count; i++) {
            uint8_t lo = relocs[i] & 0xFF;
            uint8_t hi = (relocs[i] >> 8) & 0xFF;
            fwrite(&lo, 1, 1, fp);
            fwrite(&hi, 1, 1, fp);
        }
    }

    fclose(fp);
    free(code_buf);
    free(data_buf);
    free(relocs);

    if (ctx->options.verbose) {
        printf("IIX output: code=%u bytes, data=%u bytes, %zu relocs, entry=$%04X\n",
               code_size, data_size, reloc_count, entry_offset);
    }

    return 0;
}

/*===========================================================================
 * Output Generation
 *===========================================================================*/

/* ORCA-Link-compatible multi-named-segment output (-lseg / obj(SYMS)): emit one OMF load
 * segment per -lseg group (with its declared 16-bit KIND), packing each group's
 * input segments densely from offset 0, and routing each relocation as a cRELOC
 * (target lands in the SAME load segment) or an INTERSEG (target lands in a
 * DIFFERENT load segment, file_num 1 = this load file's segment N). Gated on
 * boot-identity, not byte-identity (the goldens are ExpressLoad-wrapped). */
/* ASM-FIX-004: one ~JumpTable entry = a (dynamic-load-seg index, offset-in-seg) pair.
 * One entry per DISTINCT (seg,offset) entry point; multiple call sites share it. */
typedef struct { int tk; uint32_t off; } link_jt_entry_t;
static int link_jt_find(const link_jt_entry_t *jt, int n, int tk, uint32_t off) {
    for (int e = 0; e < n; e++) if (jt[e].tk == tk && jt[e].off == off) return e;
    return -1;
}

/* Ledger LNK-47: a candidate entry and the site that references it.  Entries
 * are numbered in reference order within each input segment, whichever record
 * list (interseg or extern) holds the reference -- Finder FinderShutDown:
 * `lda finderVersionHandle+2` / `lda finderVersionHandle` take entries 1, 2. */
typedef struct { uint32_t site; uint32_t seq; int tk; uint32_t off; } link_jt_cand_t;

/* Ledger LNK-46: see the call in link_execute. */
static bool link_seg_is_bankrel0(const liblink_segment_t *s) {
    return s && (s->kind_attr & LIBLINK_ATTR_BANK_RELATIVE) && (s->org & 0xFFFF) == 0;
}
static void link_drop_bankrel_reloc16(liblink_omf_file_t *out) {
    for (size_t i = 0; i < out->segment_count; i++) {
        liblink_segment_t *s = out->segments[i];
        if (!s) continue;
        if (link_seg_is_bankrel0(s)) {
            size_t k = 0;
            for (size_t r = 0; r < s->reloc_count; r++)
                if (!(s->relocs[r].size == 2 && s->relocs[r].shift == 0))
                    s->relocs[k++] = s->relocs[r];
            s->reloc_count = k;
        }
        size_t k = 0;
        for (size_t r = 0; r < s->interseg_count; r++) {
            const liblink_interseg_t *is = &s->intersegs[r];
            bool drop = false;
            if (is->size == 2 && is->shift == 0)
                for (size_t t = 0; t < out->segment_count; t++)
                    if (out->segments[t] && out->segments[t]->seg_num == is->seg_num) {
                        drop = link_seg_is_bankrel0(out->segments[t]);
                        break;
                    }
            if (!drop) s->intersegs[k++] = s->intersegs[r];
        }
        s->interseg_count = k;
    }
}
static int link_jt_cand_cmp(const void *a, const void *b) {
    const link_jt_cand_t *x = (const link_jt_cand_t *)a, *y = (const link_jt_cand_t *)b;
    if (x->site != y->site) return x->site < y->site ? -1 : 1;
    return x->seq < y->seq ? -1 : x->seq > y->seq ? 1 : 0;
}

/* GSOS61-43.  process_relocations wrote the link-wide assigned address
 * into the field.  Each -lseg is its own load segment, and a consumer
 * that honors -org adds that segment's ORG to a segment-relative field.
 * Put the cRELOC value back.  A DP byte (size 1) and a shifted bank byte
 * are different operations and stay as process_relocations left them. */
static void link_restore_relative_patch(liblink_segment_t *out, uint32_t offset,
                                        uint8_t size, uint8_t shift, uint32_t value) {
    if (shift != 0 || size < 2 || size > 4) return;
    if (!reloc_site_in_bounds(offset, size, out->data_len)) return;
    if (size == 2)
        liblink_write_u16_le(out->data + offset, (uint16_t)(value & 0xFFFF));
    else if (size == 3)
        liblink_write_u24_le(out->data + offset, value & 0xFFFFFF);
    else
        liblink_write_u32_le(out->data + offset, value);
}

static bool link_segment_places_nothing(const liblink_segment_t *s);

/* Ledger LNK-48.  For the kind, a segment whose only content is equates
 * (GEQU: absolute symbols) places nothing either.  asmiigs writes a file's
 * `export name:equ` in the implicit ~MAIN; the AppleShare FST's header.o
 * leads with one (max_cmd, max_sys), and it gave main $0000 where Apple's
 * APPLESHARE.FST has $4000, the kind of the first PROC. */
static bool link_segment_places_no_bytes(const liblink_segment_t *s) {
    if (!s) return false;
    if (link_segment_places_nothing(s)) return true;
    if (s->data_len != 0 || s->length != 0 || s->resspc != 0 ||
        s->reloc_count != 0 || s->interseg_count != 0)
        return false;
    for (size_t k = 0; k < s->symbol_count; k++)
        if (!s->symbols[k].is_absolute) return false;
    return true;
}

/* Ledger LNK-28.  A load segment given no KIND takes the attribute byte of
 * its first input segment that places bytes (an empty implicit ~MAIN does
 * not count, as in LNK-27).  MPW LinkIIGS: Apple's Applesoft.rel and the
 * GENERAL/PRINTER/RAM rCDEVCode segments are $4000, from AsmIIGS PROC
 * inputs; SLOTS ($0000) has Pascal-derived inputs.  The segment type (low
 * byte) stays as it was. load_seg < 0 means every input.
 *
 * Ledger LNK-65.  The whole KIND, segment type included, of the first module
 * in input order, even one that places no bytes.  GS.OS DOS3.3.FST opens with
 * the param.records data modules (`get_file_info0 record`, equates only,
 * KIND $4001 by ASM-172), and Apple's Disk_3 DOS3.3.FST `main` is $4001.
 * Only asmiigs's implicit ~MAIN, which is not an MPW module, is skipped when
 * it places no bytes (LNK-27, LNK-48). */
static bool link_kind_skips(const liblink_segment_t *s) {
    return s && strcmp(s->seg_name, "~MAIN") == 0 && link_segment_places_no_bytes(s);
}

static void link_inherit_kind_attrs(link_context_t *ctx, liblink_segment_t *out, int load_seg) {
    const link_input_segment_t *first = NULL;
    for (size_t i = 0; i < ctx->segment_count; i++) {
        const link_input_segment_t *c = &ctx->segments[i];
        if (load_seg >= 0 && c->load_seg_index != load_seg) continue;
        if (link_kind_skips(c->source_seg)) continue;   /* LNK-48, LNK-65 */
        if (!first || c->orig_index < first->orig_index) first = c;
    }
    if (!first) return;
    out->kind = first->source_seg->kind;   /* LNK-65: type and attributes */
    out->kind_attr = out->kind;
}

/* Ledger LNK-49.  A load segment's ALIGN is the largest ALIGN of its input
 * segments.  Apple's APPLEDISK5.25 (GS.OS AppleDisk5.25.src, `rdadr16 PROC align
 * 256`) has ALIGN $100 on `main`, in its header and its ~ExpressLoad copy, so the
 * loader keeps the pages the modules were placed on. */
static void link_inherit_align(link_context_t *ctx, liblink_segment_t *out, int load_seg) {
    for (size_t i = 0; i < ctx->segment_count; i++) {
        const link_input_segment_t *c = &ctx->segments[i];
        if (load_seg >= 0 && c->load_seg_index != load_seg) continue;
        if (c->source_seg->align > out->align)
            out->align = c->source_seg->align;
    }
}

static int generate_output_multiseg(link_context_t *ctx) {
    int N = ctx->options.load_seg_count;
    liblink_segment_t **out_segs =
        (liblink_segment_t **)calloc((size_t)N, sizeof(liblink_segment_t *));
    if (!out_segs) return -1;
    for (int k = 0; k < N; k++) {
        out_segs[k] = liblink_omf_add_segment(ctx->output,
                          ctx->options.load_segs[k].name, ctx->options.load_segs[k].kind);
        if (!out_segs[k]) { free(out_segs); return -1; }
        /* GSOS61-43.  `-org` records where this load segment is placed
         * (P8, ram.n, the ROM banks).  Relocation values stay
         * segment-relative; the consumer adds ORG once.  No `-org` keeps
         * the relocatable ORG of 0. */
        out_segs[k]->org = ctx->options.load_segs[k].org_set
            ? ctx->options.load_segs[k].org : 0;
        if (!ctx->options.load_segs[k].kind_set)
            link_inherit_kind_attrs(ctx, out_segs[k], k);   /* LNK-28 */
        link_inherit_align(ctx, out_segs[k], k);            /* LNK-49 */
    }

    /* Pass 1: pack each group's data densely from 0; record each input's out_offset. */
    for (int k = 0; k < N; k++) {
        uint32_t off = 0, used = 0;   /* used: end of the last input with bytes */
        link_group_layout_t lay = { false, 0 };
        for (size_t i = 0; i < ctx->segment_count; i++) {
            link_input_segment_t *iseg = &ctx->segments[i];
            if (iseg->load_seg_index != k) continue;
            liblink_segment_t *seg = iseg->source_seg;
            out_segs[k]->unused = link_merge_segment_cpu_requirement(out_segs[k]->unused, seg->unused);
            /* LNK-49: an input with ALIGN starts on that boundary, as on the
             * single-load-segment path (place_segments). */
            if (seg->align > 1) {
                uint64_t up = ((uint64_t)off + seg->align - 1) / seg->align * seg->align;
                if (up > UINT32_MAX) {
                    fprintf(stderr, "Error: segment '%s' alignment overflows address space\n", seg->seg_name);
                    free(out_segs);
                    return -1;
                }
            }
            off = link_group_start(iseg, &lay, off);   /* LNK-49 ALIGN, LNK-56 ORG gap */
            iseg->out_offset = off;
            iseg->out_seg = out_segs[k];
            uint32_t body = segment_extent(seg) - seg->resspc;
            if (segment_extent(seg) == 0) continue;   /* LNK-56: no bytes, no fill */
            if ((uint64_t)off + segment_extent(seg) > UINT32_MAX ||
                !output_pad_to(out_segs[k], off) ||
                (seg->data_len && !liblink_segment_append(out_segs[k], seg->data, seg->data_len)) ||
                !output_pad_to(out_segs[k], off + body)) {
                fprintf(stderr, "Error: cannot represent grouped segment '%s' extent\n", seg->seg_name);
                free(out_segs);
                return -1;
            }
            off += segment_extent(seg);
            used = off;
            out_segs[k]->resspc = used - (uint32_t)out_segs[k]->data_len;
        }
        /* Ledger LNK-58.  A load segment without `-org` whose inputs carry
         * their own ORG is placed where they say: the anchor of LNK-56, the
         * first ORG'd input's ORG less its offset.  Relocation values stay
         * segment-relative and the consumer adds ORG once (GSOS61-43).
         * make.os links GSHeader.obj (`zloader_header PROC ORG
         * zloader_org-header_length`, $01A5D0) with Loader.obj; Apple's
         * GS.OS holds the Loader resolved at $01A5D0. */
        if (!ctx->options.load_segs[k].org_set && lay.anchored)
            out_segs[k]->org = lay.anchor;
    }

    /* ASM-FIX-004: dynamic-segment ~JumpTable (GS/OS model). A reference to a
     * DYNAMIC (kind & $8000) load segment must NOT be emitted as a direct load-time
     * interseg: the System Loader skips dynamic segments (Init.Load.a), so Do_cINTERSEG
     * would NoFind -> $1101. Instead synthesize a KIND-$02 ~JumpTable segment of 14-byte
     * entries and redirect each dynamic-target ref to the entry's JSL stub; the loader
     * demand-loads via JumpLoad ($15). Gated on dynamic-segs-present so every other link
     * stays byte-identical. Format byte-verified against the original Finder (seg 11). */
    unsigned char *dyn = (unsigned char *)calloc((size_t)(N > 0 ? N : 1), 1);
    link_jt_entry_t *jt = NULL;
    int jt_n = 0, jt_cap = 0;
    liblink_segment_t *jt_seg = NULL;
    int has_dyn = 0;
    for (int k = 0; k < N; k++)
        if (out_segs[k]->kind_attr & LIBLINK_ATTR_DYNAMIC) { dyn[k] = 1; has_dyn = 1; }
    if (has_dyn) {
        /* Collect dedup'd entries for every interseg/extern ref to a dynamic seg. */
        for (size_t i = 0; i < ctx->segment_count; i++) {
            link_input_segment_t *iseg = &ctx->segments[i];
            if (iseg->load_seg_index < 0 || iseg->load_seg_index >= N) continue;
            liblink_segment_t *seg = iseg->source_seg;
            size_t cand_cap = seg->interseg_count + seg->extern_ref_count;
            if (cand_cap == 0) continue;
            link_jt_cand_t *cand = (link_jt_cand_t *)malloc(cand_cap * sizeof(*cand));
            if (!cand) continue;
            size_t cn = 0;
            for (size_t r = 0; r < seg->interseg_count; r++) {
                liblink_interseg_t *is = &seg->intersegs[r];
                if (is->size == 0) continue; /* GSOS61-36: resolved BRL */
                link_input_segment_t *tseg = find_segment_by_num(ctx, is->seg_num);
                if (!tseg) continue;
                int tk = tseg->load_seg_index;
                if (tk < 0 || tk >= N || !dyn[tk]) continue;
                /* Ledger LNK-35: only a reference from ANOTHER load segment goes
                 * through the table; a dynamic segment's reference to itself is
                 * a plain relocation (TOOL015: one entry, not 34). */
                if (tk == iseg->load_seg_index) continue;
                cand[cn].site = is->offset; cand[cn].seq = (uint32_t)cn;
                cand[cn].tk = tk; cand[cn].off = tseg->out_offset + is->seg_offset; cn++;
            }
            for (size_t r = 0; r < seg->extern_ref_count; r++) {
                liblink_extern_ref_t *ref = &seg->extern_refs[r];
                link_ref_target_t tgt;   /* LNK-68 */
                if (!link_extern_target(ctx, iseg, ref->name, ref->offset, &tgt) || tgt.is_absolute) continue;
                link_input_segment_t *tseg = tgt.tseg;
                if (!tseg) continue;
                int tk = tseg->load_seg_index;
                if (tk < 0 || tk >= N || !dyn[tk]) continue;
                if (tk == iseg->load_seg_index) continue;   /* LNK-35 */
                cand[cn].site = ref->offset; cand[cn].seq = (uint32_t)cn;
                cand[cn].tk = tk; cand[cn].off = tseg->out_offset + (tgt.value - tseg->assigned_addr); cn++;
            }
            qsort(cand, cn, sizeof(*cand), link_jt_cand_cmp);   /* LNK-47 */
            for (size_t c = 0; c < cn; c++) {
                if (link_jt_find(jt, jt_n, cand[c].tk, cand[c].off) < 0) {
                    if (jt_n == jt_cap) { jt_cap = jt_cap ? jt_cap * 2 : 16;
                        jt = (link_jt_entry_t *)realloc(jt, (size_t)jt_cap * sizeof(*jt)); }
                    jt[jt_n].tk = cand[c].tk; jt[jt_n].off = cand[c].off; jt_n++;
                }
            }
            free(cand);
        }
        if (jt_n > 0) {
            jt_seg = liblink_omf_add_segment(ctx->output, "~JumpTable", LIBLINK_KIND_JUMPTAB);
            if (jt_seg) {
                jt_seg->org = 0;
                size_t blen = 8 + (size_t)jt_n * 14 + 4;   /* header + entries + terminator */
                unsigned char *body = (unsigned char *)calloc(1, blen);
                size_t p = 8;   /* 8-byte zero header (seg_jmp_start) */
                for (int e = 0; e < jt_n; e++) {
                    uint16_t sn = out_segs[jt[e].tk]->seg_num;
                    uint32_t o = jt[e].off;
                    /* UserID(2)=0; FileNum(2)=1; SegNum(2); Offset(4); JSL stub 22 00 00 00 */
                    body[p+2] = 1;
                    body[p+4] = (unsigned char)(sn & 0xFF); body[p+5] = (unsigned char)((sn >> 8) & 0xFF);
                    body[p+6] = (unsigned char)(o & 0xFF); body[p+7] = (unsigned char)((o >> 8) & 0xFF);
                    body[p+8] = (unsigned char)((o >> 16) & 0xFF); body[p+9] = (unsigned char)((o >> 24) & 0xFF);
                    body[p+10] = 0x22;
                    p += 14;
                }
                /* 4-byte terminator stays zero (FileNum==0 stops the loader scan). */
                liblink_segment_append(jt_seg, body, blen);
                free(body);
                /* Ledger LNK-35: MPW LinkIIGS puts the table after every static
                 * segment and before the first dynamic one (all 10 shipped files
                 * with a jump table: TOOL015/016/018, START, INSTALLER).  Move it
                 * there and renumber before pass 2 reads any segment number; the
                 * entries above hold out_segs pointers' numbers, so rewrite them. */
                /* Ledger LNK-59: and every static segment comes first, in -lseg
                 * order, whatever the -lseg order: QDAux declares the static
                 * CopyBits after the dynamic Pictures, and Apple's TOOL018 has
                 * MAINPart, CopyBits, ~JumpTable, Pictures, SeedFill, PixelMap2Rgn.
                 * A stable partition: statics, the table, dynamics. */
                liblink_omf_file_t *of = ctx->output;
                size_t cnt = of->segment_count;
                liblink_segment_t **order = (liblink_segment_t **)calloc(cnt, sizeof(*order));
                bool moved = false;
                if (order) {
                    size_t w = 0;
                    for (size_t q = 0; q < cnt; q++)
                        if (of->segments[q] != jt_seg &&
                            !(of->segments[q]->kind_attr & LIBLINK_ATTR_DYNAMIC))
                            order[w++] = of->segments[q];
                    order[w++] = jt_seg;
                    for (size_t q = 0; q < cnt; q++)
                        if (of->segments[q] != jt_seg &&
                            (of->segments[q]->kind_attr & LIBLINK_ATTR_DYNAMIC))
                            order[w++] = of->segments[q];
                    for (size_t q = 0; q < cnt; q++)
                        if (of->segments[q] != order[q]) moved = true;
                    memcpy(of->segments, order, cnt * sizeof(*order));
                    free(order);
                }
                if (moved) {
                    for (size_t q = 0; q < of->segment_count; q++)
                        of->segments[q]->seg_num = (uint16_t)(q + 1);
                    for (int e = 0; e < jt_n; e++) {
                        uint16_t sn = out_segs[jt[e].tk]->seg_num;
                        jt_seg->data[8 + (size_t)e * 14 + 4] = (unsigned char)(sn & 0xFF);
                        jt_seg->data[8 + (size_t)e * 14 + 5] = (unsigned char)((sn >> 8) & 0xFF);
                    }
                }
            }
        }
    }

    /* Pass 2: emit relocations (all out_offsets now known). */
    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *iseg = &ctx->segments[i];
        int k = iseg->load_seg_index;
        if (k < 0 || k >= N) continue;
        liblink_segment_t *out = out_segs[k];
        liblink_segment_t *seg = iseg->source_seg;

        /* intra-segment relocs reference this same segment -> same load seg -> cRELOC */
        for (size_t r = 0; r < seg->reloc_count; r++) {
            liblink_reloc_t *reloc = &seg->relocs[r];
            if (getenv("LINK_RELOC_TRACE"))
                fprintf(stderr,
                    "[LINK-RELOC] intra src=%s seg=%u local=$%X out=$%X "
                    "target_local=$%X target_out=$%X size=%u shift=%d\n",
                    seg->seg_name, (unsigned)seg->seg_num,
                    (unsigned)reloc->offset,
                    (unsigned)(iseg->out_offset + reloc->offset),
                    (unsigned)reloc->value,
                    (unsigned)(iseg->out_offset + reloc->value),
                    (unsigned)reloc->size, (int)(int8_t)reloc->shift);
            liblink_segment_add_reloc(out, reloc->size, reloc->shift,
                iseg->out_offset + reloc->offset, iseg->out_offset + reloc->value);
            if (ctx->options.load_segs[k].org_set)
                link_restore_relative_patch(out,
                    iseg->out_offset + reloc->offset, reloc->size, reloc->shift,
                    iseg->out_offset + reloc->value);
        }
        /* inter-segment refs: same load seg -> cRELOC; different load seg -> INTERSEG */
        for (size_t r = 0; r < seg->interseg_count; r++) {
            liblink_interseg_t *is = &seg->intersegs[r];
            if (is->size == 0) continue;
            link_input_segment_t *tseg = find_segment_by_num(ctx, is->seg_num);
            if (!tseg) continue;   /* dropped by obj(SYMS) / unresolved */
            uint32_t new_offset = iseg->out_offset + is->offset;
            uint32_t target_off = tseg->out_offset + is->seg_offset;
            int tk = tseg->load_seg_index;
            if (getenv("LINK_RELOC_TRACE"))
                fprintf(stderr,
                    "[LINK-RELOC] inter src=%s seg=%u local=$%X out=$%X "
                    "target=%s seg=%u local=$%X out=$%X size=%u shift=%d "
                    "group=%d->%d\n",
                    seg->seg_name, (unsigned)seg->seg_num,
                    (unsigned)is->offset, (unsigned)new_offset,
                    tseg->source_seg ? tseg->source_seg->seg_name : "?",
                    (unsigned)is->seg_num, (unsigned)is->seg_offset,
                    (unsigned)target_off, (unsigned)is->size,
                    (int)(int8_t)is->shift, k, tk);
            if (tk == k) {
                liblink_segment_add_reloc(out, is->size, is->shift, new_offset, target_off);
                if (ctx->options.load_segs[k].org_set)
                    link_restore_relative_patch(out, new_offset, is->size, is->shift,
                                                target_off);
            } else if (tk >= 0 && tk < N) {
                /* ASM-FIX-004: dynamic target -> redirect to its ~JumpTable entry's JSL. */
                int jidx = (dyn[tk] && jt_seg) ? link_jt_find(jt, jt_n, tk, target_off) : -1;
                if (jidx >= 0)
                    liblink_segment_add_interseg(out, is->size, is->shift, new_offset,
                        1, jt_seg->seg_num, 8 + (uint32_t)jidx * 14 + 10);
                else
                    liblink_segment_add_interseg(out, is->size, is->shift, new_offset,
                        1, out_segs[tk]->seg_num, target_off);
            }
        }
        /* externs: resolve to (load seg, offset); same load seg -> cRELOC else INTERSEG */
        for (size_t r = 0; r < seg->extern_ref_count; r++) {
            liblink_extern_ref_t *ref = &seg->extern_refs[r];
            if (ref->size == 0) continue;
            link_ref_target_t tgt;   /* LNK-68 */
            bool tgt_ok = link_extern_target(ctx, iseg, ref->name, ref->offset, &tgt);
            uint32_t new_offset = iseg->out_offset + ref->offset;
            if (tgt_ok) {
                /* The resolved literal is already in the output bytes.  It
                 * has no target segment and must not acquire a load fixup. */
                if (tgt.is_absolute) continue;
                link_input_segment_t *tseg = tgt.tseg;
                if (tseg) {
                    uint32_t target_off = tseg->out_offset + (tgt.value - tseg->assigned_addr);
                    int tk = tseg->load_seg_index;
                    /* Ledger ASM-71: the #12 HDR-XSEG fold that stood here read the
                     * field's value as an addend.  That value is the target the
                     * relocation pass already wrote, so every bare 2/4-byte import
                     * in a grouped link under the old declaration-order switch lost its relocation
                     * and was doubled.  A difference now arrives as an expression
                     * the evaluator folds. */
                    if (tk == k) {
                        liblink_segment_add_reloc(out, ref->size, ref->shift, new_offset, target_off);
                        if (ctx->options.load_segs[k].org_set)
                            link_restore_relative_patch(out, new_offset, ref->size,
                                                        ref->shift, target_off);
                    } else if (tk >= 0 && tk < N) {
                        /* ASM-FIX-004: dynamic target -> redirect through ~JumpTable. */
                        int jidx = (dyn[tk] && jt_seg) ? link_jt_find(jt, jt_n, tk, target_off) : -1;
                        if (jidx >= 0)
                            liblink_segment_add_interseg(out, ref->size, ref->shift, new_offset,
                                1, jt_seg->seg_num, 8 + (uint32_t)jidx * 14 + 10);
                        else
                            liblink_segment_add_interseg(out, ref->size, ref->shift, new_offset,
                                1, out_segs[tk]->seg_num, target_off);
                    }
                    continue;
                }
            }
            /* unresolved -> carry forward as an extern reference */
            liblink_segment_add_extern_ref(out, ref->size, ref->shift, new_offset, ref->name);
        }
        /* exported symbols (suppressed by is_load_file for s16; harmless otherwise) */
        for (size_t s = 0; s < seg->symbol_count; s++) {
            if (seg->symbols[s].exported) {
                link_symbol_t *sym = find_symbol_scoped(ctx, seg->symbols[s].name,
                    seg->symbols[s].is_private ? iseg->source_file : NULL);
                if (sym && liblink_segment_add_symbol(out, sym->name, sym->value, true)) {
                    out->symbols[out->symbol_count - 1].is_absolute = sym->is_absolute;
                    out->symbols[out->symbol_count - 1].is_private = sym->scope != NULL;
                }
            }
        }
    }
    free(jt);
    free(dyn);
    free(out_segs);
    return 0;
}

/* Ledger LNK-27: an input segment with no bytes, no reserved space, no
 * symbols and no relocations places nothing in the output. */
static bool link_segment_places_nothing(const liblink_segment_t *s) {
    return s && s->data_len == 0 && s->length == 0 && s->resspc == 0 &&
           s->symbol_count == 0 && s->reloc_count == 0 &&
           s->interseg_count == 0;
}

static int generate_output(link_context_t *ctx) {
    if (ctx->options.load_seg_count > 0) return generate_output_multiseg(ctx);

    /* Create output segment(s) */
    const char *segname = ctx->options.output_segname ? ctx->options.output_segname : "~LINKED";
    liblink_segment_t *out_seg = liblink_omf_add_segment(ctx->output, segname, LIBLINK_KIND_CODE);
    if (!out_seg) return -1;
    link_inherit_kind_attrs(ctx, out_seg, -1);   /* LNK-28 */
    link_inherit_align(ctx, out_seg, -1);        /* LNK-49 */

    /* The combined OMF/s16/expressload output is a RELOCATABLE load file: org
     * stays 0 unless this link passed `-org`, so the System Loader places it
     * dynamically and applies the relocation dictionary. A non-zero org without
     * `-org` used to come from `--base` and made the loader pin the segment and
     * skip relocation (the --base-non-zero "doesn't draw" bug). `--base` is
     * honored on the binary/ROM path. `-org` (GSOS61-43) is the exception:
     * the header ORG is that address and the patch fields stay
     * segment-relative, so placing the segment at ORG adds the address once. */
    out_seg->org = ctx->options.default_org_set ? ctx->options.default_org : 0;

    /* Ledger LNK-24.  When every input segment carries its own ORG (the
     * source said `ORG $D000`), the output is a fixed-address image: its
     * header ORG is the lowest of them, its data starts there, and it needs
     * no relocation records -- the System Loader pins a non-zero-ORG segment
     * and does not relocate it.  This is what MPW LinkIIGS wrote: Apple's
     * Applesoft.rel has `main` ORG $D000, length $2800, no relocations.
     * linkiigs padded the image up from 0 (63488 bytes for Applesoft) and
     * emitted a cRELOC for every patch site.  `-org`, `--base`, binary and
     * ROM output keep their own rules. */
    uint32_t out_base = ctx->options.base_address;
    bool fixed_image = false;
    /* Ledger LNK-54.  `-org` with segments that carry their own ORG at or
     * above it (make.p8: `TCLOCK_P1 PROC ORG $D742` linked `-org $d742`) is
     * the same fixed image, based at the -org address; it used to be padded
     * up from 0 ($D742 zero bytes ahead of tclock's 125).  Segments with no
     * ORG keep GSOS61-43's segment-relative -org. */
    if (ctx->options.base_address == 0 &&
        ctx->options.output_format != LINK_OUTPUT_BINARY &&
        !ctx->options.rom_mode && ctx->segment_count > 0) {
        uint32_t lowest = UINT32_MAX;
        fixed_image = true;
        /* Ledger LNK-27: a segment that places no bytes (asmiigs's empty
         * implicit ~MAIN ahead of the first PROC) has no address to keep and
         * takes no part in this decision; it used to force ORG 0 and a pad up
         * to the first real ORG.  At least one segment must place bytes. */
        bool any_bytes = false;
        for (size_t i = 0; i < ctx->segment_count; i++) {
            const link_input_segment_t *c = &ctx->segments[i];
            if (link_segment_places_nothing(c->source_seg)) continue;
            any_bytes = true;
            /* LNK-63: a later -org is that input's place, as its own ORG
             * would be (Monitor.aii's LASTWORD is `PROC org 0`). */
            if (c->source_seg->org == 0 && !c->pos_org_set) { fixed_image = false; break; }
            if (c->assigned_addr < lowest) lowest = c->assigned_addr;
        }
        if (!any_bytes) fixed_image = false;
        if (fixed_image && ctx->options.default_org_set) {
            if (lowest < ctx->options.default_org) fixed_image = false;
            else lowest = ctx->options.default_org;       /* LNK-54 */
        }
        if (fixed_image) {
            out_base = lowest;
            out_seg->org = lowest;
        }
    }

    /* Concatenate all input segments */
    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *iseg = &ctx->segments[i];
        liblink_segment_t *seg = iseg->source_seg;

        out_seg->unused = link_merge_segment_cpu_requirement(out_seg->unused, seg->unused);

        /* LNK-27: in a fixed image an empty segment has no place to take. */
        if (fixed_image && link_segment_places_nothing(seg)) continue;

        /* Add padding if needed */
        uint32_t expected_addr = out_base + (uint32_t)out_seg->data_len;
        /* Ledger LNK-66.  Inputs are written in input order, so an input whose
         * ORG lies below the end of the bytes already written (`ORG $3000` then
         * `ORG $2000`) cannot be placed: its bytes would be appended at the end
         * while its labels and relocations used its ORG.  ORCA/M 2.0 p. 331
         * gives an ORG only the forward meaning (zeros inserted up to it), and
         * no MPW source measured gives a backward one.  Refuse, naming both
         * addresses.  DPSTACK segments are placed in bank 0 by their own rule. */
        if (iseg->assigned_addr < expected_addr &&
            iseg->assigned_addr >= out_base &&          /* below --base: LNK-02 below */
            (seg->kind & 0x1F) != LIBLINK_KIND_DPSTACK &&
            !link_segment_places_nothing(seg)) {
            fprintf(stderr,
                "linkiigs: error: segment '%s' is assigned $%06X, but the bytes "
                "before it in input order already reach $%06X -- an ORG cannot "
                "move a segment backward (input order is kept; ORCA/M p. 331)\n",
                seg->seg_name,
                (unsigned)iseg->assigned_addr, (unsigned)expected_addr);
            return -1;
        }
        if (iseg->assigned_addr > expected_addr) {
            uint32_t pad = iseg->assigned_addr - expected_addr;
            /* EXT-03: a gap to an ORG past $FFFFFF would be a multi-megabyte
             * (or multi-gigabyte) allocation; refuse before allocating. */
            if ((uint64_t)expected_addr + pad > (uint64_t)LINK_ADDR_SPACE ||
                !link_in_24bit(iseg->assigned_addr, segment_extent(seg), "segment",
                               seg->seg_name)) {
                return -1;
            }
            if (!output_pad_to(out_seg, (uint32_t)out_seg->data_len + pad)) {
                fprintf(stderr, "Error: cannot allocate segment placement gap\n");
                return -1;
            }
        }

        /* Ledger LNK-02.  `assigned_addr - base_address` is unsigned, and the
         * padding branch above only handles a segment landing ABOVE the
         * expected address.  A segment landing BELOW --base therefore wrapped:
         * its data was appended at the current end while every offset computed
         * from it became roughly 4 G.
         *
         * Measured: `linkiigs o.omf -o o.out --base 0x2000` on a segment with
         * `ORG $1000` exited 0 and emitted
         * `RELOC size=4 shift=0 off=$FFFFF003 val=$00000000`.  The System
         * Loader would patch four bytes at load+$FFFFF003.
         *
         * There is no correct output for this input -- the segment cannot be
         * placed in an image that starts above it -- so refuse rather than
         * emit something the loader will act on. */
        if (iseg->assigned_addr < out_base) {
            fprintf(stderr,
                "linkiigs: error: segment '%s' is assigned $%06X, below the "
                "output base $%06X -- it cannot be placed in this image "
                "(check its ORG against --base)\n",
                seg->seg_name[0] ? seg->seg_name : "?",
                (unsigned)iseg->assigned_addr,
                (unsigned)out_base);
            return -1;
        }

        /* Append segment data */
        uint32_t seg_offset_in_output = iseg->assigned_addr - out_base;
        iseg->out_seg = out_seg;
        iseg->out_offset = seg_offset_in_output;
        /* Ledger LNK-63.  A later -org must name where this input lands:
         * Monitor.make's LASTWORD follows MONITOR's last byte at $FFFE.  A gap
         * or an overlap has no measured meaning; refuse it. */
        if (iseg->pos_org_set &&
            out_seg->org + seg_offset_in_output != iseg->pos_org) {
            fprintf(stderr,
                "Error: -org $%X before segment '%s', which lands at $%X; "
                "a later -org must name where its input follows the one before\n",
                (unsigned)iseg->pos_org, seg->seg_name,
                (unsigned)(out_seg->org + seg_offset_in_output));
            return -1;
        }
        if ((seg->data_len && !liblink_segment_append(out_seg, seg->data, seg->data_len)) ||
            !output_pad_to(out_seg, seg_offset_in_output + segment_extent(seg) - seg->resspc)) {
            fprintf(stderr, "Error: cannot allocate segment '%s' logical body\n", seg->seg_name);
            return -1;
        }
        /* Earlier reserves are now gaps in LENGTH. Only the trailing reserve
         * remains outside the emitted body, so it must not be summed again. */
        out_seg->resspc = seg->resspc;

        /* The relocation offsets below are all `seg_offset_in_output + n`, so
         * a segment whose data does not actually lie inside the output segment
         * would emit out-of-range fixups.  After the guard above this should be
         * unreachable; assert it rather than assume it. */
        if (seg_offset_in_output + seg->data_len > out_seg->data_len) {
            fprintf(stderr,
                "linkiigs: error: segment '%s' spans $%X..$%X in the output but "
                "the output segment is only $%X bytes -- refusing to emit "
                "relocations past its end\n",
                seg->seg_name[0] ? seg->seg_name : "?",
                (unsigned)seg_offset_in_output,
                (unsigned)(seg_offset_in_output + seg->data_len),
                (unsigned)out_seg->data_len);
            return -1;
        }

        /* Propagate intra-segment cRELOC records adjusted for new position.
         * process_relocations() already applied these (writing seg_addr + value
         * to the data), but we preserve them so a subsequent link stage can
         * re-apply with the correct final address. The new value is the offset
         * of the target within the combined output segment. */
        for (size_t r = 0; !fixed_image && r < seg->reloc_count; r++) {
            liblink_reloc_t *reloc = &seg->relocs[r];
            uint32_t new_offset = seg_offset_in_output + reloc->offset;
            uint32_t new_value  = seg_offset_in_output + reloc->value;
            if (getenv("LINK_RELOC_TRACE"))
                fprintf(stderr,
                    "[LINK-RELOC] flat-intra src=%s seg=%u local=$%X out=$%X "
                    "target_local=$%X out=$%X size=%u shift=%d\n",
                    seg->seg_name, (unsigned)seg->seg_num,
                    (unsigned)reloc->offset, (unsigned)new_offset,
                    (unsigned)reloc->value, (unsigned)new_value,
                    (unsigned)reloc->size, (int)(int8_t)reloc->shift);
            liblink_segment_add_reloc(out_seg, reloc->size, reloc->shift,
                                       new_offset, new_value);
        }

        /* Propagate INTER-segment references that resolved WITHIN this link as
         * intra-output relocations. process_relocations() already patched the
         * data with the target's segment-relative address, but — unlike the
         * intra-segment relocs above — a resolved cross-segment reference still
         * needs a LOAD-TIME relocation so the System Loader fixes up the high
         * (bank) byte to the actual load address. Without this, a combined long
         * `jsl`/`jml`/pointer keeps bank $00 and a long call lands in bank 0
         * instead of the program bank — the multi-segment "doesn't draw" bug
         * (#67). Unresolved intersegs (target not in this link) are left alone,
         * matching the prior behaviour. */
        for (size_t r = 0; !fixed_image && r < seg->interseg_count; r++) {
            liblink_interseg_t *is = &seg->intersegs[r];
            if (is->size == 0) continue; /* GSOS61-36: displacement already applied */
            link_input_segment_t *tseg = find_segment_by_num(ctx, is->seg_num);
            if (!tseg) continue;
            uint32_t new_offset = seg_offset_in_output + is->offset;
            uint32_t new_value  = (tseg->assigned_addr + is->seg_offset)
                                   - out_base;
            if (getenv("LINK_RELOC_TRACE"))
                fprintf(stderr,
                    "[LINK-RELOC] flat-inter src=%s seg=%u local=$%X out=$%X "
                    "target=%s seg=%u local=$%X out=$%X size=%u shift=%d\n",
                    seg->seg_name, (unsigned)seg->seg_num,
                    (unsigned)is->offset, (unsigned)new_offset,
                    tseg->source_seg ? tseg->source_seg->seg_name : "?",
                    (unsigned)is->seg_num, (unsigned)is->seg_offset,
                    (unsigned)new_value, (unsigned)is->size,
                    (int)(int8_t)is->shift);
            liblink_segment_add_reloc(out_seg, is->size, is->shift,
                                       new_offset, new_value);
        }

        /* Propagate unresolved external references adjusted for new position.
         * Extern refs that were already resolved in process_relocations() will
         * have been patched in the data. But any that remain unresolved (symbol
         * not found during this link stage) must be carried forward. */
        for (size_t r = 0; r < seg->extern_ref_count; r++) {
            liblink_extern_ref_t *ref = &seg->extern_refs[r];
            if (ref->size == 0) continue; /* GSOS61-36: displacement already applied */
            link_ref_target_t tgt;   /* LNK-68 */
            if (link_extern_target(ctx, iseg, ref->name, ref->offset, &tgt)) {
                if (tgt.is_absolute || fixed_image) continue;
                /* RESOLVED cross-file ref: process_relocations() patched the data
                 * with the symbol's absolute address, but — like a resolved
                 * interseg — it still needs a LOAD-TIME reloc so the System Loader
                 * fixes the high (bank) byte to the actual load address. Without it
                 * a cross-file `jsl`/pointer keeps bank $00 and lands in bank 0
                 * (the multi-file "doesn't draw" bug). sym->value is already the
                 * absolute address (folded post-placement), so the segment-relative
                 * reloc value is simply sym->value - base. */
                uint32_t new_offset = seg_offset_in_output + ref->offset;
                uint32_t new_value  = tgt.value - out_base;
                liblink_segment_add_reloc(out_seg, ref->size, ref->shift,
                                           new_offset, new_value);
                continue;
            }
            /* Unresolved — propagate with adjusted offset */
            uint32_t new_offset = seg_offset_in_output + ref->offset;
            liblink_segment_add_extern_ref(out_seg, ref->size, ref->shift,
                                            new_offset, ref->name);
        }

        /* Copy exported symbols */
        for (size_t s = 0; s < seg->symbol_count; s++) {
            if (seg->symbols[s].exported) {
                link_symbol_t *sym = find_symbol_scoped(ctx, seg->symbols[s].name,
                    seg->symbols[s].is_private ? iseg->source_file : NULL);
                if (sym) {
                    if (liblink_segment_add_symbol(out_seg, sym->name, sym->value, true)) {
                        out_seg->symbols[out_seg->symbol_count - 1].is_absolute = sym->is_absolute;
                        out_seg->symbols[out_seg->symbol_count - 1].is_private = sym->scope != NULL;
                    }
                }
            }
        }
    }

    return 0;
}

/*===========================================================================
 * Map File Generation
 *===========================================================================*/

/* Write `s` into an open file as the body of a JSON string literal (WITHOUT the
 * surrounding quotes), escaping the characters JSON forbids raw: backslash,
 * double-quote, and control characters (< 0x20). Without this, Windows paths
 * ("C:\foo\bar") and segment/symbol names containing '"' or '\' produce invalid
 * JSON that downstream parsers reject. */
static void json_fputs_escaped(FILE *fp, const char *s) {
    if (!s) return;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char c = *p;
        switch (c) {
            case '\"': fputs("\\\"", fp); break;
            case '\\': fputs("\\\\", fp); break;
            case '\b': fputs("\\b", fp);  break;
            case '\f': fputs("\\f", fp);  break;
            case '\n': fputs("\\n", fp);  break;
            case '\r': fputs("\\r", fp);  break;
            case '\t': fputs("\\t", fp);  break;
            default:
                if (c < 0x20) {
                    fprintf(fp, "\\u%04x", (unsigned)c);
                } else {
                    fputc((int)c, fp);
                }
                break;
        }
    }
}

/* GSOS61-49.  The address MakeBin adds is the ORG in the segment header,
 * which -org sets and which stays 0 when the segment is relocatable.
 * This is not the human -m map: that file reports assigned addresses. */
static int write_orgmap_file(link_context_t *ctx) {
    if (!ctx->options.orgmap_file) return 0;
    if (!ctx->output || ctx->output->segment_count == 0) {
        fprintf(stderr, "Error: --orgmap requested but the link produced no segment\n");
        return -1;
    }
    FILE *fp = fopen(ctx->options.orgmap_file, "wb");
    if (!fp) {
        fprintf(stderr, "Error: Cannot write orgmap '%s'\n", ctx->options.orgmap_file);
        return -1;
    }
    for (size_t i = 0; i < ctx->output->segment_count; i++) {
        liblink_segment_t *seg = ctx->output->segments[i];
        if (fprintf(fp, "%s $%06X\n", seg->seg_name, seg->org) < 0) {
            fclose(fp);
            fprintf(stderr, "Error: Cannot write orgmap '%s'\n", ctx->options.orgmap_file);
            return -1;
        }
    }
    if (fclose(fp) != 0) {
        fprintf(stderr, "Error: Cannot write orgmap '%s'\n", ctx->options.orgmap_file);
        return -1;
    }
    return 0;
}

static void write_map_file(link_context_t *ctx) {
    if (!ctx->options.generate_map || !ctx->options.map_file) return;

    FILE *fp = fopen(ctx->options.map_file, "w");
    if (!fp) return;

    if (ctx->options.map_json) {
        /* JSON format output */
        fprintf(fp, "{\n");
        /* Ledger INT-03: this MACHINE-READABLE field carried a hand-written
         * "v2.0.0" while --version reported 3.0.0 from the same binary -- the
         * worse way round, because a consumer keying on the JSON pinned to a
         * version that was never released.  All three literals in this file
         * now derive from LINKIIGS_VERSION_STRING. */
        fprintf(fp, "  \"linker\": \"LinkIIgs v%s\",\n", LINKIIGS_VERSION_STRING);
        fprintf(fp, "  \"output\": \"");
        json_fputs_escaped(fp, ctx->options.output_file);
        fprintf(fp, "\",\n");
        fprintf(fp, "  \"base_address\": \"0x%06X\",\n", ctx->options.base_address);
        fprintf(fp, "  \"cpu_target\": \"");
        json_fputs_escaped(fp, lib65816_cpu_name(ctx->options.cpu_target));
        fprintf(fp, "\",\n");

        /* Segments array */
        fprintf(fp, "  \"segments\": [\n");
        for (size_t i = 0; i < ctx->segment_count; i++) {
            link_input_segment_t *iseg = &ctx->segments[i];
            liblink_segment_t *seg = iseg->source_seg;
            fprintf(fp, "    {\"name\": \"");
            json_fputs_escaped(fp, seg->seg_name);
            fprintf(fp, "\", \"start\": \"0x%08X\", \"end\": \"0x%08X\", \"size\": %zu}%s\n",
                    iseg->assigned_addr,
                    iseg->assigned_addr + (segment_extent(seg) ? segment_extent(seg) - 1 : 0),
                    (size_t)segment_extent(seg),
                    (i < ctx->segment_count - 1) ? "," : "");
        }
        fprintf(fp, "  ],\n");

        /* Symbols array */
        fprintf(fp, "  \"symbols\": [\n");
        int first = 1;
        for (size_t i = 0; i < ctx->symbol_count; i++) {
            link_symbol_t *sym = &ctx->symbols[i];
            if (sym->defined) {
                if (!first) fprintf(fp, ",\n");
                fprintf(fp, "    {\"name\": \"");
                json_fputs_escaped(fp, sym->name);
                fprintf(fp, "\", \"value\": \"0x%08X\", \"type\": \"%s\"}",
                        sym->value,
                        sym->exported ? "export" : "local");
                first = 0;
            }
        }
        fprintf(fp, "\n  ]\n");
        fprintf(fp, "}\n");
    } else {
        /* Text format output */
        fprintf(fp, "LinkIIgs v%s Link Map\n", LINKIIGS_VERSION_STRING);
        fprintf(fp, "========================\n\n");

        fprintf(fp, "Output: %s\n", ctx->options.output_file);
        fprintf(fp, "Base:   $%06X\n", ctx->options.base_address);
        fprintf(fp, "CPU:    %s\n\n", lib65816_cpu_name(ctx->options.cpu_target));

        /* Section summary with bank and utilization */
        fprintf(fp, "Section Summary\n");
        fprintf(fp, "---------------\n");
        fprintf(fp, "%-20s  %-6s  %-10s  %-10s  %-8s  %s\n",
                "Section", "Bank", "Start", "End", "Size", "Used%");
        fprintf(fp, "%-20s  %-6s  %-10s  %-10s  %-8s  %s\n",
                "-------", "----", "-----", "---", "----", "-----");

        uint32_t total_code = 0;
        for (size_t i = 0; i < ctx->segment_count; i++) {
            link_input_segment_t *iseg = &ctx->segments[i];
            liblink_segment_t *seg = iseg->source_seg;
            uint32_t start = iseg->assigned_addr;
            uint32_t size = segment_extent(seg);
            uint32_t end = start + size - (size > 0 ? 1 : 0);
            uint8_t bank = (uint8_t)(start >> 16);
            uint32_t bank_size = ctx->options.bank_size ? ctx->options.bank_size : 0x10000u;
            double util = (size * 100.0) / (double)bank_size;
            fprintf(fp, "%-20s  $%02X     $%08X  $%08X  %-8u  %5.1f%%\n",
                    seg->seg_name, bank, start, end, size, util);
            total_code += size;  /* Simplified — treat all as code for now */
        }

        fprintf(fp, "\nTotal: %u bytes across %zu segment(s)\n",
                total_code, ctx->segment_count);

        /* Symbols sorted by name */
        fprintf(fp, "\nSymbols (by name)\n");
        fprintf(fp, "-----------------\n");
        fprintf(fp, "%-30s  %-10s  %-8s\n", "Name", "Value", "Type");
        fprintf(fp, "%-30s  %-10s  %-8s\n", "----", "-----", "----");

        /* Collect defined symbols and sort by name */
        size_t def_count = 0;
        for (size_t i = 0; i < ctx->symbol_count; i++) {
            if (ctx->symbols[i].defined) def_count++;
        }

        if (def_count > 0) {
            size_t *indices = (size_t*)malloc(def_count * sizeof(size_t));
            if (!indices) {
                fprintf(fp,
                    "(symbol tables omitted: out of memory sorting %zu symbols)\n",
                    def_count);
                fprintf(stderr,
                    "Warning: map file symbol sort OOM, %zu symbols skipped\n",
                    def_count);
            }
            if (indices) {
                size_t j = 0;
                for (size_t i = 0; i < ctx->symbol_count; i++) {
                    if (ctx->symbols[i].defined) indices[j++] = i;
                }

                /* Sort by name */
                for (size_t a = 0; a < def_count - 1; a++) {
                    for (size_t b = a + 1; b < def_count; b++) {
                        if (liblink_strcasecmp(ctx->symbols[indices[a]].name,
                                              ctx->symbols[indices[b]].name) > 0) {
                            size_t tmp = indices[a];
                            indices[a] = indices[b];
                            indices[b] = tmp;
                        }
                    }
                }

                for (size_t i = 0; i < def_count; i++) {
                    link_symbol_t *sym = &ctx->symbols[indices[i]];
                    fprintf(fp, "%-30s  $%08X  %s\n",
                            sym->name, sym->value,
                            sym->exported ? "export" : "local");
                }

                /* Symbols sorted by address */
                fprintf(fp, "\nSymbols (by address)\n");
                fprintf(fp, "--------------------\n");
                fprintf(fp, "%-10s  %-30s  %-8s\n", "Address", "Name", "Type");
                fprintf(fp, "%-10s  %-30s  %-8s\n", "-------", "----", "----");

                /* Sort by value */
                for (size_t a = 0; a < def_count - 1; a++) {
                    for (size_t b = a + 1; b < def_count; b++) {
                        if (ctx->symbols[indices[a]].value >
                            ctx->symbols[indices[b]].value) {
                            size_t tmp = indices[a];
                            indices[a] = indices[b];
                            indices[b] = tmp;
                        }
                    }
                }

                for (size_t i = 0; i < def_count; i++) {
                    link_symbol_t *sym = &ctx->symbols[indices[i]];
                    fprintf(fp, "$%08X  %-30s  %s\n",
                            sym->value, sym->name,
                            sym->exported ? "export" : "local");
                }

                free(indices);
            }
        }
    }

    fclose(fp);
}

/*===========================================================================
 * Main Link Entry Point
 *===========================================================================*/

/* Ledger LNK-38.  With no -lseg, MPW LinkIIGS makes one load segment per
 * LOADNAME.  A.U.G/Installer links six AsmIIGS objects (`Seg 'Main'`,
 * `Seg 'StartUp'` + `SegAttr Dynamic`, ...) with no -lseg; Apple's Installer
 * has Main, ~direct, main, ~JumpTable, StartUp, Standard, Custom, BuildList,
 * Install: the static load segments in the order they first place bytes, then
 * the dynamic ones (LNK-35 puts the jump table between).  Names compare
 * exactly (`Main` and the library's `main` are two segments).  Each takes the
 * whole KIND of its first input segment that places bytes.  Applies only when
 * every such segment has a LOADNAME and there are at least two; an input that
 * places nothing joins the segment of its own name, or the first.  Opt-in
 * (--loadname-segments, which mpwmake passes for MPW LinkIIGS lines): ORCA
 * objects name each START segment as its own LOADNAME and link to one
 * segment. */
static void link_group_by_loadname(link_context_t *ctx) {
    enum { MAXG = 64 };
    if (!ctx->options.loadname_segments ||
        ctx->options.load_seg_count > 0 || ctx->options.output_segname_set ||
        ctx->options.script_file || ctx->options.rom_mode ||
        (ctx->options.output_format != LINK_OUTPUT_OMF && ctx->options.output_format != LINK_OUTPUT_S16 &&
         ctx->options.output_format != LINK_OUTPUT_EXPRESSLOAD && ctx->options.output_format != LINK_OUTPUT_TOOL))
        return;
    char names[MAXG][11];
    uint16_t kinds[MAXG];
    int n = 0;
    for (size_t i = 0; i < ctx->segment_count; i++) {
        const liblink_segment_t *s = ctx->segments[i].source_seg;
        if (link_segment_places_nothing(s) || (s->kind & 0x1F) == 0x08) continue;   /* ~LIBDICT */
        char ln[11];
        size_t len = strnlen(s->load_name, 10);
        memcpy(ln, s->load_name, len);
        while (len > 0 && ln[len - 1] == ' ') len--;
        ln[len] = '\0';
        if (!ln[0]) return;
        int g = 0;
        while (g < n && strcmp(names[g], ln) != 0) g++;
        if (g < n) continue;
        if (n == MAXG) return;
        memcpy(names[n], ln, len + 1);
        kinds[n] = s->kind;
        n++;
    }
    if (n < 2) return;
    int order[MAXG], m = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int g = 0; g < n; g++)
            if (((kinds[g] & 0x8000) != 0) == (pass == 1)) order[m++] = g;
    link_lseg_desc_t *descs = (link_lseg_desc_t *)calloc((size_t)n, sizeof(*descs));
    char *pool = (char *)calloc((size_t)n, 11);
    if (!descs || !pool) { free(descs); free(pool); return; }
    int index_of[MAXG];
    for (int k = 0; k < n; k++) {
        int g = order[k];
        memcpy(pool + 11 * k, names[g], 11);
        descs[k].name = pool + 11 * k;
        descs[k].kind = kinds[g];
        descs[k].kind_set = true;
        index_of[g] = k;
    }
    for (size_t i = 0; i < ctx->segment_count; i++) {
        link_input_segment_t *c = &ctx->segments[i];
        char ln[11];
        size_t len = strnlen(c->source_seg->load_name, 10);
        memcpy(ln, c->source_seg->load_name, len);
        while (len > 0 && ln[len - 1] == ' ') len--;
        ln[len] = '\0';
        int g = 0;
        while (g < n && strcmp(names[g], ln) != 0) g++;
        c->load_seg_index = g < n ? index_of[g] : 0;
    }
    ctx->options.load_segs = descs;
    ctx->owned_load_segs = descs;
    ctx->owned_load_pool = pool;
    ctx->options.load_seg_count = n;
    if (ctx->options.verbose)
        printf("LNK-38: %d load segments by LOADNAME\n", n);
}

int link_execute(link_context_t *ctx) {
    if (!ctx) return -1;

    if (ctx->options.verbose) {
        printf("LinkIIgs v%s\n", LINKIIGS_VERSION_STRING);
        printf("===============\n");
    }

    if (ctx->options.incremental && ctx->options.incremental_cache) {
        uint64_t sig = 0;
        bool sig_ok = link_compute_incremental_signature(&ctx->options, &sig);
        ctx->incremental_sig = sig;
        ctx->incremental_sig_valid = sig_ok;
        if (sig_ok && link_incremental_up_to_date(&ctx->options, sig)) {
            if (ctx->options.verbose) {
                printf("Incremental: up-to-date, skipping link\n");
            }
            return 0;
        }
        if (ctx->options.verbose && !sig_ok) {
            printf("Incremental: signature incomplete, doing full link\n");
        }
    }

    /* Load input files */
    if (load_input_files(ctx) < 0) {
        return -1;
    }
    settle_private_refs(ctx);   /* LNK-26 */

    /* Sprint 3.1: Resolve undefined symbols from libraries */
    if (resolve_libraries(ctx) < 0) {
        return -1;
    }
    settle_private_refs(ctx);   /* LNK-26: pulled members' own imports */

    /* Sprint 3.2: Dead code elimination */
    if (ctx->options.gc_sections) {
        if (ctx->options.verbose) {
            printf("\nDead code elimination:\n");
        }
        gc_eliminate_dead_segments(ctx);
    }

    /* Check for undefined symbols */
    for (size_t i = 0; i < ctx->symbol_count; i++) {
        if (ctx->symbols[i].external && !ctx->symbols[i].defined &&
            !ctx->symbols[i].expr_only &&
            !link_name_is_some_segment(ctx, ctx->symbols[i].name) &&   /* LNK-68 */
            !link_name_is_data_local(ctx, ctx->symbols[i].name)) {     /* LNK-72 */
            fprintf(stderr, "Error: Undefined symbol '%s'\n", ctx->symbols[i].name);
            ctx->error_count++;
        }
    }
    link_check_usings(ctx);   /* LNK-72 */

    if (ctx->error_count > 0) {
        return -1;
    }

    /* CPU target validation.
     * Tagged Rosetta objects are enforced strictly; untagged legacy objects
     * still fall back to opcode-only warnings. */
    if (ctx->options.cpu_target != CPU_ALL) {
        if (ctx->options.verbose) {
            printf("\nCPU validation (target: %s):\n",
                   lib65816_cpu_name(ctx->options.cpu_target));
        }
        for (size_t i = 0; i < ctx->segment_count; i++) {
            liblink_segment_t *seg = ctx->segments[i].source_seg;
            uint16_t kind = seg->kind_attr & 0x1F;
            if (kind == LIBLINK_KIND_CODE && seg->data && seg->data_len > 0) {
                cpu_target_t required = link_decode_segment_cpu_requirement(seg->unused);
                if (required != 0) {
                    if (!link_segment_cpu_supported(required, ctx->options.cpu_target)) {
                        const char *filename = ctx->segments[i].source_file &&
                                               ctx->segments[i].source_file->filename
                                                   ? ctx->segments[i].source_file->filename
                                                   : "<input>";
                        fprintf(stderr,
                                "Error: Segment '%s' from '%s' requires %s, "
                                "but link target is %s\n",
                                seg->seg_name, filename,
                                lib65816_cpu_name(required),
                                lib65816_cpu_name(ctx->options.cpu_target));
                        ctx->error_count++;
                    }
                    continue;
                }

                link_warn_untagged_segment_opcodes(ctx, seg);
            }
        }
    }

    if (ctx->error_count > 0) {
        return -1;
    }

    link_group_by_loadname(ctx);   /* LNK-38 */

    /* Sort segments by type (CODE → DATA → INIT → etc.) */
    sort_segments(ctx);

    /* Parse linker script if provided */
    if (ctx->options.script_file) {
        if (parse_linker_script(ctx->options.script_file, &ctx->script) != 0) {
            return -1;
        }
        /* Script implies ROM mode (sparse placement) and binary output */
        ctx->options.rom_mode = true;
        ctx->options.warn_bank_cross = true;
        if (ctx->options.output_format == LINK_OUTPUT_OMF) {
            ctx->options.output_format = LINK_OUTPUT_BINARY;
        }
        if (ctx->options.verbose) {
            printf("\nLinker script: %s (%d sections)\n",
                   ctx->options.script_file, ctx->script.count);
            for (int i = 0; i < ctx->script.count; i++) {
                printf("  %s -> $%06X\n",
                       ctx->script.sections[i].name,
                       ctx->script.sections[i].address);
            }
        }
    }

    /* Assign addresses */
    if (ctx->options.verbose) {
        printf("\nAddress assignment:\n");
    }
    if (assign_addresses(ctx) < 0) return -1;

    /* Check for segment overlaps — ONLY for a flat absolute BINARY, where all segments
     * share one memory image.  OMF / S16 / load-file outputs are relocated per-segment by
     * the GS/OS loader (and MakeBin places each segment at its own ORG), so segments with
     * different runtime ORGs legitimately "overlap" in the link-time address map — e.g. the
     * GS.OS kernel's scm_main ($00FF5..) vs terminator ($1000), which load to separate places. */
    if (ctx->options.output_format == LINK_OUTPUT_BINARY) {
        if (check_segment_overlaps(ctx) < 0) {
            /* Allocation failed — treat as fatal so we don't silently produce
             * output that might have undetected overlaps. */
            return -1;
        }
    }

    /* Abort if any errors (bank crossing or overlap) */
    if (ctx->error_count > 0) {
        return -1;
    }

    /* Process relocations */
    process_relocations(ctx);

    /* Reloc-time failures (unresolved externals, unknown target segments) are
     * counted by process_relocations() above; the pre-reloc abort runs too
     * early to see them, so they are gated here.
     *
     * BUGFIX 2026-07-22: this was default-OFF (opt-IN via LINK_FAIL_ON_RELOC),
     * so an unresolved external printed "error:" but the linker wrote the
     * broken OMF, reported "0 error(s)", and exited 0 -- caught end-to-end by
     * the value harness (`~MUL16` unresolved yet rc=0). A dropped reloc or
     * unresolved symbol is a wrong/broken byte in the image and must fail.
     * Now abort by default; LINK_ALLOW_UNRESOLVED=1 downgrades to a warning and
     * forces partial output (unresolved sites carry a BRK #$FF trap so they
     * fault cleanly if executed). */
    if (ctx->error_count > 0) {
        const char *allow = getenv("LINK_ALLOW_UNRESOLVED");
        if (allow && *allow && *allow != '0') {
            fprintf(stderr, "warning: %u relocation failure(s) forced through "
                    "(LINK_ALLOW_UNRESOLVED); output image is incomplete\n",
                    (unsigned)ctx->error_count);
        } else {
            fprintf(stderr, "error: %u relocation failure(s); no output written "
                    "(set LINK_ALLOW_UNRESOLVED=1 to force partial output)\n",
                    (unsigned)ctx->error_count);
            return -1;
        }
    }

    /* Generate output.
     *
     * Ledger LNK-02: this return value used to be DISCARDED, so
     * generate_output()'s failures printed to stderr and the link then wrote
     * the file and exited 0 anyway -- the below-base guard added for LNK-02
     * reported the problem and changed nothing.  An error here means the image
     * cannot be built correctly; do not write one. */
    if (generate_output(ctx) < 0) {
        fprintf(stderr, "error: output generation failed; no output written\n");
        return -1;
    }

    /* Ledger LNK-46.  The loader keeps a bank-relative segment's low 16 bits,
     * so a 2-byte unshifted reference into it needs no record: Apple's
     * SYSTEM/FINDER (`-lseg:$1100 FINDER`) has no RELOC2 in FINDER and no
     * 2-byte INTERSEG to it from any other segment.  Only load files. */
    if (ctx->output && ctx->options.output_format != LINK_OUTPUT_BINARY &&
        ctx->options.output_format != LINK_OUTPUT_IIX &&
        (ctx->options.output_format != LINK_OUTPUT_OMF || ctx->options.load_file))
        link_drop_bankrel_reloc16(ctx->output);

    /* Write output file based on format */
    int write_result = -1;
    switch (ctx->options.output_format) {
        case LINK_OUTPUT_TOOL:
            /* COMP-03 / LNK-06: Apple Tool files are ProDOS $BA / aux $0000 and
             * the tool number lives in the TOOLnnn filename, not in OMF bytes.
             * Write ExpressLoad payload (same Process_Reloc shape as TOOL016/018)
             * then a `.meta` sidecar so -T 5 and -T 200 are not identical. */
            if (ctx->options.tool_number == 0 || ctx->options.tool_number > 255) {
                fprintf(stderr,
                    "linkiigs: error: invalid tool number %u (must be 1-255)\n",
                    (unsigned)ctx->options.tool_number);
                write_result = -1;
                break;
            }
            if (ctx->options.verbose) {
                printf("Writing Tool format (ExpressLoad + ProDOS meta), tool %u\n",
                       (unsigned)ctx->options.tool_number);
            }
            write_result = link_write_expressload(ctx->output, ctx->options.output_file,
                                                   0x00000000);
            if (write_result == 0) {
                uint16_t ft = ctx->options.file_type;
                uint32_t ax = ctx->options.aux_type;
                /* Default tool attrs unless user overrode filetype away from S16. */
                if (ft == 0xB3 || ft == 0) {
                    ft = 0xBA;  /* Tool ($B8 is an NDA) */
                    ax = 0x0000;
                }
                uint32_t sz = 0;
                {
                    FILE *tf = fopen(ctx->options.output_file, "rb");
                    if (tf) {
                        if (fseek(tf, 0, SEEK_END) == 0) {
                            long n = ftell(tf);
                            if (n > 0) sz = (uint32_t)n;
                        }
                        fclose(tf);
                    }
                }
                if (link_write_prodos_meta(ctx->options.output_file,
                                           link_path_leaf(ctx->options.output_file),
                                           ft, ax, sz, ctx->options.tool_number) != 0) {
                    write_result = -1;
                } else if (ctx->options.verbose) {
                    printf("  ProDOS meta: filetype=$%02X auxtype=$%04X\n",
                           (unsigned)ft, (unsigned)ax);
                }
            }
            break;

        case LINK_OUTPUT_EXPRESSLOAD:
            /* Sprint 3.4: ExpressLoad format */
            if (ctx->options.verbose) {
                printf("Writing ExpressLoad format\n");
            }
            write_result = link_write_expressload(ctx->output, ctx->options.output_file,
                                                   0x00000000);  /* Base at $00/0000 */
            break;

        case LINK_OUTPUT_BINARY:
            /* Flat binary output - write each segment at its assigned address */
            if (ctx->options.verbose) {
                printf("Writing flat binary format\n");
            }
            write_result = write_binary_from_input_segments(ctx, ctx->options.output_file);
            break;

        case LINK_OUTPUT_S16:
            /* S16 uses standard OMF with S16 file type marker */
            if (ctx->options.verbose) {
                printf("Writing S16 format (OMF with S16 type)\n");
            }
            /* A final GS/OS load file carries no symbol/extern records (the loader
               rejects $E6/$F4/$EB with $110A); the relinkable OMF path leaves this
               false so objects keep their symbols. */
            ctx->output->is_load_file = true;
            /* Ledger LNK-10: liblink_omf_file_write returns BOOL, and the test
             * below is `write_result < 0` -- so `false` (0) never tripped it and a
             * failed write reported success.  Map it to the int contract the other
             * writers use. */
            write_result = liblink_omf_file_write(ctx->output,
                                                  ctx->options.output_file) ? 0 : -1;
            break;

        case LINK_OUTPUT_IIX:
            /* WozIX IIX executable format */
            if (ctx->options.verbose) {
                printf("Writing IIX executable format\n");
            }
            write_result = write_iix_from_input_segments(ctx, ctx->options.output_file);
            break;

        case LINK_OUTPUT_OMF:
        default:
            /* Standard OMF output. With --load-file this is a FINAL GS/OS load
               file and must carry no GLOBAL/ENTRY/EXPR symbol records; without
               it the output stays a relinkable object and keeps them. Only the
               s16 case above ever set this, so an FST, a driver or any plain
               OMF executable linked here shipped symbol records that the
               System Loader rejects with $110A. */
            if (ctx->options.load_file) {
                ctx->output->is_load_file = true;
            }
            /* Ledger LNK-76.  -s / --strip ("Strip symbol information") used to
               be hashed into the incremental cache and never read again, so
               the output kept its GLOBAL/ENTRY records.  Stripping them is
               exactly what makes the file a load file: liblink's is_load_file
               omits the $E6/$F4/$EB records (and writes the loader's
               relocation, BANKSIZE and LOADNAME shapes), the same file -apw
               and --load-file produce. */
            if (ctx->options.strip_symbols) {
                ctx->output->is_load_file = true;
            }
            /* Ledger LNK-10: liblink_omf_file_write returns BOOL, and the test
             * below is `write_result < 0` -- so `false` (0) never tripped it and a
             * failed write reported success.  Map it to the int contract the other
             * writers use. */
            if (ctx->options.omf1) {                 /* LNK-70 */
                write_result = liblink_omf_file_write_apw1(ctx->output,
                                                           ctx->options.output_file) ? 0 : -1;
                if (write_result < 0)
                    fprintf(stderr, "Error: %s\n", liblink_get_error());
            } else {
                write_result = liblink_omf_file_write(ctx->output,
                                                      ctx->options.output_file) ? 0 : -1;
            }
            break;
    }

    if (write_result < 0) {
        fprintf(stderr, "Error: Cannot write output file\n");
        return -1;
    }

    /* GSOS61-49 orgmap, then the human-readable link map. */
    if (write_orgmap_file(ctx) < 0) return -1;

    /* Write map file */
    write_map_file(ctx);

    if (ctx->options.emit_debug_info && ctx->options.debug_info_file) {
        if (link_write_debug_file(ctx) < 0) {
            fprintf(stderr, "Warning: Cannot write debug info: %s\n",
                    ctx->options.debug_info_file);
        }
    }

    /* Sprint 3.3: Show output statistics */
    if (ctx->options.show_stats) {
        printf("\nOutput Statistics:\n");
        printf("  Segments:      %zu\n", ctx->segment_count);
        printf("  Symbols:       %zu\n", ctx->symbol_count);

        /* Count exported symbols */
        size_t exports = 0;
        for (size_t i = 0; i < ctx->symbol_count; i++) {
            if (ctx->symbols[i].exported) exports++;
        }
        printf("  Exports:       %zu\n", exports);

        /* Calculate total size */
        uint32_t total_code = 0;
        for (size_t i = 0; i < ctx->segment_count; i++) {
            total_code += ctx->segments[i].source_seg->bytecnt;
        }
        printf("  Code/Data:     %u bytes\n", total_code);
        printf("  Output:        %s\n", ctx->options.output_file);
    }

    if (ctx->options.verbose) {
        printf("\nLink complete: %s\n", ctx->options.output_file);
    }

    if (ctx->options.incremental && ctx->options.incremental_cache &&
        ctx->incremental_sig_valid) {
        link_cache_write(&ctx->options, ctx->incremental_sig);
    } else if (!ctx->options.incremental) {
        link_invalidate_default_cache(ctx->options.output_file);
        if (ctx->options.incremental_cache) (void)remove(ctx->options.incremental_cache);
    }

    return 0;
}

int link_get_error_count(const link_context_t *ctx) {
    return ctx ? ctx->error_count : 0;
}

int link_get_warning_count(const link_context_t *ctx) {
    return ctx ? ctx->warning_count : 0;
}

const char* link_get_error(const link_context_t *ctx) {
    return ctx ? liblink_get_error() : NULL;
}

/*===========================================================================
 * Tool and ExpressLoad Output Formats
 *===========================================================================*/


/* ProDOS attribute sidecar (same keys as diskiigs extract `.meta`).
 * Apple Tool files are filetype $BA, auxtype $0000; the OMF payload does not
 * carry the tool number (Apple TOOL016/018 confirm), so it is written on its
 * own tool_number line for whatever names the file TOOLnnn. */
static int link_write_prodos_meta(const char *omf_path, const char *leaf_name,
                                  uint16_t file_type, uint32_t aux_type,
                                  uint32_t size_bytes, uint16_t tool_number) {
    char meta_path[1024];
    if (!omf_path || !*omf_path) return -1;
    if (snprintf(meta_path, sizeof(meta_path), "%s.meta", omf_path) >= (int)sizeof(meta_path))
        return -1;
    FILE *f = fopen(meta_path, "w");
    if (!f) {
        fprintf(stderr, "linkiigs: error: cannot write ProDOS meta '%s'\n", meta_path);
        return -1;
    }
    fprintf(f, "name=%s\n", leaf_name && *leaf_name ? leaf_name : "TOOL");
    fprintf(f, "file_type=0x%02X\n", (unsigned)file_type);
    fprintf(f, "aux_type=0x%04X\n", (unsigned)aux_type);
    fprintf(f, "size=%u\n", (unsigned)size_bytes);
    if (tool_number) fprintf(f, "tool_number=%u\n", (unsigned)tool_number);
    fclose(f);
    return 0;
}

static const char *link_path_leaf(const char *path) {
    if (!path) return "";
    const char *slash = strrchr(path, '/');
    const char *bslash = strrchr(path, '\\');
    const char *p = path;
    if (slash && slash + 1 > p) p = slash + 1;
    if (bslash && bslash + 1 > p) p = bslash + 1;
    return p;
}
/**
 * Write Tool file with ExpressLoad format
 * Uses liblink's tool writing functionality
 */
static int link_write_tool(link_context_t *ctx, const char *path,
                           uint16_t tool_num, uint16_t version) {
    const liblink_omf_file_t *omf = ctx->output;

    /* Build link map for tool writing */
    liblink_map_t *map = liblink_map_create();
    if (!map) {
        fprintf(stderr, "Error: Failed to create link map for tool output\n");
        return -1;
    }

    /* Add segments to link map */
    for (size_t i = 0; i < omf->segment_count; i++) {
        liblink_segment_t *seg = omf->segments[i];
        if (seg) {
            liblink_map_add_segment(map, seg, path);
        }
    }

    /* Build liblink symbol table from linker's resolved symbols */
    liblink_symbol_table_t *symbols = liblink_symbol_table_create();
    if (symbols) {
        for (size_t i = 0; i < ctx->symbol_count; i++) {
            const link_symbol_t *sym = &ctx->symbols[i];
            if (sym->defined && sym->exported) {
                liblink_symbol_table_add(symbols, sym->name, sym->value,
                                         sym->segment, LIBLINK_SYMBOL_EXPORTED);
            } else if (sym->defined) {
                liblink_symbol_table_add(symbols, sym->name, sym->value,
                                         sym->segment, LIBLINK_SYMBOL_DEFINED);
            }
        }
    }

    /* Configure tool writing */
    liblink_tool_config_t config;
    liblink_tool_config_init(&config, path, tool_num);
    config.use_expressload = true;

    /* Write using liblink's tool writer */
    bool result = liblink_tool_write_from_map(&config, map, symbols);
    liblink_map_free(map);
    if (symbols) {
        liblink_symbol_table_free(symbols);
    }

    if (!result) {
        fprintf(stderr, "Error: Tool file format write failed\n");
        return -1;
    }

    (void)version;  /* For future use */
    return 0;
}

/**
 * Encode ExpressLoad RelocDict for one segment.
 * Apple ExpressLoad Process_Reloc walks these after LCONST (same opcodes as
 * a load file).  GSOS61-44 packs dense runs with the same emitter the OMF
 * load-file writer uses, and rewrites the landed patch bytes in `image`
 * (the ExpressLoad segment copy, after the ~JumpTable segnum rewrite).
 * Returns malloc'd blob (caller frees); *out_len set. NULL + len 0 if empty
 * or on failure (the caller treats NULL with a non-empty reloc set as error).
 *
 * Ledger LOOPA-02: `el_segnum` maps a pre-ExpressLoad segment number to the
 * number that segment carries in the ExpressLoad file (`~ExpressLoad` is
 * SEGNUM 1, so every load segment moves up).  Apple's ExpressLoad loader
 * resolves a reference via get_seg_base, which indexes the header entry table
 * at segnum-2 (GS.OS/Loader/ExpressLoad.a), and the plain loader by SEGNUM, so
 * a reference written with the old number names the segment before its
 * target.  A reference to another load file (file_num > 1) is not renumbered.
 * file_num 0/1 is the current file; the shared emitter treats file_num != 1
 * as a full INTERSEG, so those are normalised to 1 before it runs.
 */
static uint8_t *link_encode_express_reloc_dict(const liblink_segment_t *seg,
                                               const uint16_t *el_segnum,
                                               uint8_t *image, size_t image_len,
                                               bool linked_at_zero,
                                               uint32_t *out_len) {
    *out_len = 0;
    if (!seg) return NULL;
    size_t n = seg->reloc_count + seg->interseg_count;
    if (n == 0) return NULL;

    liblink_interseg_t *mapped = NULL;
    if (seg->interseg_count) {
        mapped = (liblink_interseg_t *)malloc(seg->interseg_count * sizeof(*mapped));
        if (!mapped) return NULL;
        for (size_t i = 0; i < seg->interseg_count; i++) {
            mapped[i] = seg->intersegs[i];
            if (mapped[i].file_num <= 1) {
                uint16_t target = el_segnum ? el_segnum[mapped[i].seg_num] : 0;
                if (target == 0) {
                    fprintf(stderr,
                        "linkiigs: error: segment '%s' references segment %u at "
                        "offset $%X, which the ExpressLoad file does not contain\n",
                        seg->seg_name[0] ? seg->seg_name : "?",
                        (unsigned)mapped[i].seg_num, (unsigned)mapped[i].offset);
                    free(mapped);
                    return NULL;
                }
                mapped[i].file_num = 1;
                mapped[i].seg_num = target;
            }
        }
    }

    uint8_t *buf = NULL;
    size_t len = 0;
    /* LNK-32: this segment's own number in the ExpressLoad file. */
    uint16_t own = el_segnum ? el_segnum[seg->seg_num] : seg->seg_num;
    bool ok = liblink_emit_load_reloc_records_seg(
        image, image_len,
        seg->relocs, seg->reloc_count,
        mapped, seg->interseg_count,
        own,
        &buf, &len);
    free(mapped);
    if (!ok) return NULL;
    /* LNK-33: the plain load-file writer's LNK-29 field rule, here too. */
    if (linked_at_zero) liblink_load_fields_unshifted(image, image_len, buf, len);
    *out_len = (uint32_t)len;
    return buf;
}

/**
 * Write ExpressLoad format OMF
 * Uses liblink's ExpressLoad functionality
 */
static int link_write_expressload(const liblink_omf_file_t *omf, const char *path,
                                  uint32_t base_address) {
    /* Create ExpressLoad structure */
    liblink_expressload_t *el = liblink_expressload_create();
    if (!el) {
        fprintf(stderr, "Error: Failed to create ExpressLoad structure\n");
        return -1;
    }

    /* Ledger LNK-06 / COMP-03: emit RelocDict (cRELOC/cINTERSEG[/RELOC/INTERSEG])
     * after LCONST so ExpressLoad Process_Reloc can apply fixups. Still refuse
     * unresolved externs — those need symbol records the ExpressLoad writer
     * does not emit. */
    for (size_t i = 0; i < omf->segment_count; i++) {
        const liblink_segment_t *seg = omf->segments[i];
        if (!seg) continue;
        if (seg->extern_ref_count) {
            fprintf(stderr,
                "linkiigs: error: segment '%s' carries %zu unresolved extern "
                "reference(s); ExpressLoad writer cannot represent them\n",
                seg->seg_name[0] ? seg->seg_name : "?",
                seg->extern_ref_count);
            fprintf(stderr,
                "  resolve symbols first, or use --format omf (or s16)\n");
            liblink_expressload_free(el);
            return -1;
        }
    }

    /* Ledger LOOPA-02.  ~ExpressLoad is SEGNUM 1, so the load segments are
     * renumbered 2..N+1 in the order they are written.  Every record that
     * names a segment of this file must use the NEW number: INTERSEG/cINTERSEG
     * in the RelocDict (encoded below) and the SegNum of each ~JumpTable entry
     * (ExpressLoad's JumpLoad indexes the header table at SegNum-2, Jump.a, and
     * Apple's shipped FINDER names its dynamic segments 12..14 there).  The
     * writer used to copy the pre-ExpressLoad numbers through, so every
     * reference named the segment BEFORE its target.  `el_segnum[old]` is the
     * new number, 0 if the segment is not in the file. */
    uint16_t *el_segnum = (uint16_t *)calloc(65536, sizeof(uint16_t));
    if (!el_segnum) {
        liblink_expressload_free(el);
        return -1;
    }
    {
        uint32_t next = 2;
        for (size_t i = 0; i < omf->segment_count; i++) {
            const liblink_segment_t *seg = omf->segments[i];
            if (!seg) continue;
            if (seg->data && seg->data_len > 0) {
                if (next > 0xFFFFu || el_segnum[seg->seg_num] != 0) {
                    fprintf(stderr,
                        "linkiigs: error: segment '%s' (number %u) cannot be "
                        "numbered uniquely in the ExpressLoad file\n",
                        seg->seg_name[0] ? seg->seg_name : "?", (unsigned)seg->seg_num);
                    free(el_segnum);
                    liblink_expressload_free(el);
                    return -1;
                }
                el_segnum[seg->seg_num] = (uint16_t)next++;
            } else if (seg->length > 0 || seg->resspc > 0) {
                /* A segment of reserved space only would otherwise be dropped
                 * silently: the program would run without memory it declared,
                 * and every later segment would move down a number. */
                fprintf(stderr,
                    "linkiigs: error: segment '%s' has no file data (LENGTH $%X); "
                    "the ExpressLoad writer cannot represent it -- use --format s16\n",
                    seg->seg_name[0] ? seg->seg_name : "?",
                    (unsigned)(seg->length ? seg->length : seg->resspc));
                free(el_segnum);
                liblink_expressload_free(el);
                return -1;
            }
        }
    }

    /* Add segments + RelocDict */
    for (size_t i = 0; i < omf->segment_count; i++) {
        liblink_segment_t *seg = omf->segments[i];
        if (seg && seg->data && seg->data_len > 0) {
            uint32_t load_addr = base_address + seg->org;
            uint32_t el_index = el->segment_count;
            if (!liblink_expressload_add_segment(el, seg->seg_name, seg->kind,
                                                  load_addr, seg->data,
                                                  (uint32_t)seg->data_len)) {
                /* Dropping it would shift every later segment's number away
                 * from el_segnum[], so this is an error, not a warning. */
                fprintf(stderr, "linkiigs: error: failed to add segment '%s' to ExpressLoad\n",
                        seg->seg_name);
                free(el_segnum);
                liblink_expressload_free(el);
                return -1;
            }
            el->entries[el_index].align = seg->align;   /* LNK-49 */
            if (el->entries[el_index].segment_num != el_segnum[seg->seg_num]) {
                fprintf(stderr, "linkiigs: internal error: ExpressLoad numbering "
                        "disagrees for '%s'\n", seg->seg_name);
                free(el_segnum);
                liblink_expressload_free(el);
                return -1;
            }
            /* ~JumpTable entries: UserID(2) FileNum(2) SegNum(2) Offset(4)
             * JSL(4), after an 8-byte header, ending at FileNum == 0. */
            if ((seg->kind & 0x1F) == LIBLINK_KIND_JUMPTAB) {
                uint8_t *jd = el->entries[el_index].data;
                uint32_t jl = el->entries[el_index].file_size;
                for (uint32_t o = 8; o + 14 <= jl; o += 14) {
                    uint16_t fnum = (uint16_t)(jd[o + 2] | (jd[o + 3] << 8));
                    if (fnum == 0) break;
                    if (fnum != 1) continue;
                    uint16_t old = (uint16_t)(jd[o + 4] | (jd[o + 5] << 8));
                    uint16_t nw = el_segnum[old];
                    if (nw == 0) {
                        fprintf(stderr,
                            "linkiigs: error: ~JumpTable entry at $%X names segment "
                            "%u, which the ExpressLoad file does not contain\n",
                            (unsigned)o, (unsigned)old);
                        free(el_segnum);
                        liblink_expressload_free(el);
                        return -1;
                    }
                    jd[o + 4] = (uint8_t)(nw & 0xFF);
                    jd[o + 5] = (uint8_t)(nw >> 8);
                }
            }
            /* Preserve OMF LENGTH/RESSPC when they diverge from file data
             * (ORCA ResSpc!=0 inventory; LENGTH may exceed data_len via DS). */
            {
                uint32_t mem = seg->length ? seg->length : (uint32_t)seg->data_len;
                if (mem < (uint32_t)seg->data_len) mem = (uint32_t)seg->data_len;
                /* LNK-69: the loader allocates LENGTH only (RESSPC unused). */
                if (mem < (uint32_t)seg->data_len + seg->resspc)
                    mem = (uint32_t)seg->data_len + seg->resspc;
                if (!liblink_expressload_set_mem_meta(el, el_index, mem, seg->resspc)) {
                    fprintf(stderr,
                        "linkiigs: error: failed to set LENGTH/RESSPC for '%s'\n",
                        seg->seg_name[0] ? seg->seg_name : "?");
                    free(el_segnum);
                    liblink_expressload_free(el);
                    return -1;
                }
            }
            uint32_t dict_len = 0;
            uint8_t *dict = link_encode_express_reloc_dict(
                seg, el_segnum,
                el->entries[el_index].data,
                el->entries[el_index].file_size,
                omf->image_base == 0,
                &dict_len);
            if (!dict && seg->reloc_count + seg->interseg_count > 0) {
                fprintf(stderr,
                    "linkiigs: error: cannot encode the RelocDict for '%s'\n",
                    seg->seg_name[0] ? seg->seg_name : "?");
                free(el_segnum);
                liblink_expressload_free(el);
                return -1;
            }
            if (dict_len > 0 && dict) {
                if (!liblink_expressload_set_reloc_dict(el, el_index, dict, dict_len)) {
                    fprintf(stderr,
                        "linkiigs: error: failed to attach RelocDict for '%s'\n",
                        seg->seg_name[0] ? seg->seg_name : "?");
                    free(dict);
                    free(el_segnum);
                    liblink_expressload_free(el);
                    return -1;
                }
            }
            free(dict);
        }
    }
    free(el_segnum);

    /* Write ExpressLoad file */
    bool result = liblink_expressload_write_file(path, el);
    liblink_expressload_free(el);

    if (!result) {
        fprintf(stderr, "Error: ExpressLoad format write failed\n");
        return -1;
    }

    return 0;
}
