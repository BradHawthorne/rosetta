/**
 * @file expression.h
 * @brief Expression Evaluator for Assembler
 */

#ifndef ASMIIGS_EXPRESSION_H
#define ASMIIGS_EXPRESSION_H

#include "lib65816_symbols.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Expression Result
 *===========================================================================*/

typedef struct {
    int32_t  value;             /* Evaluated value */
    bool     is_resolved;       /* True if fully resolved */
    bool     is_relocatable;    /* True if value is relocatable */
    bool     refs_pc;           /* ROS-006: true if expression actually used '*' as PC atom */
    bool     is_external;       /* True if references an imported/external symbol */
    bool     ext_in_expr;       /* SEG-RESUME/HDR_XSEG: a leading IMPORT appeared inside
                                 * an arithmetic expression (e.g. DC.W end-start where
                                 * end is an IMPORT) WITHOUT setting is_external; lets
                                 * dir_data emit an extern_ref for the header DC.W. */
    bool     overflow;          /* True if expression nesting exceeded max depth */
    /* Ledger ASM-10: true when the expression divided or took a modulus by zero.
     * The three guards in parse_factor() called set_error() -- whose string was
     * never read -- and left the numerator in place, so `LDA #100/0` assembled to
     * `A9 64 00` with rc=0 and no warning. A mis-parameterised `size/count` in a
     * table macro silently yielded the numerator. */
    bool     div_zero;
    /* Ledger ASM-30: true when a `+`, `-`, `*`, unary `-`, `&ABS` or `<<`
     * in the expression overflowed the signed 32-bit range. Two separate
     * problems shared one cause. The evaluator wrote `left += ...`,
     * `left *= ...` and `-parse_unary(...)` directly on `int32_t`, which is
     * UNDEFINED BEHAVIOUR on overflow: a UBSan build traps (exit 132, no
     * diagnostic), and a release build silently substitutes the wrapped
     * value for the one the source asked for. The arithmetic is now done in
     * unsigned form -- the same bytes a release build already produced, but
     * DEFINED -- and the fact that it wrapped is recorded here instead of
     * being lost. Unlike `div_zero` this does NOT clear `is_resolved`: a
     * 32-bit wrap is legal in some hand-written mask arithmetic, so the
     * operand paths warn rather than refuse. */
    bool     arith_overflow;
    bool     malformed;         /* True if the operand text was non-empty but the
                                 * parser could not consume a single character of it.
                                 * parse_primary has bare `return 0` fallthroughs that
                                 * do NOT clear *resolved, so unparseable operands used
                                 * to assemble as a SILENTLY RESOLVED zero: `LDA ]1`
                                 * (Merlin positional macro param) became `LDA $00`,
                                 * and the typo `LDA #$$$` became `LDA #$00` -- with no
                                 * diagnostic whatsoever. Zero characters consumed from
                                 * non-empty text is unambiguously a syntax error, never
                                 * a legitimate value, so it is safe to flag here and
                                 * let the operand path reject it. */
    uint16_t segment;           /* Segment number (if relocatable) */
    int      undefined_count;   /* Number of undefined symbols */
    char     undefined_sym[64]; /* First undefined symbol name */
    char     external_name[64]; /* External symbol name (when is_external) */
    int8_t   reloc_shift;       /* Relocation shift for a leading operand modifier:
                                 * 0 = none/low word, -16 = bank byte (`^Sym`).
                                 * Set ONLY for a bare relocatable symbol so codegen
                                 * emits a cRELOC with shift=-16 (0xF0) and the FULL
                                 * offset -> the loader patches the runtime LOAD bank. */
    bool     is_bare_symbol;    /* True ONLY for a lone identifier operand (optional
                                 * leading ^), with NO trailing arithmetic. The safe
                                 * reloc trigger for 4-byte DC.L/LONG/ADRL: distinguishes
                                 * `DC.L appl_call` (relocate) from `DC.L EndAddr-Start`
                                 * / `DC.L $01000000` (never relocate). */
    bool     is_symdiff;        /* A genuine two-relocatable-base difference (`end-start`)
                                 * whose bases CANCEL (net==0, reloc_terms==2): an absolute
                                 * constant with no relocation record (ledger ASM-185). */
    /* Ledger ASM-71: `plus - minus + diff_addend` is a constant only the linker
     * can compute -- an import is involved, or the two labels sit in different
     * segments.  diff_name[i] is the name the linker resolves, or empty for a
     * label of the current segment (diff_disp[i], written as $87).  Set
     * together with ext_in_expr/external_name, so every extern-ref emit site
     * routes here and codegen_add_extern_expr writes the difference. */
    bool     link_diff;
    char     diff_name[2][64];
    uint32_t diff_value[2];     /* a current-segment label's value */
    int32_t  diff_addend;
    char     diff_blocked[64];  /* a non-global label of another segment that
                                 * stopped the classification (warned at emit) */
    /* ASM-73: relocatable bases in the operand, counted with their signs.
     * Only a net of 0 (a constant) or 1 (one address) has a relocation. */
    int8_t   net_bases;
    uint8_t  base_terms;
    /* Ledger ASM-216: the one relocatable label an operand is built on, as an
     * ORCA/M or APW object must name it.  Asm65816 keeps the expression, not
     * its value (FKeep SKEXP2): a label of this segment is written as its
     * displacement ($87), any other as its name ($83), and the rest of the
     * expression follows (`lastWindow+2` -> $87 $79, $81 2, $01).  Set only
     * for a lone label (optionally under `<`, `>`, `^`) or a simple sum with
     * exactly one relocatable term; orca_base_value is that label's value. */
    bool     orca_base_set;
    uint16_t orca_base_seg;
    uint32_t orca_base_value;
    char     orca_base[64];
    /* Ledger ASM-229.  For an ORCA/APW object: Asm65816's postfix for an operand
     * whose *, /, |, !, .AND., .OR., .EOR., .NOT. or comparison has an import as
     * an operand (FEval SPOST, FKeep SKEXP2).  The linker evaluates it; ORCA
     * Linker exp.asm refuses only a relocatable operand (error 16). */
    uint8_t  orca_postfix_len;
    uint8_t  orca_postfix[240];
    char     orca_postfix_text[96];
} expr_result_t;

/*===========================================================================
 * Expression Context
 *===========================================================================*/

typedef struct {
    symbol_table_t *symbols;    /* Symbol table for lookups */
    bool            equate;     /* ASM-71: the operand defines a symbol (EQU,
                                 * GEQU, SET...).  A link-time difference is then
                                 * only reported (link_diff), not routed to an
                                 * extern reference: a symbol holds one value. */
    uint32_t        pc;         /* Current program counter */
    uint16_t        segment;    /* Current segment number */
    uint32_t        outer_label_id;  /* Current @-local scope counter */
    uint32_t        proc_scope_id;   /* Current per-PROC/START/DATA scope id (the
                                      * per-PROC plain alias key; 0 = seg scope) */
    bool            pass1;      /* True if first pass (forward refs ok) */
    bool            temporg;    /* ASM-66: the current segment is TEMPORG'd: its
                                 * labels hold their final addresses and a
                                 * same-segment reference gets no record. */
    bool            pc_absolute; /* ASM-73: `*` is an offset in a RECORD
                                 * template, not an address: it is no
                                 * relocatable base. */
    int             with_depth; /* Active ORCA WITH record scopes */
    char          (*with_records)[64]; /* Record-name prefixes (read-only use) */
    int             with_implicit; /* ASM-152: slot+1 of an open data record's own scope */

    /* SIG-005: when set for THIS operand (a |/>-forced reference, or a jsl/jsr
     * target), parse_primary resolves a plain label to its per-PROC alias
     * `_s<seg>_l<proc_scope_id>_name` BEFORE the per-seg first-def.  A context
     * that does not set it (zero-initialized) keeps the per-seg lookup.  The
     * ROSETTA_PROC_LOCAL_REF switch was removed by ledger ASM-184. */
    bool            proc_local_ref;
    /* SIG-009: resolve a `_`-prefixed ORCA local label to its per-PROC alias
     * `_s<seg>_l<proc_scope_id>_<name>` BEFORE the per-seg `_s<seg>_<name>` key.
     * Set by every assembler/codegen context (branches included, unlike
     * proc_local_ref which is jsl/jsr/forced-only); a miss falls straight
     * through.  The ROSETTA_LOCAL_PROC_SCOPE switch was removed by ASM-184. */
    bool            local_proc_scope;
    /* Ledger ASM-64: set only for the final emit pass of an instruction or
     * data operand.  A name found in no symbol table is then declared
     * SYM_EXTERNAL on the spot, as `IMPORT name` would have, so the operand
     * takes the import path whole -- addend, `^`/`>` shift and all.  Off for
     * conditions, counts and equates, where an undefined name stays undefined. */
    bool            implicit_extern;
    /* Ledger ASM-232.  The condition of an ORCA AIF: a label that is not
     * defined has the value $8000 and no error (Asm65816 FEval SLBEV gives it
     * TOK_ISP 1; SUSTN "use $8000 for external labels"; FSntx AIF1). */
    bool            orca_undef_8000;
    void           *symscope;   /* symscope_t* */
    /* Ledger ASM-122.  MPW `MSB ON` is in force: a character constant has
     * bit 7 of each character set (cdamenu.asm `cmp #'a'` is $E1 in TOOL.SETUP). */
    bool            msb_on;

    /* CREF tracking (optional — NULL callback if not collecting) */
    const char     *cref_file;  /* Current source file name */
    int             cref_line;  /* Current source line number */
    void          (*cref_callback)(void *user, const char *sym_name,
                                   const char *file, int line);
    void           *cref_user;  /* User data for callback */
} expr_context_t;

/*===========================================================================
 * Expression Functions
 *===========================================================================*/

/**
 * @brief Evaluate an expression
 * @param expr Expression text
 * @param ctx Expression context
 * @param result Receives evaluation result
 * @return 0 on success, -1 on error
 */
int expr_evaluate(const char *expr, const expr_context_t *ctx, expr_result_t *result);

/* Ledger ASM-70: a symbol that stands for an import plus a constant. */
void expr_symbol_set_ext_base(symbol_t *sym, const char *base);
/* ASM-235: `expr` with every name that carries an import base (or an ORCA
 * expression label) spelled out; `expr` itself when nothing changes. */
const char *expr_expand_ext_text(const char *expr, const expr_context_t *ctx,
                                 char *buf, size_t bufsz);
void expr_symbol_clear_ext_base(symbol_t *sym);
symbol_t *expr_lookup_symbol(const expr_context_t *ctx, const char *name);
bool expr_import_plus_const(const char *expr, const expr_context_t *ctx,
                            char *base, size_t basesz, int32_t *addend);
/* Ledger ASM-74: the net count of relocatable bases in an EQU operand. */
int expr_operand_net_bases(const char *expr, const expr_context_t *ctx);

/* The first identifier the most recent expr_evaluate could not find, or "" when every
 * identifier resolved (or the failure was not an undefined name). */
const char *expr_last_undefined_symbol(void);

/* Ledger ASM-204: ORCA/M label attributes in an operand.  The assembler notes
 * the length of the line that defined each label; `L:label` reads it and
 * `C:label` is 1 for a defined label, 0 otherwise.  expr_attr_reset forgets
 * every length (a new assembly).  expr_take_attr_error returns, then clears,
 * the first attribute the evaluator could not compute since the last call. */
void expr_attr_note_length(const char *name, uint32_t value, uint32_t length);
void expr_attr_reset(void);
bool expr_take_attr_error(char *text, size_t size);
/* Ledger ASM-206: `L:name` / `C:name` for conditional assembly (attr 'L' or
 * 'C').  False for L: of a name not defined yet. */
bool expr_attr_query(char attr, const char *name, const expr_context_t *ctx, int64_t *out);
/* ASM-204: the i-th data area the current segment named in USING, as its
 * segment number; false past the last. */
void expr_set_using_query(bool (*fn)(void *user, int i, uint16_t *seg), void *user);

/* ASM-64: the first name an `implicit_extern` evaluation declared external
 * since the previous call, copied to `name`; false when there was none.
 * Clears it, so each caller warns once for what its own operand imported. */
bool expr_take_implicit_import(char *name, size_t size);
/* Ledger ASM-71: a difference named a label of another segment that is not
 * global, so no record can carry it to the linker. */
bool expr_take_blocked_diff(char *name, size_t size);
/* Ledger ASM-73: an operand whose relocatable bases leave neither none nor
 * one (`A3-A1-A2`, `A1+A2`), which no relocation record can carry. */
bool expr_take_unbalanced(char *text, size_t size);
bool expr_take_reloc_op(char *text, size_t size);   /* ASM-179 */
/* ASM-229: an operand compiled to an ORCA postfix that no expression record
 * took by the end of its line (it falls back to the ASM-179 refusal). */
bool expr_take_orca_postfix(char *text, size_t size);
void expr_consume_orca_postfix(const char *text);
/* ASM-230: a relational/logical operator on a relocatable operand (or an
 * import in a form no expression record carries); read once per line. */
bool expr_take_orca_logic_refused(char *text, size_t size);
bool expr_take_orca_dot_bad(char *text, size_t size);   /* ASM-230 */
bool expr_take_orca_postfix_attr_err(char *text, size_t size);   /* ASM-231 */
bool expr_take_malformed(char *text, size_t size);  /* ASM-183 */
/* ASM-179: how the evaluator learns a segment's ORG (nonzero = the segment loads at a fixed address, so its labels
 * are known numbers).  fn returns false when the segment is not known yet. */
void expr_set_segment_org_query(bool (*fn)(void *user, uint16_t seg, uint32_t *org), void *user);

/* Explicit expression policy for the current thread. The setter returns the
 * previous policy so an assembly invocation can scope and restore it. Existing
 * callers remain MPW by default; source detection never changes this policy. */
typedef enum { EXPR_PIPE_OR = 0, EXPR_PIPE_SHIFT = 1 } expr_pipe_binding_t;
expr_pipe_binding_t expr_set_pipe_binding(expr_pipe_binding_t binding);
expr_pipe_binding_t expr_get_pipe_binding(void);
/* Ledger ASM-180: ORCA/APW additive operators (`A--B` = A-(-B)) instead of MPW `++` OR / `--` XOR. */
bool expr_set_orca_ops(bool on);
bool expr_get_orca_ops(void);
/* Clear provisional errors before final emission. Failed dependent-pipe
 * evaluations return -1 and are never cached. Existing public structs stay intact. */
void expr_reset_pipe_errors(void);
unsigned expr_get_pipe_errors(void);
const char *expr_get_pipe_error(void);
const char *expr_get_pipe_error_reason(void);

/* Macro-time evaluation has no dependency metadata. Until it can share the
 * expression evaluator, reject a selected ORCA infix pipe and record a fatal
 * final-pass diagnostic. Quoted text, logical || and unary | are unaffected. */
bool expr_check_macro_pipe_binding(const char *expr);

/**
 * @brief Parse a numeric literal
 * @param str String to parse
 * @param value Receives the value
 * @return Number of characters consumed, 0 if not a number
 */
int expr_parse_number(const char *str, int32_t *value);

/**
 * @brief Parse a character literal ('A' or "AB")
 * @param str String to parse
 * @param value Receives the value
 * @return Number of characters consumed, 0 if not a char literal
 */
int expr_parse_char(const char *str, int32_t *value);

/**
 * @brief Check if expression contains forward references
 * @param expr Expression text
 * @param ctx Expression context
 * @return true if has forward references
 */
bool expr_has_forward_refs(const char *expr, const expr_context_t *ctx);

/*===========================================================================
 * Operator Precedence
 *===========================================================================*/

/*
 * Operator precedence, LOOSEST first.  Ledger DOC-05.
 *
 * The table that stood here until 2026-08-29 was a seven-level C-shaped list in
 * which every part of the ordering was wrong: it gave `|`, `^`, `&` and the
 * shifts four distinct levels, and omitted the ternary, logical and comparison
 * levels entirely.  A reader who trusted it would predict the wrong value for
 * any mixed bitwise expression.  The real grammar is the call graph in
 * expressions.c -- the evaluator is hand-written recursive descent with no
 * separate table, so the function that handles an operator IS its level.
 *
 *   1. parse_expr         ? :                                        right
 *   2. parse_logical      || .OR. .EOR. OR EOR XOR                   left
 *   3. parse_logical_and  && .AND. AND                               left
 *   4. parse_comparison   = == != <> < <= > >=                       left
 *   5. parse_bitwise      & | ^ << >>            ONE level, left to right
 *   6. parse_term         + -                                        left
 *   7. parse_factor       * / % ** MOD                               left
 *   8. parse_unary        prefix - + ~ < > ^ ! .NOT. $C5             right
 *   9. parse_primary      literal, * (PC), symbol, ( ), &FUNC( )
 *
 * Explicit EXPR_PIPE_SHIFT moves | to the multiplication level; the table
 * above describes the default EXPR_PIPE_OR binding.
 *
 * Level 5 is the one that surprises people, and it is a deliberate ORCA/MPW
 * dialect decision, not an oversight: C gives `&`, `^`, `|` and the shifts four
 * separate levels, so `1|2&4` is 1 in C and **0** here, and `4|1<<2` is 4 in C
 * and **20** here.  The trap is that the divergence is not uniform -- `1^2&3`,
 * `4|2^1`, `8>>1&3`, `1&2|4` and `5&3^1` all agree with C by coincidence, so a
 * reader cannot learn one rule and apply it.  Parenthesise mixed bitwise
 * expressions.
 *
 * The word forms (`AND`, `OR`, `XOR`, `MOD`) are gated; see word_ops_on() and
 * word_op_mod_on().  Full specification with measurements:
 * docs/reference/EXPRESSIONS.md.
 */

#ifdef __cplusplus
}
#endif

#endif /* ASMIIGS_EXPRESSION_H */
