/*
 * types.c - Resource Type Handling
 * Part of the Rosetta toolchain
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform_compat.h"
#include "rez.h"

/*===========================================================================
 * Resource File Management
 *===========================================================================*/

rez_file_t* rez_file_create(void) {
    rez_file_t *rf = calloc(1, sizeof(rez_file_t));
    if (!rf) return NULL;

    rf->capacity = 16;
    rf->resources = calloc(rf->capacity, sizeof(rez_resource_t));
    if (!rf->resources) {
        free(rf);
        return NULL;
    }

    return rf;
}

void rez_file_free(rez_file_t *rf) {
    if (!rf) return;

    for (size_t i = 0; i < rf->count; i++) {
        free(rf->resources[i].name);
        free(rf->resources[i].data);
    }
    free(rf->resources);
    free(rf->error);
    free(rf);
}

bool rez_add_resource(rez_file_t *rf, uint16_t type, uint32_t id,
                      const char *name, uint16_t attr,
                      const uint8_t *data, size_t data_size) {
    if (!rf) return false;

    /* Check for duplicate type+ID */
    rez_resource_t *existing = rez_find_resource(rf, type, id);
    if (existing) {
        char msg[128];
        snprintf(msg, sizeof(msg),
                 "Duplicate resource: %s ($%04X) ID %u already defined",
                 rez_type_name(type), type, (unsigned)id);
        /* Ledger REZ-01.  This used to stash the message in `rf->error`
         * -- the channel a FAILED compile is read from -- bump a
         * `warning_count` that `main.c` never read, and return true.
         * So one of two definitions of the same (type,id) was discarded
         * with nothing on stderr and rc 0, and a later genuine write
         * failure printed this stale message as its own reason.
         *
         * It is reported where it happens.  Last-wins is kept as the
         * default because the comment below claims ORCA Rez behaves that
         * way and settling it needs the manual -- but silently is not a
         * property of last-wins, and `--strict` (which already means
         * "fail on the thing that would otherwise be quietly dropped"
         * for attribute names) makes it fatal. */
        fprintf(stderr, "%s: %s\n",
                rf->strict ? "error" : "warning", msg);
        rf->warning_count++;
        if (rf->strict) {
            free(rf->error);
            rf->error = strdup(msg);
            return false;
        }
        /* Real last-wins (like ORCA Rez): OVERWRITE the existing entry in
           place instead of appending a second one.  Appending left
           rez_find_resource() returning the FIRST (stale) copy and the
           output writer emitting two index entries for one (type,id) — a
           malformed fork.  There must be at most one entry per (type,id). */
        free(existing->name);
        free(existing->data);
        existing->name = name ? strdup(name) : NULL;
        existing->attr = attr;
        existing->data_size = data_size;
        existing->data = NULL;
        if (data && data_size > 0) {
            existing->data = malloc(data_size);
            if (existing->data) {
                memcpy(existing->data, data, data_size);
            } else {
                existing->data_size = 0;
            }
        }
        return true;
    }

    /* Expand capacity if needed */
    if (rf->count >= rf->capacity) {
        size_t new_cap = rf->capacity * 2;
        rez_resource_t *new_res = realloc(rf->resources,
                                          new_cap * sizeof(rez_resource_t));
        if (!new_res) return false;
        rf->resources = new_res;
        rf->capacity = new_cap;
    }

    rez_resource_t *res = &rf->resources[rf->count++];
    res->type = type;
    res->id = id;
    res->name = name ? strdup(name) : NULL;
    res->attr = attr;
    res->data_size = data_size;
    res->data = NULL;

    if (data && data_size > 0) {
        res->data = malloc(data_size);
        if (res->data) {
            memcpy(res->data, data, data_size);
        }
    }

    return true;
}

rez_resource_t* rez_find_resource(rez_file_t *rf, uint16_t type, uint32_t id) {
    if (!rf) return NULL;

    for (size_t i = 0; i < rf->count; i++) {
        if (rf->resources[i].type == type && rf->resources[i].id == id) {
            return &rf->resources[i];
        }
    }
    return NULL;
}

const char* rez_get_error(rez_file_t *rf) {
    return rf ? rf->error : "Invalid resource file";
}

/*===========================================================================
 * Type Name Mapping
 *===========================================================================*/

typedef struct {
    const char *name;
    uint16_t type;
} type_mapping_t;

static const type_mapping_t TYPE_MAP[] = {
    /* Canonical Apple TypesIIGS.r ($8001-$802F, $C001-$C003) */
    { "rIcon",              rIcon },
    { "rPicture",           rPicture },
    { "rControlList",       rControlList },
    { "rControlTemplate",   rControlTemplate },
    { "rC1InputString",     rC1InputString },
    { "rPString",           rPString },
    { "rStringList",        rStringList },
    { "rMenuBar",           rMenuBar },
    { "rMenu",              rMenu },
    { "rMenuItem",          rMenuItem },
    { "rTextForLETextBox2", rTextForLETextBox2 },
    { "rCtlDefProc",        rCtlDefProc },
    { "rCtlColorTbl",       rCtlColorTbl },
    { "rWindParam1",        rWindParam1 },
    { "rWindParam2",        rWindParam2 },
    { "rWindColor",         rWindColor },
    { "rTextBlock",         rTextBlock },
    { "rStyleBlock",        rStyleBlock },
    { "rToolStartup",       rToolStartup },
    { "rResName",           rResName },
    { "rAlertString",       rAlertString },
    { "rText",              rText },
    { "rCodeResource",      rCodeResource },
    { "rCDEVCode",          rCDEVCode },
    { "rCDEVFlags",         rCDEVFlags },
    { "rTwoRects",          rTwoRects },
    { "rFileType",          rFileType },
    { "rListRef",           rListRef },
    { "rCString",           rCString },
    { "rXCMD",              rXCMD },
    { "rXFCN",              rXFCN },
    { "rErrorString",       rErrorString },
    { "rKTransTable",       rKTransTable },
    { "rWString",           rWString },
    { "rC1OutputString",    rC1OutputString },
    { "rSoundSample",       rSoundSample },
    { "rTERuler",           rTERuler },
    { "rFSequence",         rFSequence },
    { "rCursor",            rCursor },
    { "rItemStruct",        rItemStruct },
    { "rVersion",           rVersion },
    { "rComment",           rComment },
    { "rBundle",            rBundle },
    { "rFinderPath",        rFinderPath },
    { "rPaletteWindow",     rPaletteWindow },
    { "rTaggedStrings",     rTaggedStrings },
    { "rPatternList",       rPatternList },
    { "rRectList",          rRectList },
    { "rPrintRecord",       rPrintRecord },
    { "rFont",              rFont },
    { "rCustomScheme",      rCustomScheme },
    { NULL, 0 }
};

const char* rez_type_name(uint16_t type) {
    for (int i = 0; TYPE_MAP[i].name; i++) {
        if (TYPE_MAP[i].type == type) {
            return TYPE_MAP[i].name;
        }
    }
    return "unknown";
}

uint16_t rez_type_from_name(const char *name) {
    if (!name) return 0;

    for (int i = 0; TYPE_MAP[i].name; i++) {
        if (strcasecmp(TYPE_MAP[i].name, name) == 0) {
            return TYPE_MAP[i].type;
        }
    }

    /* Try parsing as a numeric type code.  strtol base 0 does NOT understand
       the Rez/asm '$' hex prefix (it would stop at the '$' and return 0), so
       special-case it and skip the sigil.  The '0'/'0x'/'0X' forms are handled
       by base 0 directly. */
    if (name[0] == '$') {
        return (uint16_t)strtol(name + 1, NULL, 16);
    }
    if (name[0] == '0') {
        return (uint16_t)strtol(name, NULL, 0);
    }

    return 0;
}

/*===========================================================================
 * Compile Interface
 *===========================================================================*/

/* Forward declaration from parser.c */
bool rez_parse(rez_file_t *rf, const char *source, size_t length,
               const rez_options_t *options);

bool rez_compile(rez_file_t *rf, const char *source_path,
                 const rez_options_t *options) {
    if (!rf || !source_path) return false;

    /* Read source file */
    FILE *f = fopen(source_path, "rb");
    if (!f) {
        char errmsg[512];
        snprintf(errmsg, sizeof(errmsg), "Cannot open file: %s", source_path);
        free(rf->error);
        rf->error = strdup(errmsg);
        return false;
    }

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    /* R2-2: ftell returns -1 for a directory or unseekable stream. Bail BEFORE
     * malloc(size+1)==malloc(0) / fread(...,(size_t)-1,...) wild-writes the heap. */
    if (size < 0) {
        fclose(f);
        char errmsg[512];
        snprintf(errmsg, sizeof(errmsg),
                 "Cannot determine file size (not a regular file?): %s", source_path);
        free(rf->error);
        rf->error = strdup(errmsg);
        return false;
    }

    char *source = malloc(size + 1);
    if (!source) {
        fclose(f);
        free(rf->error);
        rf->error = strdup("Out of memory");
        return false;
    }

    size_t bytes_read = fread(source, 1, size, f);
    fclose(f);
    if ((long)bytes_read != size) {
        free(source);
        char errmsg[512];
        snprintf(errmsg, sizeof(errmsg), "Read error: %s", source_path);
        free(rf->error);
        rf->error = strdup(errmsg);
        return false;
    }
    source[size] = '\0';

    /* Ledger REZ-19: command-line defines go in front of the source, one
     * #define line each, so the lexer and parser see them as written. */
    if (options && options->define_count > 0 && options->defines) {
        size_t pre = 0;
        for (int i = 0; i < options->define_count; i++)
            pre += strlen("#define ") + strlen(options->defines[i]) + 1;
        char *joined = malloc(pre + (size_t)size + 1);
        if (!joined) {
            free(source);
            free(rf->error);
            rf->error = strdup("Out of memory");
            return false;
        }
        size_t k = 0;
        for (int i = 0; i < options->define_count; i++) {
            const char *d = options->defines[i];
            memcpy(joined + k, "#define ", 8); k += 8;
            size_t dl = strlen(d);
            memcpy(joined + k, d, dl); k += dl;
            /* NAME=VALUE -> NAME VALUE */
            for (size_t j = k - dl; j < k; j++)
                if (joined[j] == '=') { joined[j] = ' '; break; }
            joined[k++] = '\n';
        }
        memcpy(joined + k, source, (size_t)size + 1);
        free(source);
        source = joined;
        size += (long)pre;
    }

    /* Parse the source */
    rf->strict = options && options->strict;   /* ledger REZ-01 */
    bool result = rez_parse(rf, source, (size_t)size, options);
    free(source);

    return result;
}

/*===========================================================================
 * Ledger REZ-20: Finder information (rFileMemo)
 *===========================================================================*/

static int hexval(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Eight hex digits after '$' or "0x": the four bytes as written. */
static bool parse_hex4(const char *t, uint8_t out[4]) {
    if (t[0] == '$') t++;
    else if (t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) t += 2;
    else return false;
    if (strlen(t) != 8) return false;
    for (int i = 0; i < 4; i++) {
        int h = hexval(t[2 * i]), l = hexval(t[2 * i + 1]);
        if (h < 0 || l < 0) return false;
        out[i] = (uint8_t)(h * 16 + l);
    }
    return true;
}

/* Apple Rez -t typeExpr.  Four characters are an OSType, stored as written:
 * "C7  " is 43 37 20 20, as in the rFileMemo of Apple's shipped CDEVs (GENERAL,
 * RAM, SLOTS: their makefiles pass RezIIGS -t "C7  ") and "F9  " in
 * SYS.RESOURCES.  Until 2026-12-16 (ROS-2) "TT  " was rewritten to 'p' TT 00 00,
 * which no shipped fork holds.  $70TTAAAA (eight hex digits) gives the four
 * bytes as written: Apple's 'p' type scheme, as in INSTALLER (70 B3 DB 07). */
bool rez_parse_file_type(const char *text, uint8_t out[4]) {
    if (!text || !out) return false;
    if (text[0] == '$' || (text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))) {
        return parse_hex4(text, out);
    }
    if (strlen(text) != 4) return false;
    memcpy(out, text, 4);
    return true;
}

/* Apple Rez -c creatorExpr: four characters, or eight hex digits. */
bool rez_parse_file_creator(const char *text, uint8_t out[4]) {
    if (!text || !out) return false;
    if (text[0] == '$') return parse_hex4(text, out);
    if (strlen(text) != 4) return false;
    memcpy(out, text, 4);
    return true;
}

void rez_set_finder_info(rez_file_t *rf, const uint8_t type[4],
                         const uint8_t creator[4], const char *output_path) {
    if (!rf || !type || !creator) return;
    const char *base = output_path ? output_path : "";
    for (const char *p = base; *p; p++)
        if (*p == '/' || *p == '\\' || *p == ':') base = p + 1;
    size_t n = strlen(base);
    if (n > sizeof(rf->memo_name) - 1) n = sizeof(rf->memo_name) - 1;
    memset(rf->memo_name, 0, sizeof(rf->memo_name));
    memcpy(rf->memo_name, base, n);
    memcpy(rf->finder_type, type, 4);
    memcpy(rf->finder_creator, creator, 4);
    rf->has_finder_info = true;
}
