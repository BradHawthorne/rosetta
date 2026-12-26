/**
 * @file libcg.h
 * @brief Rosetta Code Generator Library - Main Header
 *
 * libcg is the shared code generator backend for Rosetta language compilers.
 * It accepts a stack-based p-code intermediate representation and generates
 * 65816 assembly text compatible with asmiigs.
 *
 * Architecture:
 *   Front-end → cg_builder (p-code IR) → optimizer → gen → peephole → emit_asm
 *
 * Usage:
 *   1. Create a builder with cg_builder_create()
 *   2. Declare globals with cg_decl_global()
 *   3. For each function:
 *      a. cg_begin_function()
 *      b. Emit p-codes (cg_emit_*)
 *      c. cg_end_function()
 *   4. Generate output with cg_generate()
 *   5. Free with cg_builder_free()
 */

#ifndef LIBCG_H
#define LIBCG_H

#define LIBCG_VERSION_MAJOR 0
#define LIBCG_VERSION_MINOR 1
#define LIBCG_VERSION_PATCH 0

#include "libcg_types.h"
#include "libcg_ir.h"
#include "libcg_codegen.h"
#include "libcg_emit.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Get library version string */
const char *libcg_version(void);

/** Get library version number: (major << 16) | (minor << 8) | patch */
uint32_t libcg_version_num(void);

#ifdef __cplusplus
}
#endif

#endif /* LIBCG_H */
