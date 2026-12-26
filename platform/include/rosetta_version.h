/**
 * @file rosetta_version.h
 * @brief Centralized version information for Project Rosetta v3.0.0
 *
 * This header provides consistent version information across all
 * Project Rosetta tools (assembler, linker, decompiler, resource compiler,
 * C compiler, Pascal compiler).
 *
 * ARCHITECTURE NOTE: All tools link against lib65816 for shared functionality.
 * This eliminates code duplication and ensures consistency.
 *
 * v3.0.0 (July 15, 2026) — first public release:
 *   - Full-tree public-prep reorganization (the "v3" rebuild): apps/ + libs/ layout,
 *     owned interface layer (re-authored ORCA/toolbox facts) replacing any vendor SDK
 *   - 13 command-line tools + 4 shared libraries; 126/126 CTest gate (serial)
 *   - dumpiigs + fesextract added; runtime grown (rt.s ~5,620 lines, real SANE Extended
 *     FP816 dispatch, rt_fixed.s fixed-point option); full-system byte-exact reproduction
 *   - MIT licensed; first fresh-history public launch
 *
 * v2.3.0 (March 1, 2026):
 *   - ext32 (extended 32-bit ISA) first-class support: 26 named mnemonics (MUL/DIV/TAR/HAL etc.)
 *   - New directives: STRUCT/FIELD/ENDSTRUCT, INCBIN, INCRES
 *   - New expression functions: &RGB565(r,g,b), &RGB888(r,g,b)
 *   - Disassembler ext32 extension awareness
 *   - Dual directive list audit fix (parser.c + directives.c sync)
 *
 * v2.2.0 (February 20, 2026):
 *   - 19 debugging/hardening iterations (8-26), zero known bugs
 *   - 10/10 archaeology stress test binaries scoring 5/5, BLOAD cross-reference report
 *   - SANE floating-point Phase 1 complete (20 tool call stubs, SANEStartUp/ShutDown)
 *   - Shared runtime library (stdlib/runtime/rt.s ~3,700 lines + crt0.s)
 *   - Full compile -> assemble -> link pipeline for C and Pascal (integer + float)
 *   - Archaeology tools (Ultima III, Mystery House, disassembly annotations)
 *   - 50/50 CTest + 152/152 cciigs + 115/115 pciigs tests passing
 *
 * v2.1.2 (January 20, 2026):
 *   - Cross-platform CI fixes for macOS/Linux
 *   - cciigs C compiler, pciigs Pascal compiler, libcg shared backend
 */

#ifndef ROSETTA_VERSION_H
#define ROSETTA_VERSION_H

/*===========================================================================
 * Project Version
 *===========================================================================*/

#define ROSETTA_VERSION_MAJOR  3
#define ROSETTA_VERSION_MINOR  0
#define ROSETTA_VERSION_PATCH  0
#define ROSETTA_VERSION_STRING "3.0.0"

/* Version as a single integer for comparison: 0xMMmmpp */
#define ROSETTA_VERSION_NUMBER \
    ((ROSETTA_VERSION_MAJOR << 16) | (ROSETTA_VERSION_MINOR << 8) | ROSETTA_VERSION_PATCH)

/*===========================================================================
 * Individual Tool Versions (all synchronized)
 *===========================================================================*/

#ifndef ASMIIGS_VERSION_STRING
#define ASMIIGS_VERSION_STRING   ROSETTA_VERSION_STRING
#endif
#ifndef LINKIIGS_VERSION_STRING
#define LINKIIGS_VERSION_STRING  ROSETTA_VERSION_STRING
#endif
#ifndef DEASMIIGS_VERSION_STRING
#define DEASMIIGS_VERSION_STRING ROSETTA_VERSION_STRING
#endif
/* Ledger DOC-03: reziigs tracks the Rez LANGUAGE level it implements, not the
 * toolchain release, so it is deliberately independent.  Its --version string
 * says so, rather than leaving a reader to guess whether 1.0.0 is a mistake. */
#ifndef REZIIGS_VERSION_STRING
#define REZIIGS_VERSION_STRING   "1.0.0"
#endif
#ifndef DISKIIGS_VERSION_STRING
#define DISKIIGS_VERSION_STRING  ROSETTA_VERSION_STRING
#endif
#ifndef CCIIGS_VERSION_STRING
#define CCIIGS_VERSION_STRING    ROSETTA_VERSION_STRING
#endif
#ifndef PCIIGS_VERSION_STRING
#define PCIIGS_VERSION_STRING    ROSETTA_VERSION_STRING
#endif
#ifndef DUMPIIGS_VERSION_STRING
#define DUMPIIGS_VERSION_STRING  ROSETTA_VERSION_STRING
#endif
#ifndef FESEXTRACT_VERSION_STRING
#define FESEXTRACT_VERSION_STRING ROSETTA_VERSION_STRING
#endif
#ifndef RUNIIGS_VERSION_STRING
#define RUNIIGS_VERSION_STRING   ROSETTA_VERSION_STRING
#endif
#ifndef LSPIIGS_VERSION_STRING
#define LSPIIGS_VERSION_STRING   ROSETTA_VERSION_STRING
#endif
#ifndef ROSETTA_CLI_VERSION_STRING
#define ROSETTA_CLI_VERSION_STRING ROSETTA_VERSION_STRING
#endif
#ifndef LIB65816_VERSION_STRING
#define LIB65816_VERSION_STRING  ROSETTA_VERSION_STRING
#endif

/*===========================================================================
 * Build Information
 *===========================================================================*/

#ifndef ROSETTA_BUILD_DATE
#define ROSETTA_BUILD_DATE __DATE__
#endif

#ifndef ROSETTA_GIT_COMMIT
#define ROSETTA_GIT_COMMIT "unknown"
#endif

/*===========================================================================
 * Version Macros
 *===========================================================================*/

#define ROSETTA_VERSION_AT_LEAST(major, minor, patch) \
    (ROSETTA_VERSION_NUMBER >= ((major << 16) | (minor << 8) | patch))

#define ROSETTA_BANNER \
    "Project Rosetta v" ROSETTA_VERSION_STRING " - Apple IIgs Cross-Development Toolchain\n"

#endif /* ROSETTA_VERSION_H */
