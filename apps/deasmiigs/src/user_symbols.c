/**
 * @file user_symbols.c
 * @brief User Symbol Database Implementation
 *
 * Provides a user-defined symbol database for custom labels, function names,
 * variables, and comments during disassembly.
 *
 * Part of Rosetta v2 Phase 3: Annotation Engine & User Symbols
 */

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include "user_symbols.h"

/*===========================================================================
 * Constants
 *===========================================================================*/

#define INITIAL_CAPACITY    64
#define GROWTH_FACTOR       2

/*===========================================================================
 * Type Names
 *===========================================================================*/

static const char *type_names[] = {
    "unknown",
    "function",
    "label",
    "variable",
    "constant",
    "data",
    "string",
    "comment"
};

/*===========================================================================
 * Helper: Case-insensitive string comparison
 *===========================================================================*/

static int strcasecmp_local(const char *s1, const char *s2) {
    while (*s1 && *s2) {
        int c1 = tolower((unsigned char)*s1);
        int c2 = tolower((unsigned char)*s2);
        if (c1 != c2) return c1 - c2;
        s1++;
        s2++;
    }
    return tolower((unsigned char)*s1) - tolower((unsigned char)*s2);
}

/*===========================================================================
 * Database Lifecycle
 *===========================================================================*/

bool usym_db_init(user_symbol_db_t *db) {
    if (!db) return false;

    db->symbols = malloc(INITIAL_CAPACITY * sizeof(user_symbol_t));
    if (!db->symbols) return false;

    db->count = 0;
    db->capacity = INITIAL_CAPACITY;
    db->filename[0] = '\0';
    db->dirty = false;

    return true;
}

void usym_db_free(user_symbol_db_t *db) {
    if (!db) return;

    free(db->symbols);
    db->symbols = NULL;
    db->count = 0;
    db->capacity = 0;
    db->dirty = false;
}

void usym_db_clear(user_symbol_db_t *db) {
    if (!db) return;

    db->count = 0;
    db->dirty = true;
}

/*===========================================================================
 * Internal: Grow database if needed
 *===========================================================================*/

static bool usym_db_grow(user_symbol_db_t *db) {
    size_t new_capacity = db->capacity * GROWTH_FACTOR;
    user_symbol_t *new_symbols = realloc(db->symbols,
                                          new_capacity * sizeof(user_symbol_t));
    if (!new_symbols) return false;

    db->symbols = new_symbols;
    db->capacity = new_capacity;
    return true;
}

/*===========================================================================
 * Symbol Management
 *===========================================================================*/

user_symbol_t *usym_add(user_symbol_db_t *db, uint32_t addr, uint8_t bank,
                        const char *name, usym_type_t type) {
    if (!db || !name || !usym_is_valid_name(name)) return NULL;

    /* Check if symbol already exists at this address */
    user_symbol_t *existing = usym_find_by_addr(db, addr, bank);
    if (existing) {
        /* Update existing symbol */
        strncpy(existing->name, name, USYM_NAME_MAX - 1);
        existing->name[USYM_NAME_MAX - 1] = '\0';
        existing->type = type;
        existing->modified = true;
        existing->auto_generated = false;
        db->dirty = true;
        return existing;
    }

    /* Need to add new symbol */
    if (db->count >= db->capacity) {
        if (!usym_db_grow(db)) return NULL;
    }

    user_symbol_t *sym = &db->symbols[db->count];
    sym->address = addr;
    sym->bank = bank;
    strncpy(sym->name, name, USYM_NAME_MAX - 1);
    sym->name[USYM_NAME_MAX - 1] = '\0';
    sym->comment[0] = '\0';
    sym->type = type;
    sym->size = 0;
    sym->modified = true;
    sym->auto_generated = false;

    db->count++;
    db->dirty = true;

    return sym;
}

bool usym_remove(user_symbol_db_t *db, uint32_t addr, uint8_t bank) {
    if (!db) return false;

    for (size_t i = 0; i < db->count; i++) {
        if (db->symbols[i].address == addr && db->symbols[i].bank == bank) {
            /* Shift remaining symbols down */
            memmove(&db->symbols[i], &db->symbols[i + 1],
                   (db->count - i - 1) * sizeof(user_symbol_t));
            db->count--;
            db->dirty = true;
            return true;
        }
    }

    return false;
}

user_symbol_t *usym_find_by_addr(user_symbol_db_t *db, uint32_t addr, uint8_t bank) {
    if (!db) return NULL;

    for (size_t i = 0; i < db->count; i++) {
        if (db->symbols[i].address == addr && db->symbols[i].bank == bank) {
            return &db->symbols[i];
        }
    }

    return NULL;
}

const user_symbol_t *usym_find_by_addr_const(const user_symbol_db_t *db,
                                              uint32_t addr, uint8_t bank) {
    return usym_find_by_addr((user_symbol_db_t *)db, addr, bank);
}

user_symbol_t *usym_find_by_name(user_symbol_db_t *db, const char *name) {
    if (!db || !name) return NULL;

    for (size_t i = 0; i < db->count; i++) {
        if (strcasecmp_local(db->symbols[i].name, name) == 0) {
            return &db->symbols[i];
        }
    }

    return NULL;
}

const user_symbol_t *usym_find_by_name_const(const user_symbol_db_t *db,
                                              const char *name) {
    return usym_find_by_name((user_symbol_db_t *)db, name);
}

/*===========================================================================
 * Convenience Functions
 *===========================================================================*/

const char *usym_get_name(const user_symbol_db_t *db, uint32_t addr, uint8_t bank) {
    const user_symbol_t *sym = usym_find_by_addr_const(db, addr, bank);
    return sym ? sym->name : NULL;
}

bool usym_has_symbol(const user_symbol_db_t *db, uint32_t addr, uint8_t bank) {
    return usym_find_by_addr_const(db, addr, bank) != NULL;
}

bool usym_set_comment(user_symbol_t *sym, const char *comment) {
    if (!sym) return false;

    if (comment) {
        strncpy(sym->comment, comment, USYM_COMMENT_MAX - 1);
        sym->comment[USYM_COMMENT_MAX - 1] = '\0';
    } else {
        sym->comment[0] = '\0';
    }
    sym->modified = true;

    return true;
}

bool usym_set_size(user_symbol_t *sym, uint16_t size) {
    if (!sym) return false;

    sym->size = size;
    sym->modified = true;

    return true;
}

size_t usym_count(const user_symbol_db_t *db) {
    return db ? db->count : 0;
}

/*===========================================================================
 * Persistence
 *===========================================================================*/

bool usym_load(user_symbol_db_t *db, const char *filename) {
    if (!db || !filename) return false;

    /* Auto-detect JSON format by extension or content */
    const char *ext = strrchr(filename, '.');
    if (ext && strcasecmp_local(ext, ".json") == 0) {
        return usym_load_json(db, filename);
    }

    /* Peek at first non-whitespace character to detect JSON */
    {
        FILE *peek_fp = fopen(filename, "r");
        if (peek_fp) {
            int c;
            while ((c = fgetc(peek_fp)) != EOF) {
                if (!isspace(c)) break;
            }
            fclose(peek_fp);
            if (c == '{' || c == '[') {
                return usym_load_json(db, filename);
            }
        }
    }

    FILE *fp = fopen(filename, "r");
    if (!fp) return false;

    usym_db_clear(db);
    strncpy(db->filename, filename, sizeof(db->filename) - 1);
    db->filename[sizeof(db->filename) - 1] = '\0';

    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        /* Skip empty lines and comments */
        char *p = line;
        while (*p && isspace((unsigned char)*p)) p++;
        if (*p == '\0' || *p == ';' || *p == '#') continue;

        /* Parse: address bank name type [size] [; comment] */
        uint32_t addr;
        unsigned int bank;
        char name[USYM_NAME_MAX];
        char type_str[32];
        unsigned int size = 0;

        int parsed = sscanf(p, "%x %u %63s %31s %u",
                           &addr, &bank, name, type_str, &size);
        if (parsed < 4) continue;

        usym_type_t type = usym_type_parse(type_str);
        user_symbol_t *sym = usym_add(db, addr, (uint8_t)bank, name, type);
        if (sym && parsed >= 5) {
            sym->size = (uint16_t)size;
        }

        /* Look for comment after semicolon */
        if (sym) {
            char *comment = strchr(p, ';');
            if (comment) {
                comment++;
                while (*comment && isspace((unsigned char)*comment)) comment++;
                usym_set_comment(sym, comment);
                /* Remove trailing newline */
                char *nl = strchr(sym->comment, '\n');
                if (nl) *nl = '\0';
            }
            sym->modified = false;
        }
    }

    fclose(fp);
    db->dirty = false;

    return true;
}

bool usym_save(const user_symbol_db_t *db, const char *filename) {
    if (!db) return false;

    const char *fname = filename ? filename : db->filename;
    if (!fname || fname[0] == '\0') return false;

    FILE *fp = fopen(fname, "w");
    if (!fp) return false;

    fprintf(fp, "; User symbol database\n");
    fprintf(fp, "; Format: address bank name type [size] [; comment]\n\n");

    for (size_t i = 0; i < db->count; i++) {
        const user_symbol_t *sym = &db->symbols[i];

        fprintf(fp, "%06X %u %s %s",
               sym->address, sym->bank, sym->name, usym_type_name(sym->type));

        if (sym->size > 0) {
            fprintf(fp, " %u", sym->size);
        }

        if (sym->comment[0]) {
            fprintf(fp, " ; %s", sym->comment);
        }

        fprintf(fp, "\n");
    }

    fclose(fp);
    return true;
}

bool usym_export_asm(const user_symbol_db_t *db, FILE *fp) {
    if (!db || !fp) return false;

    fprintf(fp, "; Exported symbols\n\n");

    for (size_t i = 0; i < db->count; i++) {
        const user_symbol_t *sym = &db->symbols[i];

        if (sym->comment[0]) {
            fprintf(fp, "; %s\n", sym->comment);
        }

        fprintf(fp, "%-20s EQU $%06X", sym->name, sym->address);

        if (sym->type != USYM_UNKNOWN) {
            fprintf(fp, "  ; %s", usym_type_name(sym->type));
        }

        fprintf(fp, "\n");
    }

    return true;
}

int usym_import_asm(user_symbol_db_t *db, FILE *fp) {
    if (!db || !fp) return 0;

    char line[512];
    int imported = 0;

    while (fgets(line, sizeof(line), fp)) {
        /* Skip empty lines and comments */
        char *p = line;
        while (*p && isspace((unsigned char)*p)) p++;
        if (*p == '\0' || *p == ';' || *p == '*') continue;

        /* Try to parse: SYMBOL = $ADDR or SYMBOL EQU $ADDR */
        char name[USYM_NAME_MAX];
        char op[16];
        char addr_str[32];

        if (sscanf(p, "%63s %15s %31s", name, op, addr_str) != 3) continue;

        /* Check for = or EQU */
        if (strcmp(op, "=") != 0 && strcasecmp_local(op, "EQU") != 0) continue;

        /* Parse address */
        uint32_t addr = 0;
        if (addr_str[0] == '$') {
            if (sscanf(addr_str + 1, "%x", &addr) != 1) continue;
        } else if (sscanf(addr_str, "%x", &addr) != 1) {
            continue;
        }

        /* Add symbol */
        uint8_t bank = (addr >> 16) & 0xFF;
        if (usym_add(db, addr, bank, name, USYM_LABEL)) {
            imported++;
        }
    }

    return imported;
}

/*===========================================================================
 * Validation
 *===========================================================================*/

bool usym_is_valid_name(const char *name) {
    if (!name || !name[0]) return false;

    /* First character must be letter or underscore */
    if (!isalpha((unsigned char)name[0]) && name[0] != '_') {
        return false;
    }

    /* Check length */
    size_t len = strlen(name);
    if (len >= USYM_NAME_MAX) return false;

    /* Remaining characters must be alphanumeric or underscore */
    for (size_t i = 1; i < len; i++) {
        if (!isalnum((unsigned char)name[i]) && name[i] != '_') {
            return false;
        }
    }

    return true;
}

void usym_sanitize_name(const char *input, char *output, size_t outlen) {
    if (!input || !output || outlen == 0) return;

    size_t j = 0;
    for (size_t i = 0; input[i] && j < outlen - 1; i++) {
        char c = input[i];
        if (isalnum((unsigned char)c) || c == '_') {
            output[j++] = c;
        } else if (j == 0) {
            /* First character must be letter or underscore */
            output[j++] = '_';
        } else {
            output[j++] = '_';
        }
    }

    /* Ensure first character is valid */
    if (j > 0 && !isalpha((unsigned char)output[0]) && output[0] != '_') {
        output[0] = '_';
    }

    output[j] = '\0';
}

int usym_generate_name(uint32_t addr, usym_type_t type, char *buf, size_t buflen) {
    if (!buf || buflen == 0) return 0;

    const char *prefix;
    switch (type) {
        case USYM_FUNCTION:
            prefix = "FN";
            break;
        case USYM_LABEL:
            prefix = "LOC";
            break;
        case USYM_VARIABLE:
            prefix = "VAR";
            break;
        case USYM_CONSTANT:
            prefix = "CONST";
            break;
        case USYM_DATA:
            prefix = "DATA";
            break;
        case USYM_STRING:
            prefix = "STR";
            break;
        default:
            prefix = "SYM";
            break;
    }

    return snprintf(buf, buflen, "%s_%06X", prefix, addr & 0xFFFFFF);
}

/*===========================================================================
 * Type Names
 *===========================================================================*/

const char *usym_type_name(usym_type_t type) {
    if (type < sizeof(type_names) / sizeof(type_names[0])) {
        return type_names[type];
    }
    return "unknown";
}

usym_type_t usym_type_parse(const char *name) {
    if (!name) return USYM_UNKNOWN;

    for (size_t i = 0; i < sizeof(type_names) / sizeof(type_names[0]); i++) {
        if (strcasecmp_local(name, type_names[i]) == 0) {
            return (usym_type_t)i;
        }
    }

    return USYM_UNKNOWN;
}

/*===========================================================================
 * Iteration
 *===========================================================================*/

void usym_foreach(const user_symbol_db_t *db, usym_callback_t callback, void *context) {
    if (!db || !callback) return;

    for (size_t i = 0; i < db->count; i++) {
        callback(&db->symbols[i], context);
    }
}

void usym_foreach_type(const user_symbol_db_t *db, usym_type_t type,
                       usym_callback_t callback, void *context) {
    if (!db || !callback) return;

    for (size_t i = 0; i < db->count; i++) {
        if (db->symbols[i].type == type) {
            callback(&db->symbols[i], context);
        }
    }
}

void usym_foreach_range(const user_symbol_db_t *db, uint32_t start_addr,
                        uint32_t end_addr, usym_callback_t callback, void *context) {
    if (!db || !callback) return;

    for (size_t i = 0; i < db->count; i++) {
        uint32_t addr = db->symbols[i].address;
        if (addr >= start_addr && addr <= end_addr) {
            callback(&db->symbols[i], context);
        }
    }
}

/*===========================================================================
 * JSON Import/Export
 *===========================================================================*/

/* Minimal JSON parser for the symbol import schema.
 * Not a general-purpose JSON parser — only handles the specific format:
 * {"symbols": [{"address":"0x...", "name":"...", ...}, ...]}
 */

static const char *json_skip_ws(const char *p) {
    while (*p && isspace((unsigned char)*p)) p++;
    return p;
}

/* Extract a JSON string value (between quotes). Returns pointer past closing quote. */
static const char *json_parse_string(const char *p, char *out, size_t out_size) {
    if (*p != '"') return NULL;
    p++;  /* skip opening quote */
    size_t i = 0;
    while (*p && *p != '"') {
        if (*p == '\\' && *(p + 1)) {
            p++;  /* skip backslash */
            switch (*p) {
                case 'n': if (i < out_size - 1) out[i++] = '\n'; break;
                case 't': if (i < out_size - 1) out[i++] = '\t'; break;
                case '"': if (i < out_size - 1) out[i++] = '"'; break;
                case '\\': if (i < out_size - 1) out[i++] = '\\'; break;
                default: if (i < out_size - 1) out[i++] = *p; break;
            }
        } else {
            if (i < out_size - 1) out[i++] = *p;
        }
        p++;
    }
    out[i] = '\0';
    if (*p == '"') p++;  /* skip closing quote */
    return p;
}

/* Parse a JSON number (integer). Returns pointer past the number. */
static const char *json_parse_int(const char *p, long *out) {
    char *end;
    *out = strtol(p, &end, 0);
    return (end > p) ? end : NULL;
}

static const char *json_skip_value(const char *p, int depth) {
    if (!p || depth > 32) return NULL;
    p = json_skip_ws(p);

    if (*p == '"') {
        char tmp[2];
        return json_parse_string(p, tmp, sizeof(tmp));
    }

    if (*p == '-' || isdigit((unsigned char)*p)) {
        long val;
        return json_parse_int(p, &val);
    }

    if (strncmp(p, "true", 4) == 0) return p + 4;
    if (strncmp(p, "false", 5) == 0) return p + 5;
    if (strncmp(p, "null", 4) == 0) return p + 4;

    if (*p == '{') {
        p++;
        p = json_skip_ws(p);
        if (*p == '}') return p + 1;
        while (*p) {
            char key[32];
            p = json_parse_string(p, key, sizeof(key));
            if (!p) return NULL;
            p = json_skip_ws(p);
            if (*p != ':') return NULL;
            p++;
            p = json_skip_value(p, depth + 1);
            if (!p) return NULL;
            p = json_skip_ws(p);
            if (*p == ',') {
                p++;
                p = json_skip_ws(p);
                continue;
            }
            if (*p == '}') return p + 1;
            return NULL;
        }
        return NULL;
    }

    if (*p == '[') {
        p++;
        p = json_skip_ws(p);
        if (*p == ']') return p + 1;
        while (*p) {
            p = json_skip_value(p, depth + 1);
            if (!p) return NULL;
            p = json_skip_ws(p);
            if (*p == ',') {
                p++;
                p = json_skip_ws(p);
                continue;
            }
            if (*p == ']') return p + 1;
            return NULL;
        }
        return NULL;
    }

    return NULL;
}

bool usym_load_json(user_symbol_db_t *db, const char *filename) {
    if (!db || !filename) return false;

    /* Read entire file */
    FILE *fp = fopen(filename, "rb");
    if (!fp) return false;

    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    if (fsize <= 0 || fsize > 10 * 1024 * 1024) {  /* 10MB limit */
        fclose(fp);
        return false;
    }

    char *data = (char *)malloc((size_t)fsize + 1);
    if (!data) { fclose(fp); return false; }

    size_t read_size = fread(data, 1, (size_t)fsize, fp);
    fclose(fp);
    data[read_size] = '\0';

    usym_db_clear(db);
    strncpy(db->filename, filename, sizeof(db->filename) - 1);
    db->filename[sizeof(db->filename) - 1] = '\0';

    /* Find "symbols" array */
    const char *p = strstr(data, "\"symbols\"");
    if (!p) { free(data); return false; }
    p += 9;  /* past "symbols" */
    p = json_skip_ws(p);
    if (*p == ':') p++;
    p = json_skip_ws(p);
    if (*p != '[') { free(data); return false; }
    p++;  /* past '[' */

    /* Parse each object in the array */
    int count = 0;
    bool parse_error = false;
    while (*p) {
        p = json_skip_ws(p);
        if (*p == ']') break;
        if (*p == ',') { p++; continue; }
        if (*p != '{') { parse_error = true; break; }
        p++;  /* past '{' */

        /* Parse key-value pairs in this object */
        uint32_t addr = 0;
        uint8_t bank = 0;
        char name[USYM_NAME_MAX] = {0};
        char type_str[32] = {0};
        char comment[USYM_COMMENT_MAX] = {0};
        uint16_t size = 0;
        bool has_addr = false;

        while (*p && *p != '}') {
            p = json_skip_ws(p);
            if (*p == ',') { p++; continue; }
            if (*p != '"') { parse_error = true; break; }

            /* Parse key */
            char key[32] = {0};
            p = json_parse_string(p, key, sizeof(key));
            if (!p) { parse_error = true; break; }
            p = json_skip_ws(p);
            if (*p != ':') { parse_error = true; break; }
            p++;
            p = json_skip_ws(p);

            /* Parse value based on key */
            if (strcmp(key, "address") == 0) {
                if (*p == '"') {
                    char addr_str[32] = {0};
                    p = json_parse_string(p, addr_str, sizeof(addr_str));
                    if (!p) { parse_error = true; break; }
                    addr = (uint32_t)strtoul(addr_str, NULL, 0);
                    has_addr = true;
                } else {
                    long val;
                    p = json_parse_int(p, &val);
                    if (!p) { parse_error = true; break; }
                    addr = (uint32_t)val;
                    has_addr = true;
                }
            } else if (strcmp(key, "bank") == 0) {
                long val;
                p = json_parse_int(p, &val);
                if (!p) { parse_error = true; break; }
                bank = (uint8_t)val;
            } else if (strcmp(key, "size") == 0) {
                long val;
                p = json_parse_int(p, &val);
                if (!p) { parse_error = true; break; }
                size = (uint16_t)val;
            } else if (strcmp(key, "name") == 0) {
                p = json_parse_string(p, name, sizeof(name));
                if (!p) { parse_error = true; break; }
            } else if (strcmp(key, "type") == 0) {
                p = json_parse_string(p, type_str, sizeof(type_str));
                if (!p) { parse_error = true; break; }
            } else if (strcmp(key, "comment") == 0) {
                p = json_parse_string(p, comment, sizeof(comment));
                if (!p) { parse_error = true; break; }
            } else {
                p = json_skip_value(p, 0);
                if (!p) { parse_error = true; break; }
            }
        }

        if (parse_error) break;
        if (*p != '}') { parse_error = true; break; }
        p++;  /* past '}' */

        /* Add the symbol if we got at least address and name */
        if (has_addr && name[0]) {
            usym_type_t type = type_str[0] ? usym_type_parse(type_str) : USYM_LABEL;
            user_symbol_t *sym = usym_add(db, addr, bank, name, type);
            if (sym) {
                if (comment[0]) usym_set_comment(sym, comment);
                if (size > 0) sym->size = size;
                sym->modified = false;
                count++;
            }
        }

        p = json_skip_ws(p);
        if (*p == ',') {
            p++;
        } else if (*p != ']') {
            parse_error = true;
            break;
        }
    }

    p = json_skip_ws(p);
    if (!parse_error && *p != ']') {
        parse_error = true;
    }

    if (parse_error) {
        usym_db_clear(db);
        db->dirty = false;
        free(data);
        return false;
    }

    free(data);
    db->dirty = false;
    return count > 0 || db->count > 0;
}

bool usym_save_json(const user_symbol_db_t *db, const char *filename) {
    if (!db || !filename) return false;

    FILE *fp = fopen(filename, "w");
    if (!fp) return false;

    fprintf(fp, "{\n  \"symbols\": [\n");

    for (size_t i = 0; i < db->count; i++) {
        const user_symbol_t *sym = &db->symbols[i];

        fprintf(fp, "    {\"address\": \"0x%06X\", \"name\": \"", sym->address);

        /* Escape JSON string for name */
        for (const char *c = sym->name; *c; c++) {
            if (*c == '"') fprintf(fp, "\\\"");
            else if (*c == '\\') fprintf(fp, "\\\\");
            else fputc(*c, fp);
        }

        fprintf(fp, "\", \"type\": \"%s\"", usym_type_name(sym->type));

        if (sym->bank > 0) {
            fprintf(fp, ", \"bank\": %u", sym->bank);
        }
        if (sym->size > 0) {
            fprintf(fp, ", \"size\": %u", sym->size);
        }
        if (sym->comment[0]) {
            fprintf(fp, ", \"comment\": \"");
            for (const char *c = sym->comment; *c; c++) {
                if (*c == '"') fprintf(fp, "\\\"");
                else if (*c == '\\') fprintf(fp, "\\\\");
                else if (*c == '\n') fprintf(fp, "\\n");
                else fputc(*c, fp);
            }
            fprintf(fp, "\"");
        }

        fprintf(fp, "}%s\n", (i + 1 < db->count) ? "," : "");
    }

    fprintf(fp, "  ]\n}\n");
    fclose(fp);
    return true;
}
