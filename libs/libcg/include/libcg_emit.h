/**
 * @file libcg_emit.h
 * @brief Assembly text emission for asmiigs
 *
 * Writes 65816 assembly in asmiigs-compatible syntax.
 */

#ifndef LIBCG_EMIT_H
#define LIBCG_EMIT_H

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Opaque emitter handle */
typedef struct cg_emitter cg_emitter_t;

/** Create an emitter writing to the given file */
cg_emitter_t *cg_emitter_create(FILE *output);

/** Free an emitter */
void cg_emitter_free(cg_emitter_t *e);

/*===========================================================================
 * File Structure
 *===========================================================================*/

/** Emit file header (LONGA/LONGI directives, comments) */
void cg_emit_file_header(cg_emitter_t *e, const char *source_name);

/** Emit file footer */
void cg_emit_file_footer(cg_emitter_t *e);

/*===========================================================================
 * Directives
 *===========================================================================*/

/** Emit a label definition */
void cg_emit_label_def(cg_emitter_t *e, const char *name);

/** Emit a local label definition (numeric) */
void cg_emit_local_label(cg_emitter_t *e, int label_id);

/** Emit PROC/ENDP */
void cg_emit_proc_start(cg_emitter_t *e, const char *name);
/* PROC with no EXPORT: a private GLOBAL (ledger PC-private). */
void cg_emit_proc_start_private(cg_emitter_t *e, const char *name);
void cg_emit_proc_alias(cg_emitter_t *e, const char *name);
void cg_emit_proc_end(cg_emitter_t *e);

/** Emit DS (reserve space) */
void cg_emit_ds(cg_emitter_t *e, const char *label, int size);

/** Emit DC (string constant with optional null terminator or length prefix) */
void cg_emit_dc_string(cg_emitter_t *e, const char *label,
                       const char *data, int length,
                       bool null_term, bool length_prefix);

/** Emit DC.B / DC.W / DC.L (data constants) */
void cg_emit_dc_byte(cg_emitter_t *e, const char *label, uint8_t value);
void cg_emit_dc_word(cg_emitter_t *e, const char *label, uint16_t value);
void cg_emit_dc_long(cg_emitter_t *e, const char *label, uint32_t value);

/** Emit DC with value, size-dispatched (1→byte, 2→word, 4→long) */
void cg_emit_dc_value(cg_emitter_t *e, const char *label, int size, int32_t value);

/** Emit LONGA ON/OFF, LONGI ON/OFF */
void cg_emit_longa(cg_emitter_t *e, bool on);
void cg_emit_longi(cg_emitter_t *e, bool on);

/** Emit IMPORT / EXPORT */
void cg_emit_import(cg_emitter_t *e, const char *name);
void cg_emit_export(cg_emitter_t *e, const char *name);

/*===========================================================================
 * Instructions
 *===========================================================================*/

/** Emit an instruction with no operand (implied) */
void cg_emit_implied(cg_emitter_t *e, const char *mnemonic);

/** Emit an instruction with an immediate operand */
void cg_emit_immediate(cg_emitter_t *e, const char *mnemonic, int32_t value);

/** Emit an instruction with an absolute operand */
void cg_emit_absolute(cg_emitter_t *e, const char *mnemonic, const char *label);

/** Emit an instruction with a FAR (forced-LONG, 24-bit) absolute operand.
 *  Emits the `>label` long-force prefix -> LONG opcode ($AF/$8F), bank-
 *  independent (does NOT use DBR).  For far data in non-zero banks. */
void cg_emit_absolute_far(cg_emitter_t *e, const char *mnemonic, const char *label);

/** Emit an instruction with a numeric absolute operand */
void cg_emit_absolute_num(cg_emitter_t *e, const char *mnemonic, int32_t addr);
void cg_emit_long_num(cg_emitter_t *e, const char *mnemonic, uint32_t addr);

/** Emit an instruction with a direct page operand */
void cg_emit_direct(cg_emitter_t *e, const char *mnemonic, int offset);

/** Emit an instruction with a stack-relative operand */
void cg_emit_stack_rel(cg_emitter_t *e, const char *mnemonic, int offset);

/** Emit a branch to a local label */
void cg_emit_branch_local(cg_emitter_t *e, const char *mnemonic, int label_id);

/** Emit a branch to a named label */
void cg_emit_branch_named(cg_emitter_t *e, const char *mnemonic, const char *label);

/** Emit JSL (long call) to a named function */
void cg_emit_jsl(cg_emitter_t *e, const char *name);

/** Emit a comment line */
void cg_emit_comment(cg_emitter_t *e, const char *fmt, ...);
void cg_emit_source_marker(cg_emitter_t *e,const char *file,int line);

/** Emit a blank line */
void cg_emit_blank(cg_emitter_t *e);

/** Emit PEA with absolute value (no # prefix — PEA is always absolute) */
void cg_emit_pea_value(cg_emitter_t *e, int32_t value);

/** Emit raw text line */
void cg_emit_raw(cg_emitter_t *e, const char *text);

/** Transfer tracked runtime externs from src emitter to dst emitter */
void cg_emitter_merge_externs(cg_emitter_t *dst, const cg_emitter_t *src);

#ifdef __cplusplus
}
#endif

#endif /* LIBCG_EMIT_H */
