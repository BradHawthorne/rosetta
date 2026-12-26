/**
 * @file types.c
 * @brief pciigs Pascal Type System
 *
 * Pascal types: boolean, char, integer, longint, real, string,
 * pointer, array, record, set, enum, subrange, file, text.
 *
 * IIgs sizes: integer=2, longint=4, char=1, boolean=2 (word),
 * real=8 (SANE extended), pointer=4 (24-bit).
 */

#include "pc_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/*===========================================================================
 * Type Pool
 *===========================================================================*/

/* Previously 512, but APW interface units allocate one pc_type_t per
   imported PROC/FUNC; Windows.p's USES QuickDraw, Events, Controls
   imports ~560 external symbols which, combined with locally-parsed
   types, blew through the old pool and returned NULL from
   pc_type_alloc — downstream callers crashed dereferencing the NULL
   type.  4096 covers the largest APW unit chain (Finder + full
   toolbox) with room to spare. */
#define TYPE_POOL_SIZE 4096

static pc_type_t type_pool[TYPE_POOL_SIZE];
static int type_pool_used = 0;

/* Singleton base types */
static pc_type_t t_void;
static pc_type_t t_boolean;
static pc_type_t t_char;
static pc_type_t t_integer;
static pc_type_t t_longint;
static pc_type_t t_real;
static pc_type_t t_text;
static pc_type_t t_double;
static pc_type_t t_extended;
static pc_type_t t_comp;

/*===========================================================================
 * Lifecycle
 *===========================================================================*/

void pc_types_init(void) {
    type_pool_used = 0;

    memset(&t_void, 0, sizeof(t_void));
    t_void.kind = PC_TYPE_VOID;
    t_void.size = 0;

    memset(&t_boolean, 0, sizeof(t_boolean));
    t_boolean.kind = PC_TYPE_BOOLEAN;
    t_boolean.size = 2;  /* Word-sized on 65816 */
    t_boolean.tag = "Boolean";

    memset(&t_char, 0, sizeof(t_char));
    t_char.kind = PC_TYPE_CHAR;
    t_char.size = 1;
    t_char.tag = "Char";

    memset(&t_integer, 0, sizeof(t_integer));
    t_integer.kind = PC_TYPE_INTEGER;
    t_integer.size = 2;
    t_integer.tag = "Integer";

    memset(&t_longint, 0, sizeof(t_longint));
    t_longint.kind = PC_TYPE_LONGINT;
    t_longint.size = 4;
    t_longint.tag = "Longint";

    memset(&t_real, 0, sizeof(t_real));
    t_real.kind = PC_TYPE_REAL;
    /* Ledger PC-01. This said 8 while carrying the comment "SANE extended".
     * SANE Extended is 10 bytes, `pascal_to_cg_type(PC_TYPE_REAL)` returns
     * CG_TYPE_EXTENDED (sema.c:199), and cg_type_size(CG_TYPE_EXTENDED) is 10
     * (libcg_types.h:57). Storage was allocated from THIS number and accessed
     * through that one, so every real store wrote two bytes past its variable.
     *
     * Measured: `var r : real; guard : integer;` with `guard := 1234; r := 7.0`
     * left guard reading $4001 -- the SANE exponent word of 7.0. The same
     * overrun applied to locals and to record fields holding a real.
     *
     * 10 is the side that matches the comment's intent, the CG type and the
     * runtime's actual format (rt.s dispatches reals to FP816 as Extended).
     * `real` and `double` are therefore NOT the same size here; `double` stays
     * 8 because SANE double genuinely is.
     *
     * Ledger PC-25.  PC-01 settled the two numbers on 10, which matched
     * the code but not the reference: ORCA/Pascal's `real` is a four-byte
     * IEEE single (Pascal.2.2.0 pcommon.pas `realsize = 4`), computed in
     * extended.  Since PC-23 the stack type and the memory type are separate
     * (sema.c pascal_storage_cg_type), so a real VALUE stays extended and
     * only its storage is four bytes, widened by ~S2X and narrowed by ~X2S. */
    t_real.size = 4;  /* IEEE single in memory, extended on the stack */
    t_real.tag = "Real";

    memset(&t_text, 0, sizeof(t_text));
    t_text.kind = PC_TYPE_TEXT;
    t_text.size = 4; /* File pointer */
    t_text.tag = "Text";

    memset(&t_double, 0, sizeof(t_double));
    t_double.kind = PC_TYPE_DOUBLE;
    t_double.size = 8;  /* SANE double */
    t_double.tag = "Double";

    memset(&t_extended, 0, sizeof(t_extended));
    t_extended.kind = PC_TYPE_EXTENDED;
    t_extended.size = 10; /* SANE extended */
    t_extended.tag = "Extended";

    memset(&t_comp, 0, sizeof(t_comp));
    t_comp.kind = PC_TYPE_COMP;
    t_comp.size = 8;  /* 64-bit integer in FP format */
    t_comp.tag = "Comp";
}

pc_type_t *pc_type_alloc(void) {
    if (type_pool_used >= TYPE_POOL_SIZE) {
        /* Silent NULL-return previously — every downstream caller that
           did "t->field = x" would crash on dereference.  Convert to a
           loud fail: print the diagnostic and exit non-zero.  Seen in
           Iteration 1 of the debug roadmap (type_pool bump from 512 to
           4096; if 4096 is ever hit it's a signal to re-architect to
           a chunked-linked-list allocator). */
        fprintf(stderr, "pciigs: fatal: type_pool exhausted (%d entries). "
                "Re-run with a larger TYPE_POOL_SIZE or report as a bug — "
                "see docs/design/DEBUG_ROADMAP.md\n", TYPE_POOL_SIZE);
        exit(2);
    }
    pc_type_t *t = &type_pool[type_pool_used++];
    memset(t, 0, sizeof(*t));
    return t;
}

/* Diagnostic helper: expose current pool utilization so tests and
   future fuzzers can assert headroom remains. */
int pc_type_pool_used(void) { return type_pool_used; }

/* CI sanitizers (LeakSanitizer): pooled types own heap strings -- parameter
 * names (parse_param_list), record field names, pending names and tags.
 * Type declarations give their placeholder a strdup of the declared name,
 * so no tag aliases an AST node name (tests free the parser before the AST).
 * Types are copied by assignment (placeholder = t), so two pool entries can
 * hold the same pointer; each distinct pointer is freed once. */
static const void **pool_freed = NULL;
static int pool_freed_count = 0, pool_freed_cap = 0;

static void pool_free_once(const void *ptr) {
    if (!ptr) return;
    for (int i = 0; i < pool_freed_count; i++)
        if (pool_freed[i] == ptr) return;
    if (pool_freed_count == pool_freed_cap) {
        int nc = pool_freed_cap ? pool_freed_cap * 2 : 256;
        const void **n = realloc(pool_freed, (size_t)nc * sizeof *n);
        if (!n) return;
        pool_freed = n;
        pool_freed_cap = nc;
    }
    pool_freed[pool_freed_count++] = ptr;
    free((void *)ptr);
}

void pc_type_pool_free(void) {
    for (int i = 0; i < type_pool_used; i++) {
        pc_type_t *t = &type_pool[i];
        for (int j = 0; j < t->param_count && j < PC_MAX_PARAMS; j++)
            pool_free_once(t->params[j].name);
        for (int j = 0; j < t->field_count && j < PC_MAX_MEMBERS; j++)
            pool_free_once(t->fields[j].name);
        pool_free_once(t->pending_name);
        pool_free_once(t->tag);
    }
    free(pool_freed);
    pool_freed = NULL;
    pool_freed_count = pool_freed_cap = 0;
}
int pc_type_pool_capacity(void) { return TYPE_POOL_SIZE; }

/*===========================================================================
 * Base Type Singletons
 *===========================================================================*/

pc_type_t *pc_type_void(void)    { return &t_void; }
pc_type_t *pc_type_boolean(void) { return &t_boolean; }
pc_type_t *pc_type_char(void)    { return &t_char; }
pc_type_t *pc_type_integer(void) { return &t_integer; }
pc_type_t *pc_type_longint(void) { return &t_longint; }
pc_type_t *pc_type_real(void)    { return &t_real; }
pc_type_t *pc_type_text(void)    { return &t_text; }
pc_type_t *pc_type_double(void)  { return &t_double; }
pc_type_t *pc_type_extended(void){ return &t_extended; }
pc_type_t *pc_type_comp(void)    { return &t_comp; }

/*===========================================================================
 * Derived Type Constructors
 *===========================================================================*/

pc_type_t *pc_type_string(int max_length) {
    pc_type_t *t = pc_type_alloc();
    if (!t) return NULL;
    t->kind = PC_TYPE_STRING;
    t->string_max = max_length;
    t->size = max_length + 1; /* length byte + chars */
    return t;
}

pc_type_t *pc_type_pointer(pc_type_t *base) {
    pc_type_t *t = pc_type_alloc();
    if (!t) return NULL;
    t->kind = PC_TYPE_POINTER;
    t->base = base;
    t->size = 4; /* 24-bit pointer + padding */
    return t;
}

pc_type_t *pc_type_array(pc_type_t *index, pc_type_t *element) {
    pc_type_t *t = pc_type_alloc();
    if (!t) return NULL;
    t->kind = PC_TYPE_ARRAY;
    t->index_type = index;
    t->base = element;
    if (index) {
        t->low_bound = index->low_bound;
        t->high_bound = index->high_bound;
        /* Compute element count and byte size in 64-bit with bounds checks.
         * An inverted (high < low) or absurd subrange must not produce a
         * negative or wrapped 32-bit size that later mis-sizes allocations. */
        int64_t count = (int64_t)t->high_bound - (int64_t)t->low_bound + 1;
        if (count < 1) count = 1;
        int64_t esz = (element && element->size > 0) ? element->size : 1;
        int64_t total = count * esz;
        if (total > 0x00FFFFFF) total = 0x00FFFFFF; /* clamp past 16MB addr space */
        t->size = (int)total;
    }
    return t;
}

pc_type_t *pc_type_record(const char *tag) {
    pc_type_t *t = pc_type_alloc();
    if (!t) return NULL;
    t->kind = PC_TYPE_RECORD;
    t->tag = tag;
    t->size = 0;
    return t;
}

pc_type_t *pc_type_set(pc_type_t *base_ordinal) {
    pc_type_t *t = pc_type_alloc();
    if (!t) return NULL;
    t->kind = PC_TYPE_SET;
    t->base = base_ordinal;
    t->size = PC_SET_BYTES; /* 256-bit set */
    return t;
}

pc_type_t *pc_type_enum(const char *tag) {
    pc_type_t *t = pc_type_alloc();
    if (!t) return NULL;
    t->kind = PC_TYPE_ENUM;
    t->tag = tag;
    t->size = 2; /* Word */
    return t;
}

pc_type_t *pc_type_subrange(pc_type_t *host, int32_t lo, int32_t hi) {
    pc_type_t *t = pc_type_alloc();
    if (!t) return NULL;
    t->kind = PC_TYPE_SUBRANGE;
    t->base = host;
    t->low_bound = lo;
    t->high_bound = hi;
    t->size = host ? host->size : 2;
    return t;
}

/* Ledger PC-packed.  In a PACKED record or array a subrange whose values fit a byte
 * (0..255 or -128..127) occupies one byte, loaded and stored as a byte (sema
 * pascal_to_cg_type), as `char` already is.  The ORCA/MPW interfaces depend on it:
 * TimeRec is eight Byte fields in 8 bytes, FontID is famNum + two Bytes in 4.  Any other
 * type is returned unchanged.  The result is a copy without the type's name, so the
 * 2-byte type of the same name is not changed and a .sym does not confuse the two. */
pc_type_t *pc_type_packed(pc_type_t *t) {
    if (!t || t->kind != PC_TYPE_SUBRANGE || t->size != 2)
        return t;
    if (!((t->low_bound >= 0 && t->high_bound <= 255) ||
          (t->low_bound >= -128 && t->high_bound <= 127)))
        return t;
    pc_type_t *b = pc_type_alloc();
    if (!b) return t;
    *b = *t;
    b->tag = NULL;
    b->size = 1;
    return b;
}

pc_type_t *pc_type_file(pc_type_t *component) {
    pc_type_t *t = pc_type_alloc();
    if (!t) return NULL;
    t->kind = PC_TYPE_FILE;
    t->base = component;
    t->size = 4; /* File handle */
    return t;
}

pc_type_t *pc_type_proc(pc_type_t *return_type) {
    pc_type_t *t = pc_type_alloc();
    if (!t) return NULL;
    t->kind = PC_TYPE_PROCEDURE;
    t->return_type = return_type;
    t->size = 4; /* Procedure pointer */
    return t;
}

/*===========================================================================
 * Record Fields
 *===========================================================================*/

void pc_type_add_field(pc_type_t *rec, const char *name, pc_type_t *ftype) {
    if (!rec) return;
    if (rec->field_count >= PC_MAX_MEMBERS) {
        /* Silent-skip previously.  Loud fail: the record is now missing
           a field and downstream type-checks will silently mis-resolve.
           Better to fail cleanly than ship wrong types. */
        fprintf(stderr, "pciigs: fatal: record type '%s' exceeded %d fields\n",
                rec->tag ? rec->tag : "<anonymous>", PC_MAX_MEMBERS);
        exit(2);
    }
    if (rec->is_packed)
        ftype = pc_type_packed(ftype);   /* PC-packed */
    pc_field_t *f = &rec->fields[rec->field_count++];
    f->name = name;
    f->type = ftype;
    f->offset = rec->size;
    rec->size += ftype ? ftype->size : 0;
}

pc_field_t *pc_type_find_field(pc_type_t *rec, const char *name) {
    if (!rec || !name) return NULL;
    for (int i = 0; i < rec->field_count; i++) {
        if (rec->fields[i].name &&
            strcasecmp(rec->fields[i].name, name) == 0)
            return &rec->fields[i];
    }
    return NULL;
}

/*===========================================================================
 * Type Queries
 *===========================================================================*/

bool pc_type_is_ordinal(const pc_type_t *t) {
    if (!t) return false;
    switch (t->kind) {
        case PC_TYPE_BOOLEAN:
        case PC_TYPE_CHAR:
        case PC_TYPE_INTEGER:
        case PC_TYPE_LONGINT:
        case PC_TYPE_ENUM:
        case PC_TYPE_SUBRANGE:
            return true;
        default:
            return false;
    }
}

bool pc_type_is_numeric(const pc_type_t *t) {
    if (!t) return false;
    return t->kind == PC_TYPE_INTEGER || t->kind == PC_TYPE_LONGINT ||
           t->kind == PC_TYPE_REAL || t->kind == PC_TYPE_SUBRANGE ||
           t->kind == PC_TYPE_DOUBLE || t->kind == PC_TYPE_EXTENDED ||
           t->kind == PC_TYPE_COMP;
}

bool pc_type_is_string_like(const pc_type_t *t) {
    if (!t) return false;
    if (t->kind == PC_TYPE_STRING) return true;
    /* Packed array of char is string-compatible */
    if (t->kind == PC_TYPE_ARRAY && t->is_packed && t->base &&
        t->base->kind == PC_TYPE_CHAR)
        return true;
    return false;
}

/* Ledger PC-14.  `if (a->kind == b->kind) return true;` made any two records,
 * any two enums, any two arrays and any two pointers mutually assignable -- and
 * lumping every numeric kind together let an enum reach an integer and back.
 * Measured before the fix, all three compiled with rc 0:
 *
 *     i := c        (enum -> integer)
 *     c := i        (integer -> enum, no range check)
 *     s := i        (integer -> string[10]: a BLKMOV of 11 bytes FROM THE VALUE
 *                    of i treated as an address -- reading arbitrary memory)
 *
 * ISO 7185 6.4.5 makes type identity NOMINAL for records, arrays, files and
 * pointers: two separately-declared types are distinct even when written
 * identically.  That is deliberately stricter than structural equality, and it
 * is what a Pascal programmer expects.  This implements identity first and then
 * the small set of genuine compatibilities the standard grants.
 */
static bool pc_same_type(const pc_type_t *a, const pc_type_t *b, int depth) {
    if (a == b) return true;
    if (!a || !b) return false;
    if (depth > 16) return false;          /* recursive pointer types */
    if (a->kind != b->kind) return false;

    switch (a->kind) {
        /* Simple kinds carry no further structure. */
        case PC_TYPE_BOOLEAN: case PC_TYPE_CHAR:  case PC_TYPE_INTEGER:
        case PC_TYPE_LONGINT: case PC_TYPE_REAL:  case PC_TYPE_DOUBLE:
        case PC_TYPE_EXTENDED: case PC_TYPE_COMP: case PC_TYPE_VOID:
            return true;

        case PC_TYPE_STRING:
            /* string[n] and string[m] are assignment-compatible in ORCA and
             * MPW Pascal; the runtime bounds the copy (see PC-12). */
            return true;

        case PC_TYPE_SUBRANGE:
            return a->low_bound == b->low_bound && a->high_bound == b->high_bound &&
                   pc_same_type(a->base, b->base, depth + 1);

        /* ISO 7185 6.4.5 makes these NOMINAL: two separately-declared types are
         * distinct even when written identically, so `a != b` would settle it.
         * That test is not available in this compiler.  `parse_type_decl`
         * (parser.c:1027) resolves a named type by COPYING into a placeholder --
         * `*placeholder = *t` -- so `type Color = (Red,Green,Blue)` leaves the
         * variable holding the placeholder and the enum constants holding `t`:
         * two distinct objects that are the same type by construction.  Pointer
         * identity therefore rejects `c := Green`, which is correct Pascal.
         *
         * Compared structurally instead.  That is WEAKER than the standard --
         * two separately-declared enums with the same member count compare equal
         * -- and weaker is the right direction for a checker added to a working
         * compiler: a false negative accepts a program the standard would
         * reject, a false positive breaks a build that works.  Making the
         * constants share the placeholder would restore nominal identity; that
         * is a parser change and is filed as PC-17 rather than smuggled in
         * here. */
        case PC_TYPE_ENUM:
            /* Ledger PC-17 closed the placeholder split, so `a != b` now means
             * two genuinely distinct declarations and ISO 7185 6.4.5's NOMINAL
             * rule applies.  Reaching here means a != b. */
            return false;

        case PC_TYPE_RECORD:
            /* Nominal, for the same reason as PC_TYPE_ENUM above: two records
             * with identical layouts are still two types.  PC-17. */
            return false;

        case PC_TYPE_FILE:
            return pc_same_type(a->base, b->base, depth + 1);

        case PC_TYPE_ARRAY:
            /* Structural for arrays is the pragmatic choice: the parser builds a
             * fresh pc_type_t for every `array[..] of T` it sees, including for
             * the two sides of what the source clearly means to be one type. */
            return a->low_bound == b->low_bound && a->high_bound == b->high_bound &&
                   a->is_packed == b->is_packed &&
                   pc_same_type(a->base, b->base, depth + 1);

        case PC_TYPE_SET:
            return pc_same_type(a->base, b->base, depth + 1);

        case PC_TYPE_POINTER:
            return pc_same_type(a->base, b->base, depth + 1);

        default:
            return false;
    }
}

static bool pc_is_real_like(const pc_type_t *t) {
    if (!t) return false;
    return t->kind == PC_TYPE_REAL || t->kind == PC_TYPE_DOUBLE ||
           t->kind == PC_TYPE_EXTENDED || t->kind == PC_TYPE_COMP;
}

/* True for the ordinal kinds that share the machine's integer representation.
 * ENUM is deliberately NOT here: an enum is ordinal but is not an integer, and
 * conflating them is half of what PC-14 records. */
static bool pc_is_int_like(const pc_type_t *t) {
    if (!t) return false;
    if (t->kind == PC_TYPE_INTEGER || t->kind == PC_TYPE_LONGINT) return true;
    if (t->kind == PC_TYPE_SUBRANGE)
        return !t->base || t->base->kind != PC_TYPE_ENUM;
    return false;
}

bool pc_type_compatible(const pc_type_t *a, const pc_type_t *b) {
    if (!a || !b) return false;
    if (pc_same_type(a, b, 0)) return true;

    /* Ledger PC-19.  Two procedural types match when their SIGNATURES do.
     * `pc_same_type` above compares the type nodes, and a `function(a, b:
     * integer): integer` written in a TYPE section is a different node from the
     * one built for `function add(...)`, so `f := add` was rejected as
     * "cannot assign procedure to procedure". */
    if (a->kind == PC_TYPE_PROCEDURE && b->kind == PC_TYPE_PROCEDURE) {
        if (a->param_count != b->param_count) return false;
        for (int i = 0; i < a->param_count; i++) {
            if (a->params[i].is_var != b->params[i].is_var) return false;
            if (!pc_same_type(a->params[i].type, b->params[i].type, 0))
                return false;
        }
        if (!a->return_type != !b->return_type) return false;
        if (a->return_type &&
            !pc_same_type(a->return_type, b->return_type, 0)) return false;
        return true;
    }

    /* integer <-> longint <-> integer subrange: widening within one family. */
    if (pc_is_int_like(a) && pc_is_int_like(b)) return true;

    /* An enum and a subrange OF THAT ENUM. */
    if (a->kind == PC_TYPE_ENUM && b->kind == PC_TYPE_SUBRANGE)
        return pc_same_type(a, b->base, 0);
    if (b->kind == PC_TYPE_ENUM && a->kind == PC_TYPE_SUBRANGE)
        return pc_same_type(b, a->base, 0);

    /* Integer -> real family (widening only; the reverse needs trunc/round). */
    if (pc_is_real_like(a) && (pc_is_int_like(b) ||
                                      pc_is_real_like(b)))
        return true;

    /* char <-> string[n] and packed array of char: Pascal's string family. */
    if (pc_type_is_string_like(a) && pc_type_is_string_like(b)) return true;
    if (pc_type_is_string_like(a) && b->kind == PC_TYPE_CHAR) return true;

    /* Any pointer accepts NIL, which the parser types as a bare pointer with no
     * base.  Two pointers with DIFFERENT bases are not compatible. */
    if (a->kind == PC_TYPE_POINTER && b->kind == PC_TYPE_POINTER)
        return !a->base || !b->base;

    return false;
}

bool pc_type_assignable(const pc_type_t *target, const pc_type_t *source) {
    return pc_type_compatible(target, source);
}

const char *pc_type_to_str(const pc_type_t *t) {
    static char buf[128];
    if (!t) return "(null)";
    switch (t->kind) {
        case PC_TYPE_VOID:      return "void";
        case PC_TYPE_BOOLEAN:   return "Boolean";
        case PC_TYPE_CHAR:      return "Char";
        case PC_TYPE_INTEGER:   return "Integer";
        case PC_TYPE_LONGINT:   return "Longint";
        case PC_TYPE_REAL:      return "Real";
        case PC_TYPE_STRING:
            snprintf(buf, sizeof(buf), "String[%d]", t->string_max);
            return buf;
        case PC_TYPE_POINTER:   return "^pointer";
        case PC_TYPE_ARRAY:     return "array";
        case PC_TYPE_RECORD:    return t->tag ? t->tag : "record";
        case PC_TYPE_SET:       return "set";
        case PC_TYPE_ENUM:      return t->tag ? t->tag : "enum";
        case PC_TYPE_SUBRANGE:
            snprintf(buf, sizeof(buf), "%d..%d",
                     (int)t->low_bound, (int)t->high_bound);
            return buf;
        case PC_TYPE_FILE:      return "file";
        case PC_TYPE_PROCEDURE: return "procedure";
        case PC_TYPE_TEXT:      return "Text";
        case PC_TYPE_DOUBLE:    return "Double";
        case PC_TYPE_EXTENDED:  return "Extended";
        case PC_TYPE_COMP:      return "Comp";
        default:                return "?";
    }
}
