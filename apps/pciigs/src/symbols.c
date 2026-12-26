/**
 * @file symbols.c
 * @brief pciigs Pascal Scoped Symbol Table — heap-allocated entries
 *
 * Manages Pascal's block-scoped symbols with support for nested
 * procedures.  Case-insensitive lookups matching Pascal semantics.
 *
 * Symbols are heap-allocated individually so AST nodes that capture
 * a sym pointer at parse time keep seeing valid kind/offset/etc even
 * after the symbol falls out of scope — needed because sema runs
 * after all parsing completes and depends on stable AST sym pointers.
 *
 * Earlier design used a fixed by-value array with pop_scope shrinking
 * count.  That allowed later adds to overwrite popped-scope slots and
 * silently corrupted AST sym pointers (the bug that made
 * `function f(x:integer); ...; var r:integer` resolve the body's `x`
 * to the global `r`).  Heap allocation gives stable pointers without
 * sacrificing scope-aware lookup.
 */

#include "pc_internal.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>

/*===========================================================================
 * Symbol Table Implementation
 *===========================================================================*/

#define PC_SYMTAB_INITIAL_CAPACITY 1024

struct pc_symtab {
    /* Visible symbols — pointers into the all_alloc array.  Pop_scope
     * shrinks count without freeing the underlying symbols, so AST
     * pointers stay valid. */
    pc_symbol_t **symbols;
    int count;
    int capacity;

    /* All-time list of heap-allocated symbols.  Grows monotonically
     * as add() runs.  Used only for cleanup in pc_symtab_free. */
    pc_symbol_t **all_alloc;
    int all_alloc_count;
    int all_alloc_capacity;

    int scope_stack[PC_MAX_SCOPES];
    int scope_depth;
};

static int symtab_grow_visible(pc_symtab_t *tab) {
    int new_cap = tab->capacity ? tab->capacity * 2 : PC_SYMTAB_INITIAL_CAPACITY;
    pc_symbol_t **new_arr = realloc(tab->symbols, new_cap * sizeof(*new_arr));
    if (!new_arr) return 0;
    tab->symbols = new_arr;
    tab->capacity = new_cap;
    return 1;
}

static int symtab_grow_alloc(pc_symtab_t *tab) {
    int new_cap = tab->all_alloc_capacity
                ? tab->all_alloc_capacity * 2
                : PC_SYMTAB_INITIAL_CAPACITY;
    pc_symbol_t **new_arr = realloc(tab->all_alloc, new_cap * sizeof(*new_arr));
    if (!new_arr) return 0;
    tab->all_alloc = new_arr;
    tab->all_alloc_capacity = new_cap;
    return 1;
}

pc_symtab_t *pc_symtab_create(void) {
    pc_symtab_t *tab = calloc(1, sizeof(pc_symtab_t));
    if (!tab) return NULL;
    tab->scope_stack[0] = 0;
    return tab;
}

void pc_symtab_free(pc_symtab_t *tab) {
    if (!tab) return;
    for (int i = 0; i < tab->all_alloc_count; i++) {
        free((char *)tab->all_alloc[i]->name);
        free((void *)tab->all_alloc[i]->inline_asm);   /* INLINE operand text */
        /* PC-nested-names: asm_name is always the table's own strdup (sema.c). */
        free((void *)tab->all_alloc[i]->asm_name);
        free(tab->all_alloc[i]);
    }
    free(tab->all_alloc);
    free(tab->symbols);
    free(tab);
}

void pc_symtab_push_scope(pc_symtab_t *tab) {
    if (tab->scope_depth + 1 >= PC_MAX_SCOPES) return;
    tab->scope_depth++;
    tab->scope_stack[tab->scope_depth] = tab->count;
}

void pc_symtab_pop_scope(pc_symtab_t *tab) {
    if (tab->scope_depth <= 0) return;
    /* Shrink visible count to drop popped-scope symbols from lookup.
     * The underlying symbols stay alive in all_alloc — AST nodes
     * keep valid pointers.  Subsequent add() calls allocate fresh
     * symbols rather than reusing the dropped slots. */
    tab->count = tab->scope_stack[tab->scope_depth];
    tab->scope_depth--;
}

int pc_symtab_scope_depth(pc_symtab_t *tab) {
    return tab->scope_depth;
}

static int name_eq(const char *a, const char *b) {
    /* Case-insensitive comparison for Pascal */
    return strcasecmp(a, b) == 0;
}

pc_symbol_t *pc_symtab_add(pc_symtab_t *tab, const char *name,
                            pc_sym_kind_t kind, pc_type_t *type) {
    /* Grow visible array if needed */
    if (tab->count >= tab->capacity && !symtab_grow_visible(tab)) {
        fprintf(stderr, "pciigs: fatal: symbol table allocation failed\n");
        exit(2);
    }
    /* Grow all_alloc array if needed */
    if (tab->all_alloc_count >= tab->all_alloc_capacity &&
        !symtab_grow_alloc(tab)) {
        fprintf(stderr, "pciigs: fatal: symbol allocation failed\n");
        exit(2);
    }

    pc_symbol_t *sym = calloc(1, sizeof(pc_symbol_t));
    if (!sym) {
        fprintf(stderr, "pciigs: fatal: out of memory allocating symbol\n");
        exit(2);
    }
    /* The table owns its own copy of each name.  Callers pass AST names
     * (freed with the tree), field names (owned by the type), strdup'd
     * .sym names and string literals, and pc_symtab_free used to free
     * none of them (LeakSanitizer, CI sanitizers: import_sym_file). */
    sym->name = name ? strdup(name) : NULL;
    sym->kind = kind;
    sym->type = type;
    sym->scope_level = tab->scope_depth;
    sym->sl_param_offset = -1;

    /* Track for cleanup */
    tab->all_alloc[tab->all_alloc_count++] = sym;
    /* Make visible at current scope */
    tab->symbols[tab->count++] = sym;

    return sym;
}

/* Diagnostic helpers for Iteration 1 headroom monitoring.  pc_symtab_capacity
 * now returns the visible-array capacity which grows dynamically — kept
 * for API compat with callers that report capacity vs used. */
int pc_symtab_used(const pc_symtab_t *tab) { return tab->count; }
int pc_symtab_capacity(void) { return INT_MAX; }

/* APW / legacy-Apple unit-name aliases.  Iteration 10: consolidated
   from two separate copies in parser.c and sema.c.  GS/OS source uses
   abbreviations like qdintf/gsintf/MiscTools/Prodos16 for units that
   APW Pascal shipped as QuickDraw/GSOS/MiscTool/ProDOS. */
const char *pc_resolve_unit_alias(const char *name) {
    struct {
        const char *from;
        const char *to;
    } aliases[] = {
        { "qdintf",     "QuickDraw" },
        { "QDIntf",     "QuickDraw" },
        { "gsintf",     "GSOS" },
        { "GSIntf",     "GSOS" },
        { "MiscTools",  "MiscTool" },
        { "MiscTools2", "MiscTool" },
        { "Prodos16",   "ProDOS" },
        { "prodos16",   "ProDOS" },
        { "Pascalio",   "PasLibIntf" },
        { "PasLibIO",   "PasLibIntf" },
    };
    size_t n = sizeof(aliases) / sizeof(aliases[0]);
    for (size_t i = 0; i < n; i++) {
        if (strcasecmp(name, aliases[i].from) == 0) {
            return aliases[i].to;
        }
    }
    return NULL;
}

/* Ledger PC-17.  Re-point every symbol that holds `from` to `to`.
 *
 * `parse_type_decl` resolves a named type by COPYING into a pre-allocated
 * placeholder (`*placeholder = *t`), so that forward references made against the
 * placeholder resolve without relinking.  The side effect is that after
 * `type Color = (Red, Green, Blue)` there are TWO pc_type_t objects for Color:
 * variables get the placeholder, and the enum constants registered inside
 * parse_type got `t`.  Byte-identical, semantically one type, different
 * pointers -- which makes pointer identity, the natural implementation of ISO
 * 7185's nominal type rules, reject `c := Green`.
 *
 * Walking `all_alloc` rather than `symbols` is deliberate: constants registered
 * in a scope that has since been popped are still reachable from the AST, and
 * they must be re-pointed too or the same split reappears one scope up. */
void pc_symtab_retype(pc_symtab_t *tab, const pc_type_t *from, pc_type_t *to) {
    if (!tab || !from || !to || from == to) return;
    for (int i = 0; i < tab->all_alloc_count; i++) {
        pc_symbol_t *sym = tab->all_alloc[i];
        if (sym && sym->type == from) {
            sym->type = to;
        }
    }
}

/* Ledger PC-uses-order.  MPW and ORCA Pascal let a program name its units in any order:
 * Teach's uEvent says `uses ..., TextEdit, Fonts`, and TextEdit's TEStyle has a field of
 * Fonts' type FontID.  pciigs bound a .sym type reference by name only to a type ALREADY
 * imported, so reading TextEdit first left styleFontID an anonymous 4-byte record, and
 * `TempID := ThisStyle.styleFontID` was refused.  pc_sym_parse_typeref now keeps such a
 * record reference's name; this pass, run when the uses clause is complete, binds it to the
 * record of that name and size, wherever the stand-in is reachable from a symbol: a record
 * field, a pointer or array base, a variable, a parameter or a result. */
typedef struct { const pc_type_t **v; int n, cap; } pc_seen_t;

static bool seen_add(pc_seen_t *s, const pc_type_t *t) {
    for (int i = 0; i < s->n; i++)
        if (s->v[i] == t) return false;
    if (s->n == s->cap) {
        int cap = s->cap ? s->cap * 2 : 256;
        const pc_type_t **v = realloc(s->v, (size_t)cap * sizeof *v);
        if (!v) return false;
        s->v = v;
        s->cap = cap;
    }
    s->v[s->n++] = t;
    return true;
}

static pc_type_t *rebind_one(pc_symtab_t *tab, pc_type_t *t) {
    if (!t || !t->pending_name) return t;
    pc_symbol_t *ts = pc_symtab_lookup(tab, t->pending_name);
    if (ts && ts->kind == PC_SYM_TYPE && ts->type && ts->type != t &&
        ts->type->kind == PC_TYPE_RECORD && ts->type->size == t->size)
        return ts->type;
    return t;
}

static void rebind_walk(pc_symtab_t *tab, pc_type_t *t, pc_seen_t *seen) {
    if (!t || !seen_add(seen, t)) return;
    t->base = rebind_one(tab, t->base);
    rebind_walk(tab, t->base, seen);
    if (t->kind == PC_TYPE_RECORD) {
        for (int i = 0; i < t->field_count; i++) {
            t->fields[i].type = rebind_one(tab, t->fields[i].type);
            rebind_walk(tab, t->fields[i].type, seen);
        }
    }
    if (t->kind == PC_TYPE_PROCEDURE) {
        t->return_type = rebind_one(tab, t->return_type);
        rebind_walk(tab, t->return_type, seen);
        for (int i = 0; i < t->param_count; i++) {
            t->params[i].type = rebind_one(tab, t->params[i].type);
            rebind_walk(tab, t->params[i].type, seen);
        }
    }
}

void pc_sym_rebind(pc_symtab_t *tab) {
    if (!tab) return;
    pc_seen_t seen = {0};
    for (int i = 0; i < tab->all_alloc_count; i++) {
        pc_symbol_t *sym = tab->all_alloc[i];
        if (!sym) continue;
        sym->type = rebind_one(tab, sym->type);
        rebind_walk(tab, sym->type, &seen);
    }
    free(seen.v);
}

pc_symbol_t *pc_symtab_lookup(pc_symtab_t *tab, const char *name) {
    /* Search from most recent to oldest (inner scope first) */
    for (int i = tab->count - 1; i >= 0; i--) {
        if (tab->symbols[i]->name && name_eq(tab->symbols[i]->name, name))
            return tab->symbols[i];
    }
    return NULL;
}

pc_symbol_t *pc_symtab_lookup_local(pc_symtab_t *tab, const char *name) {
    int scope_start = tab->scope_stack[tab->scope_depth];
    for (int i = tab->count - 1; i >= scope_start; i--) {
        if (tab->symbols[i]->name && name_eq(tab->symbols[i]->name, name))
            return tab->symbols[i];
    }
    return NULL;
}

/*===========================================================================
 * Symbol file (.sym) vocabulary
 *
 * The writer (sema.c) and the readers (parser.c, sema.c) share ONE table of
 * kind tags, one inverse, and one format version, so they cannot drift.
 *===========================================================================*/

/* Ledger PC-05. The `.sym` interface records were `PROC;name;param_bytes` and
 * `FUNC;name;ret_size;param_bytes` -- no per-parameter type and no var-ness. The
 * importer therefore built `pc_type_proc(NULL)` with `param_count = 0`, so
 * `is_var_param` at every cross-unit call site was false and a
 * `procedure bump(var x : integer)` compiled to `LDA n / PHA` -- the VALUE --
 * leaving `n` unchanged and storing through pointer $0005. Return types were
 * reconstructed from SIZE alone (4 -> longint, 1 -> char, everything else ->
 * integer), so `function half(r : real) : real` recorded `FUNC;half;8;20`, was
 * imported as integer, and the caller read 2 bytes where the callee left 10.
 *
 * The signature is now appended as extra `;`-separated fields. An older reader
 * stops at the fields it knows (its `sscanf` format ends there), and this reader
 * treats their absence as "no signature information", so old and new `.sym`
 * files interoperate in both directions.
 *
 * A TAG is written rather than the enum's integer: `pc_type_kind_t` is an
 * internal enum, and serialising its ordinal would make a reordering silently
 * change the meaning of every already-written .sym file on disk. */
const char *pc_kind_tag(const pc_type_t *t) {
    if (!t) return "void";
    switch (t->kind) {
        case PC_TYPE_BOOLEAN:   return "bool";
        case PC_TYPE_CHAR:      return "char";
        case PC_TYPE_INTEGER:   return "int";
        case PC_TYPE_LONGINT:   return "long";
        case PC_TYPE_REAL:      return "real";
        case PC_TYPE_DOUBLE:    return "double";
        case PC_TYPE_EXTENDED:  return "ext";
        case PC_TYPE_COMP:      return "comp";
        case PC_TYPE_STRING:    return "str";
        case PC_TYPE_SET:       return "set";
        case PC_TYPE_RECORD:    return "rec";
        case PC_TYPE_ARRAY:     return "arr";
        case PC_TYPE_POINTER:   return "ptr";
        case PC_TYPE_FILE:      return "file";
        case PC_TYPE_TEXT:      return "text";
        case PC_TYPE_ENUM:      return "enum";
        case PC_TYPE_SUBRANGE:  return "sub";
        case PC_TYPE_PROCEDURE: return "proc";
        default:                return "void";
    }
}

/* Ledger PC-05: rebuild a parameter/return type from the `<tag>:<size>` pair the
 * .sym now carries. What the call site actually needs from a cross-unit type is
 * (a) is_var -> push an address, (b) the push size, and (c) is_addr_compound ->
 * push an address; a synthetic type with the right KIND and SIZE supplies all
 * three. Full structural fidelity across units would need the member layout too,
 * which is a larger change and is not what miscompiled the call. */
pc_type_t *pc_type_from_tag(const char *tag, int size) {
    if (!tag || !*tag)                    return NULL;
    if (strcmp(tag, "bool") == 0)         return pc_type_boolean();
    if (strcmp(tag, "char") == 0)         return pc_type_char();
    if (strcmp(tag, "int") == 0)          return pc_type_integer();
    if (strcmp(tag, "long") == 0)         return pc_type_longint();
    if (strcmp(tag, "real") == 0)         return pc_type_real();
    if (strcmp(tag, "double") == 0)       return pc_type_double();
    if (strcmp(tag, "ext") == 0)          return pc_type_extended();
    if (strcmp(tag, "comp") == 0)         return pc_type_comp();
    if (strcmp(tag, "text") == 0)         return pc_type_text();
    if (strcmp(tag, "str") == 0)          return pc_type_string(size > 0 ? size - 1 : 255);
    if (strcmp(tag, "set") == 0)          return pc_type_set(NULL);
    if (strcmp(tag, "ptr") == 0)          return pc_type_pointer(NULL);
    if (strcmp(tag, "file") == 0)         return pc_type_file(NULL);
    if (strcmp(tag, "enum") == 0)         return pc_type_integer();
    /* PC-packed: a 1-byte subrange (a packed field or element) stays one byte; its
     * bounds follow inline.  Any other subrange imports as its integer host. */
    if (strcmp(tag, "sub") == 0)
        return size == 1 ? pc_type_packed(pc_type_subrange(pc_type_integer(), 0, 255))
                         : pc_type_integer();
    if (strcmp(tag, "proc") == 0)         return pc_type_proc(NULL);
    if (strcmp(tag, "rec") == 0) {
        pc_type_t *t = pc_type_record(NULL);
        if (t) t->size = size;
        return t;
    }
    if (strcmp(tag, "arr") == 0) {
        /* Element/index detail is not carried; size is what the ABI needs. */
        pc_type_t *t = pc_type_array(NULL, NULL);
        if (t) t->size = size;
        return t;
    }
    return NULL;   /* "void" and anything unrecognised */
}

/* A `.sym` begins with `PCSYM;<PC_SYM_FORMAT>`.  Anything else -- no header (a
 * file written before the version existed) or another number -- is refused:
 * every `.sym` is a build product of this compiler, so rebuilding the unit is
 * free, and a tolerant reader would silently import variables without types
 * again (FIRST_PRINCIPLES P1).  The message names the unit, the file, the
 * format found and the remedy. */
bool pc_sym_check_header(FILE *f, const char *unit, const char *path,
                         char *err, size_t errsz) {
    char line[128];
    int found = -1;
    if (fgets(line, sizeof line, f) && strncmp(line, "PCSYM;", 6) == 0)
        found = atoi(line + 6);
    if (found == PC_SYM_FORMAT) return true;
    if (found < 0)
        snprintf(err, errsz,
                 "symbol file '%s' for unit '%s' has no PCSYM format header "
                 "(written before the format was versioned); this pciigs reads "
                 "format %d: rebuild unit '%s' with this compiler",
                 path, unit, PC_SYM_FORMAT, unit);
    else
        snprintf(err, errsz,
                 "symbol file '%s' for unit '%s' is format %d; this pciigs reads "
                 "format %d: rebuild unit '%s' with this compiler",
                 path, unit, found, PC_SYM_FORMAT, unit);
    return false;
}

/* Read one line of ANY length into a growing buffer (newline and CR stripped).
 * A `.sym` record has no length bound -- a REC lists every field of a record,
 * and a record with a few dozen long field names exceeds 512 bytes -- and the
 * readers used a fixed `char line[512]`, so a long REC was cut mid-field and the
 * rest of the record silently vanished. */
bool pc_sym_read_line(FILE *f, char **buf, size_t *cap) {
    size_t n = 0;
    int c;
    if (!*buf) { *cap = 256; *buf = malloc(*cap); if (!*buf) return false; }
    while ((c = fgetc(f)) != EOF) {
        if (c == '\n') break;
        if (n + 1 >= *cap) {
            char *nb = realloc(*buf, *cap * 2);
            if (!nb) return false;
            *buf = nb; *cap *= 2;
        }
        (*buf)[n++] = (char)c;
    }
    if (c == EOF && n == 0) return false;
    if (n && (*buf)[n - 1] == '\r') n--;
    (*buf)[n] = '\0';
    return true;
}

/* The inverse of pc_kind_tag for the kind itself (TYPE records name the kind of
 * the declared type by tag, never by enum ordinal). */
bool pc_kind_from_tag(const char *tag, pc_type_kind_t *kind) {
    static const pc_type_kind_t all[] = {
        PC_TYPE_BOOLEAN, PC_TYPE_CHAR, PC_TYPE_INTEGER, PC_TYPE_LONGINT,
        PC_TYPE_REAL, PC_TYPE_DOUBLE, PC_TYPE_EXTENDED, PC_TYPE_COMP,
        PC_TYPE_STRING, PC_TYPE_SET, PC_TYPE_RECORD, PC_TYPE_ARRAY,
        PC_TYPE_POINTER, PC_TYPE_FILE, PC_TYPE_TEXT, PC_TYPE_ENUM,
        PC_TYPE_SUBRANGE, PC_TYPE_PROCEDURE };
    pc_type_t probe;
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        memset(&probe, 0, sizeof probe);
        probe.kind = all[i];
        if (strcmp(pc_kind_tag(&probe), tag) == 0) { *kind = all[i]; return true; }
    }
    return false;
}

/* A type REFERENCE in a `.sym` is
 *     <kindtag>:<size>:<typename>[{<low>,<high>,<base reference>}]
 * the structural description (always); the declared name when the type has one;
 * and, for an ANONYMOUS array / pointer / set, its bounds and base reference
 * inline (`var a: array[1..9] of PartRec` exports the element type, so
 * `with a[i] do` works after import).  An anonymous record cannot be written
 * inline (it needs its field list): it keeps kind and size.  Writer and reader
 * share this one grammar for VAR, REC fields and the base of a TYPE.
 * `void:0:` is "no type". */
void pc_sym_write_typeref(FILE *f, const pc_type_t *t) {
    fprintf(f, "%s:%d:%s", pc_kind_tag(t), t ? t->size : 0,
            (t && t->tag) ? t->tag : "");
    if (t && !t->tag && t->base &&
        (t->kind == PC_TYPE_ARRAY || t->kind == PC_TYPE_POINTER ||
         t->kind == PC_TYPE_SET ||
         (t->kind == PC_TYPE_SUBRANGE && t->size == 1))) {   /* PC-packed: signedness */
        fprintf(f, "{%d,%d,", (int)t->low_bound, (int)t->high_bound);
        pc_sym_write_typeref(f, t->base);
        fputc('}', f);
    }
}

/* Resolve a reference.  A name binds to the TYPE already imported under it
 * (so a record keeps its fields and a pointer its target) provided that TYPE
 * has the same kind: another unit's same-named type of a different kind does not
 * capture the reference.  Otherwise the structural description stands.
 * Returns false for a malformed reference; *out is NULL for `void`. */
bool pc_sym_parse_typeref(pc_symtab_t *st, const char *s, size_t len, pc_type_t **out) {
    char tag[32], name[256];
    size_t i = 0;
    size_t n = 0;
    long size = 0;
    while (i < len && s[i] != ':' && n + 1 < sizeof tag) tag[n++] = s[i++];
    tag[n] = '\0';
    if (i >= len || s[i] != ':' || n == 0) return false;
    i++;
    {
        char num[24];
        n = 0;
        while (i < len && s[i] != ':' && n + 1 < sizeof num) num[n++] = s[i++];
        num[n] = '\0';
        char *end;
        size = strtol(num, &end, 10);
        if (n == 0 || *end || i >= len || s[i] != ':') return false;
        i++;
    }
    n = 0;
    while (i < len && s[i] != '{' && n + 1 < sizeof name) name[n++] = s[i++];
    name[n] = '\0';
    const char *inl = NULL, *inl_end = NULL;
    if (i < len && s[i] == '{') {
        if (s[len - 1] != '}') return false;
        inl = s + i + 1;
        inl_end = s + len - 1;
    } else if (i < len) {
        return false;
    }
    if (strcmp(tag, "void") == 0) { *out = NULL; return true; }
    if (*name) {
        pc_symbol_t *ts = pc_symtab_lookup(st, name);
        if (ts && ts->kind == PC_SYM_TYPE && ts->type &&
            strcmp(pc_kind_tag(ts->type), tag) == 0 &&
            (ts->type->size == size || ts->type->kind == PC_TYPE_RECORD)) {
            /* PC-packed: and the same size -- a packed Byte field (1 byte) is not the
             * 2-byte type Byte.  A record's size is completed by its REC line later. */
            *out = ts->type;
            return true;
        }
    }
    pc_type_t *t = pc_type_from_tag(tag, (int)size);
    if (!t) return false;
    if (*name && strcmp(tag, "rec") == 0)
        t->pending_name = strdup(name);   /* PC-uses-order: pc_sym_rebind binds it later */
    if (inl) {
        long lo, hi;
        char *e1, *e2;
        lo = strtol(inl, &e1, 10);
        if (e1 == inl || *e1 != ',') return false;
        hi = strtol(e1 + 1, &e2, 10);
        if (e2 == e1 + 1 || *e2 != ',') return false;
        pc_type_t *base = NULL;
        if (!pc_sym_parse_typeref(st, e2 + 1, (size_t)(inl_end - (e2 + 1)), &base))
            return false;
        t->base = base;
        t->low_bound = (int32_t)lo;
        t->high_bound = (int32_t)hi;
        if (t->kind == PC_TYPE_ARRAY)
            t->index_type = pc_type_subrange(pc_type_integer(), (int32_t)lo, (int32_t)hi);
    }
    *out = t;
    return true;
}
