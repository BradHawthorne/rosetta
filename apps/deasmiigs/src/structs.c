/**
 * @file structs.c
 * @brief User Structure Definition Support Implementation
 *
 * Provides built-in IIgs structure definitions and support for loading
 * custom structure files. Used to annotate data accesses with field names.
 *
 * Ported from original project_rosetta/decompiler/src/structs.c
 *
 * Part of Sprint 6.3 - Structure Output
 */

#include "structs.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Platform compatibility */
#ifdef _MSC_VER
#define strcasecmp _stricmp
#define strdup _strdup
#else
#include <strings.h>  /* strcasecmp on POSIX */
#endif

/*===========================================================================
 * Built-in IIgs Structure Definitions
 *===========================================================================*/

/* Point (4 bytes) */
static const udef_field_t point_fields[] = {
    { .name = "v", .type = UDEF_FIELD_WORD, .offset = 0, .size = 2, .comment = "Vertical coordinate" },
    { .name = "h", .type = UDEF_FIELD_WORD, .offset = 2, .size = 2, .comment = "Horizontal coordinate" }
};

/* Rect (8 bytes) */
static const udef_field_t rect_fields[] = {
    { .name = "top",    .type = UDEF_FIELD_WORD, .offset = 0, .size = 2, .comment = "Top edge" },
    { .name = "left",   .type = UDEF_FIELD_WORD, .offset = 2, .size = 2, .comment = "Left edge" },
    { .name = "bottom", .type = UDEF_FIELD_WORD, .offset = 4, .size = 2, .comment = "Bottom edge" },
    { .name = "right",  .type = UDEF_FIELD_WORD, .offset = 6, .size = 2, .comment = "Right edge" }
};

/* LocInfo (16 bytes) - used in GrafPort */
static const udef_field_t locinfo_fields[] = {
    { .name = "portSCB",       .type = UDEF_FIELD_WORD, .offset = 0,  .size = 2, .comment = "Port SCB mode" },
    { .name = "ptrToPixImage", .type = UDEF_FIELD_PTR,  .offset = 2,  .size = 4, .comment = "Pointer to pixel image" },
    { .name = "width",         .type = UDEF_FIELD_WORD, .offset = 6,  .size = 2, .comment = "Width in bytes" },
    { .name = "boundsRect",    .type = UDEF_FIELD_RECT, .offset = 8,  .size = 8, .comment = "Bounds rectangle" }
};

/* EventRecord (16 bytes) */
static const udef_field_t event_fields[] = {
    { .name = "what",      .type = UDEF_FIELD_WORD,  .offset = 0,  .size = 2, .comment = "Event type" },
    { .name = "message",   .type = UDEF_FIELD_LONG,  .offset = 2,  .size = 4, .comment = "Event-specific message" },
    { .name = "when",      .type = UDEF_FIELD_LONG,  .offset = 6,  .size = 4, .comment = "Tick count when event occurred" },
    { .name = "where",     .type = UDEF_FIELD_POINT, .offset = 10, .size = 4, .comment = "Mouse location" },
    { .name = "modifiers", .type = UDEF_FIELD_WORD,  .offset = 14, .size = 2, .comment = "Modifier keys" }
};

/* Color Entry (2 bytes) */
static const udef_field_t colorentry_fields[] = {
    { .name = "value", .type = UDEF_FIELD_WORD, .offset = 0, .size = 2, .comment = "RGB $0RGB format" }
};

/* WindowRecord (partial - first 50 bytes) */
static const udef_field_t windowrec_fields[] = {
    { .name = "portInfo.portSCB",       .type = UDEF_FIELD_WORD,   .offset = 0,  .size = 2 },
    { .name = "portInfo.ptrToPixImage", .type = UDEF_FIELD_PTR,    .offset = 2,  .size = 4 },
    { .name = "portInfo.width",         .type = UDEF_FIELD_WORD,   .offset = 6,  .size = 2 },
    { .name = "portInfo.boundsRect",    .type = UDEF_FIELD_RECT,   .offset = 8,  .size = 8 },
    { .name = "portRect",               .type = UDEF_FIELD_RECT,   .offset = 16, .size = 8 },
    { .name = "clipRgn",                .type = UDEF_FIELD_HANDLE, .offset = 24, .size = 4 },
    { .name = "visRgn",                 .type = UDEF_FIELD_HANDLE, .offset = 28, .size = 4 },
    { .name = "bkPat",                  .type = UDEF_FIELD_LONG,   .offset = 32, .size = 4 },
    { .name = "rgbFgColor",             .type = UDEF_FIELD_WORD,   .offset = 36, .size = 2 },
    { .name = "rgbBkColor",             .type = UDEF_FIELD_WORD,   .offset = 38, .size = 2 },
    { .name = "pnLoc",                  .type = UDEF_FIELD_POINT,  .offset = 40, .size = 4 },
    { .name = "pnSize",                 .type = UDEF_FIELD_POINT,  .offset = 44, .size = 4 },
    { .name = "pnMode",                 .type = UDEF_FIELD_WORD,   .offset = 48, .size = 2 }
};

/* Control Record (partial) */
static const udef_field_t ctlrec_fields[] = {
    { .name = "ctlNext",   .type = UDEF_FIELD_HANDLE, .offset = 0,  .size = 4, .comment = "Next control in window" },
    { .name = "ctlOwner",  .type = UDEF_FIELD_PTR,    .offset = 4,  .size = 4, .comment = "Owning window pointer" },
    { .name = "ctlRect",   .type = UDEF_FIELD_RECT,   .offset = 8,  .size = 8, .comment = "Control bounds" },
    { .name = "ctlFlag",   .type = UDEF_FIELD_BYTE,   .offset = 16, .size = 1, .comment = "Control flags" },
    { .name = "ctlHilite", .type = UDEF_FIELD_BYTE,   .offset = 17, .size = 1, .comment = "Highlight state" },
    { .name = "ctlValue",  .type = UDEF_FIELD_WORD,   .offset = 18, .size = 2, .comment = "Current value" },
    { .name = "ctlProc",   .type = UDEF_FIELD_PTR,    .offset = 20, .size = 4, .comment = "Control proc pointer" },
    { .name = "ctlAction", .type = UDEF_FIELD_PTR,    .offset = 24, .size = 4, .comment = "Action procedure" },
    { .name = "ctlRefCon", .type = UDEF_FIELD_LONG,   .offset = 28, .size = 4, .comment = "Reference constant" },
    { .name = "ctlColor",  .type = UDEF_FIELD_PTR,    .offset = 32, .size = 4, .comment = "Color table pointer" }
};

/* Menu Record */
static const udef_field_t menurec_fields[] = {
    { .name = "menuID",     .type = UDEF_FIELD_WORD,   .offset = 0,  .size = 2 },
    { .name = "menuWidth",  .type = UDEF_FIELD_WORD,   .offset = 2,  .size = 2 },
    { .name = "menuHeight", .type = UDEF_FIELD_WORD,   .offset = 4,  .size = 2 },
    { .name = "menuProc",   .type = UDEF_FIELD_HANDLE, .offset = 6,  .size = 4 },
    { .name = "menuFlag",   .type = UDEF_FIELD_WORD,   .offset = 10, .size = 2 },
    { .name = "numOfItems", .type = UDEF_FIELD_WORD,   .offset = 12, .size = 2 }
};

/* GS/OS Parameter Blocks */

/* OpenRecGS (12 bytes) */
static const udef_field_t openrec_fields[] = {
    { .name = "pCount",         .type = UDEF_FIELD_WORD, .offset = 0,  .size = 2 },
    { .name = "refNum",         .type = UDEF_FIELD_WORD, .offset = 2,  .size = 2 },
    { .name = "pathname",       .type = UDEF_FIELD_PTR,  .offset = 4,  .size = 4 },
    { .name = "requestAccess",  .type = UDEF_FIELD_WORD, .offset = 8,  .size = 2 },
    { .name = "resourceNumber", .type = UDEF_FIELD_WORD, .offset = 10, .size = 2 }
};

/* ReadWriteRecGS */
static const udef_field_t rwrec_fields[] = {
    { .name = "pCount",        .type = UDEF_FIELD_WORD, .offset = 0,  .size = 2 },
    { .name = "refNum",        .type = UDEF_FIELD_WORD, .offset = 2,  .size = 2 },
    { .name = "dataBuffer",    .type = UDEF_FIELD_PTR,  .offset = 4,  .size = 4 },
    { .name = "requestCount",  .type = UDEF_FIELD_LONG, .offset = 8,  .size = 4 },
    { .name = "transferCount", .type = UDEF_FIELD_LONG, .offset = 12, .size = 4 },
    { .name = "cachePriority", .type = UDEF_FIELD_WORD, .offset = 16, .size = 2 }
};

/* CreateRecGS */
static const udef_field_t createrec_fields[] = {
    { .name = "pCount",      .type = UDEF_FIELD_WORD, .offset = 0,  .size = 2 },
    { .name = "pathname",    .type = UDEF_FIELD_PTR,  .offset = 2,  .size = 4 },
    { .name = "access",      .type = UDEF_FIELD_WORD, .offset = 6,  .size = 2 },
    { .name = "fileType",    .type = UDEF_FIELD_WORD, .offset = 8,  .size = 2 },
    { .name = "auxType",     .type = UDEF_FIELD_LONG, .offset = 10, .size = 4 },
    { .name = "storageType", .type = UDEF_FIELD_WORD, .offset = 14, .size = 2 }
};

/* CloseRecGS */
static const udef_field_t closerec_fields[] = {
    { .name = "pCount", .type = UDEF_FIELD_WORD, .offset = 0, .size = 2 },
    { .name = "refNum", .type = UDEF_FIELD_WORD, .offset = 2, .size = 2 }
};

/* GetFileInfoRecGS */
static const udef_field_t getfileinfo_fields[] = {
    { .name = "pCount",     .type = UDEF_FIELD_WORD, .offset = 0,  .size = 2 },
    { .name = "pathname",   .type = UDEF_FIELD_PTR,  .offset = 2,  .size = 4 },
    { .name = "access",     .type = UDEF_FIELD_WORD, .offset = 6,  .size = 2 },
    { .name = "fileType",   .type = UDEF_FIELD_WORD, .offset = 8,  .size = 2 },
    { .name = "auxType",    .type = UDEF_FIELD_LONG, .offset = 10, .size = 4 },
    { .name = "storageType",.type = UDEF_FIELD_WORD, .offset = 14, .size = 2 },
    { .name = "createDateTime", .type = UDEF_FIELD_LONG, .offset = 16, .size = 8 },
    { .name = "modDateTime",    .type = UDEF_FIELD_LONG, .offset = 24, .size = 8 },
    { .name = "optionList",     .type = UDEF_FIELD_PTR,  .offset = 32, .size = 4 },
    { .name = "eof",            .type = UDEF_FIELD_LONG, .offset = 36, .size = 4 },
    { .name = "blocksUsed",     .type = UDEF_FIELD_LONG, .offset = 40, .size = 4 },
    { .name = "resourceEOF",    .type = UDEF_FIELD_LONG, .offset = 44, .size = 4 },
    { .name = "resourceBlocks", .type = UDEF_FIELD_LONG, .offset = 48, .size = 4 }
};

/* Built-in structure definitions */
static udef_struct_t builtin_structs[] = {
    {
        .name = "Point",
        .description = "2D coordinate point",
        .total_size = 4,
        .fields = point_fields,
        .field_count = sizeof(point_fields) / sizeof(point_fields[0]),
        .source = "QuickDraw II"
    },
    {
        .name = "Rect",
        .description = "Rectangle defined by four edges",
        .total_size = 8,
        .fields = rect_fields,
        .field_count = sizeof(rect_fields) / sizeof(rect_fields[0]),
        .source = "QuickDraw II"
    },
    {
        .name = "LocInfo",
        .description = "Location info for graphics port",
        .total_size = 16,
        .fields = locinfo_fields,
        .field_count = sizeof(locinfo_fields) / sizeof(locinfo_fields[0]),
        .source = "QuickDraw II"
    },
    {
        .name = "EventRecord",
        .description = "Event Manager event record",
        .total_size = 16,
        .fields = event_fields,
        .field_count = sizeof(event_fields) / sizeof(event_fields[0]),
        .source = "Event Manager"
    },
    {
        .name = "ColorEntry",
        .description = "Color table entry",
        .total_size = 2,
        .fields = colorentry_fields,
        .field_count = 1,
        .source = "QuickDraw II"
    },
    {
        .name = "WindowRecord",
        .description = "Window Manager window record",
        .total_size = 170,
        .fields = windowrec_fields,
        .field_count = sizeof(windowrec_fields) / sizeof(windowrec_fields[0]),
        .source = "Window Manager"
    },
    {
        .name = "ControlRecord",
        .description = "Control Manager control record",
        .total_size = 36,
        .fields = ctlrec_fields,
        .field_count = sizeof(ctlrec_fields) / sizeof(ctlrec_fields[0]),
        .source = "Control Manager"
    },
    {
        .name = "MenuRecord",
        .description = "Menu Manager menu record",
        .total_size = 14,
        .fields = menurec_fields,
        .field_count = sizeof(menurec_fields) / sizeof(menurec_fields[0]),
        .source = "Menu Manager"
    },
    {
        .name = "OpenRecGS",
        .description = "GS/OS Open parameter block",
        .total_size = 12,
        .fields = openrec_fields,
        .field_count = sizeof(openrec_fields) / sizeof(openrec_fields[0]),
        .source = "GS/OS"
    },
    {
        .name = "ReadWriteRecGS",
        .description = "GS/OS Read/Write parameter block",
        .total_size = 18,
        .fields = rwrec_fields,
        .field_count = sizeof(rwrec_fields) / sizeof(rwrec_fields[0]),
        .source = "GS/OS"
    },
    {
        .name = "CreateRecGS",
        .description = "GS/OS Create parameter block",
        .total_size = 16,
        .fields = createrec_fields,
        .field_count = sizeof(createrec_fields) / sizeof(createrec_fields[0]),
        .source = "GS/OS"
    },
    {
        .name = "CloseRecGS",
        .description = "GS/OS Close parameter block",
        .total_size = 4,
        .fields = closerec_fields,
        .field_count = sizeof(closerec_fields) / sizeof(closerec_fields[0]),
        .source = "GS/OS"
    },
    {
        .name = "GetFileInfoRecGS",
        .description = "GS/OS GetFileInfo parameter block",
        .total_size = 52,
        .fields = getfileinfo_fields,
        .field_count = sizeof(getfileinfo_fields) / sizeof(getfileinfo_fields[0]),
        .source = "GS/OS"
    }
};

/* Static built-in database */
static udef_db_t builtin_db = {
    .structs = builtin_structs,
    .count = sizeof(builtin_structs) / sizeof(builtin_structs[0]),
    .capacity = sizeof(builtin_structs) / sizeof(builtin_structs[0]),
    .name = "iigs_builtin",
    .version = "1.0"
};

/*===========================================================================
 * Type Name/Size Helpers
 *===========================================================================*/

const char *udef_field_type_name(udef_field_type_t type) {
    switch (type) {
        case UDEF_FIELD_BYTE:     return "Byte";
        case UDEF_FIELD_WORD:     return "Word";
        case UDEF_FIELD_LONG:     return "Long";
        case UDEF_FIELD_PTR:      return "Pointer";
        case UDEF_FIELD_HANDLE:   return "Handle";
        case UDEF_FIELD_RECT:     return "Rect";
        case UDEF_FIELD_POINT:    return "Point";
        case UDEF_FIELD_STRING:   return "String";
        case UDEF_FIELD_CSTRING:  return "CString";
        case UDEF_FIELD_ARRAY:    return "Array";
        case UDEF_FIELD_STRUCT:   return "Struct";
        case UDEF_FIELD_UNION:    return "Union";
        case UDEF_FIELD_BITFIELD: return "Bitfield";
        default:                  return "Unknown";
    }
}

uint16_t udef_field_type_size(udef_field_type_t type) {
    switch (type) {
        case UDEF_FIELD_BYTE:    return 1;
        case UDEF_FIELD_WORD:    return 2;
        case UDEF_FIELD_LONG:    return 4;
        case UDEF_FIELD_PTR:     return 4;
        case UDEF_FIELD_HANDLE:  return 4;
        case UDEF_FIELD_RECT:    return 8;
        case UDEF_FIELD_POINT:   return 4;
        default:                 return 0;  /* Variable size */
    }
}

/*===========================================================================
 * Database Management
 *===========================================================================*/

udef_db_t *udef_db_create(const char *name) {
    udef_db_t *db = calloc(1, sizeof(udef_db_t));
    if (!db) return NULL;

    db->name = name ? name : "custom";
    db->capacity = 32;
    db->structs = calloc(db->capacity, sizeof(udef_struct_t));
    if (!db->structs) {
        free(db);
        return NULL;
    }

    return db;
}

void udef_db_destroy(udef_db_t *db) {
    if (!db || db == &builtin_db) return;

    /* Loaded definitions own their names, field arrays and field names/type names. */
    for (size_t i = 0; i < db->count; i++) {
        udef_struct_t *sd = &db->structs[i];
        free((void *)sd->name);
        for (size_t f = 0; f < sd->field_count; f++) {
            free((void *)sd->fields[f].name);
            free((void *)sd->fields[f].struct_name);
        }
        free((void *)sd->fields);
    }
    free(db->structs);
    free(db);
}

udef_db_t *udef_db_builtin(void) {
    return &builtin_db;
}

bool udef_db_add(udef_db_t *db, const udef_struct_t *def) {
    if (!db || !def || db == &builtin_db) return false;

    if (db->count >= db->capacity) {
        size_t new_cap = db->capacity * 2;
        udef_struct_t *new_structs = realloc(db->structs, new_cap * sizeof(udef_struct_t));
        if (!new_structs) return false;
        db->structs = new_structs;
        db->capacity = new_cap;
    }

    db->structs[db->count++] = *def;
    return true;
}

const udef_struct_t *udef_db_find(const udef_db_t *db, const char *name) {
    if (!db || !name) return NULL;

    for (size_t i = 0; i < db->count; i++) {
        if (strcasecmp(db->structs[i].name, name) == 0) {
            return &db->structs[i];
        }
    }
    return NULL;
}

/*===========================================================================
 * Field Lookup
 *===========================================================================*/

const udef_field_t *udef_find_field(const udef_struct_t *def, uint16_t offset) {
    if (!def) return NULL;

    for (size_t i = 0; i < def->field_count; i++) {
        const udef_field_t *f = &def->fields[i];
        if (offset >= f->offset && offset < f->offset + f->size) {
            return f;
        }
    }
    return NULL;
}

/* Static buffer for field access formatting */
static char access_buffer[256];

const char *udef_format_access(const udef_struct_t *def, uint16_t offset) {
    if (!def) return NULL;

    const udef_field_t *field = udef_find_field(def, offset);
    if (!field) return NULL;

    if (offset == field->offset) {
        snprintf(access_buffer, sizeof(access_buffer), ".%s", field->name);
    } else {
        uint16_t sub_offset = offset - field->offset;
        snprintf(access_buffer, sizeof(access_buffer), ".%s+%u", field->name, sub_offset);
    }

    return access_buffer;
}

/*===========================================================================
 * File Loading
 *===========================================================================*/

udef_db_t *udef_db_load(const char *path) {
    if (!path) return NULL;

    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "Warning: Cannot open structure file: %s\n", path);
        return NULL;
    }

    udef_db_t *db = udef_db_create("loaded");
    if (!db) {
        fclose(f);
        return NULL;
    }

    /* Simple parser for structure definition files */
    char line[1024];
    udef_struct_t current_struct = {0};
    udef_field_t *current_fields = NULL;
    size_t field_capacity = 0;
    bool in_struct = false;

    while (fgets(line, sizeof(line), f)) {
        /* Skip comments and blank lines */
        char *p = line;
        while (*p && isspace((unsigned char)*p)) p++;
        if (*p == '#' || *p == ';' || *p == '\0' || *p == '\n') continue;

        /* Trim trailing whitespace */
        size_t len = strlen(p);
        while (len > 0 && isspace((unsigned char)p[len - 1])) {
            p[--len] = '\0';
        }

        /* Check for structure start: "struct Name {" */
        if (strncmp(p, "struct ", 7) == 0) {
            char name[64] = {0};
            if (sscanf(p + 7, "%63s", name) == 1) {
                /* Remove trailing { */
                char *brace = strchr(name, '{');
                if (brace) *brace = '\0';

                /* Initialize new struct */
                memset(&current_struct, 0, sizeof(current_struct));
                current_struct.name = strdup(name);
                field_capacity = 32;
                current_fields = calloc(field_capacity, sizeof(udef_field_t));
                in_struct = true;
            }
            continue;
        }

        /* Check for structure end */
        if (*p == '}' && in_struct) {
            /* Finalize and add struct */
            current_struct.fields = current_fields;
            udef_db_add(db, &current_struct);
            in_struct = false;
            current_fields = NULL;
            continue;
        }

        /* Parse field: "Type name; // comment" */
        if (in_struct && current_fields) {
            char type_str[32] = {0}, name_str[64] = {0};
            if (sscanf(p, "%31s %63[^;];", type_str, name_str) >= 2) {
                udef_field_t field = {0};
                field.name = strdup(name_str);

                /* Determine type */
                if (strcasecmp(type_str, "Byte") == 0) {
                    field.type = UDEF_FIELD_BYTE;
                    field.size = 1;
                } else if (strcasecmp(type_str, "Word") == 0) {
                    field.type = UDEF_FIELD_WORD;
                    field.size = 2;
                } else if (strcasecmp(type_str, "Long") == 0) {
                    field.type = UDEF_FIELD_LONG;
                    field.size = 4;
                } else if (strcasecmp(type_str, "Pointer") == 0 ||
                           strcasecmp(type_str, "Ptr") == 0) {
                    field.type = UDEF_FIELD_PTR;
                    field.size = 4;
                } else if (strcasecmp(type_str, "Handle") == 0) {
                    field.type = UDEF_FIELD_HANDLE;
                    field.size = 4;
                } else if (strcasecmp(type_str, "Rect") == 0) {
                    field.type = UDEF_FIELD_RECT;
                    field.size = 8;
                } else if (strcasecmp(type_str, "Point") == 0) {
                    field.type = UDEF_FIELD_POINT;
                    field.size = 4;
                } else {
                    field.type = UDEF_FIELD_STRUCT;
                    field.struct_name = strdup(type_str);
                    field.size = 0;  /* Unknown until lookup */
                }

                /* Calculate offset */
                field.offset = current_struct.total_size;
                current_struct.total_size += field.size;

                /* Grow field array if needed */
                if (current_struct.field_count >= field_capacity) {
                    field_capacity *= 2;
                    current_fields = realloc(current_fields,
                                             field_capacity * sizeof(udef_field_t));
                }
                current_fields[current_struct.field_count++] = field;
            }
        }
    }

    fclose(f);
    return db;
}

/*===========================================================================
 * Printing
 *===========================================================================*/

void udef_struct_print(FILE *out, const udef_struct_t *def) {
    if (!out || !def) return;

    fprintf(out, "struct %s {  // %u bytes", def->name, def->total_size);
    if (def->description) {
        fprintf(out, " - %s", def->description);
    }
    fprintf(out, "\n");

    for (size_t i = 0; i < def->field_count; i++) {
        const udef_field_t *f = &def->fields[i];
        fprintf(out, "    %-10s %-20s // +%u",
                udef_field_type_name(f->type), f->name, f->offset);
        if (f->comment) {
            fprintf(out, " - %s", f->comment);
        }
        fprintf(out, "\n");
    }
    fprintf(out, "}\n");
}

void udef_db_print(FILE *out, const udef_db_t *db) {
    if (!out || !db) return;

    fprintf(out, "=== Structure Database: %s (v%s) ===\n\n",
            db->name ? db->name : "unnamed",
            db->version ? db->version : "1.0");
    fprintf(out, "Total structures: %zu\n\n", db->count);

    for (size_t i = 0; i < db->count; i++) {
        udef_struct_print(out, &db->structs[i]);
        fprintf(out, "\n");
    }
}

void udef_db_stats(const udef_db_t *db, size_t *struct_count, size_t *field_count) {
    if (!db) {
        if (struct_count) *struct_count = 0;
        if (field_count) *field_count = 0;
        return;
    }

    if (struct_count) *struct_count = db->count;

    if (field_count) {
        size_t total = 0;
        for (size_t i = 0; i < db->count; i++) {
            total += db->structs[i].field_count;
        }
        *field_count = total;
    }
}
