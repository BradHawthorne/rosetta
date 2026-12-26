/**
 * @file macros.c
 * @brief Macro Processor Implementation
 */

#include "lib65816_util.h"
#include "asm_charclass.h"
#include "macro_preproc.h"
#include "expression.h"   /* ASM-205: expr_get_orca_ops */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <ctype.h>

/* Platform compatibility */
#ifdef _MSC_VER
#define strncasecmp _strnicmp
#define strcasecmp _stricmp
#else
#include <strings.h>  /* strcasecmp, strncasecmp on POSIX */
#endif

#if defined(__GNUC__) || defined(__clang__)
#define ROSETTA_UNUSED __attribute__((unused))
#else
#define ROSETTA_UNUSED
#endif

/*===========================================================================
 * Iteration 57: Character Class Lookup Tables
 *===========================================================================*/

#define MACRO_CC_SPACE   0x01
#define MACRO_CC_ALNUM   0x02

static const uint8_t g_macro_charclass[256] = {
    /* 0x00-0x0F: control chars (tab, LF, VT, FF, CR are whitespace) */
    0, 0, 0, 0, 0, 0, 0, 0, 0, MACRO_CC_SPACE, MACRO_CC_SPACE, MACRO_CC_SPACE, MACRO_CC_SPACE, MACRO_CC_SPACE, 0, 0,
    /* 0x10-0x1F: control chars */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x20-0x2F: space ! " # $ % & ' ( ) * + , - . / */
    MACRO_CC_SPACE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x30-0x3F: 0-9 : ; < = > ? */
    MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM,
    MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, 0, 0, 0, 0, 0, 0,
    /* 0x40-0x4F: @ A-O */
    0, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM,
    MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM,
    /* 0x50-0x5F: P-Z [ \ ] ^ _ */
    MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM,
    MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, 0, 0, 0, 0, 0,
    /* 0x60-0x6F: ` a-o */
    0, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM,
    MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM,
    /* 0x70-0x7F: p-z { | } ~ DEL */
    MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM,
    MACRO_CC_ALNUM, MACRO_CC_ALNUM, MACRO_CC_ALNUM, 0, 0, 0, 0, 0,
    /* 0x80-0xFF: high bytes */
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
};

#define MACRO_ISSPACE(c) (g_macro_charclass[(uint8_t)(c)] & MACRO_CC_SPACE)
#define MACRO_ISALNUM(c) (g_macro_charclass[(uint8_t)(c)] & MACRO_CC_ALNUM)

/* Lowercase lookup table */
static const uint8_t g_macro_tolower[256] = {
    0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,
    32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,
    64,'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o',
    'p','q','r','s','t','u','v','w','x','y','z',91,92,93,94,95,
    96,'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o',
    'p','q','r','s','t','u','v','w','x','y','z',123,124,125,126,127,
    128,129,130,131,132,133,134,135,136,137,138,139,140,141,142,143,
    144,145,146,147,148,149,150,151,152,153,154,155,156,157,158,159,
    160,161,162,163,164,165,166,167,168,169,170,171,172,173,174,175,
    176,177,178,179,180,181,182,183,184,185,186,187,188,189,190,191,
    192,193,194,195,196,197,198,199,200,201,202,203,204,205,206,207,
    208,209,210,211,212,213,214,215,216,217,218,219,220,221,222,223,
    224,225,226,227,228,229,230,231,232,233,234,235,236,237,238,239,
    240,241,242,243,244,245,246,247,248,249,250,251,252,253,254,255
};

#define MACRO_TOLOWER(c) (g_macro_tolower[(uint8_t)(c)])

/*===========================================================================
 * Macro Definitions
 *===========================================================================*/

#define MAX_MACRO_PARAMS 16
#define MAX_MACRO_LINES  256
#define MAX_MACRO_NAME   64

/* Hash table optimization (Iteration 46) */
#define MACRO_HASH_SIZE  127    /* Prime number for better distribution */

/* Hash bucket for O(1) macro lookup */
typedef struct macro_hash_entry {
    struct macro_hash_entry *next;
    size_t macro_index;          /* Index into macros array */
} macro_hash_entry_t;

/* Macro parameter with optional default value (Iteration 45, updated Iteration 52) */
typedef struct {
    char   *name;           /* Parameter name */
    char   *default_value;  /* Default value (NULL if none) */
    bool    has_default;    /* true if has default value */
    bool    is_variadic;    /* true if variadic (&rest) */
    uint8_t name_len;       /* Iteration 52: Cached strlen(name) */
} macro_param_t;

typedef struct {
    char    name[MAX_MACRO_NAME];
    char    suffix_param[32];              /* Suffix pattern param name (e.g., "mod" from .&mod) */
    char   *params[MAX_MACRO_PARAMS];      /* Legacy: simple param names */
    macro_param_t param_info[MAX_MACRO_PARAMS]; /* Extended param info */
    int     param_count;
    int     required_params;   /* Params without defaults */
    int     optional_params;   /* Params with defaults */
    bool    is_variadic;       /* Has &rest parameter */
    bool    has_suffix;        /* true if macro has suffix pattern */
    /* Ledger ASM-28.  The prototype's LABEL COLUMN parameter -- the `&name`
     * written before the macro name, as in `&sectname EQUSECT &Value` -- is
     * the optional label parameter, whatever it is called.  It used to be
     * identified by NAME, against a hardcoded {lab,lbl,l,label}, so any other
     * spelling was treated as an ordinary positional parameter and silently
     * ate the first real argument.  The prototype parser knows which one came
     * from the label column; this records it instead of throwing it away. */
    bool    has_lab;           /* params[0] came from the prototype's label column */
    /* Call-site argument-splitting convention.  MPW splits on every comma
     * (so (a,b,c) → 3 args).  ORCA respects paren nesting (so (a,b,c) is
     * 1 arg).  Set when the body uses ORCA idioms: `c:&var`, `l:&var`,
     * `&var(N)` subscript, or `^label` backward branches. */
    bool    orca_style;
    int     argument_policy; /* -1 legacy/default, 0 explicit MPW, 1 ORCA. */
    int     pipe_binding;    /* ASM-178: expression dialect of the file that defined it (expr_pipe_binding_t) */
    int     lib;             /* ASM-202: 0 = source, else the ORCA macro library that defined it */
    char  **lines;
    int     line_count;
    int     line_capacity;
} macro_def_t;

typedef struct {
    macro_def_t **macros;
    size_t        count;
    size_t        capacity;

    /* Hash table for O(1) lookup (Iteration 46) */
    macro_hash_entry_t *hash_buckets[MACRO_HASH_SIZE];

    /* Ledger ASM-202.  ORCA/M macro libraries.  cur_lib tags the macros being
     * defined (0 = source).  lib_rank says whether a library's macros can be
     * found now and in what order: < 0 not at all, smaller first. */
    int   cur_lib;
    int (*lib_rank)(void *user, int lib);
    void *lib_rank_user;

    /* Expansion state */
    char        **expansion;
    int           exp_count;
    int           exp_index;
    int           nesting_level;
    
    /* MPW preprocessor context */
    macro_preproc_ctx_t *preproc_ctx;

    /* Macro-level IF...THEN/ELSE/ENDIF state */
    int  macro_if_depth;                      /* Current IF nesting depth */
    int  macro_if_overflow;                   /* dropped IFs past depth 16 (keeps ELSE/ENDIF balanced) */
    bool macro_if_taken[16];                  /* true if any branch was taken */
    bool macro_if_active[16];                 /* true if currently executing */
    bool macro_if_in_else[16];                /* true if in ELSE branch */

    /* Macro-level WHILE...ENDWHILE state */
    #define MAX_MACRO_WHILE_DEPTH 8
    #define MAX_MACRO_WHILE_ITER 10000
    int  macro_while_depth;
    int  macro_while_start[MAX_MACRO_WHILE_DEPTH];  /* Line index where WHILE started */
    char macro_while_cond[MAX_MACRO_WHILE_DEPTH][256];  /* Condition expression */
    int  macro_while_iter[MAX_MACRO_WHILE_DEPTH];  /* Iteration counter for safety */

    /* GOTO iteration limit to prevent infinite loops */
    #define MAX_MACRO_GOTO_ITER 50000
    int  macro_goto_iter;  /* Counter for GOTO jumps in current expansion */
    int  macro_goto_limit; /* ACTR-configured ceiling */

    /* Expansion counter used to suffix @-local labels with a unique tag
     * per macro call.  Assembler resets this at the start of each pass so
     * both passes produce the same mangled names (otherwise forward-ref
     * resolution fails). */
    unsigned int exp_counter;
    bool orca_arguments; /* Explicit unit dialect; never inferred from pipe binding. */

} macro_table_t;

/*===========================================================================
 * Hash Function (Iteration 46, updated 57) - djb2 algorithm, case-insensitive
 *===========================================================================*/
static unsigned int macro_hash(const char *name) {
    unsigned int hash = 5381;
    unsigned char c;
    while ((c = (unsigned char)*name++)) {
        hash = ((hash << 5) + hash) + MACRO_TOLOWER(c);  /* Iteration 57 */
    }
    return hash % MACRO_HASH_SIZE;
}

/*===========================================================================
 * Macro Table Functions
 *===========================================================================*/

macro_table_t* macro_table_create(void) {
    macro_table_t *mt = (macro_table_t*)alloc_zero(sizeof(macro_table_t));
    if (!mt) return NULL;

    mt->capacity = 64;
    mt->macros = (macro_def_t**)alloc_zero(mt->capacity * sizeof(macro_def_t*));
    if (!mt->macros) {
        free(mt);
        return NULL;
    }

    mt->preproc_ctx = macro_preproc_create();
    mt->macro_goto_limit = MAX_MACRO_GOTO_ITER;
    return mt;
}

void macro_table_set_orca_arguments(macro_table_t *mt, bool enabled) {
    if (!mt) return;
    mt->orca_arguments = enabled;
    if (mt->preproc_ctx) mt->preproc_ctx->orca_character_values = enabled;
}

void macro_table_set_actr(macro_table_t *mt, int limit) {
    if (!mt) return;
    mt->macro_goto_limit = limit > 0 ? limit : MAX_MACRO_GOTO_ITER;
}

/* Expose the preprocessor context so outside callers (the assembler
 * driver, directive handlers) can write into it — e.g. to keep MPW's
 * &SysSeg / &SysMod predefined variables in sync with the current
 * segment or procedure name. Returned as void* to avoid forcing the
 * include graph wider than needed. */
void* macro_table_get_preproc(macro_table_t *mt) {
    return mt ? (void*)mt->preproc_ctx : NULL;
}

/* Reset the per-pass expansion counter so that macro-local @labels are
 * mangled with the same suffix in pass 1 and pass 2.  Call this at the
 * start of each assembler pass; otherwise forward refs to macro-local
 * labels won't resolve in pass 2 (pass 1 defined @foo@M3, pass 2 looks
 * for @foo@M5). */
void macro_table_reset_exp_counter(macro_table_t *mt) {
    if (mt) mt->exp_counter = 0;
}

static void free_macro(macro_def_t *m) {
    if (!m) return;

    for (int i = 0; i < m->param_count; i++) {
        free(m->params[i]);
        /* Free extended param info */
        free(m->param_info[i].name);
        free(m->param_info[i].default_value);
    }
    for (int i = 0; i < m->line_count; i++) {
        free(m->lines[i]);
    }
    free(m->lines);
    free(m);
}

void macro_table_free(macro_table_t *mt) {
    if (!mt) return;

    for (size_t i = 0; i < mt->count; i++) {
        free_macro(mt->macros[i]);
    }
    free(mt->macros);

    /* Free hash buckets (Iteration 46) */
    for (int i = 0; i < MACRO_HASH_SIZE; i++) {
        macro_hash_entry_t *entry = mt->hash_buckets[i];
        while (entry) {
            macro_hash_entry_t *next = entry->next;
            free(entry);
            entry = next;
        }
    }

    /* Free expansion buffer */
    if (mt->expansion) {
        for (int i = 0; i < mt->exp_count; i++) {
            free(mt->expansion[i]);
        }
        free(mt->expansion);
    }

    if (mt->preproc_ctx) {
        macro_preproc_destroy(mt->preproc_ctx);
    }
    free(mt);
}

macro_def_t* macro_find(macro_table_t *mt, const char *name) {
    if (!mt || !name) return NULL;

    /* O(1) hash lookup (Iteration 46).  Ledger ASM-202: a source macro first;
     * otherwise the library macro the ORCA search order would reach first.
     * A chain lists the newest definition first, so within one library the
     * last definition wins, as in ORCA's LoadMacros (File.asm). */
    unsigned int bucket = macro_hash(name);
    macro_hash_entry_t *entry = mt->hash_buckets[bucket];
    macro_def_t *best = NULL;
    int best_rank = 0;

    while (entry) {
        macro_def_t *m = mt->macros[entry->macro_index];
        if (strcasecmp_portable(m->name, name) == 0) {
            if (m->lib == 0) return m;
            int r = mt->lib_rank ? mt->lib_rank(mt->lib_rank_user, m->lib) : -1;
            if (r >= 0 && (!best || r < best_rank)) {
                best = m;
                best_rank = r;
            }
        }
        entry = entry->next;
    }
    return best;
}

/* Ledger ASM-202: the newest definition of NAME made by library LIB. */
macro_def_t* macro_find_in_lib(macro_table_t *mt, const char *name, int lib) {
    if (!mt || !name) return NULL;
    for (macro_hash_entry_t *e = mt->hash_buckets[macro_hash(name)]; e; e = e->next) {
        macro_def_t *m = mt->macros[e->macro_index];
        if (m->lib == lib && strcasecmp_portable(m->name, name) == 0) return m;
    }
    return NULL;
}

void macro_table_set_library(macro_table_t *mt, int lib) {
    if (mt) mt->cur_lib = lib;
}

void macro_table_set_lib_rank(macro_table_t *mt, int (*rank)(void *, int), void *user) {
    if (!mt) return;
    mt->lib_rank = rank;
    mt->lib_rank_user = user;
}

int macro_lib(const macro_def_t *m) {
    return m ? m->lib : 0;
}

/*===========================================================================
 * Macro Definition
 *===========================================================================*/

macro_def_t* macro_begin(macro_table_t *mt, const char *name, const char *params) {
    if (!mt || !name) return NULL;

    /* Check if already defined.  Ledger ASM-202: among source macros only.  A
     * library is read once, and a name it defines twice is defined twice:
     * the later definition is the one found (ORCA LoadMacros, File.asm). */
    if (mt->cur_lib == 0 && macro_find_in_lib(mt, name, 0)) {
        set_error("Macro '%s' already defined", name);
        return NULL;
    }

    /* Create new macro */
    macro_def_t *m = (macro_def_t*)alloc_zero(sizeof(macro_def_t));
    if (!m) return NULL;

    safe_strcpy(m->name, name, sizeof(m->name));
    m->required_params = 0;
    m->optional_params = 0;
    m->is_variadic = false;
    m->argument_policy = mt->orca_arguments ? 1 : -1;

    /* Parse parameters with optional defaults (Iteration 45)
     * Syntax: param              - required parameter
     *         param=default      - optional parameter with default
     *         &rest              - variadic (captures remaining args)
     */
    if (params && *params) {
        const char *p = params;
        bool seen_default = false;  /* Track if we've seen a default */

        while (*p && m->param_count < MAX_MACRO_PARAMS) {
            while (*p && MACRO_ISSPACE(*p)) p++;
            if (!*p) break;

            /* Skip optional & prefix on parameter name (MPW syntax) */
            if (*p == '&') p++;

            /* Read parameter name */
            char param[64];
            int len = 0;
            while (*p && *p != ',' && *p != '=' && !MACRO_ISSPACE(*p)) {
                if (len < (int)sizeof(param) - 1) {
                    param[len++] = *p;
                }
                p++;
            }
            param[len] = '\0';

            /* Check for default value */
            while (*p && MACRO_ISSPACE(*p)) p++;
            char default_val[128] = {0};
            bool has_default = false;

            if (*p == '=') {
                p++;  /* Skip '=' */
                while (*p && MACRO_ISSPACE(*p)) p++;

                /* Read default value (may be quoted) */
                int dlen = 0;
                if (*p == '"' || *p == '\'') {
                    char quote = *p++;
                    while (*p && *p != quote && dlen < (int)sizeof(default_val) - 1) {
                        default_val[dlen++] = *p++;
                    }
                    if (*p == quote) p++;
                } else {
                    while (*p && *p != ',' && !MACRO_ISSPACE(*p) &&
                           dlen < (int)sizeof(default_val) - 1) {
                        default_val[dlen++] = *p++;
                    }
                }
                default_val[dlen] = '\0';
                has_default = true;
                seen_default = true;
            }

            if (len > 0) {
                m->params[m->param_count] = strdup_safe(param);
                m->param_info[m->param_count].name = strdup_safe(param);
                m->param_info[m->param_count].name_len = (uint8_t)len;  /* Iteration 52 */
                m->param_info[m->param_count].default_value =
                    has_default ? strdup_safe(default_val) : NULL;
                m->param_info[m->param_count].has_default = has_default;
                m->param_info[m->param_count].is_variadic = false;

                if (has_default) {
                    m->optional_params++;
                } else {
                    /* Required param after optional is an error */
                    if (seen_default) {
                        set_error("Required parameter '%s' after optional parameters",
                                  param);
                    }
                    m->required_params++;
                }
                m->param_count++;
            }

            /* Skip comma */
            while (*p && (MACRO_ISSPACE(*p) || *p == ',')) p++;
        }
    }

    /* Initialize line storage */
    m->line_capacity = 32;
    m->lines = (char**)alloc_zero(m->line_capacity * sizeof(char*));
    if (!m->lines) {
        free_macro(m);
        return NULL;
    }

    /* Add to table */
    if (mt->count >= mt->capacity) {
        size_t new_cap = mt->capacity * 2;
        macro_def_t **new_arr = (macro_def_t**)realloc_safe(mt->macros,
                                    new_cap * sizeof(macro_def_t*));
        if (!new_arr) {
            free_macro(m);
            return NULL;
        }
        mt->macros = new_arr;
        mt->capacity = new_cap;
    }

    /* Add to hash table (Iteration 46) */
    unsigned int bucket = macro_hash(name);
    macro_hash_entry_t *hash_entry = (macro_hash_entry_t*)alloc_zero(sizeof(macro_hash_entry_t));
    if (hash_entry) {
        hash_entry->macro_index = mt->count;
        hash_entry->next = mt->hash_buckets[bucket];
        mt->hash_buckets[bucket] = hash_entry;
    }

    m->lib = mt->cur_lib;   /* ASM-202 */
    mt->macros[mt->count++] = m;
    return m;
}

/* Ledger ASM-238.  The index of the parameter spelled `name` (no `&`), or
 * -1: an ORCA keyword parameter `name=value` names its parameter. */
int macro_param_index(macro_def_t *m, const char *name, size_t len) {
    if (!m || !name) return -1;
    for (int i = 0; i < m->param_count; i++)
        if (m->params[i] && strlen(m->params[i]) == len &&
            strncasecmp(m->params[i], name, len) == 0)
            return i;
    return -1;
}

void macro_set_argument_policy(macro_def_t *m, int policy) {
    if (m && policy >= -1 && policy <= 1) m->argument_policy = policy;
}

/* Ledger ASM-205.  The argument policy a call uses.  With no explicit
 * policy (--dialect-orca, --macro-args, the in-source switch), a call in a
 * file whose dialect is ORCA/M (ASM-178) takes ORCA's: 2.1.0 FMcro EN7-EN15
 * read each actual parameter with STEVL -> STEV -> FSntx SWORD2, which drops
 * the enclosing quotes of a parameter that starts with ' or " and collapses
 * doubled ones (W4-W6), as the p. 344 expansion `dc c"Hello, world."` shows.
 * Left at the legacy policy, `DW 'text'` stored the quote characters and
 * Asm.mac PRINT's `DC C'&CHRS'` became `DC C''text''`, which generates no
 * bytes. */
int macro_get_argument_policy(macro_def_t *m) {
    if (!m) return -1;
    if (m->argument_policy == -1 && expr_get_orca_ops()) return 1;
    return m->argument_policy;
}

/* Ledger ASM-178: an expansion's `|` means what it meant in the file that defined the macro. */
void macro_set_pipe_binding(macro_def_t *m, int binding) {
    if (m) m->pipe_binding = binding;
}

int macro_get_pipe_binding(macro_def_t *m) {
    return m ? m->pipe_binding : 0;
}

int macro_add_line(macro_def_t *m, const char *line) {
    if (!m || !line) return -1;

    /* Expand if needed */
    if (m->line_count >= m->line_capacity) {
        size_t new_cap = m->line_capacity * 2;
        char **new_lines = (char**)realloc_safe(m->lines, new_cap * sizeof(char*));
        if (!new_lines) return -1;
        m->lines = new_lines;
        m->line_capacity = (int)new_cap;
    }

    m->lines[m->line_count++] = strdup_safe(line);

    /* Detect ORCA style if we see idioms that only make sense when the
     * macro caller passed a parenthesized list as a single argument:
     *   - `c:&var` / `l:&var` (ORCA count/length prefix operators)
     *   - `&var(expr)` identifier subscript (not a known function call)
     *   - `^label` (ORCA backward branch target in AGO/AIF)
     * These are mutually exclusive with MPW's `&NBR()`/`&var[i]` style,
     * so flagging this per-macro lets us keep MPW macros working while
     * giving ORCA macros the paren-respecting call-site splitter. */
    if (!m->orca_style && line) {
        const char *lp = line;
        while (*lp) {
            char c = *lp;
            if ((c == 'c' || c == 'C' || c == 'l' || c == 'L') &&
                lp[1] == ':' && lp[2] == '&' &&
                (lp == line || !MACRO_ISALNUM(lp[-1]))) {
                m->orca_style = true;
                break;
            }
            if (c == '^' && (asm_is_letter(lp[1]) ||
                              lp[1] == '_')) {
                /* ^label — only counts in AGO/AIF context, but as a
                 * cheap heuristic any ^identifier in the body is
                 * likely an ORCA backward branch. */
                m->orca_style = true;
                break;
            }
            lp++;
        }
    }

    return 0;
}

/*===========================================================================
 * Macro Expansion
 *===========================================================================*/

static ROSETTA_UNUSED char* substitute_params(const char *line, macro_def_t *m,
                               const char **args, int arg_count) {
    char result[1024];
    const char *p = line;
    char *r = result;
    char *end = result + sizeof(result) - 1;

    while (*p && r < end) {
        bool found = false;

        /* Check for parameter reference (Iteration 45, optimized Iteration 52) */
        for (int i = 0; i < m->param_count; i++) {
            /* Iteration 52: Use cached name_len instead of strlen() */
            size_t plen = m->param_info[i].name_len;
            if (strncasecmp(p, m->params[i], plen) == 0 &&
                !MACRO_ISALNUM(p[plen]) && p[plen] != '_') {

                /* Get value: argument if provided, else default */
                const char *value = NULL;

                if (m->param_info[i].is_variadic) {
                    /* Variadic: collect all remaining args (Iteration 47: optimized) */
                    static char variadic_buf[512];
                    char *vp = variadic_buf;
                    char *vend = variadic_buf + sizeof(variadic_buf) - 1;
                    for (int j = i; j < arg_count && vp < vend; j++) {
                        if (j > i && vp < vend) *vp++ = ',';
                        size_t alen = strlen(args[j]);
                        if (vp + alen > vend) alen = vend - vp;
                        memcpy(vp, args[j], alen);
                        vp += alen;
                    }
                    *vp = '\0';
                    value = variadic_buf;
                } else if (i < arg_count && args[i] && args[i][0]) {
                    value = args[i];
                } else if (m->param_info[i].has_default) {
                    value = m->param_info[i].default_value;
                } else {
                    value = "";  /* Missing required param - empty string */
                }

                if (value) {
                    size_t vlen = strlen(value);
                    if (r + vlen < end) {
                        memcpy(r, value, vlen);
                        r += vlen;
                    }
                }
                p += plen;
                found = true;
                break;
            }
        }

        if (!found) {
            *r++ = *p++;
        }
    }
    *r = '\0';

    return strdup_safe(result);
}

#define MAX_MACRO_NESTING 64

/* Merlin positional parameters are spelled ]1, ]2, ... (and ]0 is the
 * argument count).  Apple interface files use these inside `name MAC` / `<<<`
 * definitions.  Expand them before the MPW/ORCA named-variable preprocessor
 * sees the line, while leaving a literal ']' untouched when it is not followed
 * by digits. */
static char *substitute_merlin_positional(const char *line,
                                           const char **args, int arg_count) {
    char result[1024];
    size_t wi = 0;
    for (size_t i = 0; line && line[i] && wi + 1 < sizeof(result); ) {
        if (line[i] == ']' && isdigit((unsigned char)line[i + 1])) {
            size_t j = i + 1;
            unsigned index = 0;
            while (isdigit((unsigned char)line[j])) {
                index = index * 10u + (unsigned)(line[j] - '0');
                j++;
            }
            char count_buf[16];
            const char *value = "";
            if (index == 0) {
                snprintf(count_buf, sizeof(count_buf), "%d", arg_count);
                value = count_buf;
            } else if (index <= (unsigned)arg_count && args[index - 1]) {
                value = args[index - 1];
            }
            size_t n = strlen(value);
            if (n > sizeof(result) - 1 - wi) n = sizeof(result) - 1 - wi;
            memcpy(result + wi, value, n);
            wi += n;
            i = j;
            continue;
        }
        result[wi++] = line[i++];
    }
    result[wi] = '\0';
    return strdup_safe(result);
}

int macro_expand(macro_table_t *mt, macro_def_t *m,
                 const char **args, int arg_count) {
    if (!mt || !m) return -1;
    if (mt->nesting_level >= MAX_MACRO_NESTING) {
        set_error("Macro nesting too deep (limit %d)", MAX_MACRO_NESTING);
        return -1;
    }

    /* Free previous expansion */
    if (mt->expansion) {
        for (int i = 0; i < mt->exp_count; i++) {
            free(mt->expansion[i]);
        }
        free(mt->expansion);
    }

    /* Allocate expansion buffer */
    mt->expansion = (char**)alloc_zero(m->line_count * sizeof(char*));
    if (!mt->expansion) return -1;

    /* Store macro lines. Merlin positional parameters are lexical and can be
     * resolved immediately; named MPW/ORCA parameters remain on-demand. */
    for (int i = 0; i < m->line_count; i++) {
        mt->expansion[i] = substitute_merlin_positional(m->lines[i], args,
                                                         arg_count);
    }

    mt->exp_count = m->line_count;
    mt->exp_index = 0;
    mt->nesting_level++;
    mt->macro_if_depth = 0;  /* Reset macro-level IF nesting */
    mt->macro_if_overflow = 0;
    mt->macro_goto_iter = 0;  /* Reset GOTO iteration counter */

    /* MPW convention: @-prefixed labels defined inside a macro body are
     * LOCAL to each expansion.  Two calls to the same macro must get
     * independent @dontTake labels — otherwise the second bcc would branch
     * backwards to the first expansion's @dontTake and corrupt the code.
     *
     * Rewrite every @name defined in this macro body to @name@M<id> and
     * every matching reference inside the same body.  The suffix must be
     * deterministic across pass 1 and pass 2, so we use the table's
     * exp_counter which assembler.c resets at the start of each pass.
     */
    mt->exp_counter++;
    unsigned int macro_expansion_id = mt->exp_counter;
    {
        /* First pass: collect @-labels defined in this body */
        /* Collect @-labels into a dynamically grown array.  A fixed 32-entry
         * cap previously left @-labels beyond the 32nd unmangled, so two
         * invocations of a macro with >32 @-labels emitted duplicate
         * unmangled labels and branches resolved to the first expansion. */
        size_t local_cap = 64;
        char (*local_names)[64] = malloc(local_cap * sizeof(*local_names));
        size_t local_count = 0;
        if (local_names) for (int i = 0; i < mt->exp_count; i++) {
            const char *p = mt->expansion[i];
            if (!p) continue;
            /* Label must be at column 0 (no leading whitespace) — that's how
             * MPW distinguishes a label definition from an operand */
            if (*p != '@') continue;
            p++;
            const char *name_start = p;
            while (*p && (isalnum((unsigned char)*p) || *p == '_' || *p == '@')) {
                p++;
            }
            size_t name_len = p - name_start;
            if (name_len == 0 || name_len >= 63) continue;
            /* Must be followed by whitespace, EOL, or colon — confirms it's
             * a definition, not the start of an instruction's operand */
            if (*p && !isspace((unsigned char)*p) && *p != ':') continue;
            if (local_count >= local_cap) {
                size_t nc = local_cap * 2;
                char (*nn)[64] = realloc(local_names, nc * sizeof(*local_names));
                if (!nn) break;
                local_names = nn;
                local_cap = nc;
            }
            memcpy(local_names[local_count], name_start, name_len);
            local_names[local_count][name_len] = '\0';
            local_count++;
        }

        /* Second pass: rewrite each local @name to @name@Mxxx in every line */
        if (local_count > 0) {
            for (int i = 0; i < mt->exp_count; i++) {
                const char *src = mt->expansion[i];
                if (!src) continue;
                char rewritten[1024];
                size_t wi = 0;
                const char *sp = src;
                while (*sp && wi < sizeof(rewritten) - 96) {
                    if (*sp == '@') {
                        /* Extract this @-name and check if it's local */
                        const char *name_start = sp + 1;
                        const char *np = name_start;
                        while (*np && (isalnum((unsigned char)*np) || *np == '_' || *np == '@')) {
                            np++;
                        }
                        size_t nlen = np - name_start;
                        int match = -1;
                        for (size_t li = 0; li < local_count; li++) {
                            if (strlen(local_names[li]) == nlen &&
                                strncmp(local_names[li], name_start, nlen) == 0) {
                                match = (int)li;
                                break;
                            }
                        }
                        if (match >= 0) {
                            int n = snprintf(rewritten + wi, sizeof(rewritten) - wi,
                                            "@%s@M%u", local_names[match],
                                            macro_expansion_id);
                            if (n < 0 || (size_t)n >= sizeof(rewritten) - wi) break;
                            wi += (size_t)n;
                            sp = np;
                            continue;
                        }
                    }
                    rewritten[wi++] = *sp++;
                }
                rewritten[wi] = '\0';
                if (strcmp(rewritten, src) != 0) {
                    free(mt->expansion[i]);
                    mt->expansion[i] = strdup_safe(rewritten);
                }
            }
        }
        free(local_names);
    }

    /* Reset preprocessor and initialize parameters as variables */
    if (mt->preproc_ctx) {
        macro_preproc_reset(mt->preproc_ctx);
        /* GSOS61-47.  &SYSNDX / &SYSCNT name this invocation.  The id is
         * assigned above and reset with the pass, so both passes emit the
         * same digits.  Set it after reset: reset keeps the previous
         * value, and a nested call must not keep its parent's. */
        mt->preproc_ctx->syscnt = macro_expansion_id;
        int call_policy = macro_get_argument_policy(m);   /* ASM-205 */
        mt->preproc_ctx->orca_character_values = call_policy == 1;

        /* Initialize each parameter as a LOCAL-scoped variable so it does
         * not promote to a global and leak into subsequent macro calls. */
        for (int i = 0; i < m->param_count; i++) {
            const char *value = "";
            if (i < arg_count && args[i]) {
                value = args[i];
            } else if (m->param_info[i].has_default) {
                value = m->param_info[i].default_value;
            }
            /* ORCA normal parameters are evaluated character values. MPW
             * retains source tokens; SYSOPR retains the entire raw operand in
             * both modes. This contract belongs to --dialect-orca, not |. */
            char *decoded = NULL;
            size_t value_len = strlen(value);
            if (call_policy == 1 && strcasecmp(m->params[i], "SYSOPR") != 0 &&
                value_len >= 2 && (value[0] == '\'' || value[0] == '"') &&
                value[value_len - 1] == value[0]) {
                decoded = strdup_safe(value);
                if (!decoded) return -1;
                size_t at = 1, used = 0;
                bool single = true;
                while (at + 1 < value_len) {
                    if (value[at] == value[0]) {
                        if (at + 2 < value_len && value[at + 1] == value[0]) at++;
                        else { single = false; break; }
                    }
                    decoded[used++] = value[at++];
                }
                decoded[used] = '\0';
                if (single) value = decoded;
            }
            /* Ledger ASM-38.  A macro parameter is a CHARACTER value in ORCA;
             * this guessed arithmetic whenever strtol consumed the whole text,
             * which silently destroyed any digit string that is not its own
             * canonical form.  `hex 0000000000000000000000000000` -- one row of
             * a GS/OS icon mask -- became the NUMBER 0, rendered back as the
             * one character "0", so the macro measured a 28-character row as
             * length 1, declared it odd, and emitted a single byte.  Restrict
             * the arithmetic guess to a canonical decimal integer: optional
             * `-`, no leading zeros unless the value IS "0", and no overflow.
             * Everything else keeps its text, which an arithmetic context can
             * still convert (parse_atom reads a character variable's string). */
            const char *nv = value;
            bool canon = (*nv != '\0');
            if (canon && *nv == '-') nv++;
            if (canon && !(*nv >= '0' && *nv <= '9')) canon = false;
            if (canon && nv[0] == '0' && nv[1] != '\0') canon = false;
            for (const char *q = nv; canon && *q; q++) {
                if (!(*q >= '0' && *q <= '9')) canon = false;
            }
            errno = 0;
            char *endp;
            long num = strtol(value, &endp, 10);
            if (canon && *endp == '\0' && errno != ERANGE) {
                macro_preproc_seta_local(mt->preproc_ctx, m->params[i], num);
            } else {
                /* For string values, store as character variable */
                macro_preproc_setc_local(mt->preproc_ctx, m->params[i], value);
            }
            free(decoded);
        }

        macro_preproc_scan_labels(mt->preproc_ctx, (const char**)mt->expansion,
                                   (size_t)mt->exp_count);
    }

    return 0;
}

/*===========================================================================
 * SIG-026: macro-expansion RE-ENTRANCY (ROSETTA_MACRO_REENTRANT; default ON since
 * ASM-85, which also saves the caller's .label table, line index and MEXIT; =0 disables)
 *
 * macro_expand() operates on ONE shared context (a single expansion[] buffer +
 * exp_index + macro_if/while state) and FREES the previous expansion on entry.
 * The assembler drives nested macro calls by recursively calling process_line()
 * on each expanded line, so a body line that invokes a NESTED macro re-enters
 * macro_expand() and CLOBBERS the parent's cursor/buffer -> the parent's lines
 * AFTER the first nested call are lost (e.g. gsos.macros pulllong emits its 1st
 * `pullword &addr1` then drops `pullword &addr1+2` -> the `pla; sta <ptr+2` that
 * loads a long pointer's BANK byte is missing -> stale-bank [dp] indirects).
 *
 * The fix (gated) SAVES the parent expansion context (into a heap save) and
 * DETACHES the expansion buffer before a nested expand, then RESTORES it after
 * the nested drain -- the recursive process_line() call chain makes this
 * naturally re-entrant. ORCA (the golden assembler) has correct macro
 * re-entrancy.
 *===========================================================================*/
/* (macro_reentrant_on() and its ROSETTA_MACRO_REENTRANT switch were removed by
 * ledger ASM-184: the re-entrant path is the only one.) */

typedef struct {
    char **expansion; int exp_count; int exp_index;
    int macro_if_depth; int macro_if_overflow;
    bool macro_if_taken[16]; bool macro_if_active[16]; bool macro_if_in_else[16];
    int macro_while_depth;
    int macro_while_start[MAX_MACRO_WHILE_DEPTH];
    char macro_while_cond[MAX_MACRO_WHILE_DEPTH][256];
    int macro_while_iter[MAX_MACRO_WHILE_DEPTH];
    int macro_goto_iter;
    bool preproc_orca_characters;
    char *preproc_error;
    uint32_t preproc_syscnt;
    /* Ledger ASM-85: the caller's `.label` table, line index and MEXIT flag.
     * A nested macro_expand() resets them, so a caller that jumps after a
     * nested call (`IF &to2='' GOTO .c`) found no label. */
    macro_label_t *preproc_labels;
    size_t preproc_line_index;
    bool preproc_mexit;
} macro_ctx_save_t;

/* Save + DETACH the current expansion context so a nested macro_expand() runs on
 * a fresh context without freeing/clobbering the caller's. nesting_level is left
 * alone (macro_expand ++ / macro_get_expansion_line -- keep it balanced). Returns
 * a heap save for macro_table_restore_context(). SIG-026; only the gated caller
 * invokes this. */
void* macro_table_save_context(macro_table_t *mt) {
    if (!mt) return NULL;
    macro_ctx_save_t *s = (macro_ctx_save_t*)malloc(sizeof(*s));
    if (!s) return NULL;
    s->expansion = mt->expansion; s->exp_count = mt->exp_count; s->exp_index = mt->exp_index;
    s->macro_if_depth = mt->macro_if_depth; s->macro_if_overflow = mt->macro_if_overflow;
    memcpy(s->macro_if_taken,   mt->macro_if_taken,   sizeof(s->macro_if_taken));
    memcpy(s->macro_if_active,  mt->macro_if_active,  sizeof(s->macro_if_active));
    memcpy(s->macro_if_in_else, mt->macro_if_in_else, sizeof(s->macro_if_in_else));
    s->macro_while_depth = mt->macro_while_depth;
    memcpy(s->macro_while_start, mt->macro_while_start, sizeof(s->macro_while_start));
    memcpy(s->macro_while_cond,  mt->macro_while_cond,  sizeof(s->macro_while_cond));
    memcpy(s->macro_while_iter,  mt->macro_while_iter,  sizeof(s->macro_while_iter));
    s->macro_goto_iter = mt->macro_goto_iter;
    s->preproc_orca_characters = mt->preproc_ctx->orca_character_values;
    s->preproc_error = mt->preproc_ctx->error;
    s->preproc_syscnt = mt->preproc_ctx->syscnt;
    s->preproc_labels = mt->preproc_ctx->labels;
    s->preproc_line_index = mt->preproc_ctx->current_line_index;
    s->preproc_mexit = mt->preproc_ctx->mexit;
    mt->preproc_ctx->labels = NULL;   /* DETACH: the nested reset frees only its own */
    mt->preproc_ctx->error = NULL;
    /* DETACH: macro_expand() only frees mt->expansion when non-NULL. */
    mt->expansion = NULL; mt->exp_count = 0; mt->exp_index = 0;
    return s;
}

/* Free the nested expansion buffer and restore the saved (caller's) context. */
void macro_table_restore_context(macro_table_t *mt, void *savep) {
    if (!mt || !savep) return;
    macro_ctx_save_t *s = (macro_ctx_save_t*)savep;
    if (mt->expansion) {
        for (int i = 0; i < mt->exp_count; i++) free(mt->expansion[i]);
        free(mt->expansion);
    }
    mt->expansion = s->expansion; mt->exp_count = s->exp_count; mt->exp_index = s->exp_index;
    mt->macro_if_depth = s->macro_if_depth; mt->macro_if_overflow = s->macro_if_overflow;
    memcpy(mt->macro_if_taken,   s->macro_if_taken,   sizeof(mt->macro_if_taken));
    memcpy(mt->macro_if_active,  s->macro_if_active,  sizeof(mt->macro_if_active));
    memcpy(mt->macro_if_in_else, s->macro_if_in_else, sizeof(mt->macro_if_in_else));
    mt->macro_while_depth = s->macro_while_depth;
    memcpy(mt->macro_while_start, s->macro_while_start, sizeof(mt->macro_while_start));
    memcpy(mt->macro_while_cond,  s->macro_while_cond,  sizeof(mt->macro_while_cond));
    memcpy(mt->macro_while_iter,  s->macro_while_iter,  sizeof(mt->macro_while_iter));
    mt->macro_goto_iter = s->macro_goto_iter;
    mt->preproc_ctx->orca_character_values = s->preproc_orca_characters;
    mt->preproc_ctx->syscnt = s->preproc_syscnt;
    macro_preproc_free_labels(mt->preproc_ctx->labels);
    mt->preproc_ctx->labels = s->preproc_labels;
    mt->preproc_ctx->current_line_index = s->preproc_line_index;
    mt->preproc_ctx->mexit = s->preproc_mexit;
    free(mt->preproc_ctx->error);
    mt->preproc_ctx->error = s->preproc_error;
    free(s);
}

/*===========================================================================
 * Helper: Check if line is a preprocessor directive (AIF/AGO/ANOP)
 *===========================================================================*/
static bool is_preproc_directive(const char *line, char *dir_name, size_t dir_size,
                                  char *operand, size_t op_size) {
    if (!line) return false;
    
    /* Ledger ASM-39.  A COMMENT is not a directive.  The label-field skip below
     * advances past the first run of non-blank characters, which for a comment
     * line consumes the `;` itself and leaves p on the comment's first WORD --
     * so ORCA's own annotation
     *     ; while there's something in the supplied argument string...
     *     while &len(&hexStr)>0 do
     * was read as a second WHILE, opening a loop that never closes.  That is the
     * comment sitting one line above the `while` in the `hex` macro every GS/OS
     * module uses for pixel maps, so scrap.asm's speaker icon emitted NOTHING at
     * all and `dc.w spkrMask-spkrImage` became 0 -- with rc 0.  Any comment whose
     * first word is a directive name (`; if ...`, `; else ...`, `; goto ...`)
     * had the same effect.
     *
     * `;` anywhere in the leading position and `*` in column 1 are this
     * dialect's comment markers, matching parse_line's own test. */
    {
        const char *c = line;
        while (*c == ' ' || *c == '	') c++;
        if (*c == ';' || line[0] == '*') return false;
    }


    const char *p = line;
    
    /* Skip label field (first column content before whitespace) */
    while (*p && !isspace((unsigned char)*p)) p++;
    while (*p && isspace((unsigned char)*p)) p++;
    
    /* Check for AIF/AGO/ANOP directives */
    if (strncasecmp(p, "AIF", 3) == 0 && (isspace((unsigned char)p[3]) || p[3] == 0)) {
        safe_strcpy(dir_name, "AIF", dir_size);
        p += 3;
        while (*p && isspace((unsigned char)*p)) p++;
        safe_strcpy(operand, p, op_size);
        return true;
    }
    if (strncasecmp(p, "AGO", 3) == 0 && (isspace((unsigned char)p[3]) || p[3] == 0)) {
        safe_strcpy(dir_name, "AGO", dir_size);
        p += 3;
        while (*p && isspace((unsigned char)*p)) p++;
        safe_strcpy(operand, p, op_size);
        return true;
    }
    if (strncasecmp(p, "ANOP", 4) == 0 && (isspace((unsigned char)p[4]) || p[4] == 0)) {
        safe_strcpy(dir_name, "ANOP", dir_size);
        operand[0] = 0;
        return true;
    }
    /* Macro-level IF...THEN block conditionals or IF...GOTO inline conditionals */
    if (strncasecmp(p, "IF", 2) == 0 && isspace((unsigned char)p[2])) {
        const char *op = p + 2;
        while (*op && isspace((unsigned char)*op)) op++;
        /* Trim off any trailing ";..." line comment so the THEN/GOTO
         * recognizer sees the condition tail and not the comment tail.
         * MPW source frequently reads "IF cond THEN ; explanation". */
        size_t oplen = strlen(op);
        for (size_t i = 0; i < oplen; i++) {
            if (op[i] == ';') { oplen = i; break; }
        }
        while (oplen > 0 && isspace((unsigned char)op[oplen - 1])) oplen--;

        /* First check for IF...GOTO .label (inline conditional, like AIF) */
        const char *goto_pos = NULL;
        for (size_t i = 0; i + 4 <= oplen; i++) {
            if (strncasecmp(op + i, "GOTO", 4) == 0 &&
                (i == 0 || isspace((unsigned char)op[i-1])) &&
                (op[i+4] == '\0' || isspace((unsigned char)op[i+4]) || op[i+4] == '.')) {
                goto_pos = op + i;
                break;
            }
        }
        if (goto_pos) {
            /* IF condition GOTO .label - treat as AIF */
            safe_strcpy(dir_name, "AIF", dir_size);
            /* Build AIF-format operand: condition,.label */
            size_t cond_len = goto_pos - op;
            while (cond_len > 0 && isspace((unsigned char)op[cond_len-1])) cond_len--;
            const char *label_start = goto_pos + 4;
            while (*label_start && isspace((unsigned char)*label_start)) label_start++;
            /* Format: condition,.label */
            char cond_buf[256];
            if (cond_len < sizeof(cond_buf)) {
                memcpy(cond_buf, op, cond_len);
                cond_buf[cond_len] = '\0';
                snprintf(operand, op_size, "%s,%s", cond_buf, label_start);
            }
            return true;
        }

        /* Check for THEN at end (IF...THEN block conditional) */
        if (oplen >= 4) {
            const char *end = op + oplen - 1;
            while (end > op && isspace((unsigned char)*end)) end--;
            if (end - op >= 3 && strncasecmp(end - 3, "THEN", 4) == 0) {
                safe_strcpy(dir_name, "IF_THEN", dir_size);
                /* Copy condition without THEN */
                size_t cond_len = (end - 3) - op;
                while (cond_len > 0 && isspace((unsigned char)op[cond_len-1])) cond_len--;
                if (cond_len < op_size) {
                    memcpy(operand, op, cond_len);
                    operand[cond_len] = 0;
                } else {
                    operand[0] = 0;
                }
                return true;
            }
        }
    }
    if (strncasecmp(p, "ELSEIF", 6) == 0 && isspace((unsigned char)p[6])) {
        /* ELSEIF with condition */
        safe_strcpy(dir_name, "ELSEIF", dir_size);
        p += 6;
        while (*p && isspace((unsigned char)*p)) p++;
        /* Copy condition (strip THEN at end if present, ignoring trailing
         * ";..." line comment the same way the IF path does). */
        size_t oplen = strlen(p);
        for (size_t i = 0; i < oplen; i++) {
            if (p[i] == ';') { oplen = i; break; }
        }
        while (oplen > 0 && isspace((unsigned char)p[oplen - 1])) oplen--;
        if (oplen >= 4) {
            const char *end = p + oplen - 1;
            while (end > p && isspace((unsigned char)*end)) end--;
            if (end - p >= 3 && strncasecmp(end - 3, "THEN", 4) == 0) {
                size_t cond_len = (end - 3) - p;
                while (cond_len > 0 && isspace((unsigned char)p[cond_len-1])) cond_len--;
                if (cond_len < op_size) {
                    memcpy(operand, p, cond_len);
                    operand[cond_len] = 0;
                } else {
                    safe_strcpy(operand, p, op_size);
                }
            } else {
                safe_strcpy(operand, p, op_size);
            }
        } else {
            safe_strcpy(operand, p, op_size);
        }
        return true;
    }
    if (strncasecmp(p, "ELSE", 4) == 0 && (isspace((unsigned char)p[4]) || p[4] == 0)) {
        safe_strcpy(dir_name, "ELSE", dir_size);
        operand[0] = 0;
        return true;
    }
    if (strncasecmp(p, "ENDIF", 5) == 0 && (isspace((unsigned char)p[5]) || p[5] == 0)) {
        safe_strcpy(dir_name, "ENDIF", dir_size);
        operand[0] = 0;
        return true;
    }
    if (strncasecmp(p, "GOTO", 4) == 0 && (isspace((unsigned char)p[4]) || p[4] == 0)) {
        safe_strcpy(dir_name, "GOTO", dir_size);
        p += 4;
        while (*p && isspace((unsigned char)*p)) p++;
        safe_strcpy(operand, p, op_size);
        return true;
    }
    /* WHILE...DO...ENDWHILE loop */
    if (strncasecmp(p, "WHILE", 5) == 0 && isspace((unsigned char)p[5])) {
        safe_strcpy(dir_name, "WHILE", dir_size);
        p += 5;
        while (*p && isspace((unsigned char)*p)) p++;
        /* Copy condition, stripping trailing DO if present */
        safe_strcpy(operand, p, op_size);
        size_t oplen = strlen(operand);
        /* Strip trailing whitespace */
        while (oplen > 0 && isspace((unsigned char)operand[oplen-1])) oplen--;
        operand[oplen] = 0;
        /* Check for DO at end */
        if (oplen >= 2 && strncasecmp(operand + oplen - 2, "DO", 2) == 0 &&
            (oplen == 2 || isspace((unsigned char)operand[oplen-3]))) {
            oplen -= 2;
            while (oplen > 0 && isspace((unsigned char)operand[oplen-1])) oplen--;
            operand[oplen] = 0;
        }
        return true;
    }
    /* Ledger ASM-118: MPW spells it ENDW (GSToolbox/ACE/ace.asm's unrolled
     * compressor); the loop body ran once when only ENDWHILE closed it. */
    if ((strncasecmp(p, "ENDWHILE", 8) == 0 && (isspace((unsigned char)p[8]) || p[8] == 0)) ||
        (strncasecmp(p, "ENDW", 4) == 0 && (isspace((unsigned char)p[4]) || p[4] == 0))) {
        safe_strcpy(dir_name, "ENDWHILE", dir_size);
        operand[0] = 0;
        return true;
    }

    if (strncasecmp(p, "MEXIT", 5) == 0 && (isspace((unsigned char)p[5]) || p[5] == 0)) {
        safe_strcpy(dir_name, "MEXIT", dir_size);
        operand[0] = 0;
        return true;
    }
    return false;
}

/* Ledger ASM-212.  A character of a variable name after `&` (a GBL/LCL
 * declaration or a SETA/SETB/SETC target).  ORCA/M variables "are coded like a
 * label" (Assembler Reference p. 26), and a label may hold `~` (pp. 24-25):
 * ORCA's ~SETM declares GBLB &~LA and sets `&~LA SETB S:LONGA`. */
static bool mac_var_char(int c)
{
    return isalnum((unsigned char)c) || c == '_' || (c == '~' && expr_get_orca_ops());
}

/* Check if a line is a dot-prefixed label definition (.label) */
static bool is_dot_label(const char *line) {
    if (!line) return false;
    while (*line && isspace((unsigned char)*line)) line++;
    if (*line == '.') {
        line++;
        if (isalnum((unsigned char)*line) || *line == '_') {
            while (*line && (isalnum((unsigned char)*line) || *line == '_')) line++;
            return (*line == 0 || isspace((unsigned char)*line));
        }
    }
    return false;
}

/* Ledger ASM-38.  The macro expander applied its IF/ELSE state only just before
 * a line was EMITTED, so the assignment directives handled far above that gate
 * -- LCLA/LCLB/LCLC/GBL*, SETA/SETC/SETB, AMID, ASEARCH -- ran even inside a
 * branch the condition had ruled out.  GS/OS's `hex` macro pads an odd-length
 * row with
 *     if (&len(&hexStr) AND 1) <> 0 then
 *     aerror 'Odd number of bytes in HEX directive'
 *     &hexStr setc &concat(&hexstr,'0')
 *     endif
 * and that SETC executed on EVERY row, so every even -- i.e. every correct --
 * row silently grew a fifteenth nibble.  Control flow itself (IF/ELSE/ENDIF,
 * WHILE, AGO/AIF, MEND) must keep running while skipping, so only the
 * assignment handlers are gated. */
static bool macro_in_skipped_if(const macro_table_t *mt) {
    for (int i = 0; i < mt->macro_if_depth; i++) {
        if (!mt->macro_if_active[i]) return true;
    }
    return false;
}


/* Expansion errors survive until the caller reports them, before restoring
 * a parent context. Never substitute the unexpanded source after a refusal. */
const char* macro_table_get_error(macro_table_t *mt) {
    return mt && mt->preproc_ctx ? macro_preproc_get_error(mt->preproc_ctx) : NULL;
}

static const char* refuse_expansion(macro_table_t *mt, const char *message) {
    if (message) {
        free(mt->preproc_ctx->error);
        mt->preproc_ctx->error = strdup_safe(message);
    }
    mt->exp_index = mt->exp_count;
    mt->nesting_level--;
    return NULL;
}

/* Ledger ASM-237.  The macro language's variable lines -- LCLx/GBLx
 * declarations and &name SETA/SETB/SETC/AMID/ASEARCH -- for a macro expansion
 * and, under ORCA/APW, for open code: Asm65816 2.1.0 gives open code the same
 * symbolic parameters (Asm.asm DOP table: GBLx/LCLx $2A and SETx $24 are not
 * macro-only, unlike MEXIT/MEND).  True when the line was one of them. */
static bool mac_exec_var_line(macro_table_t *mt, const char *line) {
    /* Check for directive-position LCLA/LCLB/LCLC/GBLA/GBLB/GBLC:
     * ORCA syntax is `<directive> &name` where &name is the identifier
     * to declare.  The variable name must NOT be substituted here —
     * we want the literal "char1", not its resolved value. */
    if (mt->preproc_ctx && !macro_in_skipped_if(mt)) {
        const char *lp = line;
        while (*lp && isspace((unsigned char)*lp)) lp++;
        /* LCLA/GBLC/etc only — the label-field form is handled below */
        const char *decl = NULL;
        bool is_local = false;
        char decl_type = 0;
        if (strncasecmp(lp, "lcla", 4) == 0 && (isspace((unsigned char)lp[4]) || lp[4] == 0)) {
            decl = lp + 4; is_local = true; decl_type = 'a';
        } else if (strncasecmp(lp, "lclb", 4) == 0 && (isspace((unsigned char)lp[4]) || lp[4] == 0)) {
            decl = lp + 4; is_local = true; decl_type = 'b';
        } else if (strncasecmp(lp, "lclc", 4) == 0 && (isspace((unsigned char)lp[4]) || lp[4] == 0)) {
            decl = lp + 4; is_local = true; decl_type = 'c';
        } else if (strncasecmp(lp, "gbla", 4) == 0 && (isspace((unsigned char)lp[4]) || lp[4] == 0)) {
            decl = lp + 4; is_local = false; decl_type = 'a';
        } else if (strncasecmp(lp, "gblb", 4) == 0 && (isspace((unsigned char)lp[4]) || lp[4] == 0)) {
            decl = lp + 4; is_local = false; decl_type = 'b';
        } else if (strncasecmp(lp, "gblc", 4) == 0 && (isspace((unsigned char)lp[4]) || lp[4] == 0)) {
            decl = lp + 4; is_local = false; decl_type = 'c';
        }
        if (decl) {
            while (*decl && isspace((unsigned char)*decl)) decl++;
            if (*decl == '&') decl++;
            char var_name[64];
            size_t vi = 0;
            while (*decl && mac_var_char(*decl) && vi < 63) {
                var_name[vi++] = *decl++;
            }
            var_name[vi] = '\0';
            if (vi > 0) {
                /* Ledger ASM-28.  A GBL* declaration DECLARES a global;
                 * if one of that name already exists it keeps its value.
                 * This called `seta(name, 0)` unconditionally, so every
                 * expansion of a macro whose body opens with `GBLA &CTR`
                 * RE-ZEROED the counter: three calls to a macro that
                 * increments it emitted 1, 1, 1 instead of 1, 2, 3.
                 * ORCA's own `FillTo`/`EQUSECT` macros work around it
                 * with `IF &FINDSYM(&SYSGLOBAL,'EQUSECTPC') = 0 THEN`,
                 * which is the shape of a defect someone has already
                 * met.  LCL* still re-initialises, which is what local
                 * means. */
                bool exists = false;
                if (!is_local) {
                    int64_t nv = 0; const char *sv = NULL; int bv = 0;
                    exists = macro_preproc_get_num(mt->preproc_ctx, var_name, &nv) ||
                             macro_preproc_get_str(mt->preproc_ctx, var_name, &sv) ||
                             macro_preproc_get_bool(mt->preproc_ctx, var_name, &bv);
                }
                if (decl_type == 'a') {
                    if (is_local) macro_preproc_lcla(mt->preproc_ctx, var_name);
                    else if (!exists) macro_preproc_seta(mt->preproc_ctx, var_name, 0);
                } else if (decl_type == 'b') {
                    if (is_local) macro_preproc_lclb(mt->preproc_ctx, var_name);
                    else if (!exists) macro_preproc_setb(mt->preproc_ctx, var_name, 0);
                } else {
                    if (is_local) macro_preproc_lclc(mt->preproc_ctx, var_name);
                    else if (!exists) macro_preproc_setc(mt->preproc_ctx, var_name, "");
                }
            }
            return true;
        }
    }

    /* Check for SETA/SETC/SETB in label field (e.g., "&count SETA &count-1") */
    if (mt->preproc_ctx && !macro_in_skipped_if(mt)) {
        const char *p = line;
        while (*p && isspace((unsigned char)*p)) p++;

        if (*p == '&') {
            /* Variable reference in label - could be SETA/SETC/SETB */
            const char *var_start = p + 1;
            p++;
            while (*p && mac_var_char(*p)) p++;
            size_t var_len = p - var_start;

            while (*p && isspace((unsigned char)*p)) p++;

            /* MPW allows optional colon after variable name in assignment */
            if (*p == ':') p++;
            while (*p && isspace((unsigned char)*p)) p++;


            /* Check for SET directive */
            if (strncasecmp(p, "SETA", 4) == 0 && (isspace((unsigned char)p[4]) || p[4] == 0)) {
                char var_name[64];
                if (var_len < sizeof(var_name)) {
                    memcpy(var_name, var_start, var_len);
                    var_name[var_len] = '\0';
                    p += 4;
                    while (*p && isspace((unsigned char)*p)) p++;
                    /* Ledger ASM-28.  SETA evaluated its operand RAW, while
                     * SETC substitutes first -- so a `&`-function on the
                     * right of a SETA reached an evaluator that knows
                     * arithmetic and nothing else, and produced 0.  That is
                     * the last link in GS/OS `FillTo`:
                     *     &PCadrs SETA *-Rel~Org+Bnk~Org      (worked: 3)
                     *     &Here   SETC &I2S(&PCAdrs)          (worked: "3")
                     *     &expr   SETC &CONCAT('(',&Addr,')','-',&Here)
                     *     &PCadrs SETA &EVAL(&expr)           <-- 0
                     * so `DCB.B &PCadrs,&val` emitted nothing and Port7 came
                     * out 280 bytes against Apple's 297.  Every other link in
                     * that chain had already been fixed; this one made the
                     * whole thing read as though none of them had. */
                    char *seta_resolved =
                        macro_preproc_substitute_vars(mt->preproc_ctx, p);
                    int64_t value = 0;
                    macro_preproc_eval_expr(mt->preproc_ctx,
                                            seta_resolved ? seta_resolved : p,
                                            &value);
                    free(seta_resolved);
                    macro_preproc_seta(mt->preproc_ctx, var_name, value);
                }
                return true;
            }
            if (strncasecmp(p, "SETC", 4) == 0 && (isspace((unsigned char)p[4]) || p[4] == 0)) {
                char var_name[64];
                if (var_len < sizeof(var_name)) {
                    memcpy(var_name, var_start, var_len);
                    var_name[var_len] = '\0';
                    p += 4;
                    while (*p && isspace((unsigned char)*p)) p++;
                    /* Ledger ASM-250: the body is macro_preproc_setc_operand, shared with
                     * open-code SETC (dir_symbol.c). */
                    macro_preproc_setc_operand(mt->preproc_ctx, var_name, p);
                }
                return true;
            }
            if (strncasecmp(p, "SETB", 4) == 0 && (isspace((unsigned char)p[4]) || p[4] == 0)) {
                char var_name[64];
                if (var_len < sizeof(var_name)) {
                    memcpy(var_name, var_start, var_len);
                    var_name[var_len] = '\0';
                    p += 4;
                    while (*p && isspace((unsigned char)*p)) p++;
                    /* Ledger ASM-208.  SETB evaluates the substituted line
                     * exactly as SETA does (2.1.0 FSntx.asm SETA1/SETB1: both
                     * OPRF then FEVAL).  Unsubstituted, `"&A"="M"` compared
                     * the text &A, so ORCA's LONG/SHORT macros
                     * (`&M SETB "&A"="M"`, `REP #&M*32+&I*16`) assembled
                     * REP #0 / SEP #0. */
                    char *setb_resolved =
                        macro_preproc_substitute_vars(mt->preproc_ctx, p);
                    int64_t value = 0;
                    macro_preproc_eval_expr(mt->preproc_ctx,
                                            setb_resolved ? setb_resolved : p,
                                            &value);
                    free(setb_resolved);
                    macro_preproc_setb(mt->preproc_ctx, var_name, (int)value);
                }
                return true;
            }
            /* AMID: Extract substring - &var AMID source,start,length */
            if (strncasecmp(p, "AMID", 4) == 0 && (isspace((unsigned char)p[4]) || p[4] == 0)) {
                char var_name[64];
                if (var_len < sizeof(var_name)) {
                    memcpy(var_name, var_start, var_len);
                    var_name[var_len] = '\0';
                    p += 4;
                    while (*p && isspace((unsigned char)*p)) p++;

                    /* Parse three arguments: source, start, length.
                     * Quote-aware: a comma inside a '...' or "..." literal
                     * does not separate arguments (AMID 'a,b',1,3 has
                     * source 'a,b').  GSOS61-35: M16.Util2 writes the
                     * source in double quotes, AMID "&SYSOPR",1,1. */
                    char args[3][256];
                    int arg_num = 0;
                    while (*p && arg_num < 3) {
                        size_t ai = 0;
                        char qc = 0;
                        while (*p && ai < 255) {
                            if (qc) {
                                if (*p == qc) qc = 0;
                            } else if (*p == '\'' || *p == '"') {
                                qc = *p;
                            } else if (*p == ',') {
                                break;
                            }
                            args[arg_num][ai++] = *p++;
                        }
                        args[arg_num][ai] = '\0';
                        arg_num++;
                        if (*p == ',') p++;
                    }

                    if (arg_num >= 3) {
                        /* Resolve source variable to get string value */
                        char *src_resolved = macro_preproc_substitute_vars(mt->preproc_ctx, args[0]);

                        /* Evaluate start and length expressions directly (handles L: prefix) */
                        int64_t start_pos = 1;
                        int64_t sub_len = 0;

                        macro_preproc_eval_expr(mt->preproc_ctx, args[1], &start_pos);
                        macro_preproc_eval_expr(mt->preproc_ctx, args[2], &sub_len);

                        if (src_resolved) {
                            /* The quotes around an AMID source are
                             * delimiters.  Leaving them in made
                             * AMID "&SYSOPR",1,1 return '"' instead of
                             * the operand's first character, so
                             * pushword never recognised an immediate. */
                            char *src = src_resolved;
                            size_t sl = strlen(src);
                            if (sl >= 2 && (src[0] == '"' || src[0] == '\'') &&
                                src[sl - 1] == src[0]) {
                                src[sl - 1] = '\0';
                                src++;
                            }
                            char result[256];
                            macro_preproc_amid(src, (int)start_pos, (int)sub_len, result, sizeof(result));
                            macro_preproc_setc(mt->preproc_ctx, var_name, result);
                            free(src_resolved);
                        }
                    }
                }
                return true;
            }
            /* ASEARCH: Find substring position - &var ASEARCH source,search,start */
            if (strncasecmp(p, "ASEARCH", 7) == 0 && (isspace((unsigned char)p[7]) || p[7] == 0)) {
                char var_name[64];
                if (var_len < sizeof(var_name)) {
                    memcpy(var_name, var_start, var_len);
                    var_name[var_len] = '\0';
                    p += 7;
                    while (*p && isspace((unsigned char)*p)) p++;

                    /* Parse three arguments: source, search_string, start_pos */
                    char args[3][256];
                    int arg_num = 0;
                    while (*p && arg_num < 3) {
                        size_t ai = 0;
                        char qc = 0;
                        while (*p && ai < 255) {
                            if (qc) {
                                if (*p == qc) qc = 0;
                                args[arg_num][ai++] = *p++;
                            } else if (*p == '"' || *p == '\'') {
                                qc = *p;
                                args[arg_num][ai++] = *p++;
                            } else if (*p == ',') {
                                break;
                            } else {
                                args[arg_num][ai++] = *p++;
                            }
                        }
                        args[arg_num][ai] = '\0';
                        arg_num++;
                        if (*p == ',') p++;
                    }

                    if (arg_num >= 3) {
                        /* Resolve source and search strings */
                        char *src_resolved = macro_preproc_substitute_vars(mt->preproc_ctx, args[0]);
                        char *search_resolved = macro_preproc_substitute_vars(mt->preproc_ctx, args[1]);

                        /* Evaluate start position */
                        int64_t start_pos = 1;
                        macro_preproc_eval_expr(mt->preproc_ctx, args[2], &start_pos);

                        int result = 0;  /* 0 = not found */
                        if (src_resolved && search_resolved) {
                            /* Remove quotes if present */
                            char *src = src_resolved;
                            char *srch = search_resolved;
                            if ((*src == '"' || *src == '\'') && strlen(src) >= 2) {
                                src++;
                                src[strlen(src)-1] = '\0';
                            }
                            if ((*srch == '"' || *srch == '\'') && strlen(srch) >= 2) {
                                srch++;
                                srch[strlen(srch)-1] = '\0';
                            }

                            /* Search for substring starting at position (1-based) */
                            size_t src_len = strlen(src);
                            size_t srch_len = strlen(srch);
                            if (start_pos >= 1 && (size_t)start_pos <= src_len && srch_len > 0) {
                                char *found = strstr(src + start_pos - 1, srch);
                                if (found) {
                                    result = (int)(found - src) + 1;  /* 1-based position */
                                }
                            }
                        }
                        if (src_resolved) free(src_resolved);
                        if (search_resolved) free(search_resolved);

                        macro_preproc_seta(mt->preproc_ctx, var_name, result);
                    }
                }
                return true;
            }
        }
    }
    return false;
}

bool macro_exec_open_code_var_line(macro_table_t *mt, const char *line) {
    return mt && mt->preproc_ctx && line && mac_exec_var_line(mt, line);
}

const char* macro_get_expansion_line(macro_table_t *mt) {
    if (!mt || !mt->expansion) return NULL;

    while (mt->exp_index < mt->exp_count) {
        if (macro_table_get_error(mt)) return refuse_expansion(mt, NULL);
        const char *line = mt->expansion[mt->exp_index];
        
        /* Skip dot-prefixed label definitions (AIF/AGO targets) -- but only a
         * line that holds nothing else.  Ledger ASM-111: `.LARGEFRAME ldx
         * <1+qLSize` (New.Stack.Macros ExitCode) labels its line, and the
         * operation on it is assembled, whether a GOTO lands there or the
         * expansion falls through.  The label's index was recorded when the
         * expansion was scanned, so blanking it in this per-call copy leaves
         * every GOTO able to find it. */
        if (is_dot_label(line)) {
            char *own = mt->expansion[mt->exp_index];
            char *q = own;
            while (*q && isspace((unsigned char)*q)) q++;
            char *lab = q;
            q++;                                            /* the dot */
            while (*q && (isalnum((unsigned char)*q) || *q == '_')) q++;
            const char *rest = q;
            while (*rest && isspace((unsigned char)*rest)) rest++;
            if (*rest == '\0' || *rest == ';') {
                mt->exp_index++;
                continue;
            }
            for (char *z = lab; z < q; z++) *z = ' ';
            line = own;
        }
        
        /* Ledger ASM-237: the variable lines (LCLx/GBLx, SETx, AMID, ASEARCH). */
        if (mac_exec_var_line(mt, line)) {
            mt->exp_index++;
            continue;
        }

        /* Check for preprocessor directives */
        char dir_name[16];
        char operand[256];
        if (mt->preproc_ctx && is_preproc_directive(line, dir_name, sizeof(dir_name),
                                                      operand, sizeof(operand))) {
            if (strcmp(dir_name, "ANOP") == 0) {
                /* ANOP: No-op directive. If there's a label, convert to EQU * */
                const char *lp = line;
                while (*lp && isspace((unsigned char)*lp)) lp++;

                /* Check if there's a label (non-whitespace before ANOP) */
                if (*lp && *lp != ';') {
                    const char *label_end = lp;
                    while (*label_end && !isspace((unsigned char)*label_end)) label_end++;

                    /* Check if what we found is not ANOP itself */
                    if (strncasecmp(lp, "ANOP", 4) != 0 || (label_end - lp) != 4) {
                        /* There's a label - substitute and check if non-empty */
                        /* Substitute variables in the label */
                        char temp[256];
                        size_t label_len = label_end - lp;
                        if (label_len >= sizeof(temp)) label_len = sizeof(temp) - 1;
                        memcpy(temp, lp, label_len);
                        temp[label_len] = '\0';

                        /* Substitute &SYSCNT etc in the label */
                        char *subst_label = macro_preproc_substitute_vars(mt->preproc_ctx, temp);
                        if (subst_label) {
                            /* Check if substituted label is non-empty after trimming */
                            const char *check = subst_label;
                            while (*check && isspace((unsigned char)*check)) check++;
                            if (*check && *check != ';') {
                                /* Non-empty label - generate EQU * */
                                mt->exp_index++;
                                static char equ_buf[256];
                                /* Ledger ASM-236.  Single blanks, not TABs: under the ORCA
                                 * column rule (ASM-215, SysTabs stops 10/16/41) a label of nine
                                 * or more characters put the `*` of `<lab><TAB>EQU<TAB>*` in
                                 * column 41 after two blanks, so it became the comment and the
                                 * label was 0 (HodgePodge `bne ThereIsOne`).  Asm65816 handles
                                 * ANOP itself; this synthesized line must not depend on columns. */
                                snprintf(equ_buf, sizeof(equ_buf), "%s EQU *", subst_label);
                                free(subst_label);
                                return equ_buf;
                            }
                            free(subst_label);
                        }
                    }
                }
                /* No label or empty label - just skip */
                mt->exp_index++;
                continue;
            }
            else if (strcmp(dir_name, "AGO") == 0) {
                /* AGO .label: Unconditional branch */
                /* Safety check: prevent infinite GOTO/AGO loops */
                mt->macro_goto_iter++;
                if (mt->macro_goto_iter >= mt->macro_goto_limit) {
                    /* Early NULL return: decrement the nesting depth (see MEXIT). */
                    mt->exp_index = mt->exp_count;
                    mt->nesting_level--;
                    return NULL;
                }

                const char *lp = operand;
                while (*lp && isspace((unsigned char)*lp)) lp++;
                /* ORCA supports both `.label` (forward) and `^label`
                 * (backward).  Our label table records line indices for
                 * every defined label regardless of direction, so the
                 * distinction only matters if the same name is reused —
                 * for those cases we pick the nearest match relative to
                 * the current position. */
                bool backward = false;
                if (*lp == '.') lp++;
                else if (*lp == '^') { lp++; backward = true; }

                /* Extract label name (stop at whitespace, semicolon, or end) */
                char label_name[64];
                size_t li = 0;
                while (*lp && (isalnum((unsigned char)*lp) || *lp == '_') && li < 63) {
                    label_name[li++] = *lp++;
                }
                label_name[li] = '\0';

                size_t target_idx;
                bool found = false;
                if (backward) {
                    /* Search backward from current exp_index */
                    found = macro_preproc_find_label_backward(mt->preproc_ctx,
                                                              label_name,
                                                              (size_t)mt->exp_index,
                                                              &target_idx);
                    if (!found) {
                        /* Fall back to ordinary lookup */
                        found = macro_preproc_find_label(mt->preproc_ctx,
                                                         label_name, &target_idx);
                    }
                } else {
                    found = macro_preproc_find_label(mt->preproc_ctx,
                                                     label_name, &target_idx);
                }
                if (found) {
                    mt->exp_index = (int)target_idx;   /* ASM-111: the target line itself */
                } else {
                    mt->exp_index++;
                }
                continue;
            }
            else if (strcmp(dir_name, "AIF") == 0) {
                /* AIF condition,.label or AIF condition,^label */
                char *comma = strrchr(operand, ',');
                if (comma) {
                    *comma = 0;
                    const char *lp = comma + 1;
                    while (*lp && isspace((unsigned char)*lp)) lp++;
                    bool aif_backward = false;
                    if (*lp == '.') lp++;
                    else if (*lp == '^') { lp++; aif_backward = true; }

                    /* Extract label name (stop at whitespace, semicolon, or end) */
                    char label_name[64];
                    size_t li = 0;
                    while (*lp && (isalnum((unsigned char)*lp) || *lp == '_') && li < 63) {
                        label_name[li++] = *lp++;
                    }
                    label_name[li] = '\0';

                    /* Substitute variables in AIF condition before evaluation */
                    char *subst_cond = macro_preproc_substitute_vars(mt->preproc_ctx, operand);
                    bool condition = macro_preproc_eval_condition(mt->preproc_ctx,
                                        subst_cond ? subst_cond : operand);
                    if (subst_cond) free(subst_cond);

                    if (condition) {
                        /* Safety check: prevent infinite AIF loops */
                        mt->macro_goto_iter++;
                        if (mt->macro_goto_iter >= mt->macro_goto_limit) {
                            /* Early NULL return: decrement nesting depth (see MEXIT). */
                            mt->exp_index = mt->exp_count;
                            mt->nesting_level--;
                            return NULL;
                        }

                        size_t target_idx;
                        bool found = false;
                        if (aif_backward) {
                            found = macro_preproc_find_label_backward(
                                        mt->preproc_ctx, label_name,
                                        (size_t)mt->exp_index, &target_idx);
                            if (!found) {
                                found = macro_preproc_find_label(
                                            mt->preproc_ctx, label_name, &target_idx);
                            }
                        } else {
                            found = macro_preproc_find_label(
                                        mt->preproc_ctx, label_name, &target_idx);
                        }
                        if (found) {
                            mt->exp_index = (int)target_idx;   /* ASM-111: the target line itself */
                        } else {
                            mt->exp_index++;
                        }
                    } else {
                        mt->exp_index++;
                    }
                    continue;
                }
            }
            else if (strcmp(dir_name, "IF_THEN") == 0) {
                /* Macro-level IF...THEN block conditional */
                if (mt->macro_if_depth >= 16) {
                    /* Over-deep IF: count it as an overflow so the matching
                     * ELSE/ENDIF are consumed against this counter rather than
                     * mis-pairing against the parent frame (which desynced the
                     * nesting machine and emitted the over-deep body
                     * unconditionally).  Route the message through set_error so
                     * it's a real, counted error — not a silent stderr note. */
                    set_error("macro IF nesting exceeded depth 16 (IF_THEN at "
                              "expansion line %d)", mt->exp_index);
                    mt->macro_if_overflow++;
                    mt->exp_index++;
                    continue;
                }
                int idx = mt->macro_if_depth++;
                mt->macro_if_in_else[idx] = false;
                mt->macro_if_taken[idx] = false;
                
                /* Check if parent is skipping */
                bool parent_skip = false;
                for (int i = 0; i < idx; i++) {
                    if (!mt->macro_if_active[i]) {
                        parent_skip = true;
                        break;
                    }
                }
                
                if (parent_skip) {
                    mt->macro_if_active[idx] = false;
                } else {
                    /* Substitute variables in condition before evaluation
                     * This handles &var[1:1]='#' substring comparisons */
                    char *subst_cond = macro_preproc_substitute_vars(mt->preproc_ctx, operand);
                    bool cond = macro_preproc_eval_condition(mt->preproc_ctx,
                                    subst_cond ? subst_cond : operand);
                    if (subst_cond) free(subst_cond);
                    mt->macro_if_active[idx] = cond;
                    if (cond) mt->macro_if_taken[idx] = true;
                }
                mt->exp_index++;
                continue;
            }
            else if (strcmp(dir_name, "ELSEIF") == 0) {
                /* Macro-level ELSEIF */
                if (mt->macro_if_overflow > 0) {
                    /* Belongs to a dropped over-deep IF — skip. */
                    mt->exp_index++;
                    continue;
                }
                if (mt->macro_if_depth > 0) {
                    int idx = mt->macro_if_depth - 1;
                    
                    /* Check if parent is skipping */
                    bool parent_skip = false;
                    for (int i = 0; i < idx; i++) {
                        if (!mt->macro_if_active[i]) {
                            parent_skip = true;
                            break;
                        }
                    }
                    
                    if (parent_skip) {
                        mt->macro_if_active[idx] = false;
                    } else if (mt->macro_if_taken[idx]) {
                        /* Already took a branch, skip this ELSEIF */
                        mt->macro_if_active[idx] = false;
                    } else {
                        /* Substitute variables in ELSEIF condition before evaluation */
                        char *subst_cond = macro_preproc_substitute_vars(mt->preproc_ctx, operand);
                        bool cond = macro_preproc_eval_condition(mt->preproc_ctx,
                                        subst_cond ? subst_cond : operand);
                        if (subst_cond) free(subst_cond);
                        mt->macro_if_active[idx] = cond;
                        if (cond) mt->macro_if_taken[idx] = true;
                    }
                }
                mt->exp_index++;
                continue;
            }
            else if (strcmp(dir_name, "ELSE") == 0) {
                /* Macro-level ELSE */
                if (mt->macro_if_overflow > 0) {
                    /* Belongs to a dropped over-deep IF — skip. */
                    mt->exp_index++;
                    continue;
                }
                if (mt->macro_if_depth > 0) {
                    int idx = mt->macro_if_depth - 1;
                    mt->macro_if_in_else[idx] = true;
                    
                    /* Check if parent is skipping */
                    bool parent_skip = false;
                    for (int i = 0; i < idx; i++) {
                        if (!mt->macro_if_active[i]) {
                            parent_skip = true;
                            break;
                        }
                    }
                    
                    if (parent_skip) {
                        mt->macro_if_active[idx] = false;
                    } else if (mt->macro_if_taken[idx]) {
                        /* Already took IF branch, skip ELSE */
                        mt->macro_if_active[idx] = false;
                    } else {
                        /* Take ELSE branch */
                        mt->macro_if_active[idx] = true;
                        mt->macro_if_taken[idx] = true;
                    }
                }
                mt->exp_index++;
                continue;
            }
            else if (strcmp(dir_name, "ENDIF") == 0) {
                /* Macro-level ENDIF.  A pending overflow (dropped over-deep IF)
                 * is matched first, innermost-out, so the real depth counter
                 * stays balanced. */
                if (mt->macro_if_overflow > 0) {
                    mt->macro_if_overflow--;
                } else if (mt->macro_if_depth > 0) {
                    mt->macro_if_depth--;
                }
                mt->exp_index++;
                continue;
            }
            else if (strcmp(dir_name, "GOTO") == 0) {
                /* Macro-level GOTO .label (same as AGO) */
                /* Safety check: prevent infinite GOTO loops */
                mt->macro_goto_iter++;
                if (mt->macro_goto_iter >= mt->macro_goto_limit) {
                    /* Too many GOTO iterations - exit macro to prevent infinite loop.
                     * Early NULL return: decrement the nesting depth (see MEXIT). */
                    mt->exp_index = mt->exp_count;
                    mt->nesting_level--;
                    return NULL;
                }

                const char *lp = operand;
                while (*lp && isspace((unsigned char)*lp)) lp++;
                if (*lp == '.') lp++;

                char label_name[64];
                size_t li = 0;
                while (*lp && (isalnum((unsigned char)*lp) || *lp == '_') && li < 63) {
                    label_name[li++] = *lp++;
                }
                label_name[li] = '\0';

                size_t target_idx;
                if (macro_preproc_find_label(mt->preproc_ctx, label_name, &target_idx)) {
                    mt->exp_index = (int)target_idx;   /* ASM-111: the target line itself */
                } else {
                    mt->exp_index++;
                }
                continue;
            }
            else if (strcmp(dir_name, "MEXIT") == 0) {
                /* MEXIT: Exit macro expansion immediately.  This is an EARLY
                 * NULL return, so it MUST decrement the shared macro nesting
                 * depth exactly like the normal end-of-expansion return below
                 * (macro_expand ++ / macro_get_expansion_line --); otherwise
                 * every MEXIT leaks +1 and the drain loop desyncs — after
                 * MAX_MACRO_NESTING MEXITs macro_expand refuses further macros. */
                mt->exp_index = mt->exp_count;  /* Skip to end */
                mt->nesting_level--;
                return NULL;
            }
            else if (strcmp(dir_name, "WHILE") == 0) {
                /* WHILE condition DO - save state and evaluate condition */
                if (mt->macro_while_depth < MAX_MACRO_WHILE_DEPTH) {
                    int idx = mt->macro_while_depth++;
                    mt->macro_while_start[idx] = mt->exp_index;  /* Save line index */
                    safe_strcpy(mt->macro_while_cond[idx], operand, sizeof(mt->macro_while_cond[idx]));
                    mt->macro_while_iter[idx] = 0;
                    
                    /* Substitute variables in condition and evaluate */
                    char *subst_cond = macro_preproc_substitute_vars(mt->preproc_ctx, operand);
                    bool cond = macro_preproc_eval_condition(mt->preproc_ctx, 
                                    subst_cond ? subst_cond : operand);
                    if (subst_cond) free(subst_cond);
                    
                    if (cond) {
                        /* Condition true - continue into loop body */
                        mt->exp_index++;
                    } else {
                        /* Condition false - skip to after ENDWHILE */
                        int depth = 1;
                        mt->exp_index++;
                        while (mt->exp_index < mt->exp_count && depth > 0) {
                            const char *skip_line = mt->expansion[mt->exp_index];
                            char skip_dir[16], skip_op[256];
                            if (is_preproc_directive(skip_line, skip_dir, sizeof(skip_dir),
                                                     skip_op, sizeof(skip_op))) {
                                if (strcmp(skip_dir, "WHILE") == 0) depth++;
                                else if (strcmp(skip_dir, "ENDWHILE") == 0) depth--;
                            }
                            mt->exp_index++;
                        }
                        mt->macro_while_depth--;  /* Pop WHILE state */
                    }
                } else {
                    mt->exp_index++;  /* WHILE depth exceeded */
                }
                continue;
            }
            else if (strcmp(dir_name, "ENDWHILE") == 0) {
                /* ENDWHILE - re-evaluate condition and loop or exit */
                if (mt->macro_while_depth > 0) {
                    int idx = mt->macro_while_depth - 1;
                    mt->macro_while_iter[idx]++;
                    
                    if (mt->macro_while_iter[idx] >= MAX_MACRO_WHILE_ITER) {
                        /* Safety limit reached - exit loop */
                        mt->macro_while_depth--;
                        mt->exp_index++;
                    } else {
                        /* Re-evaluate condition with current variable values */
                        char *subst_cond = macro_preproc_substitute_vars(mt->preproc_ctx, 
                                               mt->macro_while_cond[idx]);
                        bool cond = macro_preproc_eval_condition(mt->preproc_ctx,
                                        subst_cond ? subst_cond : mt->macro_while_cond[idx]);
                        if (subst_cond) free(subst_cond);
                        
                        if (cond) {
                            /* Condition still true - jump back to after WHILE */
                            mt->exp_index = mt->macro_while_start[idx] + 1;
                        } else {
                            /* Condition false - exit loop */
                            mt->macro_while_depth--;
                            mt->exp_index++;
                        }
                    }
                } else {
                    mt->exp_index++;  /* Orphan ENDWHILE */
                }
                continue;
            }
        }
        
        /* Check if we're in a skipping macro-IF block */
        bool macro_skip = false;
        for (int i = 0; i < mt->macro_if_depth; i++) {
            if (!mt->macro_if_active[i]) {
                macro_skip = true;
                break;
            }
        }
        if (macro_skip) {
            mt->exp_index++;
            continue;
        }
        
        /* Regular line - substitute variables and return */
        mt->exp_index++;

        /* Substitute all &variables using preprocessor context */
        if (mt->preproc_ctx) {
            static char subst_buf[2048];
            char *substituted = macro_preproc_substitute_vars(mt->preproc_ctx, line);
            if (!substituted && macro_table_get_error(mt))
                return refuse_expansion(mt, NULL);
            if (substituted && strlen(substituted) > 1023) {
                free(substituted);
                return refuse_expansion(mt, "Expanded macro line exceeds 1023 source bytes");
            }
            if (substituted) {
                safe_strcpy(subst_buf, substituted, sizeof(subst_buf));
                free(substituted);

                /* Normalize consecutive tabs to single space to avoid
                 * MPW double-tab comment detection after macro substitution */
                char *p = subst_buf;
                char *w = subst_buf;
                bool prev_tab = false;
                while (*p) {
                    if (*p == '\t') {
                        if (!prev_tab) {
                            *w++ = ' ';  /* First tab -> space */
                            prev_tab = true;
                        }
                        /* Skip additional consecutive tabs */
                        p++;
                    } else {
                        prev_tab = false;
                        *w++ = *p++;
                    }
                }
                *w = '\0';

                return subst_buf;
            }
        }
        return line;
    }

    mt->nesting_level--;
    return NULL;
}

/* Ledger ASM-28: clear macro globals at the start of an assembly pass. */
void macro_table_reset_globals(macro_table_t *mt) {
    if (mt && mt->preproc_ctx) macro_preproc_reset_all(mt->preproc_ctx);
}

bool macro_is_expanding(macro_table_t *mt) {
    return mt && mt->nesting_level > 0 && mt->exp_index < mt->exp_count;
}

int macro_nesting_level(macro_table_t *mt) {
    return mt ? mt->nesting_level : 0;
}

/*===========================================================================
 * Macro Overloading by Arity (Iteration 45)
 *
 * Supports multiple macros with the same name but different parameter counts.
 * When a macro is invoked, the best match is selected based on argument count.
 *===========================================================================*/

/**
 * Find macro by name AND argument count (overload resolution)
 *
 * Selection priority:
 * 1. Exact match: required_params == arg_count
 * 2. With defaults: required_params <= arg_count <= param_count
 * 3. Variadic: required_params <= arg_count
 *
 * Returns the best matching macro or NULL if none match.
 */
macro_def_t* macro_find_overload(macro_table_t *mt, const char *name, int arg_count) {
    if (!mt || !name) return NULL;

    macro_def_t *exact_match = NULL;
    macro_def_t *default_match = NULL;
    macro_def_t *variadic_match = NULL;

    /* Use hash table for lookup (Iteration 46) */
    unsigned int bucket = macro_hash(name);
    macro_hash_entry_t *entry = mt->hash_buckets[bucket];

    while (entry) {
        macro_def_t *m = mt->macros[entry->macro_index];
        if (strcasecmp_portable(m->name, name) != 0) {
            entry = entry->next;
            continue;
        }

        /* Check for variadic match */
        if (m->is_variadic) {
            if (arg_count >= m->required_params) {
                if (!variadic_match || m->required_params > variadic_match->required_params) {
                    variadic_match = m;
                }
            }
            entry = entry->next;
            continue;
        }

        /* Check for exact match (no defaults needed) */
        if (m->required_params == arg_count && m->optional_params == 0) {
            exact_match = m;
            break;  /* Exact match is best */
        }

        /* Check for match using defaults */
        if (arg_count >= m->required_params && arg_count <= m->param_count) {
            if (!default_match ||
                (arg_count - m->required_params) < (arg_count - default_match->required_params)) {
                default_match = m;
            }
        }
        entry = entry->next;
    }

    /* Priority: exact > default > variadic */
    if (exact_match) return exact_match;
    if (default_match) return default_match;
    if (variadic_match) return variadic_match;

    return NULL;
}

/**
 * Check if macro's first parameter is the &lab optional label parameter
 */
bool macro_has_lab_param(macro_def_t *m) {
    if (!m || m->param_count == 0) return false;
    /* Ledger ASM-28: positional first -- the prototype parser recorded
     * whether params[0] came from the label column.  The name test below is
     * kept for macros defined through paths that do not set the flag. */
    if (m->has_lab) return true;
    const char *name = m->params[0];
    return (name && (strcasecmp(name, "lab") == 0 ||
                     strcasecmp(name, "lbl") == 0 ||
                     strcasecmp(name, "l") == 0 ||
                     strcasecmp(name, "label") == 0));
}

/**
 * Check if macro has a suffix pattern parameter (e.g., OPCODE.&mod)
 */
bool macro_has_suffix_param(macro_def_t *m) {
    return m && m->has_suffix;
}

/**
 * Does the macro body use ORCA idioms that require paren-respecting
 * argument splitting at the call site?
 */
bool macro_is_orca_style(macro_def_t *m) {
    return m && m->orca_style;
}

/**
 * Is parameter `idx` a LIST parameter -- one the body counts with `&NBR(&param)`?
 * A caller passes a list as one parenthesised argument, `(4:from,2:len,4:to)`,
 * and the body walks it with `&NBR(&param)` / `&param[&i]` (BasicLib.macros
 * `subroutine`).  MPW's own `&NBR` is defined over such a list, so the
 * parenthesised call-site argument is ONE argument even in the MPW dialect
 * that otherwise splits at every comma.  Blocker register A6.
 */
bool macro_param_is_list(macro_def_t *m, int idx) {
    if (!m || idx < 0 || idx >= m->param_count || !m->params[idx]) return false;
    size_t plen = strlen(m->params[idx]);
    for (int li = 0; li < m->line_count; li++) {
        const char *p = m->lines[li];
        while (p && (p = strchr(p, '&')) != NULL) {
            if (strncasecmp(p, "&NBR", 4) == 0 && !MACRO_ISALNUM(p[4]) && p[4] != '_') {
                const char *q = p + 4;
                while (*q == ' ' || *q == '\t') q++;
                if (*q == '(') {
                    q++;
                    while (*q == ' ' || *q == '\t') q++;
                    if (*q == '&') q++;
                    if (strncasecmp(q, m->params[idx], plen) == 0 &&
                        !MACRO_ISALNUM(q[plen]) && q[plen] != '_')
                        return true;
                }
            }
            p++;
        }
    }
    return false;
}

/**
 * Get the suffix parameter name (without the leading dot)
 */
const char* macro_get_suffix_param(macro_def_t *m) {
    if (!m || !m->has_suffix) return NULL;
    return m->suffix_param;
}

/**
 * Set the suffix pattern parameter for a macro
 */
/* Ledger ASM-28: record that params[0] is the prototype's label-column
 * parameter, so `macro_has_lab_param` does not have to guess from its name. */
void macro_set_lab_param(macro_def_t *m) {
    if (m) m->has_lab = true;
}

void macro_set_suffix_param(macro_def_t *m, const char *param_name) {
    if (!m || !param_name) return;
    safe_strcpy(m->suffix_param, param_name, sizeof(m->suffix_param));
    m->has_suffix = true;
}

/**
 * Check if macro has a SYSOPR parameter (receives full operand string)
 * Returns the index of the SYSOPR parameter (accounting for &lab), or -1 if none
 */
int macro_sysopr_param_index(macro_def_t *m) {
    if (!m) return -1;
    int start = macro_has_lab_param(m) ? 1 : 0;
    for (int i = start; i < m->param_count; i++) {
        if (m->params[i] && strcasecmp(m->params[i], "SYSOPR") == 0) {
            return i;
        }
    }
    return -1;
}

/**
 * Check if macro invocation has valid argument count
 */
bool macro_check_args(macro_def_t *m, int arg_count, char *error_buf, size_t error_size) {
    if (!m) return false;

    if (m->is_variadic) {
        if (arg_count < m->required_params) {
            snprintf(error_buf, error_size,
                     "Macro '%s' requires at least %d argument(s), got %d",
                     m->name, m->required_params, arg_count);
            return false;
        }
        return true;
    }

    if (arg_count < m->required_params) {
        snprintf(error_buf, error_size,
                 "Macro '%s' requires %d argument(s), got %d",
                 m->name, m->required_params, arg_count);
        return false;
    }

    if (arg_count > m->param_count) {
        snprintf(error_buf, error_size,
                 "Macro '%s' accepts at most %d argument(s), got %d",
                 m->name, m->param_count, arg_count);
        return false;
    }

    return true;
}

/**
 * Get macro signature for error messages
 */
void macro_get_signature(macro_def_t *m, char *buf, size_t buf_size) {
    if (!m || !buf || buf_size == 0) return;

    size_t pos = 0;
    pos += snprintf(buf + pos, buf_size - pos, "%s(", m->name);

    for (int i = 0; i < m->param_count && pos < buf_size - 1; i++) {
        if (i > 0) pos += snprintf(buf + pos, buf_size - pos, ", ");

        if (m->param_info[i].is_variadic) {
            pos += snprintf(buf + pos, buf_size - pos, "&%s", m->params[i]);
        } else if (m->param_info[i].has_default) {
            pos += snprintf(buf + pos, buf_size - pos, "%s=%s",
                           m->params[i], m->param_info[i].default_value);
        } else {
            pos += snprintf(buf + pos, buf_size - pos, "%s", m->params[i]);
        }
    }

    snprintf(buf + pos, buf_size - pos, ")");
}

/**
 * List all macros (for debugging/inspection)
 */
void macro_list(macro_table_t *mt, FILE *fp) {
    if (!mt || !fp) return;

    fprintf(fp, "; Macro definitions: %zu\n", mt->count);

    for (size_t i = 0; i < mt->count; i++) {
        macro_def_t *m = mt->macros[i];
        char sig[256];
        macro_get_signature(m, sig, sizeof(sig));

        fprintf(fp, ";   %s\n", sig);
        fprintf(fp, ";     Required: %d, Optional: %d, Lines: %d",
                m->required_params, m->optional_params, m->line_count);
        if (m->is_variadic) fprintf(fp, " [variadic]");
        fprintf(fp, "\n");
    }
}

/**
 * Set symbol lookup callback for macro preprocessor
 * Allows macro IF conditions to resolve symbols from the main symbol table
 */
void macro_table_set_symbol_lookup(macro_table_t *mt,
                                   bool (*lookup)(void*, const char*, int64_t*),
                                   void *user_data) {
    if (mt && mt->preproc_ctx) {
        macro_preproc_set_symbol_lookup(mt->preproc_ctx, lookup, user_data);
    }
}
