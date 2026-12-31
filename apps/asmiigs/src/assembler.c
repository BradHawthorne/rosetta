/**
 * @file assembler.c
 * @brief Main Assembler Implementation
 */

#include "asmiigs.h"
#include "asm_charclass.h"
#include "parser.h"
#include "codegen.h"
#include "symscope.h"
#include "expression.h"
#include "lib65816_util.h"
#include "lib65816_symbols.h"
#include "listing.h"
#include "lib65816_opcodes.h"
#include "filestack.h"
#include "ingest.h"
#include "debug_extensions.h"
#include "debug_info.h"
#include "resolve.h"
#include "macro_preproc.h"   /* ASM-145 open-code &-functions */
#include "lib65816_sim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>

/* Platform compatibility for string functions */
#ifdef _MSC_VER
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#define strdup _strdup
#else
#include <strings.h>  /* strncasecmp on POSIX */
#endif

/*===========================================================================
 * Forward declarations for internal modules
 *===========================================================================*/

/* Macro table (from macros.c) */
typedef struct macro_table_s macro_table_t;
typedef struct macro_def_s macro_def_t;
macro_table_t* macro_table_create(void);
void macro_table_set_orca_arguments(macro_table_t *mt, bool enabled);
void macro_set_argument_policy(macro_def_t *m, int policy);
int macro_get_argument_policy(macro_def_t *m);
int macro_param_index(macro_def_t *m, const char *name, size_t len);   /* ASM-238 */
int macro_nesting_level(macro_table_t *mt);
void*          macro_table_get_preproc(macro_table_t *mt);
void macro_table_free(macro_table_t *mt);
macro_def_t* macro_find(macro_table_t *mt, const char *name);
macro_def_t* macro_find_in_lib(macro_table_t *mt, const char *name, int lib);   /* ASM-202 */
void macro_table_set_library(macro_table_t *mt, int lib);
void macro_table_set_lib_rank(macro_table_t *mt, int (*rank)(void *, int), void *user);
int macro_lib(const macro_def_t *m);
static int asm_mlib_rank(void *user, int lib);

/* Ledger ASM-25.  Directive names a user macro may NOT take over.
 *
 * Everything else is fair game: a user-defined macro overrides a same-named
 * DIRECTIVE exactly as it already overrides a same-named instruction.  This
 * list is only the machinery that decides which lines reach the assembler at
 * all -- macro definition, conditional assembly, the file stack and the
 * segment/record frame.  Redirecting one of those into a macro body would
 * change what the *rest* of the file means, so they stay reserved.
 *
 * The list is deliberately not "every directive we felt unsure about": the
 * 6.0.1 GS/OS + ORCA library corpus defines macros for fifty directive names
 * (LONG, WORD, BYTE, BLOCK, DSECT, HEX, STR, SET, EXPORT, SHORT, ...) and not
 * one of the names below.  Reserving more than this would re-break source that
 * the real ORCA assembler builds. */
macro_def_t* macro_begin(macro_table_t *mt, const char *name, const char *params);
int macro_add_line(macro_def_t *m, const char *line);
int macro_expand(macro_table_t *mt, macro_def_t *m, const char **args, int arg_count);
void macro_table_reset_exp_counter(macro_table_t *mt);
void macro_table_set_actr(macro_table_t *mt, int limit);
const char* macro_get_expansion_line(macro_table_t *mt);
bool macro_exec_open_code_var_line(macro_table_t *mt, const char *line);   /* ASM-237 */
const char* macro_table_get_error(macro_table_t *mt);
bool macro_is_expanding(macro_table_t *mt);
/* SIG-026: macro-expansion re-entrancy (ROSETTA_MACRO_REENTRANT; default ON since ASM-85, =0 disables). */
void* macro_table_get_preproc(macro_table_t *mt);
void* macro_table_save_context(macro_table_t *mt);
void  macro_table_restore_context(macro_table_t *mt, void *savep);
void* macro_preproc_save_locals(void *ctxp);
void  macro_preproc_restore_locals(void *ctxp, void *savedp);
bool macro_has_lab_param(macro_def_t *m);
void macro_set_lab_param(macro_def_t *m);   /* ledger ASM-28 */
void macro_table_reset_globals(macro_table_t *mt);   /* ledger ASM-28 */
int macro_sysopr_param_index(macro_def_t *m);
bool macro_has_suffix_param(macro_def_t *m);

/* Value-checked env gate (getenv is non-NULL even for "0" — gate on the VALUE,
 * mirroring platform dialect_flag_env_on; see the "0"-truthy trap lesson). */
/* dir_structure.c.  Template members, including a bare label, stay private
 * (ledger ASM-09, ASM-186). */
symbol_flags_t asmdir_record_member_flags(void);

/* Ledger ASM-28.  Names where the BUILT-IN wins even though a user macro is in
 * scope -- not because that is the right rule, but because asmiigs's macro
 * preprocessor cannot yet reproduce the macro the corpus ships.
 *
 * `FillTo` (GSFirmware/Firmware.macros.aii) computes its fill count with
 * `SETA *-Rel~Org+Bnk~Org`, `&I2S`, `&CONCAT` and `&EVAL`.  Run through our
 * expander it yields ZERO, so the three FillTo calls in Port7.aii emit nothing
 * and the image comes out 17 bytes short of the Apple reference
 * (`byte_diff_atalk_port7`, an external oracle -- it must not be relaxed to
 * accommodate a limitation on our side).  asmiigs's built-in FILLTO computes
 * the same fill correctly, so pinning the name keeps the oracle green.
 *
 * `EQUSECT` (same file) is the second: its body opens with
 * `IF &FINDSYM(&SYSGLOBAL,'EQUSECTPC') = 0 THEN` and threads a GBLA counter
 * through `&EVAL`.  Expanded here, `EQUSECT $E10F6D` (equates.aii:356, no
 * label) leaves `$E10F6D` standing alone as a mnemonic and AD3.5Driver stops
 * assembling.
 * `ENDSECT`, `EQUORG` and `EQUDS`(.B/.W/.L/.A) are pinned WITH it because they
 * are the same directive family: EQUSECT opens the section, ENDSECT closes it, EQUORG moves
 * its counter.  Sending one to the built-in and its partner to a macro leaves
 * the section open, and every equate after it lands at a different value --
 * AD3.5Driver came out 56 bytes long with 19 differing bytes that way -- the
 * twelve `EQUDS` uses in its equates.aii were the ones that actually moved.
 *
 * This list is a defect record with a name attached, not a design decision:
 * each entry comes out when the preprocessor gap behind it is closed.
 * (The list is empty now, see below; ROSETTA_MACRO_OVERRIDE_ALL, which
 * ignored it, is read by nothing.  These are MPW sources: a macro replacing a
 * directive is the MPW rule, not ORCA's -- ledger ASM-188.) */
/* Ledger ASM-28.  A macro declared with a suffix parameter --
 * `&lab EQUDS.&siz &count` -- is invoked as EQUDS.W, and the parser keeps
 * the `.W` on the mnemonic for the handful of names it knows are compound.
 * The macro-over-directive reclassification below looked up the mnemonic
 * VERBATIM, so `EQUDS.W` never matched the macro named `EQUDS` and went to
 * the built-in directive instead.  The result was a silent split: the bare
 * `EQUDS *` form expanded the user's macro while `EQUDS.W`/`EQUDS.L` ran
 * the built-in, so the two kept SEPARATE counters and every address the
 * macro computed was wrong.  Match the way the call site already does. */
/* Ledger ASM-28: parser hook -- does a macro of this exact name take a
 * `.suffix` parameter?  Lets the parser keep `.W` on `EQUDS.W` for ANY
 * macro so declared, not just the five names it has hardcoded. */
static bool asm_is_suffix_macro(void *user, const char *base)
{
    macro_def_t *m = macro_find((macro_table_t *)user, base);
    return m && macro_has_suffix_param(m);
}

/* Ledger ASM-203: parser hook -- a macro of exactly this (dotted) name. */
static bool asm_is_macro_name(void *user, const char *name)
{
    return macro_find((macro_table_t *)user, name) != NULL;
}

static macro_def_t *asm_find_macro_suffixed(macro_table_t *mt, const char *mnem)
{
    if (!mt || !mnem) return NULL;
    macro_def_t *m = macro_find(mt, mnem);
    if (m) return m;
    const char *dot = strchr(mnem, '.');
    if (!dot) return NULL;
    char base[64];
    size_t n = (size_t)(dot - mnem);
    if (n == 0 || n >= sizeof(base)) return NULL;
    memcpy(base, mnem, n);
    base[n] = '\0';
    m = macro_find(mt, base);
    return (m && macro_has_suffix_param(m)) ? m : NULL;
}

/* Ledger ASM-28.  This list is now EMPTY, and the function is kept only so
 * the two escape hatches below stay documented and greppable.
 *
 * It existed because ORCA source that redefines a directive as a macro hit
 * gaps in the macro engine, and pinning the name to the built-in was safer
 * than expanding a macro the engine could not evaluate.  The last four --
 * EQUSECT / ENDSECT / EQUORG / EQUDS -- came off on 2026-08-30, once the
 * three defects behind them were fixed: a suffixed macro was never matched
 * at the override site (so `EQUDS.W` silently ran the BUILT-IN while bare
 * `EQUDS` ran the macro, giving the two separate counters), a prototype
 * carrying both a label and a suffix bound its parameters in the wrong
 * order (so `&count` was bound to nothing), and `&I2S` ignored its length
 * and radix arguments (so `&CONCAT('$',&TRIM(&I2S(&EQUSECTPC,6,1)))` built
 * `$14749549` out of $E10F6D -- the decimal digits re-read as hex).
 *
 * Which names a macro may replace at all depends on the dialect (ledger
 * ASM-188, asm_orca_directive below).
 */
static bool asm_directive_macro_engine_gap(const char *m)
{
    (void)m;
    return false;
}

/* Ledger ASM-188.  ORCA/M looks for a macro only when "an unidentified
 * operation code is encountered" (ORCA/M 2.0 Assembler Reference, chapter 20,
 * p. 334): one of its own directives is never replaced by a macro.  These are
 * the 70 directives of chapters 19 and 20 (pp. 318-354), the table in
 * docs/reference/ASM_DIALECTS.md.  A name asmiigs knows from another dialect
 * (`LONG`, `EQUDS`, ...) is unidentified to ORCA/M, so a macro of that name
 * still wins in an ORCA file.  MPW IIGS lets a macro replace a directive: the
 * 6.0.1 sources depend on it (ASM-25: the toolbox corpus assembles 126/128
 * with the override, 97/128 without). */
static bool asm_orca_directive(const char *m)
{
    static const char *const orca[] = {
        "ABSADDR", "ALIGN", "ANOP", "APPEND", "CASE", "CODECHK", "COPY", "DATA",
        "DATACHK", "DC", "DIRECT", "DS", "DYNCHK", "EJECT", "END", "ENTRY", "EQU",
        "ERR", "EXPAND", "GEQU", "IEEE", "INSTIME", "KEEP", "KIND", "LIST",
        "LONGA", "LONGI", "MEM", "MERR", "MSB", "NUMSEX", "OBJ", "OBJCASE",
        "OBJEND", "ORG", "PRINTER", "PRIVATE", "PRIVDATA", "RENAME", "SETCOM",
        "START", "SYMBOL", "65816", "65C02", "TITLE", "USING",
        "ACTR", "AGO", "AIF", "AINPUT", "AMID", "ASEARCH", "GBLA", "GBLB", "GBLC",
        "GEN", "LCLA", "LCLB", "LCLC", "MACRO", "MCOPY", "MDROP", "MEND", "MEXIT",
        "MLOAD", "MNOTE", "SETA", "SETB", "SETC", "TRACE",
        NULL
    };
    for (int i = 0; orca[i]; i++)
        if (strcasecmp_portable(m, orca[i]) == 0)
            return true;
    return false;
}

static bool asm_directive_is_structural(const char *m)
{
    static const char *const reserved[] = {
        "MACRO", "MAC", "MEND", "MEXIT", "ENDM", "_MACRO_ARGS",
        "IF", "IFDEF", "IFNDEF", "ELSE", "ELSEIF", "ENDIF", "FI",
        "WHILE", "ENDWHILE", "ENDW", "AIF", "AGO", "AMID", "ANOP",
        "INCLUDE", "PUT", "COPY", "MCOPY", "USE", "APPEND", "LOAD",
        "START", "PROC", "FUNC", "DATA", "PRIVATE", "PRIVDATA", "ENDP",
        "RECORD", "REC", "ENDR", "END",
        NULL
    };
    for (int i = 0; reserved[i]; i++)
        if (strcasecmp_portable(m, reserved[i]) == 0)
            return true;
    return false;
}

/* SET/SETA/SETB/SETC name an assembler VARIABLE (re-assignable; macros use
 * `DummyPC SET ...` internally - the DSECT/LONG macros of sf.asm), not a label,
 * so they never end an @ scope.  EQU/GEQU/= and the EQUDS family define
 * constants/labels and do. */
static bool asm_is_set_directive(const char *m)
{
    return m && (strcasecmp_portable(m, "SET") == 0 ||
                 strcasecmp_portable(m, "SETA") == 0 ||
                 strcasecmp_portable(m, "SETB") == 0 ||
                 strcasecmp_portable(m, "SETC") == 0);
}

/* Value directives name a constant. They must not open an @-local scope.
 * See the call in process_line (GSOS61-34). */
static bool asm_value_directive(const char *m)
{
    static const char *const names[] = {
        "EQU", "=", "SET", "SETA", "SETC", "SETB",
        "GEQU", "GLOBALEQU", "GEQUATE",
        "EQUDS", "EQUDS.B", "EQUDS.W", "EQUDS.A", "EQUDS.L",
        "EQUSECT", "EQUORG",
        NULL
    };
    if (!m) return false;
    for (int i = 0; names[i]; i++)
        if (strcasecmp_portable(m, names[i]) == 0)
            return true;
    return false;
}

bool macro_is_orca_style(macro_def_t *m);
void macro_set_pipe_binding(macro_def_t *m, int binding);   /* ASM-178 */
int macro_get_pipe_binding(macro_def_t *m);
static int expr_dialect_state(void);                               /* ASM-180 */
static void expr_dialect_restore(int st);
static void expr_dialect_apply(asm_context_t *ctx, int st);
bool macro_param_is_list(macro_def_t *m, int idx);
const char* macro_get_suffix_param(macro_def_t *m);
void macro_set_suffix_param(macro_def_t *m, const char *param_name);
void macro_table_set_symbol_lookup(macro_table_t *mt,
                                   bool (*lookup)(void*, const char*, int64_t*),
                                   void *user_data);

/* Directives (from directives.c) */
int process_directive(codegen_t *gen, const parsed_line_t *line);

/* E-INGEST read-only dialect pre-scan of the just-pushed top-of-filestack file
 * (defined below; forward-declared so the INCLUDE/COPY push site can call it). */
static void ingest_prescan_top(asm_context_t *ctx);

/* C-TOOL: process_line + a re-emit thunk so a desugaring directive (e.g. _TOOL)
 * can route a synthetic source line back through the SAME assembly path the
 * macro expander uses — making the bytes identical to a hand-written line by
 * construction. */
static int process_line(asm_context_t *ctx, const char *line);
static int process_line_reemit(asm_context_t *ctx, const char *line);   /* ASM-204 */
static int asm_reemit_line_thunk(void *reemit_ctx, const char *line) {
    return process_line_reemit((asm_context_t *)reemit_ctx, line);
}

/*===========================================================================
 * Assembler Context Structure
 *===========================================================================*/

/* Ledger ASM-202: an ORCA/M macro library named by MCOPY or MLOAD.  Its id is
 * its index + 1.  The file is read once, the first time it is named. */
typedef struct {
    char *name;
    bool  read;      /* the file has been read (or found missing) */
    bool  missing;   /* it could not be opened */
} asm_mlib_t;

/* Ledger ASM-201: one located error site (see report_error_at). */
typedef struct asm_err_site {
    char    *key;
    uint32_t walk;      /* the walk the hit count below belongs to */
    int      hits;      /* occurrences in that walk so far */
    int      printed;   /* occurrences printed, over all walks */
    int      p1;        /* occurrences counted on pass 1 */
} asm_err_site_t;

struct asm_context_s {
    asm_options_t   options;
    unsigned macro_argument_depth; /* Driver expansion frames for _MACRO_ARGS. */

    /* Components */
    symbol_table_t *symbols;
    omf_file_t     *omf;
    omf_segment_t  *current_seg;
    codegen_t       codegen;
    file_stack_t   *files;
    macro_table_t  *macros;
    listing_t      *listing;

    /* State */
    int             pass;
    int             error_count;
    /* Ledger ASM-201: one record per located error site, so a site reached on
     * pass 1, a settle walk and the final pass prints once and counts once. */
    struct asm_err_site *err_sites;
    int             err_site_n, err_site_cap;
    bool            asm43_adjusted;   /* ASM-43 discounted provisional pass-1 errors */
    /* Ledger ASM-43.  Errors raised by the end-of-file structural checks in
     * PASS 1 -- unterminated IF/WHILE/PHASE/MACRO -- are not layout-dependent
     * and a pass-2-shaped settle walk cannot re-raise them: by then the macro
     * IS defined and `defining_macro` is false, so the walk sees a clean EOF.
     * They are therefore the floor below which the settle walk's error count
     * may not supersede pass 1.  Without this, `MACRO` with no `MEND` exited
     * 0 again -- the exact defect ASM-11 closed.
     */
    int             eof_structural_errors;
    int             warning_count;
    bool            mnote_reported;   /* ASM-196: the MERR check ran */
    bool            mnote_exceeded;   /* ASM-196: exit 1, object still written */
    int             line_count;
    bool            end_seen;

    /* Conditional assembly - state stack for proper IF/ELSEIF/ELSE tracking */
    #define MAX_IF_DEPTH 32
    struct {
        bool condition;       /* Was IF condition true? */
        bool in_else;         /* Are we in ELSE branch? */
        bool taken;           /* Was any branch taken yet? */
    } if_stack[MAX_IF_DEPTH];
    int             if_depth;

    /* ORCA open-code AIF/AGO branch.  Unlike block IF, these directives jump
     * to a source label which is a preprocessor target, not a machine symbol.
     * The interface corpus commonly reuses `.past` for a sequence of guarded
     * GEQUs, so allowing those targets into symtab creates bogus MULTIDEFs. */
    bool            open_aif_active;
    bool            open_aif_skipping;
    char            open_aif_target[96];
    /* ASM-191: where the pending branch was taken, for a located error. */
    char            open_aif_file[260];
    int             open_aif_line;
    bool            open_aif_mpw;          /* an MPW GOTO: forward only */
    unsigned long   open_aif_backjumps;    /* ORCA backward branches this walk */
    uint8_t        *open_aif_decisions; /* 0 unknown, 1 not-taken, 2 taken */
    int             load_depth[8];      /* ASM-149: file-stack depths of LOAD-mapped files */
    int             load_count;
    size_t          open_aif_decisions_cap;

    /* Macro definition state */
    macro_def_t    *defining_macro;
    bool            macro_name_pending;  /* Waiting for macro name on next line */
    bool            orca_open_line;      /* ASM-237: the line comes from the source, not a macro */
    char            macro_params[256];   /* Pending macro parameters */
    bool            skip_macro_body;     /* Skip macro body on pass 2 */

    /* Ledger ASM-202: ORCA/M macro libraries (ORCA/M 2.0 pp. 351-352).
     * mlib_slot is ORCA's MLIB (four slots; MCOPY takes the highest free one),
     * mlib_in_mem its MIN (the library in the macro buffer). */
    asm_mlib_t     *mlib_reg;
    int             mlib_reg_n, mlib_reg_cap;
    int             mlib_slot[4];        /* library id per slot, 0 = free */
    int             mlib_in_mem;         /* 0 = none */
    int             mlib_reading;        /* library whose file is being read, 0 = none */
    int             mlib_read_depth;     /* filestack depth of that file */
    bool            terminal_error;      /* an ORCA/M terminal error: stop the walk */
    /* Ledger ASM-204: the label the current line defined, for `L:label`. */
    char            attr_label[64];
    uint32_t        attr_value;          /* its value (every alias's)        */
    uint32_t        attr_pc;             /* PC when it was defined           */
    uint32_t        attr_lines;          /* process_line calls (nesting)     */
    bool            attr_reemit;         /* the next line is a re-emitted part */
    /* Ledger ASM-227: the definition record this line keeps in an ORCA object
     * (Asm65816 2.1.0 FKeep SKLDF), written once the line's bytes are known. */
    bool            kd_on;
    uint8_t         kd_op;
    char            kd_type;
    char            kd_name[256];
    uint32_t        kd_pos;              /* body offset at the line's start */
    uint32_t        kd_pc;               /* PC at the line's start */
    uint32_t        kd_seq;
    size_t          kd_idx;              /* records the line itself writes go after it */
    omf_segment_t  *kd_seg;

    /* WHILE/ENDWHILE structured loop */
    #define MAX_WHILE_DEPTH 16
    #define MAX_WHILE_BODY_LINES 1024
    struct {
        char condition[256];       /* Condition expression for re-evaluation */
        char **body;               /* Array of loop body lines */
        int body_count;            /* Number of lines in body */
        int body_capacity;         /* Capacity of body array */
        bool collecting;           /* Currently collecting body lines? */
        bool skipping;             /* Skipping body (condition false)? */
        int nested_while_count;    /* Track nested WHILE for skipping */
        int repeat_count;          /* >0 = counted REPEAT/REPT frame (ASM-24) */
        bool is_repeat;            /* frame opened by REPEAT/REPT/TIMES (ASM-24) */
    } while_stack[MAX_WHILE_DEPTH];
    int             while_depth;

    /* WHILE replay state */
    char          **while_replay;          /* Lines being replayed */
    int             while_replay_count;    /* Number of lines to replay */
    int             while_replay_index;    /* Current replay position */
    char            while_replay_cond[256]; /* Condition for replay loop */

    /* CREF symbol cross-reference (--cref) */
    listing_cref_ref_t *cref_refs;
    int             cref_count;
    int             cref_capacity;

    /* E-INGEST: read-only dialect auto-detect pre-pass state.
     *  - quirks  : the per-file resolved per-quirk toggle block (cc65 model);
     *              default MPW so consumed-only-where-wired => byte-identical.
     *  - manifest: the per-file ingest manifest accumulated in pass 1 and
     *              written out by --ingest-report. INERT w.r.t. emitted bytes. */
    ingest_quirks_t   quirks;
    ingest_manifest_t manifest;
    /* Ledger ASM-178: the expression dialect of each open source file (index = filestack depth): 1 ORCA/APW
     * (`|` is a shift), 0 MPW IIGS (`|` is a bitwise OR).  Used when options.expr_dialect_auto. */
    int               expr_dialect[34];
    char              expr_dialect_file[34][512];
    int               expr_dialect_depth;
};

/*===========================================================================
 * CREF Reference Recording Callback
 *===========================================================================*/

static void cref_record_ref(void *user, const char *sym_name,
                            const char *file, int line) {
    asm_context_t *ctx = (asm_context_t *)user;
    if (!ctx || !sym_name || !file) return;

    /* Grow array if needed */
    if (ctx->cref_count >= ctx->cref_capacity) {
        int new_cap = ctx->cref_capacity ? ctx->cref_capacity * 2 : 256;
        void *p = realloc(ctx->cref_refs, new_cap * sizeof(ctx->cref_refs[0]));
        if (!p) return;
        ctx->cref_refs = p;
        ctx->cref_capacity = new_cap;
    }

    /* Store reference */
    strncpy(ctx->cref_refs[ctx->cref_count].sym_name, sym_name, 63);
    ctx->cref_refs[ctx->cref_count].sym_name[63] = '\0';
    strncpy(ctx->cref_refs[ctx->cref_count].file, file, 63);
    ctx->cref_refs[ctx->cref_count].file[63] = '\0';
    ctx->cref_refs[ctx->cref_count].line = line;
    ctx->cref_count++;
}

/*===========================================================================
 * Symbol Lookup Callback for Macro Preprocessor
 *===========================================================================*/

/* Ledger ASM-145.  An MPW open-code IF may use the macro language's
 * functions (AppleShare Equates.aii `if &trim(&type('AFPnew')) =
 * 'UNDEFINED' then`).  Only a known function name directly followed by `(`
 * selects this path, so an ORCA operand is never re-read.  Returns true when
 * the condition was taken here, with its truth in *out.
 *
 * The answer is frozen at pass 1, as MPW's macro language runs once: in
 * pass 2 `&type('AFPnew')` would see pass 1's own definition, the guard
 * would flip, pass 2 would assemble fewer lines than pass 1, and every
 * statement-indexed record after it (local @label scopes) would drift --
 * AppleShare Create.aii's `@ok_aux` went external.  Same store as ORCA's
 * open-code `AIF C:name`, which asks the same is-it-defined question. */
static bool remember_open_aif_decision(asm_context_t *ctx, bool pass1_taken,
                                       bool record_during_layout);
static void report_error(asm_context_t *ctx, const char *msg);
static bool open_code_amp_condition(asm_context_t *ctx, const char *cond, bool *out) {
    static const char *const fns[] = { "TYPE", "TRIM", "GETENV", "EVAL", "LEN",
                                       "CONCAT", "UC", "LC", "UPCASE", "SUBSTR",
                                       "SETTING", "I2S", "STR", "NBR", "CHR",
                                       "FINDSYM", "ENTERSYM", "DELSYMTBL",
                                       NULL };   /* ASM-248/249 */
    bool hit = false;
    for (const char *q = cond; q && *q && !hit; q++) {
        if (*q != '&') continue;
        if (strncasecmp(q + 1, "NEWSYMTBL", 9) == 0) hit = true;   /* ASM-249: no ( */
        for (int i = 0; fns[i] && !hit; i++) {
            size_t n = strlen(fns[i]);
            if (strncasecmp(q + 1, fns[i], n) == 0 && q[1 + n] == '(') hit = true;
        }
    }
    if (!hit || !ctx || !ctx->macros) return false;
    macro_preproc_ctx_t *pp = (macro_preproc_ctx_t *)macro_table_get_preproc(ctx->macros);
    if (!pp) return false;
    /* ASM-249: a refusal inside the condition is an error, not a false. */
    unsigned seq0 = macro_preproc_error_seq(pp);
    char *sub = macro_preproc_substitute_vars(pp, cond);
    bool v = macro_preproc_eval_condition(pp, sub ? sub : cond);
    free(sub);
    if (macro_preproc_error_seq(pp) != seq0 && macro_preproc_get_error(pp))
        report_error(ctx, macro_preproc_get_error(pp));
    *out = remember_open_aif_decision(ctx, v, false);
    return true;
}

/* Ledger ASM-149.  MPW's LOAD reads a symbol file; asmiigs re-assembles the
 * source that dumped it (LOAD 'equates.dump' -> equates.aii).  That source
 * ends with END, and END closes the current segment: everything the loading
 * file assembled afterwards had no segment and vanished.  AppleShare's
 * Data.aii (`load 'equates.dump'`, then `mydata record export / ds tdata`)
 * produced an empty object where Apple's FST holds 1,868 bytes of data.
 * END inside a LOAD-mapped file now ends that file only. */
static bool asm_end_of_loaded_file(asm_context_t *ctx) {
    int depth = filestack_depth(ctx->files);
    while (ctx->load_count > 0 && ctx->load_depth[ctx->load_count - 1] > depth)
        ctx->load_count--;
    if (ctx->load_count > 0 && ctx->load_depth[ctx->load_count - 1] == depth) {
        ctx->load_count--;
        filestack_end_top(ctx->files);
        return true;
    }
    return false;
}

/* Ledger ASM-242.  LOAD is a read: asmiigs re-assembles the source that made
 * the dump (ASM-149), and that source ends with the DUMP that wrote it --
 * Apple's GenerateDump is `DUMP 'Include.Symbols'`.  Run there, the DUMP wrote
 * a six-byte stand-in over the very file the LOAD named (TextEdit's 152,576-byte
 * Include.Symbols in the GS/OS 6.0.1 tree).  No DUMP runs while a LOAD-mapped
 * file is on the file stack.  Entries deeper than the stack are files that
 * ended at EOF and are dropped here and on every line read. */
static void asm_prune_loaded_files(asm_context_t *ctx) {
    int depth = filestack_depth(ctx->files);
    while (ctx->load_count > 0 && ctx->load_depth[ctx->load_count - 1] > depth)
        ctx->load_count--;
}

static bool asm_in_loaded_file(asm_context_t *ctx) {
    asm_prune_loaded_files(ctx);
    return ctx->load_count > 0;
}

/* Ledger ASM-248/249.  The Assembler's tables for &FINDSYM and &ENTERSYM
 * (MPW 3.0 Assembler Reference pp. 155-156, 171; p. 16 for scope).
 *
 * &SYSGLOBAL is the file-level table: the bare name, not a module's local
 * (p. 16: a definition inside a code or data module is local to it; asmiigs
 * keeps a PROC-local EQU's bare spelling only as a compatibility fallback,
 * SYMF_PROC_LOCAL).  &SYSLOCAL is the current PROC's table, its per-PROC key;
 * the manual allows it only inside a code or data module.
 *
 * Case: the name keeps its case (p. 156).  Under CASE OFF the Assembler enters
 * its symbols in upper case, so a name with a lower-case letter is not found
 * (p. 156's example); CASE OBJECT is the same within an assembly (p. 98).
 * &SYSFLAGS: 0 EQU, 1 SET, 2 any other symbol; &SYSVALUE the equated value for
 * 0 and 1, else 0 (p. 156).
 *
 * Refused (the manual does not fix the answer; inference_only): &SYSLOCAL
 * inside a RECORD; an EQU whose value is relocatable leaves &SYSVALUE
 * undetermined (query returns 2); &ENTERSYM of a lower-case name under CASE
 * OFF/OBJECT, over a symbol that is not an EQU or SET (a label, an import), or
 * over the bare fallback of a module-local EQU. */
static const char *asm_symtab_key(asm_context_t *a, int table, const char *name,
                                  char *key, size_t keysz, char *err, size_t errsz) {
    const codegen_t *gen = &a->codegen;
    if (table == 0) return name;
    if (!gen->in_proc || gen->segment == 0) {
        snprintf(err, errsz, "&SYSLOCAL outside a code module (MPW 3.0 pp. 155-156, 171: "
                 "only inside a code or data module; ledger ASM-249)");
        return NULL;
    }
    if (gen->in_record) {
        snprintf(err, errsz, "&SYSLOCAL inside a RECORD: its local table is not "
                 "modelled (ledger ASM-249, inference_only)");
        return NULL;
    }
    return symscope_make_key((symscope_t *)gen->symscope, name, SYMSCOPE_OUTER,
                             (uint16_t)gen->segment, gen->proc_scope_id, key, keysz);
}

static bool asm_symtab_case_hides(asm_context_t *a, const char *name) {
    if (a->symbols->case_sensitive) return false;
    for (const char *c = name; *c; c++)
        if (islower((unsigned char)*c)) return true;
    return false;
}

static int asm_symtab_query(void *user, int table, const char *name, int64_t *value_out,
                            int *flags_out, char *err, size_t errsz) {
    asm_context_t *a = (asm_context_t *)user;
    char key[160];
    const char *k = asm_symtab_key(a, table, name, key, sizeof(key), err, errsz);
    if (!k) return -1;
    if (asm_symtab_case_hides(a, name)) return 0;
    symbol_t *s = symtab_lookup(a->symbols, k);
    if (!s || (s->flags & SYMF_FORWARD)) return 0;
    if (table == 0 && (s->flags & SYMF_PROC_LOCAL) && !(s->flags & SYMF_EXPORTED))
        return 0;
    if (s->type == SYM_EQUATE || s->type == SYM_SET) {
        *flags_out = s->type == SYM_SET ? 1 : 0;
        *value_out = (int64_t)(int32_t)s->value;
        return (s->flags & SYMF_ABSOLUTE) ? 1 : 2;
    }
    *flags_out = 2;
    *value_out = 0;
    return 1;
}

static int asm_symtab_enter(void *user, int table, const char *name, int64_t value,
                            int flags, char *err, size_t errsz) {
    asm_context_t *a = (asm_context_t *)user;
    char key[160];
    const char *k = asm_symtab_key(a, table, name, key, sizeof(key), err, errsz);
    if (!k) return -1;
    if (asm_symtab_case_hides(a, name)) {
        snprintf(err, errsz, "'%s' has lower case under CASE OFF/OBJECT: how the "
                 "Assembler stores it is not stated (ledger ASM-249, inference_only)", name);
        return -1;
    }
    symbol_type_t ty = flags ? SYM_SET : SYM_EQUATE;
    symbol_t *s = symtab_lookup(a->symbols, k);
    if (s && !(s->flags & SYMF_FORWARD)) {
        if (table == 0 && (s->flags & SYMF_PROC_LOCAL) && !(s->flags & SYMF_EXPORTED)) {
            snprintf(err, errsz, "'%s' is a module's local EQU; entering a global of the "
                     "same name is not modelled (ledger ASM-249, inference_only)", name);
            return -1;
        }
        if (s->type != SYM_EQUATE && s->type != SYM_SET) {
            snprintf(err, errsz, "'%s' is not an EQU or SET symbol; what overwriting it does "
                     "to the code is not stated (ledger ASM-249, inference_only)", name);
            return -1;
        }
        /* p. 155: "the existing information is overwritten". */
        s->value = (uint32_t)value;
        s->type = ty;
        s->flags |= SYMF_ABSOLUTE | SYMF_DEFINED;
        return 1;
    }
    s = symtab_define(a->symbols, k, (uint32_t)value, ty, SYMF_ABSOLUTE);
    if (!s) {
        snprintf(err, errsz, "could not enter '%s'", name);
        return -1;
    }
    return 1;
}

static bool symtab_lookup_callback(void *user_data, const char *name, int64_t *value_out) {
    asm_context_t *actx = (asm_context_t *)user_data;
    if (!actx || !name) return false;

    /* Ledger ASM-28.  `*` is the assembly-time program counter, and the macro
     * preprocessor's expression evaluator had no notion of it -- `*` was only
     * ever multiplication.  MPW's preprocessor runs interleaved with assembly,
     * so `&PCadrs SETA *-Rel~Org+Bnk~Org` is ordinary arithmetic there; ours
     * evaluated it as 0, which is why `FillTo` emitted nothing.
     *
     * asmiigs also expands macros during assembly (this very callback is wired
     * to the LIVE symbol table), so the PC is available -- it just was not being
     * offered.  The user_data is now the assembler context rather than the bare
     * symbol table, so both are reachable. */
    if (name[0] == '*' && name[1] == '\0') {
        *value_out = (int64_t)codegen_logical_pc(&actx->codegen);
        return true;
    }

    /* GSOS61-35.  MPW's S: operator reads an assembler setting.  M16.Util2
     * writes it as the bare name S:LONGA, and pushword's immediate path is
     * `("#" = "#") .AND. (S:LONGA)`.  A constant 1 would PEA under LONGA OFF
     * too, where the macro's other path is the 8-bit LDA/PHA.  Emulation
     * forces 8-bit the same way instruction sizing does. */
    if (strncasecmp(name, "S:", 2) == 0) {
        const char *setting = name + 2;
        const cpu_state_t *cpu = &actx->codegen.cpu_state;
        if (strcasecmp(setting, "LONGA") == 0)
            *value_out = (cpu->m_flag || cpu->e_flag) ? 0 : 1;
        else if (strcasecmp(setting, "LONGI") == 0)
            *value_out = (cpu->x_flag || cpu->e_flag) ? 0 : 1;
        else if (strcasecmp(setting, "STRING") == 0)   /* ASM-106: 0 ASIS 1 PASCAL 2 C 3 GS */
            *value_out = actx->codegen.string_format;
        else if (strcasecmp(setting, "MSB") == 0)      /* ASM-174: 1 ON, 0 OFF */
            *value_out = actx->codegen.msb_on ? 1 : 0;
        else
            *value_out = 0;
        return true;
    }

    /* Ledger ASM-145.  T:name is &TYPE's query: 0 undefined (no symbol, or
     * only a forward reference), 1 EQU, 2 SET, 3 CODE, 4 DATA, 5 EXTERN. */
    if (strncasecmp(name, "T:", 2) == 0) {
        symbol_t *ts = symtab_lookup(actx->symbols, name + 2);
        int64_t k = 0;
        if (ts && !(ts->flags & SYMF_FORWARD)) {
            if (ts->type == SYM_EXTERNAL) k = 5;
            else if (ts->type == SYM_SET) k = 2;
            else if (ts->type == SYM_EQUATE) k = 1;
            else k = (ts->flags & SYMF_DATA) ? 4 : 3;
        }
        *value_out = k;
        return true;
    }

    symbol_table_t *symbols = actx->symbols;

    /* Ledger ASM-104.  A label inside a PROC is stored under a scope key, so
     * the unscoped lookup missed it and the macro preprocessor read 0:
     * FillTo's `&PCadrs SETA *-Rel~Org+Bnk~Org` (GSFirmware) went negative
     * and padded nothing.  Walk the same ladder an operand uses.
     *
     * Ledger ASM-119.  The ladder comes FIRST, with the per-PROC rung the
     * directive evaluator (DC, EQU) uses.  Apple.Midi defines s_argsize in
     * Init (10) and again in Shutdown (4).  The unscoped lookup, and the
     * ladder without proc_local_ref, found Init's, so Shutdown's
     * `PopArgs1 s_argsize` (&Eval) dropped 10 bytes where Apple's APPLE.MIDI
     * drops 4, while an operand read 4. */
    const codegen_t *gen = &actx->codegen;
    expr_context_t ectx = {
        .symbols = symbols,
        .pc = codegen_logical_pc(&actx->codegen),
        .segment = gen->segment,
        .outer_label_id = gen->outer_label_id,
        .proc_scope_id = gen->proc_scope_id,
        .proc_local_ref = true,
        .pass1 = (gen->pass == 1),
        .local_proc_scope = true,
        .symscope = gen->symscope,
    };
    /* Ledger ASM-206: ORCA/M `C:name` / `L:name` in a macro's AIF or SETA
     * (pp. 343-344), through the operand's ladder and length table. */
    if (expr_get_orca_ops() && name[0] && name[1] == ':' && name[2] &&
        (name[0] == 'C' || name[0] == 'c' || name[0] == 'L' || name[0] == 'l')) {
        int64_t av = 0;
        if (!expr_attr_query(name[0], name + 2, &ectx, &av)) return false;
        *value_out = av;
        return true;
    }
    /* Ledger ASM-232.  In an ORCA file an external label's value in a
     * macro-time expression is $8000 (Asm65816 FEval SUSTN), as is an
     * undefined one (macro_preproc parse_atom). */
    if (expr_get_orca_ops()) {
        symbol_t *xs = symtab_lookup(symbols, name);
        if (xs && xs->type == SYM_EXTERNAL) {
            *value_out = 0x8000;
            return true;
        }
    }
    resolve_result_t rr;
    if (resolve_symbol_instance(&ectx, name, RESOLVE_LADDER_FULL, &rr)) {
        *value_out = (int64_t)rr.value;
        return true;
    }
    symbol_t *sym = symtab_lookup(symbols, name);
    if (sym && (sym->flags & SYMF_DEFINED)) {
        *value_out = (int64_t)sym->value;
        return true;
    }
    return false;
}

/*===========================================================================
 * Context Creation/Destruction
 *===========================================================================*/

/* Ledger ASM-194: defined with the MULTIDEF scan below. */
static void asm_redef_hook(void *user, const symbol_t *first, const char *name,
                           const char *file, uint32_t line, uint32_t value, int kind);

asm_context_t* asm_create(const asm_options_t *options) {
    if (!options || !options->input_file) {
        set_error("No input file specified");
        return NULL;
    }

    asm_context_t *ctx = (asm_context_t*)alloc_zero(sizeof(asm_context_t));
    if (!ctx) return NULL;
    expr_attr_reset();   /* ASM-204: label lengths belong to one assembly */

    /* Copy options */
    ctx->options = *options;

    /* Create symbol table */
    ctx->symbols = symtab_create(0, options->case_sensitive);
    symtab_set_redef_hook(ctx->symbols, asm_redef_hook, ctx);   /* ASM-194 */
    if (!ctx->symbols) goto fail;

    /* Create OMF file */
    ctx->omf = omf_file_create();
    if (!ctx->omf) goto fail;

    /* Create default segment */
    ctx->current_seg = omf_add_segment(ctx->omf, "~MAIN", OMF_KIND_CODE);
    if (!ctx->current_seg) goto fail;
    /* Ledger ASM-103: code no PROC or SEG names goes to the load segment
     * `main`, as MPW AsmIIGS names it. */
    snprintf(ctx->current_seg->load_name, sizeof(ctx->current_seg->load_name), "%s", "main");
    ctx->current_seg->load_name_len = 4;

    /* Initialize code generator */
    codegen_init(&ctx->codegen, ctx->symbols, ctx->current_seg);
    ctx->codegen.out_omf = ctx->omf;  /* Set OMF file for multi-segment support */
    ctx->codegen.segment = ctx->current_seg->seg_num;  /* Track segment number */

    /* Pre-define symbols from -D flags */
    for (int i = 0; i < options->define_count; i++) {
        char name[128];
        uint32_t value = 1;  /* Default value if no =VALUE */
        const char *eq = strchr(options->defines[i], '=');
        if (eq) {
            size_t nlen = (size_t)(eq - options->defines[i]);
            if (nlen >= sizeof(name)) nlen = sizeof(name) - 1;
            memcpy(name, options->defines[i], nlen);
            name[nlen] = '\0';
            value = (uint32_t)strtol(eq + 1, NULL, 0);
        } else {
            strncpy(name, options->defines[i], sizeof(name) - 1);
            name[sizeof(name) - 1] = '\0';
        }
        /* Ledger ASM-134.  A -D value is a constant.  Without SYMF_ABSOLUTE the
         * relocation-base count (ASM-73/74) took it for an address: NetBoot's
         * `-d P8Size=... -d LogonSize=...` made reloc.aii's `TotalSize equ
         * P8Size+LogonSize` two bases, refused. */
        symtab_define(ctx->symbols, name, value, SYM_EQUATE, SYMF_ABSOLUTE);
    }

    /* Set initial CPU mode */
    if (options->start_native) {
        ctx->codegen.cpu_state.e_flag = false;
        ctx->codegen.cpu_state.m_flag = !options->start_long_a;
        ctx->codegen.cpu_state.x_flag = !options->start_long_i;
    }

    /* Set target CPU (from --cpu option) */
    if (options->cpu_target != 0) {
        codegen_set_cpu(&ctx->codegen, (cpu_target_t)options->cpu_target);
    }

    /* Enable peephole optimizer if requested */
    if (options->optimize) {
        peephole_init();
        ctx->codegen.peephole_enabled = true;
    }

    /* Set strict mode flags */
    ctx->codegen.no_branch_expand = options->no_branch_expand;
    ctx->codegen.ds_words = options->ds_words;
    ctx->codegen.print_nowarn_default = options->print_nowarn;   /* ASM-245 */
    ctx->codegen.print_nowarn = options->print_nowarn;
    ctx->codegen.mv_long_banks = options->mv_long_banks;
    ctx->codegen.relax_branches = options->relax_branches;

    /* E-INGEST: quirk block defaults to MPW (golden); the manifest is active
     * only when --ingest-report was given (INERT otherwise). --dialect-orca
     * pins the ORCA binding (master override). */
    ingest_quirks_init_mpw(&ctx->quirks);
    ingest_manifest_init(&ctx->manifest);
    ctx->manifest.active = (options->ingest_report != NULL);
    ctx->manifest.force_orca = options->dialect_orca;
    if (options->dialect_orca) {
        ingest_quirks_set_dialect(&ctx->quirks, true);
    }

    /* Mode switch warnings */
    ctx->codegen.warn_mode = options->warn_mode;
    ctx->codegen.strict_symbols = options->strict_symbols;

    /* F-FAILLOUD: strict-emit escalates silent-lossy emit paths to located
     * diagnostics + non-zero exit (master-plan F-FAILLOUD). Default OFF. */
    ctx->codegen.strict_emit = options->strict_emit;
    ctx->codegen.orca_object = options->dialect_orca;   /* ASM-216 */
    ctx->codegen.lint = options->lint;

    /* Create file stack */
    ctx->files = filestack_create();
    if (!ctx->files) goto fail;
    if (filestack_configure_macro_args(ctx->files, options->macro_args_specs,
                                      options->macro_args_count,
                                      options->dialect_orca ? 1 : -1) != 0) {
        fprintf(stderr, "Error: %s\n", get_error());
        goto fail;
    }

    /* Set include search paths */
    if (options->include_paths && options->include_path_count > 0) {
        filestack_set_include_paths(ctx->files, options->include_paths,
                                    options->include_path_count);
    }

    /* Create macro table */
    ctx->macros = macro_table_create();
    if (!ctx->macros) goto fail;
    macro_table_set_orca_arguments(ctx->macros, options->dialect_orca);
    macro_table_set_lib_rank(ctx->macros, asm_mlib_rank, ctx);   /* ASM-202 */

    /* Connect macro preprocessor to symbol table for SET variable lookup */
    /* ASM-28: pass the whole context so the callback can answer `*` too. */
    macro_table_set_symbol_lookup(ctx->macros, symtab_lookup_callback, ctx);
    macro_preproc_set_symtab_ops((macro_preproc_ctx_t *)macro_table_get_preproc(ctx->macros),
                                 asm_symtab_query, asm_symtab_enter, ctx);   /* ASM-249 */

    /* Expose the macro preprocessor to codegen so directive handlers can
     * sync MPW's &SysSeg / &SysMod predefined vars on SEG/PROC changes. */
    ctx->codegen.preproc_ctx = macro_table_get_preproc(ctx->macros);
    macro_preproc_set_orca_builtins((macro_preproc_ctx_t *)ctx->codegen.preproc_ctx,
                                    ctx->options.dialect_orca);   /* ASM-237 */

    /* C-TOOL: wire the re-emit callback so the _TOOL desugar can route its
     * generated pea/ldx/jsl/pla lines through process_line (byte-identical to
     * hand-written source by construction). The emit gate (--tool-emit /
     * ROSETTA_TOOL_EMIT, OR the --dialect-orca master group) is DEFAULT OFF. */
    ctx->codegen.reemit_line = asm_reemit_line_thunk;
    ctx->codegen.reemit_ctx  = ctx;
    ctx->codegen.tool_emit   = options->tool_emit;

    /* Create listing if requested */
    if (options->generate_listing && options->listing_file) {
        ctx->listing = listing_create(options->listing_file);
        if (ctx->listing && options->show_cycles) {
            listing_set_cycles(ctx->listing, true);
        }
    }

    return ctx;

fail:
    asm_free(ctx);
    return NULL;
}

void asm_free(asm_context_t *ctx) {
    if (ctx) {   /* ASM-201 */
        for (int i = 0; i < ctx->err_site_n; i++) free(ctx->err_sites[i].key);
        free(ctx->err_sites);
        for (int i = 0; i < ctx->mlib_reg_n; i++) free(ctx->mlib_reg[i].name);   /* ASM-202 */
        free(ctx->mlib_reg);
    }
    if (!ctx) return;

    /* Free WHILE loop body buffers */
    for (int i = 0; i < MAX_WHILE_DEPTH; i++) {
        if (ctx->while_stack[i].body) {
            for (int j = 0; j < ctx->while_stack[i].body_count; j++) {
                free(ctx->while_stack[i].body[j]);
            }
            free(ctx->while_stack[i].body);
        }
    }
    /* Free WHILE replay buffer */
    if (ctx->while_replay) {
        for (int i = 0; i < ctx->while_replay_count; i++) {
            free(ctx->while_replay[i]);
        }
        free(ctx->while_replay);
    }

    free(ctx->cref_refs);
    free(ctx->open_aif_decisions);
    free(ctx->codegen.skew_stmt_idx);   /* R9/R10 phase-skew set */
    rosetta_ext_free(&ctx->codegen.rosetta_ext);
    debug_info_free(&ctx->codegen);
    /* Free test capture state */
    free(ctx->codegen.test_buffer);
    {
        test_block_t *t = ctx->codegen.test_list;
        while (t) {
            test_block_t *next = t->next;
            free(t->code);
            free(t);
            t = next;
        }
    }
    /* CI sanitizers (LeakSanitizer): codegen's process-lifetime tables were
     * never released, so assembling the runtime libraries leaked -- the
     * branch-expansion site arrays and their target-name copies, the
     * per-segment previous-length table, and the scope-key serializer. */
    {
        codegen_t *gen = &ctx->codegen;
        for (size_t i = 0; gen->expanded_branch_target_names &&
                           i < gen->expanded_branch_count; i++)
            free(gen->expanded_branch_target_names[i]);
        free(gen->expanded_branch_pcs);
        free(gen->expanded_branch_segs);
        free(gen->expanded_branch_is_bra);
        free(gen->expanded_branch_target_names);
        free(gen->expanded_branch_tight);
        free(gen->expanded_branch_outer_id);
        free(gen->expanded_branch_case);
        free(gen->expanded_branch_proc_id);
        free(gen->seg_prev_len);
        /* ENTRY name table (codegen_add_entry_name) and its parallel arrays. */
        for (size_t i = 0; gen->entry_names && i < gen->entry_name_count; i++)
            free(gen->entry_names[i]);
        free(gen->entry_names);
        free(gen->entry_def_epoch);
        free(gen->entry_def_proc);
        free(gen->entry_provisional);
        free(gen->entry_orca);
        free(gen->entry_inproc);
        free(gen->symscope);
    }
    symtab_free(ctx->symbols);
    omf_file_free(ctx->omf);
    filestack_free(ctx->files);
    macro_table_free(ctx->macros);
    listing_free(ctx->listing);
    free(ctx);
}

/*===========================================================================
 * Error Handling
 *===========================================================================*/

/* Ledger ASM-201.  Every source walk -- pass 1, each ASM-43 settle walk, the
 * final pass -- re-assembles every line, and each one used to print the same
 * located error again: one bad line printed three times, and the summary said
 * "2 error(s)" (pass 1 plus the final pass; a walk's count is measured on its
 * own and then dropped).  A site is the file, line, column and message; the
 * k-th time a walk reaches it is the same error as the k-th time an earlier
 * walk did.  It prints the first time.  Counting is unchanged on pass 1 and in
 * the settle walks (ASM-43 measures them); on the final pass an occurrence
 * that pass 1 already counted is not counted again -- unless ASM-43 discounted
 * provisional pass-1 errors, in which case every final-pass occurrence counts
 * as before, so a real error can never go uncounted. */
static asm_err_site_t *asm_err_site(asm_context_t *ctx, const char *file, int line,
                                    int column, const char *msg) {
    char key[1024];
    snprintf(key, sizeof key, "%s\x1f%d\x1f%d\x1f%s", file ? file : "", line, column,
             msg ? msg : "");
    for (int i = 0; i < ctx->err_site_n; i++)
        if (strcmp(ctx->err_sites[i].key, key) == 0) return &ctx->err_sites[i];
    if (ctx->err_site_n == ctx->err_site_cap) {
        int cap = ctx->err_site_cap ? ctx->err_site_cap * 2 : 64;
        asm_err_site_t *n = realloc(ctx->err_sites, (size_t)cap * sizeof *n);
        if (!n) return NULL;
        ctx->err_sites = n;
        ctx->err_site_cap = cap;
    }
    asm_err_site_t *e = &ctx->err_sites[ctx->err_site_n];
    memset(e, 0, sizeof *e);
    e->key = strdup(key);
    if (!e->key) return NULL;
    e->walk = ctx->codegen.seg_walk_epoch - 1u;   /* not this walk yet */
    ctx->err_site_n++;
    return e;
}

static void report_error_at(asm_context_t *ctx, const char *msg, int column, const char *line_text) {
    const char *file = filestack_current_file(ctx->files);
    int line_num = filestack_current_line(ctx->files);
    asm_err_site_t *site = asm_err_site(ctx, file ? file : ctx->options.input_file,
                                        line_num, column, msg);
    bool show = true;
    if (!site) {
        ctx->error_count++;                       /* out of memory: old behaviour */
    } else {
        if (site->walk != ctx->codegen.seg_walk_epoch) {
            site->walk = ctx->codegen.seg_walk_epoch;
            site->hits = 0;
        }
        int k = ++site->hits;
        bool final_pass = ctx->pass >= 2 && !ctx->codegen.layout_only;
        if (ctx->pass == 1) {
            ctx->error_count++;
            if (k > site->p1) site->p1 = k;
        } else if (!final_pass || ctx->asm43_adjusted || k > site->p1) {
            ctx->error_count++;
        }
        if (k <= site->printed) show = false;
        else site->printed = k;
    }
    if (!show) {
        if (ctx->listing) listing_error(ctx->listing, line_num, msg);
        return;
    }

    if (column > 0) {
        fprintf(stderr, "%s:%d:%d: error: %s\n",
                file ? file : ctx->options.input_file,
                line_num, column, msg);

        /* Show the line and caret pointing to error */
        if (line_text && *line_text) {
            fprintf(stderr, "  %s\n", line_text);
            fprintf(stderr, "  ");
            for (int i = 1; i < column; i++) {
                fprintf(stderr, "%c", (line_text[i-1] == '\t') ? '\t' : ' ');
            }
            fprintf(stderr, "^\n");
        }
    } else {
        fprintf(stderr, "%s:%d: error: %s\n",
                file ? file : ctx->options.input_file,
                line_num, msg);
    }

    /* Print include stack trace for nested files */
    filestack_print_trace(ctx->files, stderr);

    if (ctx->listing) {
        listing_error(ctx->listing, line_num, msg);
    }
}

/* Ledger ASM-194: a redefinition, judged by the dialect of the file that
 * holds it.  ORCA/M 2.0 p. 472 (CPW p. E-2 for APW): "Duplicate Label [4]
 * ... Any use of the label will result in the first definition being used" --
 * an error, with or without the same value.  MPW 3.0 p. 68: an EQU "may not be
 * redefined in another EQU directive within its scope, with the one exception
 * that an EQU with the same value generates a warning"; p. 16, global
 * identifiers "must be unique", and a local one may be reused only in another
 * module; p. 105, the Assembler reports "as an error, any conflict".  The
 * first definition is kept in every case.  Reported once per site, on the
 * final emit pass (every pass reaches here). */
static const char *asm_redef_shown_name(const char *name) {
    const char *p = name;
    if (p[0] == '_' && p[1] == 's' && p[2] >= '0' && p[2] <= '9') {
        const char *q = p + 2;
        while (*q >= '0' && *q <= '9') q++;
        if (*q == '_') {
            p = q + 1;
            if (p[0] == 'l' && p[1] >= '0' && p[1] <= '9') {
                q = p + 1;
                while (*q >= '0' && *q <= '9') q++;
                if (*q == '_') p = q + 1;
            }
        }
    }
    return *p ? p : name;
}

/* An EQU is re-evaluated on every pass, so a redefinition may be met more than
 * once: each is recorded once per site, with the dialect of the file holding
 * it, and all are reported when the final emit pass ends (asm_redef_report).
 * Only EQU-by-EQU redefinitions arrive here; a code label on either side still
 * gets lib65816's MULTIDEF warning (the code-label rule is staged). */
#define ASM_REDEF_MAX 256
typedef struct {
    char     shown[128];
    char     file[260];
    uint32_t line;
    char     first_file[260];
    unsigned first_line;
    int      kind;
    bool     orca;
    bool     nowarn;    /* ASM-245: PRINT NOWARN in force at the redefinition */
} asm_redef_event_t;
static asm_redef_event_t g_redef[ASM_REDEF_MAX];
static int  g_redef_n;
static int  g_redef_dropped;
static bool g_redef_reported;

static void asm_redef_hook(void *user, const symbol_t *first, const char *name,
                           const char *file, uint32_t line, uint32_t value, int kind) {
    (void)value;
    const char *f = file ? file : "";
    for (int i = 0; i < g_redef_n; i++)       /* one event per site: scoped aliases */
        if (g_redef[i].line == line && strcmp(g_redef[i].file, f) == 0) {
            if (kind == SYMTAB_REDEF_EQU_CONFLICT) g_redef[i].kind = kind;
            return;
        }
    if (g_redef_n >= ASM_REDEF_MAX) { g_redef_dropped++; return; }
    asm_redef_event_t *e = &g_redef[g_redef_n++];
    snprintf(e->shown, sizeof e->shown, "%s", asm_redef_shown_name(name));
    snprintf(e->file, sizeof e->file, "%s", f);
    e->line = line;
    snprintf(e->first_file, sizeof e->first_file, "%s",
             (first && first->file) ? first->file : "?");
    e->first_line = first ? (unsigned)first->line : 0u;
    e->kind = kind;
    e->orca = expr_get_orca_ops();
    e->nowarn = user && ((asm_context_t *)user)->codegen.print_nowarn;   /* ASM-245 */
}

static void asm_redef_report(asm_context_t *ctx) {
    if (g_redef_reported) return;
    g_redef_reported = true;
    for (int i = 0; i < g_redef_n; i++) {
        const asm_redef_event_t *e = &g_redef[i];
        if (e->orca) {
            ctx->error_count++;
            fprintf(stderr, "%s:%u: error: Duplicate Label '%s': first defined at %s:%u, "
                    "which is the definition used (ORCA/M 2.0 p. 472, error level 4)\n",
                    e->file, (unsigned)e->line, e->shown, e->first_file, e->first_line);
        } else if (e->kind == SYMTAB_REDEF_SAME_EQU) {
            ctx->warning_count++;
            if (!e->nowarn) fprintf(stderr, "%s:%u: warning: '%s' is redefined by an EQU of the same value "
                    "(first defined at %s:%u; MPW 3.0 p. 68)\n",
                    e->file, (unsigned)e->line, e->shown, e->first_file, e->first_line);
        } else {
            ctx->error_count++;
            fprintf(stderr, "%s:%u: error: EQU '%s' is already defined at %s:%u and may not be "
                    "redefined in its scope; the first definition is used (MPW 3.0 pp. 16, 68)\n",
                    e->file, (unsigned)e->line, e->shown, e->first_file, e->first_line);
        }
    }
    if (g_redef_dropped) {
        ctx->error_count++;
        fprintf(stderr, "error: %d further redefinition(s) not listed\n", g_redef_dropped);
    }
}

/* --strict-symbols MULTIDEF scan. Declared here so it can use report_error;
 * invoked once at end of assembly (see the call site for why this is a symbol
 * table scan rather than a stderr intercept). */
#define MULTIDEF_SEEN_MAX 128
typedef struct {
    asm_context_t *ctx;
    int   count;
    /* ONE REPORT PER NAME. A plain-label collision also carries per-segment
     * scoped aliases, and every one of them inherits SYMF_MULTIDEF -- so a
     * single source-level mistake was printing the identical error three times.
     * A diagnostic that repeats itself trains people to skim it. */
    const char *seen[MULTIDEF_SEEN_MAX];
    int   seen_n;
} multidef_scan_t;
static void report_error(asm_context_t *ctx, const char *msg);

static bool multidef_already_seen(multidef_scan_t *s, const char *name) {
    for (int i = 0; i < s->seen_n; i++) {
        if (s->seen[i] && strcmp(s->seen[i], name) == 0) return true;
    }
    if (s->seen_n < MULTIDEF_SEEN_MAX) s->seen[s->seen_n++] = name;
    return false;
}

static bool multidef_report_cb(symbol_t *sym, void *user_data) {
    multidef_scan_t *s = (multidef_scan_t *)user_data;
    /* SYMF_MULTIDEF_REAL, not SYMF_MULTIDEF. The latter is set on every benign
     * re-evaluation of an EQU across passes, and scanning for it reported
     * ~200 false "duplicate symbol" errors on a2engine -- a build that is
     * correct and whose 24 gates pass. The library already drew this
     * distinction for its warning text; the flag now exposes it. */
    if (sym && (sym->flags & SYMF_MULTIDEF_REAL)) {
        if (multidef_already_seen(s, sym->name ? sym->name : "?")) return true;
        char msg[320];
        snprintf(msg, sizeof msg,
                 "duplicate symbol '%s' (frozen at its first definition, %s:%u) "
                 "-- every later reference resolves to the wrong value "
                 "(--strict-symbols)",
                 sym->name ? sym->name : "?",
                 sym->file ? sym->file : "<unknown>",
                 (unsigned)sym->line);
        report_error(s->ctx, msg);
        s->count++;
    }
    return true;   /* keep going -- report ALL of them, not just the first */
}

static void report_error(asm_context_t *ctx, const char *msg) {
    report_error_at(ctx, msg, 0, NULL);
}

/*===========================================================================
 * Conditional Assembly Helper
 *===========================================================================*/

/* R10 phase-skew discriminator (NARROW).  An unresolved IF/ELSEIF condition is
 * a genuinely dangerous forward reference only when it is a BARE single symbol
 * — the classic "IF FEATURE" config-flag pattern, where the symbol is defined
 * later as a constant so the condition flips between passes and changes the
 * assembled-CODE set.  Everything else is intentionally exempt, because the real
 * MPW corpus uses unresolved conditions idiomatically:
 *   - "&TYPE('X')='UNDEFINED'" / other "&"-function / string-literal defined
 *     tests — never resolve in EITHER pass (no skew);
 *   - relational layout-overflow ASSERTIONS like "IF DummyPC>=$FE THEN AERROR"
 *     where the operand is a running location counter (legitimately pass-2-only)
 *     and the body emits no code — flagging these would reject valid corpus.
 * So we require a SINGLE bare identifier: an alpha/underscore-led token of
 * identifier chars only, with no operator, comparison, '&', or quote.  A pure
 * numeric literal ("IF 1") is already resolved and never reaches here. */
static bool expr_is_forward_symbol_ref(const char *text) {
    if (!text) return false;
    const char *p = text;
    while (*p == ' ' || *p == '\t') p++;
    if (!*p) return false;
    /* Must start with an identifier head. */
    if (!(asm_is_letter(*p) || *p == '_'))
        return false;
    const char *q = p;
    while (asm_is_letter(*q) ||
           (*q >= '0' && *q <= '9') || *q == '_' || *q == '.')
        q++;
    /* Trailing whitespace only -> a lone bare symbol; any operator / comparison
     * / function / string after it means it is NOT the bare-flag skew case. */
    while (*q == ' ' || *q == '\t') q++;
    if (*q != '\0') return false;
    return true;   /* a lone bare forward-referenced symbol */
}

static int asm_inline_goto(asm_context_t *ctx, const parsed_line_t *parsed,
                           const char *operand, size_t cond_len,
                           const char *after_goto);

/* Check if we should skip code based on IF stack state */
static bool should_skip_code(asm_context_t *ctx) {
    for (int i = 0; i < ctx->if_depth; i++) {
        if (ctx->if_stack[i].in_else) {
            /* In ELSE branch: skip if branch was already taken */
            if (ctx->if_stack[i].taken) return true;
        } else {
            /* In THEN branch: skip if condition was false */
            if (!ctx->if_stack[i].condition) return true;
        }
    }
    return false;
}

/* `record_during_layout` (ASM-33): whether the LAYOUT-SETTLE walks may update
 * the recorded decision.  AIF passes false -- its condition is "is this symbol
 * defined", which cannot change as branches relax, so pass 1 is the authority.
 * An inline `IF <size> GOTO` passes true: its condition is a SIZE assertion
 * that legitimately flips as relaxation tightens the code (P8's MliSrc loader
 * measures $C80+ on the conservative pass-1 layout and exactly $C3E once
 * settled), and pinning the emit pass to pass 1's answer would freeze it to a
 * layout that no longer exists.  The settle loop iterates to a checksum
 * fixpoint, so a flip simply costs one more walk; the final emit pass still
 * replays, which is what keeps its line set identical to the last layout walk. */
static bool remember_open_aif_decision(asm_context_t *ctx, bool pass1_taken,
                                       bool record_during_layout) {
    size_t idx = (size_t)ctx->codegen.cur_stmt_idx;
    if (idx >= ctx->open_aif_decisions_cap) {
        size_t cap = ctx->open_aif_decisions_cap
                   ? ctx->open_aif_decisions_cap : 1024;
        while (cap <= idx) cap *= 2;
        uint8_t *grown = (uint8_t *)realloc(ctx->open_aif_decisions, cap);
        if (!grown) return pass1_taken;
        memset(grown + ctx->open_aif_decisions_cap, 0,
               cap - ctx->open_aif_decisions_cap);
        ctx->open_aif_decisions = grown;
        ctx->open_aif_decisions_cap = cap;
    }
    if (ctx->pass == 1 || (record_during_layout && ctx->codegen.layout_only)) {
        ctx->open_aif_decisions[idx] = pass1_taken ? 2 : 1;
        return pass1_taken;
    }
    if (ctx->open_aif_decisions[idx])
        return ctx->open_aif_decisions[idx] == 2;
    /* Settle/replay should always have a pass-1 decision. Fail conservative if
     * a synthetic source line has no stable statement identity. */
    return pass1_taken;
}

/* Ledger ASM-191.  Remember where an open-code branch was taken, so a target
 * that is never reached is reported at the branch, not at end of input. */
static void open_aif_note_origin(asm_context_t *ctx, bool mpw) {
    const char *f = filestack_current_file(ctx->files);
    snprintf(ctx->open_aif_file, sizeof(ctx->open_aif_file), "%s",
             f ? f : (ctx->options.input_file ? ctx->options.input_file : "<input>"));
    ctx->open_aif_line = filestack_current_line(ctx->files);
    ctx->open_aif_mpw = mpw;
}

/* The condition of an open-code IF ... GOTO or AIF, before the pass-1 freeze.
 * `construct` and `target` only name the line in the undefined-symbol error. */
static bool open_code_expr_condition(asm_context_t *ctx, const char *cond,
                                     const char *construct, const char *target,
                                     int *dbg_res, int32_t *dbg_val) {
    expr_context_t expr_ctx = {
        .symbols = ctx->symbols,
        .pc = ctx->codegen.pc,
        .segment = ctx->codegen.segment,
        .outer_label_id = ctx->codegen.outer_label_id,
        /* ASM-121: the PROC scope the operand and directive evaluators use */
        .proc_scope_id = ctx->codegen.proc_scope_id,
        .proc_local_ref = true,
        .local_proc_scope = true,
        .symscope = ctx->codegen.symscope,
        .pass1 = (ctx->pass == 1),
        /* Ledger ASM-232.  An ORCA AIF takes FEval's value with no unresolved
         * check: an undefined label is $8000 (SUSTN).  The decision is made
         * again in every layout walk (record_during_layout), so a label
         * defined further down gets its value as in Asm65816's pass 2.
         * MPW IF ... GOTO keeps the undefined-symbol error. */
        .orca_undef_8000 = expr_get_orca_ops() && strcmp(construct, "AIF") == 0
    };
    expr_result_t result;
    expr_evaluate(cond, &expr_ctx, &result);
    *dbg_res = result.is_resolved ? 1 : 0; *dbg_val = result.value;
    /* An undefined symbol makes the comparison unanswerable, and "false" was
     * never an answer: every guard like `If ThisIsRAM = 2 goto .ApplSTART`
     * silently assembled BOTH alternatives when the -D define was missing
     * (Debugger/debug.aii).  Name the symbol.  Only the EMIT pass can say so:
     * on pass 1 a symbol defined later in the file (a size assertion against
     * a label further down) is not known yet, on pass 2 it is, so a symbol
     * that is still undefined there is undefined. */
    const char *undef = expr_last_undefined_symbol();
    if (ctx->pass == 2 && !ctx->codegen.layout_only &&
        !result.is_resolved && undef[0]) {
        char err[320];
        snprintf(err, sizeof(err),
                 "Undefined symbol '%s' in the condition of %s %s: "
                 "the condition cannot be evaluated (define it with -D %s=<value> "
                 "or an EQU before this line)",
                 undef, construct, target, undef);
        report_error(ctx, err);
    }
    return result.is_resolved && result.value != 0;
}

/* Ledger ASM-33.  Take (or decline) an ORCA/MPW open-code `IF cond GOTO label`.
 *
 * `operand` is the whole operand text, `cond_len` the length of the condition
 * that precedes the GOTO keyword, and `after_goto` points just past it.  A
 * TAKEN branch parks the assembler in the open-code AIF/AGO skip state, which
 * already knows how to skip source lines, consume the target label without
 * letting it reach the emitted symbol namespace, and complain at EOF if the
 * target never appears.
 *
 * The decision is frozen at its pass-1 value through remember_open_aif_decision
 * for the same reason AIF freezes: a condition that flips between passes would
 * change the emitted LINE SET, and every address after it would silently
 * diverge.  A NOT-taken branch deliberately leaves the AIF state alone -- the
 * target label then reaches the assembler exactly as it does today, so a
 * not-taken inline GOTO is byte-neutral against the previous behaviour. */
static int asm_inline_goto(asm_context_t *ctx, const parsed_line_t *parsed,
                           const char *operand, size_t cond_len,
                           const char *after_goto) {
    char cond[512];
    if (cond_len >= sizeof(cond)) cond_len = sizeof(cond) - 1;
    memcpy(cond, operand, cond_len);
    cond[cond_len] = '\0';
    while (cond_len > 0 && (cond[cond_len - 1] == ' ' ||
                            cond[cond_len - 1] == '\t'))
        cond[--cond_len] = '\0';

    while (*after_goto == ' ' || *after_goto == '\t') after_goto++;
    char target[96];
    size_t tn = 0;
    while (after_goto[tn] && !isspace((unsigned char)after_goto[tn]) &&
           after_goto[tn] != ';' && tn + 1 < sizeof(target)) {
        target[tn] = after_goto[tn];
        tn++;
    }
    target[tn] = '\0';
    if (!target[0]) {
        report_error(ctx, "IF ... GOTO requires a target label");
        return -1;
    }

    bool taken = false;
    int dbg_res = -1; int32_t dbg_val = 0;
    if (strcasecmp_portable(parsed->mnemonic, "IFDEF") == 0) {
        taken = symtab_is_defined(ctx->symbols, cond);
    } else if (strcasecmp_portable(parsed->mnemonic, "IFNDEF") == 0) {
        taken = !symtab_is_defined(ctx->symbols, cond);
    } else {
        taken = open_code_expr_condition(ctx, cond, "IF ... GOTO", target,
                                         &dbg_res, &dbg_val);
    }
    taken = remember_open_aif_decision(ctx, taken, true);

    if (getenv("ASM_AIF_DBG")) {
        fprintf(stderr, "[GOTO-EVAL] %s:%d pass=%d cond=\"%s\" taken=%d target=%s res=%d val=$%08X\n",
                parsed->file_name ? parsed->file_name : "?",
                parsed->line_number, ctx->pass, cond, taken ? 1 : 0, target,
                dbg_res, (unsigned)dbg_val);
    }

    if (taken) {
        memcpy(ctx->open_aif_target, target, tn + 1);
        ctx->open_aif_active = true;
        ctx->open_aif_skipping = true;
        open_aif_note_origin(ctx, true);
    }
    return 0;
}

/* Ledger ASM-191.  ORCA/M and APW open-code AGO and AIF.
 *
 * ORCA/M 2.0 Assembler Reference p. 343 (sequence symbols), pp. 347-348 (AGO,
 * AIF), and the APW Assembler Reference pp. 6-20/6-21, which agree: outside a
 * macro the operand names a sequence symbol, a `.name` in column 1 of the
 * target line (that line is a comment).  The assembler searches the whole
 * source file, forward to its end and then backward from the line before the
 * branch; `^name` skips the forward search.  It never searches a COPY or
 * APPEND file.  Not found is "Sequence Symbol Not Found".  AIF branches when
 * its expression is nonzero.  The manual's own open-code example (p. 348,
 * "consider a file which contains the following statements") is a backward
 * loop:
 *
 *          lcla  &loop
 *   &loop  seta  4
 *   .top
 *          asl   A
 *   &loop  seta  &loop-1
 *          aif   &loop>0,.top
 *
 * Rosetta honoured only `AIF C:name,.x` and a forward AGO.  Every other
 * open-code AIF reached the DIR_AIF placeholder and was ignored, so both arms
 * of the branch assembled.
 *
 * A forward target uses the skip state: the lines are read, not assembled, and
 * the target line is consumed.  A backward target repositions the reader at
 * the target line and arms the same state, so that line is consumed too.  A
 * forward target is looked up in the current file first, so a skip can no
 * longer run on past the end of a COPY file into its includer.
 *
 * ACTR bounds branches only in a macro expansion (p. 347; "ACTR Count
 * Exceeded", p. 472).  The manuals set no bound in open code.  A loop that
 * never ends is stopped after OPEN_BRANCH_LIMIT (65,536) backward branches in
 * one pass, more than any table a 64K bank can hold needs; that is a Rosetta
 * tool limit, recorded in docs/reference/ASM_DIALECTS.md. */
#define OPEN_BRANCH_LIMIT 65536UL

static int orca_open_branch(asm_context_t *ctx, const char *construct,
                            const char *target, bool taken) {
    char msg[400];
    if (target[0] != '.' && target[0] != '^') {
        snprintf(msg, sizeof(msg),
                 "%s operand '%s' is not a sequence symbol: outside a macro the "
                 "target is .name (searched forward, then backward) or ^name "
                 "(searched backward) (ORCA/M 2.0 Assembler Reference p. 343)",
                 construct, target);
        report_error(ctx, msg);
        return -1;
    }
    const char *name = target + 1;
    if (!*name || strlen(name) + 2 > sizeof(ctx->open_aif_target)) {
        snprintf(msg, sizeof(msg), "%s needs a sequence symbol name", construct);
        report_error(ctx, msg);
        return -1;
    }
    filestack_mark_t mark;
    bool fwd = target[0] == '.' &&
               filestack_find_seq_symbol(ctx->files, name, true, 0, &mark);
    if (!taken) {
        /* The target line is preprocessor control flow whether or not the
         * branch is taken: it never enters the symbol table. */
        if (fwd) {
            snprintf(ctx->open_aif_target, sizeof(ctx->open_aif_target), ".%s", name);
            ctx->open_aif_active = true;
            ctx->open_aif_skipping = false;
            open_aif_note_origin(ctx, false);
        }
        return 0;
    }
    if (fwd) {
        snprintf(ctx->open_aif_target, sizeof(ctx->open_aif_target), ".%s", name);
        ctx->open_aif_active = true;
        ctx->open_aif_skipping = true;
        open_aif_note_origin(ctx, false);
        return 0;
    }
    if (!filestack_find_seq_symbol(ctx->files, name, false,
                                   filestack_current_line(ctx->files), &mark)) {
        snprintf(msg, sizeof(msg),
                 "Sequence Symbol Not Found: %s %s: no line of this source file "
                 "starts with .%s (ORCA/M searches %sthe file holding the "
                 "branch, never a COPY or APPEND file; ORCA/M 2.0 Assembler "
                 "Reference p. 343)",
                 construct, target, name,
                 target[0] == '^' ? "backward through " : "forward, then backward, through ");
        report_error(ctx, msg);
        return -1;
    }
    if (++ctx->open_aif_backjumps > OPEN_BRANCH_LIMIT) {
        snprintf(msg, sizeof(msg),
                 "%s %s: more than %lu backward branches outside a macro in one "
                 "pass; the loop does not end (Rosetta tool limit: ORCA/M bounds "
                 "only macro expansions, with ACTR)",
                 construct, target, OPEN_BRANCH_LIMIT);
        report_error(ctx, msg);
        return -1;
    }
    open_aif_note_origin(ctx, false);
    if (!filestack_seek_top(ctx->files, &mark)) {
        report_error(ctx, "cannot reposition the source file for a backward branch");
        return -1;
    }
    snprintf(ctx->open_aif_target, sizeof(ctx->open_aif_target), ".%s", name);
    ctx->open_aif_active = true;
    ctx->open_aif_skipping = true;
    return 0;
}

/* Copy the operand token that ends at whitespace, ';' or end of text. */
static size_t open_branch_token(const char *op, char *out, size_t cap) {
    while (*op == ' ' || *op == '\t') op++;
    size_t n = 0;
    while (op[n] && !isspace((unsigned char)op[n]) && op[n] != ';' && n + 1 < cap) {
        out[n] = op[n];
        n++;
    }
    out[n] = '\0';
    return n;
}

/* `AIF expr,seq` and `AGO seq` in an ORCA/APW file, outside a macro. */
static int orca_open_aif_ago(asm_context_t *ctx, const parsed_line_t *parsed) {
    const char *op = parsed->operand.expr_text;
    char target[96];
    if (strcasecmp_portable(parsed->mnemonic, "AGO") == 0) {
        if (!open_branch_token(op, target, sizeof(target))) {
            report_error(ctx, "AGO requires a sequence symbol");
            return -1;
        }
        return orca_open_branch(ctx, "AGO", target, true);
    }
    /* The target follows the last comma outside quotes. */
    const char *comma = NULL;
    char q = 0;
    for (const char *p = op; *p; p++) {
        if (q) { if (*p == q) q = 0; }
        else if (*p == '\'' || *p == '"') q = *p;
        else if (*p == ';') break;
        else if (*p == ',') comma = p;
    }
    if (!comma || !open_branch_token(comma + 1, target, sizeof(target))) {
        report_error(ctx, "AIF requires `expression,sequence-symbol`");
        return -1;
    }
    char cond[512];
    size_t cn = (size_t)(comma - op);
    if (cn >= sizeof(cond)) cn = sizeof(cond) - 1;
    memcpy(cond, op, cn);
    cond[cn] = '\0';
    while (cn && (cond[cn - 1] == ' ' || cond[cn - 1] == '\t')) cond[--cn] = '\0';
    const char *c = cond;
    while (*c == ' ' || *c == '\t') c++;
    if (!*c) {
        report_error(ctx, "AIF requires a condition before the comma");
        return -1;
    }

    bool taken;
    int dbg_res = -1; int32_t dbg_val = 0;
    bool amp_v;
    if (strncasecmp(c, "C:", 2) == 0 &&
        strspn(c + 2, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
                      "0123456789_~@") == strlen(c + 2) && c[2]) {
        /* The interface-file idiom `AIF C:name,.past` (name GEQU value /
         * .past): C: of an ordinary symbol is 1 once it is defined.  Frozen at
         * its pass-1 answer: on pass 2 every guarded GEQU is defined.
         * Ledger ASM-206: answered through the operand's ladder; the unscoped
         * table missed a label of the segment, so `C:back` read 0. */
        int64_t cv = 0;
        bool defined = symtab_lookup_callback(ctx, c, &cv) && cv != 0;
        taken = remember_open_aif_decision(ctx, defined, false);
        dbg_res = 1; dbg_val = taken;
    } else if (open_code_amp_condition(ctx, c, &amp_v)) {
        taken = amp_v;
    } else {
        taken = remember_open_aif_decision(
            ctx, open_code_expr_condition(ctx, c, "AIF", target, &dbg_res, &dbg_val),
            true);
    }
    if (getenv("ASM_AIF_DBG")) {
        fprintf(stderr, "[AIF-EVAL] %s:%d pass=%d cond=\"%s\" taken=%d target=%s res=%d val=$%08X\n",
                parsed->file_name ? parsed->file_name : "?", parsed->line_number,
                ctx->pass, c, taken ? 1 : 0, target, dbg_res, (unsigned)dbg_val);
    }
    return orca_open_branch(ctx, "AIF", target, taken);
}

/*===========================================================================
 * Line Processing
 *===========================================================================*/

/* Ledger ASM-24.  ORCA/MPW spell the counted repeat block several ways; all of
 * them collect a body and replay it a fixed number of times, so they share the
 * WHILE frame.  `TIMES` is included because the dispatch table has always
 * carried it and the parser whitelist has always rejected it. */
static bool asm_is_repeat_open(const char *m) {
    if (!m) return false;
    return strcasecmp_portable(m, "REPEAT") == 0 ||
           strcasecmp_portable(m, "REPT") == 0 ||
           strcasecmp_portable(m, "TIMES") == 0;
}

/* `ENDR` closes a RECORD *or* a REPEAT.  The ambiguity is only apparent: the
 * innermost open construct wins, exactly as it does in ORCA, so an `ENDR` seen
 * while a counted repeat is collecting belongs to the repeat and any other
 * `ENDR` belongs to the record.  `ENDREP`/`ENDREPEAT` are unambiguous. */
static bool asm_is_repeat_close(const char *m) {
    if (!m) return false;
    return strcasecmp_portable(m, "ENDREP") == 0 ||
           strcasecmp_portable(m, "ENDREPEAT") == 0 ||
           strcasecmp_portable(m, "ENDR") == 0;
}

/* Append one source line to a loop frame's collected body.  Extracted from the
 * three copies that already existed in the WHILE handling so the repeat block
 * does not add a fourth. */
static bool asm_while_collect_line(asm_context_t *ctx, int idx, const char *line) {
    if (ctx->while_stack[idx].body_count >= MAX_WHILE_BODY_LINES) return true;
    if (!ctx->while_stack[idx].body) {
        ctx->while_stack[idx].body = (char **)malloc(64 * sizeof(char *));
        if (!ctx->while_stack[idx].body) return false;
        ctx->while_stack[idx].body_capacity = 64;
    }
    if (ctx->while_stack[idx].body_count >= ctx->while_stack[idx].body_capacity) {
        int new_cap = ctx->while_stack[idx].body_capacity * 2;
        char **tmp = (char **)realloc(ctx->while_stack[idx].body,
                                      (size_t)new_cap * sizeof(char *));
        if (!tmp) return false;
        ctx->while_stack[idx].body = tmp;
        ctx->while_stack[idx].body_capacity = new_cap;
    }
    char *dup = strdup(line);
    if (!dup) return false;
    ctx->while_stack[idx].body[ctx->while_stack[idx].body_count++] = dup;
    return true;
}

/*===========================================================================
 * Ledger ASM-202.  ORCA/M macro libraries: MCOPY, MLOAD, MDROP.
 *
 * ORCA/M 2.0 p. 351: MCOPY puts a file "in a list of available macro
 * libraries.  If an operation code cannot be identified, the macro files in
 * the list are loaded into the macro buffer in sequence ...  The search begins
 * with the macro file in memory, proceeds to the first file in the list ...
 * No more than four macro libraries can be active at any one time."  p. 352:
 * MDROP removes a file from the list; MLOAD adds it if needed and loads it.
 * APW is the same (CPW 6-2, 6-3).  MPW 3.0 has none of the three.
 *
 * Where the manual is silent the Asm65816 2.1.0 source decides:
 *   FSntx.asm MCPY0: a name already in the list is not added again; a new one
 *     takes the highest free of slots 3..0, so slot order is MCOPY order until
 *     an MDROP frees a slot; MLOAD is MCOPY and then LoadMacros.
 *   FSntx.asm MDROP1: an unknown name is error 5, "Macro file not in use"; a
 *     dropped library that is in the buffer is purged from it (SMDRP, MIN=$FF).
 *     The 2.0 manual (p. 352) says it is left there; the shipped code purges it.
 *   FMcro.asm SFMAC: search the library in the buffer, then slots 3..0 skipping
 *     it, loading each; inside a macro expansion (MTNL) only the buffer.
 *   File.asm LoadMacros: a library file is indexed by its MACRO headers; every
 *     other line is ignored, and a name defined twice resolves to the later one.
 *   p. 479: a library that cannot be opened is a terminal error, raised when
 *     a search reaches it ("a macro file is not loaded into memory until a
 *     macro is found").
 * Macros are read from a library file once, the first time it is named, and
 * keep its id; which of them can be found is decided by the list as it stands.
 *===========================================================================*/
static int asm_mlib_rank(void *user, int lib)
{
    asm_context_t *ctx = (asm_context_t *)user;
    if (lib && lib == ctx->mlib_in_mem) return 0;
    if (ctx->macro_argument_depth > 0) return -1;   /* SFMAC: nested -> buffer only */
    for (int s = 3; s >= 0; s--)
        if (ctx->mlib_slot[s] == lib) return 4 - s;
    return -1;
}

static int asm_mlib_id(asm_context_t *ctx, const char *name, bool add)
{
    for (int i = 0; i < ctx->mlib_reg_n; i++)
        if (strcasecmp_portable(ctx->mlib_reg[i].name, name) == 0) return i + 1;
    if (!add) return 0;
    if (ctx->mlib_reg_n == ctx->mlib_reg_cap) {
        int cap = ctx->mlib_reg_cap ? ctx->mlib_reg_cap * 2 : 8;
        asm_mlib_t *n = realloc(ctx->mlib_reg, (size_t)cap * sizeof *n);
        if (!n) return 0;
        ctx->mlib_reg = n;
        ctx->mlib_reg_cap = cap;
    }
    asm_mlib_t *e = &ctx->mlib_reg[ctx->mlib_reg_n];
    memset(e, 0, sizeof *e);
    e->name = strdup(name);
    if (!e->name) return 0;
    return ++ctx->mlib_reg_n;
}

static int asm_mlib_slot_of(asm_context_t *ctx, int lib)
{
    for (int s = 3; s >= 0; s--)
        if (lib && ctx->mlib_slot[s] == lib) return s;
    return -1;
}

static bool asm_mlib_any(asm_context_t *ctx)
{
    return ctx->mlib_in_mem || ctx->mlib_slot[0] || ctx->mlib_slot[1] ||
           ctx->mlib_slot[2] || ctx->mlib_slot[3];
}

/* MCOPY (load = false) and MLOAD (load = true). */
static void asm_mlib_copy(asm_context_t *ctx, const char *name, bool load)
{
    int lib = asm_mlib_id(ctx, name, true);
    if (!lib) {
        report_error(ctx, "out of memory recording a macro library");
        return;
    }
    if (asm_mlib_slot_of(ctx, lib) < 0) {
        int s = 3;
        while (s >= 0 && ctx->mlib_slot[s]) s--;
        if (s < 0) {
            char err[400];
            snprintf(err, sizeof err, "Too Many MACRO Libs: %s would be a fifth macro "
                     "library (ORCA/M 2.0 pp. 351, 477)", name);
            report_error(ctx, err);
            return;
        }
        ctx->mlib_slot[s] = lib;
    }
    asm_mlib_t *r = &ctx->mlib_reg[lib - 1];
    if (!r->read) {
        r->read = true;
        int depth = filestack_depth(ctx->files);
        if (filestack_push(ctx->files, name) < 0) {
            r->missing = true;   /* reported when a search reaches it (p. 479) */
        } else {
            ctx->mlib_reading = lib;
            ctx->mlib_read_depth = depth + 1;
            macro_table_set_library(ctx->macros, lib);
            ingest_prescan_top(ctx);
        }
    }
    if (load) {
        if (r->missing) {
            char err[400];
            snprintf(err, sizeof err, "File Could not be Opened: macro file %s "
                     "(ORCA/M 2.0 pp. 352, 479)", name);
            report_error(ctx, err);
            ctx->terminal_error = true;
        } else {
            ctx->mlib_in_mem = lib;
        }
    }
}

static void asm_mlib_drop(asm_context_t *ctx, const char *name)
{
    int lib = asm_mlib_id(ctx, name, false);
    int s = asm_mlib_slot_of(ctx, lib);
    if (s < 0) {
        char err[400];
        snprintf(err, sizeof err, "Macro File Not In Use: %s was not named by MCOPY or "
                 "MLOAD, or was already dropped (ORCA/M 2.0 pp. 352, 474)", name);
        report_error(ctx, err);
        return;
    }
    ctx->mlib_slot[s] = 0;
    if (ctx->mlib_in_mem == lib) ctx->mlib_in_mem = 0;
}

static macro_def_t *asm_mlib_find(asm_context_t *ctx, const char *mnem, int lib,
                                  char *suffix_value, size_t sv)
{
    macro_def_t *m = macro_find_in_lib(ctx->macros, mnem, lib);
    if (m) return m;
    const char *dot = strchr(mnem, '.');
    if (!dot) return NULL;
    char base[64];
    size_t n = (size_t)(dot - mnem);
    if (n == 0 || n >= sizeof base) return NULL;
    memcpy(base, mnem, n);
    base[n] = '\0';
    m = macro_find_in_lib(ctx->macros, base, lib);
    if (m && macro_has_suffix_param(m)) {
        safe_strcpy(suffix_value, dot + 1, sv);
        return m;
    }
    return NULL;
}

/* ORCA's SFMAC: the library in the buffer, then slots 3..0. */
static macro_def_t *asm_mlib_search(asm_context_t *ctx, const char *mnem,
                                    char *suffix_value, size_t sv)
{
    int order[5], n = 0;
    if (ctx->mlib_in_mem) order[n++] = ctx->mlib_in_mem;
    if (ctx->macro_argument_depth == 0)
        for (int s = 3; s >= 0; s--)
            if (ctx->mlib_slot[s] && ctx->mlib_slot[s] != ctx->mlib_in_mem)
                order[n++] = ctx->mlib_slot[s];
    for (int i = 0; i < n; i++) {
        asm_mlib_t *r = &ctx->mlib_reg[order[i] - 1];
        if (r->missing) {
            char err[400];
            snprintf(err, sizeof err, "File Could not be Opened: macro file %s, searched "
                     "for %s (a macro file is read when a macro is looked for: ORCA/M 2.0 "
                     "p. 479)", r->name, mnem);
            report_error(ctx, err);
            ctx->terminal_error = true;
            return NULL;
        }
        ctx->mlib_in_mem = order[i];
        suffix_value[0] = '\0';
        macro_def_t *m = asm_mlib_find(ctx, mnem, order[i], suffix_value, sv);
        if (m) return m;
    }
    return NULL;
}

/* Is this line a MACRO directive (op code MACRO or MAC, any label)? */
static bool asm_line_is_macro_directive(const char *line)
{
    const char *p = line;
    if (*p && !isspace((unsigned char)*p))
        while (*p && !isspace((unsigned char)*p)) p++;
    while (*p && isspace((unsigned char)*p)) p++;
    size_t n = 0;
    while (p[n] && !isspace((unsigned char)p[n])) n++;
    return (n == 5 && strncasecmp(p, "MACRO", 5) == 0) ||
           (n == 3 && strncasecmp(p, "MAC", 3) == 0);
}

/* Ledger ASM-204.  ORCA/M: "The length attribute of a label is the number of
 * bytes generated by the line that defined the label" (Assembler Reference
 * p. 344; 2.1.0 FPas1 sets LLBL = LENGTH, the line's own bytes).  The line's
 * PC advance is noted against the label it defined.  A line that ran nested
 * lines (a macro call, COPY) generated no bytes itself: its body lines carry
 * their own labels (inference_only for a label kept on a macro-call line). */
static int process_line_body(asm_context_t *ctx, const char *line);
static void asm_orca_keep_def(asm_context_t *ctx, uint32_t seq);   /* ASM-227 */
static int process_line(asm_context_t *ctx, const char *line) {
    bool saved_kd = ctx->kd_on;   /* ASM-227 */
    ctx->kd_on = false;
    char saved_label[sizeof(ctx->attr_label)];
    memcpy(saved_label, ctx->attr_label, sizeof(saved_label));
    uint32_t saved_value = ctx->attr_value, saved_pc = ctx->attr_pc;
    bool reemit = ctx->attr_reemit;
    ctx->attr_reemit = false;
    if (!reemit) ctx->attr_lines++;
    uint32_t seq = ctx->attr_lines;
    ctx->attr_label[0] = '\0';
    (void)expr_take_attr_error(NULL, 0);
    int rc = process_line_body(ctx, line);
    {   /* ASM-229: an ORCA postfix no expression record took by the line's end
         * (an operand form with no such record, or a non-ORCA object) keeps the
         * ASM-179 refusal. */
        char pf[96];
        char ae[256];
        bool took = expr_take_orca_postfix(pf, sizeof(pf));
        if (took && expr_take_orca_postfix_attr_err(ae, sizeof(ae))) {   /* ASM-231 */
            if (ctx->codegen.pass == 2 && !ctx->codegen.layout_only)
                codegen_error(&ctx->codegen, ctx->codegen.current_line, "%s", ae);
        } else if (took && ctx->codegen.pass == 2 &&
            !ctx->codegen.layout_only)
            codegen_error(&ctx->codegen, ctx->codegen.current_line,
                "`%s`: an operator other than + or - has an import as an operand; "
                "only an ORCA/APW object's expression record carries that to the linker "
                "(ledger ASM-229, ASM-230, ASM-179)", pf);
    }
    if (ctx->kd_on) asm_orca_keep_def(ctx, seq);   /* ASM-227 */
    ctx->kd_on = saved_kd;
    if (ctx->attr_label[0]) {
        uint32_t len = 0;
        if (ctx->attr_lines == seq && ctx->codegen.pc >= ctx->attr_pc)
            len = ctx->codegen.pc - ctx->attr_pc;
        expr_attr_note_length(ctx->attr_label, ctx->attr_value, len);
    }
    char aerr[256];
    if (expr_take_attr_error(aerr, sizeof(aerr)) &&
        ctx->codegen.pass == 2 && !ctx->codegen.layout_only)
        report_error(ctx, aerr);
    memcpy(ctx->attr_label, saved_label, sizeof(saved_label));
    ctx->attr_value = saved_value;
    ctx->attr_pc = saved_pc;
    return rc;
}

/* Ledger ASM-227.  Asm65816 2.1.0 FKeep SKLDF keeps a line's label in the object
 * when the line is inside a segment and the label is global (GEQU, ENTRY: OPF
 * GBL) or the segment is a data area (DATAF).  START/DATA/PRIVATE/PRIVDATA lines
 * are skipped.  Op: EQU $F0 (data area only), GEQU $E7, ENTRY $E6 (OBJFLAG
 * off), otherwise $EF LOCAL.  Then the name, the length attribute (the line's
 * bytes, FPas1 LLBL = LENGTH), the type LLBT and the PRIVATE flag; EQU and GEQU
 * then carry their value (KL6).  LLBT: 'M' for an instruction (FSntx), 'N' for
 * a directive (DIR1), DC's TYPEC (FSntx: TYPES 'ABCDFHIRSE' -> 'ABCDFHIKLD', no
 * record when the type is not in TYPES), DS 'S', ORG 'O', ALIGN 'P', EQU and
 * GEQU 'G'.  A label on a macro call or COPY line is not kept here
 * (inference_only: its expansion's own lines carry their labels). */
static void asm_orca_note_def(asm_context_t *ctx, const parsed_line_t *pl) {
    codegen_t *gen = &ctx->codegen;
    gen->orca_equ_set = false;
    if (ctx->pass != 2 || gen->layout_only || !gen->orca_object ||
        !expr_get_orca_ops() || !pl->has_label || !gen->orca_in_seg ||
        gen->in_record || !gen->out_seg)
        return;
    const char *lab = pl->label;
    if (!lab[0] || lab[0] == '&' || lab[0] == '.' || strlen(lab) > 255) return;
    bool data = (gen->out_seg->kind & 0x1F) == 0x01;
    uint8_t op = data ? OMF_REC_LOCAL : 0;
    char type = 'N';
    if (pl->type == LINE_INSTRUCTION) {
        type = 'M';
    } else if (pl->type == LINE_DIRECTIVE) {
        const char *m = pl->mnemonic;
        static const char *const skip[] = { "START", "PRIVATE", "DATA", "PRIVDATA",
            "END", "COPY", "APPEND", "MCOPY", "MDROP", "MLOAD", NULL };
        for (int k = 0; skip[k]; k++)
            if (strcasecmp_portable(m, skip[k]) == 0) return;
        if (strcasecmp_portable(m, "EQU") == 0) {
            op = data ? OMF_REC_EQU : 0; type = 'G';
        } else if (strcasecmp_portable(m, "GEQU") == 0) {
            op = OMF_REC_GEQU; type = 'G';
        } else if (strcasecmp_portable(m, "ENTRY") == 0) {
            const char *o = pl->operand.expr_text;
            while (*o == ' ' || *o == '\t') o++;
            if (*o) return;   /* the operand form is not Asm65816's */
            op = OMF_REC_GLOBAL;
        } else if (strcasecmp_portable(m, "DC") == 0) {
            const char *o = pl->operand.expr_text;
            while (*o == ' ' || *o == '\t') o++;
            while (*o >= '0' && *o <= '9') o++;
            /* Index within ONE array.  Subtracting a pointer returned by
             * strchr("ABCDFHIRSE", ...) from a second, identical string literal
             * is undefined: the literals need not be the same object.  MSVC Debug
             * keeps them apart, the index came out as -42, and the type byte was
             * written as 0 (asmiigs_orca_defrecs, asmiigs_orca_dc_r,
             * linkiigs_orca_attr_link). */
            static const char dc_types[] = "ABCDFHIRSE";
            static const char dc_llbt[] = "ABCDFHIKLD";
            const char *t = strchr(dc_types, toupper((unsigned char)*o));
            if (!*o || !t) return;
            type = dc_llbt[t - dc_types];
        } else if (strcasecmp_portable(m, "DS") == 0) {
            type = 'S';
        } else if (strcasecmp_portable(m, "ORG") == 0) {
            type = 'O';
        } else if (strcasecmp_portable(m, "ALIGN") == 0) {
            type = 'P';
        }
    } else {
        return;
    }
    if (!op) return;
    ctx->kd_on = true;
    ctx->kd_op = op;
    ctx->kd_type = type;
    safe_strcpy(ctx->kd_name, lab, sizeof(ctx->kd_name));
    ctx->kd_pos = (uint32_t)gen->out_seg->data_len;
    ctx->kd_pc = gen->pc;
    ctx->kd_seq = ctx->attr_lines;
    ctx->kd_idx = gen->out_seg->def_rec_count;
    ctx->kd_seg = gen->out_seg;
}

static void asm_orca_keep_def(asm_context_t *ctx, uint32_t seq) {
    codegen_t *gen = &ctx->codegen;
    if (ctx->attr_lines != seq || ctx->kd_seq != seq || gen->out_seg != ctx->kd_seg)
        return;
    omf_def_record_t d;
    memset(&d, 0, sizeof(d));
    d.op = ctx->kd_op;
    safe_strcpy(d.name, ctx->kd_name, sizeof(d.name));
    d.name_len = (uint8_t)strlen(d.name);
    d.pos = ctx->kd_pos;
    d.length = gen->pc >= ctx->kd_pc ? (uint16_t)((gen->pc - ctx->kd_pc) & 0xFFFF) : 0;
    d.type = (uint8_t)ctx->kd_type;
    d.priv = (ctx->kd_seg->kind & 0x4000) ? 1 : 0;
    if (d.op == OMF_REC_EQU || d.op == OMF_REC_GEQU) {
        if (!gen->orca_equ_set) return;
        d.value = gen->orca_equ_value;
        if (!gen->orca_equ_reloc && !gen->orca_equ_ext) {
            d.expr_op = 0x81;
        } else if (gen->orca_equ_reloc && !gen->orca_equ_ext &&
                   gen->orca_equ_seg == gen->segment) {
            d.expr_op = 0x87;   /* SKEXP2: a label of this segment is a displacement */
        } else {
            char err[512];   /* name <= 255 + fixed text; EXT-07 */
            snprintf(err, sizeof(err),
                "%s %s: Asm65816 keeps this operand as an expression (FKeep KL6); "
                "writing a non-constant equate expression is a tool_gap (ledger ASM-227)",
                d.name, d.op == OMF_REC_EQU ? "EQU" : "GEQU");
            report_error(ctx, err);
            return;
        }
    }
    if (omf_segment_add_def_record(ctx->kd_seg, &d) != 0) {
        report_error(ctx, "out of memory keeping a definition record");
        return;
    }
    /* ASM-228: SKLDF runs before the line's own records (FSntx DC0B: a DC R
     * line's $E5 references follow its label's record). */
    omf_segment_t *s = ctx->kd_seg;
    if (ctx->kd_idx + 1 < s->def_rec_count) {
        omf_def_record_t last = s->def_recs[s->def_rec_count - 1];
        memmove(&s->def_recs[ctx->kd_idx + 1], &s->def_recs[ctx->kd_idx],
                (s->def_rec_count - 1 - ctx->kd_idx) * sizeof(omf_def_record_t));
        s->def_recs[ctx->kd_idx] = last;
    }
}

/* ASM-204: a re-emitted part (ph4's lda/pha) is the bytes of the line that
 * asked for it, not a nested line. */
static int process_line_reemit(asm_context_t *ctx, const char *line) {
    ctx->attr_reemit = true;
    return process_line(ctx, line);
}

/* Ledger ASM-237.  Asm65816 2.1.0 Forml.asm FORML: every source line, open
 * code included, has its symbolic parameters replaced before it is assembled
 * (FAsmb in5a sets SYMBOLICS when the line holds '&').  A '&' followed by a
 * letter that is not an attribute's operand (`C:&X`) is expanded in the op
 * code and comment fields always, in the label field when the op code's flags
 * have EXLB and in the operand field when they have OPRF (Asm.asm DOP table:
 * SETx/AMID/ASEARCH/AINPUT $24 and MACRO $10 keep the label, GBLx/LCLx/MNOTE
 * $2A and MACRO keep the operand; an unknown op code, a macro call, is $6D).
 * Fields are runs of blanks apart; quotes are not tracked (MV2), but a TAB
 * inside quotes is not a blank (in5).  SYMBL writes the value; an undefined
 * parameter is error 22.  Returns 0, or -1 with the name in `bad`. */
static int asm_orca_forml(macro_preproc_ctx_t *pp, const char *line, char *out,
                          size_t out_size, char *bad, size_t bad_size)
{
    static const char *const nolab[] = { "SETA", "SETB", "SETC", "AMID", "ASEARCH",
                                         "AINPUT", "MACRO" };
    static const char *const noopr[] = { "GBLA", "GBLB", "GBLC", "LCLA", "LCLB", "LCLC",
                                         "MNOTE", "MACRO" };
    bool exlb = true, oprf = true;
    {
        const char *q = line;
        if (*q && *q != ' ' && *q != '\t')
            while (*q && *q != ' ' && *q != '\t') q++;
        while (*q == ' ' || *q == '\t') q++;
        char op[16];
        size_t n = 0;
        while (q[n] && q[n] != ' ' && q[n] != '\t' && n + 1 < sizeof(op)) {
            op[n] = (char)toupper((unsigned char)q[n]);
            n++;
        }
        op[n] = '\0';
        for (size_t k = 0; k < sizeof(nolab) / sizeof(nolab[0]); k++)
            if (strcmp(op, nolab[k]) == 0) exlb = false;
        for (size_t k = 0; k < sizeof(noopr) / sizeof(noopr[0]); k++)
            if (strcmp(op, noopr[k]) == 0) oprf = false;
    }
    size_t o = 0;
    int field = 0;
    char quote = 0;
    for (size_t i = 0; line[i]; ) {
        char c = line[i];
        if (c == ' ' || (c == '\t' && !quote)) {
            while (line[i] == ' ' || (line[i] == '\t' && !quote)) {
                if (o + 1 < out_size) out[o++] = line[i];
                i++;
            }
            field++;
            continue;
        }
        if (c == '\'' || c == '"') {
            if (!quote) quote = c;
            else if (c == quote) quote = 0;
        }
        unsigned char nx = (unsigned char)line[i + 1];
        bool expand = (field == 0) ? exlb : (field == 2) ? oprf : true;
        if (c == '&' && (isalpha(nx) || nx == '_' || nx == '~') && expand &&
            !(i > 0 && line[i - 1] == ':')) {
            size_t j = i + 1;
            char name[64];
            size_t nl = 0;
            while ((isalnum((unsigned char)line[j]) || line[j] == '_' || line[j] == '~') &&
                   nl + 1 < sizeof(name))
                name[nl++] = line[j++];
            name[nl] = '\0';
            char val[512];
            bool ok;
            if (line[j] == '(') {
                size_t k = j;
                int depth = 0;
                do {
                    if (line[k] == '(') depth++;
                    else if (line[k] == ')') depth--;
                    k++;
                } while (line[k] && depth > 0);
                char tok[256];
                snprintf(tok, sizeof(tok), "&%.*s", (int)(k - i - 1), line + i + 1);
                char *r = macro_preproc_substitute_vars(pp, tok);
                ok = r && r[0] != '&';
                if (ok) snprintf(val, sizeof(val), "%s", r);
                free(r);
                j = k;
            } else {
                ok = macro_preproc_var_text(pp, name, val, sizeof(val));
            }
            if (!ok && line[i + 1 + nl] == '(') {
                /* Rosetta's own expression functions (`&SEGREF(seg,off)`,
                 * `&DEFINED(x)`, `&HIBYTE(x)` ...; expressions.c) are
                 * owner-reserved extras, not symbolic parameters: they reach
                 * the evaluator as written. */
                static const char *const rfn[] = {
                    "SEGREF", "DEFINED", "HIBYTE", "LOBYTE", "BANK", "HIGH", "LOW",
                    "UPCASE", "LOWCASE", "BITCOUNT", "LOG2", "ISPOW2", "MIN", "MAX",
                    "ABS", "SGN", "NOT", "STRLEN", "LEN", "RGB565", "RGB888", "BANKADDR" };
                bool is_fn = false;
                for (size_t k = 0; k < sizeof(rfn) / sizeof(rfn[0]); k++)
                    if (strcasecmp_portable(name, rfn[k]) == 0) is_fn = true;
                if (is_fn) {
                    if (o + 1 < out_size) out[o++] = c;
                    i++;
                    continue;
                }
            }
            if (!ok) {
                snprintf(bad, bad_size, "%s", name);
                return -1;
            }
            if (line[j] == '.') j++;   /* SSPCK EV1: a period ends the name */
            for (const char *v = val; *v; v++)
                if (o + 1 < out_size) out[o++] = *v;
            i = j;
            continue;
        }
        if (o + 1 < out_size) out[o++] = c;
        i++;
    }
    out[o] = '\0';
    return 0;
}

/* Ledger ASM-251.  A segment body holds a relocatable operand's UNSHIFTED
 * value; the OMF loader patches it from the RELOC/INTERSEG record, which
 * carries the shift.  Anything that shows or writes loaded bytes without a
 * loader -- the flat binary and the listing -- must do the loader's job:
 * value = target segment's ORG + segment-relative value, shifted (negative =
 * right), truncated to the patch size, little-endian.  Patches the window
 * [off, off+n) of `sg` into `buf` (which holds those n bytes).  A target
 * segment not created yet (a listing line before a later segment's ORG) is
 * left as stored. */
static void asm_apply_relocs_window(const asm_context_t *ctx, const omf_segment_t *sg,
                                    size_t off, size_t n, uint8_t *buf) {
    if (!sg || !buf || n == 0) return;
    for (size_t r = 0; r < sg->reloc_count + sg->interseg_count; r++) {
        uint32_t at, base = sg->org, val;
        uint8_t size;
        int8_t shift;
        if (r < sg->reloc_count) {
            const omf_reloc_t *rl = &sg->relocs[r];
            at = rl->offset; size = rl->size; shift = (int8_t)rl->shift; val = rl->value;
        } else {
            const omf_interseg_t *is = &sg->intersegs[r - sg->reloc_count];
            bool found = false;
            at = is->offset; size = is->size; shift = (int8_t)is->shift; val = is->seg_offset;
            for (size_t t = 0; ctx->omf && t < ctx->omf->segment_count; t++)
                if (ctx->omf->segments[t].seg_num == is->seg_num) {
                    base = ctx->omf->segments[t].org;
                    found = true;
                }
            if (!found) continue;
        }
        if ((size_t)at + size <= off || (size_t)at >= off + n) continue;
        uint32_t v = base + val;
        v = shift < 0 ? v >> (unsigned)(-shift) : v << (unsigned)shift;
        for (uint8_t k = 0; k < size; k++) {
            size_t p = (size_t)at + k;
            if (p >= off && p < off + n) buf[p - off] = (uint8_t)(v >> (8 * k));
        }
    }
}

static int process_line_body(asm_context_t *ctx, const char *line) {
    bool orca_open = ctx->orca_open_line;   /* ASM-237: nested lines are not */
    ctx->orca_open_line = false;
    (void)expr_take_reloc_op(NULL, 0);   /* ASM-179: an operator refusal belongs to the line that raised it */
    (void)expr_take_orca_postfix(NULL, 0);   /* ASM-229 */
    (void)expr_take_orca_logic_refused(NULL, 0);   /* ASM-230 */
    (void)expr_take_orca_dot_bad(NULL, 0);   /* ASM-230 */
    (void)expr_take_malformed(NULL, 0);  /* ASM-183 */
    parser_config_t config = {
        .case_sensitive = ctx->options.case_sensitive,
        .allow_c_style = true,
        .local_labels = true,
        .local_prefix = '_',
        .is_suffix_macro = asm_is_suffix_macro,
        .suffix_macro_user = ctx->macros,
        .is_macro_name = asm_is_macro_name,     /* ASM-203 */
        .blanks_off = ctx->codegen.blanks_off,  /* ASM-120 */
        .orca = expr_get_orca_ops(),            /* ASM-198: this file's dialect */
        .orca_columns = ctx->options.dialect_orca && expr_get_orca_ops()   /* ASM-215 */
    };

    /* Ledger ASM-202: the macro library file being read has ended. */
    if (ctx->mlib_reading && filestack_depth(ctx->files) < ctx->mlib_read_depth) {
        ctx->mlib_reading = 0;
        macro_table_set_library(ctx->macros, 0);
    }

    /* Handle macro body lines BEFORE parsing - they may contain invalid syntax
     * for normal assembly (like &var SETA &var-1) but are valid macro body lines.
     * We only need to detect ENDM/MEND to end macro definition. */
    if (ctx->defining_macro || ctx->skip_macro_body) {
        /* Quick check for ENDM/MEND in mnemonic position */
        const char *p = line;
        while (*p && isspace((unsigned char)*p)) p++;

        /* Merlin/ORCA interface files use `<<<` as the macro terminator.  It
         * must be recognized before normal parsing because '<' is not an
         * identifier character. */
        if (strncmp(p, "<<<", 3) == 0 &&
            (p[3] == '\0' || isspace((unsigned char)p[3]) || p[3] == ';')) {
            ctx->defining_macro = NULL;
            ctx->skip_macro_body = false;
            return 0;
        }

        bool nested_macro_reopen = false;
        /* Check if line starts with non-space (potential label) */
        if (*p && !isspace((unsigned char)*p) && *p != ';') {
            /* If first char is alphanumeric, could be label or mnemonic in col 1 */
            /* Check if this is ENDM/MEND directly (no label) */
            if (strncasecmp(p, "ENDM", 4) == 0 && (p[4] == '\0' || isspace((unsigned char)p[4]))) {
                ctx->defining_macro = NULL;
                ctx->skip_macro_body = false;
                return 0;
            }
            if (strncasecmp(p, "MEND", 4) == 0 && (p[4] == '\0' || isspace((unsigned char)p[4]))) {
                ctx->defining_macro = NULL;
                ctx->skip_macro_body = false;
                return 0;
            }
            /* Skip label if present (token followed by whitespace, then mnemonic) */
            const char *token_end = p;
            while (*token_end && !isspace((unsigned char)*token_end)) token_end++;
            if (*token_end) {
                /* There's whitespace after first token - check for ENDM/MEND after it */
                while (*token_end && isspace((unsigned char)*token_end)) token_end++;
                if (strncasecmp(token_end, "ENDM", 4) == 0 && (token_end[4] == '\0' || isspace((unsigned char)token_end[4]))) {
                    ctx->defining_macro = NULL;
                    ctx->skip_macro_body = false;
                    return 0;
                }
                if (strncasecmp(token_end, "MEND", 4) == 0 && (token_end[4] == '\0' || isspace((unsigned char)token_end[4]))) {
                    ctx->defining_macro = NULL;
                    ctx->skip_macro_body = false;
                    return 0;
                }
            }
        }
        /* Nested MACRO: some GNO .mac files (select.mac for MUL4) open a
         * new macro without closing the previous one.  Treat as implicit
         * MEND for the outer so the inner definition takes effect —
         * otherwise the MACRO directive is eaten as body text and the
         * inner name never binds.  Recognize the directive at either
         * column 0 or after leading whitespace. */
        if (*p && strncasecmp(p, "MACRO", 5) == 0 &&
            (p[5] == '\0' || isspace((unsigned char)p[5]))) {
            ctx->defining_macro = NULL;
            ctx->skip_macro_body = false;
            nested_macro_reopen = true;
        }
        if (nested_macro_reopen) {
            /* Fall through — let parse_line/directive machinery handle
             * the MACRO line so it starts a fresh definition. */
        } else {
            /* Add line to macro definition (raw, no parsing) */
            if (ctx->defining_macro) {
                macro_add_line(ctx->defining_macro, line);
            }
            return 0;
        }
    }

    /* Handle pending macro name BEFORE parsing (ORCA/MPW style: MACRO on one line,
     * name on next). Must be done before parse_line() because the macro definition
     * line may contain &param parameters that aren't valid for normal parsing.
     * Format: macroName &param1,&param2,...
     */
    if (ctx->macro_name_pending) {
        const char *p = line;
        while (*p && isspace((unsigned char)*p)) p++;

        /* Skip empty lines and comments while waiting for macro name */
        if (!*p || *p == ';' || *p == '*') {
            return 0;  /* Keep waiting for macro name */
        }

        ctx->macro_name_pending = false;

        /* Extract macro name (first token)
         * MPW format can be: macroName &param1,&param2
         * Or with optional label: &lab macroName &param1,&param2
         * If first token is &something, skip it and use second token as name */
        char macro_name[64];
        size_t ni = 0;

        char lab_param[64] = "";  /* Store &lab if present */
        if (*p == '&') {
            /* This is the &lab optional label parameter - save it */
            p++;
            size_t li = 0;
            while (*p && (isalnum((unsigned char)*p) || *p == '_') && li < sizeof(lab_param) - 1) {
                lab_param[li++] = *p++;
            }
            lab_param[li] = '\0';
            while (*p && isspace((unsigned char)*p)) p++;
        }

        /* Allow ~ prefix on macro names (ORCA convention for tool-call
         * macros like ~FindHandle / ~DisposeHandle, analogous to MPW's
         * _FindHandle / _DisposeHandle). */
        if (*p == '~') {
            macro_name[ni++] = *p++;
        }
        if (expr_get_orca_ops()) {
            /* Ledger ASM-203.  ORCA/M 2.0 p. 335: "The macro name may be any
             * sequence of keyboard characters except blanks or the &
             * character."  `&LAB ~LDA.H &OP` names `~LDA.H`; it used to name
             * `~LDA` with the parameters `.H &OP`.  `.&name` still opens a
             * suffix parameter (ledger ASM-28). */
            while (*p && !isspace((unsigned char)*p) && *p != '&' &&
                   !(*p == '.' && p[1] == '&') && ni < sizeof(macro_name) - 1) {
                macro_name[ni++] = *p++;
            }
        } else {
            while (*p && (isalnum((unsigned char)*p) || *p == '_') && ni < sizeof(macro_name) - 1) {
                macro_name[ni++] = *p++;
            }
        }
        macro_name[ni] = '\0';

        if (!macro_name[0] || (macro_name[0] == '~' && ni == 1)) {
            /* No valid macro name found */
            return 0;
        }

        /* Check for suffix pattern: .&paramname (MPW extension)
         * Example: OPCODE.&mod &opc
         * The .&mod is a suffix pattern - when called as OPCODE.ZPG, "ZPG" is passed as &mod
         * We add the suffix param as the FIRST parameter so it gets proper substitution.
         */
        char suffix_param[32] = "";
        if (*p == '.' && *(p+1) == '&') {
            p += 2;  /* Skip ".&" */
            size_t si = 0;
            while (*p && (isalnum((unsigned char)*p) || *p == '_') && si < sizeof(suffix_param) - 1) {
                suffix_param[si++] = *p++;
            }
            suffix_param[si] = '\0';
        }

        /* Skip whitespace to find parameters */
        while (*p && isspace((unsigned char)*p)) p++;

        /* Build params: prepend suffix param, then &lab, then remaining params */
        static char params_buf[256];
        const char *params;
        const char *remaining = (*p && *p != ';' && *p != '*') ? p : "";

        if (suffix_param[0] && lab_param[0]) {
            /* Both suffix and lab.  Ledger ASM-28: the LABEL comes
             * first.  This built the prototype as (suffix, lab, ...)
             * while the invocation binder below pushes the label
             * argument first and the suffix second, so every
             * parameter of a macro declared `&lab NAME.&siz &count`
             * was bound to the wrong slot -- and `&count`, having no
             * argument left, was bound to nothing at all.  That is
             * ORCA`s EQUDS, whose operand therefore vanished. */
            if (*remaining) {
                snprintf(params_buf, sizeof(params_buf), "&%s,&%s,%s", lab_param, suffix_param, remaining);
            } else {
                snprintf(params_buf, sizeof(params_buf), "&%s,&%s", lab_param, suffix_param);
            }
            params = params_buf;
        } else if (suffix_param[0]) {
            /* Just suffix */
            if (*remaining) {
                snprintf(params_buf, sizeof(params_buf), "&%s,%s", suffix_param, remaining);
            } else {
                snprintf(params_buf, sizeof(params_buf), "&%s", suffix_param);
            }
            params = params_buf;
        } else if (lab_param[0]) {
            /* Just lab */
            if (*remaining) {
                snprintf(params_buf, sizeof(params_buf), "&%s,%s", lab_param, remaining);
            } else {
                snprintf(params_buf, sizeof(params_buf), "&%s", lab_param);
            }
            params = params_buf;
        } else {
            params = *remaining ? remaining : NULL;
        }

        ctx->defining_macro = macro_begin(ctx->macros, macro_name, params);
        macro_set_argument_policy(ctx->defining_macro, filestack_macro_args(ctx->files));
        macro_set_pipe_binding(ctx->defining_macro, expr_dialect_state());   /* ASM-178 */

        /* Mark macro as having suffix pattern */
        if (ctx->defining_macro && suffix_param[0]) {
            macro_set_suffix_param(ctx->defining_macro, suffix_param);
        }
        /* Ledger ASM-28: and record the LABEL-COLUMN parameter positionally.
         * `&sectname EQUSECT &Value` has one; naming it something other than
         * `lab` used to make it an ordinary parameter that ate the first
         * argument. */
        if (ctx->defining_macro && lab_param[0]) {
            macro_set_lab_param(ctx->defining_macro);
        }
        /* Pass 2: macro already defined, skip body without re-adding */
        if (!ctx->defining_macro) {
            ctx->skip_macro_body = true;
        }
        return 0;
    }

    /* Ledger ASM-237.  ORCA/APW open code has symbolic parameters as a macro
     * body does: its variable lines set them and every other line is expanded
     * (asm_orca_forml).  Asm65816 2.1.0 FORML; HodgePodge Dialog.asm
     * `dc c'&SysDate'` is '05 Nov 91' in Apple's load file. */
    char forml_buf[1100];
    if (orca_open && ctx->options.dialect_orca && expr_get_orca_ops() &&
        strchr(line, '&') && !ctx->mlib_reading &&
        !should_skip_code(ctx) && !(ctx->open_aif_active && ctx->open_aif_skipping)) {
        if (macro_exec_open_code_var_line(ctx->macros, line))
            return 0;
        char bad[64];
        if (asm_orca_forml((macro_preproc_ctx_t *)macro_table_get_preproc(ctx->macros),
                           line, forml_buf, sizeof(forml_buf), bad, sizeof(bad)) < 0) {
            char msg[160];
            snprintf(msg, sizeof(msg), "Undefined Symbolic Parameter &%s "
                     "(ORCA/M error 22; ledger ASM-237)", bad);
            report_error(ctx, msg);
            return -1;
        }
        line = forml_buf;
    }

    /* Ledger ASM-202: in a macro library file only MACRO headers count; every
     * other line is ignored (ORCA LoadMacros, File.asm). */
    if (ctx->mlib_reading && ctx->macro_argument_depth == 0 &&
        filestack_depth(ctx->files) >= ctx->mlib_read_depth &&
        !asm_line_is_macro_directive(line))
        return 0;

    parsed_line_t parsed;
    if (parse_line(line, &config, &parsed) < 0) {
        report_error_at(ctx, parsed.error, parsed.error_column, line);
        return -1;
    }

    parsed.line_number = filestack_current_line(ctx->files);
    parsed.file_name = filestack_current_file(ctx->files);
    ctx->codegen.current_file = parsed.file_name;
    ctx->codegen.current_line = parsed.line_number;

    /* Update CREF location tracking */
    if (ctx->codegen.cref_callback) {
        ctx->codegen.cref_cur_file = parsed.file_name;
        ctx->codegen.cref_cur_line = parsed.line_number;
    }

    /* EARLY CHECK: If collecting WHILE body, collect ALL lines except WHILE/ENDWHILE */
    if (ctx->while_depth > 0 && ctx->while_stack[ctx->while_depth - 1].collecting) {
        int idx = ctx->while_depth - 1;
        /* Ledger ASM-24: the counted repeat block's own keywords must reach
         * their handlers rather than being collected as body text -- otherwise
         * a REPEAT frame can never be closed and every fixture ends with
         * "unterminated WHILE block".  `ENDR` is only exempt while a COUNTED
         * frame is open, so a RECORD's `ENDR` inside a WHILE body is still
         * collected exactly as before. */
        bool is_while_dir = (parsed.type == LINE_DIRECTIVE &&
            (strcasecmp_portable(parsed.mnemonic, "WHILE") == 0 ||
             strcasecmp_portable(parsed.mnemonic, "ENDWHILE") == 0 ||
             strcasecmp_portable(parsed.mnemonic, "ENDW") == 0 ||   /* ASM-118 */
             asm_is_repeat_open(parsed.mnemonic) ||
             (asm_is_repeat_close(parsed.mnemonic) &&
              ctx->while_stack[idx].is_repeat)));
        if (!is_while_dir) {
            /* Collect this line into WHILE body buffer */
            if (ctx->while_stack[idx].body_count < MAX_WHILE_BODY_LINES) {
                if (!ctx->while_stack[idx].body) {
                    ctx->while_stack[idx].body = (char**)malloc(64 * sizeof(char*));
                    if (!ctx->while_stack[idx].body) return -1;
                    ctx->while_stack[idx].body_capacity = 64;
                }
                if (ctx->while_stack[idx].body_count >= ctx->while_stack[idx].body_capacity) {
                    int new_cap = ctx->while_stack[idx].body_capacity * 2;
                    char **tmp = (char**)realloc(ctx->while_stack[idx].body, new_cap * sizeof(char*));
                    if (!tmp) return -1;
                    ctx->while_stack[idx].body = tmp;
                    ctx->while_stack[idx].body_capacity = new_cap;
                }
                char *dup = strdup(line);
                if (!dup) return -1;
                ctx->while_stack[idx].body[ctx->while_stack[idx].body_count++] = dup;
            }
            return 0;
        }
        /* WHILE/ENDWHILE directives fall through to be processed below */
    }

    /* Handle conditional assembly using state stack */
    bool skipping = should_skip_code(ctx);

    /* Always process IF/ELSEIF/ELSE/ENDIF even when skipping */
    if (parsed.type == LINE_DIRECTIVE) {
        if (strcasecmp_portable(parsed.mnemonic, "IF") == 0 ||
            strcasecmp_portable(parsed.mnemonic, "IFDEF") == 0 ||
            strcasecmp_portable(parsed.mnemonic, "IFNDEF") == 0) {

            /* MPW structured-assembly supports two IF forms:
             *   IF cond THEN            ; block form (requires ENDIF)
             *   IF cond GOTO label      ; inline branch form (no ENDIF)
             * The inline form must NOT push the block stack, or the macro
             * expansion ends up with an unbalanced stack at EOF. Detect
             * the GOTO keyword — with ANY whitespace (tab or space) on
             * both sides, which is how MPW formats these — and treat as
             * a non-pushing branch. */
            const char *op = parsed.operand.expr_text;
            if (op) {
                char op_upper[512];
                size_t n = 0;
                while (op[n] && n + 1 < sizeof(op_upper)) {
                    op_upper[n] = (char)toupper((unsigned char)op[n]);
                    n++;
                }
                op_upper[n] = '\0';
                /* Scan for whitespace-GOTO-whitespace */
                const char *g = op_upper;
                while ((g = strstr(g, "GOTO")) != NULL) {
                    bool left_ws = (g == op_upper) ||
                                   (g[-1] == ' ' || g[-1] == '\t');
                    bool right_ws = (g[4] == '\0' || g[4] == ' ' ||
                                     g[4] == '\t' || g[4] == '.');
                    if (left_ws && right_ws) {
                        /* Ledger ASM-33.  Not pushing the block stack was the
                         * WHOLE of what this did: the inline form returned
                         * here, so the BRANCH NEVER HAPPENED and every line it
                         * guards assembled unconditionally.  P8's MliSrc.aii
                         * closes its loader with
                         *   if loader_end-procstart = $C80 goto .loader_ok
                         *   if loader_end-procstart < $C80 goto .loader_pad
                         *   aerror 'P8 ERROR: loader overflows $2C80'
                         * so Apple's own size assertion fired on a loader that
                         * is exactly the right size, and the ds.b pad below it
                         * ran in the branch that exists to avoid it. */
                        if (skipping) return 0;   /* inside a false IF block */
                        /* Ledger ASM-171.  Nor while an earlier GOTO is
                         * skipping to its label: the line is not assembled, so
                         * its own GOTO must not retarget the skip.  Debugger's
                         * debug.aii at ThisIsRam=2 has `If ThisIsRAM = 2 goto
                         * .ApplSTART` (line 607) over `If ThisIsRAM <> 1 goto
                         * .DontRemove` (641): the skip stopped at .DontRemove
                         * and lines 654-1716 assembled. */
                        if (ctx->open_aif_active && ctx->open_aif_skipping)
                            return 0;
                        return asm_inline_goto(ctx, &parsed, op,
                                               (size_t)(g - op_upper),
                                               op + (size_t)(g - op_upper) + 4);
                    }
                    g++;
                }
            }

            if (ctx->if_depth >= MAX_IF_DEPTH) {
                report_error(ctx, "IF nesting too deep");
                return -1;
            }

            /* Push new IF level */
            int idx = ctx->if_depth++;
            ctx->if_stack[idx].in_else = false;
            ctx->if_stack[idx].taken = false;

            if (skipping) {
                /* Already skipping outer block, this IF is false */
                ctx->if_stack[idx].condition = false;
            } else {
                /* Evaluate condition */
                bool cond_result = false;
                if (strcasecmp_portable(parsed.mnemonic, "IF") == 0) {
                    /* Strip trailing MPW "THEN" keyword from expression text
                     * so the expression evaluator doesn't treat it as a
                     * (zero-valued) symbol. */
                    char cond_buf[512];
                    const char *src = parsed.operand.expr_text;
                    size_t src_len = strlen(src);
                    if (src_len >= sizeof(cond_buf)) src_len = sizeof(cond_buf) - 1;
                    memcpy(cond_buf, src, src_len);
                    cond_buf[src_len] = '\0';
                    /* Trim trailing whitespace */
                    while (src_len > 0 && (cond_buf[src_len - 1] == ' ' ||
                                           cond_buf[src_len - 1] == '\t')) {
                        cond_buf[--src_len] = '\0';
                    }
                    /* Strip trailing "THEN" (case-insensitive) if preceded
                     * by whitespace or paren. */
                    if (src_len >= 4 &&
                        (cond_buf[src_len - 4] == ' ' || cond_buf[src_len - 4] == '\t' ||
                         cond_buf[src_len - 4] == ')') &&
                        (cond_buf[src_len - 3] == 'T' || cond_buf[src_len - 3] == 't') &&
                        (cond_buf[src_len - 2] == 'H' || cond_buf[src_len - 2] == 'h') &&
                        (cond_buf[src_len - 1] == 'E' || cond_buf[src_len - 1] == 'e')) {
                        /* Actually needs 4-letter "THEN" check */
                    }
                    if (src_len >= 5) {
                        size_t tail = src_len - 4;
                        if ((cond_buf[tail - 1] == ' ' || cond_buf[tail - 1] == '\t') &&
                            strncasecmp(cond_buf + tail, "THEN", 4) == 0) {
                            cond_buf[tail - 1] = '\0';
                        }
                    }
                    expr_context_t expr_ctx = {
                        .symbols = ctx->symbols,
                        .pc = ctx->codegen.pc,
                        .segment = ctx->codegen.segment,
                        .outer_label_id = ctx->codegen.outer_label_id,
                        /* ASM-121: the PROC scope the operand and directive evaluators use */
                        .proc_scope_id = ctx->codegen.proc_scope_id,
                        .proc_local_ref = true,
                        .local_proc_scope = true,
                        .symscope = ctx->codegen.symscope,
                        .pass1 = (ctx->pass == 1)
                    };
                    expr_result_t result;
                    expr_evaluate(cond_buf, &expr_ctx, &result);
                    if (getenv("ASM_IF_DBG")) {
                        fprintf(stderr,
                                "[IF-EVAL] %s:%d pass=%d stmt=%u expr=\"%s\" "
                                "resolved=%d value=$%08X reloc=%d segment=%u\n",
                                parsed.file_name ? parsed.file_name : "?",
                                parsed.line_number, ctx->pass,
                                (unsigned)ctx->codegen.cur_stmt_idx, cond_buf,
                                result.is_resolved ? 1 : 0,
                                (unsigned)result.value,
                                result.is_relocatable ? 1 : 0,
                                (unsigned)result.segment);
                        const char *tp = cond_buf;
                        while (*tp) {
                            if (isalpha((unsigned char)*tp) || *tp == '_' ||
                                *tp == '@' || *tp == '.') {
                                char token[128];
                                size_t tn = 0;
                                while ((isalnum((unsigned char)*tp) ||
                                        *tp == '_' || *tp == '@' || *tp == '.' ||
                                        *tp == '$' || *tp == '~') &&
                                       tn + 1 < sizeof(token))
                                    token[tn++] = *tp++;
                                token[tn] = '\0';
                                symbol_t *ts = symtab_lookup(ctx->symbols, token);
                                fprintf(stderr,
                                        "[IF-SYM] name=%s found=%d value=$%08X "
                                        "type=%d flags=$%X segment=%u at=%s:%u\n",
                                        token, ts ? 1 : 0,
                                        ts ? (unsigned)ts->value : 0,
                                        ts ? (int)ts->type : -1,
                                        ts ? (unsigned)ts->flags : 0,
                                        ts ? (unsigned)ts->segment : 0,
                                        (ts && ts->file) ? ts->file : "?",
                                        ts ? (unsigned)ts->line : 0);
                            } else {
                                tp++;
                            }
                        }
                    }
                    /* R10: a forward-referenced IF condition silently evaluates
                     * FALSE on pass 1; if the symbol becomes DEFINED by pass 2
                     * the condition flips, the assembled-line set diverges, and
                     * pass-1 label addresses are wrong for pass 2 with NO
                     * diagnostic.  Detect the genuine skew without a false
                     * positive on the MPW conditional-assembly idiom (a symbol
                     * that lives in a skipped block, never resolving in EITHER
                     * pass): pass 1 RECORDS each unresolved forward-symbol-ref
                     * site; pass 2 fails loud only if the SAME site has since
                     * RESOLVED.  Corpus idioms stay unresolved in both passes ->
                     * never flagged -> golden-neutral. */
                    if (!result.is_resolved && ctx->pass == 1 &&
                        expr_is_forward_symbol_ref(cond_buf)) {
                        codegen_skew_mark(&ctx->codegen, ctx->codegen.cur_stmt_idx);
                    } else if (result.is_resolved && ctx->pass == 2 &&
                               codegen_skew_seen(&ctx->codegen,
                                                 ctx->codegen.cur_stmt_idx)) {
                        report_error(ctx, "IF condition must be resolved before "
                            "use (forward-referenced symbol resolves in pass 2 "
                            "and flips the condition between passes); define the "
                            "symbol earlier or use IFDEF/IFNDEF");
                        return -1;
                    }
                    bool amp_v;   /* ASM-145 */
                    cond_result = open_code_amp_condition(ctx, cond_buf, &amp_v)
                                  ? amp_v : (result.value != 0);
                } else if (strcasecmp_portable(parsed.mnemonic, "IFDEF") == 0) {
                    cond_result = symtab_is_defined(ctx->symbols, parsed.operand.expr_text);
                } else { /* IFNDEF */
                    cond_result = !symtab_is_defined(ctx->symbols, parsed.operand.expr_text);
                }
                ctx->if_stack[idx].condition = cond_result;
                if (cond_result) {
                    ctx->if_stack[idx].taken = true;
                }
            }
            return 0;

        } else if (strcasecmp_portable(parsed.mnemonic, "ELSEIF") == 0) {
            if (ctx->if_depth == 0) {
                report_error(ctx, "ELSEIF without IF");
                return -1;
            }

            int idx = ctx->if_depth - 1;

            /* Check if parent levels are skipping */
            bool parent_skip = false;
            for (int i = 0; i < idx; i++) {
                if (ctx->if_stack[i].in_else) {
                    if (ctx->if_stack[i].taken) { parent_skip = true; break; }
                } else {
                    if (!ctx->if_stack[i].condition) { parent_skip = true; break; }
                }
            }

            if (parent_skip) {
                /* Parent is skipping, keep current state */
                ctx->if_stack[idx].condition = false;
            } else if (ctx->if_stack[idx].taken) {
                /* Already took a branch, skip this ELSEIF */
                ctx->if_stack[idx].condition = false;
            } else {
                /* No branch taken yet, evaluate ELSEIF condition */
                expr_context_t expr_ctx = {
                    .symbols = ctx->symbols,
                    .pc = ctx->codegen.pc,
                    .segment = ctx->codegen.segment,
                    .outer_label_id = ctx->codegen.outer_label_id,
                    /* ASM-121: the PROC scope the operand and directive evaluators use */
                    .proc_scope_id = ctx->codegen.proc_scope_id,
                    .proc_local_ref = true,
                    .local_proc_scope = true,
                    .symscope = ctx->codegen.symscope,
                    .pass1 = (ctx->pass == 1)
                };
                expr_result_t result;
                expr_evaluate(parsed.operand.expr_text, &expr_ctx, &result);
                /* R10: same record-in-pass-1 / detect-in-pass-2 skew guard as
                 * the IF path (golden-neutral; MPW never-resolving forms stay
                 * silently false). */
                if (!result.is_resolved && ctx->pass == 1 &&
                    expr_is_forward_symbol_ref(parsed.operand.expr_text)) {
                    codegen_skew_mark(&ctx->codegen, ctx->codegen.cur_stmt_idx);
                } else if (result.is_resolved && ctx->pass == 2 &&
                           codegen_skew_seen(&ctx->codegen,
                                             ctx->codegen.cur_stmt_idx)) {
                    report_error(ctx, "ELSEIF condition must be resolved before "
                        "use (forward-referenced symbol resolves in pass 2 and "
                        "flips the condition between passes); define the symbol "
                        "earlier or use IFDEF/IFNDEF");
                    return -1;
                }
                bool amp_v;   /* ASM-145 */
                bool cond_result = open_code_amp_condition(ctx, parsed.operand.expr_text, &amp_v)
                                   ? amp_v : (result.value != 0);
                ctx->if_stack[idx].condition = cond_result;
                if (cond_result) {
                    ctx->if_stack[idx].taken = true;
                }
            }
            return 0;

        } else if (strcasecmp_portable(parsed.mnemonic, "ELSE") == 0) {
            if (ctx->if_depth == 0) {
                report_error(ctx, "ELSE without IF");
                return -1;
            }

            int idx = ctx->if_depth - 1;
            if (ctx->if_stack[idx].in_else) {
                report_error(ctx, "duplicate ELSE for same IF block");
                return -1;
            }
            ctx->if_stack[idx].in_else = true;
            return 0;

        } else if (strcasecmp_portable(parsed.mnemonic, "ENDIF") == 0 ||
                   strcasecmp_portable(parsed.mnemonic, "FI") == 0) {
            if (ctx->if_depth == 0) {
                report_error(ctx, "ENDIF without IF");
                return -1;
            }
            ctx->if_depth--;
            return 0;

        } else if (asm_is_repeat_open(parsed.mnemonic)) {
            /* Ledger ASM-24.  REPEAT/REPT/TIMES ... ENDR/ENDREP was entirely
             * non-functional: `REPT` and `TIMES` were rejected by the parser
             * whitelist, `ENDREP` likewise, and `REPEAT` parsed without
             * repeating -- so `REPT 3 / nop / ENDR` emitted ONE nop.  The errors
             * it did raise ("ENDR without matching RECORD") named the wrong
             * construct, which is why the row read as an unimplemented feature
             * rather than a body silently assembled once.
             *
             * A repeat is a WHILE whose condition is a countdown, so it reuses
             * that machinery entirely: collect the body, then replay it N times.
             * `repeat_count` distinguishes the two frames -- 0 is a condition
             * WHILE, >0 a counted repeat -- which is also what lets ENDR stay
             * unambiguous (see the ENDR handling below). */
            if (ctx->while_depth > 0 && ctx->while_stack[ctx->while_depth - 1].skipping) {
                ctx->while_stack[ctx->while_depth - 1].nested_while_count++;
                return 0;
            }
            if (ctx->while_depth > 0 && ctx->while_stack[ctx->while_depth - 1].collecting) {
                /* Nested inside a collecting loop: it is body text, not ours. */
                int idx = ctx->while_depth - 1;
                if (!asm_while_collect_line(ctx, idx, line)) return -1;
                ctx->while_stack[idx].nested_while_count++;
                return 0;
            }
            if (ctx->while_depth >= MAX_WHILE_DEPTH) {
                report_error(ctx, "REPEAT nesting too deep");
                return -1;
            }

            int new_idx = ctx->while_depth++;
            ctx->while_stack[new_idx].condition[0] = '\0';
            ctx->while_stack[new_idx].body = NULL;
            ctx->while_stack[new_idx].body_count = 0;
            ctx->while_stack[new_idx].body_capacity = 0;
            ctx->while_stack[new_idx].nested_while_count = 0;
            ctx->while_stack[new_idx].repeat_count = 0;
            /* A COUNT of zero is a legal repeat that assembles nothing, so the
             * frame must be identifiable as a repeat independently of it --
             * otherwise `REPT 0 ... ENDR` leaves the ENDR looking for a RECORD. */
            ctx->while_stack[new_idx].is_repeat = true;
            ctx->while_stack[new_idx].collecting = false;
            ctx->while_stack[new_idx].skipping = true;

            if (!skipping) {
                expr_context_t expr_ctx = {
                    .symbols = ctx->symbols,
                    .pc = ctx->codegen.pc,
                    .segment = ctx->codegen.segment,
                    .outer_label_id = ctx->codegen.outer_label_id,
                    /* ASM-121: the PROC scope the operand and directive evaluators use */
                    .proc_scope_id = ctx->codegen.proc_scope_id,
                    .proc_local_ref = true,
                    .local_proc_scope = true,
                    .symscope = ctx->codegen.symscope,
                    .pass1 = (ctx->pass == 1)
                };
                expr_result_t result;
                const char *cnt = parsed.operand.expr_text;
                expr_evaluate(cnt, &expr_ctx, &result);
                /* A count that cannot be resolved is not a zero-iteration loop:
                 * it is a body that would silently vanish.  Say so. */
                if (!result.is_resolved) {
                    report_error(ctx, "REPEAT count must be resolved where it is "
                                      "written (it decides how many times the "
                                      "body is assembled)");
                    ctx->while_stack[new_idx].skipping = true;
                } else if (result.value < 0) {
                    report_error(ctx, "REPEAT count is negative");
                    ctx->while_stack[new_idx].skipping = true;
                } else if (result.value == 0) {
                    /* Zero repetitions is legal and means "skip the body". */
                    ctx->while_stack[new_idx].skipping = true;
                } else {
                    ctx->while_stack[new_idx].repeat_count = (int)result.value;
                    ctx->while_stack[new_idx].collecting = true;
                    ctx->while_stack[new_idx].skipping = false;
                }
            }
            return 0;
        } else if (strcasecmp_portable(parsed.mnemonic, "WHILE") == 0) {
            /* WHILE directive - structured loop */
            
            /* Check if we're inside a skipping WHILE (condition was false) */
            if (ctx->while_depth > 0 && ctx->while_stack[ctx->while_depth - 1].skipping) {
                /* Already skipping outer WHILE, just track nesting */
                ctx->while_stack[ctx->while_depth - 1].nested_while_count++;
                return 0;
            }

            /* Check if we're inside a collecting WHILE - just collect, don't push new level */
            if (ctx->while_depth > 0 && ctx->while_stack[ctx->while_depth - 1].collecting) {
                /* Add line to body and track nested WHILE count */
                int idx = ctx->while_depth - 1;
                if (ctx->while_stack[idx].body_count < MAX_WHILE_BODY_LINES) {
                    if (!ctx->while_stack[idx].body) {
                        ctx->while_stack[idx].body = (char**)malloc(64 * sizeof(char*));
                        if (!ctx->while_stack[idx].body) return -1;
                        ctx->while_stack[idx].body_capacity = 64;
                    }
                    if (ctx->while_stack[idx].body_count >= ctx->while_stack[idx].body_capacity) {
                        int new_cap = ctx->while_stack[idx].body_capacity * 2;
                        char **tmp = (char**)realloc(ctx->while_stack[idx].body, new_cap * sizeof(char*));
                        if (!tmp) return -1;
                        ctx->while_stack[idx].body = tmp;
                        ctx->while_stack[idx].body_capacity = new_cap;
                    }
                    char *dup = strdup(line);
                    if (!dup) return -1;
                    ctx->while_stack[idx].body[ctx->while_stack[idx].body_count++] = dup;
                }
                /* Track nested WHILE for matching ENDWHILEs */
                ctx->while_stack[idx].nested_while_count++;
                return 0;
            }
            
            /* Not inside another WHILE - push new level */
            if (ctx->while_depth >= MAX_WHILE_DEPTH) {
                report_error(ctx, "WHILE nesting too deep");
                return -1;
            }

            /* Evaluate WHILE condition */
            int new_idx = ctx->while_depth++;
            safe_strcpy(ctx->while_stack[new_idx].condition, parsed.operand.expr_text, sizeof(ctx->while_stack[new_idx].condition));
            ctx->while_stack[new_idx].body = NULL;
            ctx->while_stack[new_idx].body_count = 0;
            ctx->while_stack[new_idx].body_capacity = 0;
            ctx->while_stack[new_idx].nested_while_count = 0;
            ctx->while_stack[new_idx].repeat_count = 0;
            ctx->while_stack[new_idx].is_repeat = false;

            if (!skipping) {
                expr_context_t expr_ctx = {
                    .symbols = ctx->symbols,
                    .pc = ctx->codegen.pc,
                    .segment = ctx->codegen.segment,
                    .outer_label_id = ctx->codegen.outer_label_id,
                    /* ASM-121: the PROC scope the operand and directive evaluators use */
                    .proc_scope_id = ctx->codegen.proc_scope_id,
                    .proc_local_ref = true,
                    .local_proc_scope = true,
                    .symscope = ctx->codegen.symscope,
                    .pass1 = (ctx->pass == 1)
                };
                expr_result_t result;
                expr_evaluate(ctx->while_stack[new_idx].condition, &expr_ctx, &result);
                bool cond_result = (result.value != 0);

                if (cond_result) {
                    /* Condition true - start collecting body lines */
                    ctx->while_stack[new_idx].collecting = true;
                    ctx->while_stack[new_idx].skipping = false;
                } else {
                    /* Condition false - skip to ENDWHILE */
                    ctx->while_stack[new_idx].collecting = false;
                    ctx->while_stack[new_idx].skipping = true;
                }
            } else {
                /* Outer IF is skipping - mark this WHILE as skipping too */
                ctx->while_stack[new_idx].collecting = false;
                ctx->while_stack[new_idx].skipping = true;
            }
            return 0;

        } else if (strcasecmp_portable(parsed.mnemonic, "ENDWHILE") == 0 ||
                   strcasecmp_portable(parsed.mnemonic, "ENDW") == 0 ||   /* ASM-118 */
                   (asm_is_repeat_close(parsed.mnemonic) &&
                    ctx->while_depth > 0 &&
                    ctx->while_stack[ctx->while_depth - 1].is_repeat)) {
            /* Ledger ASM-24.  `ENDR` closes a RECORD *or* a REPEAT, and the
             * ambiguity is only apparent: the innermost open construct wins,
             * as it does in ORCA.  The `repeat_count > 0` guard is what makes
             * that decidable here -- an `ENDR` with no counted repeat frame
             * open falls through to the RECORD handling untouched, so the
             * record path is byte-unchanged.  `ENDREP`/`ENDREPEAT` are
             * unambiguous but take the same route. */
            /* ENDWHILE directive - end structured loop */
            if (ctx->while_depth == 0) {
                report_error(ctx, "ENDWHILE without WHILE");
                return -1;
            }

            int idx = ctx->while_depth - 1;

            /* Check for nested WHILE that we're tracking (during collecting or skipping) */
            if (ctx->while_stack[idx].nested_while_count > 0) {
                /* This ENDWHILE belongs to a nested WHILE, not the current one */
                if (ctx->while_stack[idx].collecting) {
                    /* Collecting - add to body */
                    if (ctx->while_stack[idx].body_count < MAX_WHILE_BODY_LINES) {
                        if (!ctx->while_stack[idx].body) {
                            ctx->while_stack[idx].body = (char**)malloc(64 * sizeof(char*));
                            if (!ctx->while_stack[idx].body) return -1;
                            ctx->while_stack[idx].body_capacity = 64;
                        }
                        if (ctx->while_stack[idx].body_count >= ctx->while_stack[idx].body_capacity) {
                            int new_cap = ctx->while_stack[idx].body_capacity * 2;
                            char **tmp = (char**)realloc(ctx->while_stack[idx].body, new_cap * sizeof(char*));
                            if (!tmp) return -1;
                            ctx->while_stack[idx].body = tmp;
                            ctx->while_stack[idx].body_capacity = new_cap;
                        }
                        char *dup = strdup(line);
                        if (!dup) return -1;
                        ctx->while_stack[idx].body[ctx->while_stack[idx].body_count++] = dup;
                    }
                }
                ctx->while_stack[idx].nested_while_count--;
                return 0;
            }

            if (ctx->while_stack[idx].skipping) {
                /* Was skipping due to false condition - just pop and continue */
                ctx->while_depth--;
                if (ctx->while_stack[idx].body) {
                    for (int i = 0; i < ctx->while_stack[idx].body_count; i++) {
                        free(ctx->while_stack[idx].body[i]);
                    }
                    free(ctx->while_stack[idx].body);
                    ctx->while_stack[idx].body = NULL;
                }
                return 0;
            }

            /* Was collecting: replay the body.  A counted REPEAT runs a fixed
             * number of times (ASM-24); a WHILE re-evaluates its condition. */
            if (ctx->while_stack[idx].collecting && ctx->while_stack[idx].body_count > 0) {
                int max_iterations = 10000;  /* Prevent infinite loops */
                int iteration = 0;
                int repeat_left = ctx->while_stack[idx].repeat_count;

                /* Stop collecting during replay so body lines get executed */
                ctx->while_stack[idx].collecting = false;

                while (iteration++ < max_iterations) {
                    if (repeat_left > 0) {
                        if (repeat_left-- == 0) break;
                    } else {
                        /* Re-evaluate condition */
                        expr_context_t expr_ctx = {
                            .symbols = ctx->symbols,
                            .pc = ctx->codegen.pc,
                            .segment = ctx->codegen.segment,
                            .outer_label_id = ctx->codegen.outer_label_id,
                            /* ASM-121: the PROC scope the operand and directive evaluators use */
                            .proc_scope_id = ctx->codegen.proc_scope_id,
                            .proc_local_ref = true,
                            .local_proc_scope = true,
                            .symscope = ctx->codegen.symscope,
                            .pass1 = (ctx->pass == 1)
                        };
                        expr_result_t result;
                        expr_evaluate(ctx->while_stack[idx].condition, &expr_ctx, &result);
                        if (result.value == 0) break;  /* Condition false */
                    }

                    for (int i = 0; i < ctx->while_stack[idx].body_count; i++) {
                        process_line(ctx, ctx->while_stack[idx].body[i]);
                    }
                    if (ctx->while_stack[idx].repeat_count > 0 && repeat_left <= 0) break;
                }

                if (iteration >= max_iterations) {
                    report_error(ctx, ctx->while_stack[idx].repeat_count > 0
                                 ? "REPEAT exceeded maximum iterations"
                                 : "WHILE loop exceeded maximum iterations (possible infinite loop)");
                }
            }
            
            /* Pop WHILE level and free body */
            ctx->while_depth--;
            if (ctx->while_stack[idx].body) {
                for (int i = 0; i < ctx->while_stack[idx].body_count; i++) {
                    free(ctx->while_stack[idx].body[i]);
                }
                free(ctx->while_stack[idx].body);
                ctx->while_stack[idx].body = NULL;
            }
            ctx->while_stack[idx].body_count = 0;
            ctx->while_stack[idx].collecting = false;
            ctx->while_stack[idx].repeat_count = 0;
            ctx->while_stack[idx].is_repeat = false;
            return 0;
        }
    }

    /* Check if we're collecting WHILE body lines */
    if (ctx->while_depth > 0) {
        int idx = ctx->while_depth - 1;
        if (ctx->while_stack[idx].collecting) {
            /* Add line to body buffer (except WHILE/ENDWHILE which are handled above) */
            if (ctx->while_stack[idx].body_count < MAX_WHILE_BODY_LINES) {
                if (!ctx->while_stack[idx].body) {
                    ctx->while_stack[idx].body = (char**)malloc(64 * sizeof(char*));
                    if (!ctx->while_stack[idx].body) return -1;
                    ctx->while_stack[idx].body_capacity = 64;
                }
                if (ctx->while_stack[idx].body_count >= ctx->while_stack[idx].body_capacity) {
                    int new_cap = ctx->while_stack[idx].body_capacity * 2;
                    char **tmp = (char**)realloc(ctx->while_stack[idx].body, new_cap * sizeof(char*));
                    if (!tmp) return -1;
                    ctx->while_stack[idx].body = tmp;
                    ctx->while_stack[idx].body_capacity = new_cap;
                }
                char *dup = strdup(line);
                if (!dup) return -1;
                ctx->while_stack[idx].body[ctx->while_stack[idx].body_count++] = dup;
            }
            return 0;  /* Don't process yet - collecting */
        }
        if (ctx->while_stack[idx].skipping) {
            return 0;  /* Skip this line */
        }
    }

    /* Skip non-conditional lines when in skipped branch */
    if (skipping) {
        return 0;
    }


    /* Handle label - skip for directives that define their own symbols.
     * EQU/SET define the label with a computed value.
     * START/PROC/DATA/PRIVATE/PRIVDATA reset gen->pc first, then define
     * the label at the new PC.  If we define it here (before the directive
     * handler runs), it gets the STALE pc from the end of the previous
     * segment, and the subsequent symtab_define inside the directive
     * handler silently fails (MULTIDEF) leaving the wrong value. */
    /* ORCA/M DSECT is an alternate, non-emitting location counter rather than
     * a paired section.  A real instruction ends the run of dummy field
     * declarations and resumes the physical code PC before its label is
     * defined.  This is required by GS/OS stack-frame idioms such as
     * `dsect 3 / @handle long / @pointer long / @nextCtl lda ...`. */
    if (ctx->codegen.in_dsect && parsed.type == LINE_INSTRUCTION) {
        ctx->codegen.pc = ctx->codegen.dsect_saved_pc;
        ctx->codegen.in_dsect = false;
        ctx->codegen.dsect_name[0] = '\0';
    }

    /* Consume an ORCA AIF/AGO target as preprocessor control flow.  Targets
     * never enter the emitted symbol namespace, whether or not the jump was
     * taken. */
    if (ctx->open_aif_active && parsed.has_label &&
        strcasecmp_portable(parsed.label, ctx->open_aif_target) == 0) {
        if (getenv("ASM_AIF_DBG")) {
            fprintf(stderr, "[AIF-TARGET] %s:%d target=%s taken=%d\n",
                    parsed.file_name ? parsed.file_name : "?",
                    parsed.line_number, ctx->open_aif_target,
                    ctx->open_aif_skipping ? 1 : 0);
        }
        ctx->open_aif_active = false;
        ctx->open_aif_skipping = false;
        ctx->open_aif_target[0] = '\0';
        return 0;
    }
    if (ctx->open_aif_active && ctx->open_aif_skipping)
        return 0;

    /* A bare `GOTO .label` outside a macro is an unconditional open-code jump:
     * the lines up to the target label are not assembled and the label itself
     * never reaches the symbol table (the same skip state `IF c GOTO` uses,
     * with a taken decision that needs no recording).  It used to fall to the
     * DIR_AGO placeholder and do nothing, so the lines it guards assembled
     * anyway (FIRST_PRINCIPLES 1.4, 11 corpus files).  A GOTO in a false IF
     * block is not executed.  MPW 3.0 Assembler Reference p. 176: outside a
     * macro GOTO jumps only forward, to a label "defined in subsequent
     * statements". */
    if (parsed.type == LINE_DIRECTIVE &&
        strcasecmp_portable(parsed.mnemonic, "GOTO") == 0 &&
        !should_skip_code(ctx)) {
        const char *op = parsed.operand.expr_text;
        if (!open_branch_token(op, ctx->open_aif_target,
                               sizeof(ctx->open_aif_target))) {
            report_error(ctx, "GOTO requires a target label");
            return -1;
        }
        ctx->open_aif_active = true;
        ctx->open_aif_skipping = true;
        open_aif_note_origin(ctx, true);
        return 0;
    }

    /* Ledger ASM-191.  Open-code AIF and AGO (orca_open_branch above).  They
     * are ORCA/M and APW directives.  The MPW assembler has neither: outside
     * a macro it branches with `IF condition GOTO label` and `GOTO label`
     * (MPW 3.0 Assembler Reference p. 176), so in an MPW file they are an
     * error, not a silently ignored line.  Inside a false IF block the line is
     * not assembled, so it does not branch. */
    if (parsed.type == LINE_DIRECTIVE &&
        (strcasecmp_portable(parsed.mnemonic, "AIF") == 0 ||
         strcasecmp_portable(parsed.mnemonic, "AGO") == 0) &&
        !should_skip_code(ctx)) {
        if (!expr_get_orca_ops()) {
            const char *d = strcasecmp_portable(parsed.mnemonic, "AIF") == 0
                          ? "AIF" : "AGO";
            char msg[320];
            snprintf(msg, sizeof(msg),
                     "%s is not an MPW IIGS directive: outside a macro MPW "
                     "branches with `IF condition GOTO .label` or `GOTO .label` "
                     "(MPW 3.0 Assembler Reference p. 176); %s is ORCA/M and APW",
                     d, d);
            report_error(ctx, msg);
            return -1;
        }
        return orca_open_aif_ago(ctx, &parsed);
    }

    /* Ledger ASM-25.  A user-defined macro overrides a same-named DIRECTIVE.
     *
     * The instruction path has done this since the beginning ("user macros
     * override built-in mnemonics (MPW behavior)", see LINE_INSTRUCTION below);
     * the directive path did it for exactly two names, _GSOSREC and _GSOSCALL,
     * added when those keywords broke three GS/OS files.  That was the same bug
     * with a two-name patch.
     *
     * The idiom this breaks is the ORCA stack-frame template, which every
     * `all.macros` in the 6.0.1 tree ships:
     *
     *          DefineStack              MACRO
     *  CurPtr  LONG              -->    &lab LONG
     *  RoutinePtr LONG                  &lab equ DummyPC
     *          ...                      DummyPC SET DummyPC+4
     *          lda [RoutinePtr],y       MEND
     *
     * `LONG` is also asmiigs's ORCA width directive, so `RoutinePtr LONG` set
     * the width flag and defined RoutinePtr at the current PC -- a RELOCATABLE
     * code address -- instead of the small direct-page offset the macro
     * computes.  `lda [RoutinePtr],y` then dereferenced a truncated pointer.
     * That is the same wrong-bytes-with-exit-0 shape as RT-02, and it is why
     * the ASM-02 guard (which refuses a relocatable [dp] operand) fires on 30
     * modules of untouched Apple source: the guard is right, the classification
     * was wrong.
     *
     * Reclassify here -- after all preprocessor control flow, before the label
     * pre-pass -- so every downstream stage sees a macro call, including the
     * label handling below. */
    bool macro_shadows_directive = false;
    if (parsed.type == LINE_DIRECTIVE &&
        !asm_directive_is_structural(parsed.mnemonic) &&
        !asm_directive_macro_engine_gap(parsed.mnemonic) &&
        !(expr_get_orca_ops() && asm_orca_directive(parsed.mnemonic)) &&   /* ASM-188 */
        asm_find_macro_suffixed(ctx->macros, parsed.mnemonic)) {
        parsed.type = LINE_MACRO_CALL;
        macro_shadows_directive = true;
        if (getenv("ASM_MACRO_OVERRIDE_DBG"))
            fprintf(stderr, "[MACRO-OVER] %s:%d %s\n",
                    parsed.file_name ? parsed.file_name : "?",
                    parsed.line_number, parsed.mnemonic);
    }

    /* A RECORD without ENDR ends at the start of the next code module, the next
     * RECORD (dir_structure.c) or END: MPW 3.0 Assembler Reference p. 64, "until
     * the next ENDR or until the start of the next code module (PROC, FUNC,
     * MAIN), the next data module or template (RECORD), or the end of the
     * assembly (END)".  RECORD is MPW-only (ORCA/M 2.0 and the APW Assembler
     * Reference have no RECORD), so START/PRIVATE/DATA/PRIVDATA only matter
     * to a file that mixes the dialects.  Do this before label handling so
     * later code labels are not misclassified as members of the last block.
     *
     * Ledger ASM-189: an INSTRUCTION does not end a record.  "Data modules may
     * contain only directives" (p. 64), and a template holds DS, ORG, ALIGN, EQU
     * and SET (p. 76), so an instruction inside either is an error; Rosetta
     * used to end the record silently.  No 6.0.1 source puts one there.  The
     * record is still closed, so the rest of the file reports its own errors. */
    if ((ctx->codegen.in_record || ctx->codegen.in_data_record) &&
        parsed.type == LINE_INSTRUCTION && ctx->pass == 1) {
        char msg[512];   /* EXT-07: mnemonic + record name never cut */
        snprintf(msg, sizeof msg,
                 "instruction '%s' inside RECORD %s: a data module or template "
                 "holds only directives -- end it with ENDR (MPW Assembler "
                 "Reference pp. 64, 76; ledger ASM-189)",
                 parsed.mnemonic[0] ? parsed.mnemonic : "?",
                 ctx->codegen.record_name[0] ? ctx->codegen.record_name : "(unnamed)");
        report_error(ctx, msg);
    }
    if ((ctx->codegen.in_record || ctx->codegen.in_data_record) &&
        (parsed.type == LINE_INSTRUCTION ||
         (parsed.type == LINE_DIRECTIVE &&
          (strcasecmp_portable(parsed.mnemonic, "PROC") == 0 ||
           strcasecmp_portable(parsed.mnemonic, "FUNC") == 0 ||
           strcasecmp_portable(parsed.mnemonic, "START") == 0 ||
           strcasecmp_portable(parsed.mnemonic, "PRIVATE") == 0 ||
           strcasecmp_portable(parsed.mnemonic, "DATA") == 0 ||
           strcasecmp_portable(parsed.mnemonic, "PRIVDATA") == 0)))) {
        ctx->codegen.in_record = false;
        if (ctx->codegen.in_data_record)
            codegen_data_record_scope_close(&ctx->codegen);   /* ASM-152 */
        ctx->codegen.in_data_record = false;
        ctx->codegen.record_decrement = false;
        ctx->codegen.record_name[0] = '\0';
    }

    /* Advance the @-local scope boundary in both passes whenever we see
     * a non-local label in the source.  Pass 1 is where the actual symbol
     * table entries are created; pass 2 only emits code.  Both passes
     * need the scope counter to climb at the same rate for @-label
     * lookups to resolve to the correct per-subroutine definition.
     *
     * GSOS61-34: an EQU/SET/GEQU name is a value, not a code label.  Opening
     * a new @ scope on `sizeA equ @end-@start` made the operand look @end and
     * @start up in a scope that did not contain them, so the equate stored 0
     * with exit 0 while `dc.l @end-@start` on the previous line stored 8.
     * The value is evaluated in the scope the line was reached in. */
    /* A value directive's label (EQU, =, GEQU ...) ends the @ scope exactly as a
     * code label does, but only AFTER its operand has been evaluated: the operand
     * is looked up in the scope the line was reached in (GSOS61-34), the next
     * line is in a new one.  FIRST_PRINCIPLES 1.1: 41 corpus files redefine
     * @name after an EQU line and cannot be explained if an EQU never ends the
     * scope.  SET variables, &macro variables and . locals are not labels. */
    if (ctx->codegen.pending_scope_advance) {
        ctx->codegen.pending_scope_advance = false;
        codegen_advance_outer_label(&ctx->codegen);
    }
    bool value_directive = parsed.type == LINE_DIRECTIVE &&
                           asm_value_directive(parsed.mnemonic);
    /* Ledger ASM-192.  `_name` and `~name` are ordinary labels (ORCA/M: "_ and ~ are considered
     * alphabetic", Asm65816 2.1.0 Forml.asm:120), so under the MPW rule -- an @-label's scope "extends
     * ... to the nearest label that doesn't begin with @" (MPW 3.0 p. 17) -- they end it.  Measured on
     * Window.a: 0 instruction rows differ from the scope oracle with this rule, 95 without.  They stay
     * PROC-local symbols (is_local).  The ROSETTA_UNDERSCORE_ENDS_SCOPE=0 opt-out is gone. */
    bool plain_label = parsed.has_label && (!parsed.is_local ||
        parsed.label[0] == '_' || parsed.label[0] == '~');
    if (plain_label && !value_directive) {
        codegen_advance_outer_label(&ctx->codegen);
    } else if (plain_label && value_directive &&
               parsed.label[0] != '&' && parsed.label[0] != '.' &&
               !asm_is_set_directive(parsed.mnemonic)) {
        ctx->codegen.pending_scope_advance = true;
    }

    if (parsed.has_label && (ctx->pass == 1 || ctx->codegen.layout_only)) {
        bool skip_label = false;
        /* RECORD member labels describe template offsets, never physical-PC
         * labels. The data handlers create their qualified symbols. */
        if (ctx->codegen.in_record)
            skip_label = true;
        /* Ledger ASM-189 removed the ROSETTA_MPW_RECORDS=1 path here, which
         * defined each template field label as a bare weak absolute equate ("MPW
         * `with` semantics collapsed to a global equate").  No original assembler
         * does that: MPW reaches a field as rec.field or inside WITH (MPW 3.0
         * Assembler Reference pp. 81-82), ORCA/M and APW have no RECORD.  Six
         * corpus modules stopped assembling with it.  Template fields are
         * defined by the data handlers (in_record above). */
        if (!skip_label && parsed.type == LINE_DIRECTIVE) {
            if (strcasecmp_portable(parsed.mnemonic, "EQU") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "=") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "SET") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "SETA") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "SETC") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "SETB") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "EQUDS") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "EQUDS.B") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "EQUDS.W") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "EQUDS.A") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "EQUDS.L") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "EQUSECT") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "EQUORG") == 0 ||
                /* Global equates define the label with a value, not at PC */
                strcasecmp_portable(parsed.mnemonic, "GEQU") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "GLOBALEQU") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "GEQUATE") == 0 ||
                /* Segment directives reset PC before defining the label */
                strcasecmp_portable(parsed.mnemonic, "START") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "PROC") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "FUNC") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "PROCNAME") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "DATA") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "PRIVATE") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "PRIVDATA") == 0 ||
                /* ASM-123: the stack's label belongs to the ~direct segment */
                strcasecmp_portable(parsed.mnemonic, "STACKDP") == 0) {
                skip_label = true;
            }
            if (strcasecmp_portable(parsed.mnemonic, "RECORD") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "REC") == 0)
                skip_label = true;
        }
        /* MACRO-LAB-DEFER (default ON since ASM-83; =0 disables): a macro call whose macro consumes
         * the source label (a &lab/&label first param) — the macro BODY defines the
         * label: as a code label at the expansion PC (identical to pre-defining it
         * here), OR via `&label equ VALUE` for an equate-generating macro (e.g.
         * GQuit's PointAddress, which computes an SHR screen address $E12000+...).
         * Pre-defining the label at PC here makes that body `equ` a MULTIDEF that is
         * silently ignored, so the label wrongly keeps the code address instead of
         * the computed value (the GQuit prog_draw_start=$745F-not-$E157E9 bug that
         * makes add_progress corrupt kernel code). Defer to the body.  (It was
         * default-OFF until ASM-83; the measurement is in the comment below.) */
        /* ASM-25: a macro that SHADOWS A DIRECTIVE and consumes the label
         * always defers -- unconditionally, not behind the env gate below.
         * `RoutinePtr LONG` must get its value from the macro body's
         * `&lab equ DummyPC`; pre-defining it at PC here makes that a silently
         * ignored MULTIDEF and restores the exact defect this fixes.  Scoped to
         * reclassified lines so no existing macro call changes behaviour. */
        if (!skip_label && macro_shadows_directive) {
            /* Ledger ASM-28: the SUFFIXED form has to match here too.
             * A plain macro_find missed `EQUDS.L`, so its label was
             * pre-defined at the PC and the body's `&lab equ $E10F6F`
             * became a silently ignored MULTIDEF -- leaving the equate
             * as a LABEL in the enclosing segment.  Every reference to
             * it then emitted an INTERSEG relocation against an ABSOLUTE
             * bank-$E1 hardware address, which the linker would relocate.
             * The bare `EQUDS *` form did match, so within one section
             * some hooks were absolute and the rest were not. */
            macro_def_t *sm = asm_find_macro_suffixed(ctx->macros, parsed.mnemonic);
            if (sm && macro_has_lab_param(sm)) skip_label = true;
        }
        /* Ledger ASM-83: default ON.  Measured over the 323 corpus
         * invocations: 318 objects identical, 5 lose relocation records
         * and nothing else (GQuit's PointAddress equates, stack-frame
         * direct-page offsets in FrameControl, ControlMgr, NewCalls,
         * PixelMap2Rgn); no listing byte or address moves.  The `=0`
         * switch to the old pre-definition at PC was removed by ASM-184. */
        /* Only a line that reaches the macro: a directive the macro does not
         * override (an ORCA/M directive in an ORCA file, a structural name) keeps the
         * directive's own label rule. */
        if (!skip_label && parsed.type != LINE_DIRECTIVE) {
            macro_def_t *lm = asm_find_macro_suffixed(ctx->macros, parsed.mnemonic);
            if (lm && macro_has_lab_param(lm)) skip_label = true;
        }
        /* Ledger ASM-247.  An @-label is not a member of the data record: its
         * scope runs from the nearest preceding label that does not begin with @
         * to the next one (MPW 3.0 Assembler Reference p. 17), so the same
         * @-name recurs under each outer label (`cancelItem` ... `@Title`,
         * `okItem` ... `@Title` in the printer drivers' DialogDataRec).  A
         * `Record.@name` qualified spelling joined those scopes into one name, a
         * MULTIDEF frozen at the first.  The @-label takes the ordinary,
         * outer-label-scoped definition below, as it does in a code module. */
        if (!skip_label && ctx->codegen.in_data_record &&
            ctx->codegen.record_name[0] && parsed.label[0] != '@') {
            char qualified[160];
            snprintf(qualified, sizeof(qualified), "%s.%s",
                     ctx->codegen.record_name, parsed.label);
            if (codegen_define_label(&ctx->codegen, qualified, false) < 0) {
                char err[256];   /* EXT-07 */
                snprintf(err, sizeof(err), "Cannot define data-record member '%s'",
                         qualified);
                report_error(ctx, err);
            } else {
                /* ASM-152: in the record's own scope (see SYMF_DATA_MEMBER). */
                symbol_t *dm = symtab_lookup(ctx->symbols, qualified);
                if (dm) dm->flags |= SYMF_DATA_MEMBER;
            }
            /* Bare member spelling is a one-time compatibility fallback;
             * qualified Record.member is authoritative when field names recur
             * across adjacent parameter blocks. */
            /* Ledger ASM-40.  `!raw` conflated two different rules: "do not
             * shadow a symbol the user already defined" and "define this
             * alias once, ever".  The second froze the bare spelling at its
             * PASS 1 value while `codegen_define_label` kept the qualified
             * one current, so the two disagreed by however far the record
             * moved between passes -- measured on the ORCA fixture as
             * `other_cell` = 6 against `ExportedData.other_cell` = $14, two
             * different coordinate systems for one member.  SYMF_WEAK marks
             * the aliases this code created, so re-defining those is safe
             * and a user's own `data_cell equ 10` still wins.
             */
            /* Ledger ASM-72.  An IMPORT is a declaration, not a user
             * definition: MSDos's `system_call PROC` imports `sys_tbl` and
             * the `dispatch_tables Record` after it defines it.  Skipping the
             * bare name left it an import of value 0, so `max_sys equ
             * *-sys_tbl` was the record's offset in the file.  A definition in
             * this assembly satisfies the import, as a PROC label does. */
            symbol_t *raw = symtab_lookup(ctx->symbols, parsed.label);
            if (!raw || (raw->flags & SYMF_FORWARD) ||
                (raw->flags & SYMF_WEAK) || raw->type == SYM_EXTERNAL) {
                codegen_define_label(&ctx->codegen, parsed.label,
                                     parsed.is_local);
                raw = symtab_lookup(ctx->symbols, parsed.label);
                if (raw) raw->flags |= SYMF_WEAK;
            }
            skip_label = true;
        }
        /* GSOS61-39: `AltEnt ENTRY` has the name in the label field.  The
         * directive handler runs after this define.  Register the name first
         * so the label stays file-visible instead of PROC-scoped.  Operand
         * form is registered on its own earlier line. */
        if (!skip_label && parsed.type == LINE_DIRECTIVE &&
            strcasecmp_portable(parsed.mnemonic, "ENTRY") == 0) {
            const char *optext = parsed.operand.expr_text;
            while (*optext == ' ' || *optext == '\t') optext++;
            if (*optext == '\0')
                codegen_add_entry_name(&ctx->codegen, parsed.label);
        }
        if (!skip_label) {
            uint32_t attr_v = codegen_logical_pc(&ctx->codegen);   /* ASM-204 */
            if (codegen_define_label(&ctx->codegen, parsed.label, parsed.is_local) < 0) {
                char err[128];
                snprintf(err, sizeof(err), "Cannot define label '%s'", parsed.label);
                report_error(ctx, err);
            } else if (expr_get_orca_ops()) {
                safe_strcpy(ctx->attr_label, parsed.label, sizeof(ctx->attr_label));
                ctx->attr_value = attr_v;
                ctx->attr_pc = ctx->codegen.pc;
            }
        }
    }

    asm_orca_note_def(ctx, &parsed);   /* ASM-227 */
    /* Process by line type */
    switch (parsed.type) {
        case LINE_EMPTY:
            break;
        case LINE_LABEL:
            /* Bare labels inside RECORD blocks define field OFFSET symbols at the
             * current record offset (the qualified `RecordName.label` form). */
            if (ctx->codegen.in_record && parsed.has_label &&
                ctx->codegen.record_name[0]) {
                char field_sym[160];
                snprintf(field_sym, sizeof(field_sym), "%s.%s",
                         ctx->codegen.record_name, parsed.label);
                /* Ledger ASM-192.  A label inside a RECORD is the record offset
                 * where it stands (MPW 3.0 p. 76: template field labels are
                 * offsets), the same as a DS-attached field (dir_data.c, defined
                 * every pass) and the bare label (codegen_define_label).  The
                 * dotted symbol is therefore defined on every pass; the same
                 * definition site refreshes rather than duplicates (symtab
                 * same_site).  Defining it in pass 1 only froze a stale offset
                 * whenever something before the label moved after pass 1 (a
                 * forward `org`, or Loader.Equates' SegmentHeader.SegHeaderSize at
                 * $33 instead of $48, which stalled the boot at the splash).  The
                 * ROSETTA_RECORD_LABEL_SETTLE switch that chose this is gone. */
                /* GSOS61-38.  This path published the qualified name of a
                 * bare template label (`size` above `endr`, `trx_len` above
                 * the next DS) as an OMF GEQU.  Every module that included
                 * the template exported `direct_page.size` or `dib.trx_len`,
                 * and the linker rejected the second copy: the values match
                 * and the segment numbers do not.  A template offset is
                 * assembly-time.  The export flag is the same one the DS
                 * path uses, so the fields stay private (ASM-186). */
                symbol_flags_t field_flags = asmdir_record_member_flags();
                symtab_define_at(ctx->codegen.symbols, field_sym,
                                 ctx->codegen.record_offset,
                                 SYM_EQUATE, field_flags,
                                 parsed.file_name,
                                 (uint32_t)parsed.line_number);
                /* ORCA record-template members also have a bare spelling;
                 * qualified `Record.member` remains authoritative, while the
                 * first bare field supports the common df_size/ff_size style. */
                symbol_t *bare_member = symtab_lookup(ctx->codegen.symbols,
                                                       parsed.label);
                bool bare_same_site = bare_member && bare_member->file &&
                    parsed.file_name &&
                    strcmp(bare_member->file, parsed.file_name) == 0 &&
                    bare_member->line == (uint32_t)parsed.line_number;
                if (!bare_member || (bare_member->flags & SYMF_FORWARD) ||
                    bare_same_site) {
                    symtab_define_at(ctx->codegen.symbols, parsed.label,
                                     ctx->codegen.record_offset,
                                     SYM_EQUATE,
                                     SYMF_ABSOLUTE | SYMF_WEAK,
                                     parsed.file_name,
                                     (uint32_t)parsed.line_number);
                }
            }
            /* A bare label was not listed at all, so the listing gave no way to
             * learn its address -- and a label alone on a line is exactly how a
             * table start is written (`PERMVEC` above a `PUT`). Emit it with the
             * current PC. */
            if (ctx->listing && ctx->pass == 2) {
                listing_label(ctx->listing, parsed.line_number,
                              ctx->codegen.pc, line);
            }
            break;

        case LINE_INSTRUCTION: {
            /* User-defined macros override built-in mnemonics (MPW behavior).
             * The parser classified this as an instruction based on the
             * built-in opcode table, but a macro with the same name takes
             * precedence — e.g. Teach.Macros defines `bcsl` as a bcc/brl
             * pair, and users expect that to replace the built-in BCSL
             * (long-branch pseudo-op). Reclassify in that case. */
            {
                macro_def_t *m = macro_find(ctx->macros, parsed.mnemonic);
                if (m) {
                    parsed.type = LINE_MACRO_CALL;
                    goto dispatch_macro_call;
                }
            }
            gen_result_t result;
            size_t orca_ref0 = ctx->codegen.out_seg ? ctx->codegen.out_seg->extern_ref_count : 0;
            int insn_rc = codegen_instruction(&ctx->codegen, &parsed, &result);
            if (insn_rc >= 0)
                codegen_orca_expr_ops(&ctx->codegen, orca_ref0, &parsed, &result);   /* ASM-220 */
            if (insn_rc < 0) {
                /* Ledger ASM-76.  A layout-settle walk's failure is counted
                 * (walk_ec decides whether a pass-1 error survives) but not
                 * printed: codegen_error already holds back the specific
                 * message for the same reason (ASM-43), and the emit pass
                 * repeats every line, so a real error is still reported. */
                if (ctx->codegen.layout_only) {
                    ctx->error_count++;
                } else {
                    char err[128];
                    snprintf(err, sizeof(err), "Invalid instruction at line %d", parsed.line_number);
                    report_error(ctx, err);
                }
            } else if (ctx->listing && ctx->pass == 2) {
                int cycles = 0;
                if (result.size > 0) {
                    const opcode_info_t *opc = lib65816_get_opcode(result.bytes[0]);
                    if (opc) {
                        cycles = opc->cycles;
                        /* Add +1 cycle for 16-bit immediate (M or X flag) */
                        if (opc->addr_mode == AM_IMMEDIATE_M &&
                            !ctx->codegen.cpu_state.m_flag) {
                            cycles++;
                        } else if (opc->addr_mode == AM_IMMEDIATE_X &&
                                   !ctx->codegen.cpu_state.x_flag) {
                            cycles++;
                        }
                    }
                }
                /* ASM-251: list the loaded bytes, not the stored unshifted value. */
                uint8_t lbytes[sizeof(result.bytes)];
                size_t ln = result.size <= 0 ? 0
                          : ((size_t)result.size <= sizeof(lbytes) ? (size_t)result.size : sizeof(lbytes));
                memcpy(lbytes, result.bytes, ln);
                omf_segment_t *lseg = ctx->codegen.out_seg;
                if (lseg && !ctx->codegen.orca_object) {
                    size_t cur = lseg->data_len -
                                 (ctx->codegen.ovl_back <= lseg->data_len ? ctx->codegen.ovl_back : 0);
                    if (cur >= ln) asm_apply_relocs_window(ctx, lseg, cur - ln, ln, lbytes);
                }
                listing_line(ctx->listing, parsed.line_number,
                            ctx->codegen.pc - result.size,
                            lbytes, (int)ln, cycles, line);
            }
            break;
        }

        case LINE_DIRECTIVE: {
            /* Segment length before this directive runs, so the listing can show
             * what a data directive actually emitted (see the listing call at the
             * bottom of this case). */
            /* The write cursor, not the end of the data: inside an ORG overlay a
             * directive writes over bytes that are already there. */
            size_t dir_len_before = ctx->codegen.out_seg
                                  ? ctx->codegen.out_seg->data_len -
                                    (ctx->codegen.ovl_back <= ctx->codegen.out_seg->data_len
                                     ? ctx->codegen.ovl_back : 0) : 0;
            /* C-GSOSREC namespace safety: the Apple GS/OS 6.0.1 sources define
             * their OWN `_GSOSCall` macro (e.g. QuickConsole.aii, ProDOS.FST,
             * SCM.src). Since directive-keyword classification is case-insensitive,
             * `_GSOSCall` would otherwise be eaten by our new `_GSOSCALL` keyword,
             * breaking those previously-passing corpus files. Mirror the
             * instruction-path "user macros override built-ins" rule (see ~1138),
             * but SCOPED NARROWLY to the two new C-GSOSREC keywords so every other
             * directive is byte-identically unaffected (golden 8F4CD989 holds): if
             * a user macro of the same name is in scope, defer to it. */
            /* (The _GSOSREC/_GSOSCALL special case that used to sit here is
             * subsumed by the general ASM-25 reclassification above.) */
            /* Check for special directives */
            if (strcasecmp_portable(parsed.mnemonic, "_MACRO_ARGS") == 0) {
                const char *value = parsed.operand.expr_text;
                int policy = strcasecmp_portable(value, "ORCA") == 0 ? 1 :
                             strcasecmp_portable(value, "MPW") == 0 ? 0 :
                             strcasecmp_portable(value, "DEFAULT") == 0 ? -2 : -3;
                if (ctx->macro_argument_depth > 0) {
                    report_error(ctx, "_MACRO_ARGS cannot execute inside a macro expansion");
                } else if (parsed.has_label || policy == -3) {
                    report_error(ctx, "_MACRO_ARGS requires exactly ORCA, MPW, or DEFAULT");
                } else if (!filestack_set_macro_args(ctx->files, policy)) {
                    report_error(ctx, "_MACRO_ARGS requires an active source file");
                }
            } else if (strcasecmp_portable(parsed.mnemonic, "MACRO") == 0 ||
                strcasecmp_portable(parsed.mnemonic, "MAC") == 0) {
                if (parsed.has_label) {
                    /* Merlin style: label MACRO params */
                    ctx->defining_macro = macro_begin(ctx->macros, parsed.label,
                                                      parsed.operand.expr_text);
                    macro_set_argument_policy(ctx->defining_macro, filestack_macro_args(ctx->files));
                    macro_set_pipe_binding(ctx->defining_macro, expr_dialect_state());   /* ASM-178 */
                    /* Pass 2: macro already defined, skip body without re-adding */
                    if (!ctx->defining_macro) {
                        ctx->skip_macro_body = true;
                    }
                } else {
                    /* ORCA/MPW style: MACRO on one line, name on next */
                    ctx->macro_name_pending = true;
                }
            } else if (strcasecmp_portable(parsed.mnemonic, "INCLUDE") == 0 ||
                       strcasecmp_portable(parsed.mnemonic, "PUT") == 0 ||
                       strcasecmp_portable(parsed.mnemonic, "COPY") == 0 ||
                       strcasecmp_portable(parsed.mnemonic, "MCOPY") == 0 ||
                       strcasecmp_portable(parsed.mnemonic, "MLOAD") == 0 ||
                       strcasecmp_portable(parsed.mnemonic, "MDROP") == 0 ||
                       strcasecmp_portable(parsed.mnemonic, "APPEND") == 0 ||
                       strcasecmp_portable(parsed.mnemonic, "USE") == 0 ||
                       strcasecmp_portable(parsed.mnemonic, "LOAD") == 0) {
                bool is_load = (strcasecmp_portable(parsed.mnemonic, "LOAD") == 0);
                bool is_append = (strcasecmp_portable(parsed.mnemonic, "APPEND") == 0);
                bool is_mlib = (strcasecmp_portable(parsed.mnemonic, "MCOPY") == 0 ||   /* ASM-202 */
                                strcasecmp_portable(parsed.mnemonic, "MLOAD") == 0 ||
                                strcasecmp_portable(parsed.mnemonic, "MDROP") == 0);
                /* Strip quotes from filename if present */
                char filename[256];
                const char *src = parsed.operand.expr_text;
                /* Skip leading whitespace */
                while (*src == ' ' || *src == '\t') src++;
                /* Check for and skip quotes */
                char quote = 0;
                if (*src == '\'' || *src == '"') {
                    quote = *src++;
                }
                size_t i = 0;
                bool name_too_long = false;
                while (*src) {
                    if (quote && *src == quote) break;
                    /* ORCA/M allows bare inline comments after the operand
                     * separated only by whitespace, e.g.
                     *   mcopy port.macros  Include the port driver macros
                     * Unquoted filenames end at the first whitespace. */
                    if (!quote && (*src == ' ' || *src == '\t')) break;
                    if (i >= sizeof(filename) - 1) {
                        /* EXT-07: never cut the name and open a shorter path
                         * (a cut ending in "./" opened a directory). */
                        name_too_long = true;
                        break;
                    }
                    filename[i++] = *src++;
                }
                filename[i] = '\0';
                if (name_too_long) {
                    char err[96];
                    snprintf(err, sizeof(err), "%.16s name too long (limit 255 characters)",
                             parsed.mnemonic);
                    report_error(ctx, err);
                }
                /* Trim trailing whitespace (quoted paths may retain spaces) */
                while (i > 0 && (filename[i-1] == ' ' || filename[i-1] == '\t')) {
                    filename[--i] = '\0';
                }

                if (name_too_long) {
                    /* EXT-07: reported above; nothing is opened. */
                } else if (is_load) {
                    /* MPW LOAD loads a precompiled symbol dump produced by
                     * "AsmIIGS -c <source>".  The dump is a binary file
                     * that asmiigs v2 can't parse.  Prefer a re-assembly
                     * of the source that originally produced the dump,
                     * which contains the same INCLUDEs and gives us the
                     * same symbols.
                     *
                     * Naming conventions we handle:
                     *   LOAD 'Include.Symbols'      -> sibling GenerateDump
                     *   LOAD 'equates.dump'         -> sibling equates.aii
                     *   LOAD 'name.dump'            -> sibling name.aii
                     *   LOAD 'name.Symbols'         -> sibling name.aii
                     * Fall back to GenerateDump if specific name not found. */
                    bool loaded = false;
                    int load_before = filestack_depth(ctx->files);   /* ASM-149 */
                    size_t fn_len = strlen(filename);
                    const char *ext_dump = ".dump";
                    const char *ext_syms = ".Symbols";
                    size_t dump_len = strlen(ext_dump);
                    size_t syms_len = strlen(ext_syms);
                    if (fn_len > dump_len &&
                        strcasecmp_portable(filename + fn_len - dump_len,
                                            ext_dump) == 0) {
                        char alt[256];
                        size_t stem = fn_len - dump_len;
                        if (stem < sizeof(alt) - 5) {
                            memcpy(alt, filename, stem);
                            memcpy(alt + stem, ".aii", 5);
                            if (filestack_push(ctx->files, alt) >= 0) {
                                loaded = true;
                            }
                        }
                    } else if (fn_len > syms_len &&
                               strcasecmp_portable(filename + fn_len - syms_len,
                                                   ext_syms) == 0) {
                        char alt[256];
                        size_t stem = fn_len - syms_len;
                        if (stem < sizeof(alt) - 5) {
                            memcpy(alt, filename, stem);
                            memcpy(alt + stem, ".aii", 5);
                            if (filestack_push(ctx->files, alt) >= 0) {
                                loaded = true;
                            }
                        }
                    }
                    if (!loaded) {
                        /* Fallback: sibling GenerateDump (older MPW convention) */
                        (void)filestack_push(ctx->files, "GenerateDump");
                    }
                    if (filestack_depth(ctx->files) > load_before && ctx->load_count < 8)
                        ctx->load_depth[ctx->load_count++] = filestack_depth(ctx->files);
                } else if (is_append && !expr_get_orca_ops()) {
                    /* Ledger ASM-200: APPEND is ORCA/M's and APW's (ORCA/M 2.0 p. 319,
                     * CPW 5-14); MPW 3.0 has no APPEND. */
                    report_error(ctx, "APPEND is not an MPW IIGS directive (ORCA/M and APW "
                                      "only: ORCA/M 2.0 p. 319)");
                } else if (is_append) {
                    /* Ledger ASM-200.  ORCA/M 2.0 p. 319: "Processing is transferred
                     * to the beginning of the file pathname.  Any lines following the
                     * APPEND directive in the original file are ignored."  The file
                     * holding the APPEND is finished now, so when the appended file
                     * ends, reading resumes after the file that copied this one (or
                     * the assembly ends), never after the APPEND. */
                    filestack_end_top(ctx->files);
                    if (filestack_push(ctx->files, filename) < 0) {
                        char err[352];   /* EXT-07: 255-char name + text */
                        snprintf(err, sizeof(err), "APPEND: file could not be opened: %s "
                                 "(ORCA/M 2.0 p. 479)", filename);
                        report_error(ctx, err);
                    } else {
                        ingest_prescan_top(ctx);
                    }
                } else if (is_mlib && !expr_get_orca_ops()) {
                    /* Ledger ASM-202: MPW 3.0 has no macro libraries. */
                    char err[200];
                    snprintf(err, sizeof err, "%s is not an MPW IIGS directive (ORCA/M and APW "
                             "only: ORCA/M 2.0 pp. 351-352)",
                             strcasecmp_portable(parsed.mnemonic, "MDROP") == 0 ? "MDROP" :
                             strcasecmp_portable(parsed.mnemonic, "MLOAD") == 0 ? "MLOAD" : "MCOPY");
                    report_error(ctx, err);
                } else if (is_mlib) {
                    if (strcasecmp_portable(parsed.mnemonic, "MDROP") == 0)
                        asm_mlib_drop(ctx, filename);
                    else
                        asm_mlib_copy(ctx, filename,
                                      strcasecmp_portable(parsed.mnemonic, "MLOAD") == 0);
                } else if (filestack_push(ctx->files, filename) < 0) {
                    char err[640];
                    const char *why = get_error();
                    if (why && strncmp(why, "include path too long", 21) == 0)
                        snprintf(err, sizeof(err), "Cannot include file: %s: %.300s",
                                 filename, why);
                    else
                        snprintf(err, sizeof(err), "Cannot include file: %s", filename);
                    report_error(ctx, err);
                } else {
                    /* E-INGEST: read-only pre-scan of the just-pushed
                     * COPY/INCLUDE/PUT/USE file (filestack push site,
                     * DIALECT_THREEWAY re-run per included file). */
                    ingest_prescan_top(ctx);
                }
            } else if (strcasecmp_portable(parsed.mnemonic, "IF") == 0 ||
                       strcasecmp_portable(parsed.mnemonic, "IFDEF") == 0 ||
                       strcasecmp_portable(parsed.mnemonic, "IFNDEF") == 0 ||
                       strcasecmp_portable(parsed.mnemonic, "ELSEIF") == 0 ||
                       strcasecmp_portable(parsed.mnemonic, "ELSE") == 0 ||
                       strcasecmp_portable(parsed.mnemonic, "ENDIF") == 0 ||
                       strcasecmp_portable(parsed.mnemonic, "FI") == 0) {
                /* Already handled in conditional assembly section above */
            } else if (strcasecmp_portable(parsed.mnemonic, "END") == 0 &&
                       asm_end_of_loaded_file(ctx)) {
                /* ASM-149: END of a LOAD-mapped symbol file ends that file only. */
            } else if (strcasecmp_portable(parsed.mnemonic, "END") == 0) {
                /* ORCA/M semantics: END closes the current segment, not the file.
                 * Finalize current segment and continue parsing for more segments.
                 * The pass loop terminates when we reach actual EOF. */
                if (ctx->codegen.out_seg) {
                    if (ctx->codegen.out_seg->data_len > 0) {
                        omf_segment_finalize(ctx->codegen.out_seg);
                    }
                    ctx->codegen.out_seg = NULL;
                }
                ctx->codegen.orca_in_seg = false;   /* ASM-227 */
                /* Also route through process_directive for DIR_END bookkeeping */
                process_directive(&ctx->codegen, &parsed);
            } else if (strcasecmp_portable(parsed.mnemonic, "DUMP") == 0 &&
                       asm_in_loaded_file(ctx)) {
                /* ASM-242: a LOAD never writes; the loaded file's DUMP is skipped. */
            } else if (strcasecmp_portable(parsed.mnemonic, "ACTR") == 0) {
                char *endp = NULL;
                long limit = strtol(parsed.operand.expr_text, &endp, 0);
                if (!endp || endp == parsed.operand.expr_text || limit <= 0 ||
                    limit > INT_MAX) {
                    report_error(ctx, "ACTR requires a positive integer limit");
                } else {
                    macro_table_set_actr(ctx->macros, (int)limit);
                }
            } else {
                size_t orca_ref0 = ctx->codegen.out_seg ? ctx->codegen.out_seg->extern_ref_count : 0;
                omf_segment_t *orca_seg0 = ctx->codegen.out_seg;
                process_directive(&ctx->codegen, &parsed);
                if (ctx->codegen.out_seg == orca_seg0)                         /* ASM-220 */
                    codegen_orca_expr_ops(&ctx->codegen, orca_ref0, &parsed, NULL);
            }

            if (ctx->listing && ctx->pass == 2) {
                /* Show the address and bytes for directives that EMIT.
                 *
                 * Every directive was listed with addr=0 and no bytes, so DB, DFB,
                 * DW, ASC and DS appeared in the listing as source text with no
                 * indication of where they landed. A listing that shows where code
                 * went but not where data went cannot answer "what is at $2000",
                 * which is exactly the question that matters when an image has
                 * quietly grown into the display page.
                 *
                 * Measured from the segment itself rather than from the PC, so it
                 * reports what was actually emitted rather than what was intended. */
                uint32_t d_addr = 0;
                const uint8_t *d_bytes = NULL;
                int d_count = 0;
                size_t dir_len_after = ctx->codegen.out_seg
                                     ? ctx->codegen.out_seg->data_len -
                                       (ctx->codegen.ovl_back <= ctx->codegen.out_seg->data_len
                                        ? ctx->codegen.ovl_back : 0) : 0;
                if (ctx->codegen.out_seg && dir_len_after > dir_len_before) {
                    size_t n = dir_len_after - dir_len_before;
                    d_addr = (uint32_t)(ctx->codegen.out_seg->org + dir_len_before);
                    d_bytes = ctx->codegen.out_seg->data + dir_len_before;
                    d_count = (int)(n > 255 ? 255 : n);
                }
                /* ASM-251: list the loaded bytes (DC.W label>>16 and the like). */
                uint8_t d_loaded[255];
                if (d_bytes && d_count > 0 && !ctx->codegen.orca_object) {
                    memcpy(d_loaded, d_bytes, (size_t)d_count);
                    asm_apply_relocs_window(ctx, ctx->codegen.out_seg, dir_len_before,
                                            (size_t)d_count, d_loaded);
                    d_bytes = d_loaded;
                }
                listing_line(ctx->listing, parsed.line_number, d_addr,
                             d_bytes, d_count, 0, line);
            }
            break;
        }

        case LINE_MACRO_CALL: dispatch_macro_call: {
            /* Try to find macro - may have suffix pattern (e.g., OPCODE.ZPG) */
            char suffix_value[32] = "";
            macro_def_t *m = macro_find(ctx->macros, parsed.mnemonic);

            /* If not found and mnemonic contains '.', try base name only */
            if (!m) {
                const char *dot = strchr(parsed.mnemonic, '.');
                if (dot) {
                    char base_name[64];
                    size_t base_len = dot - parsed.mnemonic;
                    if (base_len < sizeof(base_name)) {
                        memcpy(base_name, parsed.mnemonic, base_len);
                        base_name[base_len] = '\0';
                        m = macro_find(ctx->macros, base_name);
                        if (m && macro_has_suffix_param(m)) {
                            /* Extract suffix value (part after the dot) */
                            safe_strcpy(suffix_value, dot + 1, sizeof(suffix_value));
                        }
                    }
                }
            }

            /* Ledger ASM-202: not a source macro -- ORCA searches its macro
             * libraries, loading each in turn (FMcro.asm SFMAC). */
            if ((!m || macro_lib(m) != 0) && asm_mlib_any(ctx))
                m = asm_mlib_search(ctx, parsed.mnemonic, suffix_value, sizeof(suffix_value));

            if (m) {
                /* Parse arguments from operand (comma-separated) */
                const char *args[16];
                /* 512 bytes per arg: ORCA-style macros pass entire paren
                 * lists as a single argument (e.g. subroutine (16 params)
                 * in GNO sources is ~140 chars) — 128 truncates the list
                 * and breaks count/subscript. */
                static char arg_buf[16][512];  /* Static buffer for argument strings */
                int arg_count = 0;

                /* If macro's first param is "lab", pass label from source line as arg 0 */
                if (macro_has_lab_param(m)) {
                    if (parsed.has_label) {
                        safe_strcpy(arg_buf[0], parsed.label, sizeof(arg_buf[0]));
                    } else {
                        arg_buf[0][0] = '\0';
                    }
                    args[0] = arg_buf[0];
                    arg_count = 1;
                }

                /* If macro has suffix pattern, pass suffix value as next argument */
                if (macro_has_suffix_param(m)) {
                    safe_strcpy(arg_buf[arg_count], suffix_value, sizeof(arg_buf[0]));
                    args[arg_count] = arg_buf[arg_count];
                    arg_count++;
                }

                /* Check if macro has SYSOPR param - if so, pass full operand as single arg */
                int sysopr_idx = macro_sysopr_param_index(m);

                const char *op = parsed.operand.expr_text;
                if (sysopr_idx >= 0 && arg_count == sysopr_idx) {
                    /* Pass entire operand text as SYSOPR argument */
                    if (op && *op) {
                        /* Skip leading whitespace */
                        while (*op && isspace((unsigned char)*op)) op++;
                        /* Copy entire remaining operand */
                        size_t len = strlen(op);
                        /* Trim trailing whitespace */
                        while (len > 0 && isspace((unsigned char)op[len - 1])) len--;
                        if (len >= sizeof(arg_buf[0])) {
                            report_error(ctx, "Macro argument exceeds 511 source bytes");
                            return -1;
                        }
                        memcpy(arg_buf[arg_count], op, len);
                        arg_buf[arg_count][len] = '\0';
                    } else {
                        arg_buf[arg_count][0] = '\0';  /* Empty operand */
                    }
                    args[arg_count] = arg_buf[arg_count];
                    arg_count++;
                } else {
                    /* Normal comma-separated argument parsing.
                     * MPW splits on every comma (so the inner comma of
                     * `(4:from,2:len,4:to)` separates three args).
                     * ORCA respects paren nesting so the same call
                     * passes one single list argument; the macro body
                     * then uses c:&parms and &parms(i) to iterate.
                     * macro_add_line flags `orca_style` when the body
                     * contains ORCA-only idioms — use that to pick
                     * the right splitter. */
                    int argument_policy = macro_get_argument_policy(m);
                    bool respect_parens = argument_policy >= 0
                        ? argument_policy == 1 : macro_is_orca_style(m);
                    int op_base = arg_count;   /* ASM-238: first operand slot */
                while (op && *op && arg_count < 16) {
                    /* Skip whitespace */
                    while (*op && isspace((unsigned char)*op)) op++;
                    if (!*op) break;

                    /* Extract argument until comma or end (optionally
                     * respecting paren nesting and quotes) */
                    const char *arg_start = op;
                    int paren_depth = 0;
                    char quote = 0;
                    /* A6: a parenthesised argument for a LIST parameter (the body
                     * counts it with &NBR(&param)) is one argument in MPW too. */
                    bool list_arg = !respect_parens && *op == '(' &&
                                    macro_param_is_list(m, arg_count);
                    while (*op) {
                        /* Ledger ASM-27.  A quoted string is ONE lexical token in
                         * both MPW and ORCA, so a comma inside it never separates
                         * arguments.  Only the paren-nesting rule differs between
                         * the two dialects, and that stays gated on the dialect
                         * sniff above.  Splitting inside quotes turned
                         * `STR 'v1.0, Media Control'` into `'v1.0` + `Media
                         * Control'` and reported an unterminated string literal. */
                        if (quote) {
                            if (*op == quote) quote = 0;
                            op++;
                            continue;
                        }
                        if (*op == '\'' || *op == '"') {
                            quote = *op;
                            op++;
                            continue;
                        }
                        if (respect_parens || list_arg) {
                            if (*op == '(') paren_depth++;
                            else if (*op == ')' && paren_depth > 0) paren_depth--;
                            else if (*op == ',' && paren_depth == 0) break;
                        } else {
                            if (*op == ',') break;
                        }
                        op++;
                    }

                    /* Copy argument, trim trailing whitespace */
                    size_t len = op - arg_start;
                    while (len > 0 && isspace((unsigned char)arg_start[len - 1])) len--;
                    if (len >= sizeof(arg_buf[0])) {
                            report_error(ctx, "Macro argument exceeds 511 source bytes");
                            return -1;
                        }
                    memcpy(arg_buf[arg_count], arg_start, len);
                    arg_buf[arg_count][len] = '\0';
                    args[arg_count] = arg_buf[arg_count];
                    arg_count++;

                    /* Skip comma */
                    if (*op == ',') op++;
                }
                    /* An unconsumed tail would otherwise disappear with a
                     * success exit code. Implicit label/suffix slots count. */
                    while (op && *op && isspace((unsigned char)*op)) op++;
                    if (op && *op) {
                        report_error(ctx, "Macro invocation exceeds 16 arguments including label/suffix");
                        return -1;
                    }
                    /* Ledger ASM-238.  ORCA keyword parameters.  2.1.0 FMcro
                     * SMOPN EN8-EN15: an operand with `=` before its first
                     * comma or blank, outside quotes, is `name=value`; SSPFN
                     * finds the parameter so named (error 22 if none) and the
                     * value is evaluated as a positional one would be.  Each
                     * operand still advances the position count (EN16), so
                     * `puts #'Hello',cr=t` leaves &F1 unset and sets &CR --
                     * the ORCA PUTS/GETS/PUT2 calls of the Shell, Linker and
                     * Apple's TextSamples.  Taken positionally, `cr=t` went to
                     * &F1 and the macro took its other branch. */
                    if (argument_policy == 1 && arg_count > op_base) {
                        static char kw_tmp[16][512];
                        int n_ops = arg_count - op_base;
                        for (int j = 0; j < n_ops; j++)
                            memcpy(kw_tmp[j], arg_buf[op_base + j], sizeof(kw_tmp[0]));
                        int top = op_base;
                        for (int j = op_base; j < 16; j++) arg_buf[j][0] = '\0';
                        for (int j = 0; j < n_ops; j++) {
                            const char *a = kw_tmp[j];
                            const char *eq = NULL;
                            for (const char *q = a; *q && *q != ',' && *q != ' ' && *q != '\t'; q++) {
                                if (*q == '\'' || *q == '"') {
                                    char qc = *q++;
                                    while (*q && *q != qc) q++;
                                    if (!*q) break;
                                    continue;
                                }
                                if (*q == '=') { eq = q; break; }
                            }
                            int slot = op_base + j;
                            const char *val = a;
                            if (eq) {
                                slot = macro_param_index(m, a, (size_t)(eq - a));
                                if (slot < 0) {
                                    char kw_msg[700];
                                    snprintf(kw_msg, sizeof(kw_msg),
                                             "Undefined Symbolic Parameter %.*s in keyword "
                                             "parameter %s (ORCA/M error 22; ledger ASM-238)",
                                             (int)(eq - a), a, a);
                                    report_error(ctx, kw_msg);
                                    return -1;
                                }
                                val = eq + 1;
                            }
                            if (slot >= 16) {
                                report_error(ctx, "Macro invocation exceeds 16 arguments including label/suffix");
                                return -1;
                            }
                            memmove(arg_buf[slot], val, strlen(val) + 1);
                            if (slot + 1 > top) top = slot + 1;
                        }
                        for (int j = op_base; j < top; j++) args[j] = arg_buf[j];
                        arg_count = top;
                    }
                }

                /* SIG-026 (ASM-85): SAVE+DETACH the parent's expansion cursor and
                 * local-variable scope before a nested macro_expand (which
                 * frees/clobbers the single shared context), then RESTORE after
                 * draining. The recursive process_line() chain makes this
                 * naturally re-entrant via the C stack.  The truncating path that
                 * ROSETTA_MACRO_REENTRANT=0 selected was removed by ASM-184. */
                ctx->macro_argument_depth++;
                void *ctx_save = macro_table_save_context(ctx->macros);
                void *pp = macro_table_get_preproc(ctx->macros);
                void *loc_save = macro_preproc_save_locals(pp);

                /* Ledger ASM-11: `macro_expand()` correctly refuses past
                 * MAX_MACRO_NESTING and returns -1 with a message -- and both call
                 * sites threw the return value away.  A self-recursive macro
                 * assembled to 199 bytes (66 copies of `LDA #1` then `RTS`) with
                 * rc=0 and nothing on stderr. */
                if (macro_expand(ctx->macros, m, args, arg_count) != 0) {
                    report_error(ctx, get_error());
                } else {
                if (ctx->listing && ctx->pass == 2)
                    listing_macro_begin(ctx->listing);
                const char *exp_line;
                int outer_dialect = expr_dialect_state();   /* ASM-178/180 */
                if (ctx->options.expr_dialect_auto)
                    expr_dialect_apply(ctx, macro_get_pipe_binding(m));
                macro_word_pair_t pair = {0};
                macro_word_pair_t *outer_pair = ctx->codegen.word_pair;
                ctx->codegen.word_pair = &pair;
                while ((exp_line = macro_get_expansion_line(ctx->macros)) != NULL) {
                    pair.line++;
                    process_line(ctx, exp_line);
                }
                ctx->codegen.word_pair = outer_pair;
                expr_dialect_restore(outer_dialect);
                if (macro_table_get_error(ctx->macros))
                    report_error(ctx, macro_table_get_error(ctx->macros));
                if (ctx->listing && ctx->pass == 2)
                    listing_macro_end(ctx->listing, parsed.mnemonic);

                }
                macro_preproc_restore_locals(pp, loc_save);
                macro_table_restore_context(ctx->macros, ctx_save);
                ctx->macro_argument_depth--;
            } else if (!ctx->terminal_error) {
                char err[256];
                char suggestion[64];
                if (suggest_similar(parsed.mnemonic, suggestion, sizeof(suggestion))) {
                    snprintf(err, sizeof(err), "Unknown instruction or macro: %s. %s",
                            parsed.mnemonic, suggestion);
                } else {
                    snprintf(err, sizeof(err), "Unknown instruction or macro: %s", parsed.mnemonic);
                }
                report_error(ctx, err);
            }
            break;
        }

        case LINE_ERROR:
            report_error_at(ctx, parsed.error, parsed.error_column, line);
            break;

        default:
            break;
    }

    return 0;
}

/*===========================================================================
 * Assembly Pass
 *===========================================================================*/

/* E-INGEST: read-only dialect pre-scan of the file currently on top of the
 * filestack (i.e. the one that was just pushed). Records ONE manifest entry per
 * file in pass 1 only; resolves the per-quirk toggle block for that file. This
 * NEVER advances the assembler read position and NEVER changes an emitted byte:
 * every owned file scores MPW -> the verbatim quirk defaults -> golden. The
 * scan + manifest only run when the manifest is active OR --dialect-orca pins a
 * non-default binding, so the hot self-host path costs nothing. */
static void ingest_prescan_top(asm_context_t *ctx) {
    if (!ctx) return;
    /* Skip entirely on the byte-identical fast path: no report requested AND no
     * master ORCA override (the quirk block is already MPW). */
    if (!ctx->manifest.active && !ctx->options.dialect_orca) return;
    /* Record once, in pass 1 (pass 2 re-pushes the same files). */
    if (ctx->pass != 1) return;

    const char *path = filestack_current_file(ctx->files);
    if (!path) return;

    ingest_scan_t scan;
    if (!ingest_scan_file(path, &scan)) return;  /* unopenable -> normal path */

    bool orca = false;
    ingest_resolve_t res = ingest_resolve(&scan, ctx->options.dialect_orca, &orca);
    (void)res;
    /* Resolve the per-quirk toggle block for THIS file. Consumed only where a
     * downstream item (L-LONGTAIL `|`/`!`/`:` rebind) is already wired; until
     * then this is read-only state. */
    ingest_quirks_set_dialect(&ctx->quirks, orca);

    if (ctx->manifest.active) {
        ingest_manifest_record(&ctx->manifest, path, &scan);
    }
}

/* Ledger ASM-178: set the `|` binding for the next line read from a file.  Each file's dialect is its own
 * (ingest_expr_dialect_file); a file that does not decide inherits the dialect of the file that included it, and the
 * main input defaults to MPW IIGS, Rosetta's historical default.  A macro expansion uses the dialect of the file that
 * defined the macro (the call sites below). */
/* Ledger ASM-180: the expression dialect as one value -- bit 0 the `|` shift (EXPR_PIPE_SHIFT), bit 1 the ORCA/APW
 * additive operators -- so a macro records, and an expansion restores, both. */
static int expr_dialect_state(void) {
    return (expr_get_pipe_binding() == EXPR_PIPE_SHIFT ? 1 : 0) | (expr_get_orca_ops() ? 2 : 0);
}

static void expr_dialect_restore(int st) {
    expr_set_pipe_binding((st & 1) ? EXPR_PIPE_SHIFT : EXPR_PIPE_OR);
    expr_set_orca_ops((st & 2) != 0);
}

/* Select a file's (or a macro's) dialect; an explicit --bind-pipe keeps `|` where the command line put it. */
static void expr_dialect_apply(asm_context_t *ctx, int st) {
    if (!ctx->options.pipe_fixed) expr_set_pipe_binding((st & 1) ? EXPR_PIPE_SHIFT : EXPR_PIPE_OR);
    expr_set_orca_ops((st & 2) != 0);
}

static void expr_dialect_sync(asm_context_t *ctx) {
    if (!ctx->options.expr_dialect_auto) return;
    int depth = filestack_depth(ctx->files);
    if (depth < 1 || depth > 33) return;
    if (depth < ctx->expr_dialect_depth) {
        for (int k = depth + 1; k <= ctx->expr_dialect_depth && k <= 33; k++) ctx->expr_dialect_file[k][0] = '\0';
    }
    ctx->expr_dialect_depth = depth;
    const char *path = filestack_current_file(ctx->files);
    if (!path) path = "";
    if (ctx->expr_dialect_file[depth][0] == '\0' || strcmp(ctx->expr_dialect_file[depth], path) != 0) {
        int d = ingest_expr_dialect_file(path);
        if (d < 0) d = (depth > 1 && ctx->expr_dialect_file[depth - 1][0]) ? ctx->expr_dialect[depth - 1] : 0;
        ctx->expr_dialect[depth] = d;
        snprintf(ctx->expr_dialect_file[depth], sizeof(ctx->expr_dialect_file[depth]), "%s", path[0] ? path : "?");
    }
    expr_dialect_apply(ctx, ctx->expr_dialect[depth] ? 3 : 0);
}

static int do_pass(asm_context_t *ctx, int pass) {
    ctx->pass = pass;
    ctx->codegen.seg_walk_epoch++;  /* SEG-RESUME: fresh epoch per source walk
                                     * (settle re-runs pass 2 up to 9x) so SEG
                                     * re-entry distinguishes resume from restart */
    ctx->end_seen = false;
    /* Ledger ASM-seg-reset.  Each walk starts outside any SEG/SECTION, as it
     * starts in ~MAIN.  `in_section` was never cleared, so source that ends
     * with a SEG -- MPW IIGS C's data after its code (CG-mpw-data) -- began
     * pass 2 inside it: each PROC was taken for a label in the section, its
     * code went into ~MAIN, and a forward branch to one of its `_` labels,
     * defined in pass 1 under the PROC's own segment, became an external. */
    ctx->codegen.in_section = false;
    ctx->codegen.orca_in_seg = false;   /* ASM-227 */
    /* Ledger ASM-case-pass.  A CASE directive applies from where it stands, on every walk:
     * each pass starts in the command line's case mode.  Pass 2 inherited the mode pass 1
     * ended in, so Teach's MacRez.asm (`case on` at line 1925) made `bne Decompress` at line
     * 1469 miss its label `decompress` and become an external. */
    if (ctx->codegen.symbols)
        symtab_set_case_sensitive(ctx->codegen.symbols, ctx->options.case_sensitive);
    ctx->if_depth = 0;
    memset(ctx->if_stack, 0, sizeof(ctx->if_stack));
    ctx->open_aif_active = false;
    ctx->open_aif_skipping = false;
    ctx->open_aif_target[0] = '\0';
    ctx->open_aif_file[0] = '\0';
    ctx->open_aif_line = 0;
    ctx->open_aif_mpw = false;
    ctx->open_aif_backjumps = 0;
    ctx->defining_macro = NULL;
    ctx->macro_name_pending = false;
    /* Ledger ASM-28.  Macro GLOBALS start over with each walk.  A GBLA must
     * persist across macro expansions WITHIN a pass -- that is what makes
     * `EQUDS` lay consecutive equates out -- but a global that also survives
     * into the next walk accumulates, so every layout-settle walk produced a
     * different layout and the 64-pass cap was reached without converging. */
    macro_table_reset_globals(ctx->macros);
    /* Ledger ASM-28.  And the ASSEMBLER's own SET variables: `&name SETA expr`
     * outside a macro body is handled by dir_symbol.c and lands in the symbol
     * table as SYM_SET, which survives every walk.  GSFirmware's `EQUDS`
     * advances one, so `RDADDRHOOK` moved by exactly $42 per settle walk
     * ($44, $86, $C8, $10A, ...) and the layout could never reach a fixpoint.
     * A SET variable's lifetime is one pass. */
    if (ctx->codegen.symbols)
        symtab_remove_by_type(ctx->codegen.symbols, SYM_SET);

    /* Ledger ASM-28.  And the program counter, which no pass ever reset.
     * Every real segment opens with START/PROC/ORG and so sets it, which is
     * why this was invisible -- but source that reads `*` BEFORE any segment
     * directive saw the value the previous walk had left behind.  GSFirmware's
     * equates do exactly that (`HOOKS EQUDS *`), so its three hook equates
     * advanced by the section's own size on every settle walk -- $44, $86,
     * $C8, $10A, ... -- and the layout could not converge.
     *
     * A walk of the source starts at the beginning of the source. */
    codegen_set_pc(&ctx->codegen, 0);
    ctx->codegen.org_ovl = false;       /* an overlay is within one walk */
    ctx->codegen.ovl_back = 0;
    ctx->skip_macro_body = false;
    /* Ledger ASM-202: the macro library list starts empty on every walk; the
     * macros already read keep their library. */
    memset(ctx->mlib_slot, 0, sizeof ctx->mlib_slot);
    ctx->mlib_in_mem = 0;
    ctx->mlib_reading = 0;
    ctx->terminal_error = false;
    macro_table_set_library(ctx->macros, 0);

    /* Reset macro expansion counter so @-local labels get the same
     * mangled suffix in pass 1 and pass 2. */
    macro_table_reset_exp_counter(ctx->macros);

    /* Reset @-local label scope counter so that pass 1 and pass 2
     * assign the same scoped names (`_s<seg>_l<id>_@foo`). */
    ctx->codegen.outer_label_id = 0;
    ctx->codegen.pending_scope_advance = false;
    /* Reset the per-PROC scope counter (per-PROC plain alias) so pass 1 and
     * pass 2 assign identical `_s<seg>_l<proc_id>_name` keys to plain labels. */
    ctx->codegen.proc_scope_id = 0;

    /* Reset WHILE loop state */
    for (int i = 0; i < MAX_WHILE_DEPTH; i++) {
        if (ctx->while_stack[i].body) {
            for (int j = 0; j < ctx->while_stack[i].body_count; j++) {
                free(ctx->while_stack[i].body[j]);
            }
            free(ctx->while_stack[i].body);
            ctx->while_stack[i].body = NULL;
        }
        ctx->while_stack[i].body_count = 0;
        ctx->while_stack[i].body_capacity = 0;
        ctx->while_stack[i].collecting = false;
        ctx->while_stack[i].skipping = false;
        ctx->while_stack[i].nested_while_count = 0;
        ctx->while_stack[i].condition[0] = 0;
    }
    ctx->while_depth = 0;
    if (ctx->while_replay) {
        for (int i = 0; i < ctx->while_replay_count; i++) {
            free(ctx->while_replay[i]);
        }
        free(ctx->while_replay);
        ctx->while_replay = NULL;
    }
    ctx->while_replay_count = 0;
    ctx->while_replay_index = 0;
    ctx->while_replay_cond[0] = 0;

    codegen_reset(&ctx->codegen, pass);
    ctx->codegen.emit_debug_info = ctx->options.emit_debug_info;
    if (ctx->options.debug_info_file) {
        safe_strcpy(ctx->codegen.debug_info_file, ctx->options.debug_info_file,
                    sizeof(ctx->codegen.debug_info_file));
    } else {
        ctx->codegen.debug_info_file[0] = '\0';
    }

    /* Restore initial CPU mode from options (codegen_reset clears it) */
    if (ctx->options.start_native) {
        ctx->codegen.cpu_state.e_flag = false;
        ctx->codegen.cpu_state.m_flag = !ctx->options.start_long_a;
        ctx->codegen.cpu_state.x_flag = !ctx->options.start_long_i;
    }

    if (filestack_push(ctx->files, ctx->options.input_file) < 0) {
        report_error(ctx, "Cannot open input file");
        return -1;
    }
    ingest_prescan_top(ctx);  /* E-INGEST read-only pre-scan of the main input */

    /* Push pre-include files on TOP of the stack so they are read first,
     * then the main input continues. Push in reverse list order so the
     * first --pre-include on the command line is processed first.
     * A missing pre-include is a soft failure (warning, not fatal):
     * some corpus files only need the pre-include conditionally. */
    for (int i = ctx->options.pre_include_count - 1; i >= 0; i--) {
        if (filestack_push(ctx->files, ctx->options.pre_includes[i]) < 0) {
            fprintf(stderr, "warning: cannot open pre-include '%s'\n",
                    ctx->options.pre_includes[i]);
        } else {
            ingest_prescan_top(ctx);  /* E-INGEST: scan each pushed pre-include */
        }
    }

    const char *line;
    while (!ctx->end_seen && (line = filestack_readline(ctx->files)) != NULL) {
        asm_prune_loaded_files(ctx);   /* ASM-242 */
        /* Ledger ASM-01: a source line longer than the reader's buffer used to
         * be split silently, with the tail assembled as a fresh logical line.
         * Fatal, not advisory: the bytes that follow are not what the author
         * wrote, and no later diagnostic would point anywhere useful. */
        {
            int ovf_line = 0;
            if (filestack_take_overflow(ctx->files, &ovf_line)) {
                fprintf(stderr, "%s:%d: error: source line exceeds the %u-character "
                        "limit; the remainder would be assembled as a separate line\n",
                        filestack_current_file(ctx->files) ?
                            filestack_current_file(ctx->files) : "<input>",
                        ovf_line, 1023u);
                ctx->codegen.fatal_errors++;
                ctx->error_count++;
                return -1;
            }
        }
        ctx->line_count++;
        /* R9/R10: a stable per-pass statement index (identical across passes for
         * the same source line) keys the phase-skew set. */
        ctx->codegen.cur_stmt_idx = (uint32_t)ctx->line_count;
        expr_dialect_sync(ctx);   /* ASM-178 */
        ctx->orca_open_line = true;   /* ASM-237 */
        process_line(ctx, line);
        ctx->orca_open_line = false;
        if (ctx->terminal_error) return -1;   /* ASM-202: ORCA/M terminal error (p. 479) */

        if (ctx->options.max_errors > 0 && ctx->error_count >= ctx->options.max_errors) {
            fprintf(stderr, "Too many errors, assembly aborted.\n");
            break;
        }
    }

    /* Validate no unclosed blocks at EOF */
    int eof_errors_before = ctx->error_count;   /* ASM-43 */
    if (ctx->if_depth > 0) {
        char msg[128];
        snprintf(msg, sizeof(msg), "unterminated IF block (%d level%s still open at end of file)",
                 ctx->if_depth, ctx->if_depth > 1 ? "s" : "");
        report_error(ctx, msg);
    }
    if (ctx->open_aif_active) {
        /* ASM-191: reported at the branch that set it up. */
        ctx->error_count++;
        if (ctx->open_aif_mpw)
            fprintf(stderr, "%s:%d: error: GOTO target '%s' was not found after "
                    "the GOTO: outside a macro MPW jumps only forward, to a label "
                    "defined in a later statement (MPW 3.0 Assembler Reference "
                    "p. 176)\n", ctx->open_aif_file, ctx->open_aif_line,
                    ctx->open_aif_target);
        else
            fprintf(stderr, "%s:%d: error: AIF/AGO target '%s' was not reached "
                    "before end of input\n", ctx->open_aif_file,
                    ctx->open_aif_line, ctx->open_aif_target);
    }
    if (ctx->while_depth > 0) {
        char msg[128];
        snprintf(msg, sizeof(msg), "unterminated WHILE block (%d level%s still open at end of file)",
                 ctx->while_depth, ctx->while_depth > 1 ? "s" : "");
        report_error(ctx, msg);
    }
    if (ctx->codegen.in_phase) {
        report_error(ctx, "unterminated PHASE block at end of file (missing DEPHASE)");
    }
    /* Ledger ASM-11, second half.  `DBG-12f` in the old remediation record claims
     * unclosed blocks at EOF are validated; MACRO was not among them, so a
     * definition left open at end of input was accepted silently -- every line
     * after it was swallowed as macro body and nothing was assembled from them. */
    if (ctx->defining_macro) {
        report_error(ctx, "unterminated MACRO definition at end of file "
                          "(missing MEND); every line after it was consumed as "
                          "macro body");
    }
    if (ctx->macro_name_pending) {
        report_error(ctx, "MACRO at end of file with no name line following it");
    }

    /* ASM-43: record how many of pass 1's errors came from the block above. */
    if (ctx->pass == 1) {
        ctx->eof_structural_errors = ctx->error_count - eof_errors_before;
    }

    /* --strict-symbols, the MULTIDEF half.
     *
     * A duplicate definition does not error and does not win: the symbol table
     * FREEZES the label at its first definition and assembly continues. Every
     * later reference silently resolves to the wrong address. a2engine met this
     * twice -- `blk_morning` against `BLK_MORNING`, and `RES_STUB` against
     * `res_stub`, both because symbols are case-INSENSITIVE -- and the second
     * time the build's own output filter hid the warning entirely, shipping a
     * pointer table of 0,1,2,3.
     *
     * Scanned from the symbol table rather than by intercepting the library's
     * stderr message: the flag is the fact, the text is just a rendering of it. */
    /* FINAL EMIT PASS ONLY. This function runs once per pass -- pass 1, the
     * layout-settle walks, and pass 2 -- so an unguarded scan reported the same
     * collision three times over. Same shape as the settle-pass warning noise
     * already recorded in these findings: a diagnostic emitted from a
     * non-final pass is at best duplicated and at worst wrong. */
    /* Ledger ASM-194: redefinitions, by the rule of each one's dialect. */
    if (ctx->codegen.pass == 2 && !ctx->codegen.layout_only)
        asm_redef_report(ctx);
    /* Ledger ASM-196: an MNOTE error level above MERR (default 0) stops an
     * ORCA/M build before the link, not the assembly: the object is written
     * and only the link is withheld (ORCA/M 2.0 pp. 50, 116, 330, 410; levels
     * 2-16 are recoverable, p. 471, and only a terminal error aborts the
     * assembly, pp. 117, 478).  So it is not an error_count error, which
     * would suppress the object: it sets mnote_exceeded, and asm_assemble
     * returns nonzero so a make or script stops before its link step. */
    if (ctx->codegen.pass == 2 && !ctx->codegen.layout_only &&
        ctx->codegen.mnote_level > ctx->codegen.merr && !ctx->mnote_reported) {
        ctx->mnote_reported = true;
        ctx->mnote_exceeded = true;
        fprintf(stderr, "%s:%d: error: maximum error level %d (this MNOTE) exceeds MERR %d: "
                "the object is written, but ORCA/M does not go on to the link "
                "(ORCA/M 2.0 pp. 116, 330, 353, 410)\n",
                ctx->codegen.mnote_file, ctx->codegen.mnote_line,
                ctx->codegen.mnote_level, ctx->codegen.merr);
    }

    if (ctx->options.strict_symbols && ctx->symbols &&
        ctx->codegen.pass == 2 && !ctx->codegen.layout_only) {
        multidef_scan_t scan;
        memset(&scan, 0, sizeof scan);
        scan.ctx = ctx;
        symtab_iterate(ctx->symbols, multidef_report_cb, &scan);
    }

    return ctx->error_count > 0 ? -1 : 0;
}

/*===========================================================================
 * Rosetta Extension Outputs
 *===========================================================================*/

static void build_output_path(char *out, size_t out_sz, const char *base, const char *ext) {
    if (!out || out_sz == 0) return;
    if (!base || !*base) base = "a.out";

    const char *slash = strrchr(base, '/');
    const char *bslash = strrchr(base, '\\');
    const char *sep = slash;
    if (bslash && (!sep || bslash > sep)) sep = bslash;

    const char *dot = strrchr(base, '.');
    if (dot && sep && dot < sep) dot = NULL;

    size_t base_len = dot ? (size_t)(dot - base) : strlen(base);
    if (base_len + strlen(ext) + 1 > out_sz) base_len = out_sz - strlen(ext) - 1;

    memcpy(out, base, base_len);
    out[base_len] = '\0';
    strncat(out, ext, out_sz - base_len - 1);
}

static void load_segments_into_sim(sim_context_t *sim, const omf_file_t *omf) {
    if (!sim || !omf) return;
    for (size_t i = 0; i < omf->segment_count; i++) {
        const omf_segment_t *seg = &omf->segments[i];
        if (seg->data && seg->data_len > 0) {
            lib65816_sim_load(sim, seg->org, seg->data, seg->data_len);
        }
    }
}

static void simulate_timing_regions(asm_context_t *ctx) {
    rosetta_extensions_t *ext = &ctx->codegen.rosetta_ext;
    if (ext->timing.region_count == 0) return;

    sim_context_t *sim = lib65816_sim_create();
    if (!sim) return;

    for (int i = 0; i < ext->timing.region_count; i++) {
        timing_region_t *region = &ext->timing.regions[i];
        if (region->end_addr <= region->start_addr) continue;

        lib65816_sim_reset(sim);
        load_segments_into_sim(sim, ctx->omf);

        sim->cycle_limit = 1000000;
        sim->regs.pc = (uint16_t)(region->start_addr & 0xFFFF);
        sim->regs.pbr = (uint8_t)((region->start_addr >> 16) & 0xFF);
        sim->regs.stopped = false;

        bool completed = false;
        while (!sim->regs.stopped) {
            uint32_t pc = ((uint32_t)sim->regs.pbr << 16) | sim->regs.pc;
            if (pc >= region->end_addr) {
                completed = true;
                break;
            }
            if (sim->cycle_limit > 0 && sim->cycles >= sim->cycle_limit) {
                sim->regs.stopped = true;
                break;
            }
            lib65816_sim_step(sim);
        }

        uint64_t cycles = sim->cycles;
        if (cycles > (uint64_t)INT32_MAX) cycles = INT32_MAX;
        region->min_cycles = (int)cycles;
        region->max_cycles = (int)cycles;

        if (!completed && ctx->options.verbose) {
            fprintf(stderr, "Warning: TIMING region '%s' did not reach end (cycles=%llu)\n",
                    region->label, (unsigned long long)sim->cycles);
        }
    }

    lib65816_sim_destroy(sim);
}

static void simulate_emulate_blocks(asm_context_t *ctx) {
    rosetta_extensions_t *ext = &ctx->codegen.rosetta_ext;
    if (ext->emulate.block_count == 0) return;

    sim_context_t *sim = lib65816_sim_create();
    if (!sim) return;

    for (int i = 0; i < ext->emulate.block_count; i++) {
        emulate_block_t *block = &ext->emulate.blocks[i];
        if (block->end_addr == 0) continue;

        lib65816_sim_reset(sim);
        load_segments_into_sim(sim, ctx->omf);

        sim->cycle_limit = 2000000;
        sim->regs.pc = (uint16_t)(block->start_addr & 0xFFFF);
        sim->regs.pbr = (uint8_t)((block->start_addr >> 16) & 0xFF);
        sim->regs.stopped = false;

        bool completed = false;
        while (!sim->regs.stopped) {
            uint32_t pc = ((uint32_t)sim->regs.pbr << 16) | sim->regs.pc;
            if (pc >= block->end_addr) {
                completed = true;
                break;
            }
            if (sim->cycle_limit > 0 && sim->cycles >= sim->cycle_limit) {
                sim->regs.stopped = true;
                break;
            }
            lib65816_sim_step(sim);
        }

        block->exec_cycles = sim->cycles;
        block->completed = completed;
        block->timed_out = (!completed && sim->cycle_limit > 0 && sim->cycles >= sim->cycle_limit);
        block->final_pc = ((uint32_t)sim->regs.pbr << 16) | sim->regs.pc;
        block->verify_passed = true;
        block->verify_fail_mask = 0;

        bool any_checks = block->expected.check_a || block->expected.check_x ||
                          block->expected.check_y || block->expected.check_sp ||
                          block->expected.check_p;
        if (block->verify) {
            if (!block->completed) {
                block->verify_passed = false;
            } else if (any_checks) {
                if (block->expected.check_a &&
                    (uint16_t)sim->regs.a != block->expected.a) {
                    block->verify_fail_mask |= EMU_VERIFY_A;
                }
                if (block->expected.check_x &&
                    (uint16_t)sim->regs.x != block->expected.x) {
                    block->verify_fail_mask |= EMU_VERIFY_X;
                }
                if (block->expected.check_y &&
                    (uint16_t)sim->regs.y != block->expected.y) {
                    block->verify_fail_mask |= EMU_VERIFY_Y;
                }
                if (block->expected.check_sp &&
                    (uint16_t)sim->regs.s != block->expected.sp) {
                    block->verify_fail_mask |= EMU_VERIFY_SP;
                }
                if (block->expected.check_p &&
                    sim->regs.p != block->expected.p) {
                    block->verify_fail_mask |= EMU_VERIFY_P;
                }
                block->verify_passed = (block->verify_fail_mask == 0);
            }
        }

        if (block->verify && !block->completed && ctx->options.verbose) {
            fprintf(stderr, "Warning: EMULATE block did not reach end (start=$%06X end=$%06X pc=$%06X)\n",
                    block->start_addr, block->end_addr, block->final_pc);
        }
        if (block->verify && block->completed && !block->verify_passed && ctx->options.verbose) {
            fprintf(stderr, "Warning: EMULATE verify failed (start=$%06X end=$%06X mask=$%02X)\n",
                    block->start_addr, block->end_addr, block->verify_fail_mask);
        }
    }

    lib65816_sim_destroy(sim);
}

/*===========================================================================
 * Main Assembly Entry Point
 *===========================================================================*/

/* ASM-179: the evaluator's view of segment ORGs (expr_set_segment_org_query). */
static bool asm_segment_org(void *user, uint16_t seg, uint32_t *org) {
    asm_context_t *ctx = (asm_context_t *)user;
    if (!ctx || !ctx->omf) return false;
    for (size_t s = 0; s < ctx->omf->segment_count; s++) {
        if (ctx->omf->segments[s].seg_num == seg) {
            *org = ctx->omf->segments[s].org;
            return true;
        }
    }
    return false;
}

/* Ledger ASM-221.  Asm65816 opens no segment outside START..END (FKeep SKLDF keeps
 * nothing while ENDF is set), so an ORCA/APW object has no ~MAIN: the five objects
 * on European disk 0788 BUSYBOX.ASM begin with their first START.  asmiigs always
 * opens the implicit ~MAIN; an ORCA object leaves it out when it holds nothing.
 * The segments after it are numbered one lower, in the object and in the debug
 * sidecars.  An interseg record would name segments by number, so its presence
 * keeps ~MAIN (ASM-216: an ORCA object has none). */
static uint16_t asm_orca_omit_main(asm_context_t *ctx) {
    if (!ctx->codegen.orca_object || !ctx->omf || ctx->omf->segment_count < 2) return 0;
    const omf_segment_t *m = omf_find_segment(ctx->omf, "~MAIN");
    if (!m || m->data_len || m->res_space || m->symbol_count || m->extern_ref_count ||
        m->def_rec_count ||
        m->reloc_count)
        return 0;
    for (size_t s = 0; s < ctx->omf->segment_count; s++)
        if (ctx->omf->segments[s].interseg_count) return 0;
    return m->seg_num;
}

/* ASM-204: the data areas the current segment named in USING. */
static bool asm_using_segment(void *user, int i, uint16_t *seg) {
    asm_context_t *ctx = (asm_context_t *)user;
    if (!ctx || !ctx->omf || i < 0 || i >= ctx->codegen.using_count) return false;
    omf_segment_t *s = omf_find_segment(ctx->omf, ctx->codegen.using_segments[i]);
    *seg = s ? s->seg_num : 0;
    return true;
}

int asm_assemble(asm_context_t *ctx) {
    if (!ctx) return -1;
    expr_set_segment_org_query(asm_segment_org, ctx);
    expr_set_using_query(asm_using_segment, ctx);

    /* Check input file exists before starting assembly */
    FILE *check = fopen(ctx->options.input_file, "r");
    if (!check) {
        report_error(ctx, "Cannot open input file");
        return -1;
    }
    fclose(check);

    /* Pass 1: Collect symbols.
     * Bug 311: Reserve 5 bytes for ALL unresolved forward conditional branches.
     * On pass 2, force those same sites to emit inverted+BRL (5 bytes) so label
     * offsets computed on pass 1 match pass 2 exactly. No iteration needed —
     * backward branches are always resolved on pass 1, so they get correct 2-byte
     * sizing. The 5-byte reservations make labels further apart, which pushes
     * backward distances SHORTER (more in-range), never out of range. */
    ctx->line_count = 0;
    ctx->load_count = 0;   /* ASM-149 */
    ctx->codegen.expanded_branch_count = 0;  /* Reset expansion tracking */
    if (do_pass(ctx, 1) < 0) {
        /* Continue anyway if only forward reference errors */
    }

    /* Check for undefined symbols.
     *
     * ENTRY-declared symbols that are never defined in this module are
     * treated as implicit externals (MPW's -unsafe semantics): the symbol
     * was promised to the linker as this module's export, and if the user
     * forgot to define it, the linker will catch the resulting unresolved
     * reference later. This lets large GS/OS-era sources compile module-
     * by-module even when a bundle like sane.asm declares ENTRY for names
     * that live in a sibling .aii file included in the final link set.
     *
     * Non-exported undefined refs (forward JSRs to labels that never
     * appear) remain errors — they are almost always real bugs.
     */
    symbol_t *undefined[100];
    size_t undef_count = symtab_get_undefined(ctx->symbols, undefined, 100);
    if (undef_count > 0) {
        for (size_t i = 0; i < undef_count; i++) {
            symbol_t *sym = undefined[i];
            if (sym->flags & SYMF_EXPORTED) {
                /* ENTRY-declared, never defined: demote to external */
                sym->flags &= ~SYMF_FORWARD;
                sym->flags |= SYMF_IMPORTED;
                continue;
            }
            fprintf(stderr, "Error: Undefined symbol '%s'\n", sym->name);
            ctx->error_count++;
        }
    }

    /* ASM-FIX-001 Phase 1: tighten forward-reference BRA sites before
     * pass 2 runs.  Only touches expansion sites where the mnemonic was
     * BRA (not conditional); if the target is now resolvable and fits
     * [-128,127], marks the site tight and shifts symbols/sites in the
     * same segment down by one byte.  Pass 2 then emits the short form
     * and PC progression stays consistent.  Runs AFTER the trampoline so the
     * @-scope it resolves against is the settled (promoted) one pass-2 uses. */
    if (ctx->codegen.relax_branches) {
        int tightened = codegen_relax_branches_phase1(&ctx->codegen);
        if (ctx->options.verbose) {
            fprintf(stderr,
                "Branch relaxation: tightened %d site(s) of %zu (BRA 3->2 bytes, "
                "conditional 5->2 bytes)\n",
                tightened, ctx->codegen.expanded_branch_count);
        }
    }

    /* #10b layout-settle (ASM_LAYOUT_SETTLE, default OFF): the relax pass leaves
     * symbol values that are a branch-only PREDICTION; when MULTIDEF-reused labels
     * (gquit done/loop) flip short<->long across passes the prediction is +N out of
     * phase (gquit good_time -> bne D0 05 not D0 01 -> splash hang). Re-walk as pass 2
     * in layout-only mode (no bytes/relocs; labels re-defined at their ACTUAL settled
     * PC) to a checksum fixpoint so the real pass 2 emits correct displacements. Runs
     * BEFORE the ~MAIN reset below so that reset re-establishes out_seg for the real
     * pass 2. Gated OFF => byte-identical; the GS.OS kernel build opts in. */
    {
        /* DEFAULT FLIPPED TO ON (2026-07-29).  Previously default-OFF "to stay
         * byte-identical", but that measured identity against *prior asmiigs
         * output*, not against the real binary.  With the pass off, Ultima III's
         * ULT3 reassembled 196/17408 bytes wrong and EXOD 91/26208 wrong -- every
         * diff an address operand shifted by a constant per region, exactly the
         * out-of-phase prediction this pass exists to settle.  With it on, ULT3,
         * EXOD and SUBS are all byte-identical to the shipped 1983 binaries.
         *
         * Verified no-regression: the full ctest suite fails the SAME 4 tests with
         * the pass on and off (byte_diff_ad35driver + byte_diff_serial = a missing
         * fixture; pciigs_e2e; gsosrec_reloc), so enabling it costs nothing and
         * removes a silent wrong-address generator. */
        /* Ledger ASM-31. Turning the settle walk off does not make the
         * assembler simpler, it makes it WRONG: two-pass sizing is not
         * self-consistent on its own, so a forward-referenced small `EQU`
         * puts every later address one byte out of phase, and the run still
         * exits 0. That was the measured behaviour of the old default --
         * Ultima III reassembled 196/17408 bytes wrong, silently.  The
         * ASM_LAYOUT_SETTLE=0 switch that skipped the walk was removed by
         * ASM-184. */
        /* Ledger ASM-19, half two.  A source that already failed pass 1 can never
         * settle -- each walk stops at the same error -- so the loop fell out of
         * the 64-pass cap and printed "the output should NOT be trusted as
         * byte-exact" on a TWO-LINE file with one typo.  A message that fires on
         * every failed assembly trains the reader to filter it, which destroys
         * the value of the real one.
         *
         * The test is the count from PASS 1, not from inside the loop: the settle
         * walks are speculative and their errors are discarded afterwards, so
         * treating any in-walk error as "done" would suppress the real
         * non-convergence report as well. */
        /* Ledger ASM-43.  The rule above ("pass 1 failed, so do not settle")
         * is right for a source that is simply wrong and wrong for a source
         * whose pass-1 diagnostic was ITSELF a product of the provisional
         * layout.  Pass 1 sizes every forward branch long, so a conditional
         * assembly guard that measures a distance -- `if (_end-ProcFour+$FF9B)
         * <>$10000` in GS.OS/P8/MliSrc.aii -- gets the conservative answer,
         * takes the wrong arm, and expands a macro that errors.  Those errors
         * then disabled the very walk that would have tightened the layout the
         * guard was asking about, and pass 2 repeated them.  Self-sealing.
         *
         * The two cases are separated by asking whether the layout MOVED.
         * Below, the walk runs even after pass-1 errors, and its error count is
         * adopted only if the settled checksum differs from the pass-1 one --
         * i.e. only when pass 1 was measuring something that no longer exists.
         * A source with a plain typo settles at the first walk with an
         * identical checksum, so its errors stand, which is what keeps ASM-19
         * fixed. */
        bool pass1_errors = ctx->error_count > 0;
        int saved_ec = ctx->error_count;
        int saved_se = ctx->codegen.strict_errors;
        uint32_t prev = codegen_layout_checksum(&ctx->codegen);
        int walk_ec = saved_ec;              /* ASM-43: errors of the last walk */
        bool walk_aborted = false;           /* ASM-43: a walk bailed out */
        bool converged = false;
        /* 64 (was 8): PROC_SCOPE re-resolves a reused label to its nearer
         * same-SEG instance, which shrinks a mis-relaxed long branch back to
         * short; that size delta cascades through relaxation and needs more
         * settle passes to reach the checksum fixpoint (an 8-cap left the
         * kernel ~10 bytes short of convergence -> a jsr to a stale addr).
         * The loop still breaks early on cur==prev, so a converging build
         * pays nothing; only a slow-to-settle one uses the headroom. */
        for (int it = 0; it < 64; it++) {
            /* Each source walk must begin in the implicit ~MAIN segment.
             * The previous walk ends in the last PROC/START segment; if
             * that state leaks into the next walk, labels preceding the
             * first START (notably compiler-emitted globals/BSS) are
             * reassigned to the code segment.  The linker then resolves
             * those globals on top of executable instructions. */
            omf_segment_t *settle_main = omf_find_segment(ctx->omf, "~MAIN");
            if (settle_main) {
                ctx->codegen.out_seg = settle_main;
                ctx->codegen.segment = settle_main->seg_num;
            }
            ctx->codegen.layout_only = true;
            ctx->line_count = 0;
            ctx->load_count = 0;   /* ASM-149 */
            /* ASM-43: each walk is measured on its own, not cumulatively,
             * so `walk_ec` answers "does this layout still error?" rather
             * than "has anything errored since pass 1?". */
            ctx->error_count = 0;
            /* A layout walk estimates positions without emitting data.
             * Keep it out of the final listing, including macro cycle
             * totals and diagnostics. The emission pass lists the settled
             * source once with its actual bytes and addresses. */
            listing_t *saved_listing = ctx->listing;
            ctx->listing = NULL;
            int rc = do_pass(ctx, 2);
            ctx->listing = saved_listing;
            walk_ec = ctx->error_count;
            ctx->codegen.layout_only = false;
            if (rc < 0) { walk_aborted = true; break; }
            uint32_t cur = codegen_layout_checksum(&ctx->codegen);
            if (getenv("ASM_SETTLE_DBG")) {
                fprintf(stderr, "[SETTLE it=%d] checksum=$%08X\n",
                        it, (unsigned)cur);
            }
            if (cur == prev) { converged = true; break; }
            prev = cur;
        }
        /* ASM-43.  Adopt the settled walk's count only when the layout
         * actually moved AND the walk ran to a fixpoint.  Anything else --
         * an aborted walk, a non-convergent one, or a layout that never
         * shifted -- leaves pass 1's count exactly as it was, because in
         * those cases there is no better measurement to prefer and
         * discarding a real error is the worse failure. */
        /* The discriminator is the walk's own error count, NOT whether
         * the layout checksum moved.  Measured: the checksum is taken
         * AFTER relaxation, so a guard that read a provisional distance
         * mid-pass-1 can be wrong about a layout that is already final by
         * the time the checksum exists -- the minimal fixture settles at
         * it=0 and would be missed.  "Does this error still happen when
         * the source is re-walked on the settled layout?" asks the
         * question directly. */
        /* Only the layout-dependent portion of pass 1's count is
         * eligible; the structural EOF errors are a floor. */
        int eof_floor = ctx->eof_structural_errors;
        int eligible = saved_ec - eof_floor;
        if (pass1_errors && converged && !walk_aborted &&
            walk_ec < eligible) {
            ctx->error_count = walk_ec + eof_floor;
            ctx->asm43_adjusted = true;   /* ASM-201: final pass counts every hit */
            /* Not debug output.  Pass 1 has ALREADY printed those
             * diagnostics by the time we learn they were provisional,
             * and a reader looking at "Instruction 'PEA' requires
             * 65816" has no way to know the final layout never
             * assembles that line.  Swallowing the prints instead
             * would mean buffering every diagnostic path in the
             * assembler and risking the loss of a real one; saying
             * which ones to disregard costs nothing and loses none. */
            if (walk_ec < eligible) {
                fprintf(stderr,
                        "Note: %d of the %d error(s) reported above were "
                        "measured on the provisional pass-1 layout and do "
                        "not recur once the layout settles; they are not "
                        "counted (ledger ASM-43).\n",
                        eligible - walk_ec, saved_ec);
            }
        } else {
            ctx->error_count = saved_ec;
        }
        ctx->codegen.strict_errors = saved_se;
        /* Non-convergence is the silent-corruption case: the layout never
         * settled, so pass 2 emits displacements computed from a symbol table
         * that is still moving.  Previously the loop just fell out of the cap
         * and said nothing, which is how wrong addresses reach a binary that
         * otherwise looks fine.  Say so loudly. */
        /* TEST HOOK, default-off.  Non-convergence is by nature hard to
         * provoke on demand -- the ledger's own reproducer (an anonymous
         * SCOPE, ASM-18) converges now that it is fixed -- so the guard would
         * otherwise be untestable and could only be asserted NOT to fire.
         * `asmiigs_fail_loud` sets this to prove it does. */
        if (getenv("ASM_SETTLE_FORCE_NONCONVERGENCE")) converged = false;

        /* ASM-43: a walk that bailed out did not fail to CONVERGE, it
         * failed outright, and the error that stopped it is already
         * reported.  Claiming non-convergence on top of it is the
         * every-failed-assembly noise ASM-19 removed. */
        if (!converged && !walk_aborted) {
            /* Ledger ASM-19, half one.  This said the output "should NOT be
             * trusted as byte-exact" and then shipped it with rc=0 -- the
             * silent-success shape this whole phase is about.  An artefact
             * the assembler itself does not trust is not a build product.
             *
             * ASM_SETTLE_NONCONVERGENCE=warn keeps the old behaviour for
             * anyone who needs the bytes anyway; it has to be asked for. */
            const char *nc = getenv("ASM_SETTLE_NONCONVERGENCE");
            bool warn_only = nc && strcmp(nc, "warn") == 0;
            fprintf(stderr,
                    "%s: layout did not reach a fixpoint after 64 settle "
                    "passes -- emitted addresses may be out of phase and the "
                    "output should NOT be trusted as byte-exact. "
                    "(Re-run with ASM_SETTLE_DBG=1 to trace the checksum\n"
                    "%s)\n",
                    warn_only ? "warning" : "error",
                    warn_only ? "" : "; ASM_SETTLE_NONCONVERGENCE=warn to "
                                     "downgrade this to a warning.");
            if (!warn_only) {
                ctx->error_count++;
                ctx->codegen.fatal_errors++;
            }
        }
    }

    /* Reset peephole optimizer for pass 2 (only count pass 2 optimizations) */
    if (ctx->options.optimize) {
        peephole_init();
    }

    /* Reset codegen segment pointer to ~MAIN for Pass 2 so code before the
     * first START directive lands in the same default segment. */
    {
        omf_segment_t *main_seg = omf_find_segment(ctx->omf, "~MAIN");
        if (main_seg) {
            main_seg->data_len = 0;  /* Clear Pass 1 data */
            main_seg->unused = 0;
            main_seg->reloc_count = 0;
            main_seg->interseg_count = 0;
            main_seg->extern_ref_count = 0;
            main_seg->def_rec_count = 0;   /* ASM-227 */
            ctx->codegen.out_seg = main_seg;
            ctx->codegen.segment = main_seg->seg_num;
        }
    }

    /* Enable CREF tracking for Pass 2 */
    if (ctx->options.show_cref) {
        ctx->codegen.cref_callback = cref_record_ref;
        ctx->codegen.cref_user = ctx;
    }

    /* Provisional passes may see a forward absolute EQU as unresolved.
     * Only final emission decides whether a pipe expression is unsupported. */
    expr_reset_pipe_errors();
    /* Pass 2: Generate code */
    ctx->line_count = 0;
    ctx->load_count = 0;   /* ASM-149 */
    int final_pass_result = do_pass(ctx, 2);
    if (expr_get_pipe_errors() != 0) {
        fprintf(stderr, "Error: %s: '%s'. "
                        "ORCA pipe operands must be complete, proven absolute "
                        "expressions; symbolic pipe emission is unsupported. "
                        "Macro-time pipe shifts are also unsupported.\n",
                        expr_get_pipe_error_reason(), expr_get_pipe_error());
        ctx->error_count++;
        return -1;
    }
    if (final_pass_result < 0) {
        return -1;
    }

    /* F-FAILLOUD: reconcile any strict-emit diagnostics into the assembler's
     * error_count so a fired DIAG forces a non-zero exit AND suppresses the
     * (silently-wrong) object write below. strict_errors is provably 0 when
     * --strict-emit is OFF, so this is a no-op on every default build (the
     * byte-identity + exit-code floor holds by construction). */
    if (ctx->codegen.strict_errors > 0 && ctx->error_count == 0) {
        ctx->error_count += ctx->codegen.strict_errors;
    }

    /* Ledger ASM-05: errors that guarantee a wrong object always gate, with no
     * opt-in.  These are distinct from the ~200 advisory codegen_error sites
     * below: a duplicate segment name does not merely risk a bad object, it
     * silently discards one segment's body.  Writing that object and exiting 0
     * is the exact failure mode this audit keeps finding. */
    if (ctx->codegen.fatal_errors > 0) {
        ctx->error_count += ctx->codegen.fatal_errors;
    }

    /* Codegen errors (ledger ASM-46, ASM-199): the codegen_error class (~200
     * directive-level sites: INCBIN-open-fail, FILL overflow, DCB too large,
     * ...) increments gen->errors, which is otherwise NEVER read -- the tool
     * prints the error to stderr, still writes the OMF, and exits 0 (a stale
     * or wrong object silently feeds the link). Reconcile it into error_count
     * so those failures gate the object write and the exit code. Kept separate
     * from ROSETTA_STRICT_EMIT (which the kernel build must force OFF). */
    {
        /* DEFAULT FLIPPED TO ON (2026-08-30), reported from a product
         * build.  `INCBIN "missing.bin"` printed
         * `Error at line 3: INCBIN: cannot open 'missing.bin'`, wrote the
         * OMF anyway and exited **0**, so the build script kept going and
         * linked an object with the asset silently absent.  `FILL: count
         * exceeds 64KB` and the rest of the ~200 `codegen_error` sites did
         * the same.  A diagnostic the tool prints and then does not act on
         * is worse than no diagnostic: it is visible in a log nobody reads
         * because the exit code said the build was fine.
         *
         * Ledger ASM-199: unconditional.  The escape (ASM_FAIL_ON_CODEGEN_ERROR=0,
         * then ASM-197's --no-fail-on-codegen-error) existed for a byte
         * comparison against a pre-2026-08-30 artefact; nothing in the corpus,
         * the tests or any build script asked for one, so it is gone. */
        if (ctx->codegen.errors > 0 && ctx->error_count == 0) {
            fprintf(stderr, "error: %u codegen error(s): no object written, exit "
                    "status 1\n",
                    (unsigned)ctx->codegen.errors);
            ctx->error_count += ctx->codegen.errors;
        }
    }

    /* Finalize last segment if not already finalized */
    if (ctx->codegen.out_seg && ctx->codegen.out_seg->data_len > 0) {
        omf_segment_finalize(ctx->codegen.out_seg);
    }

    /* Transfer exported symbols to OMF segments as GLOBAL records */
    {
        symbol_t *exports[1024];
        size_t export_count = symtab_get_exports(ctx->symbols, exports, 1024);
        for (size_t i = 0; i < export_count; i++) {
            symbol_t *sym = exports[i];
            if (!sym || !(sym->flags & SYMF_DEFINED)) continue;

            /* Find the segment this symbol belongs to by seg_num */
            omf_segment_t *target_seg = NULL;
            for (size_t s = 0; s < ctx->omf->segment_count; s++) {
                if (ctx->omf->segments[s].seg_num == sym->segment) {
                    target_seg = &ctx->omf->segments[s];
                    break;
                }
            }
            /* Ledger LNK-01: a GLOBAL's value is SEGMENT-RELATIVE, so an ORG'd
             * segment must have its origin subtracted -- the linker and the
             * System Loader both add the segment's load address back.
             *
             * Only when the segment was matched by seg_num.  A non-relocatable
             * EQU keeps segment 0 (`dir_symbol.c:81` assigns a segment only when
             * the expression is relocatable), never matches a seg_num, and lands
             * on the fallback below; rebasing it would turn an absolute constant
             * into a wrong one. */
            bool seg_matched = (target_seg != NULL);
            /* Ledger ASM-221.  Asm65816 2.1.0 FKeep SKLDF (KL0) keeps no record for the
             * label of START, DATA, PRIVATE or PRIVDATA; ORCA Linker 2.0.3 pass1
             * DefineSegment defines the segment name itself, private when the KIND is.
             * APW's objects agree: BUSY.ROOT `main` and UG.ROOT `initGlobals` have no
             * GLOBAL. */
            if (ctx->codegen.orca_object && seg_matched &&
                strcmp(sym->name, target_seg->seg_name) == 0)
                continue;
            /* Fall back to first segment if not found */
            if (!target_seg && ctx->omf->segment_count > 0) {
                target_seg = &ctx->omf->segments[0];
            }
            uint32_t export_value = (uint32_t)sym->value;
            /* Ledger ASM-154: a temporg label is already the absolute address. */
            if (seg_matched && target_seg->org != 0 && !(sym->flags & SYMF_TEMPORG) &&
                export_value >= target_seg->org) {
                export_value -= target_seg->org;
            }
            if (target_seg) {
                if (getenv("ASM_EXPORT_DBG")) {
                    fprintf(stderr,
                            "[EXPORT] name='%s' value=$%06X symseg=%u omfseg=%u omf='%s'\n",
                            sym->name, (unsigned)sym->value,
                            (unsigned)sym->segment, (unsigned)target_seg->seg_num,
                            target_seg->seg_name);
                }
                if (omf_segment_add_symbol(target_seg, sym->name, export_value, true) == 0) {
                    omf_symbol_t *exported = &target_seg->symbols[target_seg->symbol_count - 1];
                    /* Ledger ASM-154: GS.OS AD3.5.read `jsl Direct_read` into
                     * `read1to1 PROC temporg $01bc00` is jsl $01BD18 in Apple's
                     * APPLEDISK3.5, with no relocation. */
                    exported->is_absolute =
                        (sym->flags & (SYMF_ABSOLUTE | SYMF_TEMPORG)) != 0;
                    /* EQU remains an equate even when its value relocates.
                     * The writer uses Value for constants and SegDisp for
                     * relocatable equates; ordinary labels become GLOBAL. */
                    if (exported->is_absolute || sym->type == SYM_EQUATE)
                        exported->type = 'G';
                    /* Ledger ASM-77: an MPW PROC/FUNC module name that no
                     * EXPORT named is file-private, and so is its segment. */
                    if (seg_matched && (sym->flags & SYMF_FILE_PRIVATE) &&
                        !(sym->flags & SYMF_EXPORT_DECL)) {
                        exported->is_private = true;
                        /* ASM-125: a section's KIND is its first module's
                         * (ASM-123), not any later module's. */
                        if (!target_seg->first_module[0])
                            target_seg->kind |= OMF_ATTR_PRIVATE;
                    }
                }
            }
        }
    }

    /* Ledger ASM-124.  MPW AsmIIGS records a code label named by ENTRY as a
     * private GLOBAL (type $4D, private 1) at its definition.  Apple's
     * GString.lib object: `Entry GStrCompareNoCase1` is GSTRCOMPARENOCASE1 at
     * $0C in GSTRCOMPARENOCASE; EmptyTheSet and IncludeRangeInSet likewise.
     * Private is file scope (LNK-26), so GSOS61-39's other-file public
     * definition of the same name (windmgr's pushwrect) does not clash. */
    if (ctx->omf && ctx->symbols) {
        for (size_t e = 0; e < ctx->codegen.entry_name_count; e++) {
            const char *en = ctx->codegen.entry_names[e];
            if (!en) continue;
            symbol_t *sym = symtab_lookup(ctx->symbols, en);
            if (!sym || !(sym->flags & SYMF_DEFINED) || (sym->flags & SYMF_EXPORTED) ||
                (sym->flags & SYMF_ABSOLUTE) || sym->type != SYM_LABEL)
                continue;
            omf_segment_t *seg = NULL;
            for (size_t s = 0; s < ctx->omf->segment_count; s++)
                if (ctx->omf->segments[s].seg_num == sym->segment) {
                    seg = &ctx->omf->segments[s];
                    break;
                }
            if (!seg) continue;
            bool listed = false;
            for (size_t k = 0; k < seg->symbol_count; k++)
                if (strcasecmp_portable(seg->symbols[k].name, sym->name) == 0)
                    listed = true;
            if (listed) continue;
            uint32_t value = (uint32_t)sym->value;
            if (seg->org != 0 && value >= seg->org) value -= seg->org;
            if (omf_segment_add_symbol(seg, sym->name, value, true) == 0) {
                omf_symbol_t *entry = &seg->symbols[seg->symbol_count - 1];
                if (ctx->codegen.entry_orca && ctx->codegen.entry_orca[e]) {
                    /* Ledger ASM-214.  ORCA/M 2.0 p. 326: "The label field of the ENTRY statement
                     * becomes a global label"; p. 332: only ENTRYs inside a PRIVATE or PRIVDATA
                     * segment are private to the assembly.  The GLOBAL type byte "corresponds
                     * exactly to the type attribute used by the assembler" (p. 494), and a label
                     * on a directive line has type N (p. 345).  Apple's APW objects agree:
                     * European disk 0788 BUSYBOX.ASM O/UG.ROOT has `userID entry` as GLOBAL
                     * type $4E, private 0.  The MPW reading above stays for MPW files. */
                    entry->type = 0x4E;
                    entry->is_private = (seg->kind & OMF_ATTR_PRIVATE) != 0;
                } else {
                    entry->type = 0x4D;
                    entry->is_private = true;
                }
            }
        }
    }

    /* Ledger ASM-123.  MPW LinkIIGS gives a load segment the KIND of its first
     * module, and AsmIIGS writes a plain PROC/FUNC as a private module (ASM-77).
     * Apple's INSTALLER: Main, BuildList and Install open with a plain PROC and
     * are $4000/$C000/$C000; StartUp, Standard and Custom open with PROC EXPORT
     * or ProcName Export and are $8000.  A `Seg` section holds all its modules in
     * one segment here, so it takes its first module's private bit. */
    if (ctx->omf && ctx->symbols) {
        for (size_t s = 0; s < ctx->omf->segment_count; s++) {
            omf_segment_t *sec = &ctx->omf->segments[s];
            if (!sec->first_module[0] || !sec->first_module_plain) continue;
            const symbol_t *first = symtab_lookup(ctx->symbols, sec->first_module);
            if (first && !(first->flags & SYMF_EXPORT_DECL))
                sec->kind |= OMF_ATTR_PRIVATE;
        }
    }

    /* Ledger ASM-20.  An intra-segment ORG that skips bytes was refused under
     * `--format bin` and accepted under OMF, on the stated grounds that it is
     * "harmless under OMF".  It is not.  The bytes keep appending contiguously
     * while `gen->pc` jumps, so the segment-relative relocation offset
     * `pc - out_seg->org` no longer matches the field's real position:
     *
     *     seg1 START / DB $11 / ORG $3000 / lbl DB $22 / DW lbl
     *
     * emitted `CONST len=4` (the gap dropped) with `cRELOC off=$0001`, while the
     * DW field sits at in-segment offset 2 -- so the System Loader patches over
     * the `$22` data byte.
     *
     * An OMF segment carries ONE origin, so a discontiguous ORG inside it is no
     * more representable than in a flat binary.  Refuse it for every format, in
     * one place, rather than in the writer for one of them.  (Padding is the
     * other defensible answer and is rejected for the reason the bin path already
     * gives: an $0800 -> $A000 jump would emit 38K of zeros.) */
    /* Ledger ASM-44.  A backward ORG is accepted on the understanding that
     * the bytes it rewound over are re-covered before anything else is
     * emitted.  If the segment ends with the PC still behind the output
     * cursor, that understanding was wrong and every symbol after the ORG
     * is out of phase -- the same failure ASM-20 refuses in the forward
     * direction, so refuse it here too rather than let the accepted case
     * quietly widen into the unaccepted one. */
    codegen_close_overlay(&ctx->codegen);   /* the last segment's end */
    if (ctx->error_count == 0 && ctx->codegen.org_rewind_bytes > 0) {
        fprintf(stderr,
            "Error: line %d: the backward ORG here rewound %u byte(s) that" 
            " were never re-covered.",
            ctx->codegen.org_rewind_line,
            (unsigned)ctx->codegen.org_rewind_bytes);
        fprintf(stderr,
            "\n       `ORG *-N` is accepted for the self-modifying-code overlay\n"
            "       idiom, where a following `DS N` re-covers the rewound bytes.\n"
            "       Here the PC is still behind the emitted bytes at the end of\n"
            "       the segment, so every symbol after the ORG names an address\n"
            "       the data does not occupy.\n");
        ctx->error_count++;
        return -1;
    }

    if (ctx->error_count == 0 && ctx->codegen.org_discontiguous) {
        fprintf(stderr,
            "Error: line %d: ORG to $%04X inside a segment leaves a gap.\n"
            "       The emitted bytes had reached $%04X. ORG moves the PC but not\n"
            "       the output cursor, so the bytes stay contiguous while every\n"
            "       symbol and relocation after the ORG refers to an address the\n"
            "       data does not occupy.\n"
            "       Start a new segment at the new origin (PROC/START ... ORG),\n"
            "       or assemble each origin into its own file.\n",
            ctx->codegen.org_break_line,
            (unsigned)ctx->codegen.org_break_to,
            (unsigned)ctx->codegen.org_break_from);
        ctx->error_count++;
        return -1;
    }

    /* Write output file. Thread the F-BYTEID write-path gates (F-SUPER etc.)
     * through to the OMF writer. opts all-OFF == byte-identical golden path. */
    if (ctx->error_count == 0) {
        if (ctx->options.output_flat_bin) {
            /* --format bin: write the segment bodies verbatim, in segment order,
             * with no OMF header or record framing.  This is what an Apple II
             * BLOAD expects at the segment's ORG. */
            FILE *bf = fopen(ctx->options.output_file, "wb");
            if (!bf) {
                fprintf(stderr, "Error: Cannot write output file: %s\n",
                        ctx->options.output_file);
                return -1;
            }
            /* A flat binary carries no addresses, so it is only meaningful when
             * the segments are CONTIGUOUS: the loader is given one origin and
             * everything after it must follow byte by byte.
             *
             * This loop used to concatenate the bodies regardless. Two ORGs at
             * discontiguous addresses therefore produced a file whose bytes did
             * not live where the symbols said they did -- symbol resolution
             * honoured the ORG while the emitted image ignored it, silently, with
             * no diagnostic. Reduced case: `blk2` after `ORG $A000` resolves to
             * $A000 and its bytes land at file offset 12, loading to $080C.
             *
             * Refuse instead. Padding the gap is the other defensible answer, but
             * an $0800 -> $A000 jump would emit 38K of zeros that overwrite
             * everything in between on load; a caller who wants that can ask for
             * it, and a caller who does not should be told rather than shipped a
             * wrong image. */
            /* An ORG inside a segment does not start a new one -- it just moves
             * the PC while bytes keep appending -- so the per-segment check below
             * cannot see it. This catches that case. */
            if (ctx->codegen.org_discontiguous) {
                fclose(bf);
                fprintf(stderr,
                        "Error: line %d: ORG to $%04X leaves a gap that "
                        "--format bin cannot represent.\n"
                        "       The emitted bytes had reached $%04X. ORG moves "
                        "the PC but not the output\n"
                        "       cursor, so symbols would resolve to $%04X while "
                        "the bytes load at $%04X --\n"
                        "       every byte after the ORG at the wrong address, "
                        "with no diagnostic.\n"
                        "       Use --format omf, which carries a per-segment "
                        "origin, or assemble each\n"
                        "       origin into its own file.\n",
                        ctx->codegen.org_break_line,
                        (unsigned)ctx->codegen.org_break_to,
                        (unsigned)ctx->codegen.org_break_from,
                        (unsigned)ctx->codegen.org_break_to,
                        (unsigned)ctx->codegen.org_break_from);
                return -1;
            }

            size_t total = 0;
            uint32_t expect_org = 0;
            int have_expect = 0;
            for (size_t s = 0; s < ctx->omf->segment_count; s++) {
                omf_segment_t *sg = &ctx->omf->segments[s];
                if (!sg->data || !sg->data_len) continue;
                if (have_expect && sg->org != expect_org) {
                    fclose(bf);
                    fprintf(stderr,
                            "Error: --format bin cannot represent a "
                            "discontiguous layout.\n"
                            "       Segment %zu starts at $%06X but the previous "
                            "one ends at $%06X.\n"
                            "       A flat binary has no addresses: the loader "
                            "gets ONE origin and every\n"
                            "       byte after it must follow contiguously, so "
                            "the gap would silently shift\n"
                            "       every later byte to the wrong address. Use "
                            "--format omf for a\n"
                            "       multi-segment layout, or emit one file per "
                            "origin.\n",
                            s, (unsigned)sg->org, (unsigned)expect_org);
                    return -1;
                }
                /* Ledger ASM-251: a flat binary has no loader, so apply the
                 * relocations here (asm_apply_relocs_window).  Before, `LDA #^label`
                 * in `ORG $FF40C0` shipped the label's low byte where the bank byte
                 * belongs, and `DC.W label>>16` its low word, silently. */
                uint8_t *img = (uint8_t *)malloc(sg->data_len);
                if (!img) {
                    fclose(bf);
                    fprintf(stderr, "Error: out of memory writing %s\n",
                            ctx->options.output_file);
                    return -1;
                }
                memcpy(img, sg->data, sg->data_len);
                asm_apply_relocs_window(ctx, sg, 0, sg->data_len, img);
                size_t wrote = fwrite(img, 1, sg->data_len, bf);
                free(img);
                if (wrote != sg->data_len) {
                    fclose(bf);
                    fprintf(stderr, "Error: Short write on output file: %s\n",
                            ctx->options.output_file);
                    return -1;
                }
                total += sg->data_len;
                expect_org = sg->org + (uint32_t)sg->data_len;
                have_expect = 1;
            }
            fclose(bf);
            if (ctx->options.verbose) {
                fprintf(stderr, "Flat binary written: %s (%zu bytes)\n",
                        ctx->options.output_file, total);
            }
        } else {
        omf_write_opts_t wopts;
        memset(&wopts, 0, sizeof(wopts));
        ctx->codegen.omit_seg_num = asm_orca_omit_main(ctx);   /* ASM-221 */
        wopts.omit_seg_num = ctx->codegen.omit_seg_num;
        wopts.super_interseg = ctx->options.super_interseg;
        wopts.wide_reloc = ctx->options.wide_reloc;
        if (omf_file_write_opts(ctx->omf, ctx->options.output_file, &wopts) < 0) {
            fprintf(stderr, "Error: Cannot write output file: %s\n",
                    ctx->options.output_file);
            return -1;
        }
        }

        /* Run timing/emulation analysis before exporting debug data */
        simulate_timing_regions(ctx);
        simulate_emulate_blocks(ctx);

        /* Write debug symbols if requested (Sprint 5.5) */
        if (ctx->codegen.debug_sym_file[0] != '\0' && !ctx->codegen.debug_sym_external) {
            if (debug_write_file(ctx->codegen.debug_sym_file, &ctx->codegen, 
                                (debug_format_t)ctx->codegen.debug_sym_format) == 0) {
                if (ctx->options.verbose) {
                    static const char *fmt_names[] = {"ROSETTA", "JSON", "MAME"};
                    fprintf(stderr, "Debug symbols written: %s (%s format)\n",
                            ctx->codegen.debug_sym_file,
                            fmt_names[ctx->codegen.debug_sym_format % 3]);
                }
            } else {
                fprintf(stderr, "Warning: Cannot write debug symbols: %s\n",
                        ctx->codegen.debug_sym_file);
            }
        }

        /* Write Rosetta extension debug symbols (breakpoints, timing, etc.) */
        if (ctx->codegen.rosetta_ext.debug.debug_sym_file[0] != '\0') {
            if (rosetta_ext_write_debug_symbols(&ctx->codegen.rosetta_ext,
                                                ctx->codegen.symbols,
                                                ctx->codegen.rosetta_ext.debug.debug_sym_file) == 0) {
                if (ctx->options.verbose) {
                    fprintf(stderr, "Rosetta debug symbols written: %s\n",
                            ctx->codegen.rosetta_ext.debug.debug_sym_file);
                }
            } else {
                fprintf(stderr, "Warning: Cannot write Rosetta debug symbols: %s\n",
                        ctx->codegen.rosetta_ext.debug.debug_sym_file);
            }
        }

        if (ctx->options.emit_debug_info && ctx->codegen.debug_info_file[0] != '\0') {
            if (debug_write_rosetta_sidecar(ctx->codegen.debug_info_file,
                                            &ctx->codegen,
                                            ctx->options.input_file) == 0) {
                if (ctx->options.verbose) {
                    fprintf(stderr, "Rosetta debug info written: %s\n",
                            ctx->codegen.debug_info_file);
                }
            } else {
                fprintf(stderr, "Warning: Cannot write Rosetta debug info: %s\n",
                        ctx->codegen.debug_info_file);
            }
        }

        /* Write ROM patch file if requested */
        if (ctx->codegen.rosetta_ext.patches.patch_count > 0) {
            char ips_file[512];
            const char *ips_out = ctx->codegen.rosetta_ext.patches.output_file;
            if (!ips_out || !*ips_out) {
                build_output_path(ips_file, sizeof(ips_file), ctx->options.output_file, ".ips");
                ips_out = ips_file;
            }
            if (rosetta_ext_write_ips(&ctx->codegen.rosetta_ext, ips_out) == 0) {
                if (ctx->options.verbose) {
                    fprintf(stderr, "ROM patch written: %s\n", ips_out);
                }
            } else {
                fprintf(stderr, "Warning: Cannot write ROM patch: %s\n", ips_out);
            }
        }

        /* Write resource fork if requested */
        if (ctx->codegen.rosetta_ext.resources.entry_count > 0) {
            if (ctx->codegen.rosetta_ext.resources.active) {
                rosetta_ext_resource_end(&ctx->codegen.rosetta_ext);
            }
            char rsrc_file[512];
            const char *rs_out = ctx->codegen.rosetta_ext.resources.output_file;
            if (!rs_out || !*rs_out) {
                build_output_path(rsrc_file, sizeof(rsrc_file), ctx->options.output_file, ".rsrc");
                rs_out = rsrc_file;
            }
            if (rosetta_ext_write_resources(&ctx->codegen.rosetta_ext, rs_out) == 0) {
                if (ctx->options.verbose) {
                    fprintf(stderr, "Resource fork written: %s\n", rs_out);
                }
            } else {
                fprintf(stderr, "Warning: Cannot write resource fork: %s\n", rs_out);
            }
        }

        /* Write disk image if requested */
        if (ctx->codegen.rosetta_ext.disk_image_enabled) {
            omf_segment_t *seg = ctx->codegen.out_seg;
            if (seg && seg->data_len > 0) {
                if (rosetta_ext_write_disk_image(&ctx->codegen.rosetta_ext,
                                                 seg->data, seg->data_len,
                                                 seg->org) == 0) {
                    if (ctx->options.verbose) {
                        fprintf(stderr, "Disk image written: %s\n",
                                ctx->codegen.rosetta_ext.disk_image.filename);
                    }
                } else {
                    fprintf(stderr, "Warning: Cannot write disk image: %s\n",
                            ctx->codegen.rosetta_ext.disk_image.filename);
                }
            }
        }
    }

    /* Write Make dependency file if -MD was specified */
    if (ctx->error_count == 0 && ctx->options.emit_deps) {
        /* Determine dep file path */
        char default_dep[1024];
        const char *dep_path = ctx->options.dep_file;
        if (!dep_path) {
            build_output_path(default_dep, sizeof(default_dep),
                              ctx->options.output_file, ".d");
            dep_path = default_dep;
        }

        /* Determine target name */
        const char *target = ctx->options.dep_target;
        if (!target) {
            target = ctx->options.output_file;
        }

        FILE *dep_fp = fopen(dep_path, "w");
        if (dep_fp) {
            int dep_count = filestack_dep_count(ctx->files);
            size_t col = 0;

            /* Write target */
            col += fprintf(dep_fp, "%s:", target);

            /* Write each dependency */
            for (int i = 0; i < dep_count; i++) {
                const char *dep = filestack_dep_file(ctx->files, i);
                if (!dep) continue;
                size_t dlen = strlen(dep);
                /* Backslash continuation if line would exceed 76 chars */
                if (col + 1 + dlen > 76 && col > 0) {
                    fprintf(dep_fp, " \\\n ");
                    col = 1;
                }
                col += fprintf(dep_fp, " %s", dep);
            }
            fprintf(dep_fp, "\n");
            fclose(dep_fp);

            if (ctx->options.verbose) {
                fprintf(stderr, "Dependency file written: %s\n", dep_path);
            }
        } else {
            fprintf(stderr, "Warning: Cannot write dependency file: %s\n", dep_path);
        }
    }

    /* E-INGEST: write the per-file dialect-ingest manifest (--ingest-report).
     * Pure diagnostics — never gates the assembly result. */
    if (ctx->manifest.active && ctx->options.ingest_report) {
        if (ingest_manifest_write_json(&ctx->manifest, ctx->options.ingest_report) != 0) {
            fprintf(stderr, "Warning: Cannot write ingest report: %s\n",
                    ctx->options.ingest_report);
        } else if (ctx->options.verbose) {
            fprintf(stderr, "Ingest report written: %s (%d files)\n",
                    ctx->options.ingest_report, ctx->manifest.count);
        }
    }

    /* Write CREF cross-reference */
    if (ctx->listing && ctx->options.show_cref && ctx->cref_count > 0) {
        listing_cref(ctx->listing, ctx->symbols,
                     ctx->cref_refs, ctx->cref_count);
    }

    /* Write listing statistics */
    if (ctx->listing) {
        listing_statistics(ctx->listing, ctx->line_count,
                          ctx->error_count, ctx->warning_count);
    }

    /* ASM-196: MERR exceeded -- the object above is written, the exit is not 0. */
    return (ctx->error_count > 0 || ctx->mnote_exceeded) ? 1 : 0;
}

void asm_set_dialect_json(asm_context_t *ctx, const char *json) {
    if (!ctx || !json) return;
    snprintf(ctx->manifest.dialect_json, sizeof(ctx->manifest.dialect_json),
             "%s", json);
}

int asm_get_error_count(const asm_context_t *ctx) {
    return ctx ? ctx->error_count + (ctx->mnote_exceeded ? 1 : 0) : 0;
}

int asm_get_warning_count(const asm_context_t *ctx) {
    return ctx ? ctx->warning_count : 0;
}

const char* asm_get_error(const asm_context_t *ctx) {
    return ctx ? get_error() : NULL;
}
