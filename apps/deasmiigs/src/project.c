/**
 * @file project.c
 * @brief Project file management implementation
 *
 * Provides persistent storage for disassembly annotations, user-defined
 * labels, comments, and type hints. Uses JSON format for project files.
 *
 * Ported from original project_rosetta/decompiler/src/project.c
 *
 * Part of Sprint 6.4 - Project File Support
 */

#include "project.h"
#include "user_symbols.h"
#include "platform_compat.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/stat.h>
#include <errno.h>

/* Additional MSVC compatibility */
#ifdef _MSC_VER
#define strdup _strdup
#endif

/*===========================================================================
 * Project Lifecycle
 *===========================================================================*/

project_t *project_create(const char *name) {
    project_t *proj = calloc(1, sizeof(project_t));
    if (!proj) return NULL;

    proj->meta.name = strdup(name ? name : "Untitled");
    proj->meta.version = strdup("1.0");
    proj->meta.created = time(NULL);
    proj->meta.modified = proj->meta.created;

    proj->file_capacity = 16;
    proj->files = calloc(proj->file_capacity, sizeof(project_file_t));

    proj->annotation_capacity = 64;
    proj->annotations = calloc(proj->annotation_capacity, sizeof(project_annotation_t));

    if (!proj->files || !proj->annotations) {
        project_destroy(proj);
        return NULL;
    }

    return proj;
}

void project_destroy(project_t *proj) {
    if (!proj) return;

    free(proj->project_path);
    free(proj->meta.name);
    free(proj->meta.version);
    free(proj->meta.author);

    for (size_t i = 0; i < proj->file_count; i++) {
        free(proj->files[i].input_path);
        free(proj->files[i].output_path);
        free(proj->files[i].checksum);
    }
    free(proj->files);

    for (size_t i = 0; i < proj->annotation_count; i++) {
        free(proj->annotations[i].filename);
        free(proj->annotations[i].original_name);
        free(proj->annotations[i].user_name);
        free(proj->annotations[i].comment);
        free(proj->annotations[i].type_hint);
    }
    free(proj->annotations);

    free(proj->call_edges);
    free(proj->data_edges);

    free(proj);
}

bool project_set_call_graph(project_t *proj,
                            const project_call_edge_t *edges,
                            size_t count) {
    if (!proj) return false;
    free(proj->call_edges);
    proj->call_edges = NULL;
    proj->call_edge_count = 0;
    if (count == 0 || !edges) {
        proj->modified = true;
        return true;
    }
    proj->call_edges = malloc(count * sizeof(*edges));
    if (!proj->call_edges) return false;
    memcpy(proj->call_edges, edges, count * sizeof(*edges));
    proj->call_edge_count = count;
    proj->modified = true;
    return true;
}

bool project_set_data_edges(project_t *proj,
                            const project_data_edge_t *edges,
                            size_t count) {
    if (!proj) return false;
    free(proj->data_edges);
    proj->data_edges = NULL;
    proj->data_edge_count = 0;
    if (count == 0 || !edges) {
        proj->modified = true;
        return true;
    }
    proj->data_edges = malloc(count * sizeof(*edges));
    if (!proj->data_edges) return false;
    memcpy(proj->data_edges, edges, count * sizeof(*edges));
    proj->data_edge_count = count;
    proj->modified = true;
    return true;
}

/*===========================================================================
 * Simple JSON Helpers
 *===========================================================================*/

static char *skip_ws_bounded(char *p, const char *end) {
    while (p < end && isspace((unsigned char)*p)) p++;
    return p;
}

static bool json_key_at(const char *p, const char *end, const char *key) {
    if (!p || !end || !key || p >= end) {
        return false;
    }

    size_t key_len = strlen(key);
    if ((size_t)(end - p) < key_len) {
        return false;
    }

    return memcmp(p, key, key_len) == 0;
}

static char *parse_json_string_bounded(char *p, const char *end, char **out) {
    *out = NULL;
    p = skip_ws_bounded(p, end);
    if (p >= end || *p != '"') return p;

    p++;  /* Skip opening quote */
    char *start = p;
    while (p < end && *p != '"') {
        if (*p == '\\' && (p + 1) < end) p += 2;
        else p++;
    }

    size_t len = (size_t)(p - start);
    *out = malloc(len + 1);
    if (*out) {
        /* UNESCAPE. This loop used to be a straight memcpy of the bytes between
         * the quotes, which left every escape sequence in the string literally --
         * while write_json_string() dutifully escaped on the way out. The
         * asymmetry doubled every backslash on each load/save round trip, so a
         * Windows path grew exponentially:
         *
         *   <drive>:\path   ->  "<drive>:\\path"   ->  read as  <drive>:\\path
         *             ->  "<drive>:\\\\path" ->  read as  <drive>:\\\\path   ->  ...
         *
         * A .dproj saved a handful of times held paths with hundreds of
         * backslashes, each files[] entry at a different doubling generation, and
         * none of them openable.
         *
         * Unknown escapes keep the escaped character rather than the backslash,
         * which is what every lenient JSON reader does and cannot make a path
         * worse. \\uXXXX IS handled now (ledger DSM-18). */
        char *w = *out;
        for (const char *r = start; r < p; r++) {
            if (*r == '\\' && (r + 1) < p) {
                r++;
                switch (*r) {
                    case 'n':  *w++ = '\n'; break;
                    case 'r':  *w++ = '\r'; break;
                    case 't':  *w++ = '\t'; break;
                    case 'b':  *w++ = '\b'; break;
                    case 'f':  *w++ = '\f'; break;
                    case 'u': {
                        /* Ledger DSM-18: \uXXXX was consumed as a bare 'u' and
                         * its four hex digits copied through, so `café`
                         * loaded as `cafu00e9`.  compare.c and inspect.c both
                         * EMIT \uXXXX, and project_import_json() runs this
                         * parser over external JSON, so it has to decode. */
                        if (r + 4 < p) {
                            unsigned cp = 0;
                            int ok = 1;
                            for (int k = 1; k <= 4; k++) {
                                char h = r[k];
                                cp <<= 4;
                                if (h >= '0' && h <= '9')      cp |= (unsigned)(h - '0');
                                else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                                else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                                else { ok = 0; break; }
                            }
                            if (ok) {
                                r += 4;
                                /* UTF-8, BMP only: a surrogate half is written
                                 * as U+FFFD rather than silently emitting an
                                 * invalid sequence. */
                                if (cp >= 0xD800 && cp <= 0xDFFF) cp = 0xFFFD;
                                if (cp < 0x80) {
                                    *w++ = (char)cp;
                                } else if (cp < 0x800) {
                                    *w++ = (char)(0xC0 | (cp >> 6));
                                    *w++ = (char)(0x80 | (cp & 0x3F));
                                } else {
                                    *w++ = (char)(0xE0 | (cp >> 12));
                                    *w++ = (char)(0x80 | ((cp >> 6) & 0x3F));
                                    *w++ = (char)(0x80 | (cp & 0x3F));
                                }
                                break;
                            }
                        }
                        *w++ = *r;      /* malformed \u: keep the 'u' */
                        break;
                    }
                    default:   *w++ = *r;   break;   /* \\  \"  \/  and anything else */
                }
            } else {
                *w++ = *r;
            }
        }
        *w = '\0';
    }

    if (p < end && *p == '"') p++;
    return p;
}

/* Ledger DSM-18.  The writer escaped only " \ \n \r \t and passed every other
 * control character through RAW, which is invalid JSON -- a re-saved .dproj
 * failed `json.load` with "Invalid control character", breaking
 * tools/cidar_annotate.py and tests/test_dproj_format.py.  The decoder,
 * meanwhile, handled \b and \f that this never emitted, and mangled \uXXXX,
 * even though compare.c and inspect.c emit \uXXXX and project_import_json()
 * runs the same parser over EXTERNAL JSON.
 *
 * Writer and decoder are now symmetric: everything below 0x20 is escaped, by
 * name where JSON has one and as \u00XX otherwise. */
static void write_json_string(FILE *f, const char *s) {
    if (!s) {
        fprintf(f, "null");
        return;
    }
    fputc('"', f);
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        switch (c) {
            case '"':  fprintf(f, "\\\""); break;
            case '\\': fprintf(f, "\\\\"); break;
            case '\n': fprintf(f, "\\n");  break;
            case '\r': fprintf(f, "\\r");  break;
            case '\t': fprintf(f, "\\t");  break;
            case '\b': fprintf(f, "\\b");  break;
            case '\f': fprintf(f, "\\f");  break;
            default:
                if (c < 0x20) fprintf(f, "\\u%04X", c);
                else fputc((int)c, f);
                break;
        }
    }
    fputc('"', f);
}

/*===========================================================================
 * Project File I/O
 *===========================================================================*/

/* Ledger DSM-19.  `address` was read with parse_json_string_bounded(), which
 * returns NULL for anything that is not a quoted string -- so a JSON NUMBER
 * (`"address": 2048`, which is what every other JSON producer writes, and what
 * `json.dump` of a hand-edited project emits) parsed as address 0 and every
 * annotation collapsed onto one entry.  deasmiigs's own files happened to round
 * trip only because it writes the address as the string "0x000800".
 *
 * Accept both.  Returns the parse position; *out_addr is left alone when
 * neither form is present. */
static char *parse_json_address(char *p, const char *end, uint32_t *out_addr) {
    p = skip_ws_bounded(p, end);
    if (p < end && *p == '"') {
        char *addr_str = NULL;
        p = parse_json_string_bounded(p, end, &addr_str);
        if (addr_str) {
            if (addr_str[0] == '0' && (addr_str[1] == 'x' || addr_str[1] == 'X'))
                *out_addr = (uint32_t)strtoul(addr_str + 2, NULL, 16);
            else if (addr_str[0] == '$')
                *out_addr = (uint32_t)strtoul(addr_str + 1, NULL, 16);
            else
                *out_addr = (uint32_t)strtoul(addr_str, NULL, 10);
            free(addr_str);
        }
        return p;
    }
    /* Bare number */
    if (p < end && (*p == '-' || (*p >= '0' && *p <= '9'))) {
        char *stop = NULL;
        unsigned long v = strtoul(p, &stop, 0);   /* 0x.. and decimal */
        if (stop && stop > p) {
            *out_addr = (uint32_t)v;
            return stop;
        }
    }
    return p;
}

project_t *project_load(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        /* Ledger DSM-19.  `--project FILE` is documented "Load/create", and the
         * caller creates a fresh project when this returns NULL -- so a file
         * that does not exist yet is the NORMAL first run, not an error.  Saying
         * `Error:` for it trains the reader to ignore the word in the one case
         * that matters (a project that exists and cannot be opened), which is
         * distinguished here by errno. */
        if (errno == ENOENT) {
            fprintf(stderr, "Note: project file does not exist yet, "
                            "creating: %s\n", path);
        } else {
            fprintf(stderr, "Error: Cannot open project file: %s (%s)\n",
                    path, strerror(errno));
        }
        return NULL;
    }

    /* Read entire file */
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    char *data = malloc((size_t)size + 1);
    if (!data) {
        fclose(f);
        return NULL;
    }

    size_t bytes_read = fread(data, 1, (size_t)size, f);
    fclose(f);
    data[bytes_read] = '\0';

    project_t *proj = project_create(NULL);
    if (!proj) {
        free(data);
        return NULL;
    }

    proj->project_path = strdup(path);

    /* Simple JSON parsing */
    char *p = data;
    char *end = data + bytes_read;
    bool in_meta = false;
    bool in_files = false;
    bool in_annotations = false;

    while (p < end && *p) {
        p = skip_ws_bounded(p, end);

        if (json_key_at(p, end, "\"meta\"")) {
            in_meta = true; in_files = false; in_annotations = false;
            p += 6;
        } else if (json_key_at(p, end, "\"files\"")) {
            in_meta = false; in_files = true; in_annotations = false;
            p += 7;
        } else if (json_key_at(p, end, "\"annotations\"")) {
            in_meta = false; in_files = false; in_annotations = true;
            p += 13;
        } else if (in_meta && json_key_at(p, end, "\"name\"")) {
            p += 6;
            p = skip_ws_bounded(p, end);
            if (p < end && *p == ':') p++;
            char *name = NULL;
            p = parse_json_string_bounded(p, end, &name);
            if (name) {
                free(proj->meta.name);
                proj->meta.name = name;
            }
        } else if (in_meta && json_key_at(p, end, "\"version\"")) {
            p += 9;
            p = skip_ws_bounded(p, end);
            if (p < end && *p == ':') p++;
            char *version = NULL;
            p = parse_json_string_bounded(p, end, &version);
            if (version) {
                free(proj->meta.version);
                proj->meta.version = version;
            }
        } else if (in_meta && json_key_at(p, end, "\"author\"")) {
            p += 8;
            p = skip_ws_bounded(p, end);
            if (p < end && *p == ':') p++;
            char *author = NULL;
            p = parse_json_string_bounded(p, end, &author);
            if (author) {
                free(proj->meta.author);
                proj->meta.author = author;
            }
        } else if (in_meta && json_key_at(p, end, "\"created\"")) {
            /* Ledger DSM-28.  `created` was WRITTEN on every save and never
             * read back, so project_create's `time(NULL)` won a fresh value on
             * each run and the file's real creation time was lost the first
             * time it was reopened.  It also made save-load-save a fixed point
             * only when both runs landed in the same second, which is why
             * `deasmiigs_dproj_roundtrip` failed about one run in twelve --
             * more often inside the full suite, where the machine is busier.
             * Written-but-never-parsed is the same shape as DSM-19, in this
             * same loader. */
            p += 9;
            p = skip_ws_bounded(p, end);
            if (p < end && *p == ':') p++;
            p = skip_ws_bounded(p, end);
            {
                char *stop = NULL;
                long long v = strtoll(p, &stop, 10);
                if (stop && stop > p) {
                    proj->meta.created = (time_t)v;
                    p = stop;
                }
            }
        } else if (in_files && json_key_at(p, end, "\"input_path\"")) {
            p += 12;
            p = skip_ws_bounded(p, end);
            if (p < end && *p == ':') p++;
            char *input_path = NULL;
            p = parse_json_string_bounded(p, end, &input_path);
            if (input_path) {
                project_add_file(proj, input_path);
                free(input_path);
            }
        } else if (in_annotations && json_key_at(p, end, "\"address\"")) {
            /* Parse annotation entry */
            p += 9;
            p = skip_ws_bounded(p, end);
            if (p < end && *p == ':') p++;
            uint32_t addr = 0;
            p = parse_json_address(p, end, &addr);   /* DSM-19: string OR number */

            /* Ledger DSM-19.  Only `user_name` and `comment` were parsed, while
             * `filename`, `original_name` and `type_hint` were WRITTEN and never
             * read -- and an annotation carrying only the latter two was then
             * dropped by the `if (user_name || comment)` test below, which is
             * exactly what disasm.c writes for a typed-but-unnamed address.
             * Three annotations loaded as one. */
            char *user_name = NULL;
            char *comment = NULL;
            char *original_name = NULL;
            char *type_hint = NULL;
            char *ann_file = NULL;

            while (p < end && *p && *p != '}') {
                p = skip_ws_bounded(p, end);
                /* Ledger DSM-19.  THIS is why three annotations loaded as one.
                 * The loop condition tests `*p != '}'` BEFORE the whitespace
                 * skip, so with a pretty-printed file `p` sits on the newline
                 * before the closing brace, the body runs, skip_ws moves onto
                 * the `}`, no key matches, and the `else` branch below STEPS
                 * OVER it -- and the loop then swallows every following
                 * annotation's fields into this one.  Re-test after skipping. */
                if (p >= end || *p == '}') break;
                if (json_key_at(p, end, "\"user_name\"")) {
                    p += 11;
                    p = skip_ws_bounded(p, end);
                    if (p < end && *p == ':') p++;
                    p = parse_json_string_bounded(p, end, &user_name);
                } else if (json_key_at(p, end, "\"comment\"")) {
                    p += 9;
                    p = skip_ws_bounded(p, end);
                    if (p < end && *p == ':') p++;
                    p = parse_json_string_bounded(p, end, &comment);
                } else if (json_key_at(p, end, "\"original_name\"")) {
                    p += 15;
                    p = skip_ws_bounded(p, end);
                    if (p < end && *p == ':') p++;
                    p = parse_json_string_bounded(p, end, &original_name);
                } else if (json_key_at(p, end, "\"type_hint\"")) {
                    p += 11;
                    p = skip_ws_bounded(p, end);
                    if (p < end && *p == ':') p++;
                    p = parse_json_string_bounded(p, end, &type_hint);
                } else if (json_key_at(p, end, "\"filename\"")) {
                    p += 10;
                    p = skip_ws_bounded(p, end);
                    if (p < end && *p == ':') p++;
                    p = parse_json_string_bounded(p, end, &ann_file);
                } else {
                    p++;
                }
            }

            /* Ledger DSM-05. A `user_name` from a .dproj was passed straight
             * through to the operand substituter, while the same field arriving
             * via `-s SYMFILE` is checked by `usym_is_valid_name()`
             * (user_symbols.c:419-439). A name holding `2 BAD; NAME`, a newline
             * and `LDA $C030` therefore injected arbitrary lines into the
             * recovered assembly and silently changed the reassembled bytes.
             *
             * The sidecar is loaded automatically -- and deasmiigs writes one
             * next to the input by default -- so the file is likely to exist and
             * is not necessarily something the user typed. Same predicate, same
             * trust level: a name is an identifier or it is not a name. The
             * annotation's comment survives; only the identifier is dropped. */
            if (user_name && !usym_is_valid_name(user_name)) {
                fprintf(stderr,
                        "deasmiigs: warning: %s: ignoring invalid symbol name at "
                        "$%06X (must be a C-style identifier)\n",
                        path ? path : "<project>", (unsigned)addr);
                free(user_name);
                user_name = NULL;
            }
            if (user_name || comment || original_name || type_hint) {
                project_set_annotation(proj, ann_file, addr, user_name, comment);
                if (type_hint)
                    project_set_type_hint(proj, ann_file, addr, type_hint);
                if (original_name) {
                    /* DSM-19: preserve the auto-generated name so a save is
                     * lossless; project_set_annotation does not carry it. */
                    for (size_t ai = 0; ai < proj->annotation_count; ai++) {
                        if (proj->annotations[ai].address == addr) {
                            free(proj->annotations[ai].original_name);
                            proj->annotations[ai].original_name = strdup(original_name);
                            break;
                        }
                    }
                }
            }
            free(user_name);
            free(comment);
            free(original_name);
            free(type_hint);
            free(ann_file);
        } else {
            p++;
        }
    }

    free(data);
    proj->modified = false;
    return proj;
}

bool project_save(project_t *proj, const char *path) {
    const char *out_path = path ? path : proj->project_path;
    if (!out_path) {
        fprintf(stderr, "Error: No project path specified\n");
        return false;
    }

    /* Ledger DSM-19: write to a TEMPORARY and rename.  This opened the target
     * with "w", truncating it before a single byte was written, so an error or
     * a crash mid-save destroyed the existing project -- and the function
     * returned `true` unconditionally, ignoring fclose, so the caller could not
     * tell.  A rename over the original is atomic on both platforms we build
     * for. */
    char tmp_path[1024];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", out_path);

    FILE *f = fopen(tmp_path, "w");
    if (!f) {
        fprintf(stderr, "Error: Cannot write project file: %s\n", tmp_path);
        return false;
    }

    proj->meta.modified = time(NULL);

    /* Write JSON */
    fprintf(f, "{\n");

    /* Meta section */
    fprintf(f, "  \"meta\": {\n");
    fprintf(f, "    \"name\": ");
    write_json_string(f, proj->meta.name);
    fprintf(f, ",\n");
    fprintf(f, "    \"version\": ");
    write_json_string(f, proj->meta.version);
    fprintf(f, ",\n");
    if (proj->meta.author) {
        fprintf(f, "    \"author\": ");
        write_json_string(f, proj->meta.author);
        fprintf(f, ",\n");
    }
    fprintf(f, "    \"created\": %lld,\n", (long long)proj->meta.created);
    fprintf(f, "    \"modified\": %lld\n", (long long)proj->meta.modified);
    fprintf(f, "  },\n");

    /* Files section */
    fprintf(f, "  \"files\": [\n");
    for (size_t i = 0; i < proj->file_count; i++) {
        project_file_t *file = &proj->files[i];
        fprintf(f, "    {\n");
        fprintf(f, "      \"input_path\": ");
        write_json_string(f, file->input_path);
        fprintf(f, ",\n");
        if (file->output_path) {
            fprintf(f, "      \"output_path\": ");
            write_json_string(f, file->output_path);
            fprintf(f, ",\n");
        }
        if (file->checksum) {
            fprintf(f, "      \"checksum\": ");
            write_json_string(f, file->checksum);
            fprintf(f, ",\n");
        }
        fprintf(f, "      \"last_analyzed\": %lld\n", (long long)file->last_analyzed);
        fprintf(f, "    }%s\n", (i + 1 < proj->file_count) ? "," : "");
    }
    fprintf(f, "  ],\n");

    /* Annotations section */
    fprintf(f, "  \"annotations\": [\n");
    for (size_t i = 0; i < proj->annotation_count; i++) {
        project_annotation_t *ann = &proj->annotations[i];
        fprintf(f, "    {\n");
        fprintf(f, "      \"address\": \"0x%06X\"", ann->address);
        if (ann->filename) {
            fprintf(f, ",\n      \"filename\": ");
            write_json_string(f, ann->filename);
        }
        if (ann->original_name) {
            fprintf(f, ",\n      \"original_name\": ");
            write_json_string(f, ann->original_name);
        }
        if (ann->user_name) {
            fprintf(f, ",\n      \"user_name\": ");
            write_json_string(f, ann->user_name);
        }
        if (ann->comment) {
            fprintf(f, ",\n      \"comment\": ");
            write_json_string(f, ann->comment);
        }
        if (ann->type_hint) {
            fprintf(f, ",\n      \"type_hint\": ");
            write_json_string(f, ann->type_hint);
        }
        fprintf(f, "\n    }%s\n", (i + 1 < proj->annotation_count) ? "," : "");
    }
    /* Call graph and data-access edges are optional trailing sections.
     * Whether the annotations list needs a trailing comma depends on
     * whether more sections follow. */
    bool has_call   = (proj->call_edge_count > 0);
    bool has_data   = (proj->data_edge_count > 0);

    if (has_call || has_data) {
        fprintf(f, "  ],\n");
    } else {
        fprintf(f, "  ]\n");
    }

    if (has_call) {
        fprintf(f, "  \"call_graph\": [\n");
        for (size_t i = 0; i < proj->call_edge_count; i++) {
            const project_call_edge_t *e = &proj->call_edges[i];
            fprintf(f, "    {\"from\": \"0x%06X\", \"to\": \"0x%06X\", \"kind\": \"%s\"}%s\n",
                    e->from_addr, e->to_addr,
                    e->is_long_call ? "jsl" : "jsr",
                    (i + 1 < proj->call_edge_count) ? "," : "");
        }
        fprintf(f, "  ]%s\n", has_data ? "," : "");
    }

    if (has_data) {
        fprintf(f, "  \"data_edges\": [\n");
        for (size_t i = 0; i < proj->data_edge_count; i++) {
            const project_data_edge_t *e = &proj->data_edges[i];
            fprintf(f, "    {\"from\": \"0x%06X\", \"to\": \"0x%06X\", \"kind\": \"%s\"}%s\n",
                    e->from_addr, e->to_addr,
                    e->is_write ? "write" : "read",
                    (i + 1 < proj->data_edge_count) ? "," : "");
        }
        fprintf(f, "  ]\n");
    }

    fprintf(f, "}\n");

    /* DSM-19: a full disk shows up here, not in any of the fprintf calls. */
    bool io_ok = (ferror(f) == 0);
    if (fclose(f) != 0) io_ok = false;
    if (!io_ok) {
        fprintf(stderr, "Error: write failed for project file: %s\n", tmp_path);
        remove(tmp_path);
        return false;
    }
    remove(out_path);                 /* Windows rename() will not overwrite */
    if (rename(tmp_path, out_path) != 0) {
        fprintf(stderr, "Error: cannot replace project file: %s\n", out_path);
        remove(tmp_path);
        return false;
    }

    if (!proj->project_path && path) {
        proj->project_path = strdup(path);
    }
    proj->modified = false;

    return true;
}

/*===========================================================================
 * File Management
 *===========================================================================*/

bool project_add_file(project_t *proj, const char *input_path) {
    if (!proj || !input_path) return false;

    /* Check if already exists */
    if (project_find_file(proj, input_path)) {
        return true;  /* Already added */
    }

    /* Grow array if needed */
    if (proj->file_count >= proj->file_capacity) {
        size_t new_cap = proj->file_capacity * 2;
        project_file_t *new_files = realloc(proj->files, new_cap * sizeof(project_file_t));
        if (!new_files) return false;
        proj->files = new_files;
        proj->file_capacity = new_cap;
    }

    project_file_t *file = &proj->files[proj->file_count++];
    memset(file, 0, sizeof(*file));
    file->input_path = strdup(input_path);
    file->last_analyzed = 0;
    file->needs_update = true;

    proj->modified = true;
    return true;
}

project_file_t *project_find_file(project_t *proj, const char *input_path) {
    if (!proj || !input_path) return NULL;

    for (size_t i = 0; i < proj->file_count; i++) {
        if (proj->files[i].input_path &&
            strcmp(proj->files[i].input_path, input_path) == 0) {
            return &proj->files[i];
        }
    }
    return NULL;
}

void project_mark_file_updated(project_t *proj, const char *input_path) {
    project_file_t *file = project_find_file(proj, input_path);
    if (file) {
        file->last_analyzed = time(NULL);
        file->needs_update = false;
        proj->modified = true;
    }
}

/*===========================================================================
 * Annotation Management
 *===========================================================================*/

bool project_set_annotation(project_t *proj,
                            const char *filename,
                            uint32_t address,
                            const char *user_name,
                            const char *comment) {
    if (!proj) return false;

    /* Check if annotation exists */
    for (size_t i = 0; i < proj->annotation_count; i++) {
        project_annotation_t *ann = &proj->annotations[i];
        if (ann->address == address) {
            bool match = true;
            if (filename && ann->filename) {
                match = (strcmp(filename, ann->filename) == 0);
            } else if (filename || ann->filename) {
                match = false;
            }

            if (match) {
                /* Update existing */
                if (user_name) {
                    free(ann->user_name);
                    ann->user_name = strdup(user_name);
                }
                if (comment) {
                    free(ann->comment);
                    ann->comment = strdup(comment);
                }
                proj->modified = true;
                return true;
            }
        }
    }

    /* Add new annotation */
    if (proj->annotation_count >= proj->annotation_capacity) {
        size_t new_cap = proj->annotation_capacity * 2;
        project_annotation_t *new_ann = realloc(proj->annotations,
                                                new_cap * sizeof(project_annotation_t));
        if (!new_ann) return false;
        proj->annotations = new_ann;
        proj->annotation_capacity = new_cap;
    }

    project_annotation_t *ann = &proj->annotations[proj->annotation_count++];
    memset(ann, 0, sizeof(*ann));
    ann->filename = filename ? strdup(filename) : NULL;
    ann->address = address;
    ann->user_name = user_name ? strdup(user_name) : NULL;
    ann->comment = comment ? strdup(comment) : NULL;

    proj->modified = true;
    return true;
}

const project_annotation_t *project_get_annotation(const project_t *proj,
                                                   const char *filename,
                                                   uint32_t address) {
    if (!proj) return NULL;

    for (size_t i = 0; i < proj->annotation_count; i++) {
        const project_annotation_t *ann = &proj->annotations[i];
        if (ann->address == address) {
            bool match = true;
            if (filename && ann->filename) {
                match = (strcmp(filename, ann->filename) == 0);
            } else if (filename || ann->filename) {
                match = false;
            }

            if (match) {
                return ann;
            }
        }
    }
    return NULL;
}

bool project_set_type_hint(project_t *proj,
                           const char *filename,
                           uint32_t address,
                           const char *type_hint) {
    if (!proj || !type_hint) return false;

    /* Find or create annotation */
    for (size_t i = 0; i < proj->annotation_count; i++) {
        project_annotation_t *ann = &proj->annotations[i];
        if (ann->address == address) {
            bool match = true;
            if (filename && ann->filename) {
                match = (strcmp(filename, ann->filename) == 0);
            } else if (filename || ann->filename) {
                match = false;
            }

            if (match) {
                free(ann->type_hint);
                ann->type_hint = strdup(type_hint);
                proj->modified = true;
                return true;
            }
        }
    }

    /* Create new annotation with just type hint */
    if (proj->annotation_count >= proj->annotation_capacity) {
        size_t new_cap = proj->annotation_capacity * 2;
        project_annotation_t *new_ann = realloc(proj->annotations,
                                                new_cap * sizeof(project_annotation_t));
        if (!new_ann) return false;
        proj->annotations = new_ann;
        proj->annotation_capacity = new_cap;
    }

    project_annotation_t *ann = &proj->annotations[proj->annotation_count++];
    memset(ann, 0, sizeof(*ann));
    ann->filename = filename ? strdup(filename) : NULL;
    ann->address = address;
    ann->type_hint = strdup(type_hint);

    proj->modified = true;
    return true;
}

/*===========================================================================
 * Import/Export
 *===========================================================================*/

bool project_export_json(const project_t *proj,
                         const char *filename,
                         const char *output) {
    if (!proj || !output) return false;

    FILE *f = fopen(output, "w");
    if (!f) return false;

    fprintf(f, "{\n");
    fprintf(f, "  \"renames\": [\n");

    bool first = true;
    for (size_t i = 0; i < proj->annotation_count; i++) {
        const project_annotation_t *ann = &proj->annotations[i];

        /* Filter by filename if specified */
        if (filename) {
            if (!ann->filename || strcmp(ann->filename, filename) != 0) {
                continue;
            }
        }

        if (ann->user_name && ann->original_name) {
            if (!first) fprintf(f, ",\n");
            fprintf(f, "    { \"old\": ");
            write_json_string(f, ann->original_name);
            fprintf(f, ", \"new\": ");
            write_json_string(f, ann->user_name);
            fprintf(f, " }");
            first = false;
        }
    }
    fprintf(f, "\n  ],\n");

    fprintf(f, "  \"comments\": [\n");
    first = true;
    for (size_t i = 0; i < proj->annotation_count; i++) {
        const project_annotation_t *ann = &proj->annotations[i];

        if (filename) {
            if (!ann->filename || strcmp(ann->filename, filename) != 0) {
                continue;
            }
        }

        if (ann->comment) {
            if (!first) fprintf(f, ",\n");
            fprintf(f, "    { \"address\": \"0x%06X\", \"text\": ", ann->address);
            write_json_string(f, ann->comment);
            fprintf(f, " }");
            first = false;
        }
    }
    fprintf(f, "\n  ]\n");
    fprintf(f, "}\n");

    fclose(f);
    return true;
}

int project_import_json(project_t *proj,
                        const char *filename,
                        const char *json_path) {
    if (!proj || !json_path) return -1;

    FILE *f = fopen(json_path, "r");
    if (!f) return -1;

    /* Read file */
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    char *data = malloc((size_t)size + 1);
    if (!data) {
        fclose(f);
        return -1;
    }

    size_t bytes_read = fread(data, 1, (size_t)size, f);
    fclose(f);
    data[bytes_read] = '\0';

    int count = 0;
    char *p = data;
    char *end = data + bytes_read;
    bool in_comments = false;

    while (p < end && *p) {
        p = skip_ws_bounded(p, end);

        if (json_key_at(p, end, "\"comments\"")) {
            in_comments = true;
            p += 10;
        } else if (in_comments && json_key_at(p, end, "\"address\"")) {
            p += 9;
            p = skip_ws_bounded(p, end);
            if (p < end && *p == ':') p++;

            char *addr_str = NULL;
            p = parse_json_string_bounded(p, end, &addr_str);

            uint32_t addr = 0;
            if (addr_str) {
                if (addr_str[0] == '0' && (addr_str[1] == 'x' || addr_str[1] == 'X')) {
                    addr = (uint32_t)strtoul(addr_str + 2, NULL, 16);
                } else if (addr_str[0] == '$') {
                    addr = (uint32_t)strtoul(addr_str + 1, NULL, 16);
                } else {
                    addr = (uint32_t)strtoul(addr_str, NULL, 10);
                }
                free(addr_str);
            }

            /* Find "text" */
            while (p < end && *p && !json_key_at(p, end, "\"text\"") && *p != '}') p++;
            if (json_key_at(p, end, "\"text\"")) {
                p += 6;
                p = skip_ws_bounded(p, end);
                if (p < end && *p == ':') p++;

                char *text = NULL;
                p = parse_json_string_bounded(p, end, &text);

                if (text) {
                    project_set_annotation(proj, filename, addr, NULL, text);
                    free(text);
                    count++;
                }
            }
        } else {
            p++;
        }
    }

    free(data);
    proj->modified = true;
    return count;
}

/*===========================================================================
 * Directory Projects
 *===========================================================================*/

bool project_init_directory(const char *path, const char *name) {
    /* Create main directory */
    if (mkdir(path, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "Error: Cannot create directory: %s\n", path);
        return false;
    }

    /* Create subdirectories */
    char subdir[1024];
    const char *subdirs[] = {"annotations", "symbols", "types", "cache", NULL};

    for (int i = 0; subdirs[i]; i++) {
        snprintf(subdir, sizeof(subdir), "%s/%s", path, subdirs[i]);
        if (mkdir(subdir, 0755) != 0 && errno != EEXIST) {
            fprintf(stderr, "Warning: Cannot create subdirectory: %s\n", subdir);
        }
    }

    /* Create project.json */
    char proj_file[1024];
    snprintf(proj_file, sizeof(proj_file), "%s/project.json", path);

    project_t *proj = project_create(name);
    if (!proj) return false;

    proj->is_directory = true;
    bool ok = project_save(proj, proj_file);
    project_destroy(proj);

    return ok;
}

/*===========================================================================
 * Statistics
 *===========================================================================*/

void project_get_stats(const project_t *proj,
                       size_t *file_count,
                       size_t *annotation_count,
                       size_t *renamed_count,
                       size_t *comment_count) {
    if (!proj) {
        if (file_count) *file_count = 0;
        if (annotation_count) *annotation_count = 0;
        if (renamed_count) *renamed_count = 0;
        if (comment_count) *comment_count = 0;
        return;
    }

    if (file_count) *file_count = proj->file_count;
    if (annotation_count) *annotation_count = proj->annotation_count;

    if (renamed_count || comment_count) {
        size_t renames = 0, comments = 0;
        for (size_t i = 0; i < proj->annotation_count; i++) {
            if (proj->annotations[i].user_name) renames++;
            if (proj->annotations[i].comment) comments++;
        }
        if (renamed_count) *renamed_count = renames;
        if (comment_count) *comment_count = comments;
    }
}
