/**
 * @file codegen.h
 * @brief Code Generator for Assembler
 */

#ifndef ASMIIGS_CODEGEN_H
#define ASMIIGS_CODEGEN_H

#include "lib65816.h"
#include "lib65816_opcodes.h"
#include "lib65816_omf.h"
#include "lib65816_symbols.h"
#include "lib65816_cpu.h"
#include "lib65816_sim.h"  /* Simulator for unit testing */
#include "debug_extensions.h"
#include "parser.h"
#include "expression.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Code Generator State
 *===========================================================================*/

/* Test block structure (Phase 2: Runtime Features) */
typedef struct test_block_s {
    char name[64];
    uint32_t start_addr;
    uint8_t *code;
    size_t code_size;
    /* CPU mode the assembler assumed at TEST; TESTRUN starts the simulator
     * in it (8-bit accumulator/index, emulation). */
    bool m8;
    bool x8;
    bool emulation;
    struct test_block_s *next;
} test_block_t;

typedef enum {
    FUNC_RETURN_UNKNOWN = 0,
    FUNC_RETURN_SHORT,
    FUNC_RETURN_LONG
} func_return_kind_t;

typedef struct {
    char *path;
} debug_source_file_t;

typedef struct {
    uint16_t segment;
    uint32_t address;
    uint32_t file_index;
    uint32_t line;
    uint16_t column;
    uint16_t flags;
} debug_source_line_t;

/* One instance per active macro expansion. A split immediate may use
 * only the high word emitted on the immediately preceding expansion line. */
typedef struct {
    unsigned line, next_line;
    uint32_t next_pc;
    uint16_t segment, high;
    char operand[256];
} macro_word_pair_t;

typedef struct {
    /* Current state */
    uint32_t        pc;             /* Program counter */
    uint16_t        segment;        /* Current segment number */
    cpu_state_t     cpu_state;      /* CPU mode state (M/X flags) */
    cpu_target_t    cpu_target;     /* Target CPU (6502, 65C02, 65816) */

    /* Mode switch warning state */
    bool            warn_mode;      /* Emit warnings for redundant SEP/REP */
    bool            strict_symbols; /* --strict-symbols: unresolved expression
                                     * is an ERROR, not a warning that ships a
                                     * fabricated operand of zero */

    /* F-FAILLOUD (master-plan item F-FAILLOUD): when set, silent-lossy /
     * silent-no-op emit paths (DP-direct truncation, abs-long downgrade,
     * 8-bit immediate truncation, ACTR no-op; MNOTE left by ASM-196) escalate from a soft
     * codegen_warning to a LOCATED diagnostic (file:line:col + token + rule)
     * that increments errors -> non-zero assembler exit. DEFAULT OFF: the
     * flag does not change emitted bytes (the flagged sites are dead on the
     * 20 owned boot files), only stderr + exit code. Gated via --strict-emit
     * / ROSETTA_STRICT_EMIT through the I-FLAGSCAFFOLD value-gate idiom. */
    bool            orca_datachk_off;  /* ASM-220: DATACHK OFF (Asm65816 FDATACHK = 0) */
    bool            orca_codechk_off;  /* ASM-220: CODECHK OFF (FCODECHK = 0) */
    bool            orca_dynchk_off;   /* ASM-220: DYNCHK OFF (FDYNCHK = 0) */
    uint16_t        omit_seg_num;      /* ASM-221: the empty ~MAIN left out of an ORCA object
                                        * (0 = none); later segment numbers drop by one */
    bool            orca_object;    /* ASM-216: --dialect-orca writes an ORCA/APW
                                     * object: references are EXPR, never
                                     * cRELOC/cINTERSEG (ORCA Linker 2.0.3
                                     * pass 1 refuses those, TermError 8). */
    /* Ledger ASM-227: the value the current EQU/GEQU line evaluated to, for the
     * ORCA object's $F0/$E7 record (Asm65816 FKeep KL6). */
    bool            orca_in_seg;    /* between START/PRIVATE/DATA/PRIVDATA and END
                                     * (Asm65816 ENDF clear); each walk starts outside */
    bool            orca_equ_set;
    bool            orca_equ_reloc;
    bool            orca_equ_ext;
    uint16_t        orca_equ_seg;
    uint32_t        orca_equ_value;
    bool            strict_emit;    /* --strict-emit: fail loud on lossy emit */
    int             strict_errors;  /* count of strict-emit DIAGs fired (0 when
                                     * strict_emit OFF -> reconciled into the
                                     * assembler error_count so a fired DIAG
                                     * forces non-zero exit + no object write) */
    /* Ledger ASM-196: ORCA/M error levels from MNOTE, and MERR. */
    int             merr;           /* MERR: maximum level tolerated (default 0) */
    int             mnote_level;    /* highest MNOTE severity met on the final pass */
    char            mnote_file[260];/* ...and where */
    int             mnote_line;
    bool            lint;           /* --lint: opt-in MLI->GS/OS migration lint
                                     * (flag FST-bypassing block I/O; default OFF) */
    bool            dbr_known;      /* SETDBR set the assumed data-bank register */
    uint8_t         dbr_value;      /* assumed DBR bank (feeds ASSUME/size track) */

    /* R9/R10 phase-skew detector.  A DS-size / IF-condition that references a
     * forward symbol is silently 0/false in pass 1.  That is a real bug ONLY if
     * the symbol becomes defined (resolves) in pass 2 -> the two passes diverge.
     * The common MPW conditional-assembly idiom (a symbol that lives inside a
     * skipped block, so it never resolves in EITHER pass) is consistently false
     * and must stay silent.  To tell them apart WITHOUT a false positive on the
     * corpus, pass 1 records the per-pass statement index (codegen.pass1_stmt /
     * the assembler's line_count, identical across passes for the same line) of
     * each unresolved forward-symbol DS/IF site; pass 2 re-evaluates and, if the
     * site is NOW resolved, fails loud.  Stored on codegen so both the assembler
     * (IF/ELSEIF) and dir_data (DS) reach it through `gen`. */
    uint32_t       *skew_stmt_idx;  /* sorted set of pass-1 unresolved stmt idxs */
    int             skew_count;     /* live entries */
    int             skew_capacity;  /* allocated entries */
    uint32_t        cur_stmt_idx;   /* the assembler mirrors line_count here */
    uint8_t         prev_opcode;    /* Previous instruction opcode */
    uint8_t         prev_operand;   /* Previous instruction operand */
    int             prev_line;      /* Previous instruction line number */

    /* CREF callback (set during Pass 2 if --cref enabled) */
    void          (*cref_callback)(void *user, const char *sym_name,
                                   const char *file, int line);
    void           *cref_user;
    const char     *cref_cur_file;  /* Current source file for CREF */
    int             cref_cur_line;  /* Current source line for CREF */

    /* Output */
    omf_file_t     *out_omf;        /* Output OMF file (multi-segment) */
    omf_segment_t  *out_seg;        /* Current output segment */

    /* ORG moved the PC away from where the emitted bytes actually are.
     *
     * ORG only sets the PC; bytes keep appending to the same segment buffer. So
     * a second ORG at a discontiguous address leaves symbol resolution honouring
     * the new address while the flat image ignores it -- the bytes land wherever
     * the buffer happened to reach. Reduced case: `blk2` after `ORG $A000`
     * resolves to $A000 and its bytes load to $080C. No error, no warning.
     *
     * Recorded here rather than diagnosed at the ORG, because whether it MATTERS
     * depends on the output format, which the codegen cannot see: OMF carries a
     * per-segment origin and is unaffected, while a flat binary has nowhere to
     * put the address and is silently wrong. The flat writer checks this. */
    bool            org_discontiguous;
    uint32_t        org_break_from; /* where the emitted bytes had reached */
    uint32_t        org_break_to;   /* where ORG moved the PC */
    int             org_break_line;
    /* Ledger ASM-44.  A BACKWARD `org *-N` is not a gap -- it is the
     * standard self-modifying-code overlay: rewind over bytes already
     * emitted so a label can name the operand field, then re-cover them
     * with `ds.b N`.  Apple's own P8 loader uses it (`DoSmartCal jmp 0 /
     * org *-2 / sp_vector ds.b 2`).  This counts how many bytes the PC is
     * BEHIND the output cursor; DS consumes it without emitting, and it
     * must reach zero before anything else is emitted or the segment
     * ends. */
    uint32_t        org_rewind_bytes;
    int             org_rewind_line;

    /* ORG overlay: `ORG <address of bytes already emitted>` puts the PC back
     * onto them.  The location counter has a high-water mark (org_hw, the PC
     * where the overlay began); what is emitted while the PC is behind it is
     * written IN PLACE and the segment does not grow; a bare `ORG` puts the PC
     * on the mark ("reset assembler PC to max", GS.OS Init.Equ.Src:112).
     *   org_ovl      the PC is (or was set) behind the mark
     *   org_ovl_line the ORG that began it
     *   ovl_back     emit pass only: how many bytes the WRITE cursor is behind
     *                data_len (the PC's distance from the mark, as bytes consumed) */
    bool            org_ovl;
    uint32_t        org_hw;
    int             org_ovl_line;
    uint32_t        ovl_back;

    /* Symbol table */
    symbol_table_t *symbols;        /* Symbol table */

    /* Pass tracking */
    int             pass;           /* Current pass (1 or 2) */
    uint32_t        seg_walk_epoch; /* SEG-RESUME: incremented at the start of every
                                     * source walk (each do_pass), so SEG re-entry can
                                     * tell a same-walk re-open (resume) from a fresh
                                     * walk (restart); ASM_LAYOUT_SETTLE re-runs pass 2
                                     * up to 9x and each gets its own epoch. */
    int             errors;         /* Error count */
    /* Ledger ASM-05.  `codegen_error()` increments `errors`, which fails the
     * assembly (no object, exit 1): ASM-46 made that the default and ASM-199
     * removed the last way to turn it off.
     *
     * A few errors are not recoverable -- they mean the object WILL be wrong,
     * not that it might be.  A duplicate segment name is one: two segments
     * with one name silently discard one body.  Those increment this counter
     * instead, and it always escalates to error_count, gating both the object
     * write and the exit code.  Do not use it for advisory diagnostics. */
    int             fatal_errors;   /* see above; always gates */
    int             warnings;       /* Warning count */
    func_return_kind_t func_return_kind; /* FUNC/PROC return type for ENDF */

    /* Listing control */
    char            listing_title[64]; /* Listing title from TITLE directive */
    int             page_number;    /* Current page number */
    int             lines_per_page; /* Lines per page (default 60) */
    bool            listing_on;     /* LIST ON/OFF state */
    bool            expand_macros;  /* GEN/NOGEN state */
    int             string_format;  /* STRING format: 0=ASIS, 1=PASCAL, 2=C, 3=GS */

    /* Data format control */
    bool            msb_on;         /* ORCA/M `MSB ON`: set high bit (|0x80) on DC.B character-string constants; OFF = plain ASCII. Does NOT affect numeric/word byte order. */
    bool            blanks_on;      /* BLANKS ON = preserve blanks in strings */
    bool            blanks_off;     /* ASM-120: an explicit BLANKS OFF is in force */
    bool            segattr_bank_set; /* ASM-123: a pending MPW `SegAttr Bank n` (for STACKDP) */
    uint32_t        segattr_bank;

    /* Record/Structure definition state */
    bool            in_record;      /* Currently inside RECORD..ENDR (offset template) */
    bool            in_data_record; /* Inside `name Record Export` DATA record (emits storage + real labels) */
    char            record_name[64]; /* Current record name */
    uint32_t        record_base;    /* Starting offset for record fields */
    uint32_t        record_offset;  /* Current field offset */
    bool            record_decrement; /* ORCA `RECORD base,DECREMENT`: allocate downward */
    bool            record_import;    /* ASM-148: `name RECORD IMPORT` */
    int             data_record_with; /* ASM-152: WITH slot+1 holding the open data record's name (0: none) */
    int32_t         record_high;      /* ASM-150: highest offset a template reached */
    int             record_field_count; /* Number of fields defined */
    int             with_depth;         /* Active WITH record scopes */
    char            with_records[8][64]; /* RECORD names, innermost last */
    int             with_group[8];      /* ASM-146: names each WITH opened */
    int             with_groups;
    char            pending_exports[1024][64]; /* Explicit EXPORTs awaiting definitions */
    uint16_t        pending_export_segments[1024];
    uint32_t        pending_export_proc_ids[1024];
    size_t          pending_export_count;

    /* STRUCT/FIELD/ENDSTRUCT state */
    bool            in_struct;      /* Currently inside STRUCT..ENDSTRUCT */
    bool            struct_flat;    /* FLAT mode: unqualified field names */
    char            struct_name[64]; /* Current struct name */
    uint32_t        struct_offset;  /* Current field offset */

    /* Dummy section state */
    bool            in_dsect;       /* Currently inside DSECT */
    uint32_t        dsect_saved_pc; /* Saved PC before entering DSECT */
    char            dsect_name[64]; /* DSECT name */

    /* REPEAT block state */
    bool            in_repeat;          /* Currently inside REPEAT..ENDREP */
    int             repeat_count;       /* Number of repetitions remaining */
    int             repeat_total;       /* Total repetitions requested */
    char           *repeat_buffer;      /* Buffer for repeated content */
    size_t          repeat_buffer_len;  /* Length of buffered content */
    size_t          repeat_buffer_cap;  /* Buffer capacity */
    int             repeat_start_line;  /* Line where REPEAT started */
    int             repeat_depth;       /* Nested REPEAT depth (max 8) */

    /* PHASE/DEPHASE support (Rosetta v2.1.0) */
    bool            in_phase;           /* True when inside PHASE block */
    int32_t         phase_offset;       /* Logical PC = physical PC + phase_offset */

    /* Local reference tracking */
    bool            lref_pending;       /* LREF directive was processed */
    char            lref_symbols[16][64]; /* Pending LREF symbols (max 16) */
    int             lref_count;         /* Number of pending LREF symbols */

    /* @-local label scoping: MPW scopes @-labels to the nearest enclosing
     * non-local label (not the PROC), so e.g. MatchTypeListEntry's
     * @NoMatch is distinct from MatchTypeList's @NoMatch even when both
     * live in the same FindRefList PROC.  Track the current outer label
     * name (incremented each time a non-@-prefixed label is defined). */
    uint32_t        outer_label_id;     /* Monotonic counter, 0 = segment-scope */
    bool            pending_scope_advance; /* a value-directive label (EQU...) ends the @ scope
                                    * once its line has been evaluated: applied at the
                                    * start of the next line */
    uint32_t        proc_scope_id;      /* Monotonic per-PROC/START/DATA boundary id
                                         * (NOT per-label like outer_label_id) — the
                                         * stable scope key for per-PROC plain alias
                                         * so a plain PROC-local label groups with all
                                         * its intra-PROC branches. */

    /* GSOS61-39: names declared with the ENTRY spelling are visible to every
     * segment of this assembly and stay unscoped.  They are not OMF GLOBALs.
     * EXPORT and GLOBAL are the pending-export list and stay public.  The
     * set is filled as ENTRY lines are seen and persists across passes. */
    char          **entry_names;
    size_t          entry_name_count;
    size_t          entry_name_cap;
    /* Audit 2026-10-25: which PROC defined each ENTRY name in the current pass, so a
     * same-named plain label in another PROC is a local, not the ENTRY again. */
    uint32_t       *entry_def_epoch;
    uint32_t       *entry_def_proc;
    uint8_t        *entry_provisional; /* file-scope ENTRY name whose first label is only a provisional definition */
    uint8_t        *entry_orca;        /* ASM-214: the ENTRY name was registered from an ORCA/APW file */
    uint32_t        entry_epoch;
    /* X1: `ENTRY name` inside a PROC.  Persists across passes (the name list does):
     * pass 2 knows every in-PROC ENTRY before it reaches the first same-named label.*/
    struct entry_inproc { uint32_t name_idx; uint32_t proc; uint32_t armed_epoch; }
                   *entry_inproc;
    size_t          entry_inproc_count;
    size_t          entry_inproc_cap;
    /* X1: length each segment had when the previous walk of the source finished.
     * A segment re-walked in pass 2 is emptied and refilled, so while it is being
     * refilled its data_len is partial; a short branch into a LATER PROC needs the
     * current PROC's whole size to place that PROC in the packed OMF-order space. */
    uint32_t       *seg_prev_len;
    size_t          seg_prev_cap;

    /* External segment references (USING directive) */
    char            using_segments[32][64]; /* Segments referenced via USING */
    int             using_count;            /* Number of USING segments */

    /* Project metadata (from VERSION/PROJECT/BUILD directives) */
    char            project_name[64];   /* PROJECT directive value */
    char            version_str[32];    /* VERSION directive value (e.g., "1.2.3") */
    int             version_major;      /* Parsed major version */
    int             version_minor;      /* Parsed minor version */
    int             version_patch;      /* Parsed patch version */
    char            build_id[64];       /* BUILD directive value */

    /* Error callback */
    void (*error_cb)(const char *msg, int line, void *user);
    void           *error_user;

    /* Addressing mode control (added for directive compatibility) */
    char           *output_file;        /* Output file name (for OBJFILE directive) */
    uint32_t        base_address;       /* Base address for output */
    bool            force_absolute;     /* Force absolute addressing (ABSADDR) */
    bool            prefer_relative;    /* Prefer relative addressing (RELADDR) */
    uint16_t        dp_base;            /* Direct page base address */
    bool            dp_known;           /* Direct page base is known */

    /* Source file tracking (for error messages) */
    const char     *current_file;       /* Current source file name */
    int             current_line;       /* Current source line number */

    /* Listing output */
    FILE           *listing;            /* Listing file handle */

    /* Additional fields for directive compatibility */
    int             warning_count;      /* Alias for warnings */
    uint16_t        dp_size;            /* Direct page size */
    int             scope_depth;        /* Current local scope depth */
    char            scope_prefix[8][64];/* Scope prefixes (up to 8 nested) */

    /* Debug symbol output (Sprint 5.5) */
    char            debug_sym_file[256];/* Output filename for debug symbols */
    int             debug_sym_format;   /* Format: 0=ROSETTA, 1=JSON, 2=MAME */
    bool            debug_sym_external; /* True when handled by debug_extensions */

    /* Rosetta source debug sidecar */
    bool            emit_debug_info;    /* Emit .dbg sidecar */
    char            debug_info_file[256]; /* Output filename for debug sidecar */
    debug_source_file_t *debug_files;
    size_t          debug_file_count;
    size_t          debug_file_cap;
    debug_source_line_t *debug_lines;
    size_t          debug_line_count;
    size_t          debug_line_cap;

    /* Rosetta extension outputs */
    rosetta_extensions_t rosetta_ext;

    /* MPW EQUSECT/EQUDS support */
    bool            in_equsect;         /* Currently inside EQUSECT block */
    uint32_t        equsect_addr;       /* Current EQUSECT address */
    
    /* Runtime Test Framework (Phase 2) */
    bool            in_test_block;      /* Currently assembling a TEST block */
    char            current_test_name[64];
    uint32_t        test_start_addr;    /* Address where test started */
    bool            test_m8, test_x8, test_emulation; /* CPU mode at TEST */
    uint8_t        *test_buffer;        /* Capture buffer for current test */
    size_t          test_buffer_len;    /* Current length */
    size_t          test_buffer_cap;    /* Capacity */
    test_block_t   *test_list;          /* List of captured tests */
    
    /* MLI Checking (Phase 3) */
    bool            expecting_mli_cmd;  /* Next byte is MLI command code */

    /* Peephole Optimizer */
    bool            peephole_enabled;   /* -O flag enables peephole */
    size_t          prev_seg_pos;       /* Segment data_len before prev instr */
    int             prev_instr_size;    /* Size of prev instr for PC rewind */

    /* Strict mode flags (for ROM validation) */
    bool            no_branch_expand;   /* Don't auto-expand branches */
    bool            ds_words;           /* ASM-112: size-less DS counts words (MPW AsmIIGS) */
    bool            print_nowarn;       /* ASM-245: PRINT NOWARN in force (warnings not printed) */
    bool            print_nowarn_default; /* ASM-245: -w, the state each walk starts in */
    bool            mv_long_banks;      /* ASM-113: MVN/MVP bank = bits 16-23 (MPW AsmIIGS) */

    /* SECTION mode: PROC/ENDP define labels only, don't create new segments */
    bool            in_section;         /* True when inside a SECTION block */
    bool            in_proc;            /* Lexically between PROC/START/etc. and ENDP */

    /* Forward-ORG zero-fill control. Set TRUE by a `proc org X,skip` (the APW
     * assertion-only form, e.g. seg_e0 `org e0_obj_max,skip`); consumed and
     * reset by codegen_set_pc so a forward ORG with this flag only advances the
     * PC (overflow assertion) instead of padding. Default FALSE == `org X` /
     * `org X,noskip` == pad-to-target (zero-fill the gap, e.g. seg_gldr's
     * `org_dummy_2 org gldr_obj_pad` padding the loader to $8200). */
    bool            org_pad_suppress;
    /* Ledger ASM-87.  The output segment in
     * which a SEG-scoped PROC last placed its label.  An `org X,skip` guard
     * that arrives while that segment is still EMPTY no longer becomes its
     * load address: SCM's `seg_0_overflow proc org seg_0_max,skip` after
     * `seg_0_end proc` moved seg_0_end to $A280 (Apple: $A27B).  Reset each
     * pass; compared by pointer, so re-entering a segment keeps it. */
    const void     *proc_label_seg;

    /* ORCA/M
     * `tempOrg X` on a PROC sets a TEMPORARY origin. Labels inside the PROC
     * get X-based addresses (they run there after being block-copied), but
     * the physical emission is contiguous, so at ENDP the PC reverts to
     * save_pc + (pc - base). Without that, `PROC tempOrg $1010` (gquit
     * seg_e0 load_app) leaks $1010-based PCs into every later PROC
     * (alloc_gsos_mem symbol $16B7 vs physical content $E97) and relocation
     * sites are logical_pc - segment ORG, past the segment (GSOS61-40).
     * One save level. */
    bool            temporg_active;
    uint32_t        temporg_save_pc;   /* physical PC captured at `tempOrg` */
    uint32_t        temporg_base;      /* the tempOrg target value */


    /* Bug 311: Branch expansion tracking for pass 1/2 consistency */
    uint32_t       *expanded_branch_pcs;  /* PCs of branches reserved as 5 bytes on pass 1 */
    uint16_t       *expanded_branch_segs; /* Segment numbers for each expanded branch */
    uint8_t        *expanded_branch_is_bra;  /* ASM-FIX-001: 1 = BRA site, 0 = conditional */
    char          **expanded_branch_target_names; /* ASM-FIX-001: target expr text per site */
    uint8_t        *expanded_branch_tight;   /* ASM-FIX-001: relaxation set 1 = emit short form */
    uint32_t       *expanded_branch_outer_id; /* outer_label_id at the site (scopes @-local targets) */
    uint8_t        *expanded_branch_case;     /* ASM-case-pass: symbols case-sensitive at the site */
    uint32_t       *expanded_branch_proc_id;  /* proc_scope_id at the site (scopes plain PROC-local targets via the per-PROC alias) */
    size_t          expanded_branch_count;
    size_t          expanded_branch_cap;
    int             pass2_new_expansions; /* Count of unexpected expansions on pass 2 */
    bool            relax_branches;  /* ASM-FIX-001: run BRA forward-ref pass-2 tightening */

    /* #10b layout-settle (ASM_LAYOUT_SETTLE, default OFF): after relaxation the
     * symbol layout is a branch-only PREDICTION that diverges when non-reserved
     * branches flip short<->long across passes (gquit MULTIDEF-reused done/loop).
     * When layout_only is TRUE we re-walk the source as pass 2 but emit NO bytes/
     * relocs — only RE-DEFINE labels at their settled PC — looped to a fixpoint
     * before the real emit pass, so e.g. gquit good_time converges (D0 05 -> D0 01). */
    bool            layout_only;

    /* Optional pointer to the macro preprocessor — used by directive
     * handlers (SEG, PROC, KIND) to keep MPW's &SysSeg/&SysMod in sync
     * with the current segment/module name so macros that introspect
     * those predefined vars (e.g. LoadSegCheck) work correctly. */
    macro_word_pair_t *word_pair;
    void           *preproc_ctx;  /* macro_preproc_ctx_t* */

    /* C-TOOL (master-plan item C-TOOL, m0/ROSETTA_MASTER_PLAN.md): re-emit a
     * synthetic source line through the assembler's process_line path. Set by
     * the assembler setup to a thunk over process_line(ctx,...). A directive
     * handler that DESUGARS to primitive instructions (e.g. _TOOL -> the exact
     * pea/ldx/jsl/pla toolglue frame) routes each generated line through this
     * so the emitted bytes are, BY CONSTRUCTION, identical to the same line
     * written by hand (it is the SAME code path the macro expander uses at
     * assembler.c:1446). NULL when no re-emit context is wired (the directive
     * then becomes a no-op fail-loud guard). DEFAULT C-TOOL emit is OFF —
     * gated by tool_emit below — so this callback is dormant unless _TOOL is
     * actually used under the gate. */
    int           (*reemit_line)(void *reemit_ctx, const char *line);
    void           *reemit_ctx;   /* asm_context_t* */

    /* C-TOOL emit gate (FLAG_TOOL_EMIT / ROSETTA_TOOL_EMIT / --tool-emit, OR
     * --dialect-orca). DEFAULT OFF: when off, the _TOOL directive fails loud
     * (it is a NEW keyword absent from both dialects, so no owned boot file can
     * reach it — the 20-file byte-identity + golden hold by construction). */
    bool            tool_emit;

    /* The scope-key serializer (symscope.h), an opaque pointer so codegen.h
     * consumers need not include symscope.h. */
    void           *symscope;           /* symscope_t* (NULL when not wired) */
    /* Ledger ASM-65: the instruction being assembled branches (or PERs) to an
     * external symbol.  codegen_emit_instr zeroes the displacement field of the
     * instruction that reaches it and records a RELEXPR for it. */
    bool            rel_ext_pending;
    char            rel_ext_name[256];
    int32_t         rel_ext_addend;
    /* Ledger ASM-137: the pending branch targets another PROC of this source.
     * A short form gets the RELEXPR; a relaxed one (a BRL) gets GSOS61-36's
     * INTERSEG to (rel_xproc_seg, rel_xproc_off), as a written `brl` does. */
    bool            rel_xproc;
    uint16_t        rel_xproc_seg;
    uint32_t        rel_xproc_off;
} codegen_t;

/**
 * @brief Get logical PC (accounting for PHASE mode)
 * Physical PC tracks where bytes are stored; logical PC tracks
 * the address used for label definitions and branch calculations.
 */
static inline uint32_t codegen_logical_pc(const codegen_t *gen) {
    return gen->in_phase ? (uint32_t)((int32_t)gen->pc + gen->phase_offset) : gen->pc;
}

/*===========================================================================
 * Instruction Generation Result
 *===========================================================================*/

typedef struct {
    uint8_t     bytes[6];           /* Generated bytes (6 for ext32 long,Y) */
    int         size;               /* Number of bytes */
    bool        needs_reloc;        /* Needs relocation */
    uint32_t    reloc_offset;       /* Relocation offset within instruction */
    uint8_t     reloc_size;         /* Relocation size (1, 2, or 3) */
} gen_result_t;

/*===========================================================================
 * Code Generator Functions
 *===========================================================================*/

/**
 * @brief Initialize code generator
 * @param gen Code generator to initialize
 * @param symbols Symbol table to use
 * @param out_seg Output segment
 */
void codegen_init(codegen_t *gen, symbol_table_t *symbols, omf_segment_t *out_seg);

/**
 * @brief Reset code generator for new pass
 * @param gen Code generator
 * @param pass Pass number (1 or 2)
 */
void codegen_reset(codegen_t *gen, int pass);

/**
 * @brief Generate code for an instruction
 * @param gen Code generator
 * @param line Parsed line
 * @param result Receives generation result
 * @return 0 on success, -1 on error
 */
int codegen_instruction(codegen_t *gen, const parsed_line_t *line, gen_result_t *result);

/**
 * @brief Define a label at current PC
 * @param gen Code generator
 * @param name Label name
 * @param is_local True if local label
 * @return 0 on success, -1 on error
 */
/* A PROC/START named `name` takes over a provisional file-scope ENTRY label of that name. */
void codegen_proc_takes_entry_name(codegen_t *gen, const char *name);
int codegen_define_label(codegen_t *gen, const char *name, bool is_local);
void codegen_advance_outer_label(codegen_t *gen);

/* Record / query ENTRY-declared plain names so per-PROC scoping leaves them
 * unscoped.  File-visible, not an OMF GLOBAL (GSOS61-39).  Case-insensitive,
 * matching the symbol table. */
void codegen_add_entry_name(codegen_t *gen, const char *name);
void codegen_data_record_scope_close(codegen_t *gen);   /* ASM-152 */
bool codegen_is_entry_name(const codegen_t *gen, const char *name);
/* Ledger ASM-130: an IMPORT inside a PROC takes the bare name back from
 * another PROC's unexported PROC-local label. */
void codegen_note_module_import(codegen_t *gen, const char *name);
bool codegen_entry_label_is_first(codegen_t *gen, const char *name);
void codegen_note_segment_walk_len(codegen_t *gen);

/* One byte into the current segment: at the end, or in place while an ORG
 * overlay's write cursor is behind it. */
void codegen_put_byte(codegen_t *gen, uint8_t value);
/* Bare `ORG` outside a record: the PC returns to the high-water mark. */
void codegen_overlay_end(codegen_t *gen);
/* A segment (or the assembly) ends: an overlay still in force is an error
 * (the following addresses would not be where the bytes are). */
void codegen_close_overlay(codegen_t *gen);
bool codegen_add_pending_export(codegen_t *gen, const char *name);
bool codegen_take_pending_export(codegen_t *gen, const char *name);

/**
 * @brief Emit bytes to output
 * @param gen Code generator
 * @param bytes Bytes to emit
 * @param count Number of bytes
 * @return 0 on success, -1 on error
 */
int codegen_emit(codegen_t *gen, const uint8_t *bytes, size_t count);

/**
 * @brief Emit a relocation
 * @param gen Code generator
 * @param offset Offset in segment
 * @param size Size of relocation (1-3)
 * @param value Target value
 * @param shift Signed reloc shift (0 = low word, -16 = bank byte for `^Sym`)
 * @return 0 on success, -1 on error
 */
int codegen_reloc(codegen_t *gen, uint32_t offset, uint8_t size, uint32_t value,
                  int8_t shift, const expr_result_t *x);

/* Byte offset of the next byte gen->pc will emit. During tempOrg this is
 * the physical position in the segment body, not the temporary address. */
uint32_t codegen_reloc_site(const codegen_t *gen);

/* The extern reference for an operand the evaluator routed to the linker:
 * an import plus a constant, or (ledger ASM-71) a difference the assembler
 * cannot cancel. */
void codegen_refuse_blocked_diff(codegen_t *gen, int line_number);
int codegen_add_extern_expr(codegen_t *gen, uint32_t offset, uint8_t size,
                            uint8_t shift, const expr_result_t *r);

/**
 * @brief Emit a relocation record, using INTERSEG if target is in a different segment
 * @param shift Signed reloc shift (0 = low word, -16 = bank byte for `^Sym`)
 */
int codegen_reloc_interseg(codegen_t *gen, uint32_t offset, uint8_t size,
                           uint16_t target_seg_num, uint32_t target_offset,
                           int8_t shift, const expr_result_t *x);

/* Ledger ASM-220: in an ORCA/APW object, choose the opcode of each expression record the
 * line just added (references FIRST.. of the current segment), as Asm65816 2.1.0 does.
 * RES is the instruction's bytes, or NULL for a directive (DC). */
void codegen_orca_expr_ops(codegen_t *gen, size_t first, const parsed_line_t *line,
                           const gen_result_t *res);

/**
 * @brief Set program counter
 * @param gen Code generator
 * @param pc New program counter value
 */
void codegen_set_pc(codegen_t *gen, uint32_t pc);

/**
 * @brief Set CPU mode (M/X flags)
 * @param gen Code generator
 * @param m_flag Accumulator size (true = 8-bit)
 * @param x_flag Index size (true = 8-bit)
 */
void codegen_set_mode(codegen_t *gen, bool m_flag, bool x_flag);

/**
 * @brief Set target CPU type
 * @param gen Code generator
 * @param target Target CPU (CPU_6502, CPU_65C02, or CPU_65816)
 */
void codegen_set_cpu(codegen_t *gen, cpu_target_t target);

/**
 * @brief Validate instruction for target CPU
 * @param gen Code generator
 * @param opcode Opcode byte to validate
 * @param line Line number for error reporting
 * @return true if valid for target CPU, false otherwise
 */
bool codegen_validate_cpu(codegen_t *gen, uint8_t opcode, int line);

/**
 * @brief Report an error
 * @param gen Code generator
 * @param line Line number
 * @param fmt Format string
 */
void codegen_error(codegen_t *gen, int line, const char *fmt, ...);

/**
 * @brief Report a warning
 * @param gen Code generator
 * @param line Line number
 * @param fmt Format string
 */
void codegen_warning(codegen_t *gen, int line, const char *fmt, ...);

/**
 * @brief R9/R10 phase-skew set: record a pass-1 unresolved forward-symbol DS/IF
 *        site (by per-pass statement index).  No-op outside pass 1.
 */
void codegen_skew_mark(codegen_t *gen, uint32_t stmt_idx);

/**
 * @brief R9/R10 phase-skew set: was the given statement index recorded as an
 *        unresolved forward-symbol site during pass 1?  (Used in pass 2 to fire
 *        the diagnostic only when the site has since resolved = genuine skew.)
 */
bool codegen_skew_seen(const codegen_t *gen, uint32_t stmt_idx);

/**
 * @brief F-FAILLOUD located diagnostic for a silent-lossy emit site.
 *
 * Shared helper for the fail-loud strictness ladder (master-plan F-FAILLOUD).
 * Emits a LOCATED diagnostic of the form
 *     <file>:<line>:<col>: strict-emit: <token>: <rule>
 * to stderr and increments gen->errors (the ctx->error_count convention shared
 * with E-INGEST's FAIL-LOUD disposition), so the assembler exits non-zero.
 *
 * The CALLER is responsible for gating on gen->strict_emit: when strict-emit is
 * OFF the historical soft codegen_warning is used instead, keeping output bytes
 * AND the soft-warning behavior unchanged. `col` is a 1-based source column (0
 * when unknown); `token` is the offending token/operand text ("" when none).
 *
 * @param gen   Code generator (uses gen->current_file for the path)
 * @param line  Source line number
 * @param col   1-based source column (0 = unknown)
 * @param token Offending token text ("" if not applicable)
 * @param rule  The rule that was violated (printf format string)
 */
void codegen_strict_diag(codegen_t *gen, int line, int col,
                         const char *token, const char *rule, ...);

/**
 * @brief ASM-FIX-001 Phase 1: Relax forward-reference BRA expansion sites
 *        from 3-byte BRL back to 2-byte BRA when the target lands in range.
 *
 * Called AFTER pass 1 and BEFORE pass 2.  For each expansion site marked
 * `is_bra`, re-resolves the target expression against the now-populated
 * symbol table; if the short-form distance fits [-128,127], marks the
 * site as "tight" and shifts every later symbol/site in the same segment
 * down by one byte so pass-2 PC tracking stays consistent with the
 * shorter encoding.
 *
 * Conditional-branch sites are intentionally untouched in Phase 1 —
 * their tightening (Phase 2) introduces 5→2 shifts that can cascade
 * and require a fixed-point iteration loop.
 *
 * @param gen Code generator (must have completed pass 1)
 * @return Number of sites tightened, or -1 on error.
 */
int codegen_relax_branches_phase1(codegen_t *gen);

/* #10b: order-independent checksum of all position-dependent symbol values,
 * used by the layout-settle loop to detect a layout fixpoint. */
uint32_t codegen_layout_checksum(codegen_t *gen);

/*===========================================================================
 * Addressing Mode Selection
 *===========================================================================*/

/**
 * @brief Select best addressing mode for operand
 * @param mnemonic Instruction mnemonic
 * @param operand Parsed operand
 * @param value Operand value (if resolved)
 * @param m_flag Current M flag
 * @param x_flag Current X flag
 * @return Selected addressing mode, or AM_INVALID
 */
addr_mode_t select_addr_mode(mnemonic_t mnemonic, const operand_t *operand,
                             uint32_t value, bool m_flag, bool x_flag,
                             bool is_resolved, bool is_relocatable);

/*===========================================================================
 * Peephole Optimizer API
 *===========================================================================*/

void peephole_init(void);
void peephole_enable(bool enable);
int  peephole_get_count(void);
void peephole_flush(void);
void peephole_print_stats(FILE *fp);

#ifdef __cplusplus
}
#endif

#endif /* ASMIIGS_CODEGEN_H */
