/*
 * encoder.h - reziigs typed-template fieldspec encoder (MVP, Phase 0-2)
 * Part of the Rosetta toolchain
 *
 * A `type NAME { fieldspec... }` template is parsed into a flat field list
 * (rez_template_t).  For a `resource NAME(id) { values... }` body, the
 * encoder walks the field list and the body value list in lockstep and
 * emits each field at its CORRECT width/encoding (vs the old type-blind
 * heuristic that emitted every number as 2 bytes).
 *
 * MVP scope (this file): the non-switch, non-array FIXED-LAYOUT field
 * kinds needed by the priority GS/OS chrome types rMenuItem / rWindParam1
 * / rCDEVFlags / rWindColor:
 *   byte/char (1), integer/word (2), longint (4),
 *   point (4 = 2xi16), rect (8 = 4xi16),
 *   pstring[n] (length byte + chars, pad/truncate),
 *   fill {byte|word|long}[n] (n*size zero bytes),
 *   defaulted fields ("integer = EXPR;" — emitted from the default when the
 *   body omits a value), and named-enum fields ("integer a,b,c=val;").
 *
 * The remaining field kinds (string/cstring/wstring/hex-string, array +
 * $$Countof, switch/case + key + optional, bitstring, forward-ref backpatch,
 * multi-input) are NOT implemented here; a template that contains any of
 * them is marked rez_template_t.encodable=false so parse_resource keeps the
 * existing raw heuristic / hexdata path (regression-safe for untemplated and
 * not-yet-supported types, e.g. a custom scheme type / rCtlColorTbl).
 */

#ifndef REZ_ENCODER_H
#define REZ_ENCODER_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    REZ_F_BYTE,     /* 1 byte LE  (byte/char) */
    REZ_F_WORD,     /* 2 bytes LE (integer/word) */
    REZ_F_LONG,     /* 4 bytes LE (longint) */
    REZ_F_POINT,    /* 4 bytes = 2 x i16 */
    REZ_F_RECT,     /* 8 bytes = 4 x i16 */
    REZ_F_PSTRING,  /* length byte + chars; pad/truncate to fixed_len if >0 */
    /* Ledger REZ-01.  `cstring` and `string` were in the unsupported set, so
     * a template using either was refused outright -- and before that refusal
     * existed, they fell through to the raw path and emitted the characters
     * with NO terminator, which for a C string is the difference between a
     * resource and a buffer overrun in whatever reads it. */
    REZ_F_CSTRING,  /* chars + NUL; pad/truncate to fixed_len if >0 */
    REZ_F_STRING,   /* chars only, no count and no terminator; pad to fixed_len */
    /* Ledger REZ-17.  2-byte little-endian count of the characters, then the
     * characters; no terminator, no padding.  Measured: Apple's Installer
     * rDiskNames (Disk_1 INSTALLER, type $0002 id 1). */
    REZ_F_WSTRING,
    REZ_F_FILL,     /* count zero bytes (count = unit_width * fill_count) */
    /* Phase 3 - array family.
     * REZ_F_ARRAY: a repeated-element group ("array [NAME] { fieldspec... }").
     *   `elem` is a sub-template (the element fieldspec); the encoder emits the
     *   element template once per element in the body's array group.  The count
     *   of a NAMED array is what $$Countof(NAME) reads, wherever the count
     *   field sits: there is no separate count-field kind, `integer =
     *   $$Countof(NAME)` is an ordinary computed field.
     * REZ_F_LABEL: `name:` -- a zero-width marker.  Its value is the BIT offset
     *   of the next byte emitted, as Rez defines labels. */
    REZ_F_ARRAY,
    REZ_F_LABEL,
    /* Phase 4 — switch/case (discriminated union).
     * REZ_F_KEY: a "key TYPE = CONST;" field — always emits its CONST at the
     *   key width (byte/word/long); the body never supplies a value for it (it
     *   is the variant tag, written automatically when its case is selected).
     * REZ_F_SWITCH: a "switch { case Name: ... }" field.  `cases` is the case
     *   list (name + a sub-template of that case's fields, beginning with the
     *   case's REZ_F_KEY).  At emit the body names ONE case (an identifier
     *   selector); the encoder emits THAT case's sub-template. */
    REZ_F_KEY,
    REZ_F_SWITCH,
    /* REZ_F_BITS: `bitstring[n]` -- an n-bit unsigned field (bit_width, 1..32).
     *   Consecutive BITS fields fill a byte from its HIGH bits; the run must end
     *   on a byte boundary.  Enum names and a default work as for a scalar.
     * REZ_F_REVERSE: `ReverseBytes { fieldspec... }` -- the enclosed fields
     *   (`elem`) are laid out in declaration order and then their bytes are
     *   written in reverse order (TypesIIGS.r's rVersion). */
    REZ_F_BITS,
    REZ_F_REVERSE,
    /* REZ_F_OPTIONAL: `optional [NAME] { fieldspec... }` (REZ-09).  The body
     *   supplies a leading run of the group's fields; the rest are not
     *   written.  The number written is what $$optionalcount(NAME) reads
     *   (rControlTemplate's pCount).  `elem` holds the fields, `array_name`
     *   the name. */
    REZ_F_OPTIONAL,
    REZ_F_UNSUPPORTED /* string/... — disables encoder for the type */
} rez_field_kind_t;

/* A captured expression whose value depends on the resource image or on
 * array counts: `$$Word(label)`, `$$Countof(array)`, a label offset.  It is
 * kept as the token stream the parser read and is evaluated -- by the parser's
 * own evaluator, through rez_expr_hooks_t -- once the layout it needs exists.
 * Expressions over constants and #define macros never reach this type: the
 * parser folds them at the declaration. */
typedef struct {
    int      type;        /* parser token type */
    char    *text;        /* identifier text (owned), else NULL */
    size_t   text_len;
    int64_t  value;       /* numbers */
    int      line;
    int      raw_name;    /* identifier is an array-name argument, not a label */
} rez_etok_t;

typedef struct rez_expr_s {
    rez_etok_t *toks;     /* terminated by a type-0 (EOF) token */
    size_t      count;    /* tokens before the terminator */
    char       *src;      /* the expression as written, for diagnostics */
} rez_expr_t;

void rez_expr_free(rez_expr_t *e);

/* A named value in an enum-style field: "integer a, b, c=val;" */
typedef struct {
    char    *name;
    int64_t  value;
} rez_enum_val_t;

/* forward decl: an array element / switch-case fieldspec is itself a template. */
struct rez_template_s;

/* A switch case: a selector name + its variant fieldspec sub-template (which
 * begins with the case's REZ_F_KEY field). */
typedef struct {
    char                  *name;
    struct rez_template_s *body;         /* NULL when the case cannot be encoded */
    char                  *unsupported;  /* why, refused when a body selects it (REZ-11) */
} rez_case_t;

typedef struct rez_field_s {
    rez_field_kind_t kind;

    /* PSTRING/CSTRING/STRING/FILL: fixed length if [n] present (0 = variable).
       `len_expr` stands in for it when [n] depends on the layout (rCursor's
       string[2*$$Word(height)*$$Word(width)]). */
    int      fixed_len;
    rez_expr_t *len_expr;
    char    *label;         /* LABEL: the name */

    /* Defaulted field: "integer = EXPR;" — has_default => emit default_val
       (as the field's width) when the resource body omits this field. */
    bool     has_default;
    int64_t  default_val;
    /* A COMPUTED field: `integer = (list-start)/8;`.  When set, the field's
       value is this expression (evaluated after layout when it needs to be)
       and the body supplies nothing for it.  Constant defaults stay in
       default_val and keep the body-may-override behaviour. */
    rez_expr_t *expr;

    /* Named-enum values (e.g. "integer leftJust,centerJust,rightJust=-1;"):
       a body identifier matching one of these maps to its value. */
    rez_enum_val_t *enums;
    size_t          enum_count;

    /* Phase 3 — array family.
     * ARRAY: `elem` is the element sub-template; array_name optionally names
     *   the group; array_terminated => emit a longint(0) list terminator after
     *   the elements (the RezIIGS==1 "longint = 0;" pattern — actually carried
     *   by the trailing defaulted-long field, so this flag stays false unless a
     *   future caller sets it). */
    int      count_width;     /* FILL: the unit width (1, 2 or 4) */
    char    *array_name;      /* ARRAY: the array group name or NULL */
    struct rez_template_s *elem;  /* ARRAY: element fieldspec sub-template */

    /* Phase 4 — switch/case.
     * KEY: key_width is the emitted width (1/2/4); default_val carries CONST.
     * SWITCH: cases[] is the case list. */
    int          key_width;   /* KEY: 1, 2, or 4 */
    int          bit_width;   /* BITS: 1..32 */
    bool         is_char;     /* BYTE declared `char`: takes a 0/1-char string (REZ-03) */
    long         array_fixed; /* ARRAY: `array[n]` element count, 0 = any (REZ-08) */
    rez_case_t  *cases;       /* SWITCH: the case arms */
    size_t       case_count;  /* SWITCH: number of cases */
} rez_field_t;

typedef struct rez_template_s {
    rez_field_t *fields;
    size_t       field_count;
    size_t       field_cap;

    /* false => the template uses a field kind the encoder can't emit
       (string/switch/...).  true => rez_encode_body can encode this type. */
    bool         encodable;

    /* Ledger REZ-01.  When `encodable` is false the parser used to fall back
       SILENTLY to a raw heuristic that emits plausible-looking wrong bytes: the
       variant tag of a switch vanished, so `rTest(1){7, Alpha{9}}` and
       `rTest(2){7, Beta{9}}` both produced `07 00 00 00 09 00`, and the compile
       exited 0.

       A template that exists but cannot be encoded is a construct this compiler
       does not support, and the caller has to be told WHICH.  `unsupported`
       names it; the raw path stays available only for types with NO template at
       all, which is the legitimate untemplated case. */
    char        *unsupported;
} rez_template_t;

/* Free a template allocated by the parser. */
void rez_template_free(rez_template_t *t);

/* Append a field; grows the field array. */
rez_field_t *rez_template_add_field(rez_template_t *t, rez_field_kind_t kind);

/* Width in bytes of a fixed-width primitive/composite kind (0 for variable). */
size_t rez_field_fixed_width(const rez_field_t *f);

/*
 * Encode a resource body against a template.  Reads the body as a flat list
 * of pre-tokenized "values" the caller supplies via the rez_body_cursor
 * callback interface below; emits into *out (malloc'd, caller frees).
 *
 * Returns true on success. A mismatch returns false and the caller must
 * report an error rather than replacing the declared layout with raw bytes.
 */

/* Body value kinds the encoder consumes (produced by parse_resource from the
 * token stream).  POINT/RECT in a body may arrive either as a brace group of
 * sub-numbers or as bare consecutive numbers — the encoder pulls as many
 * numbers as the field needs. */
typedef enum {
    REZ_V_NUMBER,
    REZ_V_STRING,
    REZ_V_IDENT,     /* unresolved/enum identifier (text retained) */
    REZ_V_LBRACE,    /* '{' opens a group (point/rect/array elem) */
    REZ_V_RBRACE,    /* '}' */
    REZ_V_END        /* no more body values */
} rez_value_kind_t;

typedef struct {
    rez_value_kind_t kind;
    int64_t          num;   /* for REZ_V_NUMBER */
    const char      *text;  /* for REZ_V_STRING / REZ_V_IDENT */
    /* Ledger REZ-01.  The token and value carried the decoded string as a bare
     * `char *`, so every consumer measured it with `strlen` and an embedded NUL
     * truncated it: `pstring "x\0x00y"` emitted `01 78` -- one byte of a
     * three-byte string, with the length byte agreeing.  The decoded length is
     * known exactly at the point the escape loop finishes; it is now carried. */
    size_t           len;   /* REZ_V_STRING: decoded length, NULs included */
} rez_value_t;

/* Pull-style body cursor: next() returns the next value; the encoder peeks by
 * caching one value internally. */
typedef struct {
    void *ctx;
    bool (*next)(void *ctx, rez_value_t *out); /* false at end-of-body */
} rez_body_cursor_t;

bool rez_encode_body(const rez_template_t *t,
                     rez_body_cursor_t *cur,
                     uint8_t **out, size_t *out_len);

/*===========================================================================
 * Layout-dependent expressions
 *
 * The encoder lays the body out left to right.  An expression that needs
 * something not yet laid out answers REZ_EV_FORWARD; the encoder reserves the
 * field and evaluates it again, with the finished layout, when the body ends.
 *===========================================================================*/

typedef struct rez_layout_s rez_layout_t;   /* the image so far + labels + counts */

typedef enum {
    REZ_EV_OK,        /* *out is the value */
    REZ_EV_FORWARD,   /* needs data that has not been laid out yet */
    REZ_EV_ERROR      /* `err` says why */
} rez_ev_status_t;

/* Queries an evaluator makes of the layout.  Each returns 1 = answered,
 * 0 = not available YET (a forward reference; only while the layout is still
 * being built), -1 = never available (the layout is final and the thing does
 * not exist). */
int rez_layout_label(const rez_layout_t *L, const char *name, int64_t *bit);
int rez_layout_count(const rez_layout_t *L, const char *array, long *count);
int rez_layout_read(const rez_layout_t *L, int64_t byte_off, int width, int64_t *value);
/* REZ-11: labels and array counts inside an array element exist once per
 * element.  rez_layout_label / rez_layout_count look in the current element
 * first; rez_layout_label_at names element idx of the innermost array, and
 * rez_layout_array_index gives the current (1-based) index of array name. */
int rez_layout_label_at(const rez_layout_t *L, const char *name, long idx, int64_t *bit);
int rez_layout_array_index(const rez_layout_t *L, const char *name, long *idx);

typedef struct {
    void *ctx;
    rez_ev_status_t (*eval)(void *ctx, const rez_expr_t *e,
                            const rez_layout_t *L, int64_t *out,
                            char *err, size_t errsz);
} rez_expr_hooks_t;

/* rez_encode_body with layout expressions.  A template holding one needs
 * hooks.  On failure `err` (if given) receives the cause; an empty message
 * means the body simply did not fit the template. */
bool rez_encode_body_ex(const rez_template_t *t, rez_body_cursor_t *cur,
                        const rez_expr_hooks_t *hooks,
                        char *err, size_t errsz,
                        uint8_t **out, size_t *out_len);

#endif /* REZ_ENCODER_H */
