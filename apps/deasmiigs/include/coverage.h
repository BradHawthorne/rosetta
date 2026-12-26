#ifndef DEASMIIGS_COVERAGE_H
#define DEASMIIGS_COVERAGE_H
#include "deasmiigs.h"
int coverage_export_plan(disasm_context_t *ctx);
/* 1: validated A2COV2, 0: legacy A2COV1 input, 2: unusable evidence skipped
 * under --coverage-optional (already warned), -1: rejected. Caller frees outputs. */
int coverage_read_bound(disasm_context_t *ctx, uint8_t **proof, uint8_t **starts);
/* LOOPA-14: report --coverage evidence that cannot be read or parsed.
 * -1 (error, printed) unless --coverage-optional, then 0 (warning printed). */
int coverage_unusable(const disasm_context_t *ctx, const char *why);
/* Apply only independently observed preinstruction widths, never guesses. */
bool coverage_apply_state(const disasm_context_t *ctx, size_t offset, cpu_state_t *state);
#endif
