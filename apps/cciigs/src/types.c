/**
 * @file types.c
 * @brief C89 Type System for cciigs
 *
 * Manages C types: base types (int, char, etc.), pointers, arrays,
 * structs, unions, enums, typedefs, function signatures, and qualifiers.
 * Implements usual arithmetic conversions and integer promotions.
 */

#include "cc_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

/*===========================================================================
 * Type Node Pool
 *===========================================================================*/

/* Type nodes come from a chain of fixed-size chunks that are never moved, so
 * a type's address is stable for the whole compile; cc_types_init rewinds to
 * the first chunk and reuses the chain.  A single static pool of 4096 nodes
 * returned NULL when full, and the parser stored through the result, so a
 * program with enough declarations crashed the compiler (CC-26). */
#define TYPE_CHUNK_NODES 4096
typedef struct type_chunk {
    struct type_chunk *next;
    cc_type_t nodes[TYPE_CHUNK_NODES];
} type_chunk_t;
static type_chunk_t *type_first = NULL;  /* the chain */
static type_chunk_t *type_cur = NULL;    /* the chunk being filled */
static int type_cur_used = 0;

/* Pre-built base types */
static cc_type_t *type_void_ptr;
static cc_type_t *type_char_ptr;
static cc_type_t *type_int_ptr;
static cc_type_t *type_long_ptr;
static cc_type_t *type_uchar_ptr;
static cc_type_t *type_uint_ptr;
static cc_type_t *type_ulong_ptr;
static cc_type_t *type_llong_ptr;
static cc_type_t *type_ullong_ptr;
static cc_type_t *type_short_ptr;
static cc_type_t *type_ushort_ptr;
static cc_type_t *type_float_ptr;
static cc_type_t *type_double_ptr;
static cc_type_t *type_bool_ptr;

cc_type_t *cc_type_alloc(void) {
    if (!type_cur || type_cur_used == TYPE_CHUNK_NODES) {
        type_chunk_t *next = type_cur ? type_cur->next : type_first;
        if (!next) {
            next = malloc(sizeof(*next));
            if (!next) {
                fprintf(stderr, "cciigs: out of memory for type nodes\n");
                exit(1);
            }
            next->next = NULL;
            if (type_cur) type_cur->next = next;
            else type_first = next;
        }
        type_cur = next;
        type_cur_used = 0;
    }
    cc_type_t *t = &type_cur->nodes[type_cur_used++];
    memset(t, 0, sizeof(*t));
    return t;
}

/* CI sanitizers (LeakSanitizer): pooled types own heap strings (struct tags,
 * member names, parameter name arrays).  Types are copied by assignment, so
 * copies share those pointers; each distinct pointer is freed once, before the
 * pool is rewound or at exit.  Tests inspect types after the parser is freed,
 * so nothing is released until the next cc_types_init. */
static const void **tf_seen = NULL;
static int tf_count = 0, tf_cap = 0;
static bool tf_atexit = false;

static void tf_free_once(const void *ptr) {
    if (!ptr) return;
    for (int i = 0; i < tf_count; i++)
        if (tf_seen[i] == ptr) return;
    if (tf_count == tf_cap) {
        int nc = tf_cap ? tf_cap * 2 : 256;
        const void **n = realloc(tf_seen, (size_t)nc * sizeof *n);
        if (!n) return;
        tf_seen = n;
        tf_cap = nc;
    }
    tf_seen[tf_count++] = ptr;
    free((void *)ptr);
}

static const void **hp_list = NULL;
static int hp_count = 0, hp_cap = 0;

void cc_type_note_heap_params(const void *params) {
    if (!params) return;
    if (hp_count == hp_cap) {
        int nc = hp_cap ? hp_cap * 2 : 64;
        const void **n = realloc(hp_list, (size_t)nc * sizeof *n);
        if (!n) return;
        hp_list = n;
        hp_cap = nc;
    }
    hp_list[hp_count++] = params;
}

static bool tf_is_heap_params(const void *params) {
    for (int i = 0; i < hp_count; i++)
        if (hp_list[i] == params) return true;
    return false;
}

static void type_pool_release_contents(void) {
    for (type_chunk_t *c = type_first; c; c = c->next) {
        int used = (c == type_cur) ? type_cur_used : TYPE_CHUNK_NODES;
        for (int i = 0; i < used; i++) {
            cc_type_t *t = &c->nodes[i];
            tf_free_once(t->tag);
            t->tag = NULL;
            for (int j = 0; j < t->member_count && j < CC_MAX_MEMBERS; j++)
                tf_free_once(t->members[j].name);
            if (t->param_names) {
                for (int j = 0; j < t->param_count; j++)
                    tf_free_once(t->param_names[j]);
                tf_free_once(t->param_names);
                t->param_names = NULL;
            }
            if (t->param_words) {
                for (int j = 0; j < t->param_count; j++)
                    tf_free_once(t->param_words[j]);
                tf_free_once(t->param_words);
                t->param_words = NULL;
            }
            if (t->params && tf_is_heap_params(t->params)) tf_free_once(t->params);
            t->params = NULL;
        }
        if (c == type_cur) break;
    }
    free(tf_seen);
    tf_seen = NULL;
    tf_count = tf_cap = 0;
}

void cc_types_init(void) {
    type_pool_release_contents();
    if (!tf_atexit) { atexit(type_pool_release_contents); tf_atexit = true; }
    type_cur = type_first;
    type_cur_used = 0;

    /* Create base types as singletons */
    type_void_ptr = cc_type_alloc();
    type_void_ptr->kind = TYPE_VOID;

    type_char_ptr = cc_type_alloc();
    type_char_ptr->kind = TYPE_CHAR;
    type_char_ptr->size = 1;
    type_char_ptr->is_signed = true;

    type_uchar_ptr = cc_type_alloc();
    type_uchar_ptr->kind = TYPE_CHAR;
    type_uchar_ptr->size = 1;
    type_uchar_ptr->is_signed = false;

    type_short_ptr = cc_type_alloc();
    type_short_ptr->kind = TYPE_SHORT;
    type_short_ptr->size = 2;
    type_short_ptr->is_signed = true;

    type_ushort_ptr = cc_type_alloc();
    type_ushort_ptr->kind = TYPE_SHORT;
    type_ushort_ptr->size = 2;
    type_ushort_ptr->is_signed = false;

    type_int_ptr = cc_type_alloc();
    type_int_ptr->kind = TYPE_INT;
    type_int_ptr->size = 2;  /* 16-bit int on 65816 */
    type_int_ptr->is_signed = true;

    type_uint_ptr = cc_type_alloc();
    type_uint_ptr->kind = TYPE_INT;
    type_uint_ptr->size = 2;
    type_uint_ptr->is_signed = false;

    type_long_ptr = cc_type_alloc();
    type_long_ptr->kind = TYPE_LONG;
    type_long_ptr->size = 4;
    type_long_ptr->is_signed = true;

    type_ulong_ptr = cc_type_alloc();
    type_ulong_ptr->kind = TYPE_LONG;
    type_ulong_ptr->size = 4;
    type_ulong_ptr->is_signed = false;

    type_llong_ptr = cc_type_alloc();
    type_llong_ptr->kind = TYPE_LLONG;
    type_llong_ptr->size = 8;
    type_llong_ptr->is_signed = true;

    type_ullong_ptr = cc_type_alloc();
    type_ullong_ptr->kind = TYPE_LLONG;
    type_ullong_ptr->size = 8;
    type_ullong_ptr->is_signed = false;

    type_float_ptr = cc_type_alloc();
    type_float_ptr->kind = TYPE_FLOAT;
    type_float_ptr->size = 4;

    type_double_ptr = cc_type_alloc();
    type_double_ptr->kind = TYPE_DOUBLE;
    type_double_ptr->size = 8;

    type_bool_ptr = cc_type_alloc();
    type_bool_ptr->kind = TYPE_BOOL;
    type_bool_ptr->size = 1;
    type_bool_ptr->is_signed = false;
}

/*===========================================================================
 * Base Type Accessors
 *===========================================================================*/

cc_type_t *cc_type_void(void)     { return type_void_ptr; }
cc_type_t *cc_type_char(void)     { return type_char_ptr; }
cc_type_t *cc_type_uchar(void)    { return type_uchar_ptr; }
cc_type_t *cc_type_short(void)    { return type_short_ptr; }
cc_type_t *cc_type_ushort(void)   { return type_ushort_ptr; }
cc_type_t *cc_type_int(void)      { return type_int_ptr; }
cc_type_t *cc_type_uint(void)     { return type_uint_ptr; }
cc_type_t *cc_type_long(void)     { return type_long_ptr; }
cc_type_t *cc_type_ulong(void)    { return type_ulong_ptr; }
cc_type_t *cc_type_llong(void)    { return type_llong_ptr; }
cc_type_t *cc_type_ullong(void)   { return type_ullong_ptr; }
cc_type_t *cc_type_float(void)    { return type_float_ptr; }
cc_type_t *cc_type_double(void)   { return type_double_ptr; }
cc_type_t *cc_type_bool(void)    { return type_bool_ptr; }

/*===========================================================================
 * Derived Type Constructors
 *===========================================================================*/

cc_type_t *cc_type_pointer(cc_type_t *base) {
    cc_type_t *t = cc_type_alloc();
    if (!t) return NULL;
    t->kind = TYPE_POINTER;
    t->size = 4;  /* 24-bit + padding on 65816 */
    t->base = base;
    return t;
}

cc_type_t *cc_type_array(cc_type_t *elem, int count) {
    cc_type_t *t = cc_type_alloc();
    if (!t) return NULL;
    t->kind = TYPE_ARRAY;
    t->base = elem;
    t->array_size = count;
    t->size = (elem && count > 0) ? elem->size * count : 0;
    return t;
}

cc_type_t *cc_type_function(cc_type_t *ret, cc_type_t **params, int param_count,
                            bool is_variadic) {
    cc_type_t *t = cc_type_alloc();
    if (!t) return NULL;
    t->kind = TYPE_FUNCTION;
    t->base = ret;  /* Return type */
    t->params = params;
    t->param_count = param_count;
    t->is_variadic = is_variadic;
    t->size = 0;
    return t;
}

cc_type_t *cc_type_struct(const char *tag) {
    cc_type_t *t = cc_type_alloc();
    if (!t) return NULL;
    t->kind = TYPE_STRUCT;
    t->record_decl = t;
    t->tag = tag ? strdup(tag) : NULL;
    t->size = 0;
    return t;
}

cc_type_t *cc_type_union(const char *tag) {
    cc_type_t *t = cc_type_alloc();
    if (!t) return NULL;
    t->kind = TYPE_UNION;
    t->record_decl = t;
    t->tag = tag ? strdup(tag) : NULL;
    t->size = 0;
    return t;
}

cc_type_t *cc_type_enum(const char *tag) {
    cc_type_t *t = cc_type_alloc();
    if (!t) return NULL;
    t->kind = TYPE_ENUM;
    t->tag = tag ? strdup(tag) : NULL;
    t->size = 2;  /* Enums are int-sized */
    t->is_signed = true;
    return t;
}

/*===========================================================================
 * Struct/Union Members
 *===========================================================================*/

cc_member_t *cc_type_add_member(cc_type_t *stype, const char *name, cc_type_t *mtype) {
    if (!stype || stype->member_count >= CC_MAX_MEMBERS) return NULL;

    cc_member_t *m = &stype->members[stype->member_count++];
    m->name = name ? strdup(name) : NULL;
    m->type = mtype;
    m->bit_offset = -1;
    m->bit_width = 0;
    stype->bf_bits = 0;         /* a member closes any run of bit-fields */
    stype->bf_break = false;

    if (stype->kind == TYPE_STRUCT) {
        /* Struct: sequential layout */
        m->offset = stype->size;
        stype->size += mtype->size;
    } else {
        /* Union: all at offset 0, size = max member size */
        m->offset = 0;
        if (mtype->size > stype->size) {
            stype->size = mtype->size;
        }
    }
    return m;
}

/* Alignment (GSnux R0 (5)).
 *
 * The GSnux ABI: struct and union members stay packed, as before (the 65816
 * has no alignment requirement, and RAM is the scarce resource), unless a
 * member or its type asks for alignment with _Alignas or
 * __attribute__((aligned(N))).  Such a member's offset is rounded up, the
 * record inherits the alignment, and its size is rounded up to it, as GCC
 * does.  Objects with static storage are aligned to their type's explicit
 * alignment or, failing that, to its natural alignment capped at 4 (see
 * cc_type_alignof), so a pointer-bearing struct is always 4-aligned and
 * Linux's tag-in-low-bits idioms (rbtree's parent colour) hold. */

static int round_up(int v, int a) {
    return (a > 1) ? ((v + a - 1) / a) * a : v;
}

/* GNU C gives void and function types a size of 1 (census miscompile 10:
 * sizeof(void) was 0, and 111 kernel lines depend on it).  GNU mode only:
 * sizeof of either is a constraint violation in ISO C, and the ISO/ORCA modes
 * keep the 0 they always gave, with a warning from the parser. */
int cc_type_sizeof(const cc_type_t *t) {
    if (!t) return 0;
    if (cc_gnu_extensions() && (t->kind == TYPE_VOID || t->kind == TYPE_FUNCTION))
        return 1;
    return t->size;
}

int cc_type_explicit_align(const cc_type_t *t) {
    if (!t) return 0;
    if (t->align > 0) return t->align;
    if (t->kind == TYPE_ARRAY) return cc_type_explicit_align(t->base);
    return 0;
}

int cc_type_alignof(const cc_type_t *t) {
    if (!t) return 1;
    int a = cc_type_explicit_align(t);
    if (t->is_packed) return a > 1 ? a : 1;   /* packed: no natural alignment */
    /* Natural alignment is GNU mode's ABI (Linux keeps tags in pointers' low
     * bits).  The ISO/ORCA modes keep the ABI cciigs always had -- every type
     * aligned to 1, objects packed -- unless alignment is asked for explicitly
     * (_Alignas, aligned(N)), which is honoured in every mode. */
    if (!cc_gnu_extensions()) return a > 1 ? a : 1;
    int nat = 1;
    switch (t->kind) {
        case TYPE_ARRAY:
            nat = cc_type_alignof(t->base);
            break;
        case TYPE_STRUCT:
        case TYPE_UNION:
            for (int i = 0; i < t->member_count; i++) {
                int m = cc_type_alignof(t->members[i].type);
                if (m > nat) nat = m;
            }
            break;
        default:
            nat = t->size >= 4 ? 4 : (t->size >= 2 ? 2 : 1);
            break;
    }
    return a > nat ? a : nat;
}

cc_member_t *cc_type_add_member_aligned(cc_type_t *stype, const char *name,
                                        cc_type_t *mtype, int align) {
    if (!stype) return NULL;
    int a = align;
    int ta = cc_type_explicit_align(mtype);
    if (ta > a) a = ta;
    if (a > 1 && stype->kind == TYPE_STRUCT)
        stype->size = round_up(stype->size, a);
    cc_member_t *m = cc_type_add_member(stype, name, mtype);
    if (m && a > stype->align) stype->align = a;
    return m;
}

void cc_type_finish_record(cc_type_t *stype) {
    if (stype && stype->align > 1)
        stype->size = round_up(stype->size, stype->align);
}

cc_member_t *cc_type_add_bit_member(cc_type_t *stype, const char *name,
                                     cc_type_t *mtype, int bit_width) {
    if (!stype || stype->member_count >= CC_MAX_MEMBERS) return NULL;

    /* A zero-width field is not a member (C 6.7.2.1p12): it only ends the
     * current run.  Kept as a member of width 0 it was indistinguishable from
     * an ordinary unnamed member, and a positional initializer gave it the
     * next field's value. */
    if (bit_width == 0) {
        stype->bf_bits = 0;          /* ORCA/C: the next field starts at size */
        stype->bf_break = true;      /* GNU: the next field starts a unit */
        return NULL;
    }

    cc_member_t *m = &stype->members[stype->member_count++];
    m->name = name ? strdup(name) : NULL;     /* NULL: an unnamed bit-field */
    m->type = mtype;
    m->bit_width = bit_width;

    /* CC-16: outside GNU mode the layout is ORCA/C's (C 2.2.0 Parser.pas,
     * FieldList), which is the ABI every ORCA-compiled object and header
     * shares.  Bit-fields are packed bit after bit from the byte where their
     * run starts, whatever their declared types, until one would take the run
     * past 32 bits; that one, or a width of 0, starts a new run at the next
     * byte, and so does any other member.  A run takes whole bytes, not
     * storage units, so `struct { int a:4; int b:4; }` is one byte.  In a
     * union each bit-field starts at bit 0.  The member's position is kept
     * as the byte holding its first bit plus a bit offset 0..7, so the bytes
     * an access touches -- bit_offset + bit_width bits -- never exceed 4. */
    if (!cc_gnu_extensions()) {
        if (stype->kind == TYPE_UNION) {
            m->offset = 0;
            m->bit_offset = 0;
            if ((bit_width + 7) / 8 > stype->size) stype->size = (bit_width + 7) / 8;
            return m;
        }
        if (stype->bf_bits == 0) stype->bf_disp = stype->size;
        if (stype->bf_bits + bit_width > 32) {
            stype->bf_disp += (stype->bf_bits + 7) / 8;
            stype->bf_bits = 0;
        }
        m->offset = stype->bf_disp + stype->bf_bits / 8;
        m->bit_offset = stype->bf_bits % 8;
        stype->bf_bits += bit_width;
        int end = stype->bf_disp + (stype->bf_bits + 7) / 8;
        if (end > stype->size) stype->size = end;
        return m;
    }

    /* Phase 11a — bit-field packing.  Per ISO C 6.7.2.1:
     *   - Bits pack into a storage unit whose size is mtype->size bytes
     *   - Adjacent same-base-type bit-fields share a unit until full
     *   - Width-0 forces the next field to a new unit
     *   - Non-bit-field member after a bit-field starts a new unit
     *     (handled in cc_type_add_member, not here)
     *
     * Strategy: look at the immediately-previous member.  If it's a
     * bit-field with the same base size and room remaining for our
     * bits, append to that unit (share `offset`, compute `bit_offset`).
     * Otherwise start a new unit at stype->size, advance stype->size
     * by the unit's base size. */
    int unit_size = mtype ? mtype->size : 2;
    if (unit_size <= 0) unit_size = 2;
    int unit_bits = unit_size * 8;

    /* Union: every bit-field overlays at offset 0; the union's size is the
     * MAX of member storage-unit sizes, not the sum.  Handle this before the
     * struct packing below — otherwise the start_new_unit block runs for
     * unions too and increments stype->size per member, after which the
     * old `unit_size > stype->size` max-test never fires. */
    if (stype->kind == TYPE_UNION) {
        m->offset = 0;
        m->bit_offset = 0;
        if (unit_size > stype->size) stype->size = unit_size;
        return m;
    }

    bool start_new_unit = true;
    bool after_break = stype->bf_break;
    stype->bf_break = false;
    if (stype->kind == TYPE_STRUCT && stype->member_count >= 2 && !after_break) {
        cc_member_t *prev = &stype->members[stype->member_count - 2];
        if (prev->bit_width > 0 && prev->type &&
            prev->type->size == unit_size) {
            int prev_end_bit = prev->bit_offset + prev->bit_width;
            if (prev_end_bit + bit_width <= unit_bits) {
                /* Fits in the same storage unit as prev */
                m->offset = prev->offset;
                m->bit_offset = prev_end_bit;
                start_new_unit = false;
            }
        }
    }
    if (start_new_unit) {
        m->offset = stype->size;
        m->bit_offset = 0;
        stype->size += unit_size;
    }

    return m;
}

cc_member_t *cc_type_find_member(cc_type_t *stype, const char *name) {
    if (!stype) return NULL;
    for (int i = 0; i < stype->member_count; i++) {
        if (stype->members[i].name && strcmp(stype->members[i].name, name) == 0) {
            return &stype->members[i];
        }
    }
    return NULL;
}

/* The type a member has in an expression.  A bit-field's value is promoted
 * (C 6.3.1.1p2): int when int holds every value, unsigned int for an unsigned
 * 16-bit field, and past 16 bits long or unsigned long by its signedness.
 * Codegen extracts it at exactly that width, so a `long b : 10` read returned
 * as a long without its high word unless the expression said int too. */
cc_type_t *cc_member_value_type(const cc_member_t *m) {
    if (!m) return cc_type_int();
    if (m->bit_width <= 0) return m->type;
    bool sign = m->type && m->type->is_signed && m->type->kind != TYPE_BOOL;
    if (m->bit_width < 16 || (m->bit_width == 16 && sign)) return cc_type_int();
    if (m->bit_width == 16) return cc_type_uint();
    return sign ? cc_type_long() : cc_type_ulong();
}

/*===========================================================================
 * Type Properties
 *===========================================================================*/

bool cc_type_is_integer(const cc_type_t *t) {
    return t && (t->kind == TYPE_CHAR || t->kind == TYPE_SHORT ||
                 t->kind == TYPE_INT || t->kind == TYPE_LONG ||
                 t->kind == TYPE_LLONG ||
                 t->kind == TYPE_ENUM || t->kind == TYPE_BOOL);
}

bool cc_type_is_floating(const cc_type_t *t) {
    return t && (t->kind == TYPE_FLOAT || t->kind == TYPE_DOUBLE);
}

bool cc_type_is_arithmetic(const cc_type_t *t) {
    return cc_type_is_integer(t) || cc_type_is_floating(t);
}

bool cc_type_is_scalar(const cc_type_t *t) {
    return cc_type_is_arithmetic(t) || (t && t->kind == TYPE_POINTER);
}

bool cc_type_is_void(const cc_type_t *t) {
    return t && t->kind == TYPE_VOID;
}

bool cc_type_is_pointer(const cc_type_t *t) {
    return t && t->kind == TYPE_POINTER;
}

bool cc_type_is_array(const cc_type_t *t) {
    return t && t->kind == TYPE_ARRAY;
}

bool cc_type_is_function(const cc_type_t *t) {
    return t && t->kind == TYPE_FUNCTION;
}

bool cc_type_is_struct_or_union(const cc_type_t *t) {
    return t && (t->kind == TYPE_STRUCT || t->kind == TYPE_UNION);
}

/*===========================================================================
 * Integer Promotion (C89 6.2.1.1)
 *===========================================================================*/

/* Ledger CC-70: an argument's stack slot.  A floating argument is pushed as
 * a ten-byte SANE extended (CC-57); anything else takes its size, rounded up
 * to a word (a char is pushed as a word). */
int cc_va_slot_size(const cc_type_t *t) {
    if (!t) return 2;
    if (t->kind == TYPE_FLOAT || t->kind == TYPE_DOUBLE) return 10;
    int sz = t->kind == TYPE_ARRAY ? 4 : t->size;
    if (sz < 2) sz = 2;
    return (sz + 1) & ~1;
}

cc_type_t *cc_type_promote(cc_type_t *t) {
    if (!t) return cc_type_int();
    /* _Bool, char, short, enum → int (or unsigned int if needed) */
    if (t->kind == TYPE_BOOL) return cc_type_int();
    if (t->kind == TYPE_ENUM && t->size > cc_type_int()->size)
        return cc_type_long();          /* a wide enum promotes to long */
    if (t->kind == TYPE_CHAR || t->kind == TYPE_SHORT || t->kind == TYPE_ENUM) {
        if (!t->is_signed && t->size >= cc_type_int()->size) {
            return cc_type_uint();
        }
        return cc_type_int();
    }
    /* long long stays long long */
    return t;
}

/*===========================================================================
 * Usual Arithmetic Conversions (C89 6.2.1.5)
 *===========================================================================*/

cc_type_t *cc_type_common(cc_type_t *a, cc_type_t *b) {
    if (!a || !b) return cc_type_int();

    /* Pointer arithmetic: pointer + int = pointer, int + pointer = pointer */
    if (a->kind == TYPE_POINTER || a->kind == TYPE_ARRAY) return a;
    if (b->kind == TYPE_POINTER || b->kind == TYPE_ARRAY) return b;

    /* If either is double, result is double */
    if (a->kind == TYPE_DOUBLE || b->kind == TYPE_DOUBLE) return cc_type_double();
    /* If either is float, result is float */
    if (a->kind == TYPE_FLOAT || b->kind == TYPE_FLOAT) return cc_type_float();

    /* Integer promotions first */
    a = cc_type_promote(a);
    b = cc_type_promote(b);

    /* If same type, done */
    if (a->kind == b->kind && a->is_signed == b->is_signed) return a;

    /* If either is unsigned long long, result is unsigned long long */
    if ((a->kind == TYPE_LLONG && !a->is_signed) ||
        (b->kind == TYPE_LLONG && !b->is_signed)) return cc_type_ullong();

    /* If either is long long, result is long long */
    if (a->kind == TYPE_LLONG || b->kind == TYPE_LLONG) return cc_type_llong();

    /* If either is unsigned long, result is unsigned long */
    if ((a->kind == TYPE_LONG && !a->is_signed) ||
        (b->kind == TYPE_LONG && !b->is_signed)) return cc_type_ulong();

    /* If either is long, result is long (or unsigned long if needed) */
    if (a->kind == TYPE_LONG || b->kind == TYPE_LONG) {
        return cc_type_long();
    }

    /* If either is unsigned int, result is unsigned int */
    if (!a->is_signed || !b->is_signed) return cc_type_uint();

    return cc_type_int();
}

/*===========================================================================
 * Type Comparison
 *===========================================================================*/

bool cc_type_equal(const cc_type_t *a, const cc_type_t *b) {
    if (a == b) return true;
    if (!a || !b) return false;
    if (a->kind != b->kind) return false;

    switch (a->kind) {
        case TYPE_VOID:
        case TYPE_CHAR:
        case TYPE_SHORT:
        case TYPE_INT:
        case TYPE_LONG:
        case TYPE_LLONG:
        case TYPE_BOOL:
        case TYPE_FLOAT:
        case TYPE_DOUBLE:
            return a->is_signed == b->is_signed;

        case TYPE_POINTER:
            return cc_type_equal(a->base, b->base);

        case TYPE_ARRAY:
            return a->array_size == b->array_size &&
                   cc_type_equal(a->base, b->base);

        case TYPE_STRUCT:
        case TYPE_UNION:
        case TYPE_ENUM:
            return a == b;  /* Same type node = same type */

        case TYPE_FUNCTION:
            if (!cc_type_equal(a->base, b->base)) return false;
            if (a->param_count != b->param_count) return false;
            for (int i = 0; i < a->param_count; i++) {
                if (!cc_type_equal(a->params[i], b->params[i])) return false;
            }
            return a->is_variadic == b->is_variadic;

        default:
            return false;
    }
}

/*===========================================================================
 * Type to String (for diagnostics)
 *===========================================================================*/

/* Clamped formatted append into buf[*pos..size).
 *
 * snprintf returns the number of chars it *would have* written, which can
 * exceed the remaining space.  Accumulating that raw return into *pos lets
 * *pos run past `size`, after which `size - *pos` is negative and, passed to
 * the next snprintf as a size_t, becomes an enormous length — an out-of-bounds
 * write.  This helper clamps *pos to the buffer so that can never happen. */
static void ts_append(char *buf, int size, int *pos, const char *fmt, ...) {
    if (!buf || size <= 0 || *pos < 0 || *pos >= size - 1) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf + *pos, (size_t)(size - *pos), fmt, ap);
    va_end(ap);
    if (n < 0) return;                  /* encoding error: leave *pos put */
    *pos += n;
    if (*pos >= size) *pos = size - 1;  /* vsnprintf already truncated output */
}

static void type_to_str_inner(const cc_type_t *t, char *buf, int size, int *pos) {
    if (!t || *pos >= size - 1) return;

    switch (t->kind) {
        case TYPE_VOID:
            ts_append(buf, size, pos, "void");
            break;
        case TYPE_CHAR:
            ts_append(buf, size, pos, "%schar",
                      t->is_signed ? "" : "unsigned ");
            break;
        case TYPE_SHORT:
            ts_append(buf, size, pos, "%sshort",
                      t->is_signed ? "" : "unsigned ");
            break;
        case TYPE_INT:
            ts_append(buf, size, pos, "%sint",
                      t->is_signed ? "" : "unsigned ");
            break;
        case TYPE_LONG:
            ts_append(buf, size, pos, "%slong",
                      t->is_signed ? "" : "unsigned ");
            break;
        case TYPE_LLONG:
            ts_append(buf, size, pos, "%slong long",
                      t->is_signed ? "" : "unsigned ");
            break;
        case TYPE_FLOAT:
            ts_append(buf, size, pos, "float");
            break;
        case TYPE_DOUBLE:
            ts_append(buf, size, pos, "double");
            break;
        case TYPE_POINTER:
            type_to_str_inner(t->base, buf, size, pos);
            ts_append(buf, size, pos, " *");
            break;
        case TYPE_ARRAY:
            type_to_str_inner(t->base, buf, size, pos);
            ts_append(buf, size, pos, "[%d]", t->array_size);
            break;
        case TYPE_STRUCT:
            ts_append(buf, size, pos, "struct %s",
                      t->tag ? t->tag : "(anon)");
            break;
        case TYPE_UNION:
            ts_append(buf, size, pos, "union %s",
                      t->tag ? t->tag : "(anon)");
            break;
        case TYPE_ENUM:
            ts_append(buf, size, pos, "enum %s",
                      t->tag ? t->tag : "(anon)");
            break;
        case TYPE_BOOL:
            ts_append(buf, size, pos, "_Bool");
            break;
        case TYPE_FUNCTION:
            type_to_str_inner(t->base, buf, size, pos);
            ts_append(buf, size, pos, "(");
            for (int i = 0; i < t->param_count; i++) {
                if (i > 0) ts_append(buf, size, pos, ", ");
                type_to_str_inner(t->params[i], buf, size, pos);
            }
            if (t->is_variadic) {
                ts_append(buf, size, pos, ", ...");
            }
            ts_append(buf, size, pos, ")");
            break;
    }
}

const char *cc_type_to_str(const cc_type_t *t) {
    static char buf[256];
    int pos = 0;
    buf[0] = '\0';
    type_to_str_inner(t, buf, sizeof(buf), &pos);
    return buf;
}
