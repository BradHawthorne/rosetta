/**
 * @file sema.c
 * @brief pciigs Semantic Analysis and P-code Emission
 *
 * Walks the Pascal AST and emits p-code IR via the libcg builder API.
 * Handles: variable layout, expression evaluation, control flow
 * (if/while/repeat/for/case), procedure/function calls, record field
 * access, pointer operations, and string handling.
 */

#include "pc_internal.h"
#include "libcg.h"
#include "libcg_ir.h"
#include "libcg_codegen.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* --interface-unit: see pc_sema_set_interface_unit in pc_internal.h. */
static bool g_interface_unit = false;
void pc_sema_set_interface_unit(bool on) { g_interface_unit = on; }

/*===========================================================================
 * Semantic Context
 *===========================================================================*/

#define MAX_PASCAL_LABELS 64

typedef struct {
    const char *name;
    int label_id;
} pascal_label_t;

typedef struct {
    cg_builder_t *builder;
    const char *filename;
    int error_count;
    int local_offset;       /* Stack frame offset for locals */
    int param_offset;       /* Stack frame offset for params */
    const char *current_func;  /* Current function name (for result var) */
    pc_type_t *current_func_type; /* Return type */
    int current_func_local_size; /* DP frame size of current func — used to
                                   convert sym->offset (absolute DP offset)
                                   to libcg's PC_LOP relative param-area
                                   offset.  Set on enter, restored on exit. */
    pascal_label_t labels[MAX_PASCAL_LABELS];
    int label_count;
    pc_ast_t *with_record;  /* Innermost WITH record (= top of stack).  Kept
                               for backward compat with code that assumes a
                               single WITH; new code should call
                               resolve_with_base() to find the record holding
                               a specific field — see P2 fix. */
    /* Phase 7 — P2: WITH-multi stack.  ISO 7185 / APW allow
     * `with rec1, rec2, rec3 do …`; each field must resolve to the
     * RECORD that contains it (using the innermost-out rule for
     * shadowing).  Pre-fix only with_record (= rec1) was tracked, so
     * fields on rec2/rec3 were base'd off rec1's address.  Now both
     * the convenience pointer above and this explicit stack are
     * maintained — resolve_with_base() walks the stack innermost-out. */
    #define PC_WITH_STACK_MAX 8
    pc_ast_t *with_stack[PC_WITH_STACK_MAX];
    int with_stack_depth;
    /* Ledger PC-11.  ISO 7185 requires the record designator to be evaluated
     * ONCE, at `with` entry.  Field accesses used to call
     * emit_lvalue_addr(resolve_with_base(...)) on every use, so
     * `i := 1; with arr[i] do begin a := 100; i := 3; b := a end` touched
     * arr[3] for both the read of `a` and the write of `b` -- and a
     * side-effecting designator (`f()^`, `p^.next`) was re-executed each time.
     * Each designator's ADDRESS is now hoisted into a hidden 4-byte frame
     * local at entry; with_slot[i] is that local's offset, or -1 if the
     * reserved region was exhausted (in which case the old re-emit still
     * runs, so codegen stays correct). */
    int with_slot[PC_WITH_STACK_MAX];
    int with_temp_base;
    int with_temp_used;
    int with_temp_size;
    int set_temp_base;      /* DP offset where set temps start */
    int set_temp_used;      /* Bytes of set temp currently in use */
    int for_temp_base;      /* DP offset where FOR-limit temps start */
    int for_temp_used;      /* Bytes of FOR-limit temp currently in use */
    int for_temp_size;      /* Bytes reserved for FOR-limit temps this frame */
    int rr_temp_base;       /* DP offset of the record-result temps (PC-10) */
    int rr_temp_used;       /* Bytes of record-result temp in use */
    int rr_temp_size;       /* Bytes reserved for record-result temps */
    int rr_temp_slot;
    int retbuf_size;   /* ledger PC-10a: bytes of ~PCRETBUF this program needs */
    int toolrec_size;  /* ledger PC-tool-rec: bytes of ~PCTOOLREC the emitted calls used */       /* Size of one slot: 4-byte ptr + record bytes */
    int nesting_level;      /* Current procedure nesting depth (0=program level) */
    bool in_unit;           /* PC-private: emitting a UNIT */
    int static_link_offset; /* DP offset of static link param (-1 if none) */
    pc_symbol_t *proc_at_level[8]; /* Proc symbol at each nesting level for SL chaining */
    const char *output_path;    /* Output .s path (for deriving .sym path) */
    const char *const *sym_search_paths; /* Directories for .sym search (array) */
    int sym_search_count;                /* Count of sym_search_paths entries */
} sema_ctx_t;
static const char *routine_name(const pc_symbol_t *s, const char *fallback);   /* PC-nested-names */

/* Allocate a 32-byte set temporary in the current function frame.
 * Reserved space: PC_SET_TEMPS * PC_SET_BYTES per function. */
#define PC_SET_TEMPS 4
static int alloc_set_temp(sema_ctx_t *ctx) {
    if (ctx->set_temp_used >= PC_SET_TEMPS * PC_SET_BYTES) {
        /* Ledger PC-16: this printed "error:" and then handed back
         * `set_temp_base`, ALIASING the first temporary -- so a set expression
         * more than four deep compiled with wrong code and exit 0.  The message
         * has to reach the exit code, which means the error counter. */
        fprintf(stderr, "error: set expression too complex (exceeds %d temporaries)\n",
                PC_SET_TEMPS);
        ctx->error_count++;
        return ctx->set_temp_base; /* reuse first temp as fallback */
    }
    int off = ctx->set_temp_base + ctx->set_temp_used;
    ctx->set_temp_used += PC_SET_BYTES;
    return off;
}

/* Bytes reserved per FOR loop for its hidden limit temporary (covers a
 * LONGINT limit; a word limit uses only the low 2 bytes). */
#define PC_FOR_TEMP_SIZE 4

/* Count the FOR-statement nodes reachable in a statement subtree.  Each
 * FOR needs one hidden local to hold its limit, evaluated exactly once
 * before the loop per ISO 7185.  The total count is a safe upper bound on
 * how many are simultaneously live (which is really the max FOR-nesting
 * depth), so reserving that many slots and reusing them via a free-on-exit
 * bump allocator can never overflow the reserved region.  Descends only
 * into statement bodies — never into nested procedure/function
 * declarations, which own separate frames. */
/* Ledger PC-11: how many WITH designators are live at once, worst case.  A
 * WITH contributes one slot per designator (left plus children) and nests. */
static int count_with_designators(const pc_ast_t *s) {
    if (!s) return 0;
    int n = 0;
    switch (s->kind) {
        case PC_AST_WITH:
            n = (s->left ? 1 : 0) + s->child_count +
                count_with_designators(s->body);
            break;
        case PC_AST_IF:
            n = count_with_designators(s->body) +
                count_with_designators(s->else_part);
            break;
        case PC_AST_FOR:
        case PC_AST_WHILE:
        case PC_AST_REPEAT:
        case PC_AST_LABEL_DECL:
            n = count_with_designators(s->body);
            break;
        case PC_AST_COMPOUND:
            for (int i = 0; i < s->child_count; i++)
                n += count_with_designators(s->children[i]);
            break;
        case PC_AST_CASE:
            for (int i = 0; i < s->child_count; i++)
                n += count_with_designators(s->children[i]);
            n += count_with_designators(s->body);
            break;
        default:
            break;
    }
    return n;
}


static int count_for_stmts(const pc_ast_t *s) {
    if (!s) return 0;
    int n = 0;
    switch (s->kind) {
        case PC_AST_FOR:
            n = 1 + count_for_stmts(s->body);
            break;
        case PC_AST_IF:
            n = count_for_stmts(s->body) + count_for_stmts(s->else_part);
            break;
        case PC_AST_WHILE:
        case PC_AST_REPEAT:
        case PC_AST_WITH:
        case PC_AST_LABEL_DECL:
            n = count_for_stmts(s->body);
            break;
        case PC_AST_COMPOUND:
            for (int i = 0; i < s->child_count; i++)
                n += count_for_stmts(s->children[i]);
            break;
        case PC_AST_CASE:
            for (int i = 0; i < s->child_count; i++) {
                const pc_ast_t *arm = s->children[i];
                if (arm) n += count_for_stmts(arm->body);
            }
            if (s->else_part)
                n += count_for_stmts(s->else_part->body);
            break;
        default:
            break;
    }
    return n;
}

/* Ledger PC-10a: the compiler emits its own result buffer, sized to the
 * largest record the program actually returns.  `PC_RETBUF_SIZE` was a
 * hand-maintained copy of the `DS` in rt.s with nothing checking the two
 * agreed, and it capped a record return at 256 bytes.  rt.s still defines
 * `~RETBUF`; pciigs no longer references it, and the linker pulls it in
 * only on reference. */
#define PC_RETBUF_NAME "~PCRETBUF"
/* Ledger PC-tool-rec: TOOL calls with a record result copy it here.  Its own
 * buffer, sized after emission by the calls emitted: such a call's declaration
 * usually comes from a unit's .sym (GSCalc's LongDivide from IntMath), which
 * is not resolved when pc_max_record_return walks the tree, so a size taken
 * from that walk left the buffer undeclared ('~PCRETBUF' undefined at link). */
#define PC_TOOLREC_NAME "~PCTOOLREC"

/* Record return / parameter convention selector.  Records up to 4 bytes
 * use the in-register convention (A for 2-byte, A:X for 4-byte).  Larger
 * records ride the same address-of-buffer convention as STRING/SET:
 * the result variable's slot at DP+CG_DP_RESERVED holds the actual record
 * buffer, the callee returns A:X = address-of-buffer, and the caller
 * BLKMOVs from that address to the destination immediately after JSL
 * (before any push disturbs the popped frame). */
static bool is_record_byref(pc_type_t *t) {
    return t && t->kind == PC_TYPE_RECORD && t->size > 4;
}

/* Compound types that travel by address: STRING, SET, and RECORD > 4 bytes.
 * IDENT/FIELD/INDEX/DEREF reads of these emit `push address`, never
 * `load value`; assignments of these types BLKMOV the buffer. */
static bool is_addr_compound(pc_type_t *t) {
    if (!t) return false;
    if (t->kind == PC_TYPE_STRING) return true;
    if (t->kind == PC_TYPE_SET)    return true;
    if (is_record_byref(t))        return true;
    /* Ledger PC-03. ARRAY was missing, and `pascal_to_cg_type(ARRAY)` fell
     * through to the WORD default -- so an array value parameter was passed as
     * a truncated word: the call site emitted `LDA g / PHA` (the first element),
     * the callee reserved 2 bytes for it, and a function summing
     * `array[1..4] of integer` returned $4001 instead of 10.
     *
     * An array is handled exactly like the other compounds: the caller pushes
     * its ADDRESS, and the callee's prologue copies it into a local so a value
     * parameter stays a copy. `packed array of char` -- Pascal's other string
     * form -- and `file`/`text` value parameters ride on the same path.
     *
     * The 4-byte cutoff mirrors is_record_byref(): a 1..4-byte array still fits
     * a register return and is cheaper passed by value. */
    if (t->kind == PC_TYPE_ARRAY && t->size > 4) return true;
    return false;
}

/* Base identifier symbol of an lvalue (peeling .field/[index]/^ access). */
static pc_symbol_t *lvalue_base_sym(pc_ast_t *n) {
    while (n) {
        if (n->kind == PC_AST_IDENT) return n->sym;
        if (n->kind == PC_AST_FIELD || n->kind == PC_AST_INDEX ||
            n->kind == PC_AST_DEREF)
            n = n->left;
        else return NULL;
    }
    return NULL;
}

/* True if the subtree MUTATES sym, or might.  Used to decide whether a compound
 * value parameter must get a local copy: a read-only compound value param keeps
 * the cheap by-pointer aliasing (a full local copy is up to 256 bytes per string
 * param, which would bloat frames and overflow the stack on nested calls).
 *
 * Ledger PC-09.  This used to look for a `PC_AST_ASSIGN` rooted at the symbol
 * and nothing else, so every OTHER mutation route left the caller's buffer
 * aliased: `procedure clobber(v : string[20]); begin delete(v,1,3) end;` called
 * as `clobber(s)` with `s = 'abcdef'` left the CALLER's `s` as `'def'`.  The
 * same held for `insert`, `fillchar`, `moveleft`, `moveright`, `readln(v)`, and
 * for passing `v` onward as another routine's `var` argument.
 *
 * Appearing as a direct argument of ANY call now counts.  That is deliberately
 * conservative -- `writeln(v)` forces a copy it does not need -- because the
 * alternative is enumerating every mutating built-in and resolving every
 * callee's parameter modes at this point, and getting that list wrong restores
 * a silent aliasing bug.  It is still far narrower than copying every compound
 * value parameter unconditionally, which is what the frame-size comment above
 * rules out. */
static bool body_assigns_sym(pc_ast_t *n, pc_symbol_t *sym) {
    if (!n) return false;
    if (n->kind == PC_AST_ASSIGN && lvalue_base_sym(n->left) == sym)
        return true;
    if (n->kind == PC_AST_CALL || n->kind == PC_AST_PROC_CALL) {
        for (int i = 0; i < n->child_count; i++) {
            pc_ast_t *a = n->children[i];
            if (a && lvalue_base_sym(a) == sym) return true;
        }
    }
    if (body_assigns_sym(n->left, sym)  || body_assigns_sym(n->right, sym) ||
        body_assigns_sym(n->cond, sym)  || body_assigns_sym(n->body, sym)  ||
        body_assigns_sym(n->else_part, sym) ||
        body_assigns_sym(n->init, sym)  || body_assigns_sym(n->limit, sym) ||
        body_assigns_sym(n->next, sym))
        return true;
    for (int i = 0; i < n->child_count; i++)
        if (body_assigns_sym(n->children[i], sym))
            return true;
    return false;
}

static cg_type_t pascal_to_cg_type(pc_type_t *t) {
    if (!t) return CG_TYPE_WORD;
    switch (t->kind) {
        case PC_TYPE_BOOLEAN:   return CG_TYPE_WORD;
        case PC_TYPE_CHAR:      return CG_TYPE_UBYTE;
        case PC_TYPE_INTEGER:   return CG_TYPE_WORD;
        case PC_TYPE_LONGINT:   return CG_TYPE_LONG;
        case PC_TYPE_REAL:      return CG_TYPE_EXTENDED;
        /* Ledger PC-23: a double VALUE is extended, as every floating value
         * is.  Eight bytes is its storage format only (pascal_storage_cg_type
         * below); ORCA/Pascal passes any floating value parameter as an
         * extended (call.pas ParmSize = extSize), and so does this. */
        case PC_TYPE_DOUBLE:    return CG_TYPE_EXTENDED;
        case PC_TYPE_EXTENDED:  return CG_TYPE_EXTENDED;
        case PC_TYPE_COMP:      return CG_TYPE_COMP;
        case PC_TYPE_STRING:    return CG_TYPE_LONG; /* pointer */
        case PC_TYPE_FILE:      return CG_TYPE_LONG; /* 4-byte FCB pointer */
        case PC_TYPE_TEXT:      return CG_TYPE_LONG; /* 4-byte FCB pointer */
        case PC_TYPE_POINTER:   return CG_TYPE_LONG; /* 24-bit ptr */
        case PC_TYPE_SUBRANGE:  return CG_TYPE_WORD;
        case PC_TYPE_ENUM:      return CG_TYPE_WORD;
        case PC_TYPE_SET:       return CG_TYPE_LONG; /* 32-byte set passed by address */
        /* PC_TYPE_PROCEDURE is intentionally not mapped here.  An
         * IDENT-of-FUNCTION used as a bare expression (zero-arg call,
         * e.g. `x := getValue`) carries the function's PROCEDURE type
         * — but the value left on the stack after the call is the
         * function's *return* type.  Mapping PROCEDURE → LONG makes
         * the assignment's src/dst CG-type comparison spurious — it
         * thinks src is LONG (4 bytes) when the call only pushed 2.
         * Procedural-param argument size and indirect-call setup are
         * handled explicitly at the call site rather than via this
         * helper, so leaving PROCEDURE on the WORD default path here
         * is safe.  See is_proc_param branch in PC_AST_CALL. */
        case PC_TYPE_ARRAY:
            /* Ledger PC-03: this fell through to the WORD default, so every
             * array-typed value was described to libcg as two bytes. Arrays
             * larger than a register are addresses, exactly like sets and big
             * records; see is_addr_compound(). */
            if (t->size > 4) return CG_TYPE_LONG;
            if (t->size == 4) return CG_TYPE_LONG;
            return CG_TYPE_WORD;
        case PC_TYPE_RECORD:
            /* Small records: in-register return (A or A:X).
             * Records > 4 bytes: pointer-to-buffer in A:X (LONG).
             * The 6+ byte case needs sema to also emit BLKMOV at the
             * receiving site and addr_local at the function-end push;
             * see is_record_byref() callers. */
            if (t->size == 4) return CG_TYPE_LONG;
            if (t->size > 4)  return CG_TYPE_LONG;
            return CG_TYPE_WORD;
        default:                return CG_TYPE_WORD;
    }
}

static int type_size(pc_type_t *t) {
    if (!t) return 2;
    return t->size > 0 ? t->size : 2;
}

/* Ledger PC-10.  How much caller-frame space a routine needs in order to
 * stabilise record-valued function results.
 *
 * A record-returning function copies its result into the single global
 * `~RETBUF` and returns that address, so two results that are live AT THE SAME
 * TIME alias each other: `sum2(mk(1), mk(2))` passes two pointers to one buffer
 * and reads mk(2)'s value twice.  Measured against the Pascal value lane, a
 * single result does NOT alias -- the caller consumes it before the next call
 * runs -- and neither does recursion, because each frame copies its result out
 * on the way back.  Only the simultaneous-argument case is wrong, which is
 * narrower than this ledger row assumed and is what makes a fix affordable
 * without changing the calling convention.
 *
 * The space needed is therefore not "one temp per call in the function" -- on a
 * DIRECT-PAGE frame that could not be afforded -- but the largest number of
 * record results live at once, i.e. the largest count of record-returning calls
 * in any ONE argument list.  In practice 0, 1 or 2. */
static int pc_rr_walk(const pc_ast_t *n, int *max_size) {
    int deepest = 0;

    for (; n; n = n->next) {          /* statement lists are a linked list */
        int here = 0;
        if (n->kind == PC_AST_CALL) {
            for (int i = 0; i < n->child_count; i++) {
                const pc_ast_t *a = n->children[i];
                if (a && a->kind == PC_AST_CALL && is_record_byref(a->type)) {
                    here++;
                    int sz = type_size(a->type);
                    if (sz > *max_size) *max_size = sz;
                }
            }
        }
        if (here > deepest) deepest = here;

        const pc_ast_t *links[9] = {
            n->left, n->right, n->cond, n->body, n->else_part,
            n->fmt_width, n->fmt_prec, n->init, n->limit
        };
        for (int i = 0; i < 9; i++) {
            int sub = pc_rr_walk(links[i], max_size);
            if (sub > deepest) deepest = sub;
        }
        for (int i = 0; i < n->child_count; i++) {
            int sub = pc_rr_walk(n->children[i], max_size);
            if (sub > deepest) deepest = sub;
        }
    }
    return deepest;
}

/* Ledger PC-23.  The type a variable of `t` occupies in MEMORY, as distinct
 * from the type its value has on the stack (pascal_to_cg_type).  They differ
 * for `double`, stored in eight bytes, and `real`, stored in four (PC-25);
 * both are computed as an extended: a load widens (~D2X/~S2X) and a store
 * narrows (~X2D/~X2S), as cciigs does for C's double and float.
 * A value parameter is the exception -- it arrives as an extended and stays
 * one, so its slot is the compute type. */
static cg_type_t pascal_storage_cg_type(pc_type_t *t) {
    if (t && t->kind == PC_TYPE_DOUBLE) return CG_TYPE_DOUBLE;
    /* PC-25: ORCA/Pascal's real is a four-byte single (realsize = 4). */
    if (t && t->kind == PC_TYPE_REAL) return CG_TYPE_REAL;
    /* PC-packed: a byte-range subrange in a packed record or array (types.c pc_type_packed)
     * is stored in one byte, signed if its range is; its value is a word, as any subrange's. */
    if (t && t->kind == PC_TYPE_SUBRANGE && t->size == 1)
        return t->low_bound < 0 ? CG_TYPE_BYTE : CG_TYPE_UBYTE;
    return pascal_to_cg_type(t);
}

/* Widen a value just loaded at its storage type to its compute type. */
static void emit_storage_widen(sema_ctx_t *ctx, pc_type_t *t) {
    cg_type_t st = pascal_storage_cg_type(t), ct = pascal_to_cg_type(t);
    if (st != ct) cg_emit_convert(ctx->builder, st, ct);
}

/* Narrow a value at its compute type to the storage type about to take it. */
static void emit_storage_narrow(sema_ctx_t *ctx, pc_type_t *t) {
    cg_type_t st = pascal_storage_cg_type(t), ct = pascal_to_cg_type(t);
    if (st != ct) cg_emit_convert(ctx->builder, ct, st);
}

/* Return the number of stack bytes a value of this CG type occupies.
 * On 65816 in 16-bit mode, all pushes are word-aligned. */
static int cg_type_push_size(cg_type_t ct) {
    switch (ct) {
        case CG_TYPE_LONG:
        case CG_TYPE_ULONG:
        case CG_TYPE_POINTER:
            return 4;
        case CG_TYPE_LLONG:
        case CG_TYPE_ULLONG:
        case CG_TYPE_DOUBLE:
        case CG_TYPE_COMP:
            return 8;
        case CG_TYPE_EXTENDED:
            return 10;
        default:
            return 2;
    }
}

/* Select correct binary opcode based on type width */
static pcode_t pascal_binop_pcode(pc_token_type_t op, cg_type_t ct) {
    bool is_float = cg_type_is_float(ct);
    bool is_long = cg_type_is_long_sized(ct);
    switch (op) {
        case PC_TOK_PLUS:  return is_float ? PC_ADR : is_long ? PC_ADL : PC_ADI;
        case PC_TOK_MINUS: return is_float ? PC_SBR : is_long ? PC_SBL : PC_SBI;
        case PC_TOK_STAR:  return is_float ? PC_MPR : is_long ? PC_MPL : PC_MPI;
        case PC_TOK_DIV:   return is_float ? PC_DVR : is_long ? PC_DVL : PC_DVI;
        case PC_TOK_MOD:   return is_long ? PC_MDL : PC_MOD;
        case PC_TOK_SHL:   return is_long ? PC_SLL : PC_SHL;
        case PC_TOK_SHR:   return is_long ? PC_SLR : PC_SHR;
        default:           return PC_ADI;
    }
}

static void sema_error(sema_ctx_t *ctx, pc_token_t *tok, const char *msg) {
    fprintf(stderr, "%s:%d: error: %s\n",
            tok ? tok->file : ctx->filename,
            tok ? tok->line : 0, msg);
    ctx->error_count++;
}

static bool name_eq_ci(const char *a, const char *b) {
    return strcasecmp(a, b) == 0;
}

/* Phase 7 — P2: WITH-multi field-base resolver.  Walk the stack
 * innermost-out (top → bottom) looking for the first record whose
 * type contains the named field.  Returns NULL if no record matches
 * (caller should fall back to ctx->with_record, which is also the
 * top of stack and handles the single-WITH case correctly).  Uses
 * pc_type_find_field for case-insensitive lookup matching Pascal
 * convention. */
static pc_ast_t *resolve_with_base(sema_ctx_t *ctx, const char *field_name) {
    if (!field_name) return ctx->with_record;
    for (int i = ctx->with_stack_depth - 1; i >= 0; i--) {
        pc_ast_t *rec = ctx->with_stack[i];
        if (rec && rec->type &&
            pc_type_find_field(rec->type, field_name)) {
            return rec;
        }
    }
    return ctx->with_record;
}

static void emit_lvalue_addr(sema_ctx_t *ctx, pc_ast_t *node);

/* Ledger PC-11: the with_stack index resolve_with_base() would pick, so the
 * caller can use the hoisted address instead of re-emitting the designator. */
static int resolve_with_index(sema_ctx_t *ctx, const char *field_name) {
    if (!ctx || !field_name) return -1;
    for (int i = ctx->with_stack_depth - 1; i >= 0; i--) {
        pc_ast_t *rec = ctx->with_stack[i];
        if (rec && rec->type && pc_type_find_field(rec->type, field_name))
            return i;
    }
    return ctx->with_stack_depth - 1;
}

/* Push the base ADDRESS of the record holding `field_name`.  Uses the address
 * hoisted at `with` entry when there is one; falls back to re-emitting the
 * designator only when the reserved region was exhausted. */
static void emit_with_base_addr(sema_ctx_t *ctx, const char *field_name) {
    int idx = resolve_with_index(ctx, field_name);
    if (idx >= 0 && idx < PC_WITH_STACK_MAX && ctx->with_slot[idx] >= 0) {
        cg_emit_load_local(ctx->builder, ctx->with_slot[idx], CG_TYPE_LONG);
        return;
    }
    emit_lvalue_addr(ctx, resolve_with_base(ctx, field_name));
}

/* Look up a Pascal label by name, creating a codegen label if not yet seen */
static int get_or_create_label(sema_ctx_t *ctx, const char *name) {
    if (!name) return cg_new_label(ctx->builder);
    for (int i = 0; i < ctx->label_count; i++) {
        if (name_eq_ci(ctx->labels[i].name, name))
            return ctx->labels[i].label_id;
    }
    int id = cg_new_label(ctx->builder);
    if (ctx->label_count < MAX_PASCAL_LABELS) {
        ctx->labels[ctx->label_count].name = name;
        ctx->labels[ctx->label_count].label_id = id;
        ctx->label_count++;
    }
    return id;
}

/*===========================================================================
 * Expression Emission
 *===========================================================================*/

static void emit_expr(sema_ctx_t *ctx, pc_ast_t *expr);
static void emit_stmt(sema_ctx_t *ctx, pc_ast_t *stmt);
/* Ledger PC-06. There are two places a Pascal routine returns from: falling off
 * the end of its body, and `exit`. They emitted different code -- the
 * fall-through path loaded the result slot, `exit` emitted
 * cg_emit_return(CG_TYPE_VOID) and returned whatever happened to be in A.
 * Frame teardown was correct, so this was a wrong VALUE, not a crash: a
 * function setting `find := i*10 + j` and then calling `exit` returned $01E5
 * instead of 23.
 *
 * The epilogue now lives in one function that both call. Two copies of a
 * calling convention is how they came to disagree in the first place. */
/* Ledger PC-07. A one-character quoted literal is a CHAR token (scanner.c:834),
 * and the string paths emitted the expression and block-moved unconditionally --
 * so the "source address" handed to ~BLKMOV was a 2-byte immediate. ~BLKMOV
 * consumes 10 bytes of arguments where only 8 had been pushed, so it read the
 * destination high word as the source high word and returned with the stack two
 * bytes off. Measured: `var s : string[20]; s := 'A';` emitted
 * `PEA $0000 / PEA s / LDA #$0041 / PHA / PEA $0015 / JSL ~BLKMOV`, and
 * `length(s)` was 0.
 *
 * Promote instead. A literal becomes a real one-character string constant, at no
 * runtime cost. A char-valued EXPRESSION is materialised into ~CHRBUF as
 * `length=1, <char>` and its address pushed -- the shape the rest of the string
 * machinery already expects.
 *
 * Returns true when it emitted a string address; false means "not a char, emit
 * it the normal way". */
static bool emit_char_as_string(sema_ctx_t *ctx, pc_ast_t *src) {
    if (!src) return false;
    if (src->kind == PC_AST_CHAR_LIT) {
        char one[2];
        one[0] = (char)src->val.char_val;
        one[1] = 0;
        int sid = cg_decl_string(ctx->builder, one, 1);
        cg_emit_load_string(ctx->builder, sid);
        return true;
    }
    if (src->type && src->type->kind == PC_TYPE_CHAR) {
        /* ~CHRBUF[0] := 1 */
        cg_emit_addr_global(ctx->builder, "~CHRBUF");
        cg_emit_ldc_word(ctx->builder, 1);
        cg_emit_store_indirect(ctx->builder, CG_TYPE_UBYTE);
        /* ~CHRBUF[1] := <char> */
        cg_emit_addr_global(ctx->builder, "~CHRBUF");
        cg_emit_ldc_word(ctx->builder, 1);
        cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_WORD);
        emit_expr(ctx, src);
        cg_emit_store_indirect(ctx->builder, CG_TYPE_UBYTE);
        /* push its address as the string operand */
        cg_emit_addr_global(ctx->builder, "~CHRBUF");
        return true;
    }
    return false;
}

/* `<tag>:<size>:<var>` per parameter, comma-separated; empty when there are
 * none. Written into a caller-supplied buffer so the callers stay allocation
 * free. */
static void pc_format_signature(const pc_type_t *ft, char *buf, size_t bufsize) {
    size_t n = 0;
    buf[0] = 0;
    if (!ft) return;
    for (int j = 0; j < ft->param_count && j < PC_MAX_PARAMS; j++) {
        const pc_type_t *pt = ft->params[j].type;
        int written = snprintf(buf + n, bufsize - n, "%s%s:%d:%d",
                               j ? "," : "",
                               pc_kind_tag(pt),
                               pt ? pt->size : 0,
                               ft->params[j].is_var ? 1 : 0);
        if (written < 0 || (size_t)written >= bufsize - n) break;
        n += (size_t)written;
    }
}

/* Ledger PC-12.  A string assignment was a fixed
 * `cg_emit_block_move(type_size(dst))`: it copies the SOURCE's length byte
 * verbatim and never clamps it to the destination's declared maximum.
 * `t : string[80] := 'hello world'; s : string[4] := t` gave `length(s) = 11`
 * while `s` has five bytes of storage, so `s[5..11]` read adjacent variables;
 * and assigning a `string[4]` into a `string[80]` block-moved 81 bytes from a
 * 5-byte source, a 76-byte over-read.
 *
 * `~STRASSIGN(dst, src, dstmax)` copies `min(srclen, dstmax)` characters plus
 * the length byte, so both directions are bounded by their own storage.  The
 * caller has already pushed dst then src; this pushes the maximum and calls. */
/* Ledger PC-14.  `pc_type_compatible` was never called on the assignment path,
 * so even a correct one would have changed nothing.  This computes the type of
 * an expression well enough to check an assignment.
 *
 * CONSERVATIVE BY CONSTRUCTION: it returns NULL whenever it cannot determine a
 * type with confidence, and the caller only reports an error when BOTH sides are
 * known and incompatible.  A type checker bolted onto a working compiler late
 * has exactly one way to do real damage -- rejecting programs that used to
 * build -- and returning NULL for the unclear cases removes that risk while
 * still catching what this row measured.  Widening the coverage is safe to do
 * incrementally afterwards; starting broad would not have been.
 */
static pc_type_t *expr_type_of(sema_ctx_t *ctx, pc_ast_t *e, int depth) {
    if (!e || depth > 24) return NULL;
    switch (e->kind) {
        case PC_AST_INT_LIT:    return pc_type_integer();
        case PC_AST_REAL_LIT:   return pc_type_real();
        case PC_AST_CHAR_LIT:   return pc_type_char();
        case PC_AST_BOOL_LIT:   return pc_type_boolean();
        case PC_AST_STRING_LIT:
            /* A one-character literal is a CHAR in Pascal, not a string. */
            return (e->tok.val.str.length == 1) ? pc_type_char()
                                                : pc_type_string(255);
        case PC_AST_NIL_LIT:    return NULL;   /* assignable to any pointer */

        case PC_AST_IDENT:
            if (e->sym) {
                /* A parameterless function used as a value yields its result.
                 *
                 * Ledger PC-19: and only a PARAMETERLESS one, which is what this
                 * comment always said and the code did not check.  `add` declared
                 * `function add(a, b: integer): integer` cannot be a call when it
                 * appears bare -- there is nowhere for its arguments to come from --
                 * so it denotes the function itself, which is exactly what a
                 * procedural variable is assigned.  Reading it as a call made
                 * `f := add` report "cannot assign Integer to procedure" and
                 * `exec_proc_var.p` has never compiled. */
                if (e->sym->kind == PC_SYM_FUNCTION && e->sym->type &&
                    e->sym->type->kind == PC_TYPE_PROCEDURE) {
                    /* Inside its own body the name IS the result variable, which
                     * is how `add := a + b` returns a value.  `ctx->current_func`
                     * exists for exactly this and is already used that way below. */
                    if (ctx->current_func &&
                        name_eq_ci(e->sym->name, ctx->current_func))
                        return e->sym->type->return_type;
                    /* Elsewhere, only a PARAMETERLESS function can be a call. */
                    if (e->sym->type->param_count == 0)
                        return e->sym->type->return_type;
                    /* Otherwise the identifier denotes the function itself. */
                }
                return e->sym->type;
            }
            return NULL;

        case PC_AST_FIELD:
            return e->type;           /* set by the field-resolution pass */

        case PC_AST_INDEX: {
            pc_type_t *base = expr_type_of(ctx, e->left, depth + 1);
            if (base && base->kind == PC_TYPE_ARRAY) return base->base;
            if (base && base->kind == PC_TYPE_STRING) return pc_type_char();
            return NULL;
        }

        case PC_AST_DEREF: {
            pc_type_t *p = expr_type_of(ctx, e->left, depth + 1);
            return (p && p->kind == PC_TYPE_POINTER) ? p->base : NULL;
        }

        case PC_AST_CALL:
            if (e->sym && e->sym->type) {
                if (e->sym->type->kind == PC_TYPE_PROCEDURE)
                    return e->sym->type->return_type;
                return e->sym->type;
            }
            return NULL;

        case PC_AST_TYPE_CAST:
            return e->type;

        case PC_AST_UNARY:
            return expr_type_of(ctx, e->left ? e->left : e->right, depth + 1);

        case PC_AST_BINARY: {
            /* Only the shapes where the answer is unambiguous. Comparisons and
             * boolean operators yield BOOLEAN; arithmetic yields the wider of
             * the two operands, and NULL if that is not decidable. */
            pc_type_t *l = expr_type_of(ctx, e->left, depth + 1);
            pc_type_t *r = expr_type_of(ctx, e->right, depth + 1);
            if (!l || !r) return NULL;
            switch (e->op) {
                case PC_TOK_EQ: case PC_TOK_NE: case PC_TOK_LT:
                case PC_TOK_GT: case PC_TOK_LE: case PC_TOK_GE:
                case PC_TOK_AND: case PC_TOK_OR: case PC_TOK_IN:
                    return pc_type_boolean();
                default: break;
            }
            if (l->kind == PC_TYPE_REAL || r->kind == PC_TYPE_REAL)
                return pc_type_real();
            if (l->kind == PC_TYPE_LONGINT || r->kind == PC_TYPE_LONGINT)
                return pc_type_longint();
            if (l->kind == r->kind) return l;
            return NULL;
        }

        default:
            return NULL;
    }
}

/* Reports an assignment whose two sides are both known and incompatible.
 * Silent when either side is unknown -- see the note on expr_type_of. */
static void check_assign_types(sema_ctx_t *ctx, pc_ast_t *stmt) {
    if (!stmt || !stmt->left || !stmt->right) return;
    pc_type_t *dst = expr_type_of(ctx, stmt->left, 0);
    pc_type_t *src = expr_type_of(ctx, stmt->right, 0);
    if (!dst || !src) return;
    if (pc_type_compatible(dst, src)) return;

    char msg[192];
    snprintf(msg, sizeof(msg),
             "type mismatch in assignment: cannot assign %s to %s",
             pc_type_to_str(src), pc_type_to_str(dst));
    sema_error(ctx, &stmt->tok, msg);
}

/* Ledger LOOPA-03 (closed-loop audit A01).  Assignment compatibility was a
 * COMPILE-TIME relation only (PC-14): integer, longint, integer subranges and
 * the real family were accepted at every assignment-shaped site, but only the
 * plain-variable store emitted the width conversion that makes them agree.
 * Value arguments were pushed at the ACTUAL's size and counted that way, so
 * `p(1, 2)` with `a : longint` pushed 4 argument bytes to a callee reading 6
 * and the high word of `a` came from the caller's saved D; record-field,
 * array-element and pointer-dereference stores, the function-result store,
 * FOR bounds, CASE labels and inc/dec stored a word into a long slot (or a
 * long into a word slot, leaving two bytes on the stack); and none of them
 * produced a diagnostic.
 *
 * Two separate facts were wrong, and both are needed:
 *
 *   1. What a value IS on the stack.  The parser types a binary expression as
 *      its LEFT operand, while emit_expr widens both operands to the common
 *      type, so `k + l` (integer + longint) was typed integer and pushed four
 *      bytes.  A bare parameterless function carries its PROCEDURE type, which
 *      maps to WORD whatever the function returns.  value_type() reports what
 *      emit_expr actually leaves, and every width decision below uses it.
 *
 *   2. Converting to the TARGET's type at every assignment-compatible site.
 *      emit_assign_convert() is that conversion, restricted to scalar types:
 *      integer/longint/subrange/enum/char/boolean and the 10-byte real family.
 *      Widening sign-extends (char zero-extends); integer -> real goes through
 *      ~ITOF / ~LTOF.
 *
 * Narrowing longint -> integer keeps the low word.  ORCA/Pascal treats integer
 * and longint as assignment-compatible in both directions and range-checks the
 * narrowing only under {$RangeCheck+}; with checking off (the default) the
 * value is truncated, which is what the plain-variable path has always
 * emitted.  Rosetta has no range-check mode, so truncation is the behaviour at
 * every site, not just that one.  DOUBLE and COMP are deliberately left out:
 * libcg's integer->float conversion produces the 10-byte extended form, so
 * converting INTO them here would be a different miscompile.
 */
static bool is_widenable_scalar(const pc_type_t *t) {
    if (!t) return false;
    switch (t->kind) {
        case PC_TYPE_BOOLEAN: case PC_TYPE_CHAR:     case PC_TYPE_INTEGER:
        case PC_TYPE_LONGINT: case PC_TYPE_SUBRANGE: case PC_TYPE_ENUM:
        case PC_TYPE_REAL:    case PC_TYPE_EXTENDED:  case PC_TYPE_DOUBLE:
            return true;
        default:
            return false;
    }
}

static pc_type_t *value_type(sema_ctx_t *ctx, pc_ast_t *e) {
    if (!e) return NULL;
    switch (e->kind) {
        case PC_AST_IDENT:
            /* A function name in a value context is a call, or (inside its own
             * body) the result variable; either way the value is the result.
             * The call-site paths that pass a function AS a value (procedural
             * parameters, proc-variable assignment) test the symbol kind
             * before they get here. */
            if (e->sym && e->sym->kind == PC_SYM_FUNCTION && e->sym->type &&
                e->sym->type->kind == PC_TYPE_PROCEDURE &&
                e->sym->type->return_type)
                return e->sym->type->return_type;
            return e->type;

        case PC_AST_UNARY:
            if (e->op == PC_TOK_MINUS) {
                pc_type_t *t = value_type(ctx, e->left);
                return t ? t : e->type;
            }
            if (e->op == PC_TOK_NOT && e->type &&
                e->type->kind != PC_TYPE_BOOLEAN) {
                pc_type_t *t = value_type(ctx, e->left);
                return t ? t : e->type;
            }
            return e->type;

        case PC_AST_BINARY: {
            /* Relational and boolean results, and `/`, are typed correctly by
             * the parser.  Arithmetic must mirror emit_expr's widening. */
            if (!e->type || e->type->kind == PC_TYPE_BOOLEAN ||
                e->op == PC_TOK_SLASH || e->op == PC_TOK_DOTDOT)
                return e->type;
            pc_type_t *l = value_type(ctx, e->left);
            pc_type_t *r = value_type(ctx, e->right);
            if (!l || !r) return e->type;
            if (l->kind == PC_TYPE_STRING) return l;
            if (r->kind == PC_TYPE_STRING) return r;
            cg_type_t lct = pascal_to_cg_type(l), rct = pascal_to_cg_type(r);
            if (cg_type_is_float(lct) || cg_type_is_float(rct))
                return cg_type_is_float(lct) ? l : r;
            if (cg_type_is_long_sized(lct) || cg_type_is_long_sized(rct))
                return cg_type_is_long_sized(lct) ? l : r;
            return l;
        }

        default:
            return e->type;
    }
}

/* Convert the value on top of the stack, of type `src`, to the type of the
 * slot it is about to occupy.  An unknown source is treated as a word, the
 * same assumption the call site's byte count and the plain-variable store
 * have always made. */
static void emit_assign_convert(sema_ctx_t *ctx, pc_type_t *dst,
                                pc_type_t *src) {
    if (!is_widenable_scalar(dst)) return;
    if (src && !is_widenable_scalar(src)) return;
    cg_type_t d = pascal_to_cg_type(dst);
    cg_type_t s = pascal_to_cg_type(src);
    if (d == s) return;
    if (cg_type_is_word_sized(d) && cg_type_is_word_sized(s)) return;
    cg_emit_convert(ctx->builder, s, d);
}

/* ISO 7185 6.6.3.3: an actual VARIABLE parameter must have the formal's type.
 * Width matters here in a way it does not for a value parameter, because the
 * callee writes through the address at the FORMAL's width: an integer passed
 * to `var x : longint` had two bytes of whatever followed it overwritten.
 * Conservative in the PC-14 manner -- silent unless both types are known
 * scalars -- and lenient where nothing can go wrong: an integer subrange
 * passed to an integer formal has the same storage and is accepted. */
static void check_var_arg(sema_ctx_t *ctx, pc_ast_t *actual, pc_type_t *formal,
                          int argno, const char *callee) {
    pc_type_t *at = expr_type_of(ctx, actual, 0);
    if (!at || !formal) return;
#define PC_VAR_SCALAR(t) (is_widenable_scalar(t) || \
                          (t)->kind == PC_TYPE_DOUBLE || (t)->kind == PC_TYPE_COMP)
    if (!PC_VAR_SCALAR(at) || !PC_VAR_SCALAR(formal)) return;
#undef PC_VAR_SCALAR
    if (pc_type_compatible(formal, at) && type_size(formal) == type_size(at) &&
        cg_type_is_float(pascal_to_cg_type(formal)) ==
            cg_type_is_float(pascal_to_cg_type(at)))
        return;
    char msg[224];
    char ab[64];
    snprintf(ab, sizeof(ab), "%s", pc_type_to_str(at));
    snprintf(msg, sizeof(msg),
             "type mismatch in VAR argument %d of '%s': cannot pass a "
             "variable of type %s for a VAR parameter of type %s",
             argno, callee ? callee : "?", ab, pc_type_to_str(formal));
    sema_error(ctx, actual ? &actual->tok : NULL, msg);
}

/* A value argument is an assignment to the formal (ISO 7185 6.6.3.2), so it
 * gets the assignment's compatibility check.  Before LOOPA-03 a real passed
 * to an integer formal pushed ten bytes into a two-byte slot at rc=0, while
 * the same assignment written as a statement was refused.  Restricted to
 * scalar formals and actuals -- the only place a mismatch changes the bytes
 * pushed -- and silent when either type is unknown, as check_assign_types is. */
static void check_value_arg(sema_ctx_t *ctx, pc_ast_t *actual, pc_type_t *formal,
                            int argno, const char *callee) {
    if (!formal || !actual) return;
    pc_type_t *at = expr_type_of(ctx, actual, 0);
    if (!at) return;
#define PC_VAL_SCALAR(t) (is_widenable_scalar(t) || \
                          (t)->kind == PC_TYPE_DOUBLE || (t)->kind == PC_TYPE_COMP)
    if (!PC_VAL_SCALAR(at) || !PC_VAL_SCALAR(formal)) return;
#undef PC_VAL_SCALAR
    if (pc_type_compatible(formal, at)) return;
    char msg[224];
    char ab[64];
    snprintf(ab, sizeof(ab), "%s", pc_type_to_str(at));
    snprintf(msg, sizeof(msg),
             "type mismatch in argument %d of '%s': cannot pass %s to a "
             "parameter of type %s",
             argno, callee ? callee : "?", ab, pc_type_to_str(formal));
    sema_error(ctx, &actual->tok, msg);
}

static void emit_string_assign(sema_ctx_t *ctx, pc_type_t *dst_type) {
    /* Only a STRING gets the bounded copy.  Records and sets keep the plain
     * block move -- and this branch is not defensive padding: the first version
     * of this fix defaulted a non-string type to `dstmax = 255` and silently
     * sent `r := make(7,11,13)`, a 6-byte RECORD assignment, through
     * ~STRASSIGN.  `test_exec_omf_bridge` caught it (the bigrec fixture printed
     * `7,b=11,c=13` instead of `a=7,b=11,c=13`).  Deciding here, off the type,
     * is what makes the helper safe to call from any assignment site. */
    if (!dst_type || dst_type->kind != PC_TYPE_STRING) {
        cg_emit_block_move(ctx->builder, type_size(dst_type));
        return;
    }
    int dstmax = dst_type->string_max;
    if (dstmax < 0) dstmax = 0;
    if (dstmax > 255) dstmax = 255;
    cg_emit_ldc_word(ctx->builder, (int16_t)dstmax);
    cg_emit_call(ctx->builder, "~STRASSIGN", 10, CG_TYPE_VOID);
}


static void emit_routine_return(sema_ctx_t *ctx, pc_type_t *rt, bool is_func) {
    if (!is_func) {
        cg_emit_return(ctx->builder, CG_TYPE_VOID);
        return;
    }
    if (is_record_byref(rt)) {
        /* The result buffer lives at DP+CG_DP_RESERVED inside this frame, which
         * PC_RET is about to reclaim. Copy it to the stable global ~RETBUF when
         * it fits, so a result passed onward by address survives teardown. */
        /* Ledger PC-10a: the buffer is emitted by the compiler at the
         * size this program actually needs, so there is no cap to test
         * and no constant to keep in step with rt.s. */
        cg_emit_addr_global(ctx->builder, PC_RETBUF_NAME);   /* dst */
        cg_emit_addr_local(ctx->builder, CG_DP_RESERVED);    /* src */
        cg_emit_block_move(ctx->builder, type_size(rt));
        cg_emit_addr_global(ctx->builder, PC_RETBUF_NAME);
        /* The `else` arm that used to stand here refused a record larger than
         * the fixed 256-byte buffer, naming the limit:
         *
         *   "function 'mk' returns a 320-byte record; the shared result buffer
         *    holds 256 bytes (ledger PC-10). Return it through a VAR parameter
         *    instead."
         *
         * That refusal was itself a fix -- before it, the oversize path returned
         * the address of the result slot IN THIS FRAME and `PC_RET` reclaimed it
         * on the next line, a use-after-free that compiled clean and exited 0.
         * With the buffer sized by the compiler there is no limit left to
         * diagnose, so both the refusal and the dangling return are gone. */
        cg_emit_return(ctx->builder, CG_TYPE_LONG);
    } else {
        /* PC-23: the result slot holds the storage format, as ORCA's
         * dc_fun sizes it; libcg widens a double into ~RealVal (CG-11). */
        cg_type_t slot_ct = pascal_storage_cg_type(rt);
        cg_emit_load_local(ctx->builder, CG_DP_RESERVED, slot_ct);
        cg_emit_return(ctx->builder, slot_ct);
    }
}

static bool emit_builtin(sema_ctx_t *ctx, pc_ast_t *call, const char *name);

/* Emit static link chain: load the DP pointer for the frame at target_level.
 * Traverses intermediate frames using each proc's stored sl_param_offset.
 * Leaves a 4-byte pointer (target frame's DP) on TOS. */
static void emit_static_link_chain(sema_ctx_t *ctx, int target_level) {
    /* First hop: load our static link → parent frame's DP */
    cg_emit_load_local(ctx->builder, ctx->static_link_offset, CG_TYPE_LONG);

    /* Chase through intermediate frames if we need to go more than 1 level */
    for (int level = ctx->nesting_level - 1; level > target_level; level--) {
        pc_symbol_t *intermediate = ctx->proc_at_level[level];
        if (intermediate && intermediate->sl_param_offset >= 0) {
            /* TOS is a pointer to frame at 'level'. Add the sl_param_offset
             * to point at that frame's static link, then deref to get the
             * next frame's DP. */
            if (intermediate->sl_param_offset > 0) {
                cg_emit_ldc_word(ctx->builder,
                                 (int16_t)intermediate->sl_param_offset);
                /* A frame pointer: bank 0, no carry (CG-07). */
                cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_WORD);
            }
            cg_emit_load_indirect(ctx->builder, 0, CG_TYPE_LONG);
        }
    }
    /* TOS is now the DP pointer for the frame at target_level */
}

/* A variable reference: something that names storage.  A type cast `T(v)` of a
 * variable reference is itself one (ORCA/APW/TML Pascal): it reinterprets the
 * storage at v's address as a T, so it may be read, selected from, indexed,
 * assigned to or passed by VAR.  A cast of any other expression converts a
 * value and is not storage. */
static bool is_variable_ref(const pc_ast_t *e) {
    if (!e) return false;
    switch (e->kind) {
        case PC_AST_IDENT:
            return e->sym && (e->sym->kind == PC_SYM_VARIABLE ||
                              e->sym->kind == PC_SYM_VAR_PARAM ||
                              e->sym->kind == PC_SYM_PARAM ||
                              e->sym->kind == PC_SYM_FIELD);
        case PC_AST_DEREF:
            return true;               /* the pointer value is the address */
        case PC_AST_FIELD:
        case PC_AST_INDEX:
        case PC_AST_TYPE_CAST:
            return is_variable_ref(e->left);
        default:
            return false;
    }
}

/* A variable named directly (not a parameter, which may be passed as a
 * pointer to the caller's buffer, and not through ^), or a field or array
 * element of one: its storage is a bank-0 frame or a global, so a field
 * displacement cannot carry into the bank (ledger CG-07). */
static bool pas_lvalue_is_named_object(const pc_ast_t *e) {
    if (!e) return false;
    switch (e->kind) {
        case PC_AST_IDENT:
            return e->sym && e->sym->kind == PC_SYM_VARIABLE;
        case PC_AST_FIELD:
        case PC_AST_TYPE_CAST:         /* T(v): v's storage, reinterpreted */
            return pas_lvalue_is_named_object(e->left);
        case PC_AST_INDEX:
            return e->left && e->left->type &&
                   e->left->type->kind == PC_TYPE_ARRAY &&
                   pas_lvalue_is_named_object(e->left);
        default:
            return false;
    }
}

static void emit_lvalue_addr(sema_ctx_t *ctx, pc_ast_t *expr) {
    /* Push the address of an lvalue onto the stack */
    if (!expr) return;

    switch (expr->kind) {
        case PC_AST_IDENT:
            if (expr->sym) {
                if (expr->sym->kind == PC_SYM_VARIABLE &&
                    expr->sym->scope_level == 0) {
                    /* Global */
                    cg_emit_addr_global(ctx->builder, expr->name);
                } else if (expr->sym->kind == PC_SYM_VAR_PARAM &&
                           expr->sym->nesting_level > 0 &&
                           expr->sym->nesting_level < ctx->nesting_level &&
                           ctx->static_link_offset >= 0) {
                    /* Non-local VAR param: load its address via static link chain */
                    emit_static_link_chain(ctx, expr->sym->nesting_level);
                    if (expr->sym->offset > 0) {
                        cg_emit_ldc_word(ctx->builder,
                                         (int16_t)expr->sym->offset);
                        cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_WORD);
                    }
                    cg_emit_load_indirect(ctx->builder, 0, CG_TYPE_LONG);
                } else if (expr->sym->kind == PC_SYM_VAR_PARAM) {
                    /* VAR param: the param IS the address */
                    cg_emit_load_local(ctx->builder, expr->sym->offset,
                                       CG_TYPE_LONG);
                } else if (expr->sym->kind == PC_SYM_FUNCTION &&
                           ctx->current_func &&
                           name_eq_ci(expr->sym->name, ctx->current_func)) {
                    /* IDENT of the current function inside its body =
                     * the result variable (sits at DP+CG_DP_RESERVED
                     * by the prologue convention).  Pushing its
                     * address lets `funcname.field := ...` and other
                     * compound-result writes target the result slot. */
                    cg_emit_addr_local(ctx->builder, CG_DP_RESERVED);
                } else if (expr->sym->kind == PC_SYM_PARAM &&
                           is_addr_compound(expr->sym->type)) {
                    /* Value parameter for compound type (string/set/
                     * record-byref) — the caller pushes the address
                     * (not a copy of the bytes), so the param slot HOLDS
                     * the address.  Reading the lvalue means loading the
                     * 4-byte address out of the slot, like a VAR param.
                     * Without this case, the catch-all "Local" branch
                     * below pushes addr_of(slot) which is the param's
                     * slot address, not the buffer's — so length(t) on a
                     * string param would read the LOW byte of the
                     * address instead of the string's length byte. */
                    int rel_off = expr->sym->offset
                                - ctx->current_func_local_size - 4;
                    cg_emit_load_param(ctx->builder, rel_off, CG_TYPE_LONG);
                } else if (expr->sym->nesting_level > 0 &&
                           expr->sym->nesting_level < ctx->nesting_level &&
                           ctx->static_link_offset >= 0) {
                    /* Non-local variable: compute address via static link chain.
                     * Follow chain to target frame, add variable offset. */
                    emit_static_link_chain(ctx, expr->sym->nesting_level);
                    if (expr->sym->offset > 0) {
                        cg_emit_ldc_word(ctx->builder,
                                         (int16_t)expr->sym->offset);
                        cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_WORD);
                    }
                } else if (expr->sym->kind == PC_SYM_FIELD &&
                           ctx->with_record) {
                    /* WITH field: base record addr + field offset.
                     * For WITH-multi (`with r1, r2 do …`), resolve which
                     * record actually contains this field — pre-fix
                     * always used ctx->with_record (= first/innermost)
                     * even for fields belonging to the OTHER record. */
                    emit_with_base_addr(ctx, expr->sym->name);   /* PC-11 */
                    if (expr->sym->field_offset > 0) {
                        cg_emit_ldc_word(ctx->builder,
                                         (int16_t)expr->sym->field_offset);
                        cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_LONG);
                    }
                } else {
                    /* Local */
                    cg_emit_addr_local(ctx->builder, expr->sym->offset);
                }
            }
            break;

        case PC_AST_INDEX:
            /* array[index]: base addr + (index - low_bound) * elem_size.
             * String[index]: base addr + index, since Pascal strings are
             * stored as [length_byte, ch1, ch2, ...] with 1-based access
             * — s[i] sits at offset i from the base (length byte is at
             * offset 0). */
            emit_lvalue_addr(ctx, expr->left);
            emit_expr(ctx, expr->right);
            if (expr->left && expr->left->type &&
                expr->left->type->kind == PC_TYPE_ARRAY) {
                int32_t lo = expr->left->type->low_bound;
                if (lo != 0) {
                    cg_emit_ldc_word(ctx->builder, (int16_t)lo);
                    cg_emit_binop(ctx->builder, PC_SBI, CG_TYPE_WORD);
                }
                int elem_sz = expr->left->type->base ?
                              expr->left->type->base->size : 1;
                /* Through ^ or a parameter the array can straddle a
                 * bank: the add carries (PC-21). */
                if (pas_lvalue_is_named_object(expr->left))
                    cg_emit_index_array_near(ctx->builder, elem_sz);
                else
                    cg_emit_index_array(ctx->builder, elem_sz);
            } else if (expr->left && expr->left->type &&
                       expr->left->type->kind == PC_TYPE_STRING) {
                /* No subtract: 1-based index but length byte at [0]. */
                if (pas_lvalue_is_named_object(expr->left))
                    cg_emit_index_array_near(ctx->builder, 1);
                else
                    cg_emit_index_array(ctx->builder, 1);
            }
            break;

        case PC_AST_FIELD: {
            emit_lvalue_addr(ctx, expr->left);
            /* For field lookup, normally use expr->left->type — but if
             * the lvalue is the current function's name, expr->left->type
             * is the proc-type (kind=PROCEDURE), not the result-record.
             * Substitute the function's return type so the field offset
             * resolves correctly. */
            pc_type_t *rec_type = expr->left ? expr->left->type : NULL;
            if (rec_type && rec_type->kind != PC_TYPE_RECORD &&
                expr->left && expr->left->kind == PC_AST_IDENT &&
                expr->left->sym &&
                expr->left->sym->kind == PC_SYM_FUNCTION &&
                ctx->current_func &&
                name_eq_ci(expr->left->sym->name, ctx->current_func) &&
                ctx->current_func_type) {
                rec_type = ctx->current_func_type;
            }
            if (rec_type) {
                pc_field_t *f = pc_type_find_field(rec_type, expr->name);
                if (f && f->offset > 0) {
                    /* A record reached through a pointer or a VAR
                     * parameter can straddle a bank: carry (CG-07). */
                    cg_emit_ldc_word(ctx->builder, (int16_t)f->offset);
                    cg_emit_binop(ctx->builder, PC_ADI,
                                  pas_lvalue_is_named_object(expr->left)
                                      ? CG_TYPE_WORD : CG_TYPE_LONG);
                }
            }
            break;
        }

        case PC_AST_DEREF:
            /* ptr^: the value of the pointer IS the address */
            emit_expr(ctx, expr->left);
            break;

        case PC_AST_TYPE_CAST:
            /* T(v): the storage of v, seen as a T (see is_variable_ref). */
            if (!is_variable_ref(expr->left)) {
                sema_error(ctx, &expr->tok,
                           "type cast of a non-variable expression is not a "
                           "variable reference");
                break;
            }
            emit_lvalue_addr(ctx, expr->left);
            break;

        case PC_AST_STRING_LIT: {
            /* @'string_literal' — the address of a string literal is
               a pointer to static storage (same as C's "string" decay).
               Register the literal in the static-string pool and push
               its address.  APW uses this for window titles, error
               messages, etc.: "@'Media Controller'". */
            int sid = cg_decl_string(ctx->builder, expr->val.str_val,
                                     (int)strlen(expr->val.str_val));
            cg_emit_load_string(ctx->builder, sid);
            break;
        }

        default:
            sema_error(ctx, &expr->tok, "expression is not assignable");
            break;
    }
}

/*===========================================================================
 * Built-in Function Emission
 *===========================================================================*/

/** Emit a built-in function/procedure. Returns true if handled. */
static bool emit_builtin(sema_ctx_t *ctx, pc_ast_t *call, const char *name) {
    int argc = call->child_count;

    /* Ledger PC-mpw-builtins.  MPW Pascal's bit built-ins work on LongInt:
     * each argument widens to LongInt as a LongInt formal takes it (an
     * integer sign-extends), then libcg's long AND/OR/XOR/NOT.  ORD4 is the
     * widening alone (a pointer is already 4 bytes).  Unknown to pciigs,
     * they compiled to JSL BAnd / JSL ord4 (FindFileGS, Teach).  A routine
     * the source declares under one of these names is its own. */
    {
        bool own = call->left && call->left->sym && call->left->sym->is_source_decl;
        int bop = -1;
        /* Ledger PC-band4: bAND4 and bOR4 are Teach's spellings of the same two. */
        if (name_eq_ci(name, "band") || name_eq_ci(name, "band4")) bop = PC_BNL;
        else if (name_eq_ci(name, "bor") || name_eq_ci(name, "bor4")) bop = PC_BOL;
        else if (name_eq_ci(name, "bxor")) bop = PC_BXL;
        if (!own && bop >= 0) {
            if (argc != 2) {
                sema_error(ctx, &call->tok, "BAnd/BOr/BXor take two LongInt arguments");
                return true;
            }
            for (int k = 0; k < 2; k++) {
                emit_expr(ctx, call->children[k]);
                emit_assign_convert(ctx, pc_type_longint(), value_type(ctx, call->children[k]));
            }
            cg_emit_binop(ctx->builder, (pcode_t)bop, CG_TYPE_LONG);
            return true;
        }
        if (!own && (name_eq_ci(name, "bnot") || name_eq_ci(name, "ord4"))) {
            if (argc != 1) {
                sema_error(ctx, &call->tok, "BNot/ORD4 take one argument");
                return true;
            }
            emit_expr(ctx, call->children[0]);
            emit_assign_convert(ctx, pc_type_longint(), value_type(ctx, call->children[0]));
            if (name_eq_ci(name, "bnot"))
                cg_emit_unop(ctx->builder, PC_BTL, CG_TYPE_LONG);
            return true;
        }
    }

    /* ord(x) — identity, result is integer */
    if (name_eq_ci(name, "ord") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        return true;
    }

    /* chr(x) — identity, result is char */
    if (name_eq_ci(name, "chr") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        return true;
    }

    /* succ(x) — x + 1 */
    if (name_eq_ci(name, "succ") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        cg_type_t sct = pascal_to_cg_type(
            call->children[0] ? call->children[0]->type : NULL);
        if (cg_type_is_long_sized(sct)) {
            cg_emit_ldc_long(ctx->builder, 1);
            cg_emit_binop(ctx->builder, PC_ADL, sct);
        } else {
            cg_emit_ldc_word(ctx->builder, 1);
            cg_emit_binop(ctx->builder, PC_ADI, sct);
        }
        return true;
    }

    /* pred(x) — x - 1 */
    if (name_eq_ci(name, "pred") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        cg_type_t sct = pascal_to_cg_type(
            call->children[0] ? call->children[0]->type : NULL);
        if (cg_type_is_long_sized(sct)) {
            cg_emit_ldc_long(ctx->builder, 1);
            cg_emit_binop(ctx->builder, PC_SBL, sct);
        } else {
            cg_emit_ldc_word(ctx->builder, 1);
            cg_emit_binop(ctx->builder, PC_SBI, sct);
        }
        return true;
    }

    /* odd(x) — x AND 1 */
    if (name_eq_ci(name, "odd") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        cg_type_t sct = pascal_to_cg_type(
            call->children[0] ? call->children[0]->type : NULL);
        if (cg_type_is_long_sized(sct)) {
            cg_emit_ldc_long(ctx->builder, 1);
            cg_emit_binop(ctx->builder, PC_BNL, sct);
        } else {
            cg_emit_ldc_word(ctx->builder, 1);
            cg_emit_binop(ctx->builder, PC_BAD, sct);
        }
        return true;
    }

    /* abs(x) — emit x, then negate if negative */
    if (name_eq_ci(name, "abs") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        pc_type_t *t = call->children[0]->type;
        cg_type_t ct = pascal_to_cg_type(t);
        if (cg_type_is_float(ct)) {
            /* SANE real: a single ~FABS (sign clear) — the integer path below
             * would push a 2-byte 0 against the 10-byte extended value and
             * negate only the low word (PC_NGI), corrupting the FP stack. */
            cg_emit_unop(ctx->builder, PC_ABR, ct);
            return true;
        }
        /* Dup, check sign, conditionally negate */
        cg_emit_dup(ctx->builder, ct);
        if (cg_type_is_long_sized(ct))
            cg_emit_ldc_long(ctx->builder, 0);
        else
            cg_emit_ldc_word(ctx->builder, 0);
        cg_emit_compare(ctx->builder, PC_GEQ, ct);
        int skip = cg_new_label(ctx->builder);
        cg_emit_tjp(ctx->builder, skip);
        cg_emit_unop(ctx->builder,
                     cg_type_is_long_sized(ct) ? PC_NGL : PC_NGI, ct);
        cg_emit_label(ctx->builder, skip);
        return true;
    }

    /* sqr(x) — x * x (emit x twice, multiply) */
    if (name_eq_ci(name, "sqr") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        cg_type_t ct = pascal_to_cg_type(
            call->children[0] ? call->children[0]->type : NULL);
        cg_emit_dup(ctx->builder, ct);
        /* Select multiply by width: real → PC_MPR (SANE), long → PC_MPL,
         * else integer PC_MPI.  Previously a REAL argument used PC_MPI
         * (integer multiply) on a 10-byte SANE value → garbage. */
        cg_emit_binop(ctx->builder,
            cg_type_is_float(ct) ? PC_MPR :
            cg_type_is_long_sized(ct) ? PC_MPL : PC_MPI, ct);
        return true;
    }

    /* sizeof(type_name) — compile-time size */
    if (name_eq_ci(name, "sizeof") && argc >= 1) {
        pc_ast_t *arg = call->children[0];
        int sz = 2;
        if (arg && arg->type)
            sz = type_size(arg->type);
        else if (arg && arg->sym && arg->sym->type)
            sz = type_size(arg->sym->type);
        cg_emit_ldc_word(ctx->builder, (int16_t)sz);
        return true;
    }

    /* length(s) — load first byte (Pascal string length) */
    if (name_eq_ci(name, "length") && argc >= 1) {
        emit_lvalue_addr(ctx, call->children[0]);
        cg_emit_load_indirect(ctx->builder, 0, CG_TYPE_UBYTE);
        return true;
    }

    /* halt — stop execution */
    if (name_eq_ci(name, "halt")) {
        cg_emit_call(ctx->builder, "~HALT", 0, CG_TYPE_VOID);
        return true;
    }

    /* write/writeln — emit each arg with type-appropriate runtime call */
    if (name_eq_ci(name, "write") || name_eq_ci(name, "writeln")) {
        bool is_ln = name_eq_ci(name, "writeln");
        int start = 0;
        /* Check if first arg is a file/text variable — file-directed I/O */
        if (argc >= 1 && call->children[0] && call->children[0]->type &&
            (call->children[0]->type->kind == PC_TYPE_FILE ||
             call->children[0]->type->kind == PC_TYPE_TEXT)) {
            emit_expr(ctx, call->children[0]); /* push FCB pointer */
            cg_emit_call(ctx->builder, "~FSetOutput", 4, CG_TYPE_VOID);
            start = 1; /* skip file arg in value loop */
        }
        for (int i = start; i < argc; i++) {
            pc_ast_t *arg = call->children[i];
            /* Ledger PC-15.  `x:w` and `r:w:p` were parsed, attached as
             * fmt_width/fmt_prec, and then DROPPED, because the runtime had no
             * width-aware writer -- so every formatted Pascal report came out
             * unformatted.  ~WriteIntW now exists and handles the integer case,
             * which is `write(i:8)`, the common one.
             *
             * `r:w:p` on a REAL still has no runtime entry (~WriteRealWP), and
             * that stays a loud warning rather than a silent drop: printing an
             * unformatted number where the program asked for two decimals is
             * exactly the wrong-output-with-exit-0 shape this ledger is about. */
            pc_type_t *t = arg ? arg->type : NULL;
            bool int_width = arg && arg->fmt_width && !arg->fmt_prec &&
                             t && (t->kind == PC_TYPE_INTEGER ||
                                   t->kind == PC_TYPE_SUBRANGE);
            if (arg && (arg->fmt_width || arg->fmt_prec) && !int_width) {
                fprintf(stderr, "%s:%d: warning: write/writeln field-width/"
                        "precision on this type is not implemented and is "
                        "ignored\n",
                        arg->tok.file ? arg->tok.file : ctx->filename,
                        arg->tok.line);
            }
            if (int_width) {
                emit_expr(ctx, arg);
                emit_expr(ctx, arg->fmt_width);
                cg_emit_call(ctx->builder, "~WriteIntW", 4, CG_TYPE_VOID);
                continue;
            }
            emit_expr(ctx, arg);
            /* Use stack push size, not semantic type size: strings push
             * a 4-byte pointer (CG_TYPE_LONG), chars push 2 bytes (PHA). */
            int sz = cg_type_push_size(pascal_to_cg_type(t));
            if (t && t->kind == PC_TYPE_STRING)
                cg_emit_call(ctx->builder, "~WriteString", sz,
                             CG_TYPE_VOID);
            else if (t && t->kind == PC_TYPE_CHAR)
                cg_emit_call(ctx->builder, "~WriteChar", sz, CG_TYPE_VOID);
            else if (t && t->kind == PC_TYPE_BOOLEAN)
                cg_emit_call(ctx->builder, "~WriteBool", sz, CG_TYPE_VOID);
            else if (t && (t->kind == PC_TYPE_REAL ||
                           t->kind == PC_TYPE_DOUBLE ||
                           t->kind == PC_TYPE_EXTENDED))   /* PC-23 */
                cg_emit_call(ctx->builder, "~WriteReal", sz, CG_TYPE_VOID);
            else if (t && t->kind == PC_TYPE_LONGINT)
                cg_emit_call(ctx->builder, "~WriteLong", sz, CG_TYPE_VOID);
            else
                cg_emit_call(ctx->builder, "~WriteInt", sz, CG_TYPE_VOID);
        }
        if (is_ln)
            cg_emit_call(ctx->builder, "~WriteLn", 0, CG_TYPE_VOID);
        if (start > 0)
            cg_emit_call(ctx->builder, "~FResetIO", 0, CG_TYPE_VOID);
        return true;
    }

    /* read/readln — emit runtime calls */
    if (name_eq_ci(name, "read") || name_eq_ci(name, "readln")) {
        bool is_ln = name_eq_ci(name, "readln");
        int start = 0;
        /* Check if first arg is a file/text variable — file-directed I/O */
        if (argc >= 1 && call->children[0] && call->children[0]->type &&
            (call->children[0]->type->kind == PC_TYPE_FILE ||
             call->children[0]->type->kind == PC_TYPE_TEXT)) {
            emit_expr(ctx, call->children[0]); /* push FCB pointer */
            cg_emit_call(ctx->builder, "~FSetOutput", 4, CG_TYPE_VOID);
            start = 1; /* skip file arg in value loop */
        }
        for (int i = start; i < argc; i++) {
            emit_lvalue_addr(ctx, call->children[i]);
            pc_type_t *t = call->children[i] ? call->children[i]->type : NULL;
            if (t && t->kind == PC_TYPE_CHAR)
                cg_emit_call(ctx->builder, "~ReadChar", 4, CG_TYPE_VOID);
            else if (t && (t->kind == PC_TYPE_REAL ||
                           t->kind == PC_TYPE_DOUBLE ||
                           t->kind == PC_TYPE_EXTENDED ||
                           t->kind == PC_TYPE_COMP)) {
                /* Ledger PC-24.  ORCA reads the value (~READREAL) and stores
                 * it at the variable's type (call.pas: csp 6, Store(tattr)).
                 * ~ReadReal returns an extended (CG-11); it is converted to
                 * the compute type (comp's own, CG-13) and narrowed to the
                 * storage, as an assignment is.  `double` and `extended` went
                 * to ~ReadInt and got a 16-bit integer in two bytes. */
                cg_emit_call(ctx->builder, "~ReadReal", 0, CG_TYPE_EXTENDED);
                if (pascal_to_cg_type(t) != CG_TYPE_EXTENDED)
                    cg_emit_convert(ctx->builder, CG_TYPE_EXTENDED,
                                    pascal_to_cg_type(t));
                emit_storage_narrow(ctx, t);
                cg_emit_store_indirect(ctx->builder,
                                       pascal_storage_cg_type(t));
            }
            else if (t && t->kind == PC_TYPE_STRING)
                cg_emit_call(ctx->builder, "~ReadString", 4, CG_TYPE_VOID);
            else if (t && t->kind == PC_TYPE_LONGINT)
                cg_emit_call(ctx->builder, "~ReadLong", 4, CG_TYPE_VOID);
            else
                cg_emit_call(ctx->builder, "~ReadInt", 4, CG_TYPE_VOID);
        }
        if (is_ln)
            cg_emit_call(ctx->builder, "~ReadLn", 0, CG_TYPE_VOID);
        if (start > 0)
            cg_emit_call(ctx->builder, "~FResetIO", 0, CG_TYPE_VOID);
        return true;
    }

    /* new(ptr) — allocate memory */
    if (name_eq_ci(name, "new") && argc >= 1) {
        pc_ast_t *arg = call->children[0];
        int alloc_size = 2;
        if (arg && arg->type && arg->type->kind == PC_TYPE_POINTER &&
            arg->type->base)
            alloc_size = type_size(arg->type->base);
        /* PC_STO expects (addr value --): push dest addr first, then value */
        emit_lvalue_addr(ctx, arg);
        cg_emit_ldc_word(ctx->builder, (int16_t)alloc_size);
        cg_emit_call(ctx->builder, "~NEW", 2, CG_TYPE_LONG);
        cg_emit_store_indirect(ctx->builder, CG_TYPE_LONG);
        return true;
    }

    /* dispose(ptr) — free memory */
    if (name_eq_ci(name, "dispose") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        cg_emit_call(ctx->builder, "~DISPOSE", 4, CG_TYPE_VOID);
        return true;
    }

    /* trunc(x) — truncate real to longint */
    if (name_eq_ci(name, "trunc") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        cg_emit_convert(ctx->builder, CG_TYPE_EXTENDED, CG_TYPE_LONG);
        return true;
    }

    /* round(x) — round real to longint */
    if (name_eq_ci(name, "round") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        cg_emit_call_stackret(ctx->builder, "~Round", 10, CG_TYPE_WORD);
        return true;
    }

    /* Math functions: take real, return real — emit as runtime calls */
    if (name_eq_ci(name, "sin") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        cg_emit_call_stackret(ctx->builder, "~Sin", 10, CG_TYPE_EXTENDED);
        return true;
    }
    if (name_eq_ci(name, "cos") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        cg_emit_call_stackret(ctx->builder, "~Cos", 10, CG_TYPE_EXTENDED);
        return true;
    }
    if (name_eq_ci(name, "sqrt") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        cg_emit_call_stackret(ctx->builder, "~Sqrt", 10, CG_TYPE_EXTENDED);
        return true;
    }
    if (name_eq_ci(name, "exp") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        cg_emit_call_stackret(ctx->builder, "~Exp", 10, CG_TYPE_EXTENDED);
        return true;
    }
    if (name_eq_ci(name, "ln") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        cg_emit_call_stackret(ctx->builder, "~Ln", 10, CG_TYPE_EXTENDED);
        return true;
    }
    if (name_eq_ci(name, "arctan") && argc >= 1) {
        emit_expr(ctx, call->children[0]);
        cg_emit_call_stackret(ctx->builder, "~Arctan", 10, CG_TYPE_EXTENDED);
        return true;
    }

    /* ================================================================
     * String functions (Tier 1)
     * ================================================================ */

    /* concat(s1, s2, ...) — concatenate strings, return result
     * For 2+ args: concat all into a temp, return pointer to it.
     * Simple implementation: concat(s1,s2) pushes both addr, calls ~CONCAT.
     * For multiple args: chain pairwise into result buffer. */
    if (name_eq_ci(name, "concat") && argc >= 2) {
        /* Step 1: copy(arg0, 1, 255) -> returns ptr to static buffer */
        emit_expr(ctx, call->children[0]);       /* str ptr (4 bytes) */
        cg_emit_ldc_word(ctx->builder, 1);       /* index */
        cg_emit_ldc_word(ctx->builder, 255);     /* count (max) */
        cg_emit_call(ctx->builder, "~COPY", 8, CG_TYPE_LONG);
        /* Stack now has 4-byte pointer to result buffer */

        /* Step 2: for each additional arg, concat onto buffer */
        for (int i = 1; i < argc; i++) {
            /* Dup the result buffer pointer (it's 4 bytes / LONG) */
            cg_emit_dup(ctx->builder, CG_TYPE_LONG);
            /* Push addr of source string */
            emit_expr(ctx, call->children[i]);
            /* ~CONCAT(src_ptr, dst_ptr) — appends src to dst in place */
            cg_emit_call(ctx->builder, "~CONCAT", 8, CG_TYPE_VOID);
        }
        /* Leave the 4-byte pointer to result on stack */
        return true;
    }

    /* copy(s, index, count) — extract substring */
    if (name_eq_ci(name, "copy") && argc >= 3) {
        emit_expr(ctx, call->children[0]);          /* src ptr (4 bytes) */
        emit_expr(ctx, call->children[1]);          /* index (2 bytes) */
        emit_expr(ctx, call->children[2]);          /* count (2 bytes) */
        cg_emit_call(ctx->builder, "~COPY", 8, CG_TYPE_LONG);
        return true;
    }

    /* pos(pattern, source) — find substring position */
    if (name_eq_ci(name, "pos") && argc >= 2) {
        emit_expr(ctx, call->children[0]);          /* pattern ptr (4 bytes) */
        emit_expr(ctx, call->children[1]);          /* source ptr (4 bytes) */
        cg_emit_call(ctx->builder, "~POS", 8, CG_TYPE_WORD);
        return true;
    }

    /* insert(source, dest, index) — insert string at position */
    if (name_eq_ci(name, "insert") && argc >= 3) {
        emit_expr(ctx, call->children[0]);          /* source ptr (4 bytes) */
        emit_lvalue_addr(ctx, call->children[1]);   /* dest ptr (4 bytes, modified) */
        emit_expr(ctx, call->children[2]);          /* index (2 bytes) */
        cg_emit_call(ctx->builder, "~INSERT", 10, CG_TYPE_VOID);
        return true;
    }

    /* delete(s, index, count) — delete characters from string */
    if (name_eq_ci(name, "delete") && argc >= 3) {
        emit_lvalue_addr(ctx, call->children[0]);   /* str ptr (4 bytes, modified) */
        emit_expr(ctx, call->children[1]);          /* index (2 bytes) */
        emit_expr(ctx, call->children[2]);          /* count (2 bytes) */
        cg_emit_call(ctx->builder, "~DELETE", 8, CG_TYPE_VOID);
        return true;
    }

    /* ================================================================
     * Memory operations (Tier 1)
     * ================================================================ */

    /* moveleft(source, dest, count) — forward byte copy */
    if (name_eq_ci(name, "moveleft") && argc >= 3) {
        emit_lvalue_addr(ctx, call->children[0]);  /* source ptr (4 bytes) */
        emit_lvalue_addr(ctx, call->children[1]);  /* dest ptr (4 bytes) */
        emit_expr(ctx, call->children[2]);          /* count (2 bytes) */
        cg_emit_call(ctx->builder, "~MOVELEFT", 10, CG_TYPE_VOID);
        return true;
    }

    /* moveright(source, dest, count) — backward byte copy */
    if (name_eq_ci(name, "moveright") && argc >= 3) {
        emit_lvalue_addr(ctx, call->children[0]);  /* source ptr (4 bytes) */
        emit_lvalue_addr(ctx, call->children[1]);  /* dest ptr (4 bytes) */
        emit_expr(ctx, call->children[2]);          /* count (2 bytes) */
        cg_emit_call(ctx->builder, "~MOVERIGHT", 10, CG_TYPE_VOID);
        return true;
    }

    /* fillchar(dest, count, ch) — fill memory with byte value */
    if (name_eq_ci(name, "fillchar") && argc >= 3) {
        emit_lvalue_addr(ctx, call->children[0]);  /* dest ptr (4 bytes) */
        emit_expr(ctx, call->children[1]);          /* count (2 bytes) */
        emit_expr(ctx, call->children[2]);          /* ch (2 bytes) */
        cg_emit_call(ctx->builder, "~FILLCHAR", 8, CG_TYPE_VOID);
        return true;
    }

    /* ================================================================
     * Utility built-ins (Tier 1 + 2)
     * ================================================================ */

    /* exit — early return from current procedure/function */
    if (name_eq_ci(name, "exit")) {
        emit_routine_return(ctx, ctx->current_func_type,
                            ctx->current_func && ctx->current_func_type);
        return true;
    }

    /* inc(x) or inc(x, n) — increment variable */
    if (name_eq_ci(name, "inc") && argc >= 1) {
        pc_ast_t *arg = call->children[0];
        cg_type_t ct = pascal_to_cg_type(arg ? arg->type : NULL);
        emit_lvalue_addr(ctx, arg);
        cg_emit_dup(ctx->builder, CG_TYPE_LONG);  /* dup address for store */
        cg_emit_load_indirect(ctx->builder, 0, ct);
        if (argc >= 2) {
            emit_expr(ctx, call->children[1]);
            /* LOOPA-03: the step is added at the variable's width. */
            emit_assign_convert(ctx, arg ? arg->type : NULL,
                                value_type(ctx, call->children[1]));
        } else {
            if (cg_type_is_long_sized(ct))
                cg_emit_ldc_long(ctx->builder, 1);
            else
                cg_emit_ldc_word(ctx->builder, 1);
        }
        cg_emit_binop(ctx->builder,
            cg_type_is_long_sized(ct) ? PC_ADL : PC_ADI, ct);
        cg_emit_store_indirect(ctx->builder, ct);
        return true;
    }

    /* dec(x) or dec(x, n) — decrement variable */
    if (name_eq_ci(name, "dec") && argc >= 1) {
        pc_ast_t *arg = call->children[0];
        cg_type_t ct = pascal_to_cg_type(arg ? arg->type : NULL);
        emit_lvalue_addr(ctx, arg);
        cg_emit_dup(ctx->builder, CG_TYPE_LONG);  /* dup address for store */
        cg_emit_load_indirect(ctx->builder, 0, ct);
        if (argc >= 2) {
            emit_expr(ctx, call->children[1]);
            /* LOOPA-03: the step is added at the variable's width. */
            emit_assign_convert(ctx, arg ? arg->type : NULL,
                                value_type(ctx, call->children[1]));
        } else {
            if (cg_type_is_long_sized(ct))
                cg_emit_ldc_long(ctx->builder, 1);
            else
                cg_emit_ldc_word(ctx->builder, 1);
        }
        cg_emit_binop(ctx->builder,
            cg_type_is_long_sized(ct) ? PC_SBL : PC_SBI, ct);
        cg_emit_store_indirect(ctx->builder, ct);
        return true;
    }

    /* random — return pseudo-random integer 0..32767 */
    if (name_eq_ci(name, "random") && argc == 0) {
        cg_emit_call(ctx->builder, "~RANDOM", 0, CG_TYPE_WORD);
        return true;
    }

    /* randomize — seed the random number generator */
    if (name_eq_ci(name, "randomize")) {
        cg_emit_call(ctx->builder, "~RANDOMIZE", 0, CG_TYPE_VOID);
        return true;
    }

    /* assign(f, filename) — associate filename with file variable */
    if (name_eq_ci(name, "assign") && argc >= 2) {
        emit_lvalue_addr(ctx, call->children[0]); /* &f (file var) */
        emit_expr(ctx, call->children[1]);         /* filename string ptr */
        cg_emit_call(ctx->builder, "~ASSIGN", 8, CG_TYPE_VOID);
        return true;
    }

    /* reset(f) — open file for reading */
    if (name_eq_ci(name, "reset") && argc >= 1) {
        emit_lvalue_addr(ctx, call->children[0]); /* &f */
        cg_emit_call(ctx->builder, "~RESET", 4, CG_TYPE_VOID);
        return true;
    }

    /* rewrite(f) — create/open file for writing */
    if (name_eq_ci(name, "rewrite") && argc >= 1) {
        emit_lvalue_addr(ctx, call->children[0]); /* &f */
        cg_emit_call(ctx->builder, "~REWRITE", 4, CG_TYPE_VOID);
        return true;
    }

    /* close(f) — close an open file */
    if (name_eq_ci(name, "close") && argc >= 1) {
        emit_lvalue_addr(ctx, call->children[0]); /* &f */
        cg_emit_call(ctx->builder, "~CLOSE", 4, CG_TYPE_VOID);
        return true;
    }

    /* eof(f) — test end-of-file, returns boolean */
    if (name_eq_ci(name, "eof") && argc >= 1) {
        emit_expr(ctx, call->children[0]); /* FCB pointer */
        cg_emit_call(ctx->builder, "~FEOF", 4, CG_TYPE_WORD);
        return true;
    }

    /* eoln(f) — test end-of-line, returns boolean */
    if (name_eq_ci(name, "eoln") && argc >= 1) {
        emit_expr(ctx, call->children[0]); /* FCB pointer */
        cg_emit_call(ctx->builder, "~FEOLN", 4, CG_TYPE_WORD);
        return true;
    }

    /* ioresult — return and clear last I/O error code */
    if (name_eq_ci(name, "ioresult")) {
        cg_emit_call(ctx->builder, "~IORESULT", 0, CG_TYPE_WORD);
        return true;
    }

    return false; /* not a built-in */
}

/* Ledger PC-tool-result.  A TOOL function's caller pushes its result space
 * (one word for an Integer or Boolean, two for a LongInt, pointer or handle)
 * BEFORE the arguments; the tool writes the result there and the caller's
 * expression takes it from the stack top once the arguments are gone.
 * pciigs pushed no space and took A after the JSL: the tool wrote over the
 * caller's frame and the expression read a stale A. */
static void emit_tool_result_space(sema_ctx_t *ctx, pc_ast_t *at,
                                   const pc_symbol_t *sym) {
    /* PC-inline: an INLINE function is called the same way. */
    if (!sym || !(sym->is_tool || sym->inline_asm) || !sym->type || !sym->type->return_type)
        return;
    if (sym->type->return_type->kind == PC_TYPE_VOID)
        return;
    /* Ledger PC-tool-rec: a record result of more than two words (IntMath
     * LongDivide's LongDivRec, 8 bytes) is that many words of result space;
     * emit_tool_record_result takes it off the stack after the call. */
    if (sym->is_tool && is_record_byref(sym->type->return_type)) {
        int rsz = type_size(sym->type->return_type);
        if (rsz % 2)
            sema_error(ctx, &at->tok, "a TOOL function's record result must be a whole number of words");
        cg_emit_result_space(ctx->builder, rsz / 2);
        return;
    }
    int bytes = cg_type_push_size(pascal_to_cg_type(sym->type->return_type));
    if (bytes == 2)
        cg_emit_ldc_word(ctx->builder, 0);
    else if (bytes == 4)
        cg_emit_ldc_long(ctx->builder, 0);
    else
        sema_error(ctx, &at->tok, "a TOOL function's result must be one or two words");
}

/* Ledger PC-tool-rec.  After a TOOL call with a record result (more than two
 * words), the result is on the stack top, lowest address first (LongDivide:
 * quotient, then remainder).  A record value is the address of a stable copy
 * (PC-10), so move it into ~PCTOOLREC one long at a time (a long's low word
 * is on top) and push that address; the buffer is declared after emission,
 * as large as the largest such result. */
static void emit_tool_record_result(sema_ctx_t *ctx, const pc_symbol_t *sym) {
    if (!sym || !sym->is_tool || !sym->type || !is_record_byref(sym->type->return_type))
        return;
    int rsz = type_size(sym->type->return_type);
    if (rsz > ctx->toolrec_size)
        ctx->toolrec_size = rsz;
    char name[64];
    int k = 0;
    for (; k + 4 <= rsz; k += 4) {
        snprintf(name, sizeof(name), k ? "%s+%d" : "%s", PC_TOOLREC_NAME, k);
        cg_emit_store_global(ctx->builder, name, CG_TYPE_LONG);
    }
    if (k < rsz) {
        snprintf(name, sizeof(name), "%s+%d", PC_TOOLREC_NAME, k);
        cg_emit_store_global(ctx->builder, name, CG_TYPE_WORD);
    }
    cg_emit_addr_global(ctx->builder, PC_TOOLREC_NAME);
}

static void emit_expr(sema_ctx_t *ctx, pc_ast_t *expr) {
    if (!expr) return;

    switch (expr->kind) {
        case PC_AST_INT_LIT:
            if (expr->val.int_val >= -32768 && expr->val.int_val <= 32767)
                cg_emit_ldc_word(ctx->builder, (int16_t)expr->val.int_val);
            else
                cg_emit_ldc_long(ctx->builder, (int32_t)expr->val.int_val);
            break;

        case PC_AST_REAL_LIT:
            cg_emit_ldc_real(ctx->builder, expr->val.real_val);
            break;

        case PC_AST_CHAR_LIT:
            cg_emit_ldc_word(ctx->builder, (int16_t)expr->val.char_val);
            break;

        case PC_AST_BOOL_LIT:
            cg_emit_ldc_word(ctx->builder, expr->val.bool_val ? 1 : 0);
            break;

        case PC_AST_STRING_LIT: {
            int sid = cg_decl_string(ctx->builder, expr->val.str_val,
                                     (int)strlen(expr->val.str_val));
            cg_emit_load_string(ctx->builder, sid);
            break;
        }

        case PC_AST_NIL_LIT:
            cg_emit_ldc_long(ctx->builder, 0);
            break;

        case PC_AST_IDENT:
            if (expr->sym) {
                if (expr->sym->kind == PC_SYM_CONSTANT) {
                    if (expr->sym->type &&
                        expr->sym->type->kind == PC_TYPE_STRING &&
                        expr->sym->const_str) {
                        /* String const: register as a static string and
                         * push its address.  Without this, the const's
                         * "value" would be const_value=0 (unset for
                         * string consts) and `s := T` would BLKMOV from
                         * address $00:0000 — silent zero-page garbage. */
                        int sid = cg_decl_string(ctx->builder,
                                                 expr->sym->const_str,
                                                 (int)strlen(expr->sym->const_str));
                        cg_emit_load_string(ctx->builder, sid);
                    } else if (expr->sym->const_value < -32768 ||
                               expr->sym->const_value > 32767)
                        cg_emit_ldc_long(ctx->builder,
                                         (int32_t)expr->sym->const_value);
                    else
                        cg_emit_ldc_word(ctx->builder,
                                         (int16_t)expr->sym->const_value);
                } else if (expr->sym->kind == PC_SYM_ENUM_CONST) {
                    cg_emit_ldc_word(ctx->builder,
                                     (int16_t)expr->sym->const_value);
                } else if (expr->sym->kind == PC_SYM_VARIABLE &&
                           expr->sym->scope_level == 0) {
                    /* Aggregate types (SET, STRING, RECORD>4) travel by
                     * address.  cg_emit_load_global would read only 4
                     * bytes of CONTENT (and 2 for small records via
                     * pascal_to_cg_type), missing the rest.  Runtime
                     * helpers (~SCMP, ~CONCAT, ~BLKMOV, etc.) expect
                     * addresses.  Push the address via emit_lvalue_addr. */
                    if (is_addr_compound(expr->type)) {
                        emit_lvalue_addr(ctx, expr);
                    } else if (expr->type &&
                               expr->type->kind == PC_TYPE_PROCEDURE) {
                        /* Phase 6 — P6: proc-typed variable holds a
                         * 4-byte function address.  pascal_to_cg_type
                         * maps PROCEDURE to WORD to keep zero-arg-call
                         * `x := someFunc` clean, so explicitly load LONG
                         * here for IDENT-of-proc-var reads. */
                        cg_emit_load_global(ctx->builder, expr->name,
                                            CG_TYPE_LONG);
                    } else {
                        cg_emit_load_global(ctx->builder, expr->name,
                                            pascal_storage_cg_type(expr->type));
                        emit_storage_widen(ctx, expr->type);   /* PC-23 */
                    }
                } else if (expr->sym->kind == PC_SYM_VAR_PARAM &&
                           expr->sym->nesting_level > 0 &&
                           expr->sym->nesting_level < ctx->nesting_level &&
                           ctx->static_link_offset >= 0) {
                    /* Non-local VAR param: load address via static
                     * link chain, deref to get the param's value
                     * (which IS the caller's-var address).  For
                     * compound-type params (string/set) that's all —
                     * the address is the "value".  For scalars,
                     * one more deref to get the actual int/char/etc. */
                    emit_static_link_chain(ctx, expr->sym->nesting_level);
                    if (expr->sym->offset > 0) {
                        cg_emit_ldc_word(ctx->builder,
                                         (int16_t)expr->sym->offset);
                        cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_WORD);
                    }
                    cg_emit_load_indirect(ctx->builder, 0, CG_TYPE_LONG);
                    if (!is_addr_compound(expr->type)) {
                        cg_emit_load_indirect(ctx->builder, 0,
                                              pascal_storage_cg_type(expr->type));
                        emit_storage_widen(ctx, expr->type);   /* PC-23 */
                    }
                } else if (expr->sym->kind == PC_SYM_VAR_PARAM) {
                    /* VAR param: load the param value (= caller's-var
                     * address).  For scalars, one more deref to get the
                     * caller's value.  For compound types (string/set/
                     * record-byref) the address IS the "value". */
                    cg_emit_load_local(ctx->builder, expr->sym->offset,
                                       CG_TYPE_LONG);
                    if (!is_addr_compound(expr->type)) {
                        cg_emit_load_indirect(ctx->builder, 0,
                                              pascal_storage_cg_type(expr->type));
                        emit_storage_widen(ctx, expr->type);   /* PC-23 */
                    }
                } else if (expr->sym->nesting_level > 0 &&
                           expr->sym->nesting_level < ctx->nesting_level &&
                           ctx->static_link_offset >= 0) {
                    /* Non-local variable: load via static link chain.
                     * For compound types (string/set/record-byref) the
                     * address IS the "value" — skip the load_indirect. */
                    emit_static_link_chain(ctx, expr->sym->nesting_level);
                    if (expr->sym->offset > 0) {
                        cg_emit_ldc_word(ctx->builder,
                                         (int16_t)expr->sym->offset);
                        cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_WORD);
                    }
                    if (!is_addr_compound(expr->type)) {
                        cg_emit_load_indirect(ctx->builder, 0,
                                              pascal_storage_cg_type(expr->type));
                        emit_storage_widen(ctx, expr->type);   /* PC-23 */
                    }
                } else if (expr->sym->kind == PC_SYM_FIELD &&
                           ctx->with_record) {
                    /* WITH field: compute record base + field offset.
                     * For compound types (string/set/record-byref) the
                     * address IS the "value" — skip the load_indirect
                     * (matches the IDENT-of-string-var convention;
                     * runtime helpers expect addresses).
                     * WITH-multi: resolve_with_base picks the record
                     * that actually contains this field. */
                    emit_with_base_addr(ctx, expr->sym->name);   /* PC-11 */
                    if (expr->sym->field_offset > 0) {
                        cg_emit_ldc_word(ctx->builder,
                                         (int16_t)expr->sym->field_offset);
                        cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_LONG);
                    }
                    if (!is_addr_compound(expr->type)) {
                        cg_emit_load_indirect(ctx->builder, 0,
                                              pascal_storage_cg_type(expr->type));
                        emit_storage_widen(ctx, expr->type);   /* PC-23 */
                    }
                } else if (expr->sym->kind == PC_SYM_FUNCTION &&
                           expr->sym->name && ctx->current_func &&
                           name_eq_ci(expr->sym->name, ctx->current_func)) {
                    /* Reading function name = reading result variable.
                     * For record-byref returns the result slot IS the
                     * buffer; push its address (matches the convention
                     * used by emit_lvalue_addr for the same identifier).
                     *
                     * Ledger LOOPA-03: the identifier carries the function's
                     * PROCEDURE type, which maps to WORD, so a longint or
                     * real result was read back two bytes wide.  The slot
                     * holds the RESULT type. */
                    pc_type_t *rt = value_type(ctx, expr);
                    if (is_addr_compound(rt)) {
                        cg_emit_addr_local(ctx->builder, CG_DP_RESERVED);
                    } else {
                        cg_emit_load_local(ctx->builder, CG_DP_RESERVED,
                                           pascal_storage_cg_type(rt));
                        emit_storage_widen(ctx, rt);   /* PC-23 */
                    }
                } else if ((expr->sym->kind == PC_SYM_FUNCTION ||
                            expr->sym->kind == PC_SYM_PROCEDURE) &&
                           !(expr->sym->name && ctx->current_func &&
                             name_eq_ci(expr->sym->name, ctx->current_func))) {
                    /* Function/procedure name in expression context with no
                     * parens = zero-argument call (Pascal allows this).
                     * Try built-in dispatch first (for ioresult, random, etc.) */
                    pc_ast_t fake_call;
                    memset(&fake_call, 0, sizeof(fake_call));
                    fake_call.kind = PC_AST_CALL;
                    fake_call.child_count = 0;
                    fake_call.children = NULL;
                    if (!emit_builtin(ctx, &fake_call, expr->name)) {
                        /* Not a built-in: emit as regular call */
                        cg_type_t ret = CG_TYPE_VOID;
                        if (expr->sym->kind == PC_SYM_FUNCTION &&
                            expr->sym->type && expr->sym->type->return_type)
                            ret = pascal_to_cg_type(
                                expr->sym->type->return_type);
                        if (expr->sym->inline_asm) {
                            /* PC-inline: result space, then the bytes. */
                            emit_tool_result_space(ctx, expr, expr->sym);
                            cg_emit_asm(ctx->builder, expr->sym->inline_asm);
                        } else if (expr->sym->is_tool) {
                            emit_tool_result_space(ctx, expr, expr->sym);
                            cg_emit_tool_call(ctx->builder,
                                              expr->sym->tool_num,
                                              ret != CG_TYPE_VOID);
                            emit_tool_record_result(ctx, expr->sym);   /* PC-tool-rec */
                        } else {
                            cg_emit_call(ctx->builder, routine_name(expr->sym, expr->name), 0, ret);
                        }
                    }
                } else if (expr->sym->kind == PC_SYM_PARAM) {
                    /* Value parameter: lives on the stack above the saved
                     * DP and return address.  cg_emit_load_param emits
                     * stack-relative addressing (LDA off,S) computed
                     * from the param's user-area offset.  Without this
                     * the catch-all below would emit DP-relative
                     * (LDA <offset>) which silently reads the local
                     * frame instead of the param.
                     *
                     * Convert sym->offset (absolute DP offset, format
                     * `func_local_size + 4 + sl_size + poff`) into the
                     * relative param-area offset libcg's PC_LOP expects
                     * (which is `sl_size + poff`).  Subtract the
                     * func_local_size + 4 prefix. */
                    int rel_off = expr->sym->offset
                                - ctx->current_func_local_size - 4;
                    cg_emit_load_param(ctx->builder, rel_off,
                                       pascal_to_cg_type(expr->type));
                } else {
                    /* Compound locals (record-byref) live as a buffer at
                     * sym->offset; push their address rather than loading
                     * the first few bytes as a "value".  STRING/SET locals
                     * are also handled here when not caught above. */
                    if (is_addr_compound(expr->type)) {
                        cg_emit_addr_local(ctx->builder, expr->sym->offset);
                    } else if (expr->type &&
                               expr->type->kind == PC_TYPE_PROCEDURE) {
                        /* Phase 6 — P6: proc-typed local var holds a
                         * 4-byte function address.  See PC_SYM_VARIABLE
                         * scope-0 branch above for rationale on why
                         * pascal_to_cg_type stays at WORD. */
                        cg_emit_load_local(ctx->builder, expr->sym->offset,
                                           CG_TYPE_LONG);
                    } else {
                        cg_emit_load_local(ctx->builder, expr->sym->offset,
                                           pascal_storage_cg_type(expr->type));
                        emit_storage_widen(ctx, expr->type);   /* PC-23 */
                    }
                }
            } else {
                /* Ledger PC-02. `if (expr->sym)` had no else, so an identifier
                 * the symbol table never resolved emitted ZERO p-code -- and
                 * the compiler exited 0.
                 *
                 * The operand stack is then short by one for the rest of the
                 * expression, so the missing operand is silently supplied by
                 * whatever lies below the stack top -- in the caller's frame.
                 * Measured: `n := nosuchvar + 1` emitted
                 * `LDA #$0001 / PHA / PLA / CLC / ADC 1,S / STA 1,S / PLA / STA n`,
                 * a net stack effect of -2 bytes and an addend read from the
                 * caller.
                 *
                 * Raised here rather than in `parse_designator` because sema
                 * runs after the whole unit is parsed, so a forward-declared
                 * procedure or a `with` field resolved later is not a false
                 * positive. */
                char msg[160];
                snprintf(msg, sizeof(msg),
                         "undeclared identifier '%s'",
                         expr->name ? expr->name : "?");
                sema_error(ctx, &expr->tok, msg);
            }
            break;

        case PC_AST_UNARY:
            emit_expr(ctx, expr->left);
            if (expr->op == PC_TOK_MINUS) {
                cg_type_t neg_ct = pascal_to_cg_type(value_type(ctx, expr));   /* LOOPA-03 */
                pcode_t neg_op = cg_type_is_float(neg_ct) ? PC_NGR :
                                 cg_type_is_long_sized(neg_ct) ? PC_NGL : PC_NGI;
                cg_emit_unop(ctx->builder, neg_op, neg_ct);
            } else if (expr->op == PC_TOK_NOT) {
                if (expr->left && expr->left->type &&
                    expr->left->type->kind == PC_TYPE_BOOLEAN)
                    cg_emit_unop(ctx->builder, PC_NOT, CG_TYPE_WORD);
                else {
                    cg_type_t not_ct = pascal_to_cg_type(
                        expr->left ? expr->left->type : NULL);
                    cg_emit_unop(ctx->builder,
                        cg_type_is_long_sized(not_ct) ? PC_BTL : PC_BNT,
                        not_ct);
                }
            }
            break;

        case PC_AST_BINARY: {
            /* Watermark for set temporaries: set sub-expressions allocate
             * scratch buffers from a small pool that is otherwise only
             * reset at statement boundaries.  The set union/inter/diff path
             * below reclaims down to this mark so nested exprs like (a*b)+c
             * don't leak temps, exhaust the pool, and alias the result. */
            int set_temp_mark = ctx->set_temp_used;
            /* Compute common type for implicit widening */
            cg_type_t lct = pascal_to_cg_type(value_type(ctx, expr->left));    /* LOOPA-03 */
            cg_type_t rct = pascal_to_cg_type(value_type(ctx, expr->right));  /* LOOPA-03 */
            cg_type_t ct;
            if (cg_type_is_float(lct) || cg_type_is_float(rct))
                ct = CG_TYPE_EXTENDED;
            else if (cg_type_is_long_sized(lct) || cg_type_is_long_sized(rct))
                ct = CG_TYPE_LONG;
            else
                ct = lct;

            /* Ledger PC-07, second half. When either side is a STRING the
             * operands are ADDRESSES, and a CHAR operand must be promoted to a
             * one-character string rather than widened. This branch used to
             * fall through the widening path below, so `s = 'a'` converted the
             * char to LONG and handed ~SCMP a character code as an address.
             *
             * Decided BEFORE emitting, because the promotion replaces the
             * operand rather than converting it afterwards. Only one side can
             * be a char here (the other is the string), so the single ~CHRBUF
             * cannot be contended. */
            bool string_op =
                (expr->left && expr->left->type &&
                 expr->left->type->kind == PC_TYPE_STRING) ||
                (expr->right && expr->right->type &&
                 expr->right->type->kind == PC_TYPE_STRING);

            if (string_op) {
                if (!emit_char_as_string(ctx, expr->left))
                    emit_expr(ctx, expr->left);
                if (!emit_char_as_string(ctx, expr->right))
                    emit_expr(ctx, expr->right);
            } else {
                /* Emit operands with implicit widening */
                emit_expr(ctx, expr->left);
                if (lct != ct)
                    cg_emit_convert(ctx->builder, lct, ct);
                emit_expr(ctx, expr->right);
                if (rct != ct)
                    cg_emit_convert(ctx->builder, rct, ct);
            }

            /* String operations: concat (+) and comparison */
            if (string_op) {
                if (expr->op == PC_TOK_PLUS) {
                    /* String concatenation: s1 + s2
                     * Stack has two 4-byte string pointers (left, right).
                     * Call ~COPY on left to get result in static buf,
                     * then ~CONCAT right onto it. */
                    /* Swap: we need left as src for ~COPY, but stack is
                     * [left_ptr, right_ptr]. Reorder: pop right, save it,
                     * call ~COPY on left, then ~CONCAT right.
                     * Simpler: re-emit. Discard what we have and re-emit. */
                    /* Actually, stack already has [left_ptr(4), right_ptr(4)].
                     * We need: ~COPY(left, 1, 255) then ~CONCAT(result, right).
                     * The left ptr is at stack +4, right is at TOS.
                     * Let's just swap them: emit SWP won't work for 4-byte.
                     * Simplest fix: don't use the already-emitted operands.
                     * Instead, pop both and re-emit properly. */
                    /* Pop both 4-byte values (8 bytes) */
                    cg_emit_pop(ctx->builder, 8);
                    /* Re-emit left as source for ~COPY */
                    emit_expr(ctx, expr->left);
                    cg_emit_ldc_word(ctx->builder, 1);
                    cg_emit_ldc_word(ctx->builder, 255);
                    cg_emit_call(ctx->builder, "~COPY", 8, CG_TYPE_LONG);
                    /* Dup result ptr, push right addr, call ~CONCAT */
                    cg_emit_dup(ctx->builder, CG_TYPE_LONG);
                    emit_expr(ctx, expr->right);
                    cg_emit_call(ctx->builder, "~CONCAT", 8, CG_TYPE_VOID);
                    /* Result ptr remains on stack */
                    break;
                }
                /* String comparison: ~SCMP(addr1, addr2) returns word: -1/0/+1 */
                cg_emit_call(ctx->builder, "~SCMP", 8, CG_TYPE_WORD);
                cg_emit_ldc_word(ctx->builder, 0);
                pcode_t cmp = PC_EQU;
                switch (expr->op) {
                    case PC_TOK_EQ: cmp = PC_EQU; break;
                    case PC_TOK_NE: cmp = PC_NEQ; break;
                    case PC_TOK_LT: cmp = PC_LES; break;
                    case PC_TOK_GT: cmp = PC_GRT; break;
                    case PC_TOK_LE: cmp = PC_LEQ; break;
                    case PC_TOK_GE: cmp = PC_GEQ; break;
                    default:
                        sema_error(ctx, &expr->tok,
                                   "unsupported string operator");
                        break;
                }
                cg_emit_compare(ctx->builder, cmp, CG_TYPE_WORD);
                break;
            }

            /* Set operations: handled via runtime calls.
             * Both operands have already been emitted as 4-byte addresses
             * (set IDENT vars now push their address; set literals and
             * set-op temps already push their temp addresses).  The
             * runtime ~SET* functions take addresses. */
            if ((expr->left && expr->left->type &&
                 expr->left->type->kind == PC_TYPE_SET) ||
                (expr->right && expr->right->type &&
                 expr->right->type->kind == PC_TYPE_SET)) {
                switch (expr->op) {
                    case PC_TOK_PLUS:
                    case PC_TOK_STAR:
                    case PC_TOK_MINUS: {
                        /* Runtime does a |= b in-place, so we must copy left
                         * into a temp buffer first to avoid modifying the
                         * original variable. Pop already-emitted operands,
                         * copy left → result_temp, then call with 2 args.
                         *
                         * Temp discipline: the pre-emitted operands (popped
                         * just below) and each re-emitted operand allocate set
                         * temps that are dead once consumed. Reclaim down to
                         * the watermark — keeping only result_temp — so nested
                         * set expressions never exhaust the pool. The operands
                         * are re-emitted (recomputed) at each level, so freeing
                         * a child's result here is safe. */
                        cg_emit_pop(ctx->builder, 8);
                        ctx->set_temp_used = set_temp_mark;
                        int result_temp = alloc_set_temp(ctx);
                        /* Copy left → result_temp via ~BLKMOV */
                        cg_emit_addr_local(ctx->builder, result_temp);
                        emit_expr(ctx, expr->left);
                        cg_emit_block_move(ctx->builder, PC_SET_BYTES);
                        ctx->set_temp_used = set_temp_mark + PC_SET_BYTES;
                        /* Call runtime: a_addr=result_temp, b_addr=right */
                        cg_emit_addr_local(ctx->builder, result_temp);
                        emit_expr(ctx, expr->right);
                        const char *rt = (expr->op == PC_TOK_PLUS)  ? "~SETUNION" :
                                         (expr->op == PC_TOK_STAR)  ? "~SETINTER" :
                                         "~SETDIFF";
                        cg_emit_call(ctx->builder, rt, 8, CG_TYPE_VOID);
                        ctx->set_temp_used = set_temp_mark + PC_SET_BYTES;
                        /* Push result address for caller */
                        cg_emit_addr_local(ctx->builder, result_temp);
                        break;
                    }
                    case PC_TOK_EQ:
                        cg_emit_call(ctx->builder, "~SETEQ", 8, CG_TYPE_WORD);
                        break;
                    case PC_TOK_NE:
                        cg_emit_call(ctx->builder, "~SETEQ", 8, CG_TYPE_WORD);
                        cg_emit_unop(ctx->builder, PC_NOT, CG_TYPE_WORD);
                        break;
                    case PC_TOK_LE:
                        cg_emit_call(ctx->builder, "~SETSUBSET", 8, CG_TYPE_WORD);
                        break;
                    case PC_TOK_GE:
                        cg_emit_call(ctx->builder, "~SETSUPSET", 8, CG_TYPE_WORD);
                        break;
                    default:
                        sema_error(ctx, &expr->tok, "unsupported set operator");
                        break;
                }
                break;
            }

            switch (expr->op) {
                case PC_TOK_PLUS:
                case PC_TOK_MINUS:
                case PC_TOK_STAR:
                case PC_TOK_DIV:
                case PC_TOK_MOD:
                case PC_TOK_SHL:
                case PC_TOK_SHR:
                    cg_emit_binop(ctx->builder,
                        pascal_binop_pcode(expr->op, ct), ct);
                    break;
                case PC_TOK_SLASH:
                    cg_emit_binop(ctx->builder, PC_DVR, CG_TYPE_EXTENDED);
                    break;
                case PC_TOK_AND:
                    if (expr->left && expr->left->type &&
                        expr->left->type->kind == PC_TYPE_BOOLEAN)
                        cg_emit_binop(ctx->builder, PC_LND, CG_TYPE_WORD);
                    else
                        cg_emit_binop(ctx->builder,
                            cg_type_is_long_sized(ct) ? PC_BNL : PC_BAD, ct);
                    break;
                case PC_TOK_OR:
                    if (expr->left && expr->left->type &&
                        expr->left->type->kind == PC_TYPE_BOOLEAN)
                        cg_emit_binop(ctx->builder, PC_LOR, CG_TYPE_WORD);
                    else
                        cg_emit_binop(ctx->builder,
                            cg_type_is_long_sized(ct) ? PC_BOL : PC_BIO, ct);
                    break;
                case PC_TOK_XOR:
                    cg_emit_binop(ctx->builder,
                        cg_type_is_long_sized(ct) ? PC_BXL : PC_BXR, ct);
                    break;
                case PC_TOK_EQ:    cg_emit_compare(ctx->builder, PC_EQU, ct); break;
                case PC_TOK_NE:    cg_emit_compare(ctx->builder, PC_NEQ, ct); break;
                case PC_TOK_LT:    cg_emit_compare(ctx->builder, PC_LES, ct); break;
                case PC_TOK_GT:    cg_emit_compare(ctx->builder, PC_GRT, ct); break;
                case PC_TOK_LE:    cg_emit_compare(ctx->builder, PC_LEQ, ct); break;
                case PC_TOK_GE:    cg_emit_compare(ctx->builder, PC_GEQ, ct); break;
                default:
                    sema_error(ctx, &expr->tok, "unsupported binary operator");
                    break;
            }
            break;
        }

        case PC_AST_CALL: {
            const char *fname = expr->left ? expr->left->name : "?";
            pc_symbol_t *callee_sym = (expr->left) ? expr->left->sym : NULL;

            /* Check for built-in functions first (some built-ins like
             * sin/cos/sqrt have no symbol table entry) */
            if (fname && emit_builtin(ctx, expr, fname))
                break;

            /* Emit arguments with correct sizes */
            int arg_bytes = 0;
            pc_type_t *callee_type = callee_sym ? callee_sym->type : NULL;
            emit_tool_result_space(ctx, expr, callee_sym);   /* PC-tool-result */

            for (int i = 0; i < expr->child_count; i++) {
                bool is_var_param = callee_type &&
                                    i < callee_type->param_count &&
                                    callee_type->params[i].is_var;
                /* Procedural parameter: when the formal expects a
                 * procedure/function pointer, pass the named function's
                 * address rather than auto-calling it as a zero-arg call.
                 * Detected via the formal's type being PC_TYPE_PROCEDURE
                 * combined with the actual being an IDENT-of-FUNCTION/
                 * PROCEDURE.  Push 4-byte address (high:low). */
                bool is_proc_param = callee_type &&
                                     i < callee_type->param_count &&
                                     callee_type->params[i].type &&
                                     callee_type->params[i].type->kind ==
                                         PC_TYPE_PROCEDURE;
                if (is_var_param) {
                    /* VAR param: push address, not value */
                    check_var_arg(ctx, expr->children[i],
                                  callee_type->params[i].type, i + 1,
                                  fname);                       /* LOOPA-03 */
                    emit_lvalue_addr(ctx, expr->children[i]);
                    arg_bytes += 4;
                } else if (is_proc_param &&
                           expr->children[i] &&
                           expr->children[i]->kind == PC_AST_IDENT &&
                           expr->children[i]->sym &&
                           (expr->children[i]->sym->kind == PC_SYM_FUNCTION ||
                            expr->children[i]->sym->kind == PC_SYM_PROCEDURE)) {
                    /* A NESTED procedure (nesting_level >= 2) needs a static
                     * link to reach its parent's locals, but the procedural-
                     * value convention (~CALLIND) carries only a 4-byte code
                     * address with no link, so non-local accesses inside it
                     * would read garbage.  Diagnose rather than miscompile
                     * silently (top-level procs are fine). */
                    if (expr->children[i]->sym->nesting_level >= 2) {
                        sema_error(ctx, &expr->children[i]->tok,
                                   "passing a nested procedure as a procedural "
                                   "parameter is unsupported (no static link)");
                    }
                    /* Push 4-byte address of the named function. */
                    cg_emit_addr_global(ctx->builder,
                                        routine_name(expr->children[i]->sym, expr->children[i]->name));
                    arg_bytes += 4;
                } else {
                    emit_expr(ctx, expr->children[i]);
                    /* Ledger PC-10.  A record-returning callee copies its
                     * result into the single global ~RETBUF and returns that
                     * address, so two results live at once alias:
                     * `sum2(mk(1), mk(2))` passed two pointers to one buffer
                     * and read mk(2)'s value twice -- 4 where the source says
                     * 3.  Stabilise each such argument into a slot of THIS
                     * frame the moment it is produced, before the next call
                     * can overwrite the shared buffer.  A frame slot rather
                     * than a ring of global buffers: a ring fixes depth N and
                     * fails silently at N+1, which trades a reproducible
                     * defect for an intermittent one.
                     *
                     * The slot count is what pc_rr_walk measured -- the most
                     * results ever live together -- so exhausting it means the
                     * measurement disagrees with the emitter, which is a bug
                     * in this file rather than in the source being compiled.
                     * Say so instead of emitting an aliased argument. */
                    if (expr->children[i] &&
                        expr->children[i]->kind == PC_AST_CALL &&
                        is_record_byref(expr->children[i]->type)) {
                        int rsz = type_size(expr->children[i]->type);
                        if (ctx->rr_temp_slot > 0 &&
                            ctx->rr_temp_used + ctx->rr_temp_slot <= ctx->rr_temp_size) {
                            int slot = ctx->rr_temp_base + ctx->rr_temp_used;
                            ctx->rr_temp_used += ctx->rr_temp_slot;
                            /* slot+0..3 = pointer scratch, slot+4.. = the copy */
                            cg_emit_store_local(ctx->builder, slot, CG_TYPE_LONG);
                            cg_emit_addr_local(ctx->builder, slot + 4);   /* dst */
                            cg_emit_load_local(ctx->builder, slot, CG_TYPE_LONG);
                            cg_emit_block_move(ctx->builder, rsz);
                            cg_emit_addr_local(ctx->builder, slot + 4);
                        } else {
                            sema_error(ctx, NULL,
                                       "internal: no record-result slot for this "
                                       "argument (ledger PC-10)");
                        }
                    }
                    /* Ledger LOOPA-03: a scalar value argument is assigned
                     * to its formal, so it takes the FORMAL's width -- and
                     * is counted at that width, or the callee's frame and
                     * the caller's cleanup disagree.  Compound formals
                     * (strings, sets, records, arrays) travel by address and
                     * keep the actual's accounting. */
                    pc_type_t *formal = (callee_type &&
                                         i < callee_type->param_count)
                                        ? callee_type->params[i].type : NULL;
                    pc_type_t *actual = value_type(ctx, expr->children[i]);
                    check_value_arg(ctx, expr->children[i], formal, i + 1,
                                    fname);
                    if (is_widenable_scalar(formal) &&
                        (!actual || is_widenable_scalar(actual))) {
                        emit_assign_convert(ctx, formal, actual);
                        arg_bytes += cg_type_push_size(
                            pascal_to_cg_type(formal));
                    } else {
                        arg_bytes += cg_type_push_size(
                            pascal_to_cg_type(actual));
                    }
                }
            }

            /* Push static link for nested procedure calls.
             * The callee at nesting_level N needs a 4-byte pointer to
             * the frame at level N-1 (its lexical parent). */
            if (callee_sym && callee_sym->nesting_level >= 2) {
                int target = callee_sym->nesting_level - 1;
                if (ctx->nesting_level == target) {
                    /* Caller IS the parent: push our own DP */
                    cg_emit_addr_local(ctx->builder, 0);
                } else if (ctx->nesting_level > target &&
                           ctx->static_link_offset >= 0) {
                    /* Caller is deeper: chain up to the target level */
                    emit_static_link_chain(ctx, target);
                }
                arg_bytes += 4;
            }

            /* Ledger PC-inline.  INLINE: the arguments are pushed in
             * Pascal order over the result space (emit_tool_result_space,
             * above); the routine's bytes run here and leave the result
             * in that space, as a TOOL call does. */
            if (callee_sym && callee_sym->inline_asm) {
                cg_emit_asm(ctx->builder, callee_sym->inline_asm);
                break;
            }

            /* TOOL call: emit LDX #tool; JSL $E10000 */
            if (callee_sym && callee_sym->is_tool) {
                bool has_return = expr->type &&
                                  expr->type->kind != PC_TYPE_VOID;
                cg_emit_tool_call(ctx->builder, callee_sym->tool_num,
                                  has_return);
                emit_tool_record_result(ctx, callee_sym);   /* PC-tool-rec */
                break;
            }

            /* Ledger PC-sym-tool.  PRODOS ($20NN): the class-1 GS/OS
             * dispatch (JSL $E100A8 ; DC I2'$20NN' ; DC I4'<block>'), the
             * libcg emitter cciigs uses (C-GSOSCALL).  The one argument, the
             * parameter block's address, is already pushed.  It was a JSL to
             * the routine's name (FindFileGS GetSysPrefsGS undefined). */
            if (callee_sym && callee_sym->is_prodos) {
                cg_type_t ret = CG_TYPE_VOID;
                if (callee_sym->type && callee_sym->type->return_type)
                    ret = pascal_to_cg_type(callee_sym->type->return_type);
                if (expr->child_count != 1)
                    sema_error(ctx, &expr->tok, "a PRODOS (GS/OS) routine takes one "
                               "argument, its parameter block");
                cg_emit_gsos_call(ctx->builder, callee_sym->prodos_num,
                                  arg_bytes, ret);
                break;
            }

            /* Indirect call through a procedural parameter.  The callee
             * is a PARAM whose type is PC_TYPE_PROCEDURE — we don't have
             * a label name to JSL.  Convention (~CALLIND): args pushed
             * normally, then the 4-byte function pointer pushed last,
             * then JSL ~CALLIND which pulls the pointer and JMLs. */
            if (callee_sym && callee_sym->kind == PC_SYM_PARAM &&
                callee_sym->type &&
                callee_sym->type->kind == PC_TYPE_PROCEDURE) {
                /* Push the 4-byte pointer from the param slot. */
                int rel_off = callee_sym->offset
                            - ctx->current_func_local_size - 4;
                cg_emit_load_param(ctx->builder, rel_off, CG_TYPE_LONG);
                cg_type_t ret = CG_TYPE_VOID;
                if (callee_sym->type->return_type)
                    ret = pascal_to_cg_type(callee_sym->type->return_type);
                cg_emit_call_indirect(ctx->builder, arg_bytes, ret);
                break;
            }

            /* Phase 6 — P6: indirect call through a proc-typed VARIABLE
             * (not a param).  `var f: IntFun; ... f(x, y)` — load f's
             * 4-byte address from its storage (global or local) and
             * route through ~CALLIND.  Same convention as proc-typed
             * param indirect-call above. */
            if (callee_sym && callee_sym->kind == PC_SYM_VARIABLE &&
                callee_sym->type &&
                callee_sym->type->kind == PC_TYPE_PROCEDURE) {
                if (callee_sym->scope_level == 0) {
                    cg_emit_load_global(ctx->builder, fname, CG_TYPE_LONG);
                } else {
                    cg_emit_load_local(ctx->builder, callee_sym->offset,
                                       CG_TYPE_LONG);
                }
                cg_type_t ret = CG_TYPE_VOID;
                if (callee_sym->type->return_type)
                    ret = pascal_to_cg_type(callee_sym->type->return_type);
                cg_emit_call_indirect(ctx->builder, arg_bytes, ret);
                break;
            }

            /* Normal or EXTERN/PRODOS call.
             * Procedures have no return type (CG_TYPE_VOID); functions
             * use the return type from the symbol table. */
            cg_type_t ret = CG_TYPE_VOID;
            if (callee_sym && callee_sym->kind == PC_SYM_FUNCTION &&
                callee_sym->type && callee_sym->type->return_type)
                ret = pascal_to_cg_type(callee_sym->type->return_type);
            else if (callee_sym && callee_sym->kind == PC_SYM_FUNCTION)
                ret = pascal_to_cg_type(expr->type);
            cg_emit_call(ctx->builder, routine_name(callee_sym, fname), arg_bytes, ret);
            break;
        }

        case PC_AST_INDEX:
        case PC_AST_DEREF:
            /* Load value at computed address.  For compound-typed
             * subexpressions (string/set/record-byref) the "value" is
             * the buffer address itself (matches IDENT-of-string-var
             * convention) — pushing the address rather than dereferencing
             * lets runtime helpers (~WriteString, ~SCMP, ~CONCAT, etc.)
             * and BLKMOV-based assignments receive the right thing. */
            if (is_addr_compound(expr->type)) {
                emit_lvalue_addr(ctx, expr);
            } else {
                emit_lvalue_addr(ctx, expr);
                cg_emit_load_indirect(ctx->builder, 0,
                                      pascal_storage_cg_type(expr->type));
                emit_storage_widen(ctx, expr->type);   /* PC-23 */
            }
            break;

        case PC_AST_FIELD:
            /* APW pseudo-field: LONGWORD(expr).HiWord / .LoWord — the
               left side is a type-cast call (not an lvalue), so the
               regular record-field lvalue path won't work.  Handle
               specially: emit the 32-bit value and extract the
               requested half.  The parser emits either PC_AST_CALL
               (when the type name isn't in the symtab yet) or
               PC_AST_TYPE_CAST (ORCA extension; triggers when the
               type name resolved to a registered TYPE).  Both shapes
               get the same treatment. */
            if (expr->name &&
                (name_eq_ci(expr->name, "HiWord") ||
                 name_eq_ci(expr->name, "LoWord")) &&
                expr->left &&
                (expr->left->kind == PC_AST_CALL ||
                 expr->left->kind == PC_AST_TYPE_CAST)) {
                emit_expr(ctx, expr->left);
                /* Value is on the stack as a long.  Extract half. */
                if (name_eq_ci(expr->name, "HiWord")) {
                    cg_emit_ldc_word(ctx->builder, 16);
                    cg_emit_binop(ctx->builder, PC_SLR, CG_TYPE_LONG);
                }
                cg_emit_convert(ctx->builder, CG_TYPE_LONG, CG_TYPE_WORD);
                break;
            }
            /* Load value at computed address (normal record field).
             * For compound-typed fields (string/set/record-byref) the
             * "value" is the buffer address (same convention as
             * IDENT-of-string-var) — used for BLKMOV-based assignments
             * and runtime helpers that expect addresses. */
            if (is_addr_compound(expr->type)) {
                emit_lvalue_addr(ctx, expr);
            } else {
                emit_lvalue_addr(ctx, expr);
                cg_emit_load_indirect(ctx->builder, 0,
                                      pascal_storage_cg_type(expr->type));
                emit_storage_widen(ctx, expr->type);   /* PC-23 */
            }
            break;

        case PC_AST_ADDR_OF:
            emit_lvalue_addr(ctx, expr->left);
            break;

        case PC_AST_SET_CTOR: {
            /* Build 32-byte (256-bit) set bitmap from constant elements.
             * Each element sets bit N; ranges set bits lo..hi. */
            uint8_t bitmap[PC_SET_BYTES];
            memset(bitmap, 0, sizeof(bitmap));

            /* Phase 6 — P3 fix: helper resolves an element AST node to
             * its integer value, handling INT_LIT, CHAR_LIT, and
             * IDENT-of-constant (enum members, named constants).  Pre-
             * fix the IDENT case was missing: `set of enum` literals
             * like `s := [Mon, Wed]` silently produced an all-zero
             * bitmap because the enum members are PC_AST_IDENT nodes
             * with sym->kind == PC_SYM_ENUM_CONST or PC_SYM_CONSTANT,
             * and neither matched the INT_LIT/CHAR_LIT branches. */
            #define RESOLVE_ELEM_VAL(node, dst_var) do { \
                if ((node)->kind == PC_AST_INT_LIT) { \
                    dst_var = (int)(node)->val.int_val; \
                } else if ((node)->kind == PC_AST_CHAR_LIT) { \
                    dst_var = (node)->val.char_val; \
                } else if ((node)->kind == PC_AST_IDENT && (node)->sym && \
                           ((node)->sym->kind == PC_SYM_CONSTANT || \
                            (node)->sym->kind == PC_SYM_ENUM_CONST)) { \
                    dst_var = (int)(node)->sym->const_value; \
                } else { \
                    dst_var = -1; /* sentinel: unresolved */ \
                } \
            } while (0)

            /* Ledger PC-08. Elements that do not resolve to a compile-time
             * constant used to be SKIPPED, with no diagnostic -- `c := 'q';
             * s := [c];` produced an EMPTY set and `c in s` was false. The
             * constant elements still go into the bitmap below; the rest are
             * collected here and OR'd in at runtime by ~SETINCL after the
             * bitmap is stored. A single element is passed as lo = hi. */
            pc_ast_t *rt_lo[64], *rt_hi[64];
            int rt_count = 0;

            for (int i = 0; i < expr->child_count; i++) {
                pc_ast_t *elem = expr->children[i];
                if (!elem) continue;

                if (elem->kind == PC_AST_BINARY &&
                    elem->op == PC_TOK_DOTDOT) {
                    /* Range: lo..hi — lo/hi can be INT_LIT, CHAR_LIT,
                     * or IDENT-of-constant (e.g. `[Mon..Fri]`). */
                    int lo = -1, hi = -1;
                    if (elem->left)  RESOLVE_ELEM_VAL(elem->left,  lo);
                    if (elem->right) RESOLVE_ELEM_VAL(elem->right, hi);
                    if (lo < 0 || hi < 0) {
                        if (rt_count < 64 && elem->left && elem->right) {
                            rt_lo[rt_count] = elem->left;
                            rt_hi[rt_count] = elem->right;
                            rt_count++;
                        }
                        continue;
                    }
                    for (int b = lo; b <= hi && b < 256; b++)
                        if (b >= 0) bitmap[b / 8] |= (1 << (b % 8));
                } else {
                    int b = -1;
                    RESOLVE_ELEM_VAL(elem, b);
                    if (b >= 0 && b < 256) {
                        bitmap[b / 8] |= (1 << (b % 8));
                    } else if (rt_count < 64) {
                        rt_lo[rt_count] = elem;
                        rt_hi[rt_count] = elem;   /* single element: lo = hi */
                        rt_count++;
                    }
                }
            }
            #undef RESOLVE_ELEM_VAL

            /* Push the 32-byte bitmap as 16 words (little-endian) */
            for (int i = 0; i < PC_SET_BYTES; i += 2) {
                int16_t w = (int16_t)(bitmap[i] | (bitmap[i + 1] << 8));
                cg_emit_ldc_word(ctx->builder, w);
            }

            /* Store bitmap words into a set temp (stack is LIFO, pop in
             * reverse order: word[15] first → offset+30, down to word[0]) */
            int set_tmp = alloc_set_temp(ctx);
            for (int i = PC_SET_BYTES - 2; i >= 0; i -= 2)
                cg_emit_store_local(ctx->builder, set_tmp + i, CG_TYPE_WORD);

            /* Ledger PC-08: OR in the elements only known at runtime.
             * ~SETINCL(lo, hi, set_addr) -- args pushed in that order, 8 bytes,
             * modifies the buffer in place. */
            for (int i = 0; i < rt_count; i++) {
                emit_expr(ctx, rt_lo[i]);
                emit_expr(ctx, rt_hi[i]);
                cg_emit_addr_local(ctx->builder, set_tmp);
                cg_emit_call(ctx->builder, "~SETINCL", 8, CG_TYPE_VOID);
            }

            /* Push address of the temp as the set expression result */
            cg_emit_addr_local(ctx->builder, set_tmp);
            break;
        }

        case PC_AST_IN_EXPR: {
            /* x IN [elements]: for constant set constructors, generate
             * a chain of comparisons.  For set variables, emit runtime call. */
            pc_ast_t *set_expr = expr->right;
            if (set_expr && set_expr->kind == PC_AST_SET_CTOR &&
                set_expr->child_count > 0) {
                /* Constant set: x = e1 OR x = e2 OR ... */
                int end_label = cg_new_label(ctx->builder);
                int true_label = cg_new_label(ctx->builder);
                int false_label = cg_new_label(ctx->builder);

                int next_elem_label = -1;
                for (int i = 0; i < set_expr->child_count; i++) {
                    pc_ast_t *elem = set_expr->children[i];
                    if (!elem) continue;

                    /* Emit skip label from previous range check's fjp */
                    if (next_elem_label >= 0) {
                        cg_emit_label(ctx->builder, next_elem_label);
                        next_elem_label = -1;
                    }

                    if (elem->kind == PC_AST_BINARY &&
                        elem->op == PC_TOK_DOTDOT) {
                        /* Range: lo..hi — check x >= lo AND x <= hi */
                        emit_expr(ctx, expr->left);
                        emit_expr(ctx, elem->left);
                        cg_emit_compare(ctx->builder, PC_GEQ, CG_TYPE_WORD);
                        if (i + 1 < set_expr->child_count) {
                            next_elem_label = cg_new_label(ctx->builder);
                            cg_emit_fjp(ctx->builder, next_elem_label);
                        } else {
                            /* Last element: a lower-bound failure must fall
                             * through to the false-push (not skip past it to
                             * end_label, which would leave no result on the
                             * stack for e.g. `ch IN ['0'..'9']` below range). */
                            cg_emit_fjp(ctx->builder, false_label);
                        }
                        emit_expr(ctx, expr->left);
                        emit_expr(ctx, elem->right);
                        cg_emit_compare(ctx->builder, PC_LEQ, CG_TYPE_WORD);
                        cg_emit_tjp(ctx->builder, true_label);
                    } else {
                        /* Single value */
                        emit_expr(ctx, expr->left);
                        emit_expr(ctx, elem);
                        cg_emit_compare(ctx->builder, PC_EQU, CG_TYPE_WORD);
                        cg_emit_tjp(ctx->builder, true_label);
                    }
                }
                /* Emit any pending skip label from last range element */
                if (next_elem_label >= 0)
                    cg_emit_label(ctx->builder, next_elem_label);
                /* No match — push false */
                cg_emit_label(ctx->builder, false_label);
                cg_emit_ldc_word(ctx->builder, 0);
                cg_emit_ujp(ctx->builder, end_label);
                /* Match — push true */
                cg_emit_label(ctx->builder, true_label);
                cg_emit_ldc_word(ctx->builder, 1);
                cg_emit_label(ctx->builder, end_label);
            } else {
                /* General case: x IN set_variable.
                 * ~SETIN expects the set's ADDRESS (4 bytes).  After the
                 * IDENT-for-SET fix in emit_expr, set-typed identifiers
                 * push their address via emit_lvalue_addr; set literals
                 * push their temp addr; set-op results push their result
                 * temp addr.  emit_expr is correct for all three. */
                emit_expr(ctx, expr->left);   /* element (word) */
                emit_expr(ctx, expr->right);  /* set address (4 bytes) */
                cg_emit_call(ctx->builder, "~SETIN", 6, CG_TYPE_WORD);
            }
            break;
        }

        case PC_AST_TYPE_CAST:
            /* Type cast: typename(expr).  A compound target travels by address
             * (is_addr_compound), and a value conversion to one is meaningless,
             * so a cast of a variable to a compound type is the variable's
             * storage seen as that type. */
            if (is_addr_compound(expr->type) && is_variable_ref(expr->left)) {
                emit_lvalue_addr(ctx, expr);
                break;
            }
            emit_expr(ctx, expr->left);
            if (expr->left && expr->left->type && expr->type) {
                cg_type_t from = pascal_to_cg_type(expr->left->type);
                cg_type_t to = pascal_to_cg_type(expr->type);
                if (from != to)
                    cg_emit_convert(ctx->builder, from, to);
            }
            break;

        default:
            sema_error(ctx, &expr->tok, "unsupported expression kind");
            break;
    }
}

/*===========================================================================
 * Statement Emission
 *===========================================================================*/

static void emit_stmt(sema_ctx_t *ctx, pc_ast_t *stmt) {
    if (!stmt || stmt->kind == PC_AST_EMPTY) return;

    /* Reset set temp allocator per statement so temps are reused */
    ctx->set_temp_used = 0;

    switch (stmt->kind) {
        case PC_AST_ASSIGN: {
            /* target := value */
            check_assign_types(ctx, stmt);   /* Ledger PC-14 */
            if (stmt->left && stmt->left->kind == PC_AST_IDENT &&
                stmt->left->sym) {
                pc_symbol_t *sym = stmt->left->sym;

                /* Check if assigning to function result variable */
                if (sym->kind == PC_SYM_FUNCTION && ctx->current_func &&
                    name_eq_ci(sym->name, ctx->current_func)) {
                    /* Record-byref return: result slot holds the buffer.
                     * BLKMOV from the source's address into the result
                     * buffer at DP+CG_DP_RESERVED — store_local would only
                     * write the first 2-4 bytes of a multi-word record. */
                    if (is_record_byref(ctx->current_func_type)) {
                        cg_emit_addr_local(ctx->builder, CG_DP_RESERVED);
                        emit_expr(ctx, stmt->right);
                        cg_emit_block_move(ctx->builder,
                                           type_size(ctx->current_func_type));
                        break;
                    }
                    emit_expr(ctx, stmt->right);
                    emit_assign_convert(ctx, ctx->current_func_type,
                                        value_type(ctx, stmt->right)); /* LOOPA-03 */
                    emit_storage_narrow(ctx, ctx->current_func_type); /* PC-23 */
                    cg_emit_store_local(ctx->builder, CG_DP_RESERVED,
                                        pascal_storage_cg_type(ctx->current_func_type));
                    break;
                }

                /* Whole-record assignment (size > 4): block-copy.
                 * Small records still use the in-register path below. */
                if (is_record_byref(sym->type)) {
                    /* Push destination address first (deep on stack) */
                    if (sym->kind == PC_SYM_VARIABLE && sym->scope_level == 0)
                        cg_emit_addr_global(ctx->builder, stmt->left->name);
                    else if (sym->kind == PC_SYM_VAR_PARAM)
                        cg_emit_load_local(ctx->builder, sym->offset,
                                           CG_TYPE_LONG);
                    else if (sym->kind == PC_SYM_FIELD && ctx->with_record) {
                        emit_with_base_addr(ctx, sym->name);   /* PC-11 */
                        if (sym->field_offset > 0) {
                            cg_emit_ldc_word(ctx->builder,
                                             (int16_t)sym->field_offset);
                            cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_LONG);
                        }
                    } else if (sym->kind == PC_SYM_PARAM) {
                        /* Compound VALUE parameter: the slot holds a pointer to
                         * the full-size local copy made in the prologue.  Load
                         * that pointer as the BLKMOV destination (writing to the
                         * local copy, with value semantics), not the slot's own
                         * address. */
                        int rel_off = sym->offset - ctx->current_func_local_size - 4;
                        cg_emit_load_param(ctx->builder, rel_off, CG_TYPE_LONG);
                    } else
                        cg_emit_addr_local(ctx->builder, sym->offset);
                    /* Push source address second (shallow on stack) */
                    emit_expr(ctx, stmt->right);
                    emit_string_assign(ctx, sym->type);     /* PC-12 */
                    break;
                }

                /* Set assignment: block-copy 32 bytes via ~BLKMOV */
                if (sym->type && sym->type->kind == PC_TYPE_SET) {
                    /* Push destination address first (deep on stack) */
                    if (sym->kind == PC_SYM_VARIABLE && sym->scope_level == 0)
                        cg_emit_addr_global(ctx->builder, stmt->left->name);
                    else if (sym->kind == PC_SYM_VAR_PARAM)
                        cg_emit_load_local(ctx->builder, sym->offset,
                                           CG_TYPE_LONG);
                    else if (sym->kind == PC_SYM_FIELD && ctx->with_record) {
                        /* WITH-injected field: dst = record-base + field offset */
                        emit_with_base_addr(ctx, sym->name);   /* PC-11 */
                        if (sym->field_offset > 0) {
                            cg_emit_ldc_word(ctx->builder,
                                             (int16_t)sym->field_offset);
                            cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_LONG);
                        }
                    } else if (sym->kind == PC_SYM_PARAM) {
                        /* Compound VALUE parameter: the slot holds a pointer to
                         * the full-size local copy made in the prologue.  Load
                         * that pointer as the BLKMOV destination (writing to the
                         * local copy, with value semantics), not the slot's own
                         * address. */
                        int rel_off = sym->offset - ctx->current_func_local_size - 4;
                        cg_emit_load_param(ctx->builder, rel_off, CG_TYPE_LONG);
                    } else
                        cg_emit_addr_local(ctx->builder, sym->offset);
                    /* Push source address second (shallow on stack) */
                    emit_expr(ctx, stmt->right);
                    cg_emit_block_move(ctx->builder, PC_SET_BYTES);
                    break;
                }

                /* String assignment: block-copy length-prefixed content */
                if (sym->type && sym->type->kind == PC_TYPE_STRING) {
                    /* Push destination address first (deep on stack) */
                    if (sym->kind == PC_SYM_VARIABLE && sym->scope_level == 0)
                        cg_emit_addr_global(ctx->builder, stmt->left->name);
                    else if (sym->kind == PC_SYM_VAR_PARAM)
                        cg_emit_load_local(ctx->builder, sym->offset,
                                           CG_TYPE_LONG);
                    else if (sym->kind == PC_SYM_FIELD && ctx->with_record) {
                        /* WITH-injected field: dst = record-base + field offset */
                        emit_with_base_addr(ctx, sym->name);   /* PC-11 */
                        if (sym->field_offset > 0) {
                            cg_emit_ldc_word(ctx->builder,
                                             (int16_t)sym->field_offset);
                            cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_LONG);
                        }
                    } else if (sym->kind == PC_SYM_PARAM) {
                        /* Compound VALUE parameter: the slot holds a pointer to
                         * the full-size local copy made in the prologue.  Load
                         * that pointer as the BLKMOV destination (writing to the
                         * local copy, with value semantics), not the slot's own
                         * address. */
                        int rel_off = sym->offset - ctx->current_func_local_size - 4;
                        cg_emit_load_param(ctx->builder, rel_off, CG_TYPE_LONG);
                    } else
                        cg_emit_addr_local(ctx->builder, sym->offset);
                    /* Push source address second (shallow on stack) */
                    /* Ledger PC-07: a CHAR source is promoted to a
                     * one-character string; otherwise its 2-byte value
                     * would be block-moved as if it were an address. */
                    if (!emit_char_as_string(ctx, stmt->right))
                        emit_expr(ctx, stmt->right);
                    emit_string_assign(ctx, sym->type);     /* PC-12 */
                    break;
                }

                /* Phase 6 — P6: proc-typed variable receives function
                 * address.  `f := add` where f is `var f: IntFun` and
                 * add is a PC_SYM_FUNCTION must push the 4-byte address
                 * of add, NOT auto-call add (which would happen if we
                 * fell through to the normal IDENT-of-FUNCTION path
                 * that does zero-arg call).  Detect and short-circuit. */
                if (sym->type && sym->type->kind == PC_TYPE_PROCEDURE &&
                    stmt->right &&
                    stmt->right->kind == PC_AST_IDENT &&
                    stmt->right->sym &&
                    (stmt->right->sym->kind == PC_SYM_FUNCTION ||
                     stmt->right->sym->kind == PC_SYM_PROCEDURE)) {
                    if (sym->kind == PC_SYM_VARIABLE && sym->scope_level == 0) {
                        cg_emit_addr_global(ctx->builder, stmt->right->name);
                        cg_emit_store_global(ctx->builder, stmt->left->name,
                                             CG_TYPE_LONG);
                    } else {
                        cg_emit_addr_global(ctx->builder, stmt->right->name);
                        cg_emit_store_local(ctx->builder, sym->offset,
                                            CG_TYPE_LONG);
                    }
                    break;
                }

                /* Normal variable assignment */
                /* PC-23: the slot's storage type -- a value parameter's is
                 * its compute type -- so a double narrows on the way in. */
                cg_type_t dst_ct = sym->kind == PC_SYM_PARAM
                                   ? pascal_to_cg_type(sym->type)
                                   : pascal_storage_cg_type(sym->type);
                /* LOOPA-03: what the right-hand side actually pushes, not the
                 * parser's left-operand type for a mixed binary expression. */
                cg_type_t src_ct = pascal_to_cg_type(
                    value_type(ctx, stmt->right));
                /* Only convert when types are in different size classes
                 * (e.g., word→long, int→float). Same-class types (both
                 * word-sized) need no conversion on 65816. */
                bool need_convert = (src_ct != dst_ct) &&
                    !(cg_type_is_word_sized(src_ct) && cg_type_is_word_sized(dst_ct));
                if (sym->kind == PC_SYM_VARIABLE && sym->scope_level == 0) {
                    emit_expr(ctx, stmt->right);
                    if (need_convert)
                        cg_emit_convert(ctx->builder, src_ct, dst_ct);
                    cg_emit_store_global(ctx->builder, stmt->left->name,
                                         dst_ct);
                } else if (sym->kind == PC_SYM_VAR_PARAM &&
                           sym->nesting_level > 0 &&
                           sym->nesting_level < ctx->nesting_level &&
                           ctx->static_link_offset >= 0) {
                    /* Non-local VAR param: load address via SL chain, deref */
                    emit_static_link_chain(ctx, sym->nesting_level);
                    if (sym->offset > 0) {
                        cg_emit_ldc_word(ctx->builder,
                                         (int16_t)sym->offset);
                        cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_WORD);
                    }
                    cg_emit_load_indirect(ctx->builder, 0, CG_TYPE_LONG);
                    emit_expr(ctx, stmt->right);
                    if (need_convert)
                        cg_emit_convert(ctx->builder, src_ct, dst_ct);
                    cg_emit_store_indirect(ctx->builder, dst_ct);
                } else if (sym->kind == PC_SYM_VAR_PARAM) {
                    /* VAR param: store indirect */
                    cg_emit_load_local(ctx->builder, sym->offset,
                                       CG_TYPE_LONG);
                    emit_expr(ctx, stmt->right);
                    if (need_convert)
                        cg_emit_convert(ctx->builder, src_ct, dst_ct);
                    cg_emit_store_indirect(ctx->builder, dst_ct);
                } else if (sym->nesting_level > 0 &&
                           sym->nesting_level < ctx->nesting_level &&
                           ctx->static_link_offset >= 0) {
                    /* Non-local variable: store via static link chain */
                    emit_static_link_chain(ctx, sym->nesting_level);
                    if (sym->offset > 0) {
                        cg_emit_ldc_word(ctx->builder,
                                         (int16_t)sym->offset);
                        cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_WORD);
                    }
                    emit_expr(ctx, stmt->right);
                    if (need_convert)
                        cg_emit_convert(ctx->builder, src_ct, dst_ct);
                    cg_emit_store_indirect(ctx->builder, dst_ct);
                } else if (sym->kind == PC_SYM_FIELD && ctx->with_record) {
                    /* WITH field: store via record base + field offset */
                    emit_with_base_addr(ctx, sym->name);   /* PC-11 */
                    if (sym->field_offset > 0) {
                        cg_emit_ldc_word(ctx->builder,
                                         (int16_t)sym->field_offset);
                        cg_emit_binop(ctx->builder, PC_ADI, CG_TYPE_LONG);
                    }
                    emit_expr(ctx, stmt->right);
                    if (need_convert)
                        cg_emit_convert(ctx->builder, src_ct, dst_ct);
                    cg_emit_store_indirect(ctx->builder, dst_ct);
                } else {
                    emit_expr(ctx, stmt->right);
                    if (need_convert)
                        cg_emit_convert(ctx->builder, src_ct, dst_ct);
                    cg_emit_store_local(ctx->builder, sym->offset, dst_ct);
                }
            } else {
                /* Complex lvalue (array, record field, deref) */
                pc_type_t *ltype = stmt->left ? stmt->left->type : NULL;
                if (ltype && ltype->kind == PC_TYPE_STRING) {
                    /* String: bounded copy — dst first (deep), src second (shallow) */
                    emit_lvalue_addr(ctx, stmt->left);  /* dst address */
                    emit_expr(ctx, stmt->right);        /* src address */
                    emit_string_assign(ctx, ltype);     /* PC-12 */
                } else if (ltype && ltype->kind == PC_TYPE_SET) {
                    /* Set: block-copy — dst first (deep), src second (shallow) */
                    emit_lvalue_addr(ctx, stmt->left);  /* dst address */
                    emit_expr(ctx, stmt->right);        /* src address */
                    cg_emit_block_move(ctx->builder, PC_SET_BYTES);
                } else if (is_record_byref(ltype)) {
                    /* Record-byref: block-copy — dst deep, src shallow. */
                    emit_lvalue_addr(ctx, stmt->left);
                    emit_expr(ctx, stmt->right);
                    cg_emit_block_move(ctx->builder, type_size(ltype));
                } else {
                    /* Ledger LOOPA-03: record field, array element and
                     * pointer dereference stores never converted, so
                     * `a.sum := 5` on a longint field pushed two bytes and
                     * the store took its address from the wrong slots. */
                    emit_lvalue_addr(ctx, stmt->left);
                    emit_expr(ctx, stmt->right);
                    emit_assign_convert(ctx, ltype,
                                        value_type(ctx, stmt->right));
                    emit_storage_narrow(ctx, ltype);   /* PC-23 */
                    cg_emit_store_indirect(ctx->builder,
                        pascal_storage_cg_type(ltype));
                }
            }
            break;
        }

        case PC_AST_COMPOUND:
            for (int i = 0; i < stmt->child_count; i++)
                emit_stmt(ctx, stmt->children[i]);
            break;

        case PC_AST_IF: {
            int else_label = cg_new_label(ctx->builder);
            int end_label = cg_new_label(ctx->builder);

            emit_expr(ctx, stmt->cond);
            cg_emit_fjp(ctx->builder, stmt->else_part ? else_label : end_label);
            emit_stmt(ctx, stmt->body);

            if (stmt->else_part) {
                cg_emit_ujp(ctx->builder, end_label);
                cg_emit_label(ctx->builder, else_label);
                emit_stmt(ctx, stmt->else_part);
            }
            cg_emit_label(ctx->builder, end_label);
            break;
        }

        case PC_AST_WHILE: {
            int top_label = cg_new_label(ctx->builder);
            int end_label = cg_new_label(ctx->builder);

            cg_emit_label(ctx->builder, top_label);
            emit_expr(ctx, stmt->cond);
            cg_emit_fjp(ctx->builder, end_label);
            emit_stmt(ctx, stmt->body);
            cg_emit_ujp(ctx->builder, top_label);
            cg_emit_label(ctx->builder, end_label);
            break;
        }

        case PC_AST_REPEAT: {
            int top_label = cg_new_label(ctx->builder);
            cg_emit_label(ctx->builder, top_label);
            emit_stmt(ctx, stmt->body);
            emit_expr(ctx, stmt->cond);
            /* REPEAT..UNTIL: loop while condition is FALSE */
            cg_emit_fjp(ctx->builder, top_label);
            break;
        }

        case PC_AST_FOR: {
            /* FOR v := init TO/DOWNTO limit DO body */
            int top_label = cg_new_label(ctx->builder);
            int end_label = cg_new_label(ctx->builder);
            bool is_global_var = stmt->sym &&
                                 stmt->sym->kind == PC_SYM_VARIABLE &&
                                 stmt->sym->scope_level == 0;
            cg_type_t for_ct = pascal_to_cg_type(
                stmt->sym ? stmt->sym->type : NULL);
            bool for_long = cg_type_is_long_sized(for_ct);
            /* Ledger LOOPA-03: ISO 7185 6.8.3.9 requires both bounds to be
             * assignment-compatible with the control variable, and they are
             * stored and compared at ITS width.  `for l := k to -1` with
             * l : longint and k : integer stored a word into a long, and
             * summing l over k = -3 gave $0002FFFA where the answer is -6. */
            pc_type_t *for_type = stmt->sym ? stmt->sym->type : NULL;

            /* v := init */
            emit_expr(ctx, stmt->init);
            emit_assign_convert(ctx, for_type, value_type(ctx, stmt->init));
            if (stmt->sym) {
                if (is_global_var)
                    cg_emit_store_global(ctx->builder, stmt->name,
                                         for_ct);
                else
                    cg_emit_store_local(ctx->builder, stmt->sym->offset,
                                        for_ct);
            }

            /* ISO 7185: the limit is evaluated exactly ONCE, before the
             * loop runs.  Re-emitting stmt->limit at the top of the loop
             * (as this code used to) re-evaluates it every iteration —
             * wrong when the limit has side effects (a function call) or
             * is a variable mutated inside the body.  Hoist it into a
             * hidden frame local (bump-allocated from the reserved
             * FOR-temp region; freed on exit for sibling/nested reuse) and
             * compare against that local each iteration.  If the region is
             * exhausted (should not happen — it is sized to the FOR count),
             * fall back to the old re-emit so codegen stays correct. */
            int for_saved_temp = ctx->for_temp_used;
            int limit_slot = -1;
            if (stmt->limit &&
                ctx->for_temp_used + PC_FOR_TEMP_SIZE <= ctx->for_temp_size) {
                limit_slot = ctx->for_temp_base + ctx->for_temp_used;
                ctx->for_temp_used += PC_FOR_TEMP_SIZE;
                emit_expr(ctx, stmt->limit);
                emit_assign_convert(ctx, for_type, value_type(ctx, stmt->limit));
                cg_emit_store_local(ctx->builder, limit_slot, for_ct);
            }

            /* Loop top: check condition */
            cg_emit_label(ctx->builder, top_label);
            if (stmt->sym) {
                if (is_global_var)
                    cg_emit_load_global(ctx->builder, stmt->name,
                                        for_ct);
                else
                    cg_emit_load_local(ctx->builder, stmt->sym->offset,
                                       for_ct);
            }
            if (limit_slot >= 0) {
                cg_emit_load_local(ctx->builder, limit_slot, for_ct);
            } else {
                emit_expr(ctx, stmt->limit);
                emit_assign_convert(ctx, for_type, value_type(ctx, stmt->limit));
            }
            if (stmt->for_downto)
                cg_emit_compare(ctx->builder, PC_GEQ, for_ct);
            else
                cg_emit_compare(ctx->builder, PC_LEQ, for_ct);
            cg_emit_fjp(ctx->builder, end_label);

            /* Body */
            emit_stmt(ctx, stmt->body);

            /* Ledger PC-04: exit BEFORE incrementing when the control variable
             * has reached the limit.
             *
             * The loop was emitted as `v <= limit ? body : exit; v := v + 1`
             * with a plain PC_ADI and no overflow guard, so at v = 32767 the
             * increment wrapped to -32768, which still satisfies `v <= 32767`:
             * `for i := 32760 to 32767 do ...` never terminated (the simulator
             * hit its 5 M-cycle limit). `downto` had the mirror at -32768.
             *
             * This is the standard test-at-bottom shape. `v <> limit` is
             * emitted rather than `v = limit` because only `fjp` is needed:
             * when v equals the limit the comparison is false and the jump to
             * end_label is taken, which is exactly the last iteration.
             *
             * The limit is re-read from the hoisted temp, so ISO 7185's
             * "evaluated exactly once" still holds. Without a temp the fallback
             * re-emits `stmt->limit`, which the top-of-loop test above already
             * does every iteration -- no new evaluation is introduced. */
            if (stmt->sym) {
                if (is_global_var)
                    cg_emit_load_global(ctx->builder, stmt->name, for_ct);
                else
                    cg_emit_load_local(ctx->builder, stmt->sym->offset, for_ct);
                if (limit_slot >= 0) {
                    cg_emit_load_local(ctx->builder, limit_slot, for_ct);
                } else {
                    emit_expr(ctx, stmt->limit);
                    emit_assign_convert(ctx, for_type,
                                        value_type(ctx, stmt->limit));
                }
                cg_emit_compare(ctx->builder, PC_NEQ, for_ct);
                cg_emit_fjp(ctx->builder, end_label);
            }

            /* Increment/decrement */
            if (stmt->sym) {
                if (is_global_var)
                    cg_emit_load_global(ctx->builder, stmt->name,
                                        for_ct);
                else
                    cg_emit_load_local(ctx->builder, stmt->sym->offset,
                                       for_ct);
                if (for_long)
                    cg_emit_ldc_long(ctx->builder, 1);
                else
                    cg_emit_ldc_word(ctx->builder, 1);
                if (stmt->for_downto)
                    cg_emit_binop(ctx->builder,
                                  for_long ? PC_SBL : PC_SBI, for_ct);
                else
                    cg_emit_binop(ctx->builder,
                                  for_long ? PC_ADL : PC_ADI, for_ct);
                if (is_global_var)
                    cg_emit_store_global(ctx->builder, stmt->name,
                                         for_ct);
                else
                    cg_emit_store_local(ctx->builder, stmt->sym->offset,
                                        for_ct);
            }
            cg_emit_ujp(ctx->builder, top_label);
            cg_emit_label(ctx->builder, end_label);
            /* Release the hidden limit temp for reuse by sibling FORs. */
            ctx->for_temp_used = for_saved_temp;
            break;
        }

        case PC_AST_CASE: {
            /* CASE expr OF arm1; arm2; ... [OTHERWISE stmt] END */
            int end_label = cg_new_label(ctx->builder);

            emit_expr(ctx, stmt->left);

            /* Determine selector type for correct dup/compare/pop width */
            cg_type_t sel_type = CG_TYPE_WORD;
            /* Ledger LOOPA-03: the selector's width is what it PUSHES, and
             * each label is compared at that width, so an integer label
             * against a longint selector is widened first.  It used to be
             * compared as a long against a two-byte push, and
             * `case l of 3: ...` with l = 3 matched nothing. */
            pc_type_t *sel_pt = value_type(ctx, stmt->left);
            if (sel_pt)
                sel_type = pascal_to_cg_type(sel_pt);
            if (sel_type == CG_TYPE_BYTE || sel_type == CG_TYPE_UBYTE)
                sel_type = CG_TYPE_WORD;  /* integer promotion */
            int sel_push = cg_type_push_size(sel_type);

            /* For each arm: compare and branch */
            int *arm_labels = calloc(stmt->child_count, sizeof(int));
            int *skip_labels = calloc(stmt->child_count, sizeof(int));
            if (!arm_labels || !skip_labels) {
                free(arm_labels); free(skip_labels); return;
            }

            for (int i = 0; i < stmt->child_count; i++) {
                arm_labels[i] = cg_new_label(ctx->builder);
                skip_labels[i] = cg_new_label(ctx->builder);
            }

            for (int i = 0; i < stmt->child_count; i++) {
                pc_ast_t *arm = stmt->children[i];
                if (!arm || arm->kind != PC_AST_CASE_ARM) continue;

                /* Check each case value in the arm */
                for (int j = 0; j < arm->child_count; j++) {
                    pc_ast_t *cv = arm->children[j];
                    if (cv && cv->kind == PC_AST_BINARY &&
                        cv->op == PC_TOK_DOTDOT) {
                        /* Range: lo..hi — check selector >= lo AND <= hi */
                        int range_skip = cg_new_label(ctx->builder);
                        cg_emit_dup(ctx->builder, sel_type);
                        emit_expr(ctx, cv->left);
                        emit_assign_convert(ctx, sel_pt,
                                            value_type(ctx, cv->left));
                        cg_emit_compare(ctx->builder, PC_GEQ, sel_type);
                        cg_emit_fjp(ctx->builder, range_skip);
                        cg_emit_dup(ctx->builder, sel_type);
                        emit_expr(ctx, cv->right);
                        emit_assign_convert(ctx, sel_pt,
                                            value_type(ctx, cv->right));
                        cg_emit_compare(ctx->builder, PC_LEQ, sel_type);
                        cg_emit_tjp(ctx->builder, arm_labels[i]);
                        cg_emit_label(ctx->builder, range_skip);
                    } else {
                        cg_emit_dup(ctx->builder, sel_type);
                        emit_expr(ctx, cv);
                        emit_assign_convert(ctx, sel_pt, value_type(ctx, cv));
                        cg_emit_compare(ctx->builder, PC_EQU, sel_type);
                        cg_emit_tjp(ctx->builder, arm_labels[i]);
                    }
                }
                cg_emit_ujp(ctx->builder, skip_labels[i]);

                cg_emit_label(ctx->builder, arm_labels[i]);
                cg_emit_pop(ctx->builder, sel_push);
                emit_stmt(ctx, arm->body);
                cg_emit_ujp(ctx->builder, end_label);
                cg_emit_label(ctx->builder, skip_labels[i]);
            }

            /* OTHERWISE */
            if (stmt->else_part) {
                cg_emit_pop(ctx->builder, sel_push);
                emit_stmt(ctx, stmt->else_part->body);
            } else {
                cg_emit_pop(ctx->builder, sel_push);
            }

            cg_emit_label(ctx->builder, end_label);
            free(arm_labels);
            free(skip_labels);
            break;
        }

        case PC_AST_WITH: {
            /* WITH rec1[, rec2[, ...]] DO stmt: field names resolve to
             * the innermost record that contains them.  Push all
             * designators (left = first, children[] = extras) onto the
             * with_stack so resolve_with_base() can walk it. */
            pc_ast_t *prev_with = ctx->with_record;
            int saved_depth = ctx->with_stack_depth;
            int saved_with_temp = ctx->with_temp_used;
            /* Push first designator */
            if (stmt->left && ctx->with_stack_depth < PC_WITH_STACK_MAX) {
                ctx->with_stack[ctx->with_stack_depth++] = stmt->left;
            }
            /* Push extras (Phase 7 P2 — WITH-multi) */
            for (int i = 0; i < stmt->child_count; i++) {
                if (ctx->with_stack_depth >= PC_WITH_STACK_MAX) break;
                ctx->with_stack[ctx->with_stack_depth++] = stmt->children[i];
            }
            /* Ledger PC-11: evaluate each designator ONCE, here, into a hidden
             * 4-byte frame local.  ISO 7185 requires it, and without it a
             * designator with a side effect -- or one that depends on a
             * variable the body assigns, like `with arr[i]` -- was re-executed
             * at every field access. */
            for (int i = saved_depth; i < ctx->with_stack_depth; i++) {
                ctx->with_slot[i] = -1;
                if (ctx->with_temp_used + 4 > ctx->with_temp_size) continue;
                int slot = ctx->with_temp_base + ctx->with_temp_used;
                ctx->with_temp_used += 4;
                emit_lvalue_addr(ctx, ctx->with_stack[i]);
                cg_emit_store_local(ctx->builder, slot, CG_TYPE_LONG);
                ctx->with_slot[i] = slot;
            }
            /* Update the convenience pointer to the innermost (= top) */
            if (ctx->with_stack_depth > 0)
                ctx->with_record = ctx->with_stack[ctx->with_stack_depth - 1];
            emit_stmt(ctx, stmt->body);
            ctx->with_stack_depth = saved_depth;
            ctx->with_temp_used = saved_with_temp;      /* PC-11 */
            ctx->with_record = prev_with;
            break;
        }

        case PC_AST_GOTO:
            if (stmt->name) {
                int lbl = get_or_create_label(ctx, stmt->name);
                cg_emit_ujp(ctx->builder, lbl);
            }
            break;

        case PC_AST_PROC_CALL:
            /* Procedure call (discard any return value) */
            if (stmt->left && stmt->left->kind == PC_AST_CALL) {
                emit_expr(ctx, stmt->left);
                /* Pop return value if function called as procedure */
                if (stmt->left->type &&
                    stmt->left->type->kind != PC_TYPE_VOID) {
                    cg_emit_pop(ctx->builder,
                        cg_type_push_size(pascal_to_cg_type(stmt->left->type)));
                }
            }
            break;

        case PC_AST_LABEL_DECL:
            if (stmt->name) {
                int lbl = get_or_create_label(ctx, stmt->name);
                cg_emit_label(ctx->builder, lbl);
            }
            emit_stmt(ctx, stmt->body);
            break;

        default:
            break;
    }
}

/*===========================================================================
 * Declaration Processing
 *===========================================================================*/

/* Recursively walk a block and set nesting_level on every PROC_DECL/
 * FUNC_DECL symbol it reaches.  Done once up-front (from emit_program)
 * so that any call site can resolve its callee's static-link
 * requirements regardless of emission order, including calls from a
 * parent body to a not-yet-emitted nested child. */
/* Ledger PC-nested-names.  Pascal scopes a nested routine's name to its parent; the object
 * file does not.  Teach's uMenu nests a `HitOne` in DoFindDLog and another in DoReplaceDLog;
 * both were emitted as segment HitOne, and asmiigs refused the second ("duplicate segment
 * name").  Every routine declared at the outermost level keeps its name (it may be called
 * from other units).  A nested routine keeps its name unless another routine already has it
 * (letter case aside); then it is emitted as NAME~2, NAME~3 ..., `~` being the character the
 * runtime's own names use.  The names are fixed before any code is emitted, so a call
 * emitted before its callee's body uses the same name. */
typedef struct { const char **v; int n, cap; } pc_names_t;

static bool names_has(const pc_names_t *ns, const char *s) {
    for (int i = 0; i < ns->n; i++)
        if (strcasecmp(ns->v[i], s) == 0) return true;
    return false;
}

static void names_add(pc_names_t *ns, const char *s) {
    if (ns->n == ns->cap) {
        int cap = ns->cap ? ns->cap * 2 : 64;
        const char **v = realloc(ns->v, (size_t)cap * sizeof *v);
        if (!v) return;
        ns->v = v;
        ns->cap = cap;
    }
    ns->v[ns->n++] = s;
}

static bool is_routine(const pc_ast_t *d) {
    return d && (d->kind == PC_AST_PROC_DECL || d->kind == PC_AST_FUNC_DECL) && d->sym && d->name;
}

static void name_nested_routines(pc_ast_t *block, pc_names_t *ns, int level) {
    if (!block) return;
    for (int i = 0; i < block->child_count; i++) {
        pc_ast_t *d = block->children[i];
        if (!is_routine(d)) continue;
        if (level > 0 && !d->sym->asm_name) {
            const char *nm = d->name;
            char *u = NULL;
            if (names_has(ns, nm)) {
                size_t len = strlen(nm) + 16;
                u = malloc(len);
                if (!u) continue;
                for (int k = 2; ; k++) {
                    snprintf(u, len, "%s~%d", nm, k);
                    if (!names_has(ns, u)) break;
                }
                nm = u;
            }
            /* Own copy: the table frees it (it may alias the AST name or u). */
            d->sym->asm_name = strdup(nm);
            if (nm == u) free(u);
            names_add(ns, d->sym->asm_name ? d->sym->asm_name : nm);
        }
        if (d->body)
            name_nested_routines(d->body, ns, level + 1);
    }
}

static void assign_routine_names(pc_ast_t *const *blocks, int nblocks) {
    pc_names_t ns = {0};
    for (int b = 0; b < nblocks; b++)
        if (blocks[b])
            for (int i = 0; i < blocks[b]->child_count; i++)
                if (is_routine(blocks[b]->children[i]))
                    names_add(&ns, blocks[b]->children[i]->name);
    for (int b = 0; b < nblocks; b++)
        name_nested_routines(blocks[b], &ns, 0);
    free(ns.v);
}

/* A routine's emitted name (PC-nested-names). */
static const char *routine_name(const pc_symbol_t *s, const char *fallback) {
    return (s && s->asm_name) ? s->asm_name : fallback;
}

/* A global VAR: storage here, or (ledger PC-J, declared under {$J+}) an external defined
 * in another module. */
static void decl_global_var(sema_ctx_t *ctx, pc_ast_t *decl) {
    if (decl->sym && decl->sym->is_extern) {
        cg_decl_extern(ctx->builder, decl->name);
        return;
    }
    cg_decl_global(ctx->builder, decl->name, pascal_storage_cg_type(decl->type),
                   type_size(decl->type));
}

static void prepass_proc_levels(pc_ast_t *block, int level) {
    if (!block) return;
    for (int i = 0; i < block->child_count; i++) {
        pc_ast_t *decl = block->children[i];
        if (!decl) continue;
        if ((decl->kind == PC_AST_PROC_DECL ||
             decl->kind == PC_AST_FUNC_DECL) && decl->sym) {
            decl->sym->nesting_level = level + 1;
            if (decl->body)
                prepass_proc_levels(decl->body, level + 1);
        }
    }
}

/* `routine_frame`: the block is a procedure's or function's body, whose
 * locals already have their frame offsets from that routine's layout
 * (CG_DP_RESERVED, then a function's result slot, then the variables).
 * Recomputing them here left the result slot out, so every routine nested
 * in a function reached its locals two bytes low (ledger PC-20). */
static void process_block_decls(sema_ctx_t *ctx, pc_ast_t *block,
                                bool routine_frame) {
    if (!block) return;

    /* First pass: count locals for frame size.  (Proc nesting_levels
     * were set by prepass_proc_levels at emit_program entry.) */
    int local_size = CG_DP_RESERVED;  /* Reserve low DP for codegen scratch */
    for (int i = 0; i < block->child_count; i++) {
        pc_ast_t *decl = block->children[i];
        if (!decl) continue;
        if (decl->kind == PC_AST_VAR_DECL && decl->sym) {
            int sz = type_size(decl->type);
            if (!routine_frame)
                decl->sym->offset = local_size;
            decl->sym->nesting_level = ctx->nesting_level;
            local_size += sz;
        }
    }

    /* Process procedure/function declarations */
    for (int i = 0; i < block->child_count; i++) {
        pc_ast_t *decl = block->children[i];
        if (!decl) continue;
        if (decl->kind == PC_AST_PROC_DECL || decl->kind == PC_AST_FUNC_DECL) {
            if (!decl->body) {
                /* No body — either FORWARD (defined later in same unit)
                 * or EXTERNAL (defined in another module).  Emit EXTERN
                 * directive for external bindings so asmiigs treats the
                 * call sites as cross-module references rather than
                 * unresolved-symbol warnings.  FORWARD declarations
                 * resolve later in this same compilation; no EXTERN. */
                if (decl->sym && decl->sym->is_extern && decl->name) {
                    cg_decl_extern(ctx->builder, decl->name);
                }
                continue;
            }

            bool is_func = (decl->kind == PC_AST_FUNC_DECL);

            /* Set nesting level on the procedure symbol.
             * nesting_level 1 = top-level procedure (declared at program level)
             * nesting_level 2+ = nested procedure (declared inside another proc) */
            int proc_nesting = ctx->nesting_level + 1;
            if (decl->sym)
                decl->sym->nesting_level = proc_nesting;

            /* Nested procedures (nesting_level >= 2) receive an implicit static
             * link parameter: the enclosing procedure's DP value as a 4-byte
             * pointer, pushed by the caller after all user arguments. */
            bool needs_static_link = (proc_nesting >= 2);
            int sl_size = needs_static_link ? 4 : 0;

            /* Calculate param stack size (must match what caller actually pushes) */
            int param_bytes = sl_size;  /* static link (if any) */
            if (decl->type) {
                for (int j = 0; j < decl->type->param_count; j++) {
                    pc_type_t *pt = decl->type->params[j].type;
                    if (decl->type->params[j].is_var)
                        param_bytes += 4; /* VAR = pointer */
                    else if (pt && pt->kind == PC_TYPE_PROCEDURE)
                        param_bytes += 4; /* procedural param = code pointer */
                    else
                        param_bytes += cg_type_push_size(
                            pascal_to_cg_type(pt));
                }
            }

            /* Calculate local variable size from body block */
            int func_local_size = CG_DP_RESERVED;  /* Reserve low DP for codegen scratch */
            int result_size = 0;
            if (is_func) {
                result_size = type_size(decl->type ? decl->type->return_type : NULL);
                func_local_size += result_size;
            }
            bool has_sets = false;
            if (decl->body) {
                for (int j = 0; j < decl->body->child_count; j++) {
                    pc_ast_t *vd = decl->body->children[j];
                    if (vd && vd->kind == PC_AST_VAR_DECL) {
                        int sz = type_size(vd->type);
                        if (vd->sym) vd->sym->offset = func_local_size;
                        func_local_size += sz;
                        if (vd->type && vd->type->kind == PC_TYPE_SET)
                            has_sets = true;
                    }
                }
            }
            /* Also reserve set temps when any param is a SET (or VAR
             * SET) — the function may compute set unions/intersections
             * that need scratch space, even if no local SET is declared.
             * Without this, set-op temps overwrite the param area. */
            if (decl->type) {
                for (int j = 0; j < decl->type->param_count; j++) {
                    pc_type_t *pt = decl->type->params[j].type;
                    if (pt && pt->kind == PC_TYPE_SET) {
                        has_sets = true;
                        break;
                    }
                }
            }
            /* Also reserve when the function's return type is SET —
             * `f := [...]` builds a set literal and needs scratch. */
            if (is_func && decl->type && decl->type->return_type &&
                decl->type->return_type->kind == PC_TYPE_SET) {
                has_sets = true;
            }

            /* Reserve set temp slots for set operations */
            int func_set_temp_base = func_local_size;
            if (has_sets)
                func_local_size += PC_SET_TEMPS * PC_SET_BYTES;

            /* Reserve hidden FOR-limit temps (one per FOR in the body,
             * a safe upper bound on nesting depth). */
            int func_for_temp_base = func_local_size;
            int func_for_temp_size = (decl->body
                ? count_for_stmts(decl->body->body) : 0) * PC_FOR_TEMP_SIZE;
            func_local_size += func_for_temp_size;
            /* Ledger PC-11: one hidden 4-byte local per live WITH designator. */
            int func_with_temp_base = func_local_size;
            int func_with_temp_size = (decl->body
                ? count_with_designators(decl->body->body) : 0) * 4;
            func_local_size += func_with_temp_size;

            /* Ledger PC-10: caller-frame slots that stabilise record-valued
             * function results, so two live at once do not both point at the
             * single global ~RETBUF.  One slot is a 4-byte pointer scratch
             * plus the record itself; the count is the most that are ever live
             * together, which pc_rr_walk measures from the body. */
            int func_rr_max_size = 0;
            int func_rr_slots = decl->body
                ? pc_rr_walk(decl->body->body, &func_rr_max_size) : 0;
            int func_rr_slot_size = func_rr_slots ? (4 + func_rr_max_size) : 0;
            int func_rr_temp_base = func_local_size;
            int func_rr_temp_size = func_rr_slots * func_rr_slot_size;
            func_local_size += func_rr_temp_size;

            /* Value parameters of address-compound type (string/set/record>4)
             * are passed as a 4-byte pointer to the caller's buffer.  Give each
             * a full-size LOCAL copy so the callee can assign to it (true value
             * semantics) without overwriting the pointer or overflowing the
             * caller's (possibly smaller) buffer.  Reserve the buffers here;
             * the prologue (below cg_begin_function) copies into them and
             * redirects the param slot.  param_copy_off[j] = local offset, or
             * -1 if param j needs no copy. */
            int param_copy_off[64];
            for (int j = 0; j < 64; j++) param_copy_off[j] = -1;
            if (decl->type) {
                for (int j = 0; j < decl->type->param_count && j < 64; j++) {
                    pc_type_t *pt = decl->type->params[j].type;
                    /* Only copy params that are actually assigned to in the
                     * body — read-only compound value params keep the cheap
                     * by-pointer aliasing (a 256-byte/string-param copy would
                     * bloat frames and overflow the stack on nested calls). */
                    if (!decl->type->params[j].is_var && is_addr_compound(pt) &&
                        decl->type->params[j].sym && decl->body &&
                        body_assigns_sym(decl->body->body, decl->type->params[j].sym)) {
                        param_copy_off[j] = func_local_size;
                        func_local_size += type_size(pt);
                    }
                }
            }

            /* Assign param offsets as DP offsets reaching into the param area.
             * Stack frame after prologue:
             *   DP = S_entry - local_size (from TSC;SBC;TCS;PHD;TCD)
             *   S  = DP - 2 (PHD pushes 2 bytes below DP)
             *   Params at S_entry + 4 = DP + local_size + 4
             * The +4 = return address (3 bytes JSL) + 1 (S points below top).
             *
             * For nested procedures, the static link occupies the first sl_size
             * bytes of the param area (at DP + local_size + 4).  User params
             * start at DP + local_size + 4 + sl_size. */
            if (decl->type) {
                /* Pascal pushes args left-to-right, so the LAST declared
                 * param ends up at the LOWEST stack address (top of
                 * stack just past the saved-DP/return-addr/SL area).
                 * Walk params in declaration order and place each one
                 * counting DOWN from total user param bytes — first
                 * declared lands at the highest offset within the user
                 * param area; last declared at offset 0. */
                int total_user_bytes = 0;
                for (int j = 0; j < decl->type->param_count; j++) {
                    pc_type_t *pt = decl->type->params[j].type;
                    int sz = decl->type->params[j].is_var ? 4 :
                             (pt && pt->kind == PC_TYPE_PROCEDURE) ? 4 :
                             cg_type_push_size(pascal_to_cg_type(pt));
                    total_user_bytes += sz;
                }
                int poff = total_user_bytes;
                for (int j = 0; j < decl->type->param_count; j++) {
                    pc_type_t *pt = decl->type->params[j].type;
                    int sz = decl->type->params[j].is_var ? 4 :
                             (pt && pt->kind == PC_TYPE_PROCEDURE) ? 4 :
                             cg_type_push_size(pascal_to_cg_type(pt));
                    poff -= sz;
                    if (decl->type->params[j].sym) {
                        decl->type->params[j].sym->offset =
                            func_local_size + 4 + sl_size + poff;
                        decl->type->params[j].sym->nesting_level = proc_nesting;
                    }
                }
            }

            const char *prev_func = ctx->current_func;
            pc_type_t *prev_type = ctx->current_func_type;
            int prev_local_size = ctx->current_func_local_size;
            /* Phase 7 — P7: per-procedure label scoping.  Save the
             * label_count so any Pascal labels declared/used inside
             * this procedure's body don't leak into siblings.  Pre-fix
             * two procedures with `label 100;` collided because the
             * name → codegen-label-ID mapping in ctx->labels[] was
             * shared globally — second proc's `goto 100` resolved to
             * the first proc's label_id, jumping across procedure
             * frames.  Restore after the body emits so the slot is
             * reusable for the next sibling (and for nested procs,
             * which start with a fresh count too). */
            int prev_label_count = ctx->label_count;
            ctx->current_func_local_size = func_local_size;
            if (is_func) {
                ctx->current_func = decl->name;
                ctx->current_func_type = decl->type ? decl->type->return_type : NULL;
            }

            /* Iteration 3: large-frame codegen now handles offsets > 255
               via indirect-indexed addressing (LDY #offset / LDA
               ($0C),Y) using the frame self-pointer set up in PC_ENT.
               No warning needed for oversized frames.  Stack-relative
               parameter access ($offset,S) still has a 1-byte limit
               at the assembler level, but most oversized frames are
               driven by locals, not params.  Future work: params
               past 255-byte offset also need alternative addressing. */

            /* Set up set temp allocator and nesting context */
            int prev_set_temp_base = ctx->set_temp_base;
            int prev_set_temp_used = ctx->set_temp_used;
            int prev_with_temp_base = ctx->with_temp_base;   /* PC-11 */
            int prev_with_temp_used = ctx->with_temp_used;
            int prev_with_temp_size = ctx->with_temp_size;
            int prev_for_temp_base = ctx->for_temp_base;
            int prev_for_temp_used = ctx->for_temp_used;
            int prev_for_temp_size = ctx->for_temp_size;
            int prev_rr_temp_base = ctx->rr_temp_base;       /* PC-10 */
            int prev_rr_temp_used = ctx->rr_temp_used;
            int prev_rr_temp_size = ctx->rr_temp_size;
            int prev_rr_temp_slot = ctx->rr_temp_slot;
            int prev_nesting = ctx->nesting_level;
            int prev_sl_offset = ctx->static_link_offset;
            ctx->set_temp_base = func_set_temp_base;
            ctx->set_temp_used = 0;
            ctx->for_temp_base = func_for_temp_base;
            ctx->with_temp_base = func_with_temp_base;       /* PC-11 */
            ctx->with_temp_used = 0;
            ctx->with_temp_size = func_with_temp_size;
            ctx->for_temp_used = 0;
            ctx->for_temp_size = func_for_temp_size;
            ctx->rr_temp_base = func_rr_temp_base;
            ctx->rr_temp_used = 0;
            ctx->rr_temp_size = func_rr_temp_size;
            ctx->rr_temp_slot = func_rr_slot_size;
            ctx->nesting_level = proc_nesting;
            ctx->static_link_offset = needs_static_link ?
                                      (func_local_size + 4) : -1;

            /* Store this proc's static link offset on its symbol and register
             * it in the level array for multi-level static link chaining. */
            if (decl->sym) {
                decl->sym->sl_param_offset = ctx->static_link_offset;
            }
            pc_symbol_t *prev_proc_at_level = NULL;
            if (proc_nesting < 8) {
                prev_proc_at_level = ctx->proc_at_level[proc_nesting];
                ctx->proc_at_level[proc_nesting] = decl->sym;
            }

            cg_begin_function(ctx->builder, routine_name(decl->sym, decl->name),
                              func_local_size, param_bytes);
            /* Ledger PC-private.  Pascal scopes a nested routine to its parent and a unit's
             * implementation-only routine to the unit; neither is exported.  Teach's uWindow
             * and uImport each define MyFilterProc and MyDialogHook in their implementation,
             * and the link refused the second definition of each. */
            if (proc_nesting > 1 ||
                (ctx->in_unit && !(decl->sym && decl->sym->in_interface)))
                cg_function_set_private(ctx->builder);

            /* Materialize value-parameter local copies (reserved above): copy
             * the caller's buffer into the local, then point the param slot at
             * the local copy so subsequent reads and assignments use it. */
            if (decl->type) {
                for (int j = 0; j < decl->type->param_count && j < 64; j++) {
                    if (param_copy_off[j] < 0 || !decl->type->params[j].sym)
                        continue;
                    pc_type_t *pt = decl->type->params[j].type;
                    int rel_off = decl->type->params[j].sym->offset
                                - func_local_size - 4;
                    /* local <- [caller pointer]  (BLKMOV: dst deep, src shallow) */
                    cg_emit_addr_local(ctx->builder, param_copy_off[j]);
                    cg_emit_load_param(ctx->builder, rel_off, CG_TYPE_LONG);
                    cg_emit_block_move(ctx->builder, type_size(pt));
                    /* param slot <- &local copy */
                    cg_emit_addr_param(ctx->builder, rel_off);
                    cg_emit_addr_local(ctx->builder, param_copy_off[j]);
                    cg_emit_store_indirect(ctx->builder, CG_TYPE_LONG);
                }
            }

            /* Emit this procedure's body FIRST, while its IR record is
             * the current one.  Nested procs get emitted as sibling
             * functions afterward — recursing into process_block_decls
             * for nested decls calls cg_begin/end_function which would
             * clobber current_func and cause this proc's body to be
             * silently dropped. */
            if (decl->body) {
                emit_stmt(ctx, decl->body->body);
            }

            /* Default return — for functions, load result onto stack first.
             * Record-byref returns push the ADDRESS of the result buffer
             * (which lives at DP+CG_DP_RESERVED inside this frame); the
             * caller BLKMOVs from that address immediately after JSL. */
            /* Ledger PC-06: the one epilogue, shared with the `exit`
             * built-in -- see emit_routine_return(). */
            emit_routine_return(ctx,
                                decl->type ? decl->type->return_type : NULL,
                                is_func);

            cg_end_function(ctx->builder);

            /* Now emit any nested procedures as sibling functions.
             * proc_at_level[proc_nesting] is still set to this proc, so
             * deeper nested calls can chain through it. */
            if (decl->body) {
                process_block_decls(ctx, decl->body, true);
            }
            ctx->current_func = prev_func;
            ctx->current_func_type = prev_type;
            ctx->current_func_local_size = prev_local_size;
            ctx->set_temp_base = prev_set_temp_base;
            ctx->for_temp_base = prev_for_temp_base;
            ctx->with_temp_base = prev_with_temp_base;       /* PC-11 */
            ctx->with_temp_used = prev_with_temp_used;
            ctx->with_temp_size = prev_with_temp_size;
            ctx->for_temp_size = prev_for_temp_size;
            ctx->rr_temp_base = prev_rr_temp_base;           /* PC-10 */
            ctx->rr_temp_used = prev_rr_temp_used;
            ctx->rr_temp_size = prev_rr_temp_size;
            ctx->rr_temp_slot = prev_rr_temp_slot;
            ctx->nesting_level = prev_nesting;
            /* Phase 7 — P7: restore per-procedure label scope.  After
             * this proc's body emitted, drop its labels so siblings
             * (and the enclosing scope, if this was nested) can reuse
             * the same names without collision. */
            ctx->label_count = prev_label_count;
            ctx->static_link_offset = prev_sl_offset;
            ctx->set_temp_used = prev_set_temp_used;
            ctx->for_temp_used = prev_for_temp_used;
            if (proc_nesting < 8)
                ctx->proc_at_level[proc_nesting] = prev_proc_at_level;
        }
    }
}

/*===========================================================================
 * Program Emission
 *===========================================================================*/

static void emit_program(sema_ctx_t *ctx, pc_ast_t *prog) {
    if (!prog || prog->kind != PC_AST_PROGRAM) return;

    pc_ast_t *block = prog->body;
    if (!block) return;

    /* Declare globals */
    for (int i = 0; i < block->child_count; i++) {
        pc_ast_t *decl = block->children[i];
        if (decl && decl->kind == PC_AST_VAR_DECL)
            decl_global_var(ctx, decl);
    }

    /* Set nesting_level on every proc/func symbol up front, so call
     * sites in a parent body can resolve static-link requirements for
     * nested children that haven't been emitted yet. */
    prepass_proc_levels(block, 0);
    assign_routine_names(&block, 1);   /* PC-nested-names */

    /* Process procedure/function declarations */
    process_block_decls(ctx, block, false);

    /* Main program body as a function — check if set temps needed */
    bool main_has_sets = false;
    for (int i = 0; i < block->child_count; i++) {
        pc_ast_t *decl = block->children[i];
        if (decl && decl->kind == PC_AST_VAR_DECL &&
            decl->type && decl->type->kind == PC_TYPE_SET)
            main_has_sets = true;
    }
    int main_local_size = CG_DP_RESERVED + (main_has_sets ? PC_SET_TEMPS * PC_SET_BYTES : 0);
    ctx->set_temp_base = CG_DP_RESERVED;
    ctx->set_temp_used = 0;

    /* Reserve hidden FOR-limit temps for the main body (ISO once-only
     * limit evaluation — see the PC_AST_FOR handler). */
    int main_for_temp_size = count_for_stmts(block->body) * PC_FOR_TEMP_SIZE;
    ctx->for_temp_base = main_local_size;
    ctx->for_temp_used = 0;
    ctx->for_temp_size = main_for_temp_size;
    main_local_size += main_for_temp_size;

    /* Ledger PC-11 */
    int main_with_temp_size = count_with_designators(block->body) * 4;
    ctx->with_temp_base = main_local_size;
    ctx->with_temp_used = 0;
    ctx->with_temp_size = main_with_temp_size;
    main_local_size += main_with_temp_size;

    /* Ledger PC-10: the main body needs record-result slots too.  Reserving
     * them only in the FUNC/PROC path left `sum2(mk(1), mk(2))` at program
     * level with no slot, which is where the acceptance case lives. */
    int main_rr_max_size = 0;
    int main_rr_slots = pc_rr_walk(block->body, &main_rr_max_size);
    ctx->rr_temp_slot = main_rr_slots ? (4 + main_rr_max_size) : 0;
    ctx->rr_temp_base = main_local_size;
    ctx->rr_temp_used = 0;
    ctx->rr_temp_size = main_rr_slots * ctx->rr_temp_slot;
    main_local_size += ctx->rr_temp_size;

    /* The program body is exported under the `program <name>;` identifier so a
     * custom wrapper can call it by name (see exec_pciigs_wrapper.s); the
     * standard crt0 path requires the program to be named `main`. */
    /* ISO 7185 6.10: the program identifier has no significance inside the
     * program, so a global variable, procedure or function may carry the same
     * name.  Labelling the body with it as well defined the label twice, and
     * asmiigs kept the FIRST definition (the body), so `var t` in `program t`
     * resolved to the program's own code and every store to it overwrote
     * executed instructions.  When the name is taken, the body is labelled
     * only `main` (the crt0 ABI entry) and the declaration keeps the name. */
    const char *body_name = prog->name ? prog->name : "main";
    for (int i = 0; prog->name && i < block->child_count; i++) {
        pc_ast_t *decl = block->children[i];
        if (decl && decl->name &&
            (decl->kind == PC_AST_VAR_DECL || decl->kind == PC_AST_PROC_DECL ||
             decl->kind == PC_AST_FUNC_DECL) &&
            strcasecmp(decl->name, prog->name) == 0) {
            body_name = "main";
            break;
        }
    }
    cg_begin_function(ctx->builder, body_name, main_local_size, 0);
    /* The source-level program name remains callable (useful to test wrappers),
     * while crt0 has one stable ABI entry for every Pascal program.  Previously
     * only a program literally named `main` could link with the shipped crt0. */
    if (strcasecmp(body_name, "main") != 0)
        cg_function_set_entry_alias(ctx->builder, "main");
    emit_stmt(ctx, block->body);
    cg_emit_return(ctx->builder, CG_TYPE_VOID);
    cg_end_function(ctx->builder);
}

/*===========================================================================
 * Symbol File (.sym) I/O
 *===========================================================================*/

/* Ledger PC-sym-tool (format 5).  A TOOL or PRODOS routine is a toolbox or
 * GS/OS call, not a JSL: the record after its PROC/FUNC line says which, so a
 * program that uses the unit calls it the same way the unit's own file does.
 * Without it, FindFileGS's link reported SysBeep2, PenNormal, GetSysPrefsGS
 * ... undefined. */
static void sym_write_call_kind(FILE *f, const pc_ast_t *decl) {
    if (!decl->sym) return;
    if (decl->sym->is_tool)
        fprintf(f, "TOOL;%s;$%04X\n", decl->name, (unsigned)decl->sym->tool_num & 0xFFFF);
    else if (decl->sym->is_prodos)
        fprintf(f, "PRODOS;%s;$%04X\n", decl->name, (unsigned)decl->sym->prodos_num & 0xFFFF);
}

static void write_sym_file(sema_ctx_t *ctx, const char *unit_name,
                           pc_ast_t *interface_block) {
    if (!ctx->output_path || !interface_block) return;

    /* Ledger PC-26.  `uses NAME` looks for NAME.sym (try_open_sym), so the
     * file is named after the UNIT, in the output's folder.  It was named
     * after the output (`-o objs/u.p.s` wrote objs/u.p.sym), which no `uses`
     * could find whenever the two names differed, as in every MPW makefile
     * (`pascalIIgs uGlobals.p -o {ObjDir}` -> :objs:uGlobals.p.obj). */
    char sym_path[512];
    const char *slash = strrchr(ctx->output_path, '/');
    const char *bslash = strrchr(ctx->output_path, '\\');
    const char *sep = slash > bslash ? slash : bslash;
    if (sep) {
        int dir_len = (int)(sep - ctx->output_path);
        snprintf(sym_path, sizeof(sym_path), "%.*s/%s.sym", dir_len, ctx->output_path, unit_name);
    } else {
        snprintf(sym_path, sizeof(sym_path), "%s.sym", unit_name);
    }

    FILE *f = fopen(sym_path, "w");
    if (!f) {
        fprintf(stderr, "pciigs: error: cannot create '%s'\n", sym_path);
        ctx->error_count++;
        return;
    }

    fprintf(f, "PCSYM;%d\n", PC_SYM_FORMAT);
    fprintf(f, "UNIT;%s\n", unit_name);

    for (int i = 0; i < interface_block->child_count; i++) {
        pc_ast_t *decl = interface_block->children[i];
        if (!decl) continue;

        if (decl->kind == PC_AST_TYPE_DECL) {
            /* TYPE directive — serialize each type declaration so
               downstream units' "uses X" can resolve type names
               declared in X.  Minimal format: TYPE;<name>;<kind>;<size>
               where kind is the pc_type_kind_t enum value.  For records
               we additionally emit REC;<name>;<field1>:<size>;...
               Unknown directives ignored by old readers (D1). */
            if (decl->name && decl->type) {
                /* TYPE;name;kindtag;size;base;low;high.  base is the type
                 * reference (pc_sym_write_typeref) of the pointee / element /
                 * set base; low..high are the array bounds.  Without them an
                 * imported `PartitionPtr = ^PartitionRec` pointed at nothing
                 * and `with p^ do` failed. */
                fprintf(f, "TYPE;%s;%s;%d;", decl->name,
                        pc_kind_tag(decl->type), decl->type->size);
                pc_sym_write_typeref(f, decl->type->base);
                fprintf(f, ";%d;%d\n", (int)decl->type->low_bound,
                        (int)decl->type->high_bound);
                if (decl->type->kind == PC_TYPE_RECORD) {
                    /* REC;name;field:kindtag:size:typename;...  Each field is a
                     * type reference (pc_sym_write_typeref), so a field declared with a named type
                     * (Point, FontID, a pointer type) imports as that type. */
                    /* Format 4 (ledger PC-packed): each field is name@offset, so the arms of a
                     * variant record (Rect's v1 and top, both at 0) still overlap after import;
                     * the reader used to lay every field after the previous one. */
                    fprintf(f, "REC;%s", decl->name);
                    for (int j = 0; j < decl->type->field_count; j++) {
                        pc_type_t *ft = decl->type->fields[j].type;
                        fprintf(f, ";%s@%d:",
                                decl->type->fields[j].name ?
                                    decl->type->fields[j].name : "?",
                                decl->type->fields[j].offset);
                        if (ft) pc_sym_write_typeref(f, ft);
                        else    fprintf(f, "int:2:");
                    }
                    fprintf(f, "\n");
                }
            }
            continue;
        }

        if (decl->kind == PC_AST_PROC_DECL) {
            int param_bytes = 0;
            if (decl->type) {
                for (int j = 0; j < decl->type->param_count; j++) {
                    pc_type_t *pt = decl->type->params[j].type;
                    if (decl->type->params[j].is_var)
                        param_bytes += 4;
                    else if (pt && pt->kind == PC_TYPE_PROCEDURE)
                        param_bytes += 4;
                    else
                        param_bytes += cg_type_push_size(
                            pascal_to_cg_type(pt));
                }
            }
            {
                char sig[512];
                pc_format_signature(decl->type, sig, sizeof(sig));
                /* Ledger PC-05: trailing fields an older reader ignores. */
                fprintf(f, "PROC;%s;%d;%s\n", decl->name, param_bytes, sig);
            }
            sym_write_call_kind(f, decl);   /* PC-sym-tool */
        } else if (decl->kind == PC_AST_FUNC_DECL) {
            int ret_size = type_size(decl->type ? decl->type->return_type : NULL);
            int param_bytes = 0;
            if (decl->type) {
                for (int j = 0; j < decl->type->param_count; j++) {
                    pc_type_t *pt = decl->type->params[j].type;
                    if (decl->type->params[j].is_var)
                        param_bytes += 4;
                    else if (pt && pt->kind == PC_TYPE_PROCEDURE)
                        param_bytes += 4;
                    else
                        param_bytes += cg_type_push_size(
                            pascal_to_cg_type(pt));
                }
            }
            {
                char sig[512];
                pc_format_signature(decl->type, sig, sizeof(sig));
                /* Ledger PC-05: the return KIND, then the signature. A
                 * size alone cannot distinguish real from comp, or a
                 * 4-byte record from a longint. */
                fprintf(f, "FUNC;%s;%d;%d;%s;%s\n", decl->name, ret_size,
                        param_bytes,
                        pc_kind_tag(decl->type ? decl->type->return_type : NULL),
                        sig);
            }
            sym_write_call_kind(f, decl);   /* PC-sym-tool */
        } else if (decl->kind == PC_AST_VAR_DECL) {
            /* VAR;name;size;typeref -- the declared type as a reference
             * (pc_sym_write_typeref): kind tag and size, the declared type
             * name, and for an anonymous array/pointer/set its bounds and base.
             * Size alone made an imported Boolean an Integer. */
            fprintf(f, "VAR;%s;%d;", decl->name, type_size(decl->type));
            pc_sym_write_typeref(f, decl->type);
            fputc('\n', f);
        } else if (decl->kind == PC_AST_CONST_DECL) {
            /* Emit a type-distinct record for non-ordinal constants.  The
             * union member int_val is only valid for ordinal (integer/
             * char/boolean/enum) constants; writing it for a STRING or REAL
             * constant serialized a host pointer or reinterpreted double
             * bits as an integer, corrupting cross-unit constant refs.
             * STRING → SCONST;name;<text>, REAL → RCONST;name;<double>.
             * The current .sym readers (parser.c CONST; handler and the
             * sema.c reader below) only recognize the ordinal CONST; line,
             * so SCONST/RCONST are silently skipped rather than imported —
             * a fail-safe "absent" instead of the previous "garbage value".
             * Teaching parser.c to reconstruct string/real constants from
             * these records is the follow-up. */
            pc_type_kind_t ck = decl->type ? decl->type->kind
                                           : PC_TYPE_INTEGER;
            if (ck == PC_TYPE_STRING) {
                fprintf(f, "SCONST;%s;%s\n", decl->name,
                        decl->val.str_val ? decl->val.str_val : "");
            } else if (ck == PC_TYPE_REAL) {
                fprintf(f, "RCONST;%s;%.17g\n", decl->name,
                        decl->val.real_val);
            } else {
                fprintf(f, "CONST;%s;%lld\n", decl->name,
                        (long long)(decl->val.int_val));
            }
        }
    }

    fprintf(f, "END\n");
    fclose(f);
}

/* Iteration 10: unit-alias resolver consolidated into symbols.c —
   see pc_resolve_unit_alias(). */

static FILE *try_open_sym_sema(sema_ctx_t *ctx, const char *unit_name,
                               char *path_buf, size_t path_buf_sz) {
    FILE *f = NULL;
    snprintf(path_buf, path_buf_sz, "%s.sym", unit_name);
    f = fopen(path_buf, "r");

    /* Iterate every -I path (previously only the last was honored —
       silent bug surfaced in Iteration 2 of the debug roadmap). */
    for (int i = 0; !f && i < ctx->sym_search_count; i++) {
        if (!ctx->sym_search_paths[i]) continue;
        snprintf(path_buf, path_buf_sz, "%s/%s.sym",
                 ctx->sym_search_paths[i], unit_name);
        f = fopen(path_buf, "r");
    }

    if (!f && ctx->filename) {
        const char *slash = strrchr(ctx->filename, '/');
        const char *bslash = strrchr(ctx->filename, '\\');
        const char *sep = slash > bslash ? slash : bslash;
        if (sep) {
            int dir_len = (int)(sep - ctx->filename);
            snprintf(path_buf, path_buf_sz, "%.*s/%s.sym",
                     dir_len, ctx->filename, unit_name);
            f = fopen(path_buf, "r");
        }
    }
    return f;
}

static void import_unit_symbols(sema_ctx_t *ctx, const char *unit_name) {
    char sym_path[512];
    FILE *f = try_open_sym_sema(ctx, unit_name, sym_path, sizeof(sym_path));

    if (!f) {
        const char *alias = pc_resolve_unit_alias(unit_name);
        if (alias) {
            f = try_open_sym_sema(ctx, alias, sym_path, sizeof(sym_path));
        }
    }

    if (!f) {
        fprintf(stderr, "%s: warning: cannot find symbol file for unit '%s'\n",
                ctx->filename, unit_name);
        return;
    }

    {
        char err[768];
        if (!pc_sym_check_header(f, unit_name, sym_path, err, sizeof err)) {
            fprintf(stderr, "%s: error: %s\n", ctx->filename, err);
            ctx->error_count++;
            fclose(f);
            return;
        }
    }

    char *line = NULL;
    size_t line_cap = 0;
    while (pc_sym_read_line(f, &line, &line_cap)) {
        if (strncmp(line, "PROC;", 5) == 0) {
            /* PROC;name;param_bytes */
            char name[256];
            int param_bytes = 0;
            if (sscanf(line + 5, "%255[^;];%d", name, &param_bytes) >= 1) {
                pc_type_t *proc_type = pc_type_proc(NULL);
                /* Store param_bytes in a pseudo-param for call generation */
                proc_type->param_count = 0;
                proc_type->return_type = NULL;
                cg_decl_extern(ctx->builder, name);
            }
        } else if (strncmp(line, "FUNC;", 5) == 0) {
            /* FUNC;name;ret_size;param_bytes */
            char name[256];
            int ret_size = 2, param_bytes = 0;
            if (sscanf(line + 5, "%255[^;];%d;%d", name, &ret_size, &param_bytes) >= 1) {
                cg_decl_extern(ctx->builder, name);
            }
        } else if (strncmp(line, "VAR;", 4) == 0) {
            /* VAR;name;size */
            char name[256];
            int size = 2;
            if (sscanf(line + 4, "%255[^;];%d", name, &size) >= 1) {
                cg_decl_extern(ctx->builder, name);
            }
        } else if (strncmp(line, "CONST;", 6) == 0) {
            /* CONST;name;value — constants are inlined, no extern needed */
        }
        /* UNIT and END lines are ignored */
    }

    free(line);
    fclose(f);
}

/*===========================================================================
 * Unit Emission
 *===========================================================================*/

static void emit_unit(sema_ctx_t *ctx, pc_ast_t *unit) {
    if (!unit || unit->kind != PC_AST_UNIT) return;
    ctx->in_unit = true;   /* PC-private */

    pc_ast_t *iface = unit->body;       /* Interface block */
    pc_ast_t *impl = unit->impl_block;  /* Implementation block */

    /* Process uses clause (import symbols from other units) */
    for (int i = 0; i < unit->child_count; i++) {
        pc_ast_t *child = unit->children[i];
        if (child && child->kind == PC_AST_USES_DECL) {
            for (int j = 0; j < child->child_count; j++) {
                if (child->children[j] && child->children[j]->name)
                    import_unit_symbols(ctx, child->children[j]->name);
            }
        }
    }

    /* Declare interface variables as globals */
    if (iface) {
        for (int i = 0; i < iface->child_count; i++) {
            pc_ast_t *decl = iface->children[i];
            if (decl && decl->kind == PC_AST_VAR_DECL)
                decl_global_var(ctx, decl);
            /* PC-private: the interface's routines are the unit's exports. */
            if (decl && (decl->kind == PC_AST_PROC_DECL || decl->kind == PC_AST_FUNC_DECL) &&
                decl->sym)
                decl->sym->in_interface = true;
        }
    }

    /* Declare implementation-only variables as globals too (internal to this .omf) */
    if (impl) {
        for (int i = 0; i < impl->child_count; i++) {
            pc_ast_t *decl = impl->children[i];
            if (decl && decl->kind == PC_AST_VAR_DECL)
                decl_global_var(ctx, decl);
        }
    }

    /* Process implementation block — emit function/procedure bodies */
    if (impl) {
        assign_routine_names(&impl, 1);   /* PC-nested-names */
        process_block_decls(ctx, impl, false);
    }

    /* No main function for units */

    /* Validate that every interface proc/func has an implementation.
       A TOOL / PRODOS / EXTERN / INLINE directive IS the
       implementation (external binding), so don't complain about
       those — Apple's APW .pii units declare tool-bound procedures
       directly in the interface with no body expected.
       Also skip the check for pure interface-only units (units with
       no IMPLEMENTATION section at all, e.g. PasLibIntf.p). */
    if (iface && impl && !g_interface_unit) {
        for (int i = 0; i < iface->child_count; i++) {
            pc_ast_t *decl = iface->children[i];
            if (!decl) continue;
            if ((decl->kind == PC_AST_PROC_DECL || decl->kind == PC_AST_FUNC_DECL) &&
                decl->sym && !decl->sym->is_defined &&
                !decl->sym->is_tool && !decl->sym->is_prodos &&
                !decl->sym->is_extern) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "interface %s '%s' has no implementation",
                         decl->kind == PC_AST_FUNC_DECL ? "function" : "procedure",
                         decl->name ? decl->name : "?");
                sema_error(ctx, &decl->tok, msg);
            }
        }
    }

    /* Write .sym file with interface declarations */
    write_sym_file(ctx, unit->name ? unit->name : "unknown", iface);
}

/*===========================================================================
 * Entry Point
 *===========================================================================*/

/* Ledger PC-10a.  The record-result buffer was `~RETBUF` in `rt.s`: a fixed
 * 256-byte `DS` whose size was ALSO written as `PC_RETBUF_SIZE` in this file,
 * with nothing checking that the two agreed, and a record larger than it was a
 * compile error rather than a supported return.
 *
 * The compiler knows how big the largest record return in the program actually
 * is, so it emits the buffer itself, at that size.  That removes the cap and
 * removes the hand-maintained coupling -- there is now one number and the
 * compiler computes it.
 *
 * What this does NOT do is the hidden-result-pointer convention the row also
 * describes: the buffer is still shared, and still written by the callee before
 * its frame is reclaimed.  The ALIASING that sharing used to cause is closed
 * separately (PC-10, caller-frame slots at the sites where two results are live
 * at once); what remains is the copy itself. */
static int pc_max_record_return(pc_ast_t *n) {
    int best = 0;
    for (; n; n = n->next) {
        if ((n->kind == PC_AST_FUNC_DECL || n->kind == PC_AST_PROC_DECL) &&
            n->type && n->type->return_type &&
            is_record_byref(n->type->return_type)) {
            int sz = type_size(n->type->return_type);
            if (sz > best) best = sz;
        }
        pc_ast_t *links[9] = {
            n->left, n->right, n->cond, n->body, n->else_part,
            n->fmt_width, n->fmt_prec, n->init, n->limit
        };
        for (int i = 0; i < 9; i++) {
            int sub = pc_max_record_return(links[i]);
            if (sub > best) best = sub;
        }
        for (int i = 0; i < n->child_count; i++) {
            int sub = pc_max_record_return(n->children[i]);
            if (sub > best) best = sub;
        }
    }
    return best;
}

int pc_sema_emit(pc_ast_t *ast, struct cg_builder *builder,
                 const char *filename, const char *output_path,
                 const char *const *sym_search_paths,
                 int sym_search_count) {
    sema_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.builder = builder;
    ctx.filename = filename;
    ctx.error_count = 0;
    ctx.current_func = NULL;
    ctx.current_func_type = NULL;
    ctx.nesting_level = 0;
    ctx.static_link_offset = -1;
    ctx.output_path = output_path;
    ctx.sym_search_paths = sym_search_paths;
    ctx.sym_search_count = sym_search_count;

    /* Ledger PC-10a: size the record-result buffer from the program.
     * `cg_decl_global` emits it beside the other globals, so it exists
     * before any function that writes to it runs. */
    ctx.retbuf_size = pc_max_record_return(ast);
    if (ctx.retbuf_size > 0) {
        cg_decl_global(builder, PC_RETBUF_NAME, CG_TYPE_BYTE,
                       ctx.retbuf_size);
    }

    if (ast && ast->kind == PC_AST_UNIT)
        emit_unit(&ctx, ast);
    else {
        /* Handle uses clause for programs */
        if (ast && ast->kind == PC_AST_PROGRAM) {
            for (int i = 0; i < ast->child_count; i++) {
                pc_ast_t *child = ast->children[i];
                if (child && child->kind == PC_AST_USES_DECL) {
                    for (int j = 0; j < child->child_count; j++) {
                        if (child->children[j] && child->children[j]->name)
                            import_unit_symbols(&ctx, child->children[j]->name);
                    }
                }
            }
        }
        emit_program(&ctx, ast);
    }
    /* Ledger PC-tool-rec: declared after emission, as large as the largest
     * TOOL record result a call used (see PC_TOOLREC_NAME). */
    if (ctx.toolrec_size > 0)
        cg_decl_global(builder, PC_TOOLREC_NAME, CG_TYPE_BYTE, ctx.toolrec_size);
    return ctx.error_count;
}
