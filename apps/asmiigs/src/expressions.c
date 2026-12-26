/**
 * @file expressions.c
 * @brief Expression Evaluator Implementation
 */

#include "expression.h"
#include "asm_charclass.h"
#include "lib65816_util.h"
#include "symscope.h"
#include "resolve.h"        /* R-RESOLVE Phase-0 divergence instrument (ADR-0010) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Platform compatibility for case-insensitive string functions */
#ifdef _MSC_VER
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#else
#include <strings.h>  /* strcasecmp, strncasecmp on POSIX */
#endif

/*===========================================================================
 * Iteration 55: Character Class Lookup Table
 * Bits: 0x01=space, 0x02=digit, 0x04=alpha, 0x08=alnum, 0x10=hexdigit
 *===========================================================================*/

#define CC_SPACE   0x01
#define CC_DIGIT   0x02
#define CC_ALPHA   0x04
#define CC_ALNUM   (CC_DIGIT | CC_ALPHA)
#define CC_XDIGIT  0x10

static const uint8_t g_expr_charclass[256] = {
    /* 0x00-0x0F: control chars */
    0, 0, 0, 0, 0, 0, 0, 0, 0, CC_SPACE, CC_SPACE, CC_SPACE, CC_SPACE, CC_SPACE, 0, 0,
    /* 0x10-0x1F: control chars */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x20-0x2F: space ! " # $ % & ' ( ) * + , - . / */
    CC_SPACE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x30-0x3F: 0-9 : ; < = > ? */
    CC_DIGIT|CC_XDIGIT, CC_DIGIT|CC_XDIGIT, CC_DIGIT|CC_XDIGIT, CC_DIGIT|CC_XDIGIT,
    CC_DIGIT|CC_XDIGIT, CC_DIGIT|CC_XDIGIT, CC_DIGIT|CC_XDIGIT, CC_DIGIT|CC_XDIGIT,
    CC_DIGIT|CC_XDIGIT, CC_DIGIT|CC_XDIGIT, 0, 0, 0, 0, 0, 0,
    /* 0x40-0x4F: @ A-O */
    0, CC_ALPHA|CC_XDIGIT, CC_ALPHA|CC_XDIGIT, CC_ALPHA|CC_XDIGIT, CC_ALPHA|CC_XDIGIT,
    CC_ALPHA|CC_XDIGIT, CC_ALPHA|CC_XDIGIT, CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA,
    CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA,
    /* 0x50-0x5F: P-Z [ \ ] ^ _ */
    CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA,
    CC_ALPHA, CC_ALPHA, CC_ALPHA, 0, 0, 0, 0, 0,
    /* 0x60-0x6F: ` a-o */
    0, CC_ALPHA|CC_XDIGIT, CC_ALPHA|CC_XDIGIT, CC_ALPHA|CC_XDIGIT, CC_ALPHA|CC_XDIGIT,
    CC_ALPHA|CC_XDIGIT, CC_ALPHA|CC_XDIGIT, CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA,
    CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA,
    /* 0x70-0x7F: p-z { | } ~ DEL */
    CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA, CC_ALPHA,
    CC_ALPHA, CC_ALPHA, CC_ALPHA, 0, 0, 0, 0, 0,
    /* 0x80-0xFF: high bytes; the letters among them are asm_is_letter's
     * (asm_charclass.h), so the table and every other name test agree */
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
};

/* Fast character class macros */
#define EXPR_ISSPACE(c)  (g_expr_charclass[(uint8_t)(c)] & CC_SPACE)
#define EXPR_ISDIGIT(c)  (g_expr_charclass[(uint8_t)(c)] & CC_DIGIT)
#define EXPR_ISALPHA(c)  ((g_expr_charclass[(uint8_t)(c)] & CC_ALPHA) || asm_is_letter(c))
#define EXPR_ISALNUM(c)  ((g_expr_charclass[(uint8_t)(c)] & CC_ALNUM) || asm_is_letter(c))
#define EXPR_ISXDIGIT(c) (g_expr_charclass[(uint8_t)(c)] & CC_XDIGIT)

/* Iteration 55: Hex digit value lookup (0xFF = invalid) */
static const uint8_t g_hexval[256] = {
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255, /* 0x00-0x0F */
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255, /* 0x10-0x1F */
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255, /* 0x20-0x2F */
      0,  1,  2,  3,  4,  5,  6,  7,  8,  9,255,255,255,255,255,255, /* 0x30-0x3F: 0-9 */
    255, 10, 11, 12, 13, 14, 15,255,255,255,255,255,255,255,255,255, /* 0x40-0x4F: A-F */
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255, /* 0x50-0x5F */
    255, 10, 11, 12, 13, 14, 15,255,255,255,255,255,255,255,255,255, /* 0x60-0x6F: a-f */
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255, /* 0x70-0x7F */
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255, /* 0x80+ */
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255
};

#define EXPR_HEXVAL(c) (g_hexval[(uint8_t)(c)])

/*===========================================================================
 * Number Parsing
 *===========================================================================*/

/* Ledger Appendix B ASM-33: set when the last literal had significant bits
 * beyond 32.  The value stays the low 32 bits (unchanged output); parse_primary
 * turns this into the ASM-30 arithmetic-overflow report so the site is located
 * instead of truncated silently. */
static bool expr_literal_wide = false;

int expr_parse_number(const char *str, int32_t *value) {
    if (!str || !value) return 0;

    expr_literal_wide = false;
    const char *p = str;
    /* Phase 12 — A10: accumulate in uint32_t to avoid signed-overflow
     * UB on full 32-bit literals like `$8000_0000`.  Cast to int32_t at
     * return; sign-extension semantics preserved via the integer-form
     * assignment to the int32_t* output. */
    uint32_t result = 0;
    int consumed = 0;

    /* Skip leading whitespace */
    while (EXPR_ISSPACE(*p)) {  /* Iteration 55 */
        p++;
        consumed++;
    }

    if (!*p) return 0;

    /* Check for different bases */
    if (*p == '$' || (p[0] == '0' && (p[1] == 'x' || p[1] == 'X'))) {
        /* Hexadecimal */
        if (*p == '$') {
            p++;
            consumed++;
        } else {
            p += 2;
            consumed += 2;
        }

        if (!EXPR_ISXDIGIT(*p)) return 0;  /* Iteration 55 */

        while (EXPR_ISXDIGIT(*p) || *p == '_') {  /* v2.1.0: underscore separators */
            if (*p != '_') {
                if (result >> 28) expr_literal_wide = true;
                result = (result << 4) | (uint32_t)EXPR_HEXVAL(*p);
            }
            p++;
            consumed++;
        }
    } else if (*p == '%' || (p[0] == '0' && (p[1] == 'b' || p[1] == 'B'))) {
        /* Binary */
        if (*p == '%') {
            p++;
            consumed++;
        } else {
            p += 2;
            consumed += 2;
        }

        if (*p != '0' && *p != '1') return 0;

        while (*p == '0' || *p == '1' || *p == '_') {  /* v2.1.0: underscore separators */
            if (*p != '_') {
                if (result >> 31) expr_literal_wide = true;
                result = (result << 1) | (uint32_t)(*p - '0');
            }
            p++;
            consumed++;
        }
    } else if (*p == '@') {
        /* Octal (ORCA/MPW style: @77) */
        p++;
        consumed++;

        if (*p < '0' || *p > '7') return 0;

        while ((*p >= '0' && *p <= '7') || *p == '_') {  /* v2.1.0: underscore separators */
            if (*p != '_') {
                if (result >> 29) expr_literal_wide = true;
                result = (result << 3) | (uint32_t)(*p - '0');
            }
            p++;
            consumed++;
        }
    } else if (EXPR_ISDIGIT(*p)) {  /* Iteration 55 */
        /* Decimal */
        while (EXPR_ISDIGIT(*p) || *p == '_') {  /* v2.1.0: underscore separators */
            if (*p != '_') {
                if (result > (UINT32_MAX - (uint32_t)(*p - '0')) / 10u)
                    expr_literal_wide = true;
                result = result * 10 + (uint32_t)(*p - '0');
            }
            p++;
            consumed++;
        }
    } else {
        return 0;
    }

    /* Final cast: uint32_t → int32_t.  Implementation-defined for the
     * high bit (in practice all our targets reinterpret-cast cleanly).
     * Pre-fix the accumulator was int32_t and left-shifting into the
     * sign bit was UB per C11+. */
    *value = (int32_t)result;
    return consumed;
}

/* Ledger ASM-128, ASM-192: a backslash in a character constant is an ordinary character in every dialect.  ORCA/M
 * 2.0 p. 315 defines the constant by its delimiters and the doubled delimiter only; AsmIIGS has no escapes either
 * (Apple's Installer assembles `ScriptHelpEnd equ '\\'`, Installer.Equates:474, as $5C5C).  The
 * ROSETTA_CHAR_ESCAPES switch that turned on C escapes is gone. */

/* Ledger ASM-182: ORCA/M 2.0 Assembler Reference p. 315: a character constant is delimited by ' or ", a doubled
 * delimiter inside is the delimiter, and a constant of more than four characters takes the FIRST four ('This is a
 * character constant' = 1416128883 = $54686973).  MPW IIGS files keep the rules below. */
static int expr_parse_char_orca(const char *str, int32_t *value) {
    char q = str[0];
    const char *p = str + 1;
    uint32_t acc = 0;
    int nchars = 0;
    while (*p) {
        if (*p == q) {
            if (p[1] != q) break;
            p++;                                  /* doubled delimiter: the delimiter itself */
        }
        if (nchars < 4) acc = (acc << 8) | (uint8_t)*p;
        nchars++;
        p++;
    }
    if (*p != q || nchars == 0) return 0;         /* unterminated, or '' */
    *value = (int32_t)acc;
    return (int)(p - str) + 1;
}

int expr_parse_char(const char *str, int32_t *value) {
    if ((str[0] == '\'' || str[0] == '"') && expr_get_orca_ops())
        return expr_parse_char_orca(str, value);   /* ASM-182 */
    if (!str || !value) return 0;

    const char *p = str;
    int consumed = 0;

    if (*p == '\'') {
        /* Character constant: one OR MORE chars packed big-endian (first char =
         * most significant), ORCA/M convention. 'R' -> $52; 'RT' -> $5254 (R high,
         * T low; emitted LE as 54 52). Previously only a SINGLE char was accepted
         * and a 2-char literal like `no_screen equ 'RT'` / `cmp #'RT'` fell through
         * to "missing closing quote" -> returned 0 (the GS.OS GQuit splash hang). */
        p++;
        consumed++;
        /* ORCA/M source commonly spells the backslash character as `'\'`.
         * Unlike C, backslash is not inherently an escape introducer in this
         * three-byte form; accepting it literally is required by Desk Manager,
         * Menu Manager, and LaserWriter sources. */
        if (p[0] == '\\' && p[1] == '\'') {
            *value = '\\';
            return consumed + 2;
        }
        uint32_t acc = 0;
        int nchars = 0;
        /* A doubled quote inside the literal is the quote character (MPW spells it four quotes in a row; unit A5). */
        while (*p && (*p != '\'' || p[1] == '\'')) {
            uint8_t ch;
            if (*p == '\'') {
                ch = '\'';
                p += 2; consumed += 2;
            } else {
                ch = (uint8_t)*p;
                p++; consumed++;
            }
            acc = (acc << 8) | ch;
            nchars++;
        }
        if (nchars == 0) return 0;  /* Empty character literal '' */
        if (*p == '\'') {
            consumed++;
            *value = (int32_t)acc;
            return consumed;
        }
        return 0;  /* Missing closing quote */
    }

    if (*p == '"') {
        /* Two-character string (16-bit value) */
        p++;
        consumed++;

        if (!p[0] || !p[1]) return 0;

        /* Low byte first, then high byte (little-endian) */
        *value = ((unsigned char)p[1] << 8) | (unsigned char)p[0];
        p += 2;
        consumed += 2;

        if (*p == '"') {
            consumed++;
            return consumed;
        }
        return 0;
    }

    return 0;
}

/*===========================================================================
 * Expression Evaluation (Recursive Descent Parser)
 *===========================================================================*/

#define MAX_EXPR_DEPTH 64

/* Recursion depth tracking */
static int expr_depth = 0;
static bool expr_overflow = false;
/* Ledger ASM-10: set by the /, % and \ guards in parse_factor(). */
static bool expr_div_zero = false;

/* Ledger ASM-30: set by the checked arithmetic below. Signed overflow in C is
 * undefined, not "wraps" -- `left += right` on int32_t traps under UBSan and is
 * a licence for the optimiser everywhere else. These helpers do the arithmetic
 * in unsigned form (defined 2's-complement wrap, byte-identical to what a
 * release build already emitted) and record that it wrapped. */
static bool expr_arith_overflow = false;

static expr_pipe_binding_t expr_pipe_binding = EXPR_PIPE_OR;   /* SAFE-STRCPY-TLS: no thread storage */

expr_pipe_binding_t expr_set_pipe_binding(expr_pipe_binding_t binding) {
    expr_pipe_binding_t previous = expr_pipe_binding;
    expr_pipe_binding = binding == EXPR_PIPE_SHIFT ? EXPR_PIPE_SHIFT : EXPR_PIPE_OR;
    return previous;
}

expr_pipe_binding_t expr_get_pipe_binding(void) {
    return expr_pipe_binding;
}

/* Ledger ASM-180: the additive-operator dialect, set per source file with the pipe binding (assembler.c
 * expr_dialect_sync).  MPW IIGS reads an adjacent `++` as inclusive OR and `--` as exclusive OR (ASM-169, ASM-127:
 * shipped Installer/DOS3.3.FST bytes).  ORCA/M and APW have no such operators: a simple expression is
 * `[sign] term {(+|-|.OR.|.EOR.) term}` and a factor may carry a sign (CPW/APW Assembler Reference 6/20/86 p. 4-8), so
 * `A--B` is A-(-B) and `A++B` is A+(+B). */
static bool expr_orca_ops = false;   /* SAFE-STRCPY-TLS: no thread storage */

bool expr_set_orca_ops(bool on) {
    bool previous = expr_orca_ops;
    expr_orca_ops = on;
    return previous;
}

bool expr_get_orca_ops(void) {
    return expr_orca_ops;
}

/* Ledger ASM-178.  Set when expr_normalize_shift has turned an ORCA `F|N` into a relocation (or a constant), so the
 * dependent-pipe refusal below does not fire for it.  Reset by expr_evaluate. */
static bool expr_pipe_normalized = false;   /* SAFE-STRCPY-TLS: no thread storage */

/* Track dependencies at each value lookup, before cancellation or another
 * operator can hide them. General relocatable pipe emission is not implemented. */
static bool expr_pipe_seen;
static bool expr_pipe_dependent;
static bool expr_refs_pc;
/* Ledger ASM-217: set by expr_net_reloc_count -- every relocatable term of the
 * last scan lies in one segment (true for none). */
static bool expr_net_one_segment = true;
/* Ledger ASM-219: the one segment whose relocatable terms net to +1 while every other segment's
 * net to 0, from the last scan (expr_net_sole_set false when there is none, or a weighted equate
 * term made the per-segment count unreliable).  `lab2-lab2+other` addresses other's segment. */
static bool expr_net_sole_set = false;
static uint16_t expr_net_sole_seg = 0;
static symbol_t *expr_net_sole_sym = NULL;
static char expr_net_sole_name[64];
#define EXPR_NET_SEGS 16
static uint16_t expr_net_seg_id[EXPR_NET_SEGS];
static int expr_net_seg_net[EXPR_NET_SEGS];
static symbol_t *expr_net_seg_sym[EXPR_NET_SEGS];
static char expr_net_seg_name[EXPR_NET_SEGS][64];   /* source spelling of seg_sym */
static int expr_net_nsegs;
static bool expr_net_seg_overflow;
/* Ledger ASM-218: every segment's relocatable terms cancel (true for none), from the last scan. */
static bool expr_net_all_cancel = true;
static void expr_net_seg_add(uint16_t seg, int d, symbol_t *sym, const char *name)
{
    int i;
    for (i = 0; i < expr_net_nsegs; i++)
        if (expr_net_seg_id[i] == seg) break;
    if (i == expr_net_nsegs) {
        if (expr_net_nsegs == EXPR_NET_SEGS) { expr_net_seg_overflow = true; return; }
        expr_net_seg_id[i] = seg; expr_net_seg_net[i] = 0; expr_net_seg_sym[i] = NULL;
        expr_net_seg_name[i][0] = '\0'; expr_net_nsegs++;
    }
    expr_net_seg_net[i] += d;
    if (d > 0 && sym) {
        expr_net_seg_sym[i] = sym;
        safe_strcpy(expr_net_seg_name[i], name ? name : "", sizeof(expr_net_seg_name[i]));
    }
}
/* ASM-179: whether a bitwise or multiplicative operator had an address as an operand (expr_note_op; read at the end
 * of expr_evaluate). */
static bool expr_bitwise_reloc;
static bool expr_muldiv_reloc;
static bool expr_pipe_syntax_error;
static const char *expr_parse_end;
static bool expr_pipe_first_malformed;
static bool expr_pipe_first_macro;
static unsigned expr_pipe_errors;
static char expr_pipe_first_error[256];

void expr_reset_pipe_errors(void) {
    expr_pipe_errors = 0;
    expr_pipe_first_error[0] = '\0';
    expr_pipe_first_malformed = false;
    expr_pipe_first_macro = false;
}
unsigned expr_get_pipe_errors(void) { return expr_pipe_errors; }
const char *expr_get_pipe_error(void) { return expr_pipe_first_error; }
const char *expr_get_pipe_error_reason(void) {
    if (expr_pipe_first_macro) return "unsupported ORCA pipe shift in macro-time expression";
    return expr_pipe_first_malformed ? "malformed ORCA pipe expression"
                                     : "unsupported dependent ORCA pipe shift";
}

static bool expr_symbol_value(symbol_table_t *symbols, const char *name,
                              uint32_t *value) {
    symbol_t *sym = symtab_lookup(symbols, name);
    if (sym && (sym->type == SYM_EXTERNAL || !(sym->flags & SYMF_ABSOLUTE)))
        expr_pipe_dependent = true;
    if (!sym || !(sym->flags & SYMF_DEFINED)) return false;
    if (value) *value = sym->value;
    return true;
}

/* ORCA/M FEval EV3A-EV3F: positive counts shift left; -1..-256 shift
 * arithmetically right. Counts outside that range yield zero. The original
 * byte loops wrap left shifts and retain the sign through long right shifts. */
static int32_t expr_orca_shift(int32_t value, int32_t count) {
    if (count >= 0)
        return count < 32 ? (int32_t)((uint32_t)value << count) : 0;
    if (count < -256) return 0;
    unsigned int right = (unsigned int)-count;
    if (right >= 32) return value < 0 ? -1 : 0;
    uint32_t shifted = (uint32_t)value >> right;
    if (value < 0) shifted |= UINT32_MAX << (32 - right);
    return (int32_t)shifted;
}


static int32_t expr_add_ck(int32_t a, int32_t b) {
    int32_t r = (int32_t)((uint32_t)a + (uint32_t)b);
    /* Overflow iff the operands agree in sign and the result disagrees. */
    if (((a ^ r) & (b ^ r)) < 0) expr_arith_overflow = true;
    return r;
}

static int32_t expr_sub_ck(int32_t a, int32_t b) {
    int32_t r = (int32_t)((uint32_t)a - (uint32_t)b);
    /* Overflow iff the operands differ in sign and the result differs from a. */
    if (((a ^ b) & (a ^ r)) < 0) expr_arith_overflow = true;
    return r;
}

static int32_t expr_mul_ck(int32_t a, int32_t b) {
    int64_t w = (int64_t)a * (int64_t)b;   /* cannot overflow int64 */
    if (w > (int64_t)INT32_MAX || w < (int64_t)INT32_MIN) expr_arith_overflow = true;
    return (int32_t)(uint32_t)(uint64_t)w;
}

/* Unary minus and &ABS. `-INT32_MIN` has no representable result; the wrap is
 * INT32_MIN itself, which is what the release build produced before. */
static int32_t expr_neg_ck(int32_t a) {
    if (a == INT32_MIN) { expr_arith_overflow = true; return INT32_MIN; }
    return -a;
}

/* Counts primaries (numbers, char literals, symbols, PC, parenthesised groups)
 * that actually matched during one expr_evaluate call. Zero means the parser
 * produced its value out of nothing -- see the `malformed` handling in
 * expr_evaluate. Needed in addition to the "consumed no characters" test
 * because a leading unary operator DOES advance the pointer: `LDA #!` consumed
 * the `!` and then silently fabricated a zero operand. */
static int expr_primary_hits = 0;
/* Ledger ASM-183: a primary asked for at the END of the operand (`5+`, `x*`): a dangling operator, whose missing
 * right operand was silently 0. */
static bool expr_primary_dangling = false;
/* Name of the first identifier the last expr_evaluate could not find ("" if none).  A
 * separate accessor rather than result->undefined_sym: that field already has other
 * meanings and other readers. */
static char expr_first_undefined[64];

/*===========================================================================
 * Ledger ASM-204.  ORCA/M label attributes.
 *
 * "An attribute is coded as an attribute letter, a colon, and the label or
 * symbolic parameter it is to evaluate ... Attributes may be used in operands
 * in the same way that a constant is used."  "The count attribute of a defined
 * label is one" (undefined: zero).  "The length attribute of a label is the
 * number of bytes generated by the line that defined the label."  (ORCA/M 2.0
 * Assembler Reference pp. 343-344.)  In the 2.1.0 source FEval.asm SATRB
 * returns LBL/1 for a label found in the segment's table; FPas1 sets
 * LLBL = LENGTH, the bytes of the line itself (zero for EQU and other
 * directives that generate nothing, FSntx).
 *
 * The lexer read `l:back` as the identifier `l`, made it an implicit import
 * and dropped `:back`: every Asm.mac DW/PRINT length byte assembled as 0
 * with rc 0.  Symbolic parameters (`L:&p`, `C:&p`) are the macro
 * preprocessor's and never reach here.
 *
 * Lengths are keyed by the label as written plus its value.  Every scoped
 * alias of one label carries the same value, so a reference reaches the
 * length whichever rung of the ladder binds it.  The rewrite runs at the
 * public entry points, before any scanner sees the text, so the attribute is
 * an absolute constant: no relocation, no implicit import.
 *===========================================================================*/
/* Ledger SAFE-STRCPY-TLS.  These were thread-local; asmiigs runs one thread
 * (nothing in the tree creates one).  GCC 16.1 (MSYS2 ucrt64), -O3 -flto,
 * native Windows TLS, compiled the inlined safe_strcpy loops on them against
 * the .tls section's template address (an absolute constant) instead of the
 * thread's block (gs:0x58): a copy FROM one read the template's zeros, and
 * the copy INTO expr_attr_err wrote the template, so the message was lost.
 * Plain file statics have one address, and the thread storage bought nothing. */
typedef struct { char *key; uint32_t length; } expr_attr_len_t;
static expr_attr_len_t *expr_attr_tab;
static size_t expr_attr_n, expr_attr_cap;
static char expr_attr_err[256];
static bool expr_attr_undef;
/* Ledger ASM-231.  An emitted ORCA operand's L:/T: of a label not in the
 * segment: Asm65816 FEval SATRB LB4 makes it an operand (TOK_ISP 3/4) that
 * FKeep KP5-KP6 writes as $84/$85 + name.  expr_attr_value notes it here and
 * expr_evaluate takes the postfix; the old tool_gap text is kept for a form
 * the postfix compiler does not take. */
static bool expr_attr_ext_seen;
static char expr_attr_ext_err[256];
static bool expr_attr_probe;       /* postfix compiler asking: no notes */
static bool expr_attr_last_local;
static char expr_attr_undef_name[64];
static bool (*expr_using_fn)(void *user, int i, uint16_t *seg);
static void *expr_using_user;

void expr_set_using_query(bool (*fn)(void *user, int i, uint16_t *seg), void *user) {
    expr_using_fn = fn;
    expr_using_user = user;
}

static uint32_t expr_attr_hash(const char *s) {
    uint32_t h = 2166136261u;
    while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; }
    return h;
}

static void expr_attr_key(char *out, size_t n, const char *name, uint32_t value) {
    size_t i = 0;
    for (; name[i] && i + 12 < n; i++) out[i] = (char)tolower((unsigned char)name[i]);
    snprintf(out + i, n - i, "\x1f%08X", (unsigned)value);
}

static expr_attr_len_t *expr_attr_slot(const char *key, bool create) {
    if (create && (expr_attr_n + 1) * 2 >= expr_attr_cap) {
        size_t ncap = expr_attr_cap ? expr_attr_cap * 2 : 1024;
        expr_attr_len_t *nt = (expr_attr_len_t *)calloc(ncap, sizeof(*nt));
        if (!nt) return NULL;
        for (size_t i = 0; i < expr_attr_cap; i++) {
            if (!expr_attr_tab[i].key) continue;
            size_t j = expr_attr_hash(expr_attr_tab[i].key) & (ncap - 1);
            while (nt[j].key) j = (j + 1) & (ncap - 1);
            nt[j] = expr_attr_tab[i];
        }
        free(expr_attr_tab);
        expr_attr_tab = nt;
        expr_attr_cap = ncap;
    }
    if (!expr_attr_cap) return NULL;
    size_t m = expr_attr_cap - 1, i = expr_attr_hash(key) & m;
    while (expr_attr_tab[i].key) {
        if (strcmp(expr_attr_tab[i].key, key) == 0) return &expr_attr_tab[i];
        i = (i + 1) & m;
    }
    if (!create) return NULL;
    size_t kl = strlen(key) + 1;
    char *k = (char *)malloc(kl);
    if (!k) return NULL;
    memcpy(k, key, kl);
    expr_attr_tab[i].key = k;
    expr_attr_tab[i].length = 0;
    expr_attr_n++;
    return &expr_attr_tab[i];
}

void expr_attr_note_length(const char *name, uint32_t value, uint32_t length) {
    if (!name || !name[0]) return;
    char key[96];
    expr_attr_key(key, sizeof(key), name, value);
    expr_attr_len_t *e = expr_attr_slot(key, true);
    if (e) e->length = length;
}

void expr_attr_reset(void) {
    for (size_t i = 0; i < expr_attr_cap; i++) free(expr_attr_tab[i].key);
    free(expr_attr_tab);
    expr_attr_tab = NULL;
    expr_attr_n = expr_attr_cap = 0;
    expr_attr_err[0] = '\0';
}

bool expr_take_attr_error(char *text, size_t size) {
    if (!expr_attr_err[0]) return false;
    if (text && size) safe_strcpy(text, expr_attr_err, size);
    expr_attr_err[0] = '\0';
    return true;
}

static bool expr_attr_name_char(char c) {
    return EXPR_ISALNUM(c) || c == '_' || c == '~' || c == '@' || c == '$';
}

static uint32_t expr_attr_value(char a, const char *name, const expr_context_t *ctx) {
    resolve_result_t rr;
    bool found = false;
    symbol_t *sym = NULL;
    uint32_t value = 0;
    if (ctx && ctx->symbols) {
        found = resolve_symbol_instance(ctx, name, RESOLVE_LADDER_FULL, &rr);
        if (found) { sym = symtab_lookup(ctx->symbols, rr.key); value = rr.value; }
        if (!found) {
            /* An IMPORT is no ladder binding (it has no value); it is
             * still a label of another assembly. */
            symbol_t *g = symtab_lookup(ctx->symbols, name);
            if (g && g->type == SYM_EXTERNAL) { found = true; sym = g; }
        }
    }
    bool local = found &&
        (!sym || ((sym->flags & SYMF_DEFINED) && sym->type != SYM_EXTERNAL));
    /* "USING ... access to local labels within a given data area" (p. 334):
     * FEval SLCHK finds them with their LBL.  asmiigs leaves an operand's
     * reference to them to the linker (an earlier segment's reference may
     * already have made the bare name an implicit import, ASM-64), so look
     * in each USING'd area's own segment scope when the ladder found no
     * definition here. */
    for (int ui = 0; !local && expr_using_fn && ctx && ctx->symbols && ctx->symscope; ui++) {
        uint16_t useg;
        if (!expr_using_fn(expr_using_user, ui, &useg)) break;
        if (!useg) continue;
        char ukey[160];
        symscope_make_key((symscope_t *)ctx->symscope, name, SYMSCOPE_SEG,
                          useg, 0, ukey, sizeof(ukey));
        symbol_t *u = symtab_lookup(ctx->symbols, ukey);
        if (u && (u->flags & SYMF_DEFINED) && u->type != SYM_EXTERNAL) {
            found = local = true; sym = u; value = u->value;
        }
    }
    expr_attr_last_local = local;               /* ASM-231 */
    if (a == 'C') return local ? 1u : 0u;       /* SATRB LB2 / LB4-LB7 */
    if (expr_attr_probe && !local) return 0;
    if (a == 'T' && local) {
        if (!expr_attr_err[0])
            snprintf(expr_attr_err, sizeof(expr_attr_err),
                     "T:%s: the type attribute of a label is not supported (tool_gap, ledger ASM-204)",
                     name);
        return 0;
    }
    if (!local) {
        /* SATRB LB4: a label not in the segment's table goes to the linker
         * as an OMF length-attribute expression (FKeep KP5).  asmiigs does
         * not write that expression.  An imported name, or one still unknown
         * on the final emit pass (implicit_extern, ASM-64), is refused here:
         * left unresolved, the operand would take the implicit-import path
         * and reference a symbol named `l`. */
        if ((found || (ctx && ctx->implicit_extern)) &&
            expr_orca_ops && ctx && ctx->implicit_extern && !ctx->pass1) {
            expr_attr_ext_seen = true;                  /* ASM-231 */
            if (!expr_attr_ext_err[0])
                snprintf(expr_attr_ext_err, sizeof(expr_attr_ext_err),
                         "%c:%s: the label is not defined in this segment; its %s attribute goes to the linker in an ORCA/APW expression record, which this object or operand form cannot carry (ledger ASM-231, ASM-204)",
                         a, name, a == 'T' ? "type" : "length");
        } else if (found || (ctx && ctx->implicit_extern)) {
            if (!expr_attr_err[0])
                snprintf(expr_attr_err, sizeof(expr_attr_err),
                         "%c:%s: the label is not defined in this segment; ORCA/M passes its %s attribute to the linker as an expression, which asmiigs does not write (tool_gap, ledger ASM-204)",
                         a, name, a == 'T' ? "type" : "length");
        } else {
            expr_attr_undef = true;
            if (!expr_attr_undef_name[0])
                safe_strcpy(expr_attr_undef_name, name, sizeof(expr_attr_undef_name));
        }
        return 0;
    }
    char key[96];
    expr_attr_key(key, sizeof(key), name, value);
    expr_attr_len_t *e = expr_attr_slot(key, false);
    return e ? e->length : 0u;     /* no note: a line that generated nothing */
}

/* Ledger ASM-206.  The same attributes for conditional assembly: AIF in a
 * macro (the preprocessor asks the assembler's symbol callback for
 * `C:name`) and open-code AIF.  "The count attribute of a defined label is
 * one" held only for names in the unscoped table, so `AIF C:back,.x` with
 * `back` a label of the segment read 0 and fell through. */
bool expr_attr_query(char attr, const char *name, const expr_context_t *ctx, int64_t *out) {
    char a = (char)toupper((unsigned char)attr);
    if ((a != 'L' && a != 'C') || !name || !name[0]) return false;
    bool saved = expr_attr_undef;
    expr_attr_undef = false;
    uint32_t v = expr_attr_value(a, name, ctx);
    bool undef = expr_attr_undef;
    expr_attr_undef = saved;
    if (undef) return false;
    if (out) *out = (int64_t)v;
    return true;
}

/* Rewrite every ORCA `L:label`, `C:label` and `T:label` outside quotes to its
 * decimal value.  Returns `expr` itself when nothing changed (or the result
 * would not fit). */
static const char *expr_attr_rewrite(const char *expr, const expr_context_t *ctx,
                                     char *buf, size_t bufsz) {
    if (!expr_orca_ops || !expr || !strchr(expr, ':')) return expr;
    size_t o = 0;
    bool changed = false;
    char q = 0;
    const char *s = expr;
    while (*s) {
        if (q) {
            if (*s == q) q = 0;
        } else if (*s == '\'' || *s == '"') {
            q = *s;
        } else {
            char a = (char)toupper((unsigned char)*s);
            if ((a == 'L' || a == 'C' || a == 'T') && s[1] == ':' &&
                (s == expr || !expr_attr_name_char(s[-1])) &&
                (EXPR_ISALPHA(s[2]) || s[2] == '_' || s[2] == '~')) {
                char name[64];
                size_t n = 0;
                const char *e = s + 2;
                while (*e && expr_attr_name_char(*e)) {
                    if (n < sizeof(name) - 1) name[n++] = *e;
                    e++;
                }
                name[n] = '\0';
                char num[16];
                int k = snprintf(num, sizeof(num), "%u",
                                 (unsigned)expr_attr_value(a, name, ctx));
                if (k < 0 || o + (size_t)k >= bufsz) return expr;
                memcpy(buf + o, num, (size_t)k);
                o += (size_t)k;
                s = e;
                changed = true;
                continue;
            }
        }
        if (o + 1 >= bufsz) return expr;
        buf[o++] = *s++;
    }
    if (!changed) return expr;
    buf[o] = '\0';
    return buf;
}
/* First name declared external by `implicit_extern` since the last
 * expr_take_implicit_import() (ASM-64). */
static char expr_implicit_import[64];
/* ASM-71: the first non-global label of another segment that a difference
 * needed since the last expr_take_blocked_diff(). */
static char expr_blocked_diff[64];
/* ASM-179: the first operand since the last expr_take_reloc_op() whose relocatable or imported value went through a
 * bitwise (& | ^ ++ -- **) or multiplicative (* / % // MOD) operator. */
static char expr_reloc_op[96];
/* ASM-230: a name followed by a '.' that starts no ORCA dotted operator. */
static char expr_orca_dot_bad[96];

bool expr_take_orca_dot_bad(char *text, size_t size) {
    if (!expr_orca_dot_bad[0]) return false;
    if (text && size) safe_strcpy(text, expr_orca_dot_bad, size);
    expr_orca_dot_bad[0] = '\0';
    return true;
}
/* ASM-73: the first operand since the last expr_take_unbalanced() whose
 * relocatable bases neither cancel nor leave exactly one. */
static char expr_unbalanced[96];

static void expr_enter(void) {
    expr_depth++;
    if (expr_depth > MAX_EXPR_DEPTH) {
        expr_overflow = true;
    }
}

static void expr_leave(void) {
    expr_depth--;
}

/* Forward declarations */
static int32_t parse_expr(const char **p, const expr_context_t *ctx, bool *resolved);
static int32_t parse_logical(const char **p, const expr_context_t *ctx, bool *resolved);
static int32_t parse_comparison(const char **p, const expr_context_t *ctx, bool *resolved);
static int32_t parse_bitwise(const char **p, const expr_context_t *ctx, bool *resolved);
static int32_t parse_term(const char **p, const expr_context_t *ctx, bool *resolved);
static int32_t parse_factor(const char **p, const expr_context_t *ctx, bool *resolved);
static int32_t parse_unary(const char **p, const expr_context_t *ctx, bool *resolved);
static int32_t parse_primary(const char **p, const expr_context_t *ctx, bool *resolved);

/* Depth-guarded recursion into parse_expr for nested sub-expressions
 * (parenthesised groups and every &FUNC(...) argument).  The &-function
 * branch of parse_primary previously called parse_expr directly, bypassing
 * the MAX_EXPR_DEPTH guard, so pathological nesting such as
 * &HIBYTE(&HIBYTE(&HIBYTE(...))) could recurse without bound.  Routing all
 * those sub-parses through here re-arms the overflow check uniformly. */
static int32_t parse_expr_arg(const char **p, const expr_context_t *ctx, bool *resolved) {
    expr_enter();
    if (expr_overflow) {
        expr_leave();
        *resolved = false;
        return 0;  /* Nesting too deep */
    }
    int32_t v = parse_expr(p, ctx, resolved);
    expr_leave();
    return v;
}

static void skip_ws(const char **p) {
    while (**p && EXPR_ISSPACE(**p)) (*p)++;  /* Iteration 55 */
}

/* ORCA dotted boolean operators: .AND. .OR. .EOR. .NOT.
 *
 * ORCA (Asm.asm TOKLIST) recognizes ONLY the dotted forms for boolean/logic;
 * it has no bitwise &/|/^ at all (its | and ! are bit-SHIFTs).  Each dotted op
 * boolean-NORMALIZES its operands to 0/1 first (FEval SLOGK) before the bit op,
 * so `5 .AND. 2` == 1 (logical), not 0.  Precedence (FEval ICP table):
 *   .NOT. = 4 (unary, with -)            -> handled in parse_unary
 *   .AND. = 3                            -> handled in parse_logical_and
 *   .OR. / .EOR. = 2                     -> handled in parse_logical
 *
 * CORRECTION (2026-08-29, ledger DOC-05).  The two lines above used to read
 * "-> handled in parse_factor" and "-> handled in parse_term", i.e. at the
 * `* /` and `+ -` levels.  That is not where they are handled and never was:
 * `match_dotted_op(p, "AND")` is in parse_logical_and and `"OR"`/`"EOR"` are in
 * parse_logical, both ABOVE parse_comparison.  The distinction is not academic
 * -- it decides how `a = b .AND. c` groups.  ORCA's ICP numbers 3 and 2 are
 * kept because they are the reference dialect's own numbering, but they index
 * ORCA's operator table, not this evaluator's call graph; the two happen to
 * collide on 2 and 3 and mean different things.  The full nine-level ordering
 * is in expression.h and docs/reference/EXPRESSIONS.md.
 * We KEEP the existing C-style &/|/^ (MPW-superset, bitwise) untouched.
 *
 * match_dotted_op: if *p points at the given dotted operator (case-insensitive),
 * consume it and return 1; else leave *p untouched and return 0.  `op` is the
 * inner token WITHOUT the surrounding dots, e.g. "AND".
 */
static int match_dotted_op(const char **p, const char *op) {
    const char *q = *p;
    if (*q != '.') return 0;
    q++;
    size_t i = 0;
    while (op[i]) {
        char c = *q;
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        if (c != op[i]) return 0;
        q++;
        i++;
    }
    if (*q != '.') return 0;
    q++;
    *p = q;
    return 1;
}

/* ROSETTA_WORD_OPS (default-ON, set 0 for legacy differential runs): match a BARE word operator (ORCA/MPW
 * IIgs-assembler form where AND/OR/EOR/XOR are BITWISE operators written as
 * words, e.g. `display_buffer AND $FFFF` to mask the low 16 bits — as opposed
 * to the dotted `.AND.` which is boolean-normalizing). Case-insensitive; the
 * caller has already skip_ws'd. Requires a word boundary AFTER the token (next
 * char is NOT an identifier char) so a symbol like `android`/`ORG`/`ANDY` is
 * never mistaken for an operator. Only invoked in OPERATOR position (after a
 * left operand), so a bare symbol named AND is still read as a symbol by
 * parse_primary. Consumes the token on match. */
static int match_word_op(const char **p, const char *op) {
    const char *q = *p;
    size_t i = 0;
    while (op[i]) {
        char c = *q;
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        if (c != op[i]) return 0;
        q++; i++;
    }
    char n = *q;
    if (asm_is_letter(n) ||
        (n >= '0' && n <= '9') || n == '_' || n == '.') return 0;  /* not a whole word */
    *p = q;
    return 1;
}

/* SIG-030 / ORCA/M word operators: bare AND/OR/EOR/XOR and MOD (modulo,
 * multiplicative precedence) are always recognized.  `dp_end MOD 2` (DP.a:90)
 * used to drop MOD and pass the left operand through, making the System
 * Loader seg one byte long.  The ROSETTA_WORD_OPS and ROSETTA_WORD_OP_MOD
 * switches that turned them off were removed by ledger ASM-184. */
static int32_t expr_bool_norm(int32_t v) { return v ? 1 : 0; }

/* Primary: number, symbol, character, or parenthesized expression */
static int32_t parse_primary_inner(const char **p, const expr_context_t *ctx, bool *resolved);

/* Thin wrapper that records whether a primary actually matched anything.
 * Pointer movement is the test: every real primary consumes at least one
 * character, and the fallthrough paths consume none. */
static int32_t parse_primary(const char **p, const expr_context_t *ctx, bool *resolved) {
    skip_ws(p);
    const char *before = *p;
    int32_t v = parse_primary_inner(p, ctx, resolved);
    if (*p != before) expr_primary_hits++;
    else if (*before == '\0') expr_primary_dangling = true;   /* ASM-183 */
    return v;
}

static int32_t parse_primary_inner(const char **p, const expr_context_t *ctx, bool *resolved) {
    skip_ws(p);

    int32_t value = 0;
    int consumed;

    /* Current PC: * or $ */
    if (**p == '*') {
        (*p)++;
        expr_pipe_dependent = true;
        expr_refs_pc = true;
        return ctx ? ctx->pc : 0;
    }

    /* `@` + alphanumerics is ONE lexeme.  It is an octal literal only if every
     * character after the `@` is an octal digit AND no label of that name is
     * defined in the current @ scope; anything else (`@5_2`, `@8`, `@09`, a
     * label that the scope defines) is an @-local label reference.  A token's
     * meaning must not depend on which pass reads it, so the one case a pass
     * cannot decide - an all-octal token with no definition YET, in pass 1 - is
     * not guessed: it is reported UNRESOLVED (like any forward reference), the
     * layout is sized conservatively, and the settled passes, which see every
     * label of the scope, read it as the label or as the octal literal.  (It
     * used to be read as octal in pass 1 for good: a forward `bcc @10` became a
     * branch to address 8 and was expanded, FIRST_PRINCIPLES 1.2.) */
    bool at_digit_local = false;
    bool at_digit_provisional = false;
    if (**p == '@' && (*p)[1] >= '0' && (*p)[1] <= '9') {
        const char *q = *p;
        char candidate[64];
        size_t n = 0;
        bool all_octal = true;
        while (*q && (EXPR_ISALNUM(*q) || *q == '_' || *q == '@') &&
               n < sizeof(candidate) - 1) {
            if (n > 0 && (*q < '0' || *q > '7')) all_octal = false;
            candidate[n++] = *q++;
        }
        candidate[n] = '\0';
        if (!all_octal) {
            at_digit_local = true;
        } else if (ctx && ctx->symbols && ctx->segment > 0) {
            char scoped[128];
            symscope_make_key((symscope_t *)ctx->symscope, candidate,
                              SYMSCOPE_OUTER, (uint16_t)ctx->segment,
                              ctx->outer_label_id, scoped, sizeof(scoped));
            at_digit_local = symtab_lookup(ctx->symbols, scoped) != NULL;
            at_digit_provisional = !at_digit_local && ctx->pass1;
        }
    }

    /* Number (skipped for an `@` lexeme that is a local-label reference) */
    if (!at_digit_local) {
        consumed = expr_parse_number(*p, &value);
        if (consumed > 0) {
            if (expr_literal_wide) {      /* ASM-33: report, keep the low 32 bits */
                expr_arith_overflow = true;
                expr_literal_wide = false;
            }
            *p += consumed;
            if (at_digit_provisional && resolved) *resolved = false;
            return value;
        }
    }

    /* Character literal */
    consumed = expr_parse_char(*p, &value);
    if (consumed > 0) {
        *p += consumed;
        /* Ledger ASM-122.  Under MSB ON every character of the constant has
         * bit 7 set: Apple's TOOL.SETUP holds cdamenu.asm's `cmp #'a'` as
         * $E1 and `lda #' '` as $A0. */
        if (ctx && ctx->msb_on) {
            uint32_t v = (uint32_t)value, m = 0;
            for (int sh = 0; sh < 32; sh += 8)
                if ((v >> sh) & 0xFFu) m |= 0x80u << sh;
            value = (int32_t)(v | m);
        }
        return value;
    }

    /* Parenthesized expression (parse_expr_arg re-arms the depth guard) */
    if (**p == '(') {
        (*p)++;
        value = parse_expr_arg(p, ctx, resolved);
        skip_ws(p);
        if (**p == ')') (*p)++;
        else expr_pipe_syntax_error = true;
        return value;
    }

    /* Rosetta expression functions: &DEFINED(sym), &HIBYTE(x), &LOBYTE(x), etc. */
    if (**p == '&') {
        const char *start = *p;
        (*p)++;  /* Skip & */

        /* Check for &DEFINED(sym) - returns 1 if symbol defined, 0 otherwise */
        if (strncasecmp(*p, "DEFINED", 7) == 0 && ((*p)[7] == '(' || EXPR_ISSPACE((*p)[7]))) {
            *p += 7;
            skip_ws(p);
            if (**p == '(') {
                (*p)++;
                skip_ws(p);

                /* Extract symbol name */
                char sym_name[64];
                size_t len = 0;
                while (**p && **p != ')' && !EXPR_ISSPACE(**p) && len < sizeof(sym_name) - 1) {
                    sym_name[len++] = **p;
                    (*p)++;
                }
                sym_name[len] = '\0';

                skip_ws(p);
                if (**p == ')') (*p)++;

                /* Check if symbol is defined (try scoped name for locals) */
                if (ctx && ctx->symbols) {
                    uint32_t dummy;
                    symscope_t *ss = (symscope_t *)ctx->symscope;
                    if (sym_name[0] == '@' && ctx->segment > 0) {
                        char scoped[128];
                        symscope_make_key(ss, sym_name, SYMSCOPE_OUTER,
                                          (uint16_t)ctx->segment,
                                          ctx->outer_label_id,
                                          scoped, sizeof(scoped));
                        if (symtab_get_value(ctx->symbols, scoped, &dummy))
                            return 1;
                    }
                    if ((sym_name[0] == '.' || sym_name[0] == '@' ||
                         sym_name[0] == '_') && ctx->segment > 0) {
                        char scoped[128];
                        symscope_make_key(ss, sym_name, SYMSCOPE_SEG,
                                          (uint16_t)ctx->segment, 0,
                                          scoped, sizeof(scoped));
                        if (symtab_get_value(ctx->symbols, scoped, &dummy))
                            return 1;
                    }
                    return symtab_get_value(ctx->symbols, sym_name, &dummy) ? 1 : 0;
                }
                return 0;
            }
        }

        /* Check for &HIBYTE(x) - extract high byte */
        if (strncasecmp(*p, "HIBYTE", 6) == 0 && (*p)[6] == '(') {
            *p += 7;  /* Skip HIBYTE( */
            int32_t val = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            return (val >> 8) & 0xFF;
        }

        /* Check for &LOBYTE(x) - extract low byte */
        if (strncasecmp(*p, "LOBYTE", 6) == 0 && (*p)[6] == '(') {
            *p += 7;  /* Skip LOBYTE( */
            int32_t val = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            return val & 0xFF;
        }

        /* Check for &BANK(x) - extract bank byte */
        if (strncasecmp(*p, "BANK", 4) == 0 && (*p)[4] == '(') {
            *p += 5;  /* Skip BANK( */
            int32_t val = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            return (val >> 16) & 0xFF;
        }

        /* Check for &HIGH(x) - alias for HIBYTE */
        if (strncasecmp(*p, "HIGH", 4) == 0 && (*p)[4] == '(') {
            *p += 5;
            int32_t val = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            return (val >> 8) & 0xFF;
        }

        /* Check for &LOW(x) - alias for LOBYTE */
        if (strncasecmp(*p, "LOW", 3) == 0 && (*p)[3] == '(') {
            *p += 4;
            int32_t val = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            return val & 0xFF;
        }

        /* Check for &UPCASE(c) - convert character to uppercase */
        if (strncasecmp(*p, "UPCASE", 6) == 0 && (*p)[6] == '(') {
            *p += 7;
            int32_t val = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            /* Convert to uppercase if lowercase letter */
            if (val >= 'a' && val <= 'z') {
                return val - 32;
            }
            return val;
        }

        /* Check for &LOWCASE(c) - convert character to lowercase */
        if (strncasecmp(*p, "LOWCASE", 7) == 0 && (*p)[7] == '(') {
            *p += 8;
            int32_t val = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            /* Convert to lowercase if uppercase letter */
            if (val >= 'A' && val <= 'Z') {
                return val + 32;
            }
            return val;
        }

        /* Check for &BITCOUNT(x) - count number of set bits */
        if (strncasecmp(*p, "BITCOUNT", 8) == 0 && (*p)[8] == '(') {
            *p += 9;
            int32_t val = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            /* Count bits using Brian Kernighan's algorithm */
            int count = 0;
            uint32_t v = (uint32_t)val;
            while (v) {
                v &= v - 1;
                count++;
            }
            return count;
        }

        /* Check for &LOG2(x) - floor of log base 2 */
        if (strncasecmp(*p, "LOG2", 4) == 0 && (*p)[4] == '(') {
            *p += 5;
            int32_t val = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            if (val <= 0) return 0;
            int log = 0;
            uint32_t v = (uint32_t)val;
            while (v >>= 1) log++;
            return log;
        }

        /* Check for &ISPOW2(x) - returns 1 if x is power of 2 */
        if (strncasecmp(*p, "ISPOW2", 6) == 0 && (*p)[6] == '(') {
            *p += 7;
            int32_t val = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            return (val > 0 && (val & (val - 1)) == 0) ? 1 : 0;
        }

        /* Check for &MIN(a,b) - minimum of two values */
        if (strncasecmp(*p, "MIN", 3) == 0 && (*p)[3] == '(') {
            *p += 4;
            int32_t a = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ',') (*p)++;
            int32_t b = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            return (a < b) ? a : b;
        }

        /* Check for &MAX(a,b) - maximum of two values */
        if (strncasecmp(*p, "MAX", 3) == 0 && (*p)[3] == '(') {
            *p += 4;
            int32_t a = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ',') (*p)++;
            int32_t b = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            return (a > b) ? a : b;
        }

        /* Check for &ABS(x) - absolute value */
        if (strncasecmp(*p, "ABS", 3) == 0 && (*p)[3] == '(') {
            *p += 4;
            int32_t val = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            return (val < 0) ? expr_neg_ck(val) : val;
        }

        /* Check for &SGN(x) - sign of value (-1, 0, or 1) */
        if (strncasecmp(*p, "SGN", 3) == 0 && (*p)[3] == '(') {
            *p += 4;
            int32_t val = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            return (val < 0) ? -1 : (val > 0) ? 1 : 0;
        }

        /* Check for &NOT(x) - logical NOT (returns 1 if x==0, else 0) */
        if (strncasecmp(*p, "NOT", 3) == 0 && (*p)[3] == '(') {
            *p += 4;
            int32_t val = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            return (val == 0) ? 1 : 0;
        }

        /* &STRLEN('string') / &LEN('string') -- length of a character value.
         *
         * Ledger ASM-36.  Two defects here, both silent.
         *
         * (1) `&LEN` -- ORCA/M's own spelling, and the one Apple's macro
         *     libraries use -- was not recognised at all, so it fell through to
         *     the symbol path and produced an UNRESOLVED zero.
         * (2) An UNQUOTED argument returned 0 "for now".  That is exactly the
         *     shape a macro produces: `&hexStr setc &arg` stores the argument's
         *     character value without quotes, so `&len(&hexStr)` arrives here
         *     as `&len(ff0000000Fff)`.  ORCA/M answers 12; we answered 0.
         *
         * Together they disabled the `hex` macro that GS/OS uses to write pixel
         * maps -- qdaux, scrap and GQuit for icons, UniDisk3.5 for SmartPort
         * parameter lists:
         *     if (&len(&hexStr) AND 1) <> 0 then
         *     aerror 'Odd number of bytes in HEX directive'
         * With &LEN unresolved the guard could not do its job, so every icon
         * definition in those modules went through unchecked -- and once AERROR
         * started gating the exit status (ASM-34) the same broken &LEN made the
         * guard fire on data that is perfectly even.
         *
         * For an unquoted argument the ARGUMENT TEXT is the character value, so
         * count it: scan to the matching `)`, honouring nesting and quotes, and
         * measure the trimmed span.  A quoted argument keeps the old counting
         * (escape-aware) exactly. */
        if ((strncasecmp(*p, "STRLEN", 6) == 0 && (*p)[6] == '(') ||
            (strncasecmp(*p, "LEN", 3) == 0 && (*p)[3] == '(')) {
            *p += (strncasecmp(*p, "STRLEN", 6) == 0) ? 7 : 4;
            skip_ws(p);

            int32_t len = 0;
            char quote_char = **p;

            if (quote_char == '\'' || quote_char == '"') {
                (*p)++;  /* Skip opening quote */

                /* Count characters until closing quote */
                while (**p && **p != quote_char) {
                    /* Handle escape sequences */
                    if (**p == '\\' && (*p)[1]) {
                        (*p)++;  /* Skip backslash */
                    }
                    len++;
                    (*p)++;
                }

                if (**p == quote_char) (*p)++;  /* Skip closing quote */
            } else {
                /* Unquoted: the argument text IS the character value. */
                const char *start = *p;
                int depth = 0;
                char inq = 0;
                while (**p) {
                    char c = **p;
                    if (inq) {
                        if (c == inq) inq = 0;
                    } else if (c == '\'' || c == '"') {
                        inq = c;
                    } else if (c == '(') {
                        depth++;
                    } else if (c == ')') {
                        if (depth == 0) break;
                        depth--;
                    }
                    (*p)++;
                }
                const char *end = *p;
                while (end > start && (end[-1] == ' ' || end[-1] == '\t')) end--;
                len = (int32_t)(end - start);
            }

            skip_ws(p);
            if (**p == ')') (*p)++;
            return len;
        }

        /* Check for &RGB565(r,g,b) - pack 8-bit RGB to 16-bit RGB565 */
        if (strncasecmp(*p, "RGB565", 6) == 0 && (*p)[6] == '(') {
            *p += 7;
            int32_t r = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ',') (*p)++;
            int32_t g = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ',') (*p)++;
            int32_t b = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            /* Clamp to 0-255, then pack: RRRRRGGGGGGBBBBB */
            if (r < 0) r = 0;
            if (r > 255) r = 255;
            if (g < 0) g = 0;
            if (g > 255) g = 255;
            if (b < 0) b = 0;
            if (b > 255) b = 255;
            return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
        }

        /* Check for &RGB888(r,g,b) - pack 8-bit RGB to 24-bit $RRGGBB */
        if (strncasecmp(*p, "RGB888", 6) == 0 && (*p)[6] == '(') {
            *p += 7;
            int32_t r = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ',') (*p)++;
            int32_t g = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ',') (*p)++;
            int32_t b = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            if (r < 0) r = 0;
            if (r > 255) r = 255;
            if (g < 0) g = 0;
            if (g > 255) g = 255;
            if (b < 0) b = 0;
            if (b > 255) b = 255;
            return (r << 16) | (g << 8) | b;
        }

        /* Check for &BANKADDR(bank, offset) - construct 24-bit address */
        if (strncasecmp(*p, "BANKADDR", 8) == 0 && (*p)[8] == '(') {
            *p += 9;
            int32_t bank = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ',') (*p)++;
            int32_t offset = parse_expr_arg(p, ctx, resolved);
            skip_ws(p);
            if (**p == ')') (*p)++;
            if ((uint32_t)offset > 0xFFFF && ctx && !ctx->pass1) {
                fprintf(stderr,
                    "warning: BANKADDR offset $%X exceeds 16 bits — masked to $%04X\n",
                    (unsigned)offset, (unsigned)(offset & 0xFFFF));
            }
            return (int32_t)(((uint32_t)bank << 16) | ((uint32_t)offset & 0xFFFF));
        }

        /* Not a recognized function - might be macro variable, restore pointer */
        *p = start + 1;  /* Skip just the & */
    }

    /* Bare `NOT(x)` -- the same function as `&NOT(x)` above, without the `&`.
     *
     * This is exactly the shape of ASM-36 further up (`&LEN` unrecognised, so
     * it fell through to the symbol path and produced an UNRESOLVED zero), one
     * spelling further on: the &-form was handled inside the `&` block and the
     * bare form was not handled at all.
     *
     * The bare spelling is the one Apple's own sources use.  `IOPDefs.aii` in
     * the System 7.1 ROM tree defines assert as a macro:
     *
     *     macro
     *     assert  &boolExpr
     *     if      not(&Eval(&boolExpr)) then
     *     aerror  &concat('Assertion Failed - ',&boolExpr)
     *     endif
     *     endm
     *
     * `not(...)` there resolved to zero, so `if 0 then` never guarded anything
     * and `aerror` fired unconditionally -- all 120 asserts across IOPKernel
     * (7), ADBDriver (13) and SWIMDriver (92) failed regardless of whether
     * their predicate held.  Every one of those predicates is in fact true,
     * and the operands were being computed correctly the whole time.
     *
     * `NOTE`, `NOTHING` and friends are unaffected: the `(` must follow
     * immediately, and a symbol cannot be applied to an argument list. */
    if (strncasecmp(*p, "NOT", 3) == 0 && (*p)[3] == '(') {
        *p += 4;
        int32_t val = parse_expr_arg(p, ctx, resolved);
        skip_ws(p);
        if (**p == ')') (*p)++;
        return (val == 0) ? 1 : 0;
    }

    /* Symbol (including local labels starting with . or :, private labels with ~, macro vars with &) */
    if (EXPR_ISALPHA(**p) || **p == '_' || **p == '@' || **p == '?' || **p == '.' || **p == ':' || **p == '~' || **p == '&') {
        char sym_name[64];
        size_t len = 0;
        /* Handle leading period, colon, tilde, at-sign, or ampersand for local/private/macro labels */
        if (**p == '.' || **p == ':') {
            sym_name[len++] = '.';  /* Normalize : to . internally */
            (*p)++;
        } else if (**p == '~') {
            sym_name[len++] = '~';  /* Keep tilde for private labels */
            (*p)++;
        } else if (**p == '@') {
            sym_name[len++] = '@';  /* Keep @ for MPW-style local labels */
            (*p)++;
        } else if (**p == '&') {
            /* MPW macro variable - skip the & prefix, symbol stored without it */
            (*p)++;
        }
        /* ORCA permits embedded '~' and '$' in ordinary identifiers
         * (Format~Vol, @cmd_$800A).  A leading '$' remains a hex literal and
         * a leading '~' remains the private-label/unary form handled above. */
        /* Ledger ASM-03: these loops CONSUME every character but only STORE
         * the first 63, so a longer reference silently becomes a shorter name
         * -- and can then resolve to a different, real symbol.  The definition
         * side now refuses long labels, so a truncated reference can only ever
         * match the wrong thing.  Track it and say so. */
        bool ref_truncated = false;
        while (**p && (EXPR_ISALNUM(**p) || **p == '_' || **p == '@' ||
                       **p == '~' || **p == '$')) {
            if (len < sizeof(sym_name) - 1) {
                sym_name[len++] = **p;
            } else {
                ref_truncated = true;
            }
            (*p)++;
        }
        /* Handle RECORD.field notation - if next char is . followed by letter,
         * include it as part of the symbol name for record field access */
        /* Ledger ASM-230: not in ORCA/APW, whose labels hold no '.' (Asm65816
         * Forml.asm SANID), so `k.and.$ff` is k .AND. $FF. */
        while (!expr_orca_ops && **p == '.' && (EXPR_ISALPHA((*p)[1]) || (*p)[1] == '_')) {
            if (len < sizeof(sym_name) - 1) {
                sym_name[len++] = '.';
            } else {
                ref_truncated = true;
            }
            (*p)++;
            while (**p && (EXPR_ISALNUM(**p) || **p == '_')) {
                if (len < sizeof(sym_name) - 1) {
                    sym_name[len++] = **p;
                } else {
                    ref_truncated = true;
                }
                (*p)++;
            }
        }
        if (expr_orca_ops && **p == '.') {   /* ASM-230: SANID ends the label here */
            const char *q = *p;
            if (!match_dotted_op(&q, "AND") && !match_dotted_op(&q, "OR") &&
                !match_dotted_op(&q, "EOR") && !match_dotted_op(&q, "NOT")) {
                sym_name[len < sizeof(sym_name) ? len : sizeof(sym_name) - 1] = '\0';
                if (ctx && !ctx->pass1 && !expr_orca_dot_bad[0])
                    snprintf(expr_orca_dot_bad, sizeof(expr_orca_dot_bad), "%s.", sym_name);
                set_error("'%s.': an ORCA/APW label holds no '.' (Asm65816 SANID), and "
                          "'.' here starts no .AND. .OR. .EOR. or .NOT. operator: operand "
                          "syntax (ledger ASM-230)", sym_name);
                if (resolved) *resolved = false;
                return 0;
            }
        }
        if (ref_truncated) {
            set_error("symbol reference longer than %u characters: '%s...' "
                      "would be truncated and could resolve to a different "
                      "symbol", (unsigned)(sizeof(sym_name) - 1), sym_name);
            if (resolved) *resolved = false;
            return 0;
        }
        sym_name[len] = '\0';

        /* Bare BANKADDR(bank, offset) without & prefix */
        if (strcasecmp(sym_name, "BANKADDR") == 0) {
            skip_ws(p);
            if (**p == '(') {
                (*p)++;
                int32_t bank = parse_expr_arg(p, ctx, resolved);
                skip_ws(p);
                if (**p == ',') (*p)++;
                int32_t offset = parse_expr_arg(p, ctx, resolved);
                skip_ws(p);
                if (**p == ')') (*p)++;
                return (int32_t)(((uint32_t)bank << 16) | ((uint32_t)offset & 0xFFFF));
            }
        }

        /* Bug 322: Bare DEFINED(sym) without & prefix — ORCA/M compatibility */
        if (strcasecmp(sym_name, "DEFINED") == 0) {
            skip_ws(p);
            if (**p == '(') {
                (*p)++;
                skip_ws(p);
                char def_sym[64];
                size_t dlen = 0;
                while (**p && **p != ')' && !EXPR_ISSPACE(**p) && dlen < sizeof(def_sym) - 1) {
                    def_sym[dlen++] = **p;
                    (*p)++;
                }
                def_sym[dlen] = '\0';
                skip_ws(p);
                if (**p == ')') (*p)++;
                if (ctx && ctx->symbols) {
                    uint32_t dummy;
                    return symtab_get_value(ctx->symbols, def_sym, &dummy) ? 1 : 0;
                }
                return 0;
            }
        }

        /* Look up symbol — try segment+outer-label scoped name first for
         * @-local labels, then segment-scoped for dot/tilde locals, then
         * unscoped as last resort. Match the scoping from
         * codegen_define_label. */
        if (ctx && ctx->symbols) {
            uint32_t sym_val;
            symscope_t *ss = (symscope_t *)ctx->symscope;
            /* ADR-0010 Phase-0: record this resolution for the ladder-divergence
             * tally. No-op unless ROSETTA_RESOLVE_TRACE is set; pure observer. */
            resolve_trace(ctx, sym_name, 2);
            /* Ledger ASM-232: an external label is $8000 too (SUSTN). */
            if (ctx->orca_undef_8000) {
                symbol_t *xs = symtab_lookup(ctx->symbols, sym_name);
                if (xs && xs->type == SYM_EXTERNAL) return 0x8000;
            }
            if (sym_name[0] == '@' && ctx->segment > 0) {
                char scoped_name[128];
                /* S-SCOPE chokepoint (byte-identical string ON or OFF). */
                symscope_make_key(ss, sym_name, SYMSCOPE_OUTER,
                                  (uint16_t)ctx->segment, ctx->outer_label_id,
                                  scoped_name, sizeof(scoped_name));
                bool found = expr_symbol_value(ctx->symbols, scoped_name, &sym_val);
                if (found) {
                    if (ctx->cref_callback)
                        ctx->cref_callback(ctx->cref_user, scoped_name,
                                           ctx->cref_file, ctx->cref_line);
                    return (int32_t)sym_val;
                }
                /* Fall through to segment-scoped, then unscoped */
            }
            /* SIG-009: a `_`/`.` ORCA local
             * resolves to its per-PROC alias `_s<seg>_l<proc_scope_id>_<name>`
             * BEFORE the per-seg key below — so `bcc _1` in one PROC does not
             * pick up a FOREIGN PROC's `_1` (the per-seg MULTIDEF first-def that
             * mis-targeted the branch to LoadNum's `_1` -> skipped cont18a).
             * Additive: a miss falls straight through to the per-seg/unscoped
             * lookups, so flag-off is byte-identical. */
            if (ctx->local_proc_scope &&
                (sym_name[0] == '_' || sym_name[0] == '.') &&
                ctx->segment > 0) {
                char scoped_name[128];
                symscope_make_key(ss, sym_name, SYMSCOPE_OUTER,
                                  (uint16_t)ctx->segment,
                                  sym_name[0] == '.' ? ctx->outer_label_id
                                                     : ctx->proc_scope_id,
                                  scoped_name, sizeof(scoped_name));
                if (expr_symbol_value(ctx->symbols, scoped_name, &sym_val)) {
                    if (ctx->cref_callback)
                        ctx->cref_callback(ctx->cref_user, scoped_name,
                                           ctx->cref_file, ctx->cref_line);
                    return (int32_t)sym_val;
                }
            }
            if ((sym_name[0] == '.' || sym_name[0] == '@' ||
                 sym_name[0] == '_') && ctx->segment > 0) {
                char scoped_name[128];
                symscope_make_key(ss, sym_name, SYMSCOPE_SEG,
                                  (uint16_t)ctx->segment, 0,
                                  scoped_name, sizeof(scoped_name));
                if (expr_symbol_value(ctx->symbols, scoped_name, &sym_val)) {
                    if (ctx->cref_callback)
                        ctx->cref_callback(ctx->cref_user, scoped_name,
                                           ctx->cref_file, ctx->cref_line);
                    return (int32_t)sym_val;
                }
                /* Scoped lookup failed; fall through to unscoped */
            }
            /* WITH introduces record members into the active lexical scope.
             * Prefer the innermost member over a PROC's own label and over an
             * unrelated file/segment symbol with the same bare name.  Ledger
             * ASM-158: the relocation-class and operand-metadata lookups already
             * put WITH first; this resolver put the PROC-local alias first, so a
             * PROC label shadowing a field gave the label's value with the
             * field's addressing mode.  Apple's pascal.fst.aii p_create_date
             * (`WITH globals`, own `temp dc.w 0`) stores to globals.temp, $0166,
             * in Disk_3 SYSTEM/FSTS/PASCAL.FST. */
            if (ctx->with_records && ctx->with_depth > 0 &&
                strchr(sym_name, '.') == NULL) {
                for (int wi = ctx->with_depth - 1; wi >= 0; wi--) {
                    char qualified[160];
                    snprintf(qualified, sizeof(qualified), "%s.%s",
                             ctx->with_records[wi], sym_name);
                    if (wi + 1 == ctx->with_implicit) {   /* ASM-152 */
                        symbol_t *dm = symtab_lookup(ctx->symbols, qualified);
                        if (!dm || !(dm->flags & SYMF_DATA_MEMBER)) continue;
                    }
                    if (expr_symbol_value(ctx->symbols, qualified, &sym_val)) {
                        if (ctx->cref_callback)
                            ctx->cref_callback(ctx->cref_user, qualified,
                                               ctx->cref_file, ctx->cref_line);
                        return (int32_t)sym_val;
                    }
                }
            }
            /* SIG-005: a |/>-forced or jsl/jsr reference
             * to a reused plain PROC-local label binds THAT PROC's own instance
             * (per-PROC alias `_s<seg>_l<proc_id>_name`) BEFORE the per-seg
             * first-def below — mirroring the branch/jmp relaxer. Gated
             * (ctx->proc_local_ref) + additive: a miss falls straight through to
             * the existing SYMSCOPE_SEG/global lookups, so a label with no per-PROC
             * alias — and the whole flag-off corpus — is byte-unchanged. Plain-alpha
             * only (the alias is defined only for plain labels, per
             * codegen_define_label). */
            if (ctx->segment > 0 &&
                (asm_is_letter(sym_name[0]))) {
                char scoped_name[128];
                symscope_make_key((symscope_t *)ctx->symscope, sym_name,
                                  SYMSCOPE_OUTER, (uint16_t)ctx->segment,
                                  ctx->proc_scope_id, scoped_name, sizeof(scoped_name));
                if (expr_symbol_value(ctx->symbols, scoped_name, &sym_val)) {
                    if (ctx->cref_callback)
                        ctx->cref_callback(ctx->cref_user, scoped_name,
                                           ctx->cref_file, ctx->cref_line);
                    return (int32_t)sym_val;
                }
            }
            /* ASM-FIX-003: plain (alpha-initial) labels are PROC-local; try the
             * per-segment scoped name first.  Scoped-first-then-global is self-
             * correcting: ENTRY/PROC names have no `_s<seg>_` entry, so they fall
             * through to the unscoped global lookup below. */
            if (ctx->segment > 0 &&
                (asm_is_letter(sym_name[0]))) {
                char scoped_name[128];
                symscope_make_key((symscope_t *)ctx->symscope, sym_name,
                                  SYMSCOPE_SEG, (uint16_t)ctx->segment, 0,
                                  scoped_name, sizeof(scoped_name));
                if (expr_symbol_value(ctx->symbols, scoped_name, &sym_val)) {
                    if (ctx->cref_callback)
                        ctx->cref_callback(ctx->cref_user, scoped_name,
                                           ctx->cref_file, ctx->cref_line);
                    return (int32_t)sym_val;
                }
            }
            if (expr_symbol_value(ctx->symbols, sym_name, &sym_val)) {
                if (ctx->cref_callback)
                    ctx->cref_callback(ctx->cref_user, sym_name,
                                       ctx->cref_file, ctx->cref_line);
                return (int32_t)sym_val;
            }
            /* Ledger ASM-64.  ORCA/M makes a name a segment does not define an
             * external reference, and asmiigs says it does ("treated as
             * external").  Only a lone name ever got a relocation (ASM-51), and
             * without its `^` shift; `>ext+2`, `#ext+6` and `DC I4'ext+8'`
             * assembled as the constants 2, 6 and 8, exit 0.  `IMPORT ext`
             * produced every one correctly, so declare it exactly that way and
             * let the rest of the evaluation take the import path. */
            if (ctx->implicit_extern && ctx->symbols &&
                !symtab_lookup(ctx->symbols, sym_name) &&
                symtab_define(ctx->symbols, sym_name, 0, SYM_EXTERNAL, 0)) {
                if (!expr_implicit_import[0])
                    safe_strcpy(expr_implicit_import, sym_name,
                                sizeof(expr_implicit_import));
                expr_pipe_dependent = true;
                return 0;
            }
            /* Ledger ASM-232: Asm65816 SUSTN, an undefined label is $8000. */
            if (ctx->orca_undef_8000)
                return 0x8000;
            /* Undefined symbol */
            expr_pipe_dependent = true;
            if (!expr_first_undefined[0])
                safe_strcpy(expr_first_undefined, sym_name, sizeof(expr_first_undefined));
            *resolved = false;
            return 0;
        }
        expr_pipe_dependent = true;
        return 0;
    }

    expr_pipe_syntax_error = true;
    return 0;
}

/* ============================ R3 ROSETTA_TRACE_SYM ============================
 * Default-OFF, READ-ONLY reloc/EXPR chain tracer (the campaign's slow "wrong runtime
 * value -> why did asmiigs emit these bytes" source-pin, collapsed to a build flag).
 * `ROSETTA_TRACE_SYM=<name>[,<name>...]`, each name optionally `<name>@<hexpc>` to narrow
 * to a site: for every emitted operand referencing <name> (incl. the `>Sym`/`>Sym+const`/
 * `Sym>>N` forms) asmiigs dumps the full base-loss chain -- the source construct + the
 * EXPR-eval DECISION here, and the reloc record + final bytes in codegen.c/dir_data.c.
 * Pure stderr observers: emit NO bytes, mutate NO result field -> byte_identity_floor is
 * unaffected (gated, off by default). Self-contained per emit TU (no new
 * TU/header); these three helpers are duplicated per emit-TU by design. */
static bool trace_sym_want(const char *name, uint32_t pc) {
    const char *v = getenv("ROSETTA_TRACE_SYM");
    if (!v || !v[0] || !name || !name[0]) return false;
    size_t nlen = strlen(name);
    for (const char *p = v; *p; ) {
        while (*p == ',' || *p == ' ' || *p == '\t') p++;
        if (!*p) break;
        const char *tok = p;
        while (*p && *p != ',') p++;                 /* [tok,p) = one list entry */
        const char *at = tok;
        while (at < p && *at != '@') at++;
        size_t mlen = (size_t)(at - tok);
        while (mlen && (tok[mlen-1] == ' ' || tok[mlen-1] == '\t')) mlen--;
        if (mlen != nlen || strncmp(tok, name, nlen) != 0) continue;
        if (at < p && *at == '@') {                  /* narrow to a site pc */
            uint32_t want = (uint32_t)strtoul(at + 1, NULL, 16) & 0xFFFFFFu;
            uint32_t here = pc & 0xFFFFFFu;
            if (here == want || (here > want && here < want + 8u)) return true;
        } else {
            return true;                             /* bare-name match */
        }
    }
    return false;
}
/* Leading symbol identifier of an operand expression (skips a leading byte/bank/force
 * operator so `>Sym+const`, `Sym>>8`, `|Sym`, `^Sym`, `#Sym` all yield `Sym`). */
static const char *trace_lead_sym(const char *expr, char *buf, size_t bufsz) {
    if (bufsz) buf[0] = '\0';
    if (!expr || !bufsz) return buf;
    const char *s = expr;
    while (*s == ' ' || *s == '\t') s++;
    while (*s=='^'||*s=='<'||*s=='>'||*s=='|'||*s=='!'||*s=='#') { s++; while (*s==' '||*s=='\t') s++; }
    size_t i = 0;
    while (*s && i + 1 < bufsz &&
           (asm_is_letter(*s)||(*s>='0'&&*s<='9')||
            *s=='_'||*s=='.'||*s=='@'||*s=='~'||*s==':'||*s=='$')) {
        buf[i++] = *s++;
    }
    buf[i] = '\0';
    return buf;
}
/* First-seen gate: true the FIRST time `key` appears (per process) -> one trace line per
 * site across the pass-1/2 + ASM_LAYOUT_SETTLE re-walks. */
static bool trace_seen_once(const char *key) {
    static const char *seen[1024]; static int nseen = 0;
    for (int i = 0; i < nseen; i++)
        if (seen[i] && strcmp(seen[i], key) == 0) return false;
    if (nseen < 1024) { const char *k = strdup(key ? key : "?"); if (k) seen[nseen++] = k; }
    return true;
}

/* Unary: - ~ < > ^ */
static int32_t parse_unary(const char **p, const expr_context_t *ctx, bool *resolved) {
    skip_ws(p);

    /* Existing unary | forces an address; it is not an infix shift. The
     * instruction parser normally removes it, while DC passes it through. */
    while (expr_pipe_binding == EXPR_PIPE_SHIFT && **p == '|' && (*p)[1] != '|') {
        (*p)++;
        skip_ws(p);
    }

    /* GS/OS ORCA/M one's-complement operator: the source stores it as the high-ASCII
     * byte $C5 (e.g. `and #<$C5>linear_mode` = "clear the linear bit", i.e. AND with
     * ~mask). asmiigs historically had no case for $C5, so it fell through to
     * parse_primary and read "\xC5<symbol>" as an unknown symbol → 0 → `and #$00`,
     * which WIPES the accumulator instead of clearing one bit (in gquit this cleared
     * the $C029 bank-latch bit, breaking every later toolbox call). Treat $C5 exactly
     * like '~' (bitwise NOT); codegen then takes the operand-width low byte(s), giving
     * `and #$BF` for ~$40 — byte-identical to golden. Compare as unsigned: $C5 is
     * negative in a signed char. This is native ORCA/M source syntax; the
     * ROSETTA_NOT_C5=0 switch was removed by ledger ASM-184. */
    if ((unsigned char)**p == 0xC5) {
        (*p)++;
        return ~parse_unary(p, ctx, resolved);
    }
    /* Ledger ASM-133.  The same `≈` in a file re-saved as UTF-8 is E2 89 88
     * (ProDOS.FST:208 `dirEntry_clean equ ≈dirEntry_dirty`); as ASM-35 does
     * for the relational glyphs, both encodings of one source assemble alike.
     * It was read as part of an unknown name: `lda #dirEntry_clean` became
     * A9 00 00 where PRO.FST has A9 F7 FF. */
    if ((unsigned char)(*p)[0] == 0xE2 && (unsigned char)(*p)[1] == 0x89 &&
        (unsigned char)(*p)[2] == 0x88) {
        (*p) += 3;
        return ~parse_unary(p, ctx, resolved);
    }

    /* ORCA .NOT. — unary boolean NOT (FEval EV5: SLOGK then EOR #1). */
    if (**p == '.' && match_dotted_op(p, "NOT")) {
        return expr_bool_norm(parse_unary(p, ctx, resolved)) ^ 1;
    }

    if (**p == '-') {
        (*p)++;
        return expr_neg_ck(parse_unary(p, ctx, resolved));
    }
    if (**p == '~') {
        /* Check if this is a private label (~identifier) or bitwise NOT (~expr) */
        char next = (*p)[1];
        /* Ledger ASM-207.  ORCA/M has no `~` operator (Assembler Reference
         * pp. 311-312; the `~expr` of p. 222 is the shell's), and a label
         * may start with `~` followed by letters, digits, `~` or `_`.  ORCA's
         * own macros branch to `~&SYSCNT` (`BCC ~1`), which was read as
         * NOT 1 = $FFFE. */
        if (EXPR_ISALPHA(next) || next == '_' ||
            (expr_get_orca_ops() && (EXPR_ISDIGIT(next) || next == '~'))) {
            /* This is a private label prefix, not bitwise NOT - fall through to parse_primary */
        } else {
            (*p)++;
            return ~parse_unary(p, ctx, resolved);
        }
    }
    if (**p == '<') {
        (*p)++;
        return parse_unary(p, ctx, resolved) & 0xFF;  /* Low byte */
    }
    if (**p == '>') {
        (*p)++;
        return (parse_unary(p, ctx, resolved) >> 8) & 0xFF;  /* High byte */
    }
    if (**p == '^') {
        (*p)++;
        return (parse_unary(p, ctx, resolved) >> 16) & 0xFF;  /* Bank byte */
    }
    if (**p == '+') {
        (*p)++;
        return parse_unary(p, ctx, resolved);
    }
    if (**p == '!') {
        (*p)++;
        return parse_unary(p, ctx, resolved) ? 0 : 1;  /* Bug 322: logical NOT */
    }

    return parse_primary(p, ctx, resolved);
}

/* Ledger ASM-179.  Is the operand text [a, b) an address the loader would relocate: an import, or relocatable bases
 * that do not cancel?  `(first-Main)&$FF` is a constant; `(first)&$FF00`, `helper|1` and `*&$FF` are not. */
static symbol_t *expr_lookup_reloc(const expr_context_t *ctx, const char *name);
static bool expr_sym_is_reloc(const symbol_t *sym, const expr_context_t *ctx);
static int expr_net_reloc_count(const char *expr, const expr_context_t *ctx, bool *complex_out,
                                symbol_t **base_sym_out, int *reloc_terms_out,
                                char *plus_name_out, char *minus_name_out);
static bool (*expr_seg_org_fn)(void *user, uint16_t seg, uint32_t *org);
static void *expr_seg_org_user;

void expr_set_segment_org_query(bool (*fn)(void *user, uint16_t seg, uint32_t *org), void *user) {
    expr_seg_org_fn = fn;
    expr_seg_org_user = user;
}

/* A label of a segment with a nonzero ORG (MPW `PROC ORG $FF7600`, the IIgs ROM's MONITOR) is a fixed address:
 * the assembler knows it, so `ROMTOOL*256+$5C` (a JML built in a register) is a number, not a relocation. */
static bool expr_seg_fixed_org(uint16_t seg) {
    uint32_t org = 0;
    return expr_seg_org_fn && expr_seg_org_fn(expr_seg_org_user, seg, &org) && org != 0;
}

static bool expr_span_is_address(const char *a, const char *b, const expr_context_t *ctx) {
    if (!a || !b || b <= a) return false;
    char buf[256];
    size_t n = (size_t)(b - a);
    if (n >= sizeof(buf)) n = sizeof(buf) - 1;
    memcpy(buf, a, n);
    buf[n] = '\0';
    bool quoted = false, any_reloc = false, pc = false;
    bool expect_operand = true;
    for (const char *c = buf; *c; ) {
        if (*c == '\'' || *c == '"') {
            char q = *c++;
            quoted = true;
            while (*c && *c != q) c++;
            if (*c) c++;
            expect_operand = false;
            continue;
        }
        if (*c == '$') { c++; while (isxdigit((unsigned char)*c)) c++; expect_operand = false; continue; }
        if (*c == '%') { c++; while (*c == '0' || *c == '1') c++; expect_operand = false; continue; }
        if (*c >= '0' && *c <= '9') { while (isalnum((unsigned char)*c)) c++; expect_operand = false; continue; }
        if (*c == '*' && expect_operand && c[1] != '*') { pc = true; c++; expect_operand = false; continue; }
        if (asm_is_letter(*c) || *c == '_' || *c == '.' || *c == '@' || *c == '~') {
            char name[128];
            size_t k = 0;
            while (*c && (asm_is_letter(*c) || (*c >= '0' && *c <= '9') || *c == '_' || *c == '.' ||
                          *c == '@' || *c == '~' || *c == '$')) {
                if (k < sizeof(name) - 1) name[k++] = *c;
                c++;
            }
            name[k] = '\0';
            const symbol_t *sym = expr_lookup_reloc(ctx, name);
            if (sym && sym->type == SYM_EXTERNAL) return true;
            if (expr_sym_is_reloc(sym, ctx) && !expr_seg_fixed_org(sym->segment ? sym->segment : ctx->segment))
                any_reloc = true;
            expect_operand = false;
            continue;
        }
        expect_operand = (*c != ')' && *c != ' ' && *c != '\t') ? true : expect_operand;
        c++;
    }
    if (!any_reloc && !(pc && !ctx->pc_absolute && !ctx->temporg && !expr_seg_fixed_org(ctx->segment))) return false;
    if (quoted) return true;
    bool complex_op = false;
    int terms = 0;
    return expr_net_reloc_count(buf, ctx, &complex_op, NULL, &terms, NULL, NULL) != 0;
}

/* ASM-179: record that operator `op_at` (kind 1 multiplicative, 2 bitwise) had an address as an operand. */
static void expr_note_op(const char *lstart, const char *op_at, const char *rs, const char *rend,
                         const expr_context_t *ctx, int kind) {
    if (!ctx || ctx->pass1 || !ctx->symbols || !kind) return;
    if (!(expr_span_is_address(lstart, op_at, ctx) || expr_span_is_address(rs, rend, ctx))) return;
    if (kind == 1) expr_muldiv_reloc = true; else expr_bitwise_reloc = true;
}

/* Factor: * / % and ORCA/M ** (bitwise AND).
 * Test for the doubled operator before multiplication; otherwise its second
 * asterisk is silently parsed as the current program counter. */
static int32_t parse_factor(const char **p, const expr_context_t *ctx, bool *resolved) {
    skip_ws(p);
    const char *lstart = *p, *op_at = NULL, *rs = NULL;   /* ASM-179 */
    int kind = 0;
    int32_t left = parse_unary(p, ctx, resolved);

    while (1) {
        if (kind) { expr_note_op(lstart, op_at, rs, *p, ctx, kind); kind = 0; }
        skip_ws(p);
        op_at = *p;

        if (expr_pipe_binding == EXPR_PIPE_SHIFT && **p == '|' && (*p)[1] != '|') {
            expr_pipe_seen = true;
            (*p)++;
            left = expr_orca_shift(left, parse_unary(p, ctx, resolved));
        } else if ((*p)[0] == '*' && (*p)[1] == '*') {
            (*p) += 2;
            kind = 2; rs = *p;
            left &= parse_unary(p, ctx, resolved);
        } else if (**p == '*') {
            (*p)++;
            kind = 1; rs = *p;
            left = expr_mul_ck(left, parse_unary(p, ctx, resolved));
        } else if ((*p)[0] == '/' && (*p)[1] == '/') {
            /* Ledger ASM-37.  ORCA/M spells MODULO `//`.  It was read as a
             * single `/` (the second slash then began a new operand), so
             * UniDisk3.5's parameter-list guard
             *     if (((parms_end-parms_start)//2)<>0) then
             *     aerror 'Uneven # of bytes in SmartPort parameter lists'
             * compared a QUOTIENT against zero instead of a remainder and
             * condemned a list that is perfectly even.  Same shape as the bare
             * `MOD` this sits beside, which was dropped entirely until ASM-24;
             * `//` needs no opt-in gate because `/ /` is not a valid expression
             * under the old reading either -- the second slash could only ever
             * have started an operand, and no operand starts with `/`. */
            (*p) += 2;
            kind = 1; rs = *p;
            int32_t right = parse_unary(p, ctx, resolved);
            if (right == 0) { set_error("Modulo by zero"); expr_div_zero = true; }
            else if (left == INT32_MIN && right == -1) { left = 0; }
            else left %= right;
        } else if (**p == '/') {
            (*p)++;
            kind = 1; rs = *p;
            int32_t right = parse_unary(p, ctx, resolved);
            if (right == 0) { set_error("Division by zero"); expr_div_zero = true; }
            /* INT32_MIN / -1 overflows the signed range — UB that raises SIGFPE
             * on x86.  Yield the defined 2's-complement wrap (INT32_MIN) and
             * keep evaluating instead of crashing the assembler. */
            else if (left == INT32_MIN && right == -1) { left = INT32_MIN; }
            else left /= right;
        } else if (**p == '%') {
            (*p)++;
            kind = 1; rs = *p;
            int32_t right = parse_unary(p, ctx, resolved);
            if (right == 0) { set_error("Division by zero"); expr_div_zero = true; }
            /* INT32_MIN % -1 is mathematically 0 but UB in C (SIGFPE on x86). */
            else if (left == INT32_MIN && right == -1) { left = 0; }
            else left %= right;
        } else if (match_word_op(p, "MOD")) {
            /* ORCA/M bare MOD — MODULO at the * / level (ICP=3), e.g. DP.a:90
             * `if (dp_end MOD 2) <> 0` (the DirectPage even-size pad guard).
             * Was unrecognized -> MOD dropped, left operand passed through. */
            kind = 1; rs = *p;
            int32_t right = parse_unary(p, ctx, resolved);
            if (right == 0) { set_error("Modulo by zero"); expr_div_zero = true; }
            else if (left == INT32_MIN && right == -1) { left = 0; }  /* UB guard (SIGFPE) */
            else left %= right;
        } else if (match_word_op(p, "DIV")) {
            /* Ledger ASM-252.  MPW's bare DIV is integer division at the * / MOD
             * level (MPW 3.0 Assembler Reference, Table 2-2).  It was not
             * matched, so the expression ended after the left operand and
             * passed it through: NetBoot reloc.aii's `ldx #FullPages div 256`
             * stored $00 where the shipped boot block has $89. */
            kind = 1; rs = *p;
            int32_t right = parse_unary(p, ctx, resolved);
            if (right == 0) { set_error("Division by zero"); expr_div_zero = true; }
            else if (left == INT32_MIN && right == -1) { left = INT32_MIN; }  /* UB guard (SIGFPE) */
            else left /= right;
        } else {
            break;
        }
    }

    return left;
}

static symbol_t *expr_lookup_reloc(const expr_context_t *ctx, const char *name);

/* Term: + - */
static int32_t parse_term(const char **p, const expr_context_t *ctx, bool *resolved) {
    const char *from = *p;
    int32_t left = parse_factor(p, ctx, resolved);

    while (1) {
        skip_ws(p);
        /* Ledger ASM-71.  Apple's MPW sources continue an expression across
         * a blank -- `lda |temp_load_addr<TAB>+2` loads the high word
         * (Device.Dispatcher), `dc.w fcr_ref_num<TAB>++ @dec` ORs in a flag
         * (DOS3.3) -- but they also write comments with no `;`, and
         * WDefProc's `bne exit140<TAB>-yes.` names nothing: `yes` is declared
         * nowhere in the Window Manager, so the source assembled only if the
         * blank ended the operand there.  Reading on made `yes` an implicit
         * import (ASM-64) and the branch a difference against it.  So a sign
         * after a blank, glued to a name the symbol table has never seen, is
         * where the comment starts.  The blank may already have been skipped by
         * parse_factor, so look behind the sign, within this term's text. */
        if ((**p == '+' || **p == '-') && *p > from && EXPR_ISSPACE((*p)[-1]) &&
            ctx && ctx->symbols) {
            const char *q = *p + 1;
            char word[64];
            size_t k = 0;
            if (asm_is_letter(*q) || *q == '_') {
                while ((asm_is_letter(*q) || (*q >= '0' && *q <= '9') || *q == '_') &&
                       k < sizeof(word) - 1)
                    word[k++] = *q++;
            }
            word[k] = '\0';
            const symbol_t *seen = k ? expr_lookup_reloc(ctx, word) : NULL;
            if (k && (!seen || seen->type == SYM_UNDEFINED)) {
                while (*p > from && EXPR_ISSPACE((*p)[-1])) (*p)--;
                break;
            }
        }

        if (!expr_orca_ops && (**p == '+' || **p == '-') && (*p)[1] == **p) {
            /* ASM-169: MPW's `++` (OR) and `--` (XOR, ASM-127) are one level,
             * below the shifts; parse_bitwise takes them.  ASM-180: not in an
             * ORCA/APW file, where the second sign is unary. */
            break;
        } else if (**p == '+') {
            (*p)++;
            from = *p;
            left = expr_add_ck(left, parse_factor(p, ctx, resolved));
        } else if (**p == '-') {
            /* ORCA: a second `-` is a UNARY minus on the next term, so
             * `A- -B` == A-(-B) == A+B.  We consume ONE `-` here and let
             * parse_factor->parse_unary eat the leading unary `-`.  The
             * adjacent `--` is MPW's exclusive-or (ASM-127, above). */
            (*p)++;
            from = *p;
            left = expr_sub_ck(left, parse_factor(p, ctx, resolved));
        } else {
            break;
        }
    }

    return left;
}

/* Bitwise: & | ^ << >> */
static int32_t parse_bitwise_inner(const char **p, const expr_context_t *ctx, bool *resolved) {
    skip_ws(p);
    const char *bw_start = *p, *op_at = NULL, *rs = NULL;   /* ASM-179 */
    int kind = 0;
    int32_t left = parse_term(p, ctx, resolved);

    while (1) {
        if (kind) { expr_note_op(bw_start, op_at, rs, *p, ctx, kind); kind = 0; }
        skip_ws(p);
        op_at = *p;

        if (**p == '&' && (*p)[1] != '&') {
            (*p)++;
            kind = 2; rs = *p;
            left &= parse_term(p, ctx, resolved);
        } else if (expr_pipe_binding == EXPR_PIPE_OR && **p == '|' && (*p)[1] != '|') {
            /* A leading `|` with nothing before it is the absolute-addressing prefix (`|label`), not an OR. */
            (*p)++;
            if (op_at > bw_start) { kind = 2; rs = *p; }
            left |= parse_term(p, ctx, resolved);
        } else if (**p == '^') {
            (*p)++;
            kind = 2; rs = *p;
            left ^= parse_term(p, ctx, resolved);
        } else if ((*p)[0] == '<' && (*p)[1] == '<') {
            (*p) += 2;
            int32_t shift = parse_term(p, ctx, resolved);
            if (shift >= 0 && shift < 32) {
                /* Ledger ASM-30: `left <<= shift` is UB when left is negative
                 * or a 1 reaches the sign bit. Shift unsigned, then report. */
                int32_t r = (int32_t)((uint32_t)left << shift);
                if (shift && (r >> shift) != left) expr_arith_overflow = true;
                left = r;
            } else left = 0;
        } else if ((*p)[0] == '>' && (*p)[1] == '>') {
            (*p) += 2;
            int32_t shift = parse_term(p, ctx, resolved);
            if (shift >= 0 && shift < 32) left >>= shift; else left = 0;
        } else {
            break;
        }
    }

    return left;
}

/* Ledger ASM-169.  `++` is MPW AsmIIGS's inclusive OR, and binds looser than
 * the shifts: DOS3.3.FST's copy_tbl is `dc.w 0 ++ no_copy << 0 ++ ... ++
 * copy << 15`, one bit per word of the FCR, and Apple's DOS3.3.FST holds
 * $E418 and $00FC there.  It was read as `+` and a unary `+` at the additive
 * level, so `1<<3 ++ 1<<15` was 1 << (3+1) << 15, zero in sixteen bits.
 * `--` (exclusive OR, ledger ASM-127: Apple's Installer has `A9 FF EF` for
 * `lda #bPreventBoot--$FFFF`) is the same level, left to right: SCSI Filter
 * status's `and #dvc_online++dvc_switch--$ffff` is `29 FF CF` in Apple's
 * SCSICD.DRIVER, (dvc_online OR dvc_switch) XOR $FFFF.  `A+ +B` and `A - -B`
 * (spaced) are still addition and subtraction. */
static int32_t parse_bitwise(const char **p, const expr_context_t *ctx, bool *resolved) {
    skip_ws(p);
    const char *lstart = *p, *op_at = NULL, *rs = NULL;   /* ASM-179 */
    int kind = 0;
    int32_t left = parse_bitwise_inner(p, ctx, resolved);
    while (1) {
        if (kind) { expr_note_op(lstart, op_at, rs, *p, ctx, kind); kind = 0; }
        skip_ws(p);
        op_at = *p;
        if (expr_orca_ops) {
            break;   /* ASM-180: ORCA/APW have no `++`/`--` operators (parse_term took them as signs) */
        } else if ((*p)[0] == '+' && (*p)[1] == '+') {
            (*p) += 2;
            kind = 2; rs = *p;
            left |= parse_bitwise_inner(p, ctx, resolved);
        } else if ((*p)[0] == '-' && (*p)[1] == '-') {
            (*p) += 2;
            kind = 2; rs = *p;
            left ^= parse_bitwise_inner(p, ctx, resolved);
        } else {
            break;
        }
    }
    return left;
}

/* Ledger ASM-35.  Apple's 6.0.1 sources are classic-Mac text, and ORCA/M accepts
 * the mac_roman GLYPHS for the relational operators: `²` is a real less-or-equal
 * sign, `³` greater-or-equal, `­` not-equal.  StdFile's direct-page guard is
 * written `IF DummyPC³$FE THEN / AERROR 'Direct page is getting TOO LARGE'`.
 *
 * parse_comparison knew none of them, so it read `DummyPC`, failed to match the
 * byte, and simply STOPPED -- leaving `³$FE` unconsumed and the condition
 * equal to `DummyPC`, i.e. true for any non-empty direct page.  Apple's guard
 * therefore fired on every build of sf.asm and sfmain.asm.  P8's
 * `if calldisp-procstart ² $200 goto .cd_ok` was true for the same wrong
 * reason, which is the more dangerous shape: a size assertion that passes
 * because its operator was dropped is an assertion that is not being made.
 *
 * A file that reaches us as UTF-8 (a modern editor re-saving the same source)
 * spells the identical glyphs as three-byte sequences, so both encodings match. */
#define MR_LE 0
#define MR_GE 1
#define MR_NE 2

static size_t mr_relop_len(const char *p) {
    return (unsigned char)p[0] == 0xE2 ? 3u : 1u;
}

static bool mr_relop(const char *p, int which) {
    unsigned char c0 = (unsigned char)p[0];
    if (c0 == 0xE2) {                       /* UTF-8: E2 89 A0/A4/A5 */
        if ((unsigned char)p[1] != 0x89) return false;
        unsigned char c2 = (unsigned char)p[2];
        return (which == MR_LE && c2 == 0xA4) ||
               (which == MR_GE && c2 == 0xA5) ||
               (which == MR_NE && c2 == 0xA0);
    }
    /* mac_roman single byte */
    return (which == MR_LE && c0 == 0xB2) ||
           (which == MR_GE && c0 == 0xB3) ||
           (which == MR_NE && c0 == 0xAD);
}

/* Comparison: = != <> < <= > >= */
static int32_t parse_comparison(const char **p, const expr_context_t *ctx, bool *resolved) {
    int32_t left = parse_bitwise(p, ctx, resolved);

    while (1) {
        skip_ws(p);

        if ((*p)[0] == '!' && (*p)[1] == '=') {
            (*p) += 2;
            left = (left != parse_bitwise(p, ctx, resolved)) ? 1 : 0;
        } else if ((*p)[0] == '<' && (*p)[1] == '>') {
            /* <> is MPW-style not-equal */
            (*p) += 2;
            left = (left != parse_bitwise(p, ctx, resolved)) ? 1 : 0;
        } else if ((*p)[0] == '<' && (*p)[1] == '=') {
            (*p) += 2;
            left = (left <= parse_bitwise(p, ctx, resolved)) ? 1 : 0;
        } else if ((*p)[0] == '>' && (*p)[1] == '=') {
            (*p) += 2;
            left = (left >= parse_bitwise(p, ctx, resolved)) ? 1 : 0;
        } else if ((*p)[0] == '=' && (*p)[1] == '=') {
            /* C-style equal */
            (*p) += 2;
            left = (left == parse_bitwise(p, ctx, resolved)) ? 1 : 0;
        } else if (mr_relop(*p, MR_LE)) {
            (*p) += mr_relop_len(*p);
            left = (left <= parse_bitwise(p, ctx, resolved)) ? 1 : 0;
        } else if (mr_relop(*p, MR_GE)) {
            (*p) += mr_relop_len(*p);
            left = (left >= parse_bitwise(p, ctx, resolved)) ? 1 : 0;
        } else if (mr_relop(*p, MR_NE)) {
            (*p) += mr_relop_len(*p);
            left = (left != parse_bitwise(p, ctx, resolved)) ? 1 : 0;
        } else if (**p == '=' && (*p)[1] != '=') {
            /* MPW/ORCA-style equal (single =) */
            (*p)++;
            left = (left == parse_bitwise(p, ctx, resolved)) ? 1 : 0;
        } else if (**p == '<' && (*p)[1] != '<' && (*p)[1] != '=' && (*p)[1] != '>') {
            (*p)++;
            left = (left < parse_bitwise(p, ctx, resolved)) ? 1 : 0;
        } else if (**p == '>' && (*p)[1] != '>' && (*p)[1] != '=') {
            (*p)++;
            left = (left > parse_bitwise(p, ctx, resolved)) ? 1 : 0;
        } else {
            break;
        }
    }

    return left;
}

/* Logical AND is below comparisons. This is essential for native ORCA forms
 * such as `OSFlag=128 AND Other=1`: each comparison must complete before the
 * word operator combines its result. Bare AND remains bitwise when its inputs
 * are ordinary integers. */
static int32_t parse_logical_and(const char **p, const expr_context_t *ctx,
                                 bool *resolved) {
    int32_t left = parse_comparison(p, ctx, resolved);
    while (1) {
        skip_ws(p);
        if ((*p)[0] == '&' && (*p)[1] == '&') {
            (*p) += 2;
            left = (left && parse_comparison(p, ctx, resolved)) ? 1 : 0;
        } else if (**p == '.' && match_dotted_op(p, "AND")) {
            left = expr_bool_norm(left) &
                   expr_bool_norm(parse_comparison(p, ctx, resolved));
        } else if (match_word_op(p, "AND")) {
            left &= parse_comparison(p, ctx, resolved);
        } else {
            break;
        }
    }
    return left;
}

/* Logical OR/EOR has the lowest binary precedence. */
static int32_t parse_logical(const char **p, const expr_context_t *ctx, bool *resolved) {
    int32_t left = parse_logical_and(p, ctx, resolved);
    while (1) {
        skip_ws(p);
        if ((*p)[0] == '|' && (*p)[1] == '|') {
            (*p) += 2;
            left = (left || parse_logical_and(p, ctx, resolved)) ? 1 : 0;
        } else if (**p == '.' && match_dotted_op(p, "OR")) {
            left = expr_bool_norm(left) |
                   expr_bool_norm(parse_logical_and(p, ctx, resolved));
        } else if (**p == '.' && match_dotted_op(p, "EOR")) {
            left = expr_bool_norm(left) ^
                   expr_bool_norm(parse_logical_and(p, ctx, resolved));
        } else if (match_word_op(p, "OR")) {
            left |= parse_logical_and(p, ctx, resolved);
        } else if (match_word_op(p, "EOR") || match_word_op(p, "XOR")) {
            left ^= parse_logical_and(p, ctx, resolved);
        } else {
            break;
        }
    }

    return left;
}

/* Expression: handles ternary operator (cond ? true_val : false_val).
 *
 * Phase 12 — A6: when cond is resolved, only the LIVE arm contributes
 * to the result's resolved state.  Pre-fix the shared `resolved` flag
 * meant a dead-arm reference to an undefined symbol marked the whole
 * expression unresolved — `&DEFINED(X) ? safe : undef` couldn't be
 * statically evaluated even when X was defined.  Both arms still need
 * to be parsed to consume their text from the input stream, but only
 * the live arm's resolved state propagates back to the caller.  If
 * cond itself was unresolved, we conservatively mark unresolved
 * (can't pick an arm yet). */
static int32_t parse_expr(const char **p, const expr_context_t *ctx, bool *resolved) {
    bool cond_resolved = *resolved;
    int32_t cond = parse_logical(p, ctx, &cond_resolved);

    skip_ws(p);

    /* Check for ternary operator */
    if (**p == '?') {
        (*p)++;
        skip_ws(p);

        bool true_resolved = true;
        int32_t true_val = parse_expr(p, ctx, &true_resolved);

        skip_ws(p);
        if (**p == ':') {
            (*p)++;
            skip_ws(p);
        } else {
            expr_pipe_syntax_error = true;
        }

        bool false_resolved = true;
        int32_t false_val = parse_expr(p, ctx, &false_resolved);

        if (!cond_resolved) {
            /* Cond unresolved — can't pick an arm.  Propagate unresolved. */
            *resolved = false;
        } else {
            *resolved = cond ? true_resolved : false_resolved;
        }

        return cond ? true_val : false_val;
    }

    *resolved = cond_resolved;
    return cond;
}

/*===========================================================================
 * Relocatable-term net count (Task D — ORCA FEval SOPLS CK1B parity)
 *
 * ORCA folds `LABEL2-LABEL1` (two relocatable bases, subtracted) to an
 * ABSOLUTE constant — no relocation — and only emits a relocation when a
 * single relocatable base survives.  Our prior code inspected ONLY the first
 * identifier and set is_relocatable unconditionally, so `rel-rel` emitted a
 * spurious reloc and `const-LABEL` (label not first) emitted none.
 *
 * This helper scans the WHOLE expression, classifying each identifier by its
 * additive sign context, and reports:
 *   - *net      : +1 per ADDED relocatable base, -1 per SUBTRACTED one
 *   - *complex  : true if any *, /, %, &, |, ^, <<, >>, comparison, logical,
 *                 ternary, or parenthesis appears (folding is unsafe — defer
 *                 to the legacy first-symbol decision unchanged)
 *   - *base_sym : when the net relocatable base is well-defined (simple expr,
 *                 net == ±1), the symbol of that surviving base (for segment)
 *
 * Conservative by construction: it ONLY enables two new behaviors —
 *   (a) net == 0 in a simple expression  -> ABSOLUTE (drop the spurious reloc)
 *   (b) a relocatable base not first      -> segment from base_sym
 * Anything complex/parenthesized leaves the legacy path untouched, so the
 * single-symbol, byte-select (<,>,^) and `^Sym` bank-byte goldens are intact.
 *===========================================================================*/

/* Look a symbol up the same way the legacy reloc block does: segment+plain
 * scoped form first (for `.`,`@`,`_` and alpha-initial PROC-local labels),
 * then unscoped. */
static symbol_t *expr_lookup_reloc(const expr_context_t *ctx, const char *name) {
    if (!ctx || !ctx->symbols || !name || !name[0]) return NULL;
    symbol_t *sym = NULL;
    /* Keep whole-expression relocation classification consistent with the
     * primary value resolver: WITH members shadow unrelated bare symbols. */
    if (ctx->with_records && ctx->with_depth > 0 && strchr(name, '.') == NULL) {
        for (int wi = ctx->with_depth - 1; wi >= 0; wi--) {
            char qualified[160];
            snprintf(qualified, sizeof(qualified), "%s.%s",
                     ctx->with_records[wi], name);
            sym = symtab_lookup(ctx->symbols, qualified);
            if (sym && wi + 1 == ctx->with_implicit &&
                !(sym->flags & SYMF_DATA_MEMBER))   /* ASM-152 */
                sym = NULL;
            if (sym) return sym;
        }
    }
    if ((asm_is_letter(name[0])) && ctx->segment > 0) {
        char scoped[128];
        symscope_make_key((symscope_t *)ctx->symscope, name, SYMSCOPE_OUTER,
                          (uint16_t)ctx->segment,
                          name[0] == '.' ? ctx->outer_label_id
                                         : ctx->proc_scope_id,
                          scoped, sizeof(scoped));
        sym = symtab_lookup(ctx->symbols, scoped);
        if (sym) return sym;
    }
    /* ASM-SYMDIFF-ABS: an @-local is keyed by its enclosing outer label, exactly as
     * the primary value resolver keys it.  Without this the lookup missed the
     * @-local, @End-@Start was not recognised as a two-base difference, and the
     * legacy first-symbol decision made it relocatable (WindMgr's
     * `ldx #@nakend-@nak-2`; Apple's TOOL014 carries no relocation there). */
    if (name[0] == '@' && ctx->segment > 0) {
        char scoped[128];
        symscope_make_key((symscope_t *)ctx->symscope, name, SYMSCOPE_OUTER,
                          (uint16_t)ctx->segment, ctx->outer_label_id,
                          scoped, sizeof(scoped));
        sym = symtab_lookup(ctx->symbols, scoped);
        if (sym) return sym;
    }
    if (ctx->local_proc_scope && (name[0] == '_' || name[0] == '.') &&
        ctx->segment > 0) {
        char scoped[128];
        symscope_make_key((symscope_t *)ctx->symscope, name, SYMSCOPE_OUTER,
                          (uint16_t)ctx->segment, ctx->proc_scope_id,
                          scoped, sizeof(scoped));
        sym = symtab_lookup(ctx->symbols, scoped);
        if (sym) return sym;
    }
    if ((name[0] == '.' || name[0] == '@' || name[0] == '_' ||
         asm_is_letter(name[0])) && ctx->segment > 0) {
        char scoped[128];
        symscope_make_key((symscope_t *)ctx->symscope, name, SYMSCOPE_SEG,
                          (uint16_t)ctx->segment, 0, scoped, sizeof(scoped));
        sym = symtab_lookup(ctx->symbols, scoped);
    }
    if (!sym) sym = symtab_lookup(ctx->symbols, name);
    return sym;
}

/* Ledger ASM-181: the ROSETTA_FIXEDORG_ABS gate (a bank-nonzero label read as absolute) is removed.  Its default (off)
 * is what reproduces Apple's shipped START.GS.OS from GQuit.src; on, it changed seg_e1's size.  A label of a segment
 * with a nonzero ORG is handled by rule where it matters (ASM-179, expr_seg_fixed_org). */

/* Is this symbol a relocatable base (a label whose value shifts with the
 * segment load address)?  Constants/EQUates are absolute; externals are
 * imported (handled by the legacy external path, not folded here). */
static bool expr_sym_is_reloc(const symbol_t *sym, const expr_context_t *ctx) {
    if (!sym) return false;
    if (sym->type == SYM_EXTERNAL) return false;
    /* ASM-154: a temporg label is a fixed address, except (ASM-154b) from
     * inside a temporg region of its own segment, where it stays a same-bank
     * label: 16-bit absolute operands and no relocation (none is emitted under
     * temporg; AD3.5.directRD).  GQuit's `ldy #load_app_begin`, in seg_e0 but
     * outside `load_app PROC tempOrg $1010`, is the constant $1010. */
    if ((sym->flags & SYMF_TEMPORG) &&
        (sym->segment != ctx->segment || !ctx->temporg)) return false;
    return !(sym->flags & SYMF_ABSOLUTE);
}

/* Ledger ASM-213.  Does a purely additive operand hold exactly one imported
 * name, added (not subtracted), and no relocatable label?  `2+stp` with `stp`
 * an import: the first-identifier path below only sees a LEADING import, so
 * this one read as the constant 2 and assembled `STA 2+STP` as direct page
 * (85 02), one byte shorter than the pass that sized it.  ORCA/M: "If any term
 * in the expression is a label that must be relocated, the expression itself
 * must also be relocated ... the assembler will always opt for the two-byte
 * form of the address, unless it is explicitly overridden" (Assembler
 * Reference p. 309).  ORCA's MOVE4/ADD4 macros write `STA 2+&T`. */
static bool expr_lone_added_import(const char *s, const expr_context_t *ctx,
                                   char *name_out, size_t name_sz, bool labels_cancel)
{
    int sign = +1, imports = 0, import_sign = 0;
    /* Ledger ASM-233: a parenthesised group is additive too, as in ASM-217's
     * scan; the sign in front of it multiplies every term inside.  `1+(ext)`,
     * `dc.w 3+(ext)` and `lab+(ext-lab-2)-1` returned false here, and the
     * import was dropped: plain bytes, no reference. */
    int outer = +1, group_outer[16], groups = 0;
    bool expect_operand = true;
    while (*s) {
        if (*s == ' ' || *s == '\t') { s++; continue; }
        if (*s == '(' && expect_operand && groups < 16) {
            group_outer[groups++] = outer;
            outer *= sign;
            sign = +1;
            s++;
            continue;
        }
        if (*s == ')' && !expect_operand && groups > 0) {
            outer = group_outer[--groups];
            s++;
            continue;
        }
        if (*s == '+') { if (!expect_operand) sign = +1; expect_operand = true; s++; continue; }
        if (*s == '-') { sign = expect_operand ? -sign : -1; expect_operand = true; s++; continue; }
        if (!expect_operand) return false;
        if ((*s >= '0' && *s <= '9') || *s == '$') {
            s++;
            while (isalnum((unsigned char)*s) || *s == '_') s++;
            expect_operand = false;
            continue;
        }
        if (asm_is_letter(*s) || *s == '_' || *s == '~') {
            char name[256];
            size_t n = 0;
            while (*s && (asm_is_letter(*s) || (*s >= '0' && *s <= '9') ||
                          *s == '_' || *s == '~' || *s == '.')) {
                if (n < sizeof(name) - 1) name[n++] = *s;
                s++;
            }
            name[n] = '\0';
            const symbol_t *sym = expr_lookup_reloc(ctx, name);
            if (!sym) return false;
            if (sym->type == SYM_EXTERNAL) {
                if (++imports == 1) {
                    import_sign = sign * outer;
                    safe_strcpy(name_out, name, name_sz);
                }
            } else if (expr_sym_is_reloc(sym, ctx)) {
                /* ASM-218: labels the caller has seen cancel segment by segment are a constant. */
                if (!labels_cancel) return false;
            }
            expect_operand = false;
            continue;
        }
        return false;
    }
    return groups == 0 && imports == 1 && import_sign > 0;
}

static int expr_net_reloc_count(const char *expr, const expr_context_t *ctx,
                                bool *complex_out, symbol_t **base_sym_out,
                                int *reloc_terms_out,
                                char *plus_name_out, char *minus_name_out) {
    int net = 0;
    int sign = +1;            /* additive sign context for the next term */
    /* Ledger ASM-217: a parenthesised group is additive too; the sign in
     * front of it multiplies every term inside (as ASM-140's difference
     * scan already does).  `dc.w (lab)+1` and `(a-b)+c` were scored
     * complex, so no relocation was written for their one address. */
    int outer = +1;
    int group_outer[16];
    int groups = 0;
    uint16_t term_seg = 0;
    bool term_seg_set = false;
    expr_net_one_segment = true;
    expr_net_sole_set = false; expr_net_sole_seg = 0; expr_net_sole_sym = NULL; expr_net_sole_name[0] = '\0';
    expr_net_nsegs = 0; expr_net_seg_overflow = false; expr_net_all_cancel = true;
    bool weighted_term = false;
    int reloc_terms = 0;      /* count of relocatable bases seen (any sign) */
    bool complex_op = false;
    symbol_t *last_base = NULL;
    const char *s = expr;
    /* Capture the SOURCE spelling of the added (+) and subtracted (-)
     * relocatable bases; a clean two-base difference sets is_symdiff.
     * Buffers are optional (NULL at call sites that do not need them). */
    if (plus_name_out) plus_name_out[0] = '\0';
    if (minus_name_out) minus_name_out[0] = '\0';

    /* True where the grammar expects an OPERAND (start, or after an operator),
     * false right after one.  It is what tells the current-PC primary `*`
     * from the multiply operator `*`. */
    bool expect_operand = true;

    while (*s) {
        if (*s == ' ' || *s == '\t') { s++; continue; }

        /* Additive operators set the sign for the following term.  Ledger
         * ASM-73: a BINARY operator (one that follows an operand) starts the
         * next term afresh; only a UNARY one composes with the sign before it.
         * Flipping at every `-` counted `A3-A1-A2` as A3-A1+A2, and resetting
         * at every `+` counted `A2-+A1` as A2+A1, so terms that cancel kept a
         * relocation.  `A--B` is still A+B: binary `-`, then a unary flip. */
        if (*s == '+') {
            if (!expect_operand) sign = +1;
            s++; expect_operand = true; continue;
        }
        if (*s == '-') {
            sign = expect_operand ? -sign : -1;
            s++; expect_operand = true; continue;
        }

        /* Orchard 6.1 census defect A (GSOS61-30).  `*` in OPERAND position is
         * the current location counter -- a relocatable base in the current
         * segment, exactly like a label defined on this line.  It used to be
         * classified "complex" with the multiply operator, so `DC.W text-*`
         * skipped the rel-rel cancellation below, kept the legacy decision
         * (relocatable, from the leading `text`), and assembled a cRELOC: the
         * loader then ADDED the segment base to a PC-relative distance.  Apple's
         * ERROR.MSG has 122 such fields and no relocation records at all.
         * Counting `*` as a base makes `text-*` net 0 over two terms -> an
         * absolute constant, the same answer `text-first` already got. */
        if (*s == '*' && expect_operand && s[1] != '*') {
            /* ASM-73: in a RECORD template `*` is the field offset, an
             * absolute number (Loader.Equates `ds.b id_entry_size-*`). */
            if (!(ctx && ctx->pc_absolute)) {
                net += sign * outer;
                reloc_terms++;
                if (term_seg_set && term_seg != (uint16_t)ctx->segment) expr_net_one_segment = false;
                term_seg = (uint16_t)(ctx ? ctx->segment : 0); term_seg_set = true;
                expr_net_seg_add(term_seg, sign * outer, NULL, NULL);
            }
            s++;
            expect_operand = false;
            continue;
        }
        if (*s == '(' && expect_operand && groups < 16) {             /* ASM-217 */
            group_outer[groups++] = outer;
            outer *= sign;
            sign = +1;
            s++;
            continue;
        }
        if (*s == ')' && !expect_operand && groups > 0) {             /* ASM-217 */
            outer = group_outer[--groups];
            s++;
            continue;
        }
        if (*s == ')') { complex_op = true; s++; expect_operand = false; continue; }
        /* ASM-217: a word where an operator belongs is a word operator --
         * MPW's AND, OR, EOR, MOD, DIV, NOT -- not a label: GQuit.src's
         * `ldy #(display_buffer AND $FFFF)+2` is no sum of terms. */
        if (!expect_operand && (asm_is_letter(*s) || *s == '_')) {
            complex_op = true;
            while (asm_is_letter(*s) || (*s >= '0' && *s <= '9') || *s == '_') s++;
            expect_operand = true;
            continue;
        }
        expect_operand = true;   /* every remaining non-operand char is an operator */

        /* Ledger ASM-239.  `~` that starts a label is the label, as
         * parse_unary reads it (ASM-207): ORCA's macros name their strings
         * ~L1, ~S1.  Taken as an operator here, `+(~L1-1)|-16` (the PH4 /
         * PUTS macros) was "complex" and kept the pipe-shift refusal. */
        bool tilde_label = *s == '~' &&
            (EXPR_ISALPHA(s[1]) || s[1] == '_' ||
             (expr_get_orca_ops() && (EXPR_ISDIGIT(s[1]) || s[1] == '~')));
        /* Anything that makes folding unsafe. */
        if (*s == '*' || *s == '/' || *s == '%' || *s == '|' ||
            (*s == '~' && !tilde_label) || *s == '!' || *s == '?' || *s == ':' ||
            *s == '(' || *s == ')' || *s == '=') {
            complex_op = true; s++; continue;
        }
        if (*s == '&') { complex_op = true; s++; continue; }
        if (*s == '^') {
            /* Unary bank-byte `^Sym` (byte-select) — leave to the legacy
             * path; treat as complex so we never fold/override it. */
            complex_op = true; s++; continue;
        }
        if (*s == '<' || *s == '>') { complex_op = true; s++; continue; }

        /* Numeric literal: consume it, contributes 0 to net. */
        if ((*s >= '0' && *s <= '9') || *s == '$') {
            s++;
            while (*s && ((*s >= '0' && *s <= '9') ||
                          (*s >= 'A' && *s <= 'F') || (*s >= 'a' && *s <= 'f') ||
                          *s == 'x' || *s == 'X' || *s == '_')) s++;
            expect_operand = false;
            continue;
        }
        if (*s == '@') {  /* octal literal OR @-local label — disambiguate */
            /* Ledger ASM-131: a defined @-local label of that spelling wins,
             * as in the value path, so `dc.w @1-Start` nets 0 bases. */
            bool at_label = false;
            if (s[1] >= '0' && s[1] <= '7') {
                char an[64];
                size_t k = 0;
                const char *q = s;
                while (*q && k < sizeof(an) - 1 &&
                       (*q == '@' || asm_is_letter(*q) || *q == '_' ||
                        (*q >= '0' && *q <= '9')))
                    an[k++] = *q++;
                an[k] = '\0';
                at_label = expr_lookup_reloc(ctx, an) != NULL;
            }
            if (!at_label && s[1] >= '0' && s[1] <= '7' &&
                !(asm_is_letter(s[2]) ||
                  s[2] == '_')) {
                s += 1;
                while (*s >= '0' && *s <= '7') s++;
                expect_operand = false;
                continue;
            }
            /* fall through: @-local identifier */
        }

        /* ORCA dotted boolean operators are boolean-normalizing and never
         * relocatable — treat as complex so we never fold across them. */
        if (*s == '.') {
            const char *q = s;
            if (match_dotted_op(&q, "AND") || match_dotted_op(&q, "OR") ||
                match_dotted_op(&q, "EOR") || match_dotted_op(&q, "NOT")) {
                complex_op = true; s = q; continue;
            }
        }

        /* Identifier (label / equate). */
        if (asm_is_letter(*s) ||
            *s == '_' || *s == '.' || *s == '@' || *s == '~') {
            char name[256];
            size_t n = 0;
            while (*s && (asm_is_letter(*s) ||
                          (*s >= '0' && *s <= '9') || *s == '_' || *s == '.' ||
                          *s == '@' || *s == '~' || *s == '$')) {
                if (n < sizeof(name) - 1) name[n++] = *s;
                s++;
            }
            name[n] = '\0';
            symbol_t *sym = expr_lookup_reloc(ctx, name);
            /* Ledger ASM-74: an EQU of several relocatable terms weighs what
             * its operand netted to (`K equ A3-A1-A2` is -1), so `K+A1`
             * cancels.  Only a single base can name the relocation or a
             * SYMDIFF end; a weighted name is neither. */
            int weight = (sym && sym->type == SYM_EQUATE && sym->net_bases)
                ? sym->net_bases : 1;
            if (expr_sym_is_reloc(sym, ctx) && weight != 1) {
                net += sign * outer * weight;
                reloc_terms++;
                weighted_term = true;
                if (term_seg_set && term_seg != sym->segment) expr_net_one_segment = false;
                term_seg = sym->segment; term_seg_set = true;
            } else if (expr_sym_is_reloc(sym, ctx)) {
                net += sign * outer;
                reloc_terms++;
                last_base = sym;
                if (term_seg_set && term_seg != sym->segment) expr_net_one_segment = false;
                term_seg = sym->segment; term_seg_set = true;
                expr_net_seg_add(sym->segment, sign * outer, sym, name);
                /* Record the SOURCE spelling per additive sign so a clean
                 * `A(+) - B(-)` difference can name both bases for the SYMDIFF
                 * EXPR. Keep the FIRST of each sign (a well-formed length idiom
                 * has exactly one of each). */
                if (sign * outer > 0 && plus_name_out && !plus_name_out[0]) {
                    size_t cn = n < 63 ? n : 63;
                    memcpy(plus_name_out, name, cn); plus_name_out[cn] = '\0';
                } else if (sign * outer < 0 && minus_name_out && !minus_name_out[0]) {
                    size_t cn = n < 63 ? n : 63;
                    memcpy(minus_name_out, name, cn); minus_name_out[cn] = '\0';
                }
            }
            /* A plain label keeps additive context -- sign stays until the
             * next +/-; a `*` after it is the multiply operator. */
            expect_operand = false;
            continue;
        }

        /* Unknown char: be conservative. */
        complex_op = true;
        s++;
    }

    if (groups != 0) complex_op = true;                               /* ASM-217 */
    /* ASM-218/219: per-segment verdicts; a weighted equate term or more than 16 segments leaves both
     * unknown (false), as before. */
    if (weighted_term || expr_net_seg_overflow) {
        expr_net_all_cancel = false;
    } else {
        int plus = -1;
        bool one_plus = true;
        for (int i = 0; i < expr_net_nsegs; i++) {
            if (expr_net_seg_net[i] == 0) continue;
            expr_net_all_cancel = false;
            if (expr_net_seg_net[i] == 1 && plus < 0) plus = i; else one_plus = false;
        }
        if (one_plus && plus >= 0) {
            expr_net_sole_set = true;
            expr_net_sole_seg = expr_net_seg_id[plus];
            expr_net_sole_sym = expr_net_seg_sym[plus];
            safe_strcpy(expr_net_sole_name, expr_net_seg_name[plus], sizeof(expr_net_sole_name));
        }
    }
    if (complex_out) *complex_out = complex_op;
    if (base_sym_out) *base_sym_out = (net == 1 || net == -1) ? last_base : NULL;
    if (reloc_terms_out) *reloc_terms_out = reloc_terms;
    return net;
}

/*===========================================================================
 * Public API
 *===========================================================================*/

/* Ledger ASM-74: how many relocatable bases an EQU's operand nets to, for the
 * name to carry (symbol_t.net_bases).  An operand the scanner cannot fold
 * counts as one base, as before. */
int expr_operand_net_bases(const char *expr, const expr_context_t *ctx) {
    char attr_buf[512];
    expr = expr_attr_rewrite(expr, ctx, attr_buf, sizeof(attr_buf));   /* ASM-204 */
    bool complex_op = false;
    int terms = 0;
    int net = expr_net_reloc_count(expr, ctx, &complex_op, NULL, &terms, NULL, NULL);
    if (complex_op || terms == 0) return 1;
    return net < -100 ? -100 : net > 100 ? 100 : net;
}

const char *expr_last_undefined_symbol(void) {
    return expr_first_undefined;
}

bool expr_take_unbalanced(char *text, size_t size) {
    if (!expr_unbalanced[0]) return false;
    if (text && size) safe_strcpy(text, expr_unbalanced, size);
    expr_unbalanced[0] = '\0';
    return true;
}

/* Ledger ASM-179.  A load file's relocation records (cRELOC/RELOC/cINTERSEG/INTERSEG, OMF v2.1) can only ADD the
 * load address of a segment to a field, optionally shifted; the OMF expression record's bitwise and multiplicative
 * operators ($03-$05, $12-$15) are evaluated by the linker, which does not know where a relocatable segment will load.
 * So `label|$8000`, `label&$FF00`, `label^k`, MPW `label++k` / `label--k`, `label*2` or `label/256` has no correct
 * encoding.  asmiigs emitted label+k (label+0 for `&`) with a plain relocation: wrong, silently.  Now a located
 * error.  The shift and byte-select forms (`label>>8`, `label>>16`, `<label`, `>label`, `^label`) are records the
 * loader does carry and are unaffected. */
/* Ledger ASM-183: the text of an operand the parser could not read (pass 2), for the data directives, which
 * otherwise emitted the fabricated 0 (`DC.W 3*`, `DC.W "A"` in an MPW file). */
static char expr_malformed_text[96];

bool expr_take_malformed(char *text, size_t size) {
    if (!expr_malformed_text[0]) return false;
    if (text && size) safe_strcpy(text, expr_malformed_text, size);
    expr_malformed_text[0] = '\0';
    return true;
}

bool expr_take_reloc_op(char *text, size_t size) {
    if (!expr_reloc_op[0]) return false;
    if (text && size) safe_strcpy(text, expr_reloc_op, size);
    expr_reloc_op[0] = '\0';
    return true;
}

bool expr_take_blocked_diff(char *name, size_t size) {
    if (!expr_blocked_diff[0]) return false;
    if (name && size) safe_strcpy(name, expr_blocked_diff, size);
    expr_blocked_diff[0] = '\0';
    return true;
}

bool expr_take_implicit_import(char *name, size_t size) {
    if (!expr_implicit_import[0]) return false;
    if (name && size) safe_strcpy(name, expr_implicit_import, size);
    expr_implicit_import[0] = '\0';
    return true;
}

static int expr_evaluate_impl(const char *expr, const expr_context_t *ctx, expr_result_t *result) {
    if (!result) return -1;
    expr_first_undefined[0] = '\0';

    memset(result, 0, sizeof(expr_result_t));
    result->is_resolved = true;

    if (!expr || !*expr) {
        result->value = 0;
        return 0;
    }

    /* Reset recursion tracking */
    expr_depth = 0;
    expr_overflow = false;
    expr_div_zero = false;
    expr_arith_overflow = false;
    expr_primary_hits = 0;
    expr_primary_dangling = false;

    /* Ledger DSM-32.  `&SEGREF(<segment>, <offset>)` -- the label at offset M of
     * segment N, WITHOUT exporting anything.
     *
     * The STOP NOTICE on DSM-32 asks for exactly this and nothing else: a decompile
     * cannot reproduce an intersegment relocation, because the only way the source
     * could name another segment's label was to make it globally visible, and that
     * trades one axis for another (five attempts, five reverts).  The OMF record
     * being reproduced -- `$E3`/`$F6` INTERSEG -- names a segment and an offset, not
     * a symbol, so the source language was strictly less expressive than the object
     * format it targets.
     *
     * The segment is named by its PROC label, which asmiigs already defines as a
     * symbol carrying the segment number, so this reuses the resolution the
     * relocation path already runs on: `result->segment` is what decides INTERSEG
     * versus cRELOC in dir_data.c and codegen.c.
     *
     * Handled here, as a WHOLE operand, rather than in `parse_primary_inner`: that
     * returns an int32_t and has no access to `result`, so it cannot carry a segment
     * out.  Restricting the form to a complete operand is also all a decompile needs
     * to emit, and it leaves every existing expression path untouched. */
    {
        const char *q = expr;
        while (*q == ' ' || *q == 9) q++;
        /* Ledger DSM-80 / ASM-59.  `^&SEGREF(seg, off)` is the BANK WORD of
         * that address: the same INTERSEG record with `shift=-16`, and -- as
         * for `pea ^Label` -- the UNSHIFTED offset in the field, which is what
         * `rd_super`/`ll_super` read back for a SUPER INTERSEG $1A-$25.  Without
         * it a decompile could not say the bank word of a foreign address at
         * all: 181 such sites in the GS/OS toolbox corpus. */
        int8_t seg_shift = 0;
        if (*q == '^') {
            seg_shift = (int8_t)(-16);
            q++;
            while (*q == ' ' || *q == 9) q++;
        }
        if (*q == '&' && strncasecmp(q + 1, "SEGREF", 6) == 0 && q[7] == '(') {
            expr_pipe_dependent = true;
            q += 8;
            while (*q == ' ' || *q == 9) q++;
            char segname[64];
            size_t n = 0;
            while (*q && *q != ',' && *q != ')' && *q != ' ' && *q != 9 &&
                   n < sizeof(segname) - 1)
                segname[n++] = *q++;
            segname[n] = '\0';
            while (*q == ' ' || *q == 9) q++;
            if (*q == ',' && n > 0) {
                q++;
                bool sub_ok = true;
                int32_t off = parse_expr(&q, ctx, &sub_ok);
                while (*q == ' ' || *q == 9) q++;
                if (*q == ')') {
                    expr_parse_end = q + 1;
                    /* Ledger ASM-66.  `&SEGREF(seg, off)>>8` / `<<8`: the
                     * same record shifted, as `pea AnRTL-1>>8` is when AnRTL
                     * lives in another segment (Tool Locator). */
                    if (seg_shift == 0) {
                        const char *t = q + 1;
                        while (*t == ' ' || *t == 9) t++;
                        if ((t[0] == '>' && t[1] == '>') || (t[0] == '<' && t[1] == '<')) {
                            bool lft = (t[0] == '<');
                            const char *d = t + 2;
                            while (*d == ' ' || *d == 9) d++;
                            int n8 = 0;
                            const char *d0 = d;
                            while (*d >= '0' && *d <= '9') n8 = n8 * 10 + (*d++ - '0');
                            if (d != d0 && (n8 == 8 || n8 == 16)) {
                                seg_shift = (int8_t)(lft ? n8 : -n8);
                                expr_parse_end = d;
                            }
                        }
                    }
                    const symbol_t *ss = ctx && ctx->symbols
                        ? symtab_lookup(ctx->symbols, segname) : NULL;
                    if (ss && ss->segment != 0) {
                        /* Ledger ASM-92.  An address, like any label: the
                         * segment's start (its ORG, 0 when relocatable) plus
                         * the offset.  The INTERSEG path subtracts the target's
                         * ORG (LNK-01); the bare offset came out $0004-$E1D200. */
                        result->value          = (int32_t)((uint32_t)ss->value + (uint32_t)off);
                        result->segment        = ss->segment;
                        result->is_relocatable = true;
                        result->is_bare_symbol = true;
                        result->is_resolved    = sub_ok;
                        result->reloc_shift    = seg_shift;
                        /* ASM-216: in an ORCA/APW object the segment's name,
                         * a global label, plus the offset. */
                        result->orca_base_set   = true;
                        result->orca_base_seg   = ss->segment;
                        result->orca_base_value = (uint32_t)ss->value;
                        safe_strcpy(result->orca_base, segname, sizeof(result->orca_base));
                        return 0;
                    }
                    /* Pass 1, or a segment that does not exist: unresolved, so
                     * the caller reports it rather than baking a zero. */
                    result->value       = off;
                    result->is_resolved = false;
                    safe_strcpy(result->undefined_sym, segname,
                                sizeof(result->undefined_sym));
                    return 0;
                }
            }
        }
    }

    const char *p = expr;
    bool resolved = true;

    /* Remember where the first real token must start, so we can tell "parsed a
     * value" from "consumed nothing and returned the default 0". */
    const char *tok_start = expr;
    while (*tok_start == ' ' || *tok_start == '\t') tok_start++;

    result->value = parse_expr(&p, ctx, &resolved);
    expr_parse_end = p;
    result->is_resolved = resolved;

    /* Malformed-operand detection.  parse_primary ends in bare `return 0;`
     * fallthroughs that leave *resolved TRUE, so any operand text it does not
     * recognise silently becomes the value zero.  Observed silent miscompiles:
     *   LDA ]1     -> LDA $00   (Merlin positional macro parameter)
     *   LDA #$$$   -> LDA #$00  (mistyped hex literal)
     *   LDA #[     -> LDA #$00
     * If the parser advanced past no characters at all while non-whitespace
     * input was waiting, nothing was parsed and the zero is fabricated.  That
     * condition cannot arise from a valid expression, so flagging it here adds
     * no risk to well-formed sources. */
    if (*tok_start && (p == tok_start || expr_primary_hits == 0 || expr_primary_dangling)) {
        result->is_resolved = false;
        result->malformed = true;
        size_t n = 0;
        while (tok_start[n] && n < sizeof(result->undefined_sym) - 1 &&
               tok_start[n] != ',' && tok_start[n] != ';') n++;
        memcpy(result->undefined_sym, tok_start, n);
        if (ctx && !ctx->pass1 && !expr_malformed_text[0]) {   /* ASM-183 */
            size_t m = n < sizeof(expr_malformed_text) - 1 ? n : sizeof(expr_malformed_text) - 1;
            memcpy(expr_malformed_text, tok_start, m);
            expr_malformed_text[m] = '\0';
        }
        result->undefined_sym[n] = '\0';
        return -1;
    }

    /* Check for expression nesting overflow */
    if (expr_overflow) {
        result->is_resolved = false;
        result->overflow = true;
        return -1;
    }

    /* Ledger ASM-10: division or modulus by zero. Reported here rather than
     * left in `set_error`'s buffer, which nothing reads. The value is NOT
     * resolved -- continuing with the numerator is what produced silent wrong
     * bytes. */
    if (expr_div_zero) {
        result->is_resolved = false;
        result->div_zero = true;
        return -1;
    }

    /* Ledger ASM-30. Recorded, not fatal: the value is the defined wrap, which
     * is what this assembler has always emitted. The operand and data paths
     * turn it into a located warning; nothing here changes a byte. */
    result->arith_overflow = expr_arith_overflow;

    /* Propagate segment number for symbol references.
     * If the expression contains a symbol, store its segment
     * so callers can emit INTERSEG records when needed.
     * Handles bare symbols (dp_alloc_map) and expressions like
     * symbol+N or symbol-N where the base is relocatable. */
    if (resolved && ctx && ctx->symbols) {
        /* Extract the first symbol name from the expression */
        const char *s = expr;
        while (*s == ' ' || *s == '\t') s++;
        /* Bank-byte operator `^Sym`: parse_unary already collapsed the value to
         * (Sym>>16)&0xFF, AND the leading `^` is not in the identifier char class
         * below -- so without skipping it slen stays 0, the symbol never resolves,
         * and NO relocation is emitted (this is the `pea ^ToolTable` wrong-bank bug:
         * the bank byte pushed is the link-time bank, not the runtime LOAD bank).
         * Skip a single leading `^`, remember the bank shift, and (once the symbol
         * resolves as relocatable below) restore the FULL offset + tag shift=-16 so
         * codegen emits a bank-byte cRELOC. Scoped to `^` ONLY -- NOT `>`/`<` -- so
         * existing byte-select image goldens stay byte-identical. */
        int8_t lead_shift = 0;
        if (*s == '^') { lead_shift = -16; s++; while (*s == ' ' || *s == '\t') s++; }
        /* Orchard 6.1 census defect D (GSOS61-33).  A leading unary `|` forces an
         * absolute address and has no effect on the value (parse_unary skips it
         * under the shift binding; under the default OR binding a LEADING `|`
         * parses as `0 | rest`, the same value).  The instruction parser removes it from
         * a plain operand, but NOT from inside an indirect operand, so
         * `jmp (|cmd_tbl-2,x)` arrived here as "|cmd_tbl-2": slen stayed 0, the
         * symbol never resolved, and the operand got no segment, no relocation
         * and no external reference -- the field held the bare addend ($FFFE)
         * or a segment offset.  Derive relocation from the same text the value
         * was derived from: skip the modifier the value path skipped. */
        if (lead_shift == 0) {
            while (*s == '|' && s[1] != '|') {
                s++;
                while (*s == ' ' || *s == '\t') s++;
            }
        }
        size_t slen = 0;
        const char *start = s;
        while (*s && (asm_is_letter(*s) ||
               (*s >= '0' && *s <= '9') || *s == '_' || *s == '~' || *s == '@' ||
               *s == '.' || *s == ':' || *s == '$')) {
            /* Phase 12 — A1: include . and : in the char class so
             * `.foo` / `:foo` local labels reach the scoped-lookup block
             * below.  Pre-fix the loop excluded these chars, slen stayed
             * 0 for dot/colon-prefixed labels, and the entire reloc/
             * segment propagation block was skipped — leaving linker
             * with no relocation info for local-label expressions. */
            s++;
            slen++;
        }
        if (slen > 0) {
            char sym_name[256];
            if (slen < sizeof(sym_name)) {
                memcpy(sym_name, start, slen);
                sym_name[slen] = '\0';
                /* Colon-local labels (`:foo`) are defined/normalized to `.foo`
                 * (parse_primary maps ':'->'.').  The A1 fix added ':' to the
                 * char class above but the lookups below are keyed on '.', so
                 * normalize the leading ':' here too — otherwise `:foo`
                 * operands still get no segment/relocation info. */
                if (sym_name[0] == ':') sym_name[0] = '.';
                /* Try the segment-scoped form first for local-prefixed
                 * symbols (`.`, `_`, `@`) — codegen_define_label stores
                 * them under that mangled name to prevent cross-PROC
                 * collisions.  Without this lookup, segment/reloc info
                 * is missing and the linker emits no relocation, leaving
                 * `LDA #_ptr` immediates frozen at the within-segment
                 * offset rather than the final linked address. */
                symbol_t *sym = NULL;
                /* An `@`-local's segment+reloc info lives under the OUTER-scoped
                 * key (with outer_label_id), where the VALUE path resolves it, not
                 * the SEG key tried below: `jmp @error_exit` (Restart.a:59) must
                 * relocate (JMP $B4F6, not $0EF6).  A miss falls through. */
                if (sym_name[0] == '@' && ctx->segment > 0) {
                    char scoped_name[128];
                    symscope_make_key((symscope_t *)ctx->symscope, sym_name,
                                      SYMSCOPE_OUTER, (uint16_t)ctx->segment,
                                      ctx->outer_label_id, scoped_name, sizeof(scoped_name));
                    sym = symtab_lookup(ctx->symbols, scoped_name);
                }
                /* SIG-005: match parse_primary — for a
                 * |/>-forced or jsl/jsr reference, take the per-PROC alias's
                 * segment/reloc so the emitted operand relocates against the same
                 * (nearest, in-PROC) instance the value resolved to. Additive: a
                 * NULL miss (or flag-off) leaves sym NULL and the SYMSCOPE_SEG
                 * lookup below runs exactly as before (byte-identical). */
                if (ctx->segment > 0 &&
                    (asm_is_letter(sym_name[0]))) {
                    char scoped_name[128];
                    symscope_make_key((symscope_t *)ctx->symscope, sym_name,
                                      SYMSCOPE_OUTER, (uint16_t)ctx->segment,
                                      sym_name[0] == '.' ? ctx->outer_label_id
                                                         : ctx->proc_scope_id,
                                      scoped_name, sizeof(scoped_name));
                    sym = symtab_lookup(ctx->symbols, scoped_name);
                }
                /* SIG-009: a `_`/`.` local operand takes its
                 * per-PROC alias's segment/reloc (matching parse_primary's value) so
                 * the emitted operand relocates against the SAME in-PROC `_1`.
                 * Additive: a NULL miss / flag-off falls through unchanged. */
                if (!sym && ctx->local_proc_scope &&
                    (sym_name[0] == '_' || sym_name[0] == '.') &&
                    ctx->segment > 0) {
                    char scoped_name[128];
                    symscope_make_key((symscope_t *)ctx->symscope, sym_name,
                                      SYMSCOPE_OUTER, (uint16_t)ctx->segment,
                                      ctx->proc_scope_id, scoped_name, sizeof(scoped_name));
                    sym = symtab_lookup(ctx->symbols, scoped_name);
                }
                /* ASM-FIX-003: include PLAIN (alpha-initial) labels in the
                 * scoped-first lookup so intra-PROC plain-label operands carry
                 * the correct segment/relocation (entry/PROC names miss the
                 * scoped form and fall through to the global lookup below). */
                if (!sym && (sym_name[0] == '.' || sym_name[0] == '@' ||
                     sym_name[0] == '_' ||
                     asm_is_letter(sym_name[0])) &&
                    ctx->segment > 0) {
                    char scoped_name[128];
                    symscope_make_key((symscope_t *)ctx->symscope, sym_name,
                                      SYMSCOPE_SEG, (uint16_t)ctx->segment, 0,
                                      scoped_name, sizeof(scoped_name));
                    sym = symtab_lookup(ctx->symbols, scoped_name);
                }
                /* Match the value resolver's WITH precedence and, critically,
                 * take relocation/absolute metadata from that same qualified
                 * symbol. A value/metadata split changes opcode width. */
                if (ctx->with_records && ctx->with_depth > 0 &&
                    strchr(sym_name, '.') == NULL) {
                    for (int wi = ctx->with_depth - 1; wi >= 0; wi--) {
                        char qualified[384];   /* EXT-07: 63 + '.' + 255 */
                        snprintf(qualified, sizeof(qualified), "%s.%s",
                                 ctx->with_records[wi], sym_name);
                        symbol_t *member = symtab_lookup(ctx->symbols, qualified);
                        if (member && wi + 1 == ctx->with_implicit &&
                            !(member->flags & SYMF_DATA_MEMBER))   /* ASM-152 */
                            member = NULL;
                        if (member) {
                            sym = member;
                            break;
                        }
                    }
                }
                bool scoped_hit = (sym != NULL);
                if (!sym) {
                    sym = symtab_lookup(ctx->symbols, sym_name);
                }
                /* ASM_RELOC_DBG=<name>|1 : which lookup supplied the segment and
                 * relocatability for an expression's leading symbol.  Added while
                 * tracking ASM-29, where `GrayRgn equ rgnptr2+4` came out ABSOLUTE
                 * in pass 1 and RELOCATABLE in pass 2 from the same text, with
                 * `rgnptr2` itself absolute in both -- so the classification could
                 * not be coming from the operand's own chain.  The scoped-lookup
                 * blocks above try several mangled keys before the bare name, and
                 * without this there is no way to see which one answered. */
                {
                    const char *rdbg = getenv("ASM_RELOC_DBG");
                    if (rdbg && (!*rdbg || strcmp(rdbg, "1") == 0 ||
                                 strcasecmp_portable(rdbg, sym_name) == 0)) {
                        fprintf(stderr,
                                "[RELOC-DBG] sym=%s via=%s found=%d abs=%d "
                                "seg=%u ctx_seg=%u proc_scope=%u expr=\"%.40s\"\n",
                                sym_name, scoped_hit ? "scoped" : "bare",
                                sym ? 1 : 0,
                                sym ? ((sym->flags & SYMF_ABSOLUTE) ? 1 : 0) : -1,
                                sym ? (unsigned)sym->segment : 0u,
                                (unsigned)ctx->segment,
                                (unsigned)ctx->proc_scope_id, expr);
                    }
                }
                if (sym) {
                    result->segment = sym->segment;
                    result->is_relocatable = !(sym->flags & SYMF_ABSOLUTE);
                    /* ASM-216: the leading label, provisionally the base. */
                    if (result->is_relocatable && sym->type != SYM_EXTERNAL) {
                        result->orca_base_set = true;
                        result->orca_base_seg = sym->segment;
                        result->orca_base_value = (uint32_t)sym->value;
                        safe_strcpy(result->orca_base, sym_name, sizeof(result->orca_base));
                    }
                    /* Ledger ASM-154: a label under `PROC temporg ADDR` is that
                     * fixed address.  From another PROC it is a constant, not an
                     * INTERSEG the linker would add the block's offset to (GS.OS
                     * AD3.5.read `jsl Direct_read` = jsl $01BD18 in Apple's
                     * APPLEDISK3.5, no relocation). */
                    if ((sym->flags & SYMF_TEMPORG) &&
                        (sym->segment != ctx->segment || !ctx->temporg)) {
                        result->is_relocatable = false;
                        result->segment = 0;
                    }
                    /* SEG-RESUME/HDR_XSEG: a leading IMPORT inside an arithmetic
                     * expression (e.g. `DC.W zloader_end-zloader_start`, where
                     * zloader_end is an IMPORT) — record it WITHOUT setting
                     * is_external, so dir_data can emit a size-2 extern_ref for the
                     * restart-header DC.W length field. */
                    if (sym->type == SYM_EXTERNAL) {
                        result->ext_in_expr = true;
                        size_t enlen = slen < sizeof(result->external_name) - 1
                                     ? slen : sizeof(result->external_name) - 1;
                        memcpy(result->external_name, start, enlen);
                        result->external_name[enlen] = '\0';
                    }
                    /* Detect external (imported) symbols — linker must resolve */
                    /* Only for bare symbol references (no arithmetic) */
                    const char *rest = s;
                    while (*rest == ' ' || *rest == '\t') rest++;
                    if (*rest == '\0') {
                        /* Lone identifier (no trailing arithmetic): mark it so a
                         * 4-byte DC.L/LONG/ADRL emits a relocation for it. Cleared
                         * (memset) on every expr_evaluate; never set when trailing
                         * operators follow the first symbol. */
                        result->is_bare_symbol = true;
                        /* Bare `^Sym` on a relocatable symbol: emit a bank-byte
                         * relocation (shift=-16) carrying the FULL segment-relative
                         * offset, undoing parse_unary's (Sym>>16)&0xFF collapse so the
                         * GS/OS loader patches the runtime LOAD bank. Constants/absolute
                         * symbols keep the collapsed bank byte (is_relocatable gate). */
                        if (lead_shift != 0 && result->is_relocatable) {
                            result->reloc_shift = lead_shift;
                            result->value = (int32_t)sym->value;
                        }
                        if (sym->type == SYM_EXTERNAL) {
                            result->is_external = true;
                            size_t nlen = slen < sizeof(result->external_name) - 1
                                        ? slen : sizeof(result->external_name) - 1;
                            memcpy(result->external_name, start, nlen);
                            result->external_name[nlen] = '\0';
                        }
                    }
                }
            }
        }

        /* Task D (ORCA FEval SOPLS CK1B): net relocatable-term count.
         * The legacy block above inspected ONLY the first identifier. Fold
         * the WHOLE expression's relocatable bases:
         *   - simple (no complex op/parens) and net == 0  -> ABSOLUTE: drop
         *     the spurious reloc on `LABEL2-LABEL1` (rel - rel = const).
         *   - simple and net == 1 but the surviving base wasn't first (e.g.
         *     `const-LABEL`): take segment from the real base so a needed
         *     reloc is still emitted.
         * Complex/parenthesized expressions are left to the legacy decision
         * untouched -> single-symbol, byte-select (<,>,^) and `^Sym`
         * bank-byte goldens stay byte-identical. is_external is never
         * overridden here (the linker resolves imports). */
        if (!result->is_external) {
            bool complex_op = false;
            symbol_t *base_sym = NULL;
            int reloc_terms = 0;
            char sd_plus[64] = {0}, sd_minus[64] = {0};
            /* Ledger ASM-29.  Scan ONLY the text parse_expr actually consumed.
             * An ORCA/M source line carries its comment in a free-form fourth
             * field with no `;` -- `GrayRgn equ rgnptr2+4<TAB>192 $C0 Handle of
             * desktop region.` -- and the parser's tab-comment heuristic keeps
             * a tab whose following token starts with a digit, so the whole
             * comment arrived here as operand text.  parse_expr stops at the
             * tab, so the VALUE was right ($C0); this scan did not, and the
             * prose word `desktop` matched WindMgr's own `Desktop PROC`
             * (relocatable, segment 27).  That flipped a direct-page constant
             * to a relocatable address -- in PASS 2 ONLY, because the PROC is
             * 2600 lines below the equate and does not exist yet in pass 1 --
             * and the ASM-02 one-byte-DP guard then rejected 93 `lda [GrayRgn]`
             * operands in untouched Apple source.  Bounding the scan to the
             * consumed text is right independent of the parser: relocatability
             * must be derived from the same characters the value was. */
            char consumed[512];
            const char *scan = expr;
            size_t consumed_len = (size_t)(p - expr);
            if (consumed_len < sizeof(consumed)) {
                memcpy(consumed, expr, consumed_len);
                consumed[consumed_len] = '\0';
                scan = consumed;
            }
            int net = expr_net_reloc_count(scan, ctx, &complex_op, &base_sym,
                                           &reloc_terms, sd_plus, sd_minus);
            if (!complex_op) {
                result->net_bases = (int8_t)(net < -100 ? -100 : net > 100 ? 100 : net);
                result->base_terms = (uint8_t)(reloc_terms > 255 ? 255 : reloc_terms);
            }
            /* ASM-216: in a simple sum the base is the one relocatable term
             * the scan found, wherever it stands; a sum with none (or a
             * weighted equate) has no name.  A grouped expression keeps its
             * leading label: a value this evaluator accepts as relocatable is
             * one segment's address plus a constant (ASM-179 refuses the
             * rest), so that label names it whenever it lies in the segment
             * the value addresses, which codegen checks. */
            if (!complex_op && net == 1 && reloc_terms == 1 && base_sym && sd_plus[0]) {
                result->orca_base_set = true;
                result->orca_base_seg = base_sym->segment;
                result->orca_base_value = (uint32_t)base_sym->value;
                safe_strcpy(result->orca_base, sd_plus, sizeof(result->orca_base));
            } else if (!complex_op && net == 1 && expr_net_sole_set && expr_net_sole_sym &&
                       expr_net_sole_name[0]) {
                /* ASM-219: several terms, one segment netting to +1 (`lab2-lab2+other`):
                 * that segment's last added label names it. */
                result->orca_base_set = true;
                result->orca_base_seg = expr_net_sole_sym->segment;
                result->orca_base_value = (uint32_t)expr_net_sole_sym->value;
                safe_strcpy(result->orca_base, expr_net_sole_name, sizeof(result->orca_base));
            } else if (!complex_op) {
                result->orca_base_set = false;
                result->orca_base[0] = '\0';
            }
            if (!complex_op) {
                char imp0[sizeof(result->external_name)];
                if (net == 0 && reloc_terms >= 2 && expr_net_all_cancel &&
                    expr_lone_added_import(scan, ctx, imp0, sizeof(imp0), true)) {
                    /* Ledger ASM-218: labels that cancel plus one added import --
                     * `lab-lab2+ext`, `ext+lab-lab2` -- is the import plus a constant.
                     * It was taken as a symbol difference and the import was dropped:
                     * plain bytes, no reference, no message. */
                    result->ext_in_expr = true;
                    result->is_relocatable = true;
                    result->is_bare_symbol = false;
                    result->segment = 0;
                    result->reloc_shift = 0;
                    result->is_symdiff = false;
                    safe_strcpy(result->external_name, imp0, sizeof(result->external_name));
                } else if (net == 0 && reloc_terms >= 2) {
                    /* GENUINE rel - rel: two or more relocatable bases that
                     * cancel (e.g. `LABEL2-LABEL1`) -> absolute constant.
                     * Requiring reloc_terms>=2 means a single-base operand
                     * like `LABEL-1` can never be mis-folded if our scanner
                     * and the legacy first-symbol lookup disagree. */
                    result->is_relocatable = false;
                    result->is_bare_symbol = false;
                    result->segment = 0;
                    result->reloc_shift = 0;
                    /* A clean two-base difference `A(+) - B(-)` (ledger
                     * ASM-185): an absolute constant, no relocation record. */
                    if (reloc_terms == 2 && sd_plus[0] && sd_minus[0])
                        result->is_symdiff = true;
                } else if (net == 1 && base_sym && !result->is_relocatable &&
                           (reloc_terms == 1 || expr_net_one_segment || expr_net_sole_set)) {
                    /* A single surviving relocatable base that the legacy
                     * first-identifier scan missed (e.g. `const-LABEL`).
                     * Ledger ASM-217: or several terms of one segment that
                     * net to one, such as `(lab2-lab)+lab`: that segment's
                     * address plus a constant.  Both were written with no
                     * relocation when the operand began with `(`. */
                    result->is_relocatable = true;
                    result->segment = expr_net_sole_set ? expr_net_sole_seg : base_sym->segment;
                } else if (net == 1 && result->is_relocatable && reloc_terms >= 2 &&
                           expr_net_sole_set && result->segment != expr_net_sole_seg) {
                    /* Ledger ASM-219: the leading label named the segment, but its
                     * terms cancel; `lab2-lab2+other` addresses other's segment.  It
                     * was written as a relocation into the leading label's segment. */
                    result->segment = expr_net_sole_seg;
                }
            }
            /* Ledger ASM-213: an import that is not the first term. */
            if (!complex_op && reloc_terms == 0 && !result->ext_in_expr) {
                char imp[sizeof(result->external_name)];
                if (expr_lone_added_import(scan, ctx, imp, sizeof(imp), false)) {
                    result->ext_in_expr = true;
                    result->is_relocatable = true;
                    safe_strcpy(result->external_name, imp, sizeof(result->external_name));
                }
            }
        }
    }

    /* An expression that begins with `*` (the current-PC primary) is
     * relocatable by nature: its value tracks the segment's emit PC
     * and should shift in lockstep with labels when the assembler
     * later tightens branches.  Without this, `LABEL EQU *` was
     * landing with SYMF_ABSOLUTE applied (parse_primary's `*` branch
     * doesn't touch is_relocatable, and the symbol-name branch above
     * only runs for identifier-first expressions), which broke
     * downstream relocation tracking and branch-relaxation correctness.
     * Also propagate the current segment when available. */
    if (resolved) {
        const char *t = expr;
        while (*t == ' ' || *t == '\t') t++;
        if (*t == '*') {
            const char *after_star = t + 1;
            while (*after_star == ' ' || *after_star == '\t') after_star++;
            /* Only a bare current-PC primary needs this fallback.  Applying it
             * to `*-label` overwrites the relocation-cancellation analysis
             * above and turns an absolute same-segment size into a relocatable
             * address (max_sys 8 became dispatch_tables+$8 == $155). */
            /* Ledger ASM-115.  `*` plus or minus a CONSTANT is still an
             * address in this segment: ATResponder's `RegCompl equ *-3` names
             * the field of the JML before it, and Apple's file relocates every
             * `sta RegCompl`.  Only numbers, `+ - ( )` and blanks may follow;
             * any symbol (`*-label`) keeps the analysis above. */
            if (*after_star != '\0') {
                if (*after_star != '+' && *after_star != '-')
                    goto current_pc_done;
                for (const char *c = after_star; *c; c++) {
                    if (*c == '$') {
                        c++;
                        while (isxdigit((unsigned char)*c)) c++;
                        c--;
                        continue;
                    }
                    if (isdigit((unsigned char)*c) || *c == '+' || *c == '-' ||
                        *c == '(' || *c == ')' || *c == ' ' || *c == '\t')
                        continue;
                    goto current_pc_done;
                }
            }
            result->is_relocatable = true;
            if (ctx) {
                result->segment = ctx->segment;
            }
        }
    }
current_pc_done:

    /* R3 ROSETTA_TRACE_SYM: dump the EXPR-eval chain (the "why did this operand resolve to
     * this value/shift") for a watched symbol. The reloc record + final bytes are dumped by
     * the codegen.c / dir_data.c hooks. Pass-2 only + one line per source site. READ-ONLY. */
    if (getenv("ROSETTA_TRACE_SYM") && resolved && ctx && !ctx->pass1) {
        char lead[128];
        trace_lead_sym(expr, lead, sizeof(lead));
        const char *who = NULL;
        if (lead[0] && trace_sym_want(lead, ctx->pc)) who = lead;
        else if (result->external_name[0] && trace_sym_want(result->external_name, ctx->pc))
            who = result->external_name;
        if (who) {
            /* Key/anchor on ctx->pc: the expr_context has no source line (cref_* is only
             * populated when a cref_callback is installed -- the kernel build has none), so
             * the pc joins this EXPR line to its codegen/dir_data RELOC line (same pc), which
             * DOES carry the real source line (gen->current_line). One EXPR line per site. */
            char key[320];
            snprintf(key, sizeof(key), "E|%s|%06X", who, (unsigned)(ctx->pc & 0xFFFFFFu));
            if (trace_seen_once(key)) {
                int shamt = -1;
                for (const char *g = expr; g[0]; g++)
                    if (g[0] == '>' && g[1] == '>') { shamt = atoi(g + 2); break; }
                char why[240];
                if (shamt >= 0 && result->is_relocatable && result->reloc_shift == 0)
                    snprintf(why, sizeof(why),
                        "BASE-LOSS: `>>%d` folded into the value, reloc_shift=0 -> the cross-seg "
                        "reloc adds the seg base UNSHIFTED (e.g. pea $B3xx not $00xx; SIG-016)", shamt);
                else if (shamt >= 0 && result->reloc_shift != 0)
                    snprintf(why, sizeof(why),
                        "OK: `>>%d` carried as reloc_shift=%d on the FULL seg-rel offset -> linker "
                        "computes (base+offset)>>%d", shamt, (int)result->reloc_shift, shamt);
                else if (result->reloc_shift == -16)
                    snprintf(why, sizeof(why),
                        "^bank-byte carried as reloc_shift=-16 -> linker computes (base+offset)>>16");
                else if (result->is_external || result->ext_in_expr)
                    snprintf(why, sizeof(why), "extern ref%s -> linker resolves the import",
                        (result->ext_in_expr && !result->is_external)
                            ? " (>ext+const: the +const rides as the reloc addend baked in the operand)" : "");
                else
                    snprintf(why, sizeof(why), "reloc_shift=%d, no byte/bank extract", (int)result->reloc_shift);
                char src[128];
                if (ctx->cref_file && ctx->cref_line)
                    snprintf(src, sizeof(src), "%s:%d", ctx->cref_file, ctx->cref_line);
                else src[0] = '\0';
                fprintf(stderr,
                    "[TRACE_SYM] %s  EXPR '%s'  @ pc=$%06X ctxseg=%u%s%s\n"
                    "  EVAL: value=$%X resolved=%d reloc{able=%d shift=%d seg=%u} external=%d ext_in_expr=%d bare=%d\n"
                    "  WHY : %s\n",
                    who, expr, (unsigned)(ctx->pc & 0xFFFFFFu), ctx->segment,
                    src[0] ? "  src=" : "", src,
                    (unsigned)result->value, result->is_resolved, result->is_relocatable,
                    (int)result->reloc_shift, result->segment, result->is_external,
                    result->ext_in_expr, result->is_bare_symbol, why);
            }
        }
    }

    return 0;
}

/* Some historical expression fast paths return before reading a suffix.
 * Observe infix pipes in the original text as well, without mistaking a
 * quoted character, logical ||, or unary address-forcing | for a shift. */
static bool expr_has_infix_pipe(const char *text, bool *balanced) {
    bool operand = true, infix = false;
    int depth = 0;
    const char *p = text;
    *balanced = true;
    while (p && *p && *p != ';') {
        unsigned char c = (unsigned char)*p++;
        if (c == ' ' || c == '\t') continue;
        if (c == 39 || c == 34) {
            bool closed = false;
            while (*p) {
                if ((unsigned char)*p++ == c) {
                    if ((unsigned char)*p == c) { p++; continue; }
                    closed = true;
                    break;
                }
            }
            if (!closed) *balanced = false;
            operand = false;
        } else if (c == '|') {
            if (*p == '|') { p++; operand = true; }
            else if (!operand) { infix = true; operand = true; }
        } else if (c == '(') {
            depth++;
            operand = true;
        } else if (c == ')') {
            if (--depth < 0) *balanced = false;
            operand = false;
        } else if (c == ',' || c == '?' || c == ':' ||
                   c == '+' || c == '-' || c == '/' || c == '%' ||
                   c == '&' || c == '^' || c == '~' || c == '!' ||
                   c == '<' || c == '>' || c == '=') {
            operand = true;
        } else if (c == '*') {
            operand = !operand;
        } else {
            while (EXPR_ISALNUM(*p) || *p == '_' || *p == '.' ||
                   *p == '@' || *p == '$') p++;
            operand = false;
        }
    }
    if (depth != 0) *balanced = false;
    return infix;
}

bool expr_check_macro_pipe_binding(const char *expr) {
    bool balanced;
    if (expr_pipe_binding != EXPR_PIPE_SHIFT ||
        !expr_has_infix_pipe(expr, &balanced)) return true;
    if (expr_pipe_errors++ == 0) {
        expr_pipe_first_macro = true;
        snprintf(expr_pipe_first_error, sizeof(expr_pipe_first_error),
                 "%s", expr ? expr : "");
    }
    return false;
}

/* Ledger ASM-66.  The shifted address `E >> N`, as one relocatable quantity.
 *
 * Apple's MPW-syntax sources take the bank or middle word of an address with
 * a top-level shift: `pea bigRect+4>>16` (Scrap), `pea Proc+$80000000>>16`
 * (the flag-bit idiom of every filter-proc push), `dc.w initDRect>>16`
 * (MiscDialog), `pea fst_count>>8` (SCM).  The loader can compute any of them,
 * because a relocation record carries a shift: (load + offset) >> N.  What it
 * cannot do is recover a shift the assembler already applied to the
 * segment-relative offset, and that is what happened to every form but a lone
 * `Sym>>16`.  A label plus a constant was folded to the shifted offset with no
 * record (the pushed bank was 0 wherever the segment loaded); `Sym>>8` kept a
 * shift-0 record, adding the base unshifted; an import kept its EXPR with
 * neither shift nor addend, linking the low word of the symbol; and a label
 * DIFFERENCE, a length, was relocated as if it were an address.
 *
 * Applied to the text the evaluator consumed, when the whole operand is
 * `LHS >> N`, `LHS << N` or `^LHS` (= `LHS >> 16`), and LHS is additive --
 * names, numbers, `+`, `-`, at most one outer pair of parentheses:
 *   - no relocatable term: untouched, the evaluator's constant stands;
 *   - two labels in one segment that cancel: a constant, with no record;
 *   - one relocatable label plus constants: a record shifted by N (negative
 *     for `>>`) of the FULL segment-relative value, as a lone `Sym>>16`
 *     already had;
 *   - one import plus constants: an extern reference with that shift and the
 *     constants as its addend.
 * N must be 8 or 16 for a relocated result; any other shift of an address, and
 * any LHS outside this grammar, keeps the evaluator's answer. */
/* ASM-178: is buf[0..pipe) one factor -- optional unary +/-, then a name, a number, or one (...) group? */
static bool pipe_lhs_is_one_factor(const char *buf, const char *pipe) {
    const char *c = buf, *e = pipe;
    while (c < e && (*c == ' ' || *c == '\t')) c++;
    while (e > c && (e[-1] == ' ' || e[-1] == '\t')) e--;
    if (c < e && (*c == '+' || *c == '-')) { c++; while (c < e && (*c == ' ' || *c == '\t')) c++; }
    if (c >= e) return false;
    if (*c == '(') {
        int d = 0;
        for (const char *k = c; k < e; k++) {
            if (*k == '(') d++;
            else if (*k == ')' && --d == 0) return k + 1 == e;
        }
        return false;
    }
    for (const char *k = c; k < e; k++)
        if (!(asm_is_letter(*k) || (*k >= '0' && *k <= '9') || *k == '_' || *k == '.' || *k == '@' ||
              *k == '~' || *k == '$' || *k == '%')) return false;
    return true;
}

static void expr_normalize_shift(const char *expr, const expr_context_t *ctx,
                                 expr_result_t *r) {
    if (!r || !ctx || !ctx->symbols || !r->is_resolved || r->div_zero ||
        r->overflow || r->malformed)
        return;
    const char *end = expr_parse_end && expr_parse_end >= expr
                      ? expr_parse_end : expr + strlen(expr);
    char buf[256];
    size_t n = (size_t)(end - expr);
    if (n == 0 || n >= sizeof(buf)) return;
    memcpy(buf, expr, n);
    buf[n] = '\0';

    /* The last top-level `>>` or `<<`; nothing but a number may follow it.
     * `lda #(muReturn-1)<<8` (MM) builds the low half of an RTL address: a
     * left shift is a record too, with a positive shift count. */
    int depth = 0;
    char *shr = NULL;
    char *pipe = NULL;                 /* ASM-178: a top-level `|`, the last one */
    int pipes = 0;
    bool left = false;
    for (char *c = buf; *c; c++) {
        if (*c == '\'' || *c == '"') return;          /* no strings */
        if (*c == '(') depth++;
        else if (*c == ')') { if (--depth < 0) return; }
        else if (depth == 0 && ((c[0] == '>' && c[1] == '>') ||
                                (c[0] == '<' && c[1] == '<'))) {
            shr = c;
            left = (c[0] == '<');
            c++;
        } else if (depth == 0 && c[0] == '|') {
            if (c[1] == '|') c++;       /* `||` is a logical or: not ours */
            else { pipe = c; pipes++; }
        }
    }
    if (depth != 0) return;
    if (pipes > 1) pipe = NULL;        /* ASM-178: `|E|-N` and other chains keep the old refusal */
    /* ASM-178: under the ORCA/APW binding `F|N` is the shift F<<N (N > 0) or F>>N (N < 0).  `|` binds at the
     * multiplication level (APW Assembler Reference, 4-8), so `a+b|-16` is a+(b|-16): only an operand whose whole
     * left side is ONE factor -- a name, a number, or one parenthesised group, optionally after a unary sign --
     * is the shift of that factor.  Anything else keeps the evaluator's value, and a relocatable one the refusal. */
    bool via_pipe = false;
    int pipe_count = 0;
    if (!shr && pipe && expr_pipe_binding == EXPR_PIPE_SHIFT && pipe_lhs_is_one_factor(buf, pipe)) {
        const char *q = pipe + 1;
        while (*q == ' ' || *q == '\t') q++;
        bool neg = (*q == '-');
        if (neg) { q++; while (*q == ' ' || *q == '\t') q++; }
        const char *digits = q;
        long n = 0;
        while (*q >= '0' && *q <= '9' && n < 1000) n = n * 10 + (*q++ - '0');
        while (*q == ' ' || *q == '\t') q++;
        if (q != digits && *q == '\0' && n >= 1 && n <= 31) {
            via_pipe = true;
            left = !neg;
            pipe_count = (int)n;
            shr = pipe;
        }
    }
    char *lhs = buf;
    while (*lhs == ' ' || *lhs == '\t') lhs++;
    int shamt = 0;
    if (*lhs == '^' && !shr) {
        /* `^E` is the bank of the whole operand, as `#^E` already was and as
         * ORCA's operand prefixes are.  `pea ^L+2` pushed (^L)+2 under a
         * shift-0 record -- relocated as if it were an address -- and
         * `pea ^X+2` linked the low word of X+2. */
        lhs++;
        shamt = 16;
    } else {
        if (!shr) return;
        if (via_pipe) {
            shamt = pipe_count;
        } else {
            const char *q = shr + 2;
            while (*q == ' ' || *q == '\t') q++;
            const char *digits = q;
            while (*q >= '0' && *q <= '9') shamt = shamt * 10 + (*q++ - '0');
            while (*q == ' ' || *q == '\t') q++;
            if (q == digits || *q != '\0' || shamt <= 0 || shamt > 31) return;
        }
        *shr = '\0';
    }

    /* LHS: strip outer parentheses, then require the additive grammar. */
    for (;;) {
        while (*lhs == ' ' || *lhs == '\t') lhs++;
        /* ASM-178: a unary `+` is the identity; M16.Util writes `pea +(label)|-16` so PEA does not read `(` as an
         * indirect operand. */
        if (*lhs == '+' && lhs[1] == '(') { lhs++; continue; }
        size_t ll = strlen(lhs);
        while (ll && (lhs[ll - 1] == ' ' || lhs[ll - 1] == '\t')) lhs[--ll] = '\0';
        if (ll < 2 || lhs[0] != '(' || lhs[ll - 1] != ')') break;
        int d = 0;
        bool outer = true;
        for (size_t i = 0; i < ll; i++) {
            if (lhs[i] == '(') d++;
            else if (lhs[i] == ')' && --d == 0 && i != ll - 1) { outer = false; break; }
        }
        if (!outer) break;
        lhs[ll - 1] = '\0';
        lhs++;
    }
    if (!*lhs) return;
    for (const char *c = lhs; *c; c++) {
        if (!(asm_is_letter(*c) || (*c >= '0' && *c <= '9') || *c == '_' ||
              *c == '.' || *c == '@' || *c == '~' || *c == '$' || *c == '+' ||
              *c == '-' || *c == ' ' || *c == '\t'))
            return;
    }

    /* Imports, with their sign; locals through the existing classifier. */
    int ext_terms = 0, ext_sign = 0;
    char ext_name[64] = {0};
    {
        int sign = +1;
        const char *s = lhs;
        while (*s) {
            if (*s == '+') { s++; continue; }   /* ASM-73: unary `+` keeps the sign */
            if (*s == '-') { sign = -sign; s++; continue; }
            if (*s == ' ' || *s == '\t') { s++; continue; }
            if ((*s >= '0' && *s <= '9') || *s == '$') {
                s++;
                while (*s && *s != '+' && *s != '-' && *s != ' ' && *s != '\t') s++;
                sign = +1;
                continue;
            }
            char name[256];
            size_t k = 0;
            while (*s && *s != '+' && *s != '-' && *s != ' ' && *s != '\t') {
                if (k < sizeof(name) - 1) name[k++] = *s;
                s++;
            }
            name[k] = '\0';
            const symbol_t *sym = expr_lookup_reloc(ctx, name);
            if (sym && sym->type == SYM_EXTERNAL) {
                ext_terms++;
                ext_sign = sign;
                safe_strcpy(ext_name, name, sizeof(ext_name));
            }
            sign = +1;
        }
    }
    bool cpx = false;
    symbol_t *base = NULL;
    int terms = 0;
    char plus[64] = {0}, minus[64] = {0};
    int net = expr_net_reloc_count(lhs, ctx, &cpx, &base, &terms, plus, minus);
    if (cpx) return;

    /* The LHS value: the full address (or the import's addend). */
    int saved_depth = expr_depth;
    bool saved_of = expr_overflow;
    expr_depth = 0;
    expr_overflow = false;
    const char *lp = lhs;
    bool lres = true;
    int32_t lval = parse_expr(&lp, ctx, &lres);
    expr_depth = saved_depth;
    expr_overflow = saved_of;
    if (!lres) return;

    /* No relocatable term: the evaluator's constant stands. */
    if (ext_terms == 0 && terms == 0) return;
    if (ext_terms == 0 && terms == 2 && net == 0) {
        const symbol_t *ps = expr_lookup_reloc(ctx, plus);
        const symbol_t *ms = expr_lookup_reloc(ctx, minus);
        if (!ps || !ms || ps->segment != ms->segment)
            return;                        /* a link-time distance: not ours */
        r->is_relocatable = false;
        r->is_external = false;
        r->ext_in_expr = false;
        r->is_bare_symbol = false;
        r->segment = 0;
        r->reloc_shift = 0;
        r->value = left ? (int32_t)((uint32_t)lval << shamt)
                        : (int32_t)((uint32_t)lval >> shamt);
        expr_pipe_normalized = via_pipe;
        return;
    }
    if (shamt != 8 && shamt != 16) return;
    if (ext_terms == 0 && terms == 1 && net == 1 && base && base->segment != 0 &&
        ctx->temporg && base->segment == ctx->segment) {
        /* A TEMPORG'd segment's labels are their final addresses and a
         * reference within it gets no record: the field is the value. */
        r->is_relocatable = false;
        r->is_bare_symbol = false;
        r->segment = 0;
        r->reloc_shift = 0;
        r->value = left ? (int32_t)((uint32_t)lval << shamt)
                        : (int32_t)((uint32_t)lval >> shamt);
        expr_pipe_normalized = via_pipe;
        return;
    }
    if (ext_terms == 0 && terms == 1 && net == 1 && base && base->segment != 0) {
        r->is_relocatable = true;
        r->is_external = false;
        r->ext_in_expr = false;
        r->segment = base->segment;
        r->reloc_shift = (int8_t)(left ? shamt : -shamt);
        r->value = lval;
        /* ASM-216: the shifted operand's one label (`pea L|-16`, `^L+2`). */
        r->orca_base_set = plus[0] != '\0';
        r->orca_base_seg = base->segment;
        r->orca_base_value = (uint32_t)base->value;
        safe_strcpy(r->orca_base, plus, sizeof(r->orca_base));
        expr_pipe_normalized = via_pipe;
        return;
    }
    if (ext_terms == 1 && ext_sign > 0 && terms == 0) {
        r->is_relocatable = true;
        r->is_external = true;
        r->ext_in_expr = true;
        r->is_bare_symbol = true;
        r->segment = 0;
        safe_strcpy(r->external_name, ext_name, sizeof(r->external_name));
        r->reloc_shift = (int8_t)(left ? shamt : -shamt);
        r->value = lval;
        expr_pipe_normalized = via_pipe;
    }
}

/* Ledger ASM-70.  A name that stands for an import plus a constant.
 *
 * `Y equ X+2` over an imported X, and the fields of a typed import
 * (`import jn_parms:jn_parmBlock`, then `sta >jn_parms.name` -- GS.OS Init2 and
 * Init3), are offsets from another module's storage.  A symbol carries a value
 * and a segment but had nowhere to keep the import, so each assembled as the
 * bare constant: a store to bank 0 at the field offset.  Written out,
 * `sta >X+2` was always an EXPR of X plus 2.
 *
 * Such a symbol now names its import in `ext_base`, with the offset as its
 * value, and expr_evaluate spells it out before evaluating: `Y` reads as
 * `X+$2`.  Every downstream rule -- the EXPR addend, ASM-66's shifts, the
 * width of an absolute operand -- then sees the import it always handled.
 * The rewrite runs only while some symbol carries a base. */
static unsigned expr_ext_base_count;

void expr_symbol_set_ext_base(symbol_t *sym, const char *base) {
    if (!sym || !base || !*base) return;
    if (sym->ext_base && strcmp(sym->ext_base, base) == 0) return;
    size_t bl = strlen(base);
    char *dup = (char *)malloc(bl + 1);
    if (!dup) return;
    memcpy(dup, base, bl + 1);
    if (!sym->ext_base) expr_ext_base_count++;
    free(sym->ext_base);
    sym->ext_base = dup;
}

void expr_symbol_clear_ext_base(symbol_t *sym) {
    if (!sym || !sym->ext_base) return;
    free(sym->ext_base);
    sym->ext_base = NULL;
    if (expr_ext_base_count) expr_ext_base_count--;
}

symbol_t *expr_lookup_symbol(const expr_context_t *ctx, const char *name) {
    return expr_lookup_reloc(ctx, name);
}

static bool expr_ident_start(char c) {
    return asm_is_letter(c) || c == '_' || c == '@' || c == '~';
}

static bool expr_ident_char(char c) {
    return asm_is_letter(c) || (c >= '0' && c <= '9') || c == '_' || c == '@' ||
           c == '~' || c == '.' || c == '$';
}

/* `expr` with each name that carries an import base spelled out, in `buf`;
 * `expr` itself when there is nothing to rewrite or no room.  Quoted text and
 * anything after a `;` comment are copied unchanged, and a name right after
 * `&` (a function), `$` or `%` (a number) is not a symbol. */
static const char *expr_expand_ext_base(const char *expr, const expr_context_t *ctx,
                                        char *buf, size_t bufsz) {
    if (!expr_ext_base_count || !expr || !ctx || !ctx->symbols) return expr;
    size_t o = 0;
    bool changed = false;
    char quote = 0;
    const char *c = expr;
    while (*c) {
        if (quote) {
            if (*c == quote) quote = 0;
        } else if (*c == '\'' || *c == '"') {
            quote = *c;
        } else if (*c == ';') {
            break;
        } else if (expr_ident_start(*c) &&
                   (c == expr || !(expr_ident_char(c[-1]) || c[-1] == '&' ||
                                   c[-1] == '%'))) {
            const char *s = c;
            while (expr_ident_char(*c)) c++;
            size_t k = (size_t)(c - s);
            char name[256];
            if (k < sizeof(name)) {
                memcpy(name, s, k);
                name[k] = '\0';
                const symbol_t *sym = expr_lookup_reloc(ctx, name);
                if (sym && sym->ext_base) {
                    char rep[300];
                    int m = sym->value
                        ? snprintf(rep, sizeof(rep), "%s+$%X", sym->ext_base,
                                   (unsigned)sym->value)
                        : snprintf(rep, sizeof(rep), "%s", sym->ext_base);
                    if (m < 0 || o + (size_t)m >= bufsz) return expr;
                    memcpy(buf + o, rep, (size_t)m);
                    o += (size_t)m;
                    changed = true;
                    continue;
                }
            }
            if (o + k >= bufsz) return expr;
            memcpy(buf + o, s, k);
            o += k;
            continue;
        }
        if (o + 1 >= bufsz) return expr;
        buf[o++] = *c++;
    }
    if (!changed) return expr;
    size_t rl = strlen(c);
    if (o + rl >= bufsz) return expr;
    memcpy(buf + o, c, rl + 1);
    return buf;
}

const char *expr_expand_ext_text(const char *expr, const expr_context_t *ctx,
                                 char *buf, size_t bufsz) {
    return expr_expand_ext_base(expr, ctx, buf, bufsz);
}

/* True when the whole of `expr` is one import plus constants: names and
 * numbers under `+`/`-`, at most one outer pair of parentheses, the import
 * added (not subtracted) and no relocatable label.  The import's name and the
 * constants' sum come back in `base` and `addend`. */
bool expr_import_plus_const(const char *expr, const expr_context_t *ctx,
                            char *base, size_t basesz, int32_t *addend) {
    if (!expr || !ctx || !ctx->symbols || !base || !addend) return false;
    char attr_buf[512];
    expr = expr_attr_rewrite(expr, ctx, attr_buf, sizeof(attr_buf));   /* ASM-204 */
    char ebuf[512];
    const char *e = expr_expand_ext_base(expr, ctx, ebuf, sizeof(ebuf));
    /* Only the text the parser consumes: an ORCA operand ends at white space
     * and what follows is a comment (`topwind equ CurKind+2  142 $8E Address
     * of top window structure.` must not read `window` as a term). */
    int sd = expr_depth;
    bool so = expr_overflow;
    expr_depth = 0;
    expr_overflow = false;
    const char *ep = e;
    bool eres = true;
    (void)parse_expr(&ep, ctx, &eres);
    expr_depth = sd;
    expr_overflow = so;
    char buf[256];
    size_t n = (size_t)(ep - e);
    if (n == 0 || n >= sizeof(buf)) return false;
    memcpy(buf, e, n);
    buf[n] = '\0';
    char *lhs = buf;
    for (;;) {
        while (*lhs == ' ' || *lhs == '\t') lhs++;
        size_t ll = strlen(lhs);
        while (ll && (lhs[ll - 1] == ' ' || lhs[ll - 1] == '\t')) lhs[--ll] = '\0';
        if (ll < 2 || lhs[0] != '(' || lhs[ll - 1] != ')') break;
        int d = 0;
        bool outer = true;
        for (size_t i = 0; i < ll; i++) {
            if (lhs[i] == '(') d++;
            else if (lhs[i] == ')' && --d == 0 && i != ll - 1) { outer = false; break; }
        }
        if (!outer) break;
        lhs[ll - 1] = '\0';
        lhs++;
    }
    if (!*lhs) return false;
    for (const char *q = lhs; *q; q++) {
        if (!(asm_is_letter(*q) || (*q >= '0' && *q <= '9') || *q == '_' ||
              *q == '.' || *q == '@' || *q == '~' || *q == '$' || *q == '+' ||
              *q == '-' || *q == ' ' || *q == '\t'))
            return false;
    }
    int ext_terms = 0, ext_sign = 0;
    char ext_name[64] = {0};
    int sign = +1;
    const char *s = lhs;
    while (*s) {
        if (*s == '+') { s++; continue; }   /* ASM-73: unary `+` keeps the sign */
        if (*s == '-') { sign = -sign; s++; continue; }
        if (*s == ' ' || *s == '\t') { s++; continue; }
        if ((*s >= '0' && *s <= '9') || *s == '$') {
            s++;
            while (*s && *s != '+' && *s != '-' && *s != ' ' && *s != '\t') s++;
            sign = +1;
            continue;
        }
        char name[256];
        size_t k = 0;
        while (*s && *s != '+' && *s != '-' && *s != ' ' && *s != '\t') {
            if (k < sizeof(name) - 1) name[k++] = *s;
            s++;
        }
        name[k] = '\0';
        const symbol_t *sym = expr_lookup_reloc(ctx, name);
        if (sym && sym->type == SYM_EXTERNAL) {
            ext_terms++;
            ext_sign = sign;
            safe_strcpy(ext_name, name, sizeof(ext_name));
        }
        sign = +1;
    }
    if (ext_terms != 1 || ext_sign <= 0) return false;
    bool cpx = false;
    symbol_t *rb = NULL;
    int terms = 0;
    (void)expr_net_reloc_count(lhs, ctx, &cpx, &rb, &terms, NULL, NULL);
    if (cpx || terms != 0) return false;
    int saved_depth = expr_depth;
    bool saved_of = expr_overflow;
    expr_depth = 0;
    expr_overflow = false;
    const char *lp = lhs;
    bool lres = true;
    int32_t lval = parse_expr(&lp, ctx, &lres);
    expr_depth = saved_depth;
    expr_overflow = saved_of;
    if (!lres) return false;
    safe_strcpy(base, ext_name, basesz);
    *addend = lval;
    return true;
}

/* Ledger ASM-67.  Outer parentheses carry no meaning: `(L-1)` is `L-1`.
 * The relocation classifiers start at a leading identifier, so a wholly
 * parenthesized additive operand came back as a bare constant -- and codegen
 * strips an immediate's `<`/`>`/`^` before evaluating, so `lda #^(L-1)`
 * (IW, the printloops), `lda #<(Header-4)` (Loader) and `lda #(X+2)` over an
 * import all arrived here as `(...)`.  The local case linked the bank as 0
 * and the low word unrelocated; the import case dropped the import.  Evaluate
 * the inner text and keep its relocation.  Only the consumed text is read
 * (an ORCA operand ends at white space), and only the additive grammar is
 * unwrapped, so precedence never changes. */
static void expr_unwrap_parens(const char *expr, const expr_context_t *ctx,
                               expr_result_t *r) {
    if (!r || !ctx || !r->is_resolved || r->is_relocatable || r->is_external ||
        r->div_zero || r->overflow || r->malformed)
        return;
    const char *end = expr_parse_end && expr_parse_end >= expr
                      ? expr_parse_end : expr + strlen(expr);
    char buf[256];
    size_t n = (size_t)(end - expr);
    if (n == 0 || n >= sizeof(buf)) return;
    memcpy(buf, expr, n);
    buf[n] = '\0';
    char *lhs = buf;
    while (*lhs == ' ' || *lhs == '\t') lhs++;
    size_t ll = strlen(lhs);
    while (ll && (lhs[ll - 1] == ' ' || lhs[ll - 1] == '\t')) lhs[--ll] = '\0';
    if (ll < 3 || lhs[0] != '(' || lhs[ll - 1] != ')') return;
    int d = 0;
    for (size_t i = 0; i < ll; i++) {
        if (lhs[i] == '(') d++;
        else if (lhs[i] == ')' && --d == 0 && i != ll - 1) return;  /* (a)+(b) */
    }
    lhs[ll - 1] = '\0';
    lhs++;
    for (const char *c = lhs; *c; c++) {
        if (!(asm_is_letter(*c) || (*c >= '0' && *c <= '9') || *c == '_' ||
              *c == '.' || *c == '@' || *c == '~' || *c == '$' || *c == '+' ||
              *c == '-' || *c == ' ' || *c == '\t' || *c == '(' || *c == ')'))
            return;
    }
    const char *save_end = expr_parse_end;
    bool s_seen = expr_pipe_seen, s_dep = expr_pipe_dependent,
         s_syn = expr_pipe_syntax_error, s_pc = expr_refs_pc;
    expr_result_t inner;
    memset(&inner, 0, sizeof(inner));
    expr_parse_end = lhs;
    (void)expr_evaluate_impl(lhs, ctx, &inner);
    expr_normalize_shift(lhs, ctx, &inner);
    expr_unwrap_parens(lhs, ctx, &inner);
    expr_parse_end = save_end;
    expr_pipe_seen = s_seen;
    expr_pipe_dependent = s_dep;
    expr_pipe_syntax_error = s_syn;
    expr_refs_pc = s_pc;
    if (inner.is_resolved && (inner.is_relocatable || inner.is_external) &&
        inner.value == r->value)
        *r = inner;
}

/* Ledger ASM-71.  A difference `plus - minus` (+ constants) whose two ends the
 * assembler cannot cancel: either end is an import, or they are labels of two
 * different segments.  Its value is a constant -- the distance between them --
 * but only once both are placed, so it must reach the linker with BOTH terms.
 * It did not: an import contributed zero and the other term was folded into
 * the addend (`Z-A1` became `Z + -offset(A1)`, which relocates by the load
 * address), a trailing import was dropped (`A1-Z` became a cRELOC of A1), and
 * two labels of different segments were subtracted as offsets.
 *
 * Only the additive grammar over the consumed text is classified (an ORCA
 * operand ends at white space), with at most one pair of outer parentheses.
 * The linker's evaluator folds `rel - rel` to a constant when both terms share
 * a layout and refuses the link otherwise, which is the right answer for a
 * distance between two load segments. */
static void expr_classify_link_diff(const char *expr, const expr_context_t *ctx,
                                    expr_result_t *r) {
    if (!r || !ctx || !ctx->symbols || !r->is_resolved || r->div_zero ||
        r->overflow || r->malformed)
        return;
    const char *end = expr_parse_end && expr_parse_end >= expr
                      ? expr_parse_end : expr + strlen(expr);
    char buf[256];
    size_t n = (size_t)(end - expr);
    if (n == 0 || n >= sizeof(buf)) return;
    memcpy(buf, expr, n);
    buf[n] = '\0';
    char *s = buf;
    while (*s == ' ' || *s == '\t') s++;
    size_t sl = strlen(s);
    while (sl && (s[sl - 1] == ' ' || s[sl - 1] == '\t')) s[--sl] = '\0';
    if (sl >= 3 && s[0] == '(' && s[sl - 1] == ')') {
        int d = 0;
        for (size_t i = 0; i < sl; i++) {
            if (s[i] == '(') d++;
            else if (s[i] == ')' && --d == 0 && i != sl - 1) return;
        }
        s[sl - 1] = '\0';
        s++;
    }

    symbol_t *term[2] = { NULL, NULL };
    int sign_of[2] = { 0, 0 };
    char spell[2][64];
    int terms = 0;
    int sign = +1;
    bool expect_operand = true;
    /* Ledger ASM-140: parentheses group additive terms; the sign before a
     * group multiplies every term inside it.  Finder Main.aii:
     * `ldx #(EndDynamRAM-StartDynamRAM)-2`. */
    int outer_stack[8];
    int depth = 0;
    int outer = +1;
    while (*s) {
        if (*s == ' ' || *s == '\t') { s++; continue; }
        if (*s == '(') {
            if (!expect_operand || depth >= 8) return;
            outer_stack[depth++] = outer;
            outer *= sign;
            sign = +1;
            s++;
            continue;
        }
        if (*s == ')') {
            if (expect_operand || depth == 0) return;
            outer = outer_stack[--depth];
            sign = +1;
            s++;
            continue;
        }
        if (*s == '+') {
            if (!expect_operand) sign = +1;
            expect_operand = true; s++; continue;
        }
        if (*s == '-') {
            /* Binary minus sets the sign; a unary one flips it. */
            sign = expect_operand ? -sign : -1;
            expect_operand = true; s++; continue;
        }
        if (!expect_operand) return;
        if ((*s >= '0' && *s <= '9') || *s == '$' || *s == '%') {
            s++;
            while ((*s >= '0' && *s <= '9') || (*s >= 'A' && *s <= 'F') ||
                   (*s >= 'a' && *s <= 'f') || *s == '_') s++;
            expect_operand = false; sign = +1;
            continue;
        }
        if (asm_is_letter(*s) || *s == '_' || *s == '.' || *s == '@' || *s == '~') {
            char name[64];
            size_t k = 0;
            while (*s && (asm_is_letter(*s) || (*s >= '0' && *s <= '9') ||
                          *s == '_' || *s == '.' || *s == '@' || *s == '~' ||
                          *s == '$')) {
                if (k >= sizeof(name) - 1) return;
                name[k++] = *s++;
            }
            name[k] = '\0';
            symbol_t *sym = expr_lookup_reloc(ctx, name);
            if (!sym) return;
            if (sym->type == SYM_EXTERNAL || expr_sym_is_reloc(sym, ctx)) {
                if (terms == 2) return;
                term[terms] = sym;
                sign_of[terms] = sign * outer;
                memcpy(spell[terms], name, k + 1);
                terms++;
            }
            expect_operand = false; sign = +1;
            continue;
        }
        return;   /* any other operator or primary: not this grammar */
    }
    if (terms != 2 || expect_operand || depth != 0) return;
    int pi = sign_of[0] > 0 ? 0 : 1, mi = 1 - pi;
    if (sign_of[pi] <= 0 || sign_of[mi] >= 0) return;

    bool ext[2], local[2];
    symbol_t *t[2] = { term[pi], term[mi] };
    const char *sp[2] = { spell[pi], spell[mi] };
    for (int i = 0; i < 2; i++) {
        ext[i] = t[i]->type == SYM_EXTERNAL;
        local[i] = !ext[i] && t[i]->segment == ctx->segment;
    }
    /* Two labels of one segment cancel here; that answer is already right. */
    if (!ext[0] && !ext[1] && t[0]->segment == t[1]->segment) return;

    for (int i = 0; i < 2; i++) {
        if (ext[i] || local[i]) continue;
        /* A label of another segment must be a name the linker knows. */
        bool global = (t[i]->flags & SYMF_EXPORTED) || t[i]->type == SYM_PROC ||
                      t[i]->type == SYM_SEGMENT || t[i]->type == SYM_ENTRY;
        if (!global) {
            snprintf(r->diff_blocked, sizeof(r->diff_blocked), "%s", sp[i]);
            if (!ctx->pass1 && !ctx->equate && !expr_blocked_diff[0])
                safe_strcpy(expr_blocked_diff, sp[i], sizeof(expr_blocked_diff));
            return;
        }
    }

    int32_t contrib = 0;
    for (int i = 0; i < 2; i++) {
        int32_t v = ext[i] ? 0 : (int32_t)t[i]->value;
        contrib += i == 0 ? v : -v;
        if (local[i]) {
            r->diff_name[i][0] = '\0';
            r->diff_value[i] = t[i]->value;
        } else {
            snprintf(r->diff_name[i], sizeof(r->diff_name[i]), "%s", sp[i]);
            r->diff_value[i] = 0;
        }
    }
    r->diff_addend = r->value - contrib;
    r->link_diff = true;
    if (ctx->equate) return;
    r->is_relocatable = true;
    r->is_symdiff = false;
    r->is_bare_symbol = false;
    r->is_external = false;
    r->ext_in_expr = true;
    r->segment = 0;
    snprintf(r->external_name, sizeof(r->external_name), "%s",
             r->diff_name[0][0] ? r->diff_name[0] : r->diff_name[1]);
}

/* Ledger ASM-166.  An additive expression whose first term is a constant and a
 * later `+` term an import or a relocatable label is written with that label
 * first.  The relocation is decided by the leading symbol, so `$26+X` and
 * `rec.field+X` over an imported X assembled as the bare constant: GS.OS's
 * SCSI drivers say `lda |inq.group\` / `+internal_buff` (Filter startup,
 * Driver Mgmt, Command Table), and Apple's SCSICD.DRIVER reads internal_buff
 * + $26 where ours read $0026.  `X+$26` already relocated.  Only the plain
 * `+`/`-` grammar with no blank (a blank may start an ASM-71 comment) and
 * known symbols is touched; the value is unchanged. */
static const char *expr_lead_reloc_first(const char *expr, const expr_context_t *ctx,
                                         char *buf, size_t cap) {
    if (!expr || !ctx || !ctx->symbols) return expr;
    const char *e = expr;
    while (*e == ' ' || *e == '\t') e++;
    size_t n = strlen(e);
    while (n && (e[n - 1] == ' ' || e[n - 1] == '\t')) n--;
    if (n == 0 || n >= cap || n >= 256) return expr;
    for (size_t i = 0; i < n; i++) {
        char c = e[i];
        if (!(asm_is_letter(c) || (c >= '0' && c <= '9') || c == '_' || c == '.' ||
              c == '@' || c == '~' || c == '$' || c == '%' || c == '+' || c == '-'))
            return expr;
    }
    /* Terms: [start, end) with the sign character before each (0 = first). */
    size_t ts[32], te[32];
    char sg[32];
    int nt = 0;
    size_t i = 0;
    while (i < n) {
        char sign = 0;
        if (e[i] == '+' || e[i] == '-') {
            if (nt == 0) return expr;      /* a leading sign: leave it */
            sign = e[i++];
            if (i < n && (e[i] == '+' || e[i] == '-')) return expr;
        }
        size_t s = i;
        while (i < n && e[i] != '+' && e[i] != '-') i++;
        if (i == s || nt == 32) return expr;
        ts[nt] = s; te[nt] = i; sg[nt] = sign; nt++;
    }
    if (nt < 2) return expr;
    /* The first term must be a constant: a number, or a known absolute name. */
    char name[256];
    memcpy(name, e + ts[0], te[0] - ts[0]);
    name[te[0] - ts[0]] = '\0';
    if (!((name[0] >= '0' && name[0] <= '9') || name[0] == '$' || name[0] == '%')) {
        const symbol_t *s0 = expr_lookup_reloc(ctx, name);
        if (!s0 || s0->type == SYM_EXTERNAL ||
            !((s0->flags & SYMF_ABSOLUTE) || s0->segment == 0))
            return expr;
    }
    int move = -1;
    for (int t = 1; t < nt; t++) {
        memcpy(name, e + ts[t], te[t] - ts[t]);
        name[te[t] - ts[t]] = '\0';
        if ((name[0] >= '0' && name[0] <= '9') || name[0] == '$' || name[0] == '%')
            continue;
        const symbol_t *s = expr_lookup_reloc(ctx, name);
        if (!s) return expr;               /* unknown: leave it to the evaluator */
        bool reloc = s->type == SYM_EXTERNAL ||
                     (!(s->flags & SYMF_ABSOLUTE) && s->segment != 0);
        if (reloc) {
            if (sg[t] != '+' || move >= 0) return expr;
            move = t;
        }
    }
    if (move < 0) return expr;
    size_t o = 0;
    memcpy(buf + o, e + ts[move], te[move] - ts[move]);
    o += te[move] - ts[move];
    for (int t = 0; t < nt; t++) {
        if (t == move) continue;
        buf[o++] = t == 0 ? '+' : sg[t];
        memcpy(buf + o, e + ts[t], te[t] - ts[t]);
        o += te[t] - ts[t];
    }
    buf[o] = '\0';
    return buf;
}

/* Ledger ASM-229.  Asm65816 keeps an expression it cannot fix as FEval's
 * postfix (SPOST: a priority-stack conversion; FKeep SKEXP2 writes each token:
 * $81 constant, $83 label name, the operator through OPCODE).  An operand that
 * multiplies, divides or masks an import is such an expression; ORCA Linker
 * evaluates it (exp.asm Mul/Div/And.. NoRelocate2: error 16 only when an
 * operand is relocatable), so an import that is a constant links.  Tokens in
 * Asm.asm TOKLIST order, with FEval's ICP/NSP priorities. */
static const char *const k_orca_tok[19] = {
    "+", "-", "*", "/", "|", "!", "-", ".NOT.", ".AND.", ".OR.", ".EOR.",
    "<=", ">=", "<>", "<", ">", "=", "(", ")" };
static const uint8_t k_orca_icp[19] = { 2,2,3,3,3,3,4,4,3,2,2,1,1,1,1,1,1,8,8 };
static const uint8_t k_orca_nsp[19] = { 2,2,3,3,3,3,4,4,3,2,2,1,1,1,1,1,1,0,0 };
static const uint8_t k_orca_omf[17] = { 0x01,0x02,0x03,0x04,0x07,0x07,0x06,0x0B,0x08,
                                        0x09,0x0A,0x0C,0x0D,0x0E,0x0F,0x10,0x11 };
enum { ORCA_T_MINUS = 1, ORCA_T_UMINUS = 6, ORCA_T_NOT = 7, ORCA_T_LP = 17, ORCA_T_RP = 18 };

static bool orca_pf_put(uint8_t *out, size_t *n, size_t cap, const void *b, size_t len) {
    if (*n + len > cap) return false;
    memcpy(out + *n, b, len);
    *n += len;
    return true;
}

static bool orca_pf_value(uint8_t *out, size_t *n, size_t cap, uint32_t v) {
    uint8_t b[5] = { 0x81, (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    return orca_pf_put(out, n, cap, b, 5);
}

/* Compile `text` (up to a blank, a comma or the end).  Operands: decimal, $hex,
 * %binary, @octal, a constant symbol ($81) or an import ($83).  Anything else --
 * `*`, a string, an attribute, a relocatable label -- returns false and the
 * operand keeps the ASM-179 refusal. */
static bool expr_orca_postfix(const char *text, const expr_context_t *ctx,
                              uint8_t *out, size_t cap, size_t *out_len,
                              char *first_import, size_t fi_size, int *seen) {
    if (seen) *seen = 0;      /* ASM-230: 1 an import, 2 a relocatable operand */
    uint8_t ops[64];
    int top = 0, npar = 0, imports = 0;
    bool sflag = false;               /* an operand was just read */
    size_t n = 0;
    const char *c = text;
    for (;;) {
        if (!*c || *c == ' ' || *c == '\t' || *c == ',' || *c == ';') break;
        if (!sflag) {                 /* STKOP: an operand, after one unary plus */
            const char *s = c;
            if (*s == '+') s++;
            uint32_t v = 0;
            bool num = false;
            if (*s == '$' && isxdigit((unsigned char)s[1])) {
                for (s++; isxdigit((unsigned char)*s); s++)
                    v = v * 16 + (uint32_t)(isdigit((unsigned char)*s) ? *s - '0' : (toupper((unsigned char)*s) - 'A' + 10));
                num = true;
            } else if (*s == '%' && (s[1] == '0' || s[1] == '1')) {
                for (s++; *s == '0' || *s == '1'; s++) v = v * 2 + (uint32_t)(*s - '0');
                num = true;
            } else if (*s == '@' && s[1] >= '0' && s[1] <= '7') {
                for (s++; *s >= '0' && *s <= '7'; s++) v = v * 8 + (uint32_t)(*s - '0');
                num = true;
            } else if (isdigit((unsigned char)*s)) {
                for (; isdigit((unsigned char)*s); s++) v = v * 10 + (uint32_t)(*s - '0');
                num = true;
            }
            if (num) {
                if (EXPR_ISALNUM(*s) || *s == '_' || *s == '~') return false;
                if (!orca_pf_value(out, &n, cap, v)) return false;
                c = s; sflag = true;
                continue;
            }
            if (EXPR_ISALPHA(*s) || *s == '_' || *s == '~') {
                char name[128];
                size_t k = 0;
                while (EXPR_ISALNUM(*s) || *s == '_' || *s == '~') {
                    if (k >= sizeof(name) - 1) return false;
                    name[k++] = *s++;
                }
                name[k] = '\0';
                if (*s == ':' && k == 1 && strchr("LlTtCc", name[0]) &&
                    (EXPR_ISALPHA(s[1]) || s[1] == '_' || s[1] == '~')) {
                    /* ASM-231: SATRB.  C: and a local L: are numbers; L:/T:
                     * of a label not in the segment is $84/$85 + name. */
                    char at = (char)toupper((unsigned char)name[0]);
                    char an[64];
                    size_t m = 0;
                    for (s++; expr_attr_name_char(*s); s++) {
                        if (m >= sizeof(an) - 1) return false;
                        an[m++] = *s;
                    }
                    an[m] = '\0';
                    bool sp = expr_attr_probe;
                    expr_attr_probe = true;
                    uint32_t av = expr_attr_value(at, an, ctx);
                    expr_attr_probe = sp;
                    if (at == 'C' || (at == 'L' && expr_attr_last_local)) {
                        if (!orca_pf_value(out, &n, cap, av)) return false;
                    } else if (expr_attr_last_local) {
                        return false;                     /* a local T: (tool_gap) */
                    } else {
                        uint8_t h[2] = { (uint8_t)(at == 'L' ? 0x84 : 0x85), (uint8_t)m };
                        if (!orca_pf_put(out, &n, cap, h, 2) || !orca_pf_put(out, &n, cap, an, m))
                            return false;
                        if (seen) *seen |= 1;
                        if (!imports++ && first_import && fi_size)
                            safe_strcpy(first_import, an, fi_size);
                    }
                    c = s; sflag = true;
                    continue;
                }
                if (*s == ':') return false;              /* an attribute */
                const symbol_t *sym = expr_lookup_reloc(ctx, name);
                if (!sym || sym->type == SYM_EXTERNAL) {
                    uint8_t h[2] = { 0x83, (uint8_t)k };
                    if (!orca_pf_put(out, &n, cap, h, 2) || !orca_pf_put(out, &n, cap, name, k))
                        return false;
                    if (seen) *seen |= 1;
                    if (!imports++ && first_import && fi_size)
                        safe_strcpy(first_import, name, fi_size);
                } else if (expr_sym_is_reloc(sym, ctx)) {
                    if (seen) *seen |= 2;
                    return false;                         /* error 16 at the link */
                } else if (!orca_pf_value(out, &n, cap, (uint32_t)sym->value)) {
                    return false;
                }
                c = s; sflag = true;
                continue;
            }
        }
        int t = -1;                   /* STKSM: the first TOKLIST entry that matches */
        for (int i = 0; i < 19 && t < 0; i++) {
            size_t L = strlen(k_orca_tok[i]);
            size_t j = 0;
            while (j < L && c[j] && toupper((unsigned char)c[j]) == k_orca_tok[i][j]) j++;
            if (j == L) t = i;
        }
        if (t < 0) return false;
        c += strlen(k_orca_tok[t]);
        if (t == ORCA_T_NOT) {
            if (sflag) return false;
        } else if (t == ORCA_T_MINUS && !sflag) {
            t = ORCA_T_UMINUS;
        } else if (t == ORCA_T_LP) {
            if (sflag) return false;
            npar++;
        } else if (t == ORCA_T_RP) {
            if (--npar < 0 || !sflag) return false;
        } else {
            if (!sflag) return false;
            sflag = false;
        }
        if (t == ORCA_T_RP) {         /* PS4: list operations back to the '(' */
            for (;;) {
                if (top == 0) return false;
                uint8_t o = ops[--top];
                if (o == ORCA_T_LP) break;
                if (!orca_pf_put(out, &n, cap, &k_orca_omf[o], 1)) return false;
            }
            continue;
        }
        while (top > 0 && k_orca_nsp[ops[top - 1]] >= k_orca_icp[t]) {   /* PS7 */
            uint8_t o = ops[--top];
            if (!orca_pf_put(out, &n, cap, &k_orca_omf[o], 1)) return false;
        }
        if (top >= (int)sizeof(ops)) return false;
        ops[top++] = (uint8_t)t;
    }
    if (npar != 0 || !sflag || !imports) return false;
    while (top > 0) {                 /* PS2A */
        uint8_t o = ops[--top];
        if (o == ORCA_T_LP || !orca_pf_put(out, &n, cap, &k_orca_omf[o], 1)) return false;
    }
    *out_len = n;
    return true;
}

static char expr_orca_postfix_pending[96];
static char expr_orca_postfix_done[8][96];   /* written this line */
static int  expr_orca_postfix_done_n;

/* `text` (NULL, 0) at a line's start also forgets what that line wrote. */
static char expr_orca_postfix_attr_err[256];   /* ASM-231: the pending one's L:/T: text */

bool expr_take_orca_postfix(char *text, size_t size) {
    if (!text) expr_orca_postfix_done_n = 0;
    if (!expr_orca_postfix_pending[0]) { expr_orca_postfix_attr_err[0] = '\0'; return false; }
    if (text && size) safe_strcpy(text, expr_orca_postfix_pending, size);
    expr_orca_postfix_pending[0] = '\0';
    return true;
}

/* ASM-231: the ASM-204 text for the postfix expr_take_orca_postfix just
 * returned, when an attribute made it; read once. */
bool expr_take_orca_postfix_attr_err(char *text, size_t size) {
    if (!expr_orca_postfix_attr_err[0]) return false;
    if (text && size) safe_strcpy(text, expr_orca_postfix_attr_err, size);
    expr_orca_postfix_attr_err[0] = '\0';
    return true;
}

void expr_consume_orca_postfix(const char *text) {
    if (!text) return;
    if (strcmp(text, expr_orca_postfix_pending) == 0) {
        expr_orca_postfix_pending[0] = '\0';
        expr_orca_postfix_attr_err[0] = '\0';
    }
    if (expr_orca_postfix_done_n < 8)
        safe_strcpy(expr_orca_postfix_done[expr_orca_postfix_done_n++], text,
                    sizeof(expr_orca_postfix_done[0]));
}

/* A later evaluation of an operand the line already wrote (a listing or check
 * pass) is not a new record to take. */
static bool expr_orca_postfix_was_done(const char *text) {
    for (int i = 0; i < expr_orca_postfix_done_n; i++)
        if (strcmp(expr_orca_postfix_done[i], text) == 0) return true;
    return false;
}

/* Ledger ASM-230.  Whether an ORCA operand uses a relational (<= >= <> < > =)
 * or logical (.AND. .OR. .EOR. .NOT.) operator, outside quotes.  A leading
 * < > ^ is the byte-select prefix; << and >> are not ORCA operators. */
static bool orca_has_logic_op(const char *s) {
    if (!s) return false;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '<' || *s == '>' || *s == '^') s++;
    char q = 0;
    for (; *s && *s != ' ' && *s != '\t' && *s != ';'; s++) {
        if (q) { if (*s == q) q = 0; continue; }
        if (*s == '\'' || *s == '"') { q = *s; continue; }
        if ((*s == '<' || *s == '>') && s[1] == *s) { s++; continue; }
        if (*s == '<' || *s == '>' || *s == '=') return true;
        if (*s == '.') {
            static const char *const w[4] = { "AND.", "OR.", "EOR.", "NOT." };
            for (int i = 0; i < 4; i++) {
                size_t j = 0;
                while (w[i][j] && toupper((unsigned char)s[1 + j]) == w[i][j]) j++;
                if (!w[i][j]) return true;
            }
        }
    }
    return false;
}

static char expr_orca_logic_refused[96];

bool expr_take_orca_logic_refused(char *text, size_t size) {
    if (!expr_orca_logic_refused[0]) return false;
    if (text && size) safe_strcpy(text, expr_orca_logic_refused, size);
    expr_orca_logic_refused[0] = '\0';
    return true;
}

int expr_evaluate(const char *expr, const expr_context_t *ctx, expr_result_t *result) {
    const char *source_expr = expr;   /* ASM-229: the operand as written */
    char ext_buf[512];
    char lead_buf[512];
    char attr_buf[512];
    expr_attr_undef = false;
    expr_attr_undef_name[0] = '\0';
    expr_attr_ext_seen = false;                 /* ASM-231 */
    expr_attr_ext_err[0] = '\0';
    /* Ledger ASM-241.  An equate kept as an expression (ASM-235, Asm65816
     * LBEXPR: FSntx PIMDR EV4 when the operand is not a constant) carries its
     * operand's text, which can hold an attribute: `y equ l:nowhere` with
     * `nowhere` external is SATRB's TOK_ISP 3, the linker's length attribute.
     * The ASM-70 expansion below came after the attribute rewrite, so the
     * attribute in `y`'s text was never seen: `dc i1'y'` and `lda #y` were 0.
     * Spell such a name out first, so the attribute is handled as written. */
    char pre_buf[512];
    const char *pre = expr_expand_ext_base(expr, ctx, pre_buf, sizeof(pre_buf));
    if (pre != expr && strchr(pre, ':')) {
        expr = pre;
        source_expr = pre;
    }
    expr = expr_attr_rewrite(expr, ctx, attr_buf, sizeof(attr_buf));   /* ASM-204 */
    bool attr_ext = expr_attr_ext_seen;
    char attr_ext_err[256];
    safe_strcpy(attr_ext_err, expr_attr_ext_err, sizeof(attr_ext_err));
    bool attr_undef = expr_attr_undef;
    char attr_undef_name[64];
    safe_strcpy(attr_undef_name, expr_attr_undef_name, sizeof(attr_undef_name));
    expr = expr_lead_reloc_first(expr, ctx, lead_buf, sizeof(lead_buf));   /* ASM-166 */
    expr = expr_expand_ext_base(expr, ctx, ext_buf, sizeof(ext_buf));   /* ASM-70 */
    expr_pipe_seen = false;
    expr_pipe_dependent = false;
    expr_refs_pc = false;
    expr_pipe_syntax_error = false;
    expr_pipe_normalized = false;
    expr_bitwise_reloc = false;
    expr_muldiv_reloc = false;
    expr_parse_end = expr;
    int status = expr_evaluate_impl(expr, ctx, result);
    if (result) result->refs_pc = expr_refs_pc;
    /* ASM-204: `L:name` of a name not yet defined is a forward reference,
     * reported as an undefined name if it never resolves.  In an ORCA AIF
     * condition it is 0 with no error: Asm65816 FEval SATRB LB4-LB7 returns 0
     * with TOK_ISP 2/3/4, and SUSTN puts $8000 only for TOK_ISP 1 (a label). */
    if (attr_undef && result && !(ctx && ctx->orca_undef_8000)) {
        result->is_resolved = false;
        result->undefined_count++;
        if (!result->undefined_sym[0])
            safe_strcpy(result->undefined_sym, attr_undef_name, sizeof(result->undefined_sym));
        if (!expr_first_undefined[0])
            safe_strcpy(expr_first_undefined, attr_undef_name, sizeof(expr_first_undefined));
    }
    expr_normalize_shift(expr, ctx, result);   /* ASM-66 */
    if (result && ctx && !ctx->pass1 && !ctx->equate && result->is_resolved && !expr_reloc_op[0] &&
        (expr_bitwise_reloc || expr_muldiv_reloc)) {
        size_t n = (size_t)(expr_parse_end > expr ? expr_parse_end - expr : 0);   /* ASM-179 */
        if (n == 0 || n >= sizeof(expr_reloc_op)) n = strlen(expr);
        if (n >= sizeof(expr_reloc_op)) n = sizeof(expr_reloc_op) - 1;
        size_t plen = 0;
        if (expr_orca_ops && !result->link_diff &&
            expr_orca_postfix(source_expr, ctx, result->orca_postfix,
                              sizeof(result->orca_postfix), &plen,
                              result->external_name, sizeof(result->external_name), NULL)) {
            result->orca_postfix_len = (uint8_t)plen;                   /* ASM-229 */
            result->ext_in_expr = true;   /* the emit sites route it as an import */
            memcpy(result->orca_postfix_text, expr, n < sizeof(result->orca_postfix_text)
                                                    ? n : sizeof(result->orca_postfix_text) - 1);
            result->orca_postfix_text[n < sizeof(result->orca_postfix_text)
                                      ? n : sizeof(result->orca_postfix_text) - 1] = '\0';
            if (!expr_orca_postfix_pending[0] &&
                !expr_orca_postfix_was_done(result->orca_postfix_text))
                safe_strcpy(expr_orca_postfix_pending, result->orca_postfix_text,
                            sizeof(expr_orca_postfix_pending));
        } else {
            memcpy(expr_reloc_op, expr, n);
            expr_reloc_op[n] = '\0';
        }
    }
    /* Ledger ASM-230.  A relational or logical operator on an import is the
     * same case as ASM-229: Asm65816 writes FEval's postfix and the ORCA Linker
     * evaluates it (exp.asm EQ..NE, And/Or/Eor/Not: NoRelocate).  The value
     * computed here from an import's placeholder is not the program's value.
     * A relocatable operand under these operators has no record (error 16). */
    if (result && ctx && !ctx->pass1 && !ctx->equate && ctx->implicit_extern && expr_orca_ops &&
        !result->link_diff && !expr_reloc_op[0] && !result->orca_postfix_len &&
        orca_has_logic_op(source_expr)) {   /* an emitted operand only, not a condition */
        size_t plen = 0;
        int seen = 0;
        size_t n = strlen(source_expr);
        if (n >= sizeof(result->orca_postfix_text)) n = sizeof(result->orca_postfix_text) - 1;
        if (expr_orca_postfix(source_expr, ctx, result->orca_postfix,
                              sizeof(result->orca_postfix), &plen,
                              result->external_name, sizeof(result->external_name), &seen)) {
            result->orca_postfix_len = (uint8_t)plen;
            result->ext_in_expr = true;
            result->is_relocatable = false;
            memcpy(result->orca_postfix_text, source_expr, n);
            result->orca_postfix_text[n] = '\0';
            if (!expr_orca_postfix_pending[0] &&
                !expr_orca_postfix_was_done(result->orca_postfix_text))
                safe_strcpy(expr_orca_postfix_pending, result->orca_postfix_text,
                            sizeof(expr_orca_postfix_pending));
        } else if ((seen || result->is_relocatable || result->is_external || result->ext_in_expr) &&
                   !expr_orca_logic_refused[0]) {
            memcpy(expr_orca_logic_refused, source_expr,
                   n < sizeof(expr_orca_logic_refused) ? n : sizeof(expr_orca_logic_refused) - 1);
            expr_orca_logic_refused[n < sizeof(expr_orca_logic_refused) ? n
                                    : sizeof(expr_orca_logic_refused) - 1] = '\0';
        }
    }
    /* Ledger ASM-231: an attribute the linker supplies. */
    if (attr_ext && result && ctx && !ctx->pass1) {
        if (!result->orca_postfix_len && !result->link_diff) {
            size_t plen = 0;
            size_t n = strlen(source_expr);
            if (n >= sizeof(result->orca_postfix_text)) n = sizeof(result->orca_postfix_text) - 1;
            if (expr_orca_postfix(source_expr, ctx, result->orca_postfix,
                                  sizeof(result->orca_postfix), &plen,
                                  result->external_name, sizeof(result->external_name), NULL)) {
                result->orca_postfix_len = (uint8_t)plen;
                result->ext_in_expr = true;
                result->is_relocatable = false;
                memcpy(result->orca_postfix_text, source_expr, n);
                result->orca_postfix_text[n] = '\0';
                if (!expr_orca_postfix_pending[0] &&
                    !expr_orca_postfix_was_done(result->orca_postfix_text)) {
                    safe_strcpy(expr_orca_postfix_pending, result->orca_postfix_text,
                                sizeof(expr_orca_postfix_pending));
                    safe_strcpy(expr_orca_postfix_attr_err, attr_ext_err,
                                sizeof(expr_orca_postfix_attr_err));
                }
            }
        }
        if (!result->orca_postfix_len && !expr_attr_err[0])
            safe_strcpy(expr_attr_err, attr_ext_err, sizeof(expr_attr_err));
    }
    expr_unwrap_parens(expr, ctx, result);     /* ASM-67 */
    expr_classify_link_diff(expr, ctx, result);   /* ASM-71 */
    /* Ledger ASM-73.  A base counted twice, or subtracted with nothing to
     * cancel it, has no relocation record: a cRELOC adds the base once.  A
     * difference the linker can take (link_diff) is not this case. */
    if (result && ctx && !ctx->pass1 && !ctx->equate && !result->link_diff &&
        result->base_terms && result->net_bases != 0 && result->net_bases != 1 &&
        !expr_unbalanced[0]) {
        size_t n = (size_t)(expr_parse_end > expr ? expr_parse_end - expr : 0);
        if (n == 0 || n >= sizeof(expr_unbalanced)) n = strlen(expr);
        if (n >= sizeof(expr_unbalanced)) n = sizeof(expr_unbalanced) - 1;
        memcpy(expr_unbalanced, expr, n);
        expr_unbalanced[n] = '\0';
    }
    if (expr_pipe_binding != EXPR_PIPE_SHIFT || !result) return status;
    bool balanced;
    bool infix = expr_has_infix_pipe(expr, &balanced);
    if (!(expr_pipe_seen || infix)) return status;
    if (expr_pipe_normalized) return status;     /* ASM-178: the pipe shift was emitted as a relocation (or a constant) */
    /* These already have precise diagnostics and fatal consumer handling. */
    if (result->div_zero || result->overflow) return status;
    bool dependent = expr_pipe_dependent || !result->is_resolved;
    const char *tail = expr_parse_end;
    if (tail) while (*tail == ' ' || *tail == '\t') tail++;
    bool trailing = tail && *tail && *tail != ';';
    bool malformed = !balanced ||
        (expr_pipe_seen && expr_pipe_syntax_error) ||
        (!dependent && (trailing || result->malformed));
    if (malformed || dependent) {
        result->is_resolved = false;
        result->is_relocatable = false;
        result->is_external = false;
        result->ext_in_expr = false;
        /* Failed results are never cached. The driver clears provisional
         * errors before final emission, when forward absolute EQUs resolve. */
        if (!ctx || !ctx->pass1) {
            if (expr_pipe_errors++ == 0) {
                expr_pipe_first_malformed = malformed;
                snprintf(expr_pipe_first_error, sizeof(expr_pipe_first_error),
                         "%s", expr ? expr : "");
            }
        }
        return -1;
    }
    return status;
}

bool expr_has_forward_refs(const char *expr, const expr_context_t *ctx) {
    expr_result_t result;
    expr_evaluate(expr, ctx, &result);
    return !result.is_resolved;
}

/*===========================================================================
 * Expression Cache (Iteration 47)
 *
 * Caches evaluated expressions to avoid re-evaluation in pass 2.
 * Cache is keyed by expression text + PC value + effective pipe binding.
 *===========================================================================*/

/* Expression cache with linear probing (Iteration 50) */
#define EXPR_CACHE_SIZE 512     /* Power of 2 for faster modulo */
#define EXPR_CACHE_MAX_LEN 64
#define EXPR_CACHE_PROBES 4     /* Max probes for collision resolution */

typedef struct {
    char          expr[EXPR_CACHE_MAX_LEN];
    uint32_t      pc;
    uint32_t      expr_hash;  /* Iteration 52: Full hash for quick rejection */
    expr_pipe_binding_t pipe_binding;
    bool                orca_ops;      /* ASM-180 */
    expr_result_t result;
    bool          valid;
} expr_cache_entry_t;

static expr_cache_entry_t g_expr_cache[EXPR_CACHE_SIZE];
static int g_cache_hits = 0;
static int g_cache_misses = 0;

/* FNV-1a hash for expression strings (Iteration 50, updated Iteration 52) */
static uint32_t expr_string_hash(const char *expr) {
    uint32_t hash = 2166136261U;  /* FNV offset basis */
    int c;
    while ((c = (unsigned char)*expr++)) {
        hash ^= c;
        hash *= 16777619U;  /* FNV prime */
    }
    return hash;
}

/* Compute cache index from expression hash and PC */
static unsigned int expr_cache_index(uint32_t expr_hash, uint32_t pc) {
    uint32_t hash = expr_hash;
    /* Better PC mixing with golden ratio */
    hash ^= (pc * 2654435761U);
    hash ^= (hash >> 16);
    return hash & (EXPR_CACHE_SIZE - 1);  /* Fast modulo for power of 2 */
}

void expr_cache_init(void) {
    memset(g_expr_cache, 0, sizeof(g_expr_cache));
    g_cache_hits = 0;
    g_cache_misses = 0;
}

void expr_cache_clear(void) {
    for (int i = 0; i < EXPR_CACHE_SIZE; i++) {
        g_expr_cache[i].valid = false;
    }
}

/* Try to get cached result with linear probing (Iteration 50, updated Iteration 52) */
bool expr_cache_get(const char *expr, uint32_t pc, expr_result_t *result) {
    if (!expr || !result) return false;
    if (strlen(expr) >= EXPR_CACHE_MAX_LEN) return false;

    /* Iteration 52: Compute hash once for quick rejection */
    uint32_t expr_hash = expr_string_hash(expr);
    unsigned int base_idx = expr_cache_index(expr_hash, pc);

    /* Linear probe up to EXPR_CACHE_PROBES slots */
    for (int probe = 0; probe < EXPR_CACHE_PROBES; probe++) {
        unsigned int idx = (base_idx + probe) & (EXPR_CACHE_SIZE - 1);
        expr_cache_entry_t *entry = &g_expr_cache[idx];

        if (!entry->valid) {
            /* Empty slot - entry not in cache */
            break;
        }

        /* Iteration 52: Quick rejection using hash before strcmp() */
        if (entry->pc == pc && entry->expr_hash == expr_hash &&
            entry->pipe_binding == expr_pipe_binding && entry->orca_ops == expr_orca_ops &&
            strcmp(entry->expr, expr) == 0) {
            *result = entry->result;
            g_cache_hits++;
            return true;
        }
    }

    g_cache_misses++;
    return false;
}

/* Store result in cache with linear probing (Iteration 50, updated Iteration 52) */
void expr_cache_put(const char *expr, uint32_t pc, const expr_result_t *result) {
    if (!expr || !result) return;
    if (strlen(expr) >= EXPR_CACHE_MAX_LEN) return;

    /* Only cache resolved expressions */
    if (!result->is_resolved) return;

    /* Iteration 52: Compute and store hash for quick rejection */
    uint32_t expr_hash = expr_string_hash(expr);
    unsigned int base_idx = expr_cache_index(expr_hash, pc);

    /* Find first empty or matching slot within probe range */
    for (int probe = 0; probe < EXPR_CACHE_PROBES; probe++) {
        unsigned int idx = (base_idx + probe) & (EXPR_CACHE_SIZE - 1);
        expr_cache_entry_t *entry = &g_expr_cache[idx];

        /* Use empty slot or overwrite matching entry */
        if (!entry->valid || (entry->pc == pc && entry->expr_hash == expr_hash &&
            entry->pipe_binding == expr_pipe_binding && entry->orca_ops == expr_orca_ops &&
                              strcmp(entry->expr, expr) == 0)) {
            strncpy(entry->expr, expr, EXPR_CACHE_MAX_LEN - 1);
            entry->expr[EXPR_CACHE_MAX_LEN - 1] = '\0';
            entry->pc = pc;
            entry->expr_hash = expr_hash;
            entry->pipe_binding = expr_pipe_binding;
            entry->orca_ops = expr_orca_ops;
            entry->result = *result;
            entry->valid = true;
            return;
        }
    }

    /* All probe slots full - overwrite first slot (LRU-ish) */
    expr_cache_entry_t *entry = &g_expr_cache[base_idx];
    strncpy(entry->expr, expr, EXPR_CACHE_MAX_LEN - 1);
    entry->expr[EXPR_CACHE_MAX_LEN - 1] = '\0';
    entry->pc = pc;
    entry->expr_hash = expr_hash;
    entry->pipe_binding = expr_pipe_binding;
    entry->orca_ops = expr_orca_ops;
    entry->result = *result;
    entry->valid = true;
}

/* Cached expression evaluation */
int expr_evaluate_cached(const char *expr, const expr_context_t *ctx,
                         expr_result_t *result, uint32_t pc) {
    /* This historical cache has no symbol-table generation/scope identity.
     * Under the new pipe policy, re-evaluate context-bearing expressions so
     * an earlier absolute symbol cannot hide a later relocatable dependency. */
    if (expr_pipe_binding == EXPR_PIPE_SHIFT && ctx && ctx->symbols)
        return expr_evaluate(expr, ctx, result);
    /* ASM-204: an attribute's value is not a function of text and PC. */
    if (expr_orca_ops && expr && strchr(expr, ':'))
        return expr_evaluate(expr, ctx, result);
    /* ASM-229: an ORCA operand's postfix depends on the symbol table (is a
     * name an import?), and its pending record is per evaluation. */
    if (expr_orca_ops && ctx && !ctx->pass1 && expr && strpbrk(expr, "*/|!.<>="))
        return expr_evaluate(expr, ctx, result);
    /* Try cache first */
    if (expr_cache_get(expr, pc, result)) {
        return 0;
    }

    /* Evaluate and cache */
    int ret = expr_evaluate(expr, ctx, result);
    if (ret == 0) {
        expr_cache_put(expr, pc, result);
    }
    return ret;
}

/* Get cache statistics */
void expr_cache_stats(int *hits, int *misses) {
    if (hits) *hits = g_cache_hits;
    if (misses) *misses = g_cache_misses;
}

/* Print cache statistics */
void expr_cache_print_stats(FILE *fp) {
    if (!fp) return;
    int total = g_cache_hits + g_cache_misses;
    int hit_rate = total > 0 ? (g_cache_hits * 100 / total) : 0;
    fprintf(fp, "; Expression cache: %d hits, %d misses (%d%% hit rate)\n",
            g_cache_hits, g_cache_misses, hit_rate);
}
