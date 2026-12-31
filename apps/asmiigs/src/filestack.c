/**
 * @file filestack.c
 * @brief File Stack for Include File Handling
 */

#include "lib65816_util.h"
#include "platform_compat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#endif

/*===========================================================================
 * File Stack Entry
 *===========================================================================*/

#define MAX_INCLUDE_DEPTH 32
#define MAX_LINE_LENGTH   1024

typedef struct {
    FILE       *fp;
    char       *filename;
    int         line_number;
    int         macro_args_seed;
    int         macro_args_policy;
    char        line_buffer[MAX_LINE_LENGTH];
} file_entry_t;

typedef struct {
    file_entry_t  entries[MAX_INCLUDE_DEPTH];
    int           depth;
    int           macro_args_default;
    int           macro_args_map_count;
    struct { char *path; int policy; } macro_args_map[64];

    /* Include search paths */
    const char  **include_paths;
    int           include_path_count;

    /* Dependency tracking for -MD */
    char        **dep_files;
    int           dep_file_count;
    int           dep_file_capacity;

    /* Ledger ASM-01: a line that overran the fixed buffer.  Recorded here
     * because readline() returns a plain char* and has nowhere else to say
     * so; the caller drains it into a located error. */
    bool          overflow_pending;
    int           overflow_line;
} file_stack_t;

/*===========================================================================
 * File Stack Functions
 *===========================================================================*/

file_stack_t* filestack_create(void) {
    file_stack_t *fs = (file_stack_t*)alloc_zero(sizeof(file_stack_t));
    if (fs) fs->macro_args_default = -1;
    return fs;
}

void filestack_free(file_stack_t *fs) {
    if (!fs) return;

    /* Close all open files */
    for (int i = 0; i < fs->depth; i++) {
        if (fs->entries[i].fp) {
            fclose(fs->entries[i].fp);
        }
        free(fs->entries[i].filename);
    }

    /* Free dependency tracking */
    for (int i = 0; i < fs->dep_file_count; i++) {
        free(fs->dep_files[i]);
    }
    free(fs->dep_files);
    for (int i = 0; i < fs->macro_args_map_count; i++)
        free(fs->macro_args_map[i].path);

    free(fs);
}

void filestack_add_include_path(file_stack_t *fs, const char *path) {
    /* Note: Simplified - in real implementation, would dynamically allocate */
    (void)fs;
    (void)path;
}

void filestack_set_include_paths(file_stack_t *fs, const char **paths, int count) {
    if (!fs) return;
    fs->include_paths = paths;
    fs->include_path_count = count;
}

/* Exact resolved-file keys, never include basenames or body heuristics. */
static char *macro_args_path_key(const char *path) {
#ifdef _WIN32
    return _fullpath(NULL, path, 0);
#else
    return realpath(path, NULL);
#endif
}

static bool macro_args_same_path(const char *a, const char *b) {
#ifdef _WIN32
    return strcasecmp_portable(a, b) == 0;
#else
    /* realpath() keeps the spelling it was given, so on a case-insensitive
     * mount (WSL drvfs, macOS APFS) 'm16.util' and 'M16.Util' are one file
     * under two keys and the ORCA policy silently fell back to MPW quoting
     * (asmiigs_gsos_corpus: str 'OK' -> DC C''OK''). Same file = same inode. */
    if (strcmp(a, b) == 0) return true;
    struct stat sa, sb;
    return stat(a, &sa) == 0 && stat(b, &sb) == 0 &&
           sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
#endif
}

int filestack_configure_macro_args(file_stack_t *fs, const char *const *specs,
                                  int count, int default_policy) {
    if (!fs || count < 0 || count > 64) return -1;
    fs->macro_args_default = default_policy;
    for (int i = 0; i < count; i++) {
        const char *spec = specs[i];
        int policy;
        const char *path;
        if (spec && strncasecmp(spec, "orca:", 5) == 0) {
            policy = 1; path = spec + 5;
        } else if (spec && strncasecmp(spec, "mpw:", 4) == 0) {
            policy = 0; path = spec + 4;
        } else {
            set_error("--macro-args requires orca:<file> or mpw:<file>");
            return -1;
        }
        FILE *check = *path ? fopen(path, "rb") : NULL;
        if (!check) {
            set_error("--macro-args file is not readable: %s", path);
            return -1;
        }
        fclose(check);
        char *key = macro_args_path_key(path);
        if (!key) { set_error("Cannot resolve --macro-args file: %s", path); return -1; }
        bool duplicate = false;
        for (int j = 0; j < fs->macro_args_map_count; j++) {
            if (!macro_args_same_path(key, fs->macro_args_map[j].path)) continue;
            if (fs->macro_args_map[j].policy != policy) {
                set_error("Conflicting --macro-args mappings for %s", path);
                free(key); return -1;
            }
            duplicate = true;
            break;
        }
        if (duplicate) { free(key); continue; }
        int n = fs->macro_args_map_count++;
        fs->macro_args_map[n].path = key;
        fs->macro_args_map[n].policy = policy;
    }
    return 0;
}

static int macro_args_seed_for_file(file_stack_t *fs, const char *path) {
    if (!fs->macro_args_map_count) return fs->macro_args_default;
    char *key = macro_args_path_key(path);
    if (!key) { set_error("Cannot resolve macro argument policy for %s", path); return -2; }
    int policy = fs->macro_args_default;
    for (int i = 0; i < fs->macro_args_map_count; i++)
        if (macro_args_same_path(key, fs->macro_args_map[i].path)) {
            policy = fs->macro_args_map[i].policy;
            break;
        }
    free(key);
    return policy;
}

int filestack_macro_args(file_stack_t *fs) {
    return fs && fs->depth ? fs->entries[fs->depth - 1].macro_args_policy : -1;
}

bool filestack_set_macro_args(file_stack_t *fs, int policy) {
    if (!fs || !fs->depth || policy < -2 || policy > 1) return false;
    file_entry_t *entry = &fs->entries[fs->depth - 1];
    entry->macro_args_policy = policy == -2 ? entry->macro_args_seed : policy;
    return true;
}

/* Get directory from file path */
static void get_directory(const char *filepath, char *dir, size_t dir_size) {
    if (!filepath || !dir || dir_size == 0) return;

    /* Find last path separator */
    const char *last_sep = NULL;
    for (const char *p = filepath; *p; p++) {
        if (*p == '/' || *p == '\\') {
            last_sep = p;
        }
    }

    if (last_sep) {
        size_t len = last_sep - filepath;
        if (len >= dir_size) len = dir_size - 1;
        memcpy(dir, filepath, len);
        dir[len] = '\0';
    } else {
        dir[0] = '.';
        dir[1] = '\0';
    }
}

/* Convert ProDOS path notation to native path
 * :: = parent directory (..)
 * :  = path separator (/)
 * Leading : is stripped (relative path marker)
 */
static void convert_prodos_path(const char *src, char *dst, size_t dst_size) {
    if (!src || !dst || dst_size == 0) return;

    /* If doesn't start with :, just copy as-is */
    if (src[0] != ':') {
        safe_strcpy(dst, src, dst_size);
        return;
    }

    size_t di = 0;
    const char *p = src;

    /* Count leading colons to determine parent directory depth
     * Mac path notation:
     *   :file = relative to current directory (0 up)
     *   ::file = parent directory (1 up)
     *   :::file = grandparent directory (2 up)
     *   ::::file = great-grandparent directory (3 up)
     * Rule: (n-1) parent directories for n leading colons
     */
    int colon_count = 0;
    while (p[colon_count] == ':') colon_count++;
    p += colon_count;  /* Skip all leading colons */
    
    int parent_levels = colon_count - 1;
    for (int i = 0; i < parent_levels && di < dst_size - 4; i++) {
        if (di > 0) dst[di++] = '/';
        dst[di++] = '.';
        dst[di++] = '.';
    }

    /* Add separator if we had .. and more path follows */
    if (di > 0 && *p && *p != ':') {
        dst[di++] = '/';
    }

    /* Copy rest, converting : to / */
    while (*p && di < dst_size - 1) {
        if (*p == ':') {
            dst[di++] = '/';
        } else {
            dst[di++] = *p;
        }
        p++;
    }

    dst[di] = '\0';
}


/* Ledger HOST-01 / ASM-CI (2026-09-06).  Apple and ORCA sources name includes
 * in whatever case the author typed (`e16.locator`); the files on disk keep
 * the canonical ORCA casing (`E16.Locator`).  Windows fopen is case-blind, so
 * the corpus gates never noticed.  On a case-sensitive Linux volume the exact
 * open fails and ROSETTA_ORCA_MODE=compat (stdlib/orca-compat/) lost dozens of
 * modules to "Cannot include file". Directory components of converted Mac
 * paths can differ in case too. Keep exact matches and the original search
 * order, and only look up missing components. */
#ifndef _WIN32
static int fold_include_path(char *path) {
    for (char *part = path; *part; ) {
        if (*part == '/') {
            part++;
            continue;
        }
        char *end = part + strcspn(part, "/");
        char saved = *end;
        *end = '\0';
        struct stat st;
        if (stat(path, &st) != 0) {
            if (errno != ENOENT) return 0;
            DIR *dir;
            if (part == path || part == path + 1) {
                dir = opendir(part == path ? "." : "/");
            } else {
                part[-1] = '\0';
                dir = opendir(path);
                part[-1] = '/';
            }
            if (!dir) return 0;
            int found = 0;
            struct dirent *ent;
            while ((ent = readdir(dir)) != NULL) {
                if (strcasecmp_portable(ent->d_name, part) != 0) continue;
                /* Two spellings on a case-sensitive volume are ambiguous.
                 * Never choose one based on directory enumeration order. */
                if (found || strlen(ent->d_name) != (size_t)(end - part)) {
                    found = 0;
                    break;
                }
                memcpy(part, ent->d_name, (size_t)(end - part));
                found = 1;
            }
            closedir(dir);
            if (!found) return 0;
        }
        *end = saved;
        part = end;
    }
    return 1;
}
#endif

static FILE *fopen_casefold(const char *full_path, char *resolved_path,
                            size_t path_size) {
    if (!full_path || !*full_path) return NULL;
    FILE *fp = fopen(full_path, "rb");
#ifndef _WIN32
    char actual[1024];
    if (!fp && errno == ENOENT && strpbrk(full_path, "/\\")) {
        if (strlen(full_path) >= sizeof(actual)) return NULL;
        safe_strcpy(actual, full_path, sizeof(actual));
        for (char *p = actual; *p; ++p)
            if (*p == '\\') *p = '/';
        if (!fold_include_path(actual)) return NULL;
        fp = fopen(actual, "rb");
        full_path = actual;
    }
    /* EXT-07: reject directories on both exact and folded lookups. */
    if (fp) {
        struct stat st;
        if (fstat(fileno(fp), &st) != 0 || S_ISDIR(st.st_mode)) {
            fclose(fp);
            return NULL;
        }
    }
#endif
    if (fp && resolved_path && path_size)
        safe_strcpy(resolved_path, full_path, path_size);
    return fp;
}


/** Join dir and name into out.  Returns 0 on success, -1 when the join does
 *  not fit (external audit 2026-12-17, EXT-07: a truncated join used to be
 *  opened and could name a different file). */
static int s_join_too_long;

static int path_join_checked(char *out, size_t out_size,
                             const char *dir, const char *name) {
    int n = snprintf(out, out_size, "%s/%s", dir, name);
    if (n < 0 || (size_t)n >= out_size) {
        s_join_too_long = 1;
        set_error("include path too long (%d characters, limit %zu)",
                  n, out_size - 1);
        return -1;
    }
    return 0;
}

static FILE* try_open_file(const char *name, const char *current_file,
                           const char **paths, int path_count,
                           char *resolved_path, size_t path_size) {
    /* Convert ProDOS notation to native path */
    char native_name[1024];
    /* EXT-07: a ProDOS/MPW name expands (:: -> ../) but never past the
     * buffer; a name that would not fit is refused, not cut. */
    if (strlen(name) * 2 + 4 >= sizeof(native_name)) {
        s_join_too_long = 1;
        set_error("include path too long (%zu characters)", strlen(name));
        return NULL;
    }
    convert_prodos_path(name, native_name, sizeof(native_name));

    /* Try direct path first (case-fold when a directory is present). */
    FILE *fp = fopen_casefold(native_name, resolved_path, path_size);
    if (fp) {
        return fp;
    }

    /* Try directory of current file (if we're inside an include) */
    if (current_file) {
        char current_dir[1024];
        get_directory(current_file, current_dir, sizeof(current_dir));
        char full_path[1024];
        if (path_join_checked(full_path, sizeof(full_path), current_dir, native_name) < 0)
            return NULL;   /* EXT-07: refuse a truncated join */
        fp = fopen_casefold(full_path, resolved_path, path_size);
        if (fp) {
            return fp;
        }
    }

    /* Try each include path */
    for (int i = 0; i < path_count; i++) {
        char full_path[1024];
        if (path_join_checked(full_path, sizeof(full_path), paths[i], native_name) < 0)
            return NULL;   /* EXT-07: refuse a truncated join */
        fp = fopen_casefold(full_path, resolved_path, path_size);
        if (fp) {
            return fp;
        }
    }


    /* Renamed-on-the-host fallback (missing-library audit, 2026-10-25).  A Mac
     * name may contain '/' (`SCSI Set Vol/Disk`); the archive stores that file
     * as `SCSI Set Vol_Disk`.  Only reached after every normal lookup failed,
     * so a real directory/file pair still wins.  Not applied to parent-relative
     * (`../`) names. */
    if (strchr(native_name, '/') && strncmp(native_name, "..", 2) != 0 &&
        native_name[0] != '/') {
        char renamed[1024];
        safe_strcpy(renamed, native_name, sizeof(renamed));
        for (char *q = renamed; *q; q++) if (*q == '/') *q = '_';
        char full_path[1024];
        fp = fopen_casefold(renamed, resolved_path, path_size);
        if (fp) return fp;
        if (current_file) {
            char current_dir[1024];
            get_directory(current_file, current_dir, sizeof(current_dir));
            if (path_join_checked(full_path, sizeof(full_path), current_dir, renamed) < 0)
                return NULL;   /* EXT-07 */
            fp = fopen_casefold(full_path, resolved_path, path_size);
            if (fp) return fp;
        }
        for (int i = 0; i < path_count; i++) {
            if (path_join_checked(full_path, sizeof(full_path), paths[i], renamed) < 0)
                return NULL;   /* EXT-07 */
            fp = fopen_casefold(full_path, resolved_path, path_size);
            if (fp) return fp;
        }
    }

    /* Fallback: If path contains "../", try searching include paths with just
     * the portion after the parent-directory references.
     * E.g., "../../ControlMgr/CtlCustomEqus.asm" -> "ControlMgr/CtlCustomEqus.asm"
     * This handles Mac paths like ":::ControlMgr:file.asm" that convert to relative
     * paths with ../ prefixes that don't combine well with include paths.
     */
    const char *stripped = native_name;
    while (stripped[0] == '.' && stripped[1] == '.' &&
           (stripped[2] == '/' || stripped[2] == '\\')) {
        stripped += 3;  /* Skip "../" or "..\" */
    }
    if (stripped != native_name && *stripped) {
        /* We stripped some parent dirs, try with the shorter path */
        for (int i = 0; i < path_count; i++) {
            char full_path[1024];
            if (path_join_checked(full_path, sizeof(full_path), paths[i], stripped) < 0)
                return NULL;   /* EXT-07: refuse a truncated join */
            fp = fopen_casefold(full_path, resolved_path, path_size);
        if (fp) {
            return fp;
        }
        }
    }

    /* Final fallback: try just the basename (last path component) against
     * each include path + the current file's directory.  MPW-style paths
     * can name directories that no longer exist in the distributed archive
     * (e.g. ":::zzMain Source:All.game.macros" where the "zzMain Source"
     * parent dir wasn't included, but All.game.macros sits right next to
     * the file doing the include).  Looking up by basename picks up the
     * file wherever it actually lives. */
    const char *basename = native_name;
    /* MPW/ORCA colon-path detection: a filename like
     *   :lang:orca:libraries:ainclude:e16.sane
     * uses `:` as the path separator (Mac/MPW convention, predates the
     * slash path convention ORCA later added).  When we see a leading
     * colon or multiple interior colons, treat `:` as a separator and
     * peel back to the last component for basename fallback.  Skip this
     * if the second char is `:` (could be a Windows drive spec) and
     * nothing else hints at MPW syntax. */
    {
        const char *mpw_sep = NULL;
        bool looks_mpw = (native_name[0] == ':');
        if (!looks_mpw) {
            /* More than one `:` with no drive-letter structure */
            int colons = 0;
            for (const char *q = native_name; *q; q++) {
                if (*q == ':') colons++;
            }
            /* 2+ colons that are not at position 1 = MPW path */
            if (colons >= 2 &&
                !(native_name[0] && native_name[1] == ':' &&
                  (native_name[2] == '/' || native_name[2] == '\\'))) {
                looks_mpw = true;
            }
        }
        if (looks_mpw) {
            for (const char *p = native_name; *p; p++) {
                if (*p == ':') mpw_sep = p + 1;
            }
            if (mpw_sep && *mpw_sep) basename = mpw_sep;
        }
    }
    for (const char *p = basename; *p; p++) {
        if (*p == '/' || *p == '\\') basename = p + 1;
    }

    /* Also honor known source-archive renames: several GSToolbox/Animation
     * sources were written when the project used "game.*" filenames, but
     * the files on disk were later renamed to "anim.*".  The source files
     * that include the old names never got updated.  Rather than ask the
     * user to rename files or add per-file -I tricks, try the new name
     * here as a last resort.  Matched case-insensitively. */
    struct file_alias { const char *old_name; const char *new_name; };
    static const struct file_alias aliases[] = {
        /* GSToolbox/Animation — project was renamed from "Game" to "Anim"
         * but the INCLUDE lines in IOLib.Aii and InitSeg.aii still use
         * the old "game" names. */
        {"game.macros",   "anim.macros"},
        {"Game.Equates",  "anim.equates"},
        {"Game.Globals",  "anim.globals"},
        {"game.equates",  "anim.equates"},
        {"game.globals",  "anim.globals"},
        /* GSFirmware/ATALK/PORT7.aii asks for Monitor.macros.aii — that
         * file was never distributed, but GSFirmware's Firmware.macros.aii
         * sibling provides the only macro PORT7 actually uses (FillTo). */
        {"Monitor.macros.aii", "Firmware.macros.aii"},
        {"monitor.macros.aii", "firmware.macros.aii"},
        /* GNO lsaneglue sources do `mcopy findfpcp.mac` and `mcopy
         * saneglue.mac` but those files were never distributed — the
         * csub/ret macros they rely on live in libc/stdlib/fpspecnum.mac
         * (identical ORCA standard boilerplate used across the lsaneglue
         * and stdlib builds). */
        {"findfpcp.mac", "fpspecnum.mac"},
        {"saneglue.mac", "fpspecnum.mac"},
        /* GNO bin/mkdir/mkdir2.asm uses `mcopy mkdir.mac` but the
         * distributed file is mkdir2.mac (source file was renamed but
         * the include line was not). */
        {"mkdir.mac", "mkdir2.mac"},
        {NULL, NULL}
    };
    const char *aliased = NULL;
    if (basename && *basename) {
        for (int ai = 0; aliases[ai].old_name; ai++) {
            if (strcasecmp_portable(basename, aliases[ai].old_name) == 0) {
                aliased = aliases[ai].new_name;
                break;
            }
        }
    }

    if (basename != native_name && *basename) {
        /* Try current file's directory */
        if (current_file) {
            char current_dir[1024];
            get_directory(current_file, current_dir, sizeof(current_dir));
            char full_path[1024];
            if (path_join_checked(full_path, sizeof(full_path), current_dir, basename) < 0)
                return NULL;   /* EXT-07: refuse a truncated join */
            fp = fopen_casefold(full_path, resolved_path, path_size);
        if (fp) {
            return fp;
        }
        }
        for (int i = 0; i < path_count; i++) {
            char full_path[1024];
            if (path_join_checked(full_path, sizeof(full_path), paths[i], basename) < 0)
                return NULL;   /* EXT-07: refuse a truncated join */
            fp = fopen_casefold(full_path, resolved_path, path_size);
        if (fp) {
            return fp;
        }
        }
    }

    /* Alias resolution: try the renamed filename if basename lookup failed */
    if (aliased) {
        if (current_file) {
            char current_dir[1024];
            get_directory(current_file, current_dir, sizeof(current_dir));
            char full_path[1024];
            if (path_join_checked(full_path, sizeof(full_path), current_dir, aliased) < 0)
                return NULL;   /* EXT-07: refuse a truncated join */
            fp = fopen_casefold(full_path, resolved_path, path_size);
        if (fp) {
            return fp;
        }
        }
        for (int i = 0; i < path_count; i++) {
            char full_path[1024];
            if (path_join_checked(full_path, sizeof(full_path), paths[i], aliased) < 0)
                return NULL;   /* EXT-07: refuse a truncated join */
            fp = fopen_casefold(full_path, resolved_path, path_size);
        if (fp) {
            return fp;
        }
        }
    }

    return NULL;
}

int filestack_push(file_stack_t *fs, const char *filename) {
    if (!fs || !filename) return -1;

    if (fs->depth >= MAX_INCLUDE_DEPTH) {
        set_error("Include nesting too deep");
        return -1;
    }

    /* Get current file for relative path resolution */
    const char *current_file = NULL;
    if (fs->depth > 0) {
        current_file = fs->entries[fs->depth - 1].filename;
    }

    char resolved[1024];
    s_join_too_long = 0;
    FILE *fp = try_open_file(filename, current_file,
                             fs->include_paths, fs->include_path_count,
                             resolved, sizeof(resolved));
    if (!fp) {
        /* EXT-07: keep the "include path too long" reason when that is why. */
        if (!s_join_too_long)
            set_error("Cannot open file: %s", filename);
        return -1;
    }

    file_entry_t *entry = &fs->entries[fs->depth];
    entry->fp = fp;
    entry->filename = strdup_safe(resolved);
    entry->line_number = 0;
    entry->macro_args_seed = macro_args_seed_for_file(fs, resolved);
    if (entry->macro_args_seed == -2) {
        fclose(fp); entry->fp = NULL;
        free(entry->filename); entry->filename = NULL;
        return -1;
    }
    entry->macro_args_policy = entry->macro_args_seed;

    /* Record dependency (deduplicate) */
    {
        bool found = false;
        for (int i = 0; i < fs->dep_file_count; i++) {
            if (strcmp(fs->dep_files[i], resolved) == 0) {
                found = true;
                break;
            }
        }
        if (!found) {
            if (fs->dep_file_count >= fs->dep_file_capacity) {
                int new_cap = fs->dep_file_capacity ? fs->dep_file_capacity * 2 : 16;
                char **new_arr = (char**)realloc(fs->dep_files, new_cap * sizeof(char*));
                if (new_arr) {
                    fs->dep_files = new_arr;
                    fs->dep_file_capacity = new_cap;
                } else {
                    static bool warned = false;
                    if (!warned) {
                        fprintf(stderr,
                            "warning: out of memory growing dependency list; "
                            ".d output may be incomplete\n");
                        warned = true;
                    }
                }
            }
            if (fs->dep_file_count < fs->dep_file_capacity) {
                fs->dep_files[fs->dep_file_count++] = strdup_safe(resolved);
            }
        }
    }

    fs->depth++;
    return 0;
}

int filestack_pop(file_stack_t *fs) {
    if (!fs || fs->depth <= 0) return -1;

    fs->depth--;
    file_entry_t *entry = &fs->entries[fs->depth];

    if (entry->fp) {
        fclose(entry->fp);
        entry->fp = NULL;
    }
    free(entry->filename);
    entry->filename = NULL;

    return 0;
}

/* Ledger ASM-149.  Finish the top file early: its stream is moved to EOF,
 * so the next read pops it exactly as a natural end of file would. */
void filestack_end_top(file_stack_t *fs) {
    if (!fs || fs->depth <= 0 || !fs->entries[fs->depth - 1].fp) return;
    (void)fseek(fs->entries[fs->depth - 1].fp, 0, SEEK_END);
}

/* ASM-163: a character that can be part of a name or number. */
static bool fs_word_char(int c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
           c == '_' || c == '@' || c == '~' || c == '$' || c == '%' || (unsigned char)c >= 0x80;
}

const char* filestack_readline(file_stack_t *fs) {
    if (!fs) return NULL;

    while (fs->depth > 0) {
        file_entry_t *entry = &fs->entries[fs->depth - 1];
        size_t pos = 0;
        bool continuation_indent = false;
        bool continuation_blank = false;   /* ASM-163 */
        int ch;

read_more:
        /* Read line handling CR, LF, CRLF (classic Mac, Unix, Windows) */
        while (pos < sizeof(entry->line_buffer) - 1) {
            ch = fgetc(entry->fp);

            /* A physical continuation line is normally indented back to the
             * source's operand column.  That indentation is layout, not part
             * of the logical expression; retaining several tabs makes the
             * parser's trailing-comment heuristic discard the continuation.
             * Strip only the leading indentation immediately after `\`. */
            if (continuation_indent && (ch == ' ' || ch == '\t')) {
                continuation_blank = true;
                continue;
            }
            if (continuation_indent && ch != '\r' && ch != '\n' && ch != EOF) {
                continuation_indent = false;
                /* Ledger ASM-163.  The indentation still separates two words:
                 * GS.OS SCSI Filter open's `IF character_dvc = true\` /
                 * `AND block_dvc = false THEN` became `trueAND`, one unknown
                 * name, and the IF was taken for the CD and tape drivers (whose
                 * flags make it false), assembling its `Insert Your Code Here.`
                 * placeholder.  One blank between word characters; an operator
                 * or punctuation at either side joins as before. */
                if (continuation_blank && pos > 0 &&
                    pos < sizeof(entry->line_buffer) - 2 &&
                    fs_word_char(entry->line_buffer[pos - 1]) && fs_word_char(ch))
                    entry->line_buffer[pos++] = ' ';
                continuation_blank = false;
            }

            if (ch == EOF) {
                if (pos > 0) {
                    /* Return partial line at end of file */
                    entry->line_buffer[pos] = '\0';
                    entry->line_number++;
                    return entry->line_buffer;
                }
                break;  /* True EOF, no content */
            }

            if (ch == '\r') {
                /* Mac (CR) or Windows (CRLF) line ending */
                int next = fgetc(entry->fp);
                if (next != '\n' && next != EOF) {
                    ungetc(next, entry->fp);  /* Not CRLF, put it back */
                }
                entry->line_buffer[pos] = '\0';
                entry->line_number++;
                /* Check for line continuation (backslash before comment/whitespace)
                 * MPW allows: "expr\   ;comment" to continue on next line
                 * Algorithm: find first ; (not in quotes), strip from there,
                 * then strip trailing whitespace, then check for backslash */
                size_t check_pos = pos;
                /* First find any comment (;) not inside quotes */
                int in_quote = 0;
                char qchar = 0;
                for (size_t i = 0; i < pos; i++) {
                    char c = entry->line_buffer[i];
                    if (in_quote) {
                        if (c == qchar) in_quote = 0;
                    } else if (c == '\'' || c == '"') {
                        in_quote = 1;
                        qchar = c;
                    } else if (c == '\\') {
                        /* ORCA/MAX treats the first unquoted backslash as the
                         * continuation marker; legacy sources put an
                         * un-delimited column comment after it. */
                        check_pos = i + 1;
                        break;
                    } else if (c == ';') {
                        check_pos = i;  /* Strip from here */
                        break;
                    }
                }
                /* Now strip trailing whitespace */
                while (check_pos > 0 && (entry->line_buffer[check_pos-1] == ' ' ||
                       entry->line_buffer[check_pos-1] == '\t')) {
                    check_pos--;
                }
                if (check_pos > 0 && entry->line_buffer[check_pos-1] == '\\') {
                    pos = check_pos - 1;  /* Remove backslash and everything after */
                    continuation_indent = true;
                    goto read_more;  /* Continue reading next line */
                }
                return entry->line_buffer;
            }

            if (ch == '\n') {
                /* Unix (LF) line ending */
                entry->line_buffer[pos] = '\0';
                entry->line_number++;
                /* Check for line continuation (same algorithm as above) */
                size_t check_pos = pos;
                int in_quote = 0;
                char qchar = 0;
                for (size_t i = 0; i < pos; i++) {
                    char c = entry->line_buffer[i];
                    if (in_quote) {
                        if (c == qchar) in_quote = 0;
                    } else if (c == '\'' || c == '"') {
                        in_quote = 1;
                        qchar = c;
                    } else if (c == '\\') {
                        check_pos = i + 1;
                        break;
                    } else if (c == ';') {
                        check_pos = i;
                        break;
                    }
                }
                while (check_pos > 0 && (entry->line_buffer[check_pos-1] == ' ' ||
                       entry->line_buffer[check_pos-1] == '\t')) {
                    check_pos--;
                }
                if (check_pos > 0 && entry->line_buffer[check_pos-1] == '\\') {
                    pos = check_pos - 1;
                    continuation_indent = true;
                    goto read_more;
                }
                return entry->line_buffer;
            }

            entry->line_buffer[pos++] = (char)ch;
        }

        /* Ledger ASM-01: the loop above exits either on a line terminator
         * (which returns) or because the buffer filled.  Reaching here with
         * pos at the cap means the physical line is longer than the buffer:
         * record it, drain the rest of the line so the remainder is NOT handed
         * back as the next logical line, and let the caller fail loudly. */
        if (pos >= sizeof(entry->line_buffer) - 1) {
            /* The loop stopped because the buffer is full, but that does NOT
             * yet mean the line overflowed: a line of exactly (sizeof - 1)
             * characters fills the buffer and is perfectly representable.
             * Peek one character to tell the two apart -- getting this wrong
             * rejects legitimate source, which is a worse failure than the one
             * being fixed.  (Measured before this check: a 1023-character line
             * was refused while 1022 assembled.) */
            int peek = fgetc(entry->fp);
            /* Trailing blanks are layout, not content (first-principles A3):
             * `END` followed by 1,280 blanks is `END`.  Drop blanks that run
             * to the line terminator before judging the length.  If real
             * content follows them the line is a genuine overflow and the
             * blanks are discarded along with the rest of its tail. */
            while (peek == ' ' || peek == '\t')
                peek = fgetc(entry->fp);
            if (peek == EOF || peek == '\n') {
                entry->line_buffer[pos] = '\0';
                entry->line_number++;
                return entry->line_buffer;          /* exactly fits */
            }
            if (peek == '\r') {
                int nxt = fgetc(entry->fp);
                if (nxt != '\n' && nxt != EOF) ungetc(nxt, entry->fp);
                entry->line_buffer[pos] = '\0';
                entry->line_number++;
                return entry->line_buffer;          /* exactly fits (CR/CRLF) */
            }

            /* Genuine overflow.  Record it and DRAIN the rest of the physical
             * line, so its tail is not handed back as the next logical line --
             * which is the silent corruption this guard exists to stop. */
            if (!fs->overflow_pending) {
                fs->overflow_pending = true;
                fs->overflow_line = entry->line_number + 1;
            }
            int drain = peek;
            while (drain != EOF && drain != '\n' && drain != '\r') {
                drain = fgetc(entry->fp);
            }
            if (drain == '\r') {
                int nxt = fgetc(entry->fp);
                if (nxt != '\n' && nxt != EOF) ungetc(nxt, entry->fp);
            }
            entry->line_buffer[pos] = '\0';
            entry->line_number++;
            return entry->line_buffer;
        }

        /* Buffer full - terminate and return */
        if (pos > 0) {
            entry->line_buffer[pos] = '\0';
            entry->line_number++;
            return entry->line_buffer;
        }

        /* End of file - pop and try next */
        filestack_pop(fs);
    }

    return NULL;  /* All files exhausted */
}

bool filestack_take_overflow(file_stack_t *fs, int *out_line) {
    if (!fs || !fs->overflow_pending) return false;
    if (out_line) *out_line = fs->overflow_line;
    fs->overflow_pending = false;
    return true;
}

const char* filestack_current_file(file_stack_t *fs) {
    if (!fs || fs->depth <= 0) return NULL;
    return fs->entries[fs->depth - 1].filename;
}

/* This file defines file_stack_t itself and does not include filestack.h,
 * so the mark type is restated here; it must match the header. */
typedef struct { long offset; int line_number; } filestack_mark_t;

/* Ledger ASM-191: see filestack.h.  Lines end at LF, CR or CRLF, as in
 * filestack_readline(), so the line numbers agree with the reader's. */
static bool seq_symbol_line(const char *line, size_t n, const char *name) {
    size_t k = strlen(name);
    if (n < 1 + k || line[0] != '.' || strncasecmp(line + 1, name, k) != 0)
        return false;
    return n == 1 + k || line[1 + k] == ' ' || line[1 + k] == '\t' ||
           line[1 + k] == ';';
}

bool filestack_find_seq_symbol(file_stack_t *fs, const char *name, bool forward,
                               int before_line, filestack_mark_t *out) {
    if (!fs || fs->depth <= 0 || !name || !*name || !out) return false;
    file_entry_t *e = &fs->entries[fs->depth - 1];
    long saved = ftell(e->fp);
    if (saved < 0) return false;
    if (fseek(e->fp, forward ? saved : 0L, SEEK_SET) != 0) return false;
    int line_no = forward ? e->line_number + 1 : 1;
    bool found = false;
    char buf[MAX_LINE_LENGTH];
    for (;;) {
        if (!forward && line_no >= before_line) break;
        long line_off = ftell(e->fp);
        size_t n = 0;
        int ch;
        bool any = false;
        while ((ch = fgetc(e->fp)) != EOF) {
            any = true;
            if (ch == '\n') break;
            if (ch == '\r') {
                int nx = fgetc(e->fp);
                if (nx != '\n' && nx != EOF) ungetc(nx, e->fp);
                break;
            }
            if (n + 1 < sizeof(buf)) buf[n++] = (char)ch;
        }
        if (!any) break;
        if (seq_symbol_line(buf, n, name)) {
            out->offset = line_off;
            out->line_number = line_no;
            found = true;
            if (forward) break;
        }
        line_no++;
    }
    clearerr(e->fp);
    if (fseek(e->fp, saved, SEEK_SET) != 0) return false;
    return found;
}

bool filestack_seek_top(file_stack_t *fs, const filestack_mark_t *mark) {
    if (!fs || fs->depth <= 0 || !mark) return false;
    file_entry_t *e = &fs->entries[fs->depth - 1];
    if (fseek(e->fp, mark->offset, SEEK_SET) != 0) return false;
    clearerr(e->fp);
    e->line_number = mark->line_number - 1;   /* readline counts the target line */
    return true;
}

int filestack_current_line(file_stack_t *fs) {
    if (!fs || fs->depth <= 0) return 0;
    return fs->entries[fs->depth - 1].line_number;
}

int filestack_depth(file_stack_t *fs) {
    return fs ? fs->depth : 0;
}

void filestack_print_trace(file_stack_t *fs, FILE *out) {
    if (!fs || !out || fs->depth <= 1) return;

    /* Print include chain from second-most recent to oldest */
    for (int i = fs->depth - 2; i >= 0; i--) {
        file_entry_t *entry = &fs->entries[i];
        fprintf(out, "  included from %s:%d\n", entry->filename, entry->line_number);
    }
}

int filestack_dep_count(file_stack_t *fs) {
    return fs ? fs->dep_file_count : 0;
}

const char* filestack_dep_file(file_stack_t *fs, int index) {
    if (!fs || index < 0 || index >= fs->dep_file_count) return NULL;
    return fs->dep_files[index];
}
