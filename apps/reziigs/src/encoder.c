/*
 * encoder.c - reziigs typed-template fieldspec encoder (MVP, Phase 0-2)
 * Part of the Rosetta toolchain.  See encoder.h for scope.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform_compat.h"
#include <stdarg.h>
#include "encoder.h"

/*===========================================================================
 * Template lifecycle
 *===========================================================================*/

void rez_template_free(rez_template_t *t) {
    if (!t) return;
    for (size_t i = 0; i < t->field_count; i++) {
        for (size_t e = 0; e < t->fields[i].enum_count; e++) {
            free(t->fields[i].enums[e].name);
        }
        free(t->fields[i].enums);
        free(t->fields[i].array_name);
        free(t->fields[i].label);
        rez_expr_free(t->fields[i].expr);
        rez_expr_free(t->fields[i].len_expr);
        rez_template_free(t->fields[i].elem); /* recurse into array element */
        for (size_t c = 0; c < t->fields[i].case_count; c++) {
            free(t->fields[i].cases[c].name);
            free(t->fields[i].cases[c].unsupported);   /* REZ-11 */
            rez_template_free(t->fields[i].cases[c].body);
        }
        free(t->fields[i].cases);
    }
    free(t->fields);
    free(t->unsupported);   /* Ledger REZ-01 */
    free(t);
}

rez_field_t *rez_template_add_field(rez_template_t *t, rez_field_kind_t kind) {
    if (!t) return NULL;
    if (t->field_count >= t->field_cap) {
        size_t nc = t->field_cap ? t->field_cap * 2 : 8;
        rez_field_t *tmp = realloc(t->fields, nc * sizeof(rez_field_t));
        if (!tmp) return NULL;
        t->fields = tmp;
        t->field_cap = nc;
    }
    rez_field_t *f = &t->fields[t->field_count++];
    memset(f, 0, sizeof(*f));
    f->kind = kind;
    return f;
}

size_t rez_field_fixed_width(const rez_field_t *f) {
    switch (f->kind) {
        case REZ_F_BYTE:  return 1;
        case REZ_F_WORD:  return 2;
        case REZ_F_LONG:  return 4;
        case REZ_F_POINT: return 4;
        case REZ_F_RECT:  return 8;
        default:          return 0;
    }
}

/*===========================================================================
 * Output buffer
 *===========================================================================*/

typedef struct {
    uint8_t *buf;
    size_t   len;
    size_t   cap;
    bool     oom;
} obuf_t;

static bool ob_reserve(obuf_t *o, size_t extra) {
    if (o->oom) return false;
    if (o->len + extra <= o->cap) return true;
    size_t nc = o->cap ? o->cap : 64;
    while (nc < o->len + extra) nc *= 2;
    uint8_t *tmp = realloc(o->buf, nc);
    if (!tmp) { o->oom = true; return false; }
    o->buf = tmp;
    o->cap = nc;
    return true;
}

static void ob_le(obuf_t *o, int64_t v, int width) {
    if (!ob_reserve(o, (size_t)width)) return;
    for (int i = 0; i < width; i++) {
        o->buf[o->len++] = (uint8_t)((v >> (8 * i)) & 0xFF);
    }
}

static void ob_byte(obuf_t *o, uint8_t b) {
    if (!ob_reserve(o, 1)) return;
    o->buf[o->len++] = b;
}

/*===========================================================================
 * Body cursor with 1-value peek
 *
 * Phase 3: the cursor is materialized into an indexable value array so the
 * encoder can LOOK AHEAD (the $$Countof count field is emitted BEFORE the
 * array group it counts, so a single-pass pull cursor can't size it).  bcur_t
 * is now a thin {vals[], n, pos} window; peek/advance operate on the index.
 *===========================================================================*/

typedef struct {
    rez_value_t *vals;   /* materialized body values (not owned) */
    size_t       n;
    size_t       pos;
} bcur_t;

static bool bc_peek(bcur_t *b, rez_value_t *out) {
    if (b->pos >= b->n) return false;
    *out = b->vals[b->pos];
    return true;
}

static bool bc_advance(bcur_t *b) {
    if (b->pos >= b->n) return false;
    b->pos++;
    return true;
}

/* Consume group-closing braces after an array or variant. Geometry consumes
 * exactly its own pair so it cannot swallow the next field's coordinates. */
static void bc_skip_close_braces(bcur_t *b) {
    rez_value_t v;
    while (bc_peek(b, &v) && v.kind == REZ_V_RBRACE) bc_advance(b);
}

/* Pull one coordinate, without crossing the end of its brace group. */
static bool bc_next_number(bcur_t *b, int64_t *out) {
    rez_value_t v;
    if (bc_peek(b, &v)) {
        if (v.kind == REZ_V_NUMBER) {
            *out = v.num;
            bc_advance(b);
            return true;
        }
        if (v.kind == REZ_V_IDENT) {
            /* Ledger REZ-01.  An identifier where a number is expected used
             * to encode as 0.  The caller cannot tell that from a genuine
             * zero, so a typo'd name became a valid-looking resource.  Refuse
             * instead; the parser reports a body/template mismatch. */
            return false;
        }
        /* A string where a number is expected: cannot encode reliably. */
        return false;
    }
    return false;
}

/*===========================================================================
 * Layout state: the image so far, its labels, array counts, and the fields
 * whose value has to wait for the rest of the image.
 *===========================================================================*/

typedef struct { char *name; int64_t bit; } lbl_t;
typedef struct { char *name; long count; } cnt_t;

typedef enum { PT_VALUE, PT_CHECK } patch_kind_t;

/* REZ-11: the array elements being laid out, outermost first.  A label or
 * count laid out inside an element belongs to that element; a field waiting
 * for later data keeps a copy, so it is resolved in its own element. */
#define REZ_ACTX_MAX 8
typedef struct { const char *name; long idx; } actx_t;

typedef struct {
    patch_kind_t      kind;
    size_t            off;      /* VALUE: where the reserved slot is */
    int               width;    /* VALUE: its width */
    int64_t           expect;   /* CHECK: what the emitted data implies */
    const rez_expr_t *expr;
    const char       *what;     /* CHECK: the thing being checked */
    bool              done;
    actx_t            actx[REZ_ACTX_MAX];   /* REZ-11: element context, set by add_patch */
    int               nactx;
} patch_t;

struct rez_layout_s {
    obuf_t   o;
    lbl_t   *lbls;  size_t nl, cl;
    cnt_t   *cnts;  size_t nc, cc;
    patch_t *pats;  size_t np, cp;
    bool     final;             /* the image is complete; nothing is "later" */
    actx_t   actx[REZ_ACTX_MAX];/* REZ-11: element context */
    int      nactx;
};

/* The name a label or count laid out now is filed under: inside an array
 * element it is the element's own, `name` + US + index. */
static void scoped_key(const actx_t *actx, int nactx, const char *name,
                       char *out, size_t n) {
    if (nactx > 0) snprintf(out, n, "%s\x1f%ld", name, actx[nactx - 1].idx);
    else snprintf(out, n, "%s", name);
}

typedef struct {
    rez_layout_t          L;
    const rez_expr_hooks_t *hooks;
    char                  err[256];    /* first failure only */
    uint64_t              bit_acc;     /* BITS: bits not yet written as a byte */
    int                   bit_n;       /* BITS: how many of them (0..7 between fields) */
} enc_t;

#define OB(E) (&(E)->L.o)

static void enc_fail(enc_t *E, const char *fmt, ...) {
    if (E->err[0]) return;              /* the first cause is the real one */
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(E->err, sizeof(E->err), fmt, ap);
    va_end(ap);
}

static int find_label(const rez_layout_t *L, const char *key, int64_t *bit) {
    for (size_t i = 0; i < L->nl; i++)
        if (strcasecmp(L->lbls[i].name, key) == 0) { *bit = L->lbls[i].bit; return 1; }
    return 0;
}

static int find_count(const rez_layout_t *L, const char *key, long *count) {
    for (size_t i = 0; i < L->nc; i++)
        if (strcasecmp(L->cnts[i].name, key) == 0) { *count = L->cnts[i].count; return 1; }
    return 0;
}

/* The current element's own first (REZ-11), then the resource's. */
int rez_layout_label(const rez_layout_t *L, const char *name, int64_t *bit) {
    char key[128];
    if (L->nactx > 0) {
        scoped_key(L->actx, L->nactx, name, key, sizeof(key));
        if (find_label(L, key, bit)) return 1;
    }
    if (find_label(L, name, bit)) return 1;
    return L->final ? -1 : 0;
}

int rez_layout_label_at(const rez_layout_t *L, const char *name, long idx, int64_t *bit) {
    char key[128];
    snprintf(key, sizeof(key), "%s\x1f%ld", name, idx);
    if (find_label(L, key, bit)) return 1;
    return L->final ? -1 : 0;
}

int rez_layout_array_index(const rez_layout_t *L, const char *name, long *idx) {
    for (int i = L->nactx - 1; i >= 0; i--)
        if (L->actx[i].name && strcasecmp(L->actx[i].name, name) == 0) {
            *idx = L->actx[i].idx;
            return 1;
        }
    return -1;
}

int rez_layout_count(const rez_layout_t *L, const char *array, long *count) {
    char key[128];
    if (L->nactx > 0) {
        scoped_key(L->actx, L->nactx, array, key, sizeof(key));
        if (find_count(L, key, count)) return 1;
    }
    if (find_count(L, array, count)) return 1;
    return L->final ? -1 : 0;
}

int rez_layout_read(const rez_layout_t *L, int64_t byte_off, int width, int64_t *value) {
    if (byte_off < 0 || (uint64_t)byte_off + (uint64_t)width > L->o.len)
        return L->final ? -1 : 0;
    /* A slot still waiting for its value holds zeros, not the answer. */
    for (size_t i = 0; i < L->np; i++) {
        const patch_t *p = &L->pats[i];
        if (p->kind != PT_VALUE || p->done) continue;
        if ((uint64_t)byte_off < p->off + (size_t)p->width &&
            p->off < (uint64_t)byte_off + (uint64_t)width) return 0;
    }
    uint64_t v = 0;
    for (int k = width - 1; k >= 0; k--) v = (v << 8) | L->o.buf[(size_t)byte_off + (size_t)k];
    *value = (int64_t)v;
    return 1;
}

static bool add_label(enc_t *E, const char *name) {
    rez_layout_t *L = &E->L;
    int64_t dummy;
    char key[128];
    scoped_key(L->actx, L->nactx, name, key, sizeof(key));
    if (find_label(L, key, &dummy)) {
        enc_fail(E, "label '%s' is defined more than once in this resource", name);
        return false;
    }
    if (L->nl >= L->cl) {
        size_t nc = L->cl ? L->cl * 2 : 8;
        lbl_t *t = realloc(L->lbls, nc * sizeof(lbl_t));
        if (!t) { L->o.oom = true; return false; }
        L->lbls = t; L->cl = nc;
    }
    L->lbls[L->nl].name = strdup(key);
    L->lbls[L->nl].bit = (int64_t)L->o.len * 8;
    if (!L->lbls[L->nl].name) { L->o.oom = true; return false; }
    L->nl++;
    return true;
}

static bool add_count(enc_t *E, const char *name, long count) {
    rez_layout_t *L = &E->L;
    if (L->nc >= L->cc) {
        size_t nc = L->cc ? L->cc * 2 : 8;
        cnt_t *t = realloc(L->cnts, nc * sizeof(cnt_t));
        if (!t) { L->o.oom = true; return false; }
        L->cnts = t; L->cc = nc;
    }
    char key[128];
    scoped_key(L->actx, L->nactx, name, key, sizeof(key));   /* REZ-11 */
    L->cnts[L->nc].name = strdup(key);
    L->cnts[L->nc].count = count;
    if (!L->cnts[L->nc].name) { L->o.oom = true; return false; }
    L->nc++;
    return true;
}

static bool add_patch(enc_t *E, const patch_t *p) {
    rez_layout_t *L = &E->L;
    if (L->np >= L->cp) {
        size_t nc = L->cp ? L->cp * 2 : 8;
        patch_t *t = realloc(L->pats, nc * sizeof(patch_t));
        if (!t) { L->o.oom = true; return false; }
        L->pats = t; L->cp = nc;
    }
    L->pats[L->np] = *p;
    memcpy(L->pats[L->np].actx, L->actx, sizeof(L->actx));   /* REZ-11 */
    L->pats[L->np].nactx = L->nactx;
    L->np++;
    return true;
}

/* Evaluate a layout expression against the image as it stands. */
static rez_ev_status_t eval_expr(enc_t *E, const rez_expr_t *x, int64_t *out) {
    char msg[256] = "";
    if (!E->hooks || !E->hooks->eval) {
        enc_fail(E, "this field's value depends on the layout, and no "
                    "expression evaluator was supplied");
        return REZ_EV_ERROR;
    }
    rez_ev_status_t st = E->hooks->eval(E->hooks->ctx, x, &E->L, out,
                                        msg, sizeof(msg));
    if (st == REZ_EV_ERROR) enc_fail(E, "%s", msg[0] ? msg : "expression error");
    return st;
}

static void le_store(uint8_t *dst, int64_t v, int width) {
    for (int i = 0; i < width; i++) dst[i] = (uint8_t)(((uint64_t)v >> (8 * i)) & 0xFF);
}

/* After the body is laid out: give every reserved slot its value and verify
 * every length that was taken from the data.  A slot may read another slot
 * (rIcon's string length reads the size word computed from two labels), so
 * resolve until nothing is pending; if a round settles nothing, the
 * expressions depend on each other and there is no answer to guess. */
static bool resolve_patches(enc_t *E) {
    rez_layout_t *L = &E->L;
    L->final = true;
    for (;;) {
        size_t pending = 0;
        bool progress = false;
        for (size_t i = 0; i < L->np; i++) {
            patch_t *p = &L->pats[i];
            if (p->done) continue;
            int64_t v = 0;
            memcpy(L->actx, p->actx, sizeof(L->actx));   /* REZ-11: its own element */
            L->nactx = p->nactx;
            rez_ev_status_t st = eval_expr(E, p->expr, &v);
            L->nactx = 0;
            if (st == REZ_EV_ERROR) return false;
            if (st == REZ_EV_FORWARD) { pending++; continue; }
            if (p->kind == PT_VALUE) {
                le_store(L->o.buf + p->off, v, p->width);
            } else if (v != p->expect) {
                enc_fail(E, "%s: the expression `%s` evaluates to %lld, but "
                            "the data supplied makes it %lld",
                         p->what, p->expr->src ? p->expr->src : "?",
                         (long long)v, (long long)p->expect);
                return false;
            }
            p->done = true;
            progress = true;
        }
        if (!pending) return true;
        if (!progress) {
            for (size_t i = 0; i < L->np; i++)
                if (!L->pats[i].done) {
                    enc_fail(E, "the expression `%s` cannot be resolved: it "
                                "depends, directly or through other fields, on "
                                "its own value",
                             L->pats[i].expr->src ? L->pats[i].expr->src : "?");
                    break;
                }
            return false;
        }
    }
}

/*===========================================================================
 * Field emission
 *===========================================================================*/

/* Resolve an enum identifier on a field to its numeric value. */
static bool enum_lookup(const rez_field_t *f, const char *name, int64_t *out) {
    for (size_t i = 0; i < f->enum_count; i++) {
        if (strcasecmp(f->enums[i].name, name) == 0) {
            *out = f->enums[i].value;
            return true;
        }
    }
    return false;
}

/* A computed field: its value is an expression, and the body gives it none. */
static bool emit_computed(const rez_field_t *f, enc_t *E, int width) {
    int64_t v = 0;
    rez_ev_status_t st = eval_expr(E, f->expr, &v);
    if (st == REZ_EV_ERROR) return false;
    if (st == REZ_EV_OK) { ob_le(OB(E), v, width); return true; }
    patch_t p = { PT_VALUE, OB(E)->len, width, 0, f->expr, NULL, false, {{0}}, 0 };
    ob_le(OB(E), 0, width);                 /* the slot, filled in at the end */
    return add_patch(E, &p);
}


/* Opus 5.6 audit (v3.0.1): a field value that does not fit its width was
 * truncated silently ('integer' 70000 became $1170).  Signed and unsigned
 * spellings of the same bits are both accepted. */
static bool scalar_fits(int64_t v, int width) {
    if (width >= 8 || width <= 0) return true;
    int64_t lo = -(1LL << (8 * width - 1));
    int64_t hi = (1LL << (8 * width)) - 1;
    return v >= lo && v <= hi;
}

static bool check_scalar_range(enc_t *E, int64_t v, int width) {
    if (scalar_fits(v, width)) return true;
    enc_fail(E, "value %lld does not fit a %d-byte field (%lld..%lld)",
             (long long)v, width,
             (long long)-(1LL << (8 * width - 1)),
             (long long)((1LL << (8 * width)) - 1));
    return false;
}

/* Emit one primitive scalar field (byte/word/long).  Handles enum names,
   defaulted fields (body omits -> default), and plain numbers. */
static bool emit_scalar(const rez_field_t *f, bcur_t *b, enc_t *E, int width) {
    obuf_t *o = OB(E);
    rez_value_t v;
    int64_t val = 0;

    if (f->expr) return emit_computed(f, E, width);

    /* Ledger REZ-03: a field declared with a value (`integer = 0;`) is a
     * constant, and the resource body does not supply it.  Apple's bodies
     * show it: Finder main.rez:202 gives TypesIIGS.r's rMenuItem
     * (`integer = 0; integer; char; char; integer; integer; longint;`) six
     * values, `453, "", "", NIL, $8080, ...`; Installer.r:1580 gives its own
     * rMenuItem (two constants among seven fields) five.  Taking a body
     * value here shifted every later field and zero-filled the last. */
    if (f->has_default) {
        if (!check_scalar_range(E, f->default_val, width)) return false;
            ob_le(o, f->default_val, width);
        return true;
    }

    if (bc_peek(b, &v)) {
        if (v.kind == REZ_V_IDENT) {
            int64_t ev;
            if (enum_lookup(f, v.text, &ev)) {
                val = ev;
                bc_advance(b);
                if (!check_scalar_range(E, val, width)) return false;
            ob_le(o, val, width);
                return true;
            }
            /* An identifier matching no enum on this field is not a zero. */
            return false;
        }
        if (v.kind == REZ_V_NUMBER) {
            val = v.num;
            bc_advance(b);
            if (!check_scalar_range(E, val, width)) return false;
            ob_le(o, val, width);
            return true;
        }
        if (v.kind == REZ_V_RBRACE) {
            /* Step over a stray close brace then retry the scalar. */
            bc_advance(b);
            return emit_scalar(f, b, E, width);
        }
        if (v.kind == REZ_V_LBRACE) {
            /* An OPEN brace belongs to a following group (an array group or a
               point/rect), NOT to this plain scalar.  Do not consume it: the
               scalar takes its template default (the common leading-field case,
               e.g. rMenuBar's version/0x8000 words that the body omits because
               it supplies only the menu-ID array group). */
            if (!check_scalar_range(E, f->has_default ? f->default_val : 0, width)) return false;
            ob_le(o, f->has_default ? f->default_val : 0, width);
            return true;
        }
        if (v.kind == REZ_V_STRING && f->is_char) {
            /* Ledger REZ-03: `char` is one character written as a string
             * ("W"); an empty string is the NUL character (Installer.r's
             * rMenuItem items with no key).  A longer string is refused, not
             * truncated. */
            size_t slen = v.text ? (v.len ? v.len : strlen(v.text)) : 0;
            if (slen > 1) {
                enc_fail(E, "a char field takes one character, but the "
                            "string \"%s\" has %zu", v.text, slen);
                return false;
            }
            bc_advance(b);
            if (!check_scalar_range(E, slen ? (uint8_t)v.text[0] : 0, 1)) return false;
            ob_le(o, slen ? (uint8_t)v.text[0] : 0, 1);
            return true;
        }
        /* String where a scalar is expected -> not encodable. */
        return false;
    }

    /* Body exhausted: use default if the field declares one, else 0.
       (A defaulted field that the body simply omits is the common case,
       e.g. rMenuItem "integer = 0" version, rWindParam1 "integer = $50".) */
    /* Opus 5.6 audit (v3.0.1): a required field the body does not supply was
     * silently filled with zero. */
    if (!f->has_default) {
        enc_fail(E, "missing value for a required %d-byte field", width);
        return false;
    }
    val = f->default_val;
    if (!check_scalar_range(E, val, width)) return false;
    ob_le(o, val, width);
    return true;
}

/* Sane upper bound on array elements (memory-safety, Phase-3 risk #4). */
#define REZ_MAX_ARRAY_ELEMS 100000

/* The declared length of a string/fill field.  *fixed is whether a length was
 * declared at all, *fwd that it is declared by an expression that needs data
 * not laid out yet (rIcon: the length is read back from a word computed from
 * labels that follow the string). */
static bool field_len(enc_t *E, const rez_field_t *f, bool *fixed, bool *fwd,
                      int64_t *n) {
    *fwd = false;
    if (!f->len_expr) { *fixed = f->fixed_len > 0; *n = f->fixed_len; return true; }
    int64_t v = 0;
    rez_ev_status_t st = eval_expr(E, f->len_expr, &v);
    if (st == REZ_EV_ERROR) return false;
    *fixed = true;
    if (st == REZ_EV_FORWARD) { *fwd = true; *fixed = false; *n = 0; return true; }
    if (f->kind == REZ_F_FILL && f->count_width > 0) v *= f->count_width;
    if (v < 0 || v > (int64_t)0x7FFFFFFF) {
        enc_fail(E, "the length expression `%s` evaluates to %lld, which is "
                    "not a usable length",
                 f->len_expr->src ? f->len_expr->src : "?", (long long)v);
        return false;
    }
    *n = v;
    return true;
}

/* pstring / cstring / string: one body string, framed by kind. */
static bool emit_stringish(const rez_field_t *f, bcur_t *b, enc_t *E) {
    obuf_t *o = OB(E);
    rez_value_t v;
    const char *s = "";
    size_t slen = 0;
    if (bc_peek(b, &v) && v.kind == REZ_V_STRING) {
        s = v.text ? v.text : "";
        /* Ledger REZ-01: the DECODED length (`strlen` stopped at the first
         * embedded NUL). */
        slen = v.text ? (v.len ? v.len : strlen(s)) : 0;
        bc_advance(b);
    } else {
        /* Opus 5.6 audit (v3.0.2): a missing string field must be diagnosed
         * instead of silently emitting an empty string. */
        const char *kind_name = (f->kind == REZ_F_PSTRING) ? "pstring"
                              : (f->kind == REZ_F_CSTRING) ? "cstring"
                              : (f->kind == REZ_F_WSTRING) ? "wstring"
                              : "string";
        enc_fail(E, "missing value for a required %s field", kind_name);
        return false;
    }

    bool fixed = false, fwd = false;
    int64_t len = 0;
    if (!field_len(E, f, &fixed, &fwd, &len)) return false;
    size_t n = (size_t)len;

    switch (f->kind) {
        case REZ_F_PSTRING:
            if (fixed) {
                size_t used = slen < n ? slen : n;
                ob_byte(o, (uint8_t)used);
                for (size_t k = 0; k < n; k++)
                    ob_byte(o, k < slen ? (uint8_t)s[k] : 0);
            } else {
                size_t used = slen > 255 ? 255 : slen;
                ob_byte(o, (uint8_t)used);
                for (size_t k = 0; k < used; k++) ob_byte(o, (uint8_t)s[k]);
                if (fwd) slen = used;
            }
            break;
        case REZ_F_CSTRING:
            if (fixed) {
                /* Exactly n bytes, and still terminated inside them: a
                 * truncated C string that ran to the field edge with no NUL
                 * would be the original defect in a new place. */
                size_t used = slen < n - 1 ? slen : (n ? n - 1 : 0);
                for (size_t k = 0; k < n; k++)
                    ob_byte(o, k < used ? (uint8_t)s[k] : 0);
            } else {
                for (size_t k = 0; k < slen; k++) ob_byte(o, (uint8_t)s[k]);
                ob_byte(o, 0);
            }
            break;
        case REZ_F_WSTRING:     /* REZ-17 */
            if (slen > 0xFFFF) {
                enc_fail(E, "a wstring of %zu characters does not fit its 2-byte count", slen);
                return false;
            }
            ob_le(o, (int64_t)slen, 2);
            for (size_t k = 0; k < slen; k++) ob_byte(o, (uint8_t)s[k]);
            break;
        default: /* REZ_F_STRING */
            if (fixed) {
                for (size_t k = 0; k < n; k++)
                    ob_byte(o, k < slen ? (uint8_t)s[k] : 0);
            } else {
                for (size_t k = 0; k < slen; k++) ob_byte(o, (uint8_t)s[k]);
            }
            break;
    }

    if (fwd) {
        /* The length is declared by something laid out later, so the data
         * decides the layout and the declaration becomes a constraint on it,
         * checked once the rest is known. */
        patch_t p = { PT_CHECK, 0, 0,
                      f->kind == REZ_F_CSTRING ? (int64_t)slen + 1 : (int64_t)slen,
                      f->len_expr, "a string whose length is declared by a later field",
                      false, {{0}}, 0 };
        return add_patch(E, &p);
    }
    return true;
}

/* Emit one NON-array field at the cursor.  Returns false if the body cannot
 * be encoded against this field (the caller reports it). */
static bool emit_one_field(const rez_field_t *f, bcur_t *b, enc_t *E);
static long emit_array(const rez_field_t *f, bcur_t *b, enc_t *E);
static bool at_array_end(bcur_t *b);
static bool emit_switch(const rez_field_t *f, bcur_t *b, enc_t *E, bool nested);

/* A run of bitstring fields has to end on a byte boundary: Rez has no byte to
 * put the remaining bits in, and padding them would invent data. */
static bool bits_aligned(enc_t *E) {
    if (E->bit_n == 0) return true;
    enc_fail(E, "a run of bitstring fields ends %d bit%s into a byte; the "
                "bitstring widths must add up to a whole number of bytes",
             E->bit_n, E->bit_n == 1 ? "" : "s");
    return false;
}

/* bitstring[n]: take the value like a scalar, check it fits n bits, and put
 * it in the byte being filled from the high bits down. */
static bool emit_bits(const rez_field_t *f, bcur_t *b, enc_t *E) {
    rez_value_t v;
    int64_t val = f->has_default ? f->default_val : 0;
    if (!f->has_default && bc_peek(b, &v)) {   /* a constant takes no body value (REZ-03) */
        if (v.kind == REZ_V_IDENT) {
            if (!enum_lookup(f, v.text, &val)) return false;
            bc_advance(b);
        } else if (v.kind == REZ_V_NUMBER) {
            val = v.num;
            bc_advance(b);
        } else if (v.kind != REZ_V_LBRACE && v.kind != REZ_V_RBRACE) {
            return false;
        }
    }
    if (val < 0 || (uint64_t)val >> f->bit_width) {
        enc_fail(E, "the value %lld does not fit a bitstring[%d] (0..%llu)",
                 (long long)val, f->bit_width,
                 (unsigned long long)(((uint64_t)1 << f->bit_width) - 1));
        return false;
    }
    E->bit_acc = (E->bit_acc << f->bit_width) | (uint64_t)val;
    E->bit_n += f->bit_width;
    while (E->bit_n >= 8) {
        ob_byte(OB(E), (uint8_t)((E->bit_acc >> (E->bit_n - 8)) & 0xFF));
        E->bit_n -= 8;
        E->bit_acc &= ((uint64_t)1 << E->bit_n) - 1;
    }
    return true;
}

/* ReverseBytes { fields }: one body group whose bytes land in reverse. */
static bool emit_reverse(const rez_field_t *f, bcur_t *b, enc_t *E) {
    obuf_t *o = OB(E);
    rez_value_t v;
    bool grouped = bc_peek(b, &v) && v.kind == REZ_V_LBRACE;
    if (grouped) bc_advance(b);
    size_t start = o->len;
    size_t pats = E->L.np;
    for (size_t i = 0; i < f->elem->field_count; i++) {
        if (!emit_one_field(&f->elem->fields[i], b, E)) return false;
        if (o->oom) return false;
    }
    if (!bits_aligned(E)) return false;
    if (E->L.np != pats) {
        enc_fail(E, "a computed field inside ReverseBytes: its value is "
                    "not known until the layout is complete, so its bytes "
                    "cannot be reversed here");
        return false;
    }
    if (grouped) {
        if (!bc_peek(b, &v) || v.kind != REZ_V_RBRACE) return false;
        bc_advance(b);
    }
    for (size_t lo = start, hi = o->len; lo + 1 < hi; lo++, hi--) {
        uint8_t t = o->buf[lo];
        o->buf[lo] = o->buf[hi - 1];
        o->buf[hi - 1] = t;
    }
    return true;
}

static bool emit_one_field(const rez_field_t *f, bcur_t *b, enc_t *E) {
    obuf_t *o = OB(E);
    if (f->kind != REZ_F_BITS && !bits_aligned(E)) return false;
    switch (f->kind) {
        case REZ_F_BITS: return emit_bits(f, b, E);
        case REZ_F_REVERSE: return emit_reverse(f, b, E);
        case REZ_F_BYTE: return emit_scalar(f, b, E, 1);
        case REZ_F_WORD: return emit_scalar(f, b, E, 2);
        case REZ_F_LONG: return emit_scalar(f, b, E, 4);
        case REZ_F_POINT:
        case REZ_F_RECT: {
            rez_value_t v;
            bool grouped = bc_peek(b, &v) && v.kind == REZ_V_LBRACE;
            if (grouped) bc_advance(b);
            int count = f->kind == REZ_F_POINT ? 2 : 4;
            for (int k = 0; k < count; k++) {
                int64_t n;
                if (!bc_next_number(b, &n)) return false;
                ob_le(o, n, 2);
            }
            if (grouped) {
                if (!bc_peek(b, &v) || v.kind != REZ_V_RBRACE) return false;
                bc_advance(b);
            }
            return true;
        }
        case REZ_F_PSTRING:
        case REZ_F_CSTRING:
        case REZ_F_STRING:
        case REZ_F_WSTRING:
            return emit_stringish(f, b, E);
        case REZ_F_FILL: {
            bool fixed, fwd;
            int64_t n;
            if (!field_len(E, f, &fixed, &fwd, &n)) return false;
            if (fwd) {
                enc_fail(E, "a fill whose count is `%s` depends on data laid "
                            "out later; a fill has no data to take its size from",
                         f->len_expr->src ? f->len_expr->src : "?");
                return false;
            }
            for (int64_t k = 0; k < n; k++) ob_byte(o, 0);
            return true;
        }
        case REZ_F_KEY:
            /* The variant tag: always emit the case's CONST at the key width.
               The body supplies NO value for it (it is implied by the selected
               case name). */
            ob_le(o, f->default_val, f->key_width ? f->key_width : 4);
            return true;
        case REZ_F_LABEL:
            return add_label(E, f->label);
        case REZ_F_OPTIONAL: {
            /* REZ-09: `optional NAME { fields }`.  The body gives a leading
             * run of the fields, usually in a brace group of its own
             * (`checkControl {{ $0000, $3002, 0, $C1, 0 }}`); the rest are
             * not written.  How many were is $$optionalcount(NAME). */
            const rez_template_t *et = f->elem;
            if (!et) return false;
            rez_value_t v;
            bool grouped = false;
            if (bc_peek(b, &v) && v.kind == REZ_V_LBRACE) { bc_advance(b); grouped = true; }
            long n = 0;
            for (size_t i = 0; i < et->field_count; i++) {
                if (at_array_end(b)) break;
                if (!emit_one_field(&et->fields[i], b, E)) return false;
                if (o->oom) return false;
                n++;
            }
            if (grouped) {
                if (!bc_peek(b, &v) || v.kind != REZ_V_RBRACE) {
                    enc_fail(E, "optional group %s is given more values than it has fields",
                             f->array_name ? f->array_name : "");
                    return false;
                }
                bc_advance(b);
            }
            /* Kept apart from array counts: `?NAME` is no identifier, so
             * $$Countof cannot read an optional group nor $$optionalcount an
             * array. */
            if (f->array_name && f->array_name[0]) {
                char key[100];
                snprintf(key, sizeof(key), "?%s", f->array_name);
                if (!add_count(E, key, n)) return false;
            }
            return true;
        }
        case REZ_F_ARRAY: {
            /* REZ-08: an array inside a group (KeyEquiv inside a control
             * template's fields); the top-level walk calls emit_array too. */
            long n = emit_array(f, b, E);
            if (n < 0) return false;
            if (f->array_name && f->array_name[0] && !add_count(E, f->array_name, n))
                return false;
            return true;
        }
        case REZ_F_SWITCH:
            return emit_switch(f, b, E, true);   /* REZ-11: e.g. inside an array element */
        default:
            return false;
    }
}

/* Is the cursor positioned at the end of the current array group (a closing
 * brace) or at end-of-body?  An array group is delimited by the body's
 * {...}.  */
static bool at_array_end(bcur_t *b) {
    rez_value_t v;
    if (!bc_peek(b, &v)) return true;            /* end-of-body */
    if (v.kind == REZ_V_RBRACE) return true;     /* closing the group */
    return false;
}

/* Emit the array group named by field f.  Consumes one body brace group:
 * '{' elem elem ... '}'.  Each element is one walk of f->elem's field list.
 * Returns the element count emitted (>=0), or -1 on an unencodable element. */
static long emit_array(const rez_field_t *f, bcur_t *b, enc_t *E) {
    obuf_t *o = OB(E);
    rez_value_t v;
    bool grouped = false;
    if (bc_peek(b, &v) && v.kind == REZ_V_LBRACE) {
        bc_advance(b);   /* consume the array group's '{' */
        grouped = true;
    }
    long count = 0;
    const rez_template_t *et = f->elem;
    while (count < REZ_MAX_ARRAY_ELEMS) {
        /* Element boundary: a grouped array ends at its '}'; an ungrouped
           array runs to end-of-body. */
        if (grouped) {
            if (at_array_end(b)) break;
        } else {
            if (!bc_peek(b, &v)) break;
        }
        /* Emit one element = one walk of the element field list. */
        if (et) {
            /* REZ-11: the element's labels and counts are its own. */
            bool pushed = false;
            if (f->array_name && f->array_name[0]) {
                if (E->L.nactx >= REZ_ACTX_MAX) {
                    enc_fail(E, "arrays nested more than %d deep", REZ_ACTX_MAX);
                    return -1;
                }
                E->L.actx[E->L.nactx].name = f->array_name;
                E->L.actx[E->L.nactx].idx = count + 1;
                E->L.nactx++;
                pushed = true;
            }
            size_t body_before = b->pos;   /* body cursor before this element */
            size_t out_before  = o->len;   /* output length before this element */
            size_t pat_before  = E->L.np;  /* slots reserved before it */
            for (size_t i = 0; i < et->field_count; i++) {
                if (!emit_one_field(&et->fields[i], b, E)) return -1;
                if (o->oom) return -1;
            }
            /* Guard against a non-advancing element template: if an element
               walk consumes ZERO body values, neither at_array_end() (grouped)
               nor bc_peek() (ungrouped) will ever terminate the loop, so it
               would spin to REZ_MAX_ARRAY_ELEMS emitting bogus zero-filled
               elements.  Roll back the spurious element and stop. */
            if (pushed) E->L.nactx--;
            if (b->pos == body_before) {
                o->len = out_before;
                E->L.np = pat_before;
                break;
            }
        } else {
            /* No element template (shouldn't happen) - bail. */
            return -1;
        }
        count++;
    }
    /* REZ-08: `array[n]` takes exactly n elements. */
    if (f->array_fixed && count != f->array_fixed) {
        enc_fail(E, "array[%ld]%s%s is given %ld element%s", f->array_fixed,
                 f->array_name ? " " : "", f->array_name ? f->array_name : "",
                 count, count == 1 ? "" : "s");
        return -1;
    }
    /* Consume the array group's own '}' -- only that one: a nested array is
     * followed by its parent group's fields and braces (REZ-08). */
    if (grouped) {
        if (bc_peek(b, &v) && v.kind == REZ_V_RBRACE) bc_advance(b);
    }
    return count;
}

/* Emit the switch named by field f: the body names one case, optionally
 * followed by a '{ ... }' group of that variant's values; the case's
 * sub-template (KEY first) is emitted.  At a template's top level stray
 * braces around the selector are skipped, as they always were.  Nested --
 * a switch inside an array element (Installer.r's rPicture opcodes, REZ-11)
 * -- every brace opened is closed exactly, so the array keeps its own. */
static bool emit_switch(const rez_field_t *f, bcur_t *b, enc_t *E, bool nested) {
    rez_value_t v;
    const char *sel = NULL;
    int opened = 0;
    while (bc_peek(b, &v)) {
        if (v.kind == REZ_V_IDENT) { sel = v.text; bc_advance(b); break; }
        if (v.kind == REZ_V_LBRACE) { bc_advance(b); opened++; continue; }
        if (!nested && v.kind == REZ_V_RBRACE) { bc_advance(b); continue; }
        break; /* a non-ident where a case selector is required */
    }
    if (!sel) return false;
    const rez_case_t *sc = NULL;
    for (size_t c = 0; c < f->case_count; c++)
        if (strcasecmp(f->cases[c].name, sel) == 0) { sc = &f->cases[c]; break; }
    if (!sc) {
        enc_fail(E, "'%s' is not a case of this switch", sel);
        return false;
    }
    if (!sc->body) {
        enc_fail(E, "case %s uses %s, which this compiler does not encode", sc->name,
                 sc->unsupported ? sc->unsupported : "an unsupported construct");
        return false;
    }
    bool grp = false;
    if (bc_peek(b, &v) && v.kind == REZ_V_LBRACE) { bc_advance(b); grp = true; }
    const rez_template_t *ct = sc->body;
    for (size_t k = 0; k < ct->field_count; k++) {
        if (!emit_one_field(&ct->fields[k], b, E)) return false;
        if (OB(E)->oom) return false;
    }
    if (!nested) {
        if (grp) bc_skip_close_braces(b);
        return true;
    }
    for (int k = (grp ? 1 : 0) + opened; k > 0; k--) {
        if (!bc_peek(b, &v) || v.kind != REZ_V_RBRACE) {
            enc_fail(E, "case %s is given more values than it has fields", sc->name);
            return false;
        }
        bc_advance(b);
    }
    return true;
}

void rez_expr_free(rez_expr_t *e) {
    if (!e) return;
    for (size_t i = 0; i < e->count; i++) free(e->toks[i].text);
    free(e->toks);
    free(e->src);
    free(e);
}

bool rez_encode_body_ex(const rez_template_t *t, rez_body_cursor_t *cur,
                        const rez_expr_hooks_t *hooks,
                        char *err, size_t errsz,
                        uint8_t **out, size_t *out_len) {
    if (err && errsz) err[0] = 0;
    if (!t || !t->encodable) return false;

    /* Materialize the pull cursor into an indexable buffer so the encoder can
       look ahead. */
    rez_value_t *vals = NULL;
    size_t vn = 0, vcap = 0;
    rez_value_t tmpv;
    while (cur->next(cur->ctx, &tmpv)) {
        if (vn >= vcap) {
            size_t nc = vcap ? vcap * 2 : 32;
            rez_value_t *g = realloc(vals, nc * sizeof(rez_value_t));
            if (!g) { free(vals); return false; }
            vals = g; vcap = nc;
        }
        vals[vn++] = tmpv;
    }

    bcur_t b = { vals, vn, 0 };
    enc_t E;
    memset(&E, 0, sizeof(E));
    E.hooks = hooks;

    bool ok = true;
    for (size_t i = 0; i < t->field_count && ok; i++) {
        const rez_field_t *f = &t->fields[i];
        if (f->kind != REZ_F_BITS && !bits_aligned(&E)) { ok = false; break; }
        switch (f->kind) {
            case REZ_F_ARRAY: {
                long n = emit_array(f, &b, &E);
                if (n < 0) { ok = false; break; }
                if (f->array_name && f->array_name[0] &&
                    !add_count(&E, f->array_name, n)) ok = false;
                break;
            }
            case REZ_F_SWITCH:
                if (!emit_switch(f, &b, &E, false)) ok = false;
                break;
            default:
                if (!emit_one_field(f, &b, &E)) ok = false;
                break;
        }
        if (OB(&E)->oom) ok = false;
    }

    if (ok && !bits_aligned(&E)) ok = false;

    /* A template cannot silently discard supplied values. Remaining closing
     * braces belong to already-consumed groups; every actual value must fit. */
    if (ok) {
        bc_skip_close_braces(&b);
        if (b.pos != b.n) ok = false;
    }
    free(vals);

    /* The body is laid out; now the fields that were waiting for it. */
    if (ok && !OB(&E)->oom) ok = resolve_patches(&E);

    if (err && errsz) snprintf(err, errsz, "%s", E.err);
    for (size_t i = 0; i < E.L.nl; i++) free(E.L.lbls[i].name);
    for (size_t i = 0; i < E.L.nc; i++) free(E.L.cnts[i].name);
    free(E.L.lbls); free(E.L.cnts); free(E.L.pats);

    if (!ok || OB(&E)->oom) { free(OB(&E)->buf); return false; }
    *out = OB(&E)->buf;
    *out_len = OB(&E)->len;
    return true;
}

bool rez_encode_body(const rez_template_t *t, rez_body_cursor_t *cur,
                     uint8_t **out, size_t *out_len) {
    return rez_encode_body_ex(t, cur, NULL, NULL, 0, out, out_len);
}
