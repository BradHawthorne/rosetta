/**
 * @file lib65816_omf.h
 * @brief OMF v2.1 Format Handling - Unified Reading and Writing
 *
 * This is the SINGLE SOURCE OF TRUTH for Apple IIgs OMF format handling.
 * Used by:
 * - asmiigs (writing object files)
 * - linkiigs (reading objects, writing executables)
 * - deasmiigs (reading executables for decompilation)
 *
 * Supports:
 * - OMF v2.1 (Apple IIgs standard)
 * - All segment types (CODE, DATA, DP, etc.)
 * - All record types (CONST, LCONST, RELOC, cRELOC, INTERSEG, SUPER, etc.)
 * - Multi-segment files
 */

#ifndef LIB65816_OMF_H
#define LIB65816_OMF_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * OMF Version Constants
 *===========================================================================*/

#define OMF_VERSION       0x02  /* OMF version 2 */
#define OMF_REVISION      0x01  /* OMF revision 1 (v2.1) */
#define OMF_HEADER_SIZE   48    /* Fixed header size */

/*===========================================================================
 * Segment Types (KIND field)
 *===========================================================================*/

typedef enum {
    OMF_KIND_CODE       = 0x00,  /* Code segment */
    OMF_KIND_DATA       = 0x01,  /* Data segment */
    OMF_KIND_JUMP_TABLE = 0x02,  /* Jump table */
    OMF_KIND_PATHNAME   = 0x04,  /* Pathname */
    OMF_KIND_LIBRARY    = 0x08,  /* Library dictionary */
    OMF_KIND_DP_STACK   = 0x12,  /* Direct page/stack */
    OMF_KIND_INIT       = 0x10,  /* Initialization */
    OMF_KIND_ABSOLUTE   = 0x14,  /* Absolute bank */
} omf_kind_t;

/* KIND attribute flags (bits 8-15 of KIND word) */
#define OMF_ATTR_BANKREL    0x0100  /* Bank relative */
#define OMF_ATTR_SKIP       0x0200  /* Skip segment */
#define OMF_ATTR_RELOAD     0x0400  /* Reload segment */
#define OMF_ATTR_ABSOLUTE   0x0800  /* Absolute segment */
#define OMF_ATTR_NOSPEC     0x1000  /* No special memory */
#define OMF_ATTR_POSITION   0x2000  /* Position independent */
#define OMF_ATTR_PRIVATE    0x4000  /* Private segment */
#define OMF_ATTR_DYNAMIC    0x8000  /* Dynamic segment */

/*===========================================================================
 * OMF Record Types
 *===========================================================================*/

typedef enum {
    OMF_REC_END         = 0x00,  /* End of segment */
    /* 0x01-0xDF: CONST (length = opcode) */
    OMF_REC_ALIGN       = 0xE0,  /* Align */
    OMF_REC_ORG         = 0xE1,  /* Origin */
    OMF_REC_RELOC       = 0xE2,  /* Relocation (4-byte) */
    OMF_REC_INTERSEG    = 0xE3,  /* Intersegment reference */
    OMF_REC_USING       = 0xE4,  /* Using external */
    OMF_REC_STRONG      = 0xE5,  /* Strong reference */
    OMF_REC_GLOBAL      = 0xE6,  /* Global symbol */
    OMF_REC_GEQU        = 0xE7,  /* Global equate */
    OMF_REC_MEM         = 0xE8,  /* Memory manager */
    /* 0xE9-0xEB: Reserved */
    OMF_REC_EXPR        = 0xEB,  /* Expression */
    OMF_REC_ZEXPR       = 0xEC,  /* Zero page expression */
    OMF_REC_BEXPR       = 0xED,  /* Block expression */
    OMF_REC_RELEXPR     = 0xEE,  /* Relative expression */
    OMF_REC_LOCAL       = 0xEF,  /* Local symbol */
    OMF_REC_EQU         = 0xF0,  /* Equate */
    OMF_REC_DS          = 0xF1,  /* Define storage */
    OMF_REC_LCONST      = 0xF2,  /* Long constant */
    OMF_REC_LEXPR       = 0xF3,  /* Long expression */
    OMF_REC_ENTRY       = 0xF4,  /* Entry point */
    OMF_REC_cRELOC      = 0xF5,  /* Compact relocation */
    OMF_REC_cINTERSEG   = 0xF6,  /* Compact intersegment */
    OMF_REC_SUPER       = 0xF7,  /* Super record (compressed) */
    /* 0xF8-0xFF: Reserved */
} omf_record_t;

/* SUPER record subtypes */
#define OMF_SUPER_RELOC2    0x00  /* 2-byte relocations */
#define OMF_SUPER_RELOC3    0x01  /* 3-byte relocations */
#define OMF_SUPER_INTERSEG1 0x02  /* SUPER types 2..13: file=(type-1); seg in patch */
#define OMF_SUPER_INTERSEG13 0x0E /* types 14..25: file=1 seg=type-13; 26..37: shift=-16 */

/*===========================================================================
 * Relocation Structures
 *===========================================================================*/

typedef struct {
    uint8_t  size;        /* 1, 2, or 3 bytes */
    uint8_t  shift;       /* Bit shift count */
    uint32_t offset;      /* Offset within segment */
    uint32_t value;       /* Value to relocate */
} omf_reloc_t;

typedef struct {
    uint8_t  size;        /* 1, 2, or 3 bytes */
    uint8_t  shift;       /* Bit shift count */
    uint32_t offset;      /* Offset within segment */
    uint16_t seg_num;     /* Target segment number */
    uint32_t seg_offset;  /* Offset within target segment */
    uint16_t file_num;    /* 1 = current load file; retained from full INTERSEG */
} omf_interseg_t;

/*===========================================================================
 * Symbol Structures
 *===========================================================================*/

typedef struct {
    char     name[256];   /* Symbol name */
    uint8_t  type;        /* OMF source-operation attribute (N=directive, G=equate) */
    bool     exported;    /* True if GLOBAL, false if LOCAL */
    uint32_t value;       /* Symbol value/offset */
    uint16_t seg_num;     /* Segment number (0 = current) */
    uint8_t  name_len;    /* Cached strlen(name) */
    bool     is_absolute; /* Literal equate, never rebased with its segment */
    bool     is_entry;    /* Runtime-library dictionary ENTRY, not an export */
    bool     is_private;  /* ASM-77/LNK-26: GLOBAL private flag (file scope) */
} omf_symbol_t;

/* External reference (imported symbol at a specific code offset) */
typedef struct {
    uint8_t  size;        /* Operand size in bytes (1, 2, or 3) */
    uint8_t  shift;       /* Bit shift count */
    uint32_t offset;      /* Offset within segment data */
    int32_t  addend;      /* Added to the resolved symbol before shifting */
    char     name[256];   /* Symbol name to resolve */
    char     name2[256];  /* SUBTRACTED base of a two-symbol
                           * difference (`name - name2`). Empty ('\0') for an
                           * ordinary single-symbol extern ref (the default). */
    uint8_t  rel_origin;  /* Ledger ASM-65: nonzero makes this a RELEXPR ($EE),
                           * the displacement of a branch to the symbol: the
                           * linker stores name+addend - (patch PC + rel_origin).
                           * rel_origin is the operand's own length, so the PC
                           * it is relative to is that of the next instruction
                           * (ORCA/M FSntx RL7 / FKeep SKREL).  0 = ordinary EXPR. */
    uint8_t  segdisp;     /* Ledger ASM-71: bit 0 replaces `name` with a
                           * displacement in this segment ($87 disp[0]); bit 1
                           * replaces `name2` with $87 disp[1].  A label of the
                           * segment that holds the record has no name the
                           * linker knows, so `Z - here` is written
                           * `$83 Z $87 here $02`.  0 = both terms are names. */
    uint32_t disp[2];
    uint8_t  zexpr;       /* Ledger ASM-75: nonzero writes ZEXPR ($EC), not EXPR:
                           * a direct-page operand.  The linker requires an
                           * absolute value whose truncated bytes are zero
                           * (ORCA-Link pass2 ZExpr), so an imported name
                           * that resolves past $FF is an error, not a
                           * silently truncated operand. */
    uint8_t  expr_op;     /* Ledger ASM-220: nonzero is the expression record's opcode
                           * ($EB EXPR, $EC ZEXPR, $ED BKEXPR, $F3 LEXPR), chosen by the
                           * assembler as ORCA/M's Asm65816 does; 0 = EXPR/zexpr. */
    uint8_t  weak;        /* Ledger ASM-225: nonzero writes each label name as a weak
                           * reference ($82) instead of $83 (Asm65816 FKeep SKEXP for a
                           * DC line whose first item is a soft reference, `S1`..`S4`).
                           * Displacements ($87) are unaffected. */
    uint8_t  postfix_len; /* Ledger ASM-229: nonzero writes `postfix` as the whole
                           * expression (then the shift, then $00): Asm65816's
                           * postfix for an operand that multiplies, divides or
                           * masks an import (FEval SPOST, FKeep SKEXP2).  `name`
                           * is its first import; addend/name2/segdisp unused. */
    uint8_t  postfix[240];
} omf_extern_ref_t;

/* Ledger ASM-227.  A definition record an ORCA/APW object keeps where its line
 * sits (Asm65816 2.1.0 FKeep SKLDF / SKDAT): $EF LOCAL, $F0 EQU, $E7 GEQU,
 * $E6 GLOBAL, $E4 USING or $E5 STRONG (name only; ASM-228 `dc r`).  Written in
 * source order at POS. */
typedef struct {
    uint8_t  op;          /* OMF_REC_LOCAL / EQU / GEQU / GLOBAL / USING / STRONG */
    char     name[256];
    uint8_t  name_len;
    uint32_t pos;         /* body offset the record precedes */
    uint16_t length;      /* length attribute: the bytes the line generated */
    uint8_t  type;        /* LLBT: 'M' instruction, 'N' directive, 'G' equate, ... */
    uint8_t  priv;        /* the segment's PRIVATE flag */
    uint8_t  expr_op;     /* EQU/GEQU: $81 constant or $87 displacement */
    uint32_t value;
} omf_def_record_t;

/*===========================================================================
 * Segment Structure
 *===========================================================================*/

typedef struct {
    /* Header fields */
    uint32_t byte_count;     /* Total segment bytes */
    uint32_t res_space;      /* Reserved space */
    uint32_t length;         /* Code/data length */
    uint8_t  label_len;      /* Label length field (unused in v2.1) */
    uint8_t  num_len;        /* Number length (4) */
    uint8_t  version;        /* OMF version (2) */
    uint32_t bank_size;      /* Bank size (usually 0x10000) */
    uint16_t kind;           /* Segment kind + attributes */
    uint16_t unused;         /* Reserved; Rosetta may store segment CPU metadata */
    uint32_t org;            /* Origin */
    uint32_t align;          /* Alignment */
    uint8_t  numsex;         /* Number sex (0 = little endian) */
    uint8_t  rev;            /* OMF revision (1) */
    uint16_t seg_num;        /* Segment number */
    uint32_t entry;          /* Entry point */
    char     load_name[11];  /* Load name (10 chars + null) */
    char     seg_name[256];  /* Segment name */
    uint8_t  seg_name_len;   /* Cached strlen(seg_name) */
    uint8_t  load_name_len;  /* Cached strlen(load_name) */

    /* Body data */
    uint8_t *data;           /* Code/data bytes */
    size_t   data_size;      /* Size of data buffer */
    size_t   data_len;       /* Actual bytes used */

    /* Relocations */
    omf_reloc_t    *relocs;      /* Relocation array */
    size_t          reloc_count;
    size_t          reloc_capacity;

    /* Intersegment references */
    omf_interseg_t *intersegs;   /* Intersegment array */
    size_t          interseg_count;
    size_t          interseg_capacity;
    bool            has_super_records; /* Retain provenance of compressed relocations */

    /* Symbols */
    omf_symbol_t   *symbols;     /* Symbol array */
    size_t          symbol_count;
    size_t          symbol_capacity;

    /* External references (imported symbols needing linker resolution) */
    omf_extern_ref_t *extern_refs;
    size_t            extern_ref_count;
    size_t            extern_ref_capacity;

    /* Ledger ASM-227: ORCA/APW definition records, in source order. */
    omf_def_record_t *def_recs;
    size_t            def_rec_count;
    size_t            def_rec_capacity;

    /* SEG-RESUME (ROSETTA_SEG_RESUME, default OFF): ORCA/M section re-open =
     * append, not restart. seg_pass_opened records the seg_walk_epoch in which
     * this segment was last (re)opened so a same-walk re-entry RESUMES instead of
     * restarting; seg_resume_pc saves the running end PC across the data-less
     * layout-only walks. memset-0 by omf_add_segment, so 0 == never opened. */
    int      seg_pass_opened;
    uint32_t seg_resume_pc;
    /* Ledger ASM-123.  An MPW `Seg` section's first module: MPW LinkIIGS gives
     * the load segment that module's KIND, so the section is private ($4000)
     * when it is a plain PROC/FUNC that no EXPORT names.  Rosetta-only. */
    char     first_module[64];
    bool     first_module_plain;
} omf_segment_t;

/*===========================================================================
 * OMF File Structure
 *===========================================================================*/

typedef struct {
    omf_segment_t *segments;     /* Array of segments */
    size_t         segment_count;
    size_t         segment_capacity;

    /* Error handling */
    char           error[256];   /* Last error message */
    bool           has_error;
} omf_file_t;

/*===========================================================================
 * OMF File Functions
 *===========================================================================*/

/*---------------------------------------------------------------------------
 * Write-path options (F-BYTEID groundwork). A lib65816-owned, dialect-neutral
 * carrier for the write-path feature gates threaded from the asmiigs/linkiigs
 * CLI dialect-flags registry. A NULL opts pointer (or a zero-initialized
 * struct) == every gate OFF == the byte-identical golden path BY CONSTRUCTION,
 * so omf_file_write()/_fp() (no opts) keep their exact prior bytes.
 *
 * This struct is the shared plumb-through the later F-BYTEID units reuse:
 *   - super_interseg : emit SUPER ($F7) INTERSEG buckets on output (F-SUPER).
 *   - wide_reloc     : escalate overflowing relocations to full RELOC/INTERSEG.
 *-------------------------------------------------------------------------*/
typedef struct {
    bool super_interseg;   /* FLAG_SUPER_INTERSEG  — SUPER $F7 interseg compaction */
    bool wide_reloc;       /* FLAG_WIDE_RELOC      — reserved (F-WIDERELOC) */
    uint16_t omit_seg_num; /* Ledger ASM-221: nonzero = the segment with this SEGNUM is
                            * not written, and later SEGNUMs are written one lower.
                            * Refused when any segment has an interseg record. */
} omf_write_opts_t;

omf_file_t* omf_file_create(void);
void omf_file_free(omf_file_t *omf);
omf_file_t* omf_file_read(const char *path);
omf_file_t* omf_file_read_fp(FILE *fp);
omf_file_t* omf_file_read_mem(const uint8_t *data, size_t size);
int omf_file_write(const omf_file_t *omf, const char *path);
int omf_file_write_fp(const omf_file_t *omf, FILE *fp);
/* Opts-carrying variants. opts==NULL is identical to the plain forms above. */
int omf_file_write_opts(const omf_file_t *omf, const char *path,
                        const omf_write_opts_t *opts);
int omf_file_write_fp_opts(const omf_file_t *omf, FILE *fp,
                           const omf_write_opts_t *opts);
const char* omf_file_get_error(const omf_file_t *omf);

/*===========================================================================
 * Segment Functions
 *===========================================================================*/

omf_segment_t* omf_add_segment(omf_file_t *omf, const char *name, uint16_t kind);
omf_segment_t* omf_get_segment(omf_file_t *omf, size_t index);
omf_segment_t* omf_find_segment(omf_file_t *omf, const char *name);

/*===========================================================================
 * Segment Data Functions
 *===========================================================================*/

int omf_segment_append(omf_segment_t *seg, const uint8_t *data, size_t len);
int omf_segment_append_byte(omf_segment_t *seg, uint8_t byte);
int omf_segment_add_reloc(omf_segment_t *seg, uint32_t offset,
                          uint8_t size, uint8_t shift, uint32_t value);
int omf_segment_add_interseg(omf_segment_t *seg, uint32_t offset,
                             uint8_t size, uint8_t shift,
                             uint16_t target_seg, uint32_t target_offset);
int omf_segment_add_symbol(omf_segment_t *seg, const char *name,
                           uint32_t value, bool exported);
int omf_segment_add_extern_ref(omf_segment_t *seg, uint32_t offset,
                                uint8_t size, uint8_t shift, const char *name);
/* Ledger ASM-65: a branch displacement to an external symbol (RELEXPR). */
int omf_segment_add_extern_relref(omf_segment_t *seg, uint32_t offset,
                                  uint8_t size, const char *name,
                                  int32_t addend, uint8_t origin);
/* Ledger ASM-75: mark the ordinary extern ref at OFFSET a ZEXPR. */
int omf_segment_mark_extern_zexpr(omf_segment_t *seg, uint32_t offset);
/* Ledger ASM-229: an extern ref whose expression is the given postfix. */
int omf_segment_add_extern_postfix(omf_segment_t *seg, uint32_t offset, uint8_t size,
                                   uint8_t shift, const char *name,
                                   const uint8_t *postfix, uint8_t postfix_len);
int omf_segment_add_extern_ref_addend(omf_segment_t *seg, uint32_t offset,
                                     uint8_t size, uint8_t shift,
                                     const char *name, int32_t addend);
/* Ledger ASM-227: append an ORCA/APW definition record. */
int omf_segment_add_def_record(omf_segment_t *seg, const omf_def_record_t *d);
/* A two-symbol difference EXPR (`plus - minus`). Recorded as an extern_ref
 * whose optional `name2` (the SUBTRACTED base) is set, so the writer appends
 * `PushLabel(minus) Sub` to the PushLabel(plus) record. asmiigs no longer calls
 * it (ledger ASM-185: a same-segment difference is a constant); kept as the
 * library's way to build the record the reader decodes. */
int omf_segment_add_symdiff(omf_segment_t *seg, uint32_t offset,
                            uint8_t size, uint8_t shift,
                            const char *plus, const char *minus);
/* Ledger ASM-71: a difference the assembler cannot cancel, `plus - minus +
 * addend`, for the linker to evaluate.  A NULL name is a label of this segment,
 * written as its displacement ($87); `minus` NULL with `minus_disp` unused is not
 * allowed -- a single term is an ordinary extern ref. */
/* Ledger ASM-216: an ORCA/APW reference to a label of this segment, written
 * as $87 disp [$81 addend $01] [$81 shift $07] $00 (Asm65816 FKeep SKEXP2). */
int omf_segment_add_segdisp_ref(omf_segment_t *seg, uint32_t offset, uint8_t size,
                                uint8_t shift, uint32_t disp, int32_t addend);
int omf_segment_add_diff_ref(omf_segment_t *seg, uint32_t offset, uint8_t size,
                             uint8_t shift, const char *plus, uint32_t plus_disp,
                             const char *minus, uint32_t minus_disp,
                             int32_t addend);
int omf_segment_finalize(omf_segment_t *seg);

/*===========================================================================
 * Utility Functions
 *===========================================================================*/

const char* omf_kind_str(uint16_t kind);
const char* omf_record_str(uint8_t rec);
bool omf_is_valid(const uint8_t *data, size_t len);

/*===========================================================================
 * Expression Evaluation
 *===========================================================================*/

int32_t omf_eval_expression(const uint8_t *expr_data, size_t expr_len,
                            const omf_file_t *omf, uint32_t pc);

/*===========================================================================
 * I-EXPR: General OMF expression stack-machine evaluator.
 *
 * A faithful C port of ORCA-Link's Evaluate (m0/_orca_ref/linker/exp.asm):
 * the $00-End / arithmetic+logical / $80-$87 push grammar, walking the
 * byte-opcode stream over a bounded operand stack of typed cells. Each cell
 * carries the running value plus its relocation state (the ORCA "relocatable
 * flag" byte) so Add/Sub can propagate relocation correctly. The evaluator is
 * READ+EVALUATE ONLY: it never emits a multi-operand $EB tree (NON-GOAL).
 *
 * Environment callbacks (all may be NULL for a pure-constant evaluation):
 *   resolve_symbol(ud,name,&value,&reloc,&seg,&defined)
 *       Look up a named label. On success set *defined=true and fill value /
 *       reloc (1 = relocatable) / seg (defining segment number, 0 if unknown).
 *       On a missing symbol set *defined=false (the evaluator fails loud).
 *   get_pc(ud)            -> the current program counter (for the $80 PCounter op).
 *   get_segdisp_base(ud)  -> the segment start PC added by the $87 SegDisp op.
 *===========================================================================*/

/* One operand-stack cell: a 32-bit value plus its relocation/segment state. */
typedef struct {
    int32_t  value;      /* running value (uint32 wrapping arithmetic) */
    uint8_t  reloc;      /* 1 = result is relocatable (an address), 0 = constant */
    uint16_t seg_num;    /* defining segment for a relocatable cell (0 = unknown) */
    uint8_t  seg_known;  /* 1 = seg_num is meaningful */
    uint32_t relocation_value; /* unshifted address, before runtime relocation */
    int8_t   relocation_shift; /* applied after the loader adds the target base */
    uint8_t  relocation_shifted;
} omf_expr_cell_t;

/* Symbol-resolution callback. Return value ignored; communicate via *defined. */
typedef void (*omf_expr_resolve_fn)(void *ud, const char *name,
                                    int32_t *value, uint8_t *reloc,
                                    uint16_t *seg, uint8_t *defined);

/* The evaluation environment. Any callback may be NULL. */
typedef struct {
    void               *ud;                /* opaque user data passed to callbacks */
    omf_expr_resolve_fn resolve_symbol;    /* named-label lookup (NULL => unresolved) */
    uint32_t          (*get_pc)(void *ud); /* $80 PCounter source (NULL => 0) */
    uint32_t          (*get_segdisp_base)(void *ud); /* $87 SegDisp base (NULL => 0) */
    /* Optional.  True when the two input segments are laid out so that the
     * difference of their resolved addresses is the real run-time distance
     * (one flat image at fixed addresses).  Lets Sub of two relocatable labels
     * in DIFFERENT segments fold to a constant.  NULL => only a shared segment
     * identity or the current PC/SegDisp base proves it (the old behaviour). */
    bool              (*segments_share_layout)(void *ud, uint16_t seg_a, uint16_t seg_b);
    /* Optional (ledger LNK-73).  The $84 Length / $85 Type attribute of
     * `name` as the linker's symbol table holds it (ORCA Linker exp.asm
     * AttrLength/AttrType read symbolLength/symbolType from GetSymbolValue).
     * Returns 1 and sets *value when the name is defined, 0 when it is not,
     * -1 when it is defined but its attributes are not known.  A $86 Count
     * asks with op $86 and only the defined/undefined answer is used.
     * NULL => the attribute operators are refused. */
    int               (*resolve_attribute)(void *ud, const char *name,
                                           uint8_t op, int32_t *value);
} omf_expr_env_t;

/* Status codes returned by omf_expr_eval (>=0 = OK, <0 = fail-loud). */
typedef enum {
    OMF_EXPR_OK              =  0,
    OMF_EXPR_ERR_TRUNCATED   = -1,  /* ran off the end of the byte stream */
    OMF_EXPR_ERR_OVERFLOW    = -2,  /* operand stack exceeded maxTerm */
    OMF_EXPR_ERR_UNDERFLOW   = -3,  /* an operator with too few operands */
    OMF_EXPR_ERR_INVALID     = -4,  /* an illegal/unsupported opcode byte */
    OMF_EXPR_ERR_RELOC       = -5,  /* illegal reloc combination (rel+rel, etc.) */
    OMF_EXPR_ERR_UNDEFINED   = -6,  /* a referenced symbol was not defined */
    OMF_EXPR_ERR_SYNTAX      = -7   /* stack did not reduce to exactly one cell */
} omf_expr_status_t;

/* Evaluate one OMF expression byte stream. On OMF_EXPR_OK, *out holds the single
 * resulting cell. `env` may be NULL (pure constant fold). bounded maxTerm=16. */
int omf_expr_eval(const uint8_t *expr, size_t expr_len,
                  const omf_expr_env_t *env, omf_expr_cell_t *out);

/* Evaluate with the defining input segment identity of PC/SegDisp, allowing
 * proven current-label/PC differences. Zero has the original API's unknown
 * identity semantics. This does not identify or infer output load groups. */
int omf_expr_eval_in_segment(const uint8_t *expr, size_t expr_len,
                            const omf_expr_env_t *env, uint16_t current_segment,
                            omf_expr_cell_t *out);

/* Fold an equate whose value can be represented by the symbol model: an
 * absolute constant or an unshifted address in its containing segment.
 * Named/attribute dependencies require deferred resolution and return an error
 * here. pc_offset is the record's position within that segment. */
int omf_expr_fold_equate(const uint8_t *expr, size_t expr_len,
                        uint32_t pc_offset, omf_expr_cell_t *out);

/* Ledger L65-01.  The EXPR family ($EB/$EC/$ED/$EE/$F3) is framed
 *
 *     opcode  numbytes(1)  <expression bytes>  $00
 *
 * where `numbytes` is the number of bytes to PATCH -- not a record length --
 * and the record ends at the expression's own $00 terminator.  All three of
 * this repository's readers instead parsed `opcode len(1) op_size(1) <expr>`,
 * a house framing that its own test file admitted to
 * (`test_expr_reader_teeth.c`).  Confirmed 2026-08-30 against ORCA's own
 * librarian output: under spec framing `PasLib` parses 26741/26741 bytes and
 * `BASICLib` 11164/11164, end to end, across 890 EXPR-family records; under
 * house framing both desynchronise inside the first two segments and reach no
 * EXPR record at all.
 *
 * `omf_expr_span` returns the number of bytes the expression occupies
 * INCLUDING its $00 terminator, or 0 if the stream is truncated or carries an
 * operand byte that is not part of the format.  `lablen` 0 means labels are
 * length-prefixed (Pascal), matching the segment header field of that name. */
size_t omf_expr_span(const uint8_t *expr, size_t avail,
                     uint8_t numlen, uint8_t lablen);

/* True when this EXPR record is the legacy Rosetta external-reference form:
 * `len(1) op_size(1)=$00 $83 shift offset(4) size name_len name`.  `p` points
 * at the byte AFTER the record opcode.  The discriminator is exact rather than
 * heuristic: the house writer always emits op_size $00 followed by $83, and a
 * spec record cannot have $00 there -- that byte is the first operand of the
 * expression, and an immediately-terminated expression patches nothing. */
bool omf_expr_is_legacy_extern(const uint8_t *p, size_t avail);

/* Ledger L65-04.  Symbol records ($E6/$EF/$E7/$F0) have two layouts after
 * the name and they are not distinguishable one record at a time.  Walk the
 * segment with each stride and keep the one that lands exactly on the end;
 * returns 4 (format: length(2) type private) or 5 (house: type private
 * value(3)).  `body` starts at DISPDATA. */
/* Ledger L65-06.  THE record-stride table -- the single answer to "how long
 * is this record".  There used to be three, hand-maintained, with nothing
 * checking they agreed, and the same format defect recurred twice in one day
 * because a correction was applied to two of them.  `rec` points AT the
 * opcode; returns the total length INCLUDING it, or 0 if the record is
 * truncated or the opcode is not part of the format.
 *
 * `sym_tail` is 4 for the format symbol layout, 5 for the house one. */
size_t omf_record_stride(const uint8_t *rec, size_t avail,
                         uint8_t numlen, size_t sym_tail);

size_t omf_probe_sym_tail(const uint8_t *body, size_t body_len, uint8_t numlen);

/* ENTRY has an independent historical framing. Probe complete record walks,
 * never guess from an address byte or silently choose between valid layouts.
 * False means ENTRY framing or names are invalid, or a canonical stream has
 * no END; entry_error explains the refusal. Other malformed
 * records retain their existing reader diagnostics. Legacy stride/probe APIs
 * above retain their historical ENTRY interpretation for source compatibility. */
typedef struct {
    size_t sym_tail;
    bool standard_entry;
    bool has_entry;
    const char *entry_error; /* Static diagnostic on a failed probe, else NULL */
} omf_record_layout_t;
bool omf_probe_record_layout(const uint8_t *body, size_t body_len,
                             uint8_t numlen, omf_record_layout_t *layout);
size_t omf_record_stride_ex(const uint8_t *rec, size_t avail, uint8_t numlen,
                            const omf_record_layout_t *layout);

/* Ledger L65-19.  OMF version 1 (ORCA/M 2.0 manual, Appendix B pp. 487-494),
 * the format APW 1.0 writes.  `omf_segment_geometry` returns a segment's size
 * in bytes and its KIND in the version-2 encoding: for VERSION 1 the size is
 * BLOCKCOUNT * 512 and the one-byte TYPE at +$0C is mapped to KIND; every other
 * VERSION is read exactly as before (BYTECNT, KIND at +$14).  False, with a
 * static diagnostic in *error, for a v1 header that cannot be read.
 * `omf_record_layout_for_version` is `omf_probe_record_layout` for VERSION 2
 * and the fixed v1 layout (sym_tail 3: length(1) type(1) private(1), a one-byte
 * GEQU/EQU length attribute, the walk ends at END; block fill after it is not
 * read) for 1.
 *
 * Ledger L65-20.  `lablen` is the segment's LABLEN.  For version 1 a non-zero
 * LABLEN (fixed-length labels) is accepted for records that carry no label;
 * a label-bearing record in such a segment is refused (tool_gap).  Ledger
 * L65-21: the same holds for version 2 (Merlin 16+ load files; the GS/OS
 * Loader reads SEGNAME by LABLEN in any version). */
bool omf_segment_geometry(const uint8_t *hdr, size_t avail, uint32_t *seg_size,
                          uint16_t *kind, const char **error);
bool omf_record_layout_for_version(const uint8_t *body, size_t body_len,
                                   uint8_t numlen, uint8_t lablen, uint8_t version,
                                   omf_record_layout_t *layout);

/* Ledger L65-20.  Read one label: LABLEN 0 is a length byte and that many
 * characters; LABLEN 1..10 is that many characters, "padded on the right with
 * spaces" (ORCA/M 2.0 Appendix B, p. 490), which are removed.  The name is
 * copied NUL-terminated into out (at most cap-1 characters).  Returns the bytes
 * the label occupies in the file, or 0 when it runs past `avail` (out is then
 * ""). */
size_t omf_read_label(const uint8_t *p, size_t avail, uint8_t lablen,
                      char *out, size_t cap);

/* The writers emit positional GLOBAL labels and expressive GEQU equates only
 * (ledger L65-18 removed ROSETTA_OMF_LEGACY_SYM, the pre-2026-08-30 house
 * `$E6` value field). Readers retain compatibility with the house records. */

/* Decode a SPEC-form external reference expression --
 * `$83 <label> [$83 <label2> $02] [$81 addend $01] [$81 shift $07] $00`
 * into the fields the linker needs. `offset` receives the signed addend's
 * bit pattern, not the patch position. False for any other shape. */
/* Decode the extern-ref expression grammar the writer emits into `out`
 * (name/name2/segdisp/disp/addend/shift; offset, size, rel_origin untouched). */
bool omf_expr_decode_ref(const uint8_t *expr, size_t span, omf_extern_ref_t *out);
bool omf_expr_decode_extern(const uint8_t *expr, size_t span,
                            char *name, size_t name_cap,
                            char *name2, size_t name2_cap,
                            uint32_t *offset, uint8_t *shift);

/* NOTE: there is no writer flag.  Rosetta still WRITES the house EXPR record
 * (ledger L65-04 -- conformant writing needs positional emission, which is a
 * redesign); only READING accepts both framings. */

#ifdef __cplusplus
}
#endif

#endif /* LIB65816_OMF_H */
