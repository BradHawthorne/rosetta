cmake_minimum_required(VERSION 3.10)

project(asmiigs
    VERSION 2.0.0
    DESCRIPTION "65816 Cross-Assembler for Apple IIgs"
    LANGUAGES C
)

# =============================================================================
# Assembler Sources
# =============================================================================

set(ASMIIGS_SOURCES
    src/main.c              # Entry point and CLI handling
    src/assembler.c         # Main assembly driver
    src/parser.c            # Assembly source parsing
    src/codegen.c           # Code generation
    src/directives.c        # Directive handling (hub dispatcher)
    src/directive_table.c   # Ledger ASM-24: shared name table
    src/dir_data.c          # Data-definition directives
    src/dir_segment.c       # Segment/scoping directives
    src/dir_symbol.c        # Symbol-definition directives
    src/dir_structure.c     # Structured-type directives
    src/dir_control.c       # Assembler-control directives
    src/dir_rosetta.c       # Rosetta extension directives
    src/expressions.c       # Expression evaluation
    src/macros.c            # Macro expansion
    src/macro_preproc.c     # MPW macro preprocessor (AIF/AGO/AMID/etc.)
    src/listing.c           # Listing file generation
    src/filestack.c         # Include file handling
    src/debug_extensions.c  # Rosetta debug extensions (full implementation)
    src/debug_info.c        # Debug symbol file generation
    src/mli_check.c         # ProDOS MLI compatibility checker
    src/ingest.c            # E-INGEST dialect auto-detect pre-pass + manifest
    src/sigdb.c             # C-SIGDB lookup over the generated signature DB
    src/symscope.c          # S-SCOPE scope-keyed symtab + cc65 trampoline
    src/resolve.c           # R-RESOLVE canonical resolver + Phase-0 divergence instrument (ADR-0010)
)

# Add getopt implementation for Windows/MSVC
if(MSVC)
    list(APPEND ASMIIGS_SOURCES ${CMAKE_SOURCE_DIR}/platform/src/getopt.c)
endif()

set(ASMIIGS_HEADERS
    include/asmiigs.h       # Main assembler API
    include/parser.h        # Parser declarations
    include/expression.h    # Expression evaluator declarations
    include/codegen.h       # Code generation declarations
)

# =============================================================================
# Build Assembler
# =============================================================================

add_executable(asmiigs ${ASMIIGS_SOURCES})

target_include_directories(asmiigs
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src    # For directives_internal.h
        ${CMAKE_SOURCE_DIR}/platform/include  # For rosetta_version.h
        ${CMAKE_CURRENT_SOURCE_DIR}/../../platform/include  # For platform_compat.h
        ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/lib65816/include  # For lib65816 headers
)

# Link against lib65816 for opcodes, symbols, OMF, utilities
# Use CMake target (defined by parent project's add_subdirectory) for proper
# LTCG propagation — find_library resolves a stale standalone build path.
target_link_libraries(asmiigs PRIVATE lib65816)

# The native expression API must keep policy and symbol-context changes visible
# to cached evaluation; the CLI gates cannot exercise reuse within one process.
add_executable(test_pipe_cache
    tests/test_pipe_cache.c src/expressions.c src/symscope.c src/resolve.c)
target_include_directories(test_pipe_cache PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/platform/include)
target_link_libraries(test_pipe_cache PRIVATE lib65816)
if(MSVC)
    target_compile_definitions(test_pipe_cache PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME asmiigs_pipe_cache COMMAND test_pipe_cache)
set_tests_properties(asmiigs_pipe_cache PROPERTIES LABELS "asmiigs;orca;regression")

# Suppress MSVC warnings about "unsafe" CRT functions
if(MSVC)
    target_compile_definitions(asmiigs PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# =============================================================================
# Installation
# =============================================================================

install(TARGETS asmiigs
    RUNTIME DESTINATION bin
)

function(add_asmiigs_expected_fail_test name source regex)
    add_test(
        NAME ${name}
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DASMIIGS=$<TARGET_FILE:asmiigs>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/${source}
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${name}.omf
                -DREGEX=${regex}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expected_fail.cmake
    )
endfunction()

function(add_asmiigs_success_test name source)
    add_test(
        NAME ${name}
        COMMAND ${ROSETTA_TEST_WRAP} $<TARGET_FILE:asmiigs>
                ${CMAKE_CURRENT_SOURCE_DIR}/${source}
                -o ${CMAKE_CURRENT_BINARY_DIR}/${name}.omf
    )
endfunction()

function(add_asmiigs_debug_info_test name source)
    add_test(
        NAME ${name}
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DASMIIGS=$<TARGET_FILE:asmiigs>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/${source}
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${name}.omf
                -DDEBUG=${CMAKE_CURRENT_BINARY_DIR}/${name}.dbg
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_debug_info.cmake
    )
endfunction()

# AUDIT T-7 (2026-04): parser directive whitelist parity with dispatcher
add_test(
    NAME asmiigs_directive_parity
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DPARSER_C=${CMAKE_CURRENT_SOURCE_DIR}/src/parser.c
            -DDIRECTIVES_C=${CMAKE_CURRENT_SOURCE_DIR}/src/directive_table.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_directive_parity.cmake
)

add_asmiigs_expected_fail_test(
    asmiigs_invalid_65816_long_y
    tests/integration/invalid_65816_long_y.s
    # Reworded 2026-08-30 after a product build read the old text as a
    # configuration problem.  There is no long,Y opcode on the 65816 at all;
    # the message now says so and names long,X, which is what that team
    # worked out for themselves.
    "no long,Y addressing on the 65816"
)

add_asmiigs_expected_fail_test(
    asmiigs_invalid_65816_abs_long
    tests/integration/invalid_65816_abs_long.s
    "STZ has no absolute-long form on 65816 target"
)

add_asmiigs_expected_fail_test(
    asmiigs_invalid_65816_abs_long_x
    tests/integration/invalid_65816_abs_long_x.s
    "STZ has no absolute-long,X form on 65816 target"
)

# R5 (Goal-1 hardening): DS.W / DCB.L count*N overflow must be rejected, not
# silently truncated/over-allocated.  The word/long DS/DCB variants previously
# lacked the count>0x1000000 guard the plain DS/DCB carry.
add_asmiigs_expected_fail_test(
    asmiigs_invalid_dsw_overflow
    tests/integration/invalid_dsw_overflow.s
    "DS.W count too large"
)

# Ledger ASM-03: label buffers truncated at 63 characters instead of
# diagnosing, so two labels sharing that prefix silently became one symbol and
# a JMP went to the wrong one.  The companion valid_63char_label fixture pins
# the boundary from the other side: 63 must still assemble.
add_asmiigs_expected_fail_test(
    asmiigs_invalid_long_label
    tests/integration/invalid_long_label.s
    "label longer than 63 characters"
)

# Ledger ASM-01: a source line longer than the reader's 1024-byte buffer was
# split silently and its tail assembled as a fresh logical line -- so the tail
# of a long comment became code, with exit 0.  Both shapes the item names are
# covered: a long comment and a long operand list.
add_asmiigs_expected_fail_test(
    asmiigs_invalid_long_comment_line
    tests/integration/invalid_long_comment_line.s
    "source line exceeds"
)

add_asmiigs_expected_fail_test(
    asmiigs_invalid_long_operand_line
    tests/integration/invalid_long_operand_line.s
    "source line exceeds"
)

# Ledger ASM-05: two segments with one name silently discarded one body and
# exited 0.  It reached the shipped runtime (~HALT, ledger RT-07).  The error
# uses the `fatal_errors` class, which always gates the object write and the
# exit code.  (The ~200 codegen_error sites now do too: ASM-46, and ASM-199
# removed the option that kept going past them.)
add_asmiigs_expected_fail_test(
    asmiigs_invalid_dup_segment
    tests/integration/invalid_dup_segment.s
    "duplicate segment name"
)

add_asmiigs_expected_fail_test(
    asmiigs_invalid_dcbl_overflow
    tests/integration/invalid_dcbl_overflow.s
    "DCB.L count too large"
)

# R12 (Goal-1 correctness): DC I5..I8 (integer item wider than 4 bytes) must be
# REJECTED, not silently clamped to 4 bytes (which dropped the high bytes and
# shifted every following field with no diagnostic).
add_asmiigs_expected_fail_test(
    asmiigs_invalid_dc_i8_width
    tests/integration/invalid_dc_i8_width.s
    # Ledger ASM-224: I5..I8 are read as Asm65816 SDCI8 reads them (decimal digits
    # with a sign); a `$` value is still refused, now as that operand syntax error.
    "DC I8: operand syntax"
)

# R9 (Goal-1 correctness): a DS whose size is forward-referenced (unresolved in
# pass 1, resolved in pass 2) reserved 0 bytes then N bytes -> every later label
# drifted between passes, corrupting the OMF with NO diagnostic.  Must fail loud.
add_asmiigs_expected_fail_test(
    asmiigs_invalid_ds_forward_size
    tests/integration/invalid_ds_forward_size.s
    "DS size must be defined before use"
)

# DS count,fill must emit the fill byte (Merlin-compatible). Bare DS still zeros.
# Expected: AA AA AA AA 00 00 60  (see tests/integration/valid_ds_fill.s)
add_test(
    NAME asmiigs_valid_ds_fill
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/valid_ds_fill.s
            -DOUT_BIN=${CMAKE_CURRENT_BINARY_DIR}/valid_ds_fill.bin
            -DEXPECTED_HEX=aaaaaaaa000060
            "-DEXTRA_ARGS=--format;bin;--cpu;65C02;--strict-symbols"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_bin_hex.cmake
)

# R10 (Goal-1 correctness): a forward-referenced IF condition flipped between
# passes (silently false in pass 1) -> divergent assembled-line set, wrong
# addresses, no diagnostic.  Must fail loud (the MPW &TYPE defined-test idiom,
# which never resolves in either pass, is intentionally exempt -> golden-neutral).
add_asmiigs_expected_fail_test(
    asmiigs_invalid_if_forward_cond
    tests/integration/invalid_if_forward_cond.s
    "IF condition must be resolved before use"
)

# Ledger ASM-193: an exceeded CheckSize is a located error, as Apple's own
# CheckSize macro makes it (AERROR, MPW 3.0 p. 182).  The fixture overflows;
# the assembly must fail and say so.  A check that holds still assembles, and
# the removed --checksize-fatal switch is an unknown option.
add_test(
    NAME asmiigs_checksize_overflow_fails
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/valid_checksize_overflow.s
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/checksize_overflow.omf
            -DEXPECT=fail
            -DREGEX=CheckSize.*layout.overflow
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_flag_diag.cmake
)
add_test(
    NAME asmiigs_checksize_holds_passes
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/valid_checksize_holds.s
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/checksize_holds.omf
            -DEXPECT=pass
            -DNOREGEX=CheckSize
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_flag_diag.cmake
)
add_test(
    NAME asmiigs_checksize_switch_removed
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/valid_checksize_holds.s
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/checksize_switch.omf
            -DEXPECT=fail
            -DFLAGS=--checksize-fatal
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_flag_diag.cmake
)

# --lint MLI->GS/OS migration pass (opt-in, additive).  A READ_BLOCK MLI call
# emits the dedicated "[lint] ... bypasses GS/OS FST drivers" finding ONLY under
# --lint; by default no [lint] line appears (assembly succeeds either way).
add_test(
    NAME asmiigs_lint_off_no_lint_line
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/valid_lint_mli_blockio.s
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/lint_off.omf
            -DEXPECT=pass
            -DNOREGEX=\\[lint\\]
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_flag_diag.cmake
)
add_test(
    NAME asmiigs_lint_on_flags_blockio
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/valid_lint_mli_blockio.s
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/lint_on.omf
            -DEXPECT=pass
            -DREGEX=bypasses.GS/OS.FST.drivers
            -DFLAGS=--lint
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_flag_diag.cmake
)

add_asmiigs_success_test(
    asmiigs_valid_65816_wdm_reserved
    tests/integration/valid_65816_wdm_reserved.s
)

add_asmiigs_success_test(
    asmiigs_valid_65816_xce_clc_native
    tests/integration/valid_65816_xce_clc_native.s
)

# ASM-FIX-002: PHP/SEC/XCE/PLP bracket (Apple slot-firmware idiom) must
# NOT trigger the LONGA/LONGI-vs-XCE warning — the PHP/PLP pair scopes
# the mode change so any state mismatch is inert.
add_test(
    NAME asmiigs_xce_php_bracket_no_warn
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/valid_65816_xce_php_bracket.s
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/xce_php_bracket.omf
            -DFORBIDDEN_REGEX=XCE.+switch.+emulation
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_no_warning.cmake
)

# LOOPA-05 / audit A04: EMULATE runs on the shared lib65816 simulator in
# emulation mode.  With E=1 and DL=0 the direct page wraps within its page
# (W65C816S datasheet 7.2.1), so the silicon value must VERIFY clean and the
# old simulator value must be rejected.  The second test is the negative
# control: it proves the VERIFY comparison is live, not merely silent.
add_test(
    NAME asmiigs_emulate_dpwrap_silicon
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/emulate_dpwrap_silicon.s
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/emulate_dpwrap_silicon.omf
            -DEXPECT=pass
            -DNOREGEX=EMULATE.verify.failed|EMULATE.block.did.not.reach.end
            -DFLAGS=-v
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_flag_diag.cmake
)
add_test(
    NAME asmiigs_emulate_dpwrap_wrong
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/emulate_dpwrap_wrong.s
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/emulate_dpwrap_wrong.omf
            -DEXPECT=pass
            -DREGEX=EMULATE.verify.failed
            -DFLAGS=-v
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_flag_diag.cmake
)

# ASM-FIX-002: unbracketed SEC;XCE after LONGA/LONGI ON must still warn
# (genuine user-confusion pattern — subsequent mode-sensitive encoding
# would be wrong).
add_test(
    NAME asmiigs_xce_unbracketed_warns
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/valid_65816_xce_unbracketed_warn.s
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/xce_unbracketed.omf
            -DREGEX=XCE.+switch.+emulation
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_expect_warning.cmake
)

# ASM-FIX-001 Phase 1: --relax-branches must tighten three forward-ref
# BRAs from BRL back to BRA, shrinking the OMF by exactly 3 bytes.
# Both runs (OFF and ON) must assemble cleanly.
add_test(
    NAME asmiigs_relax_branches_bra_phase1
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/valid_65816_relax_branches.s
            -DOUT_OFF=${CMAKE_CURRENT_BINARY_DIR}/relax_off.omf
            -DOUT_ON=${CMAKE_CURRENT_BINARY_DIR}/relax_on.omf
            -DEXPECTED_DELTA=3
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_relax_branches.cmake
)

# ASM-FIX-001 Phase 2: --relax-branches also tightens forward-ref
# conditional branches from inverted+BRL trampoline (5 bytes) back to
# the native short form (2 bytes).  Fixture has 2 BEQ + 1 BRA forward
# refs; expected savings = 2 * 3 + 1 * 1 = 7 bytes.
add_test(
    NAME asmiigs_relax_branches_conditional_phase2
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/valid_65816_relax_conditionals.s
            -DOUT_OFF=${CMAKE_CURRENT_BINARY_DIR}/relax_cond_off.omf
            -DOUT_ON=${CMAKE_CURRENT_BINARY_DIR}/relax_cond_on.omf
            -DEXPECTED_DELTA=7
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_relax_branches.cmake
)

# ASM-FIX-001 equate-shift: forward BRA refs targeting `LABEL EQU *`
# equates (the MPW/ORCA-M convention) must tighten even though the
# equate carries SYMF_ABSOLUTE.  Two BRA forward refs in the fixture
# should each tighten 3 -> 2 = 1 byte; total 2 bytes saved.
add_test(
    NAME asmiigs_relax_branches_equate_shift
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/valid_65816_relax_equates.s
            -DOUT_OFF=${CMAKE_CURRENT_BINARY_DIR}/relax_equ_off.omf
            -DOUT_ON=${CMAKE_CURRENT_BINARY_DIR}/relax_equ_on.omf
            -DEXPECTED_DELTA=2
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_relax_branches.cmake
)

# ASM-FIX-001 absolute-equate guard: branch relaxation may shift
# relocatable `EQU *` labels, but must never shift absolute numeric
# constants whose values happen to fall inside the code-address range.
add_test(
    NAME asmiigs_relax_branches_absolute_equate
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DLINKIIGS=$<TARGET_FILE:linkiigs>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/valid_65816_relax_absolute_equate.s
            -DOUT_OMF=${CMAKE_CURRENT_BINARY_DIR}/relax_abs_equ.omf
            -DOUT_BIN=${CMAKE_CURRENT_BINARY_DIR}/relax_abs_equ.bin
            -DEXPECTED_HEX=80020001ea
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_relax_absolute_equate.cmake
)

# M1b Serial driver FILLTO-overflow ratchet.  After ASM-FIX-001 all
# phases + equate-shift fix landed, Serial's FILLTO overflow fell from
# 892 to 234 bytes.  The absolute-equate guard restored fixed constants
# such as VERSION and exposed the real current overflow as 358 bytes.
# This test catches growth beyond that corrected baseline.  Drop the
# budget progressively as further pessimization is identified and closed.
# Skips gracefully when the GS/OS 6.0.1 corpus isn't in the checkout.
if(EXISTS "${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware/Serial/SERIAL.aii")
    add_test(
        NAME asmiigs_m1b_serial_fillto_budget
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DASMIIGS=$<TARGET_FILE:asmiigs>
                -DSOURCE=${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware/Serial/SERIAL.aii
                "-DINCLUDE_DIRS=${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware;${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware/Serial"
                # 375 → 380: PROC-ORG-inside-SEG correctness fix (in_section
                # path now applies the operand ORG instead of dropping it).
                # Labels now resolve at their APW-correct addresses, which
                # made a few branches grow 5 bytes total during relaxation.
                # Net effect: toolchain matches APW more closely; the
                # ratchet just absorbs the relaxation-cost downstream.
                -DBUDGET_BYTES=380
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_fillto_budget.cmake
    )
endif()

# M1c seed: AD3.5Driver clean-assembly ratchet.  Assembles the full
# Apple 3.5" disk driver top-level and ratchets:
#   - exit code == 0
#   - zero errors
#   - <= 30 warnings (currently 27 — out-of-range branches, legit)
#   - OMF size <= 28250 bytes (currently 28162 after absolute-equate
#     constants stopped being shifted by relaxation)
# Skips gracefully when the GS/OS 6.0.1 corpus isn't in the checkout.
if(EXISTS "${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware/AD3.5Driver/AD35driver.aii")
    add_test(
        NAME asmiigs_m1c_ad35driver_clean
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DASMIIGS=$<TARGET_FILE:asmiigs>
                -DSOURCE=${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware/AD3.5Driver/AD35driver.aii
                "-DINCLUDE_DIRS=${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware/AD3.5Driver;${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware"
                -DOUT_OMF=${CMAKE_CURRENT_BINARY_DIR}/ad35driver.omf
                -DWARN_BUDGET=30
                -DSIZE_BUDGET=28250
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_clean_assembly.cmake
    )
endif()

# M1c: Applesoft BASIC clean-assembly ratchet.  The cleanest module
# in the corpus (6830 lines, only 2 warnings, 32693 bytes under
# corrected default --relax-branches).  Larger than AD3.5Driver and exercises
# different code patterns (heavily interpreted, jump tables, etc.).
if(EXISTS "${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware/Applesoft/APPLESOFT.aii")
    add_test(
        NAME asmiigs_m1c_applesoft_clean
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DASMIIGS=$<TARGET_FILE:asmiigs>
                -DSOURCE=${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware/Applesoft/APPLESOFT.aii
                "-DINCLUDE_DIRS=${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware/Applesoft;${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware"
                -DOUT_OMF=${CMAKE_CURRENT_BINARY_DIR}/applesoft.omf
                -DWARN_BUDGET=5
                -DSIZE_BUDGET=32750
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_clean_assembly.cmake
    )
endif()

# M1c: Diagnostics top-level clean-assembly ratchet.  Runs the full
# GS/OS self-test firmware (4250 lines) through asmiigs.  Currently
# clean (0 errors, 17 warnings, OMF around 11 KB).  Exercises
# hardware-register-heavy code (ADB, DOC sound, soft switches),
# different from AD3.5 (disk controller) and Applesoft (interpreter).
if(EXISTS "${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware/Diagnostics/DIAG.aii")
    add_test(
        NAME asmiigs_m1c_diagnostics_clean
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DASMIIGS=$<TARGET_FILE:asmiigs>
                -DSOURCE=${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware/Diagnostics/DIAG.aii
                "-DINCLUDE_DIRS=${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware/Diagnostics;${CMAKE_SOURCE_DIR}/docs/source/gsos-src/GSFirmware"
                -DOUT_OMF=${CMAKE_CURRENT_BINARY_DIR}/diagnostics.omf
                -DWARN_BUDGET=25
                -DSIZE_BUDGET=9000
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_clean_assembly.cmake
    )
endif()

add_asmiigs_debug_info_test(
    asmiigs_debug_info_sidecar
    tests/integration/debug_sidecar_basic.s
)

# Regression: STATIC_ASSERT condition may contain quoted strings and the
# message may contain escaped quotes.  The pre-fix strrchr('"') splitter
# mis-parsed these; the depth-aware splitter handles them correctly.
add_asmiigs_success_test(
    asmiigs_static_assert_quoted_cond
    tests/integration/static_assert_quoted_cond.s
)

# ORCA/M compatibility: DSECT uses a non-emitting expression-based dummy
# location counter and ends implicitly at the first instruction; chained EQU
# names bind within their PROC instead of freezing an earlier PROC's value.
add_asmiigs_success_test(
    asmiigs_orca_dsect_proc_equ
    tests/integration/orca_dsect_proc_equ.s
)

# Corpus assemble-rate check against the GS/OS 6.0.1 source tree.
# The gsos-src corpus is used as a living regression test —
# any change that drops the number of assembling files below the floor
# set here fails the build. Update CORPUS_MIN_PASS when fixes unlock
# more files, or when an intentional change lowers the number.
#
# Current floor (2026-04): 557 / 557 master files, 100% pass rate.
# Rounds 10-17 added:
#   * MPW IIgs CPU mode pseudos (IND8/IND16/MEM8/MEM16/DATA8/DATA16)
#   * DS type-walk perf fast-path (corpus runs in 11s not 87s)
#   * @-label parser support (@@@, @@loop, etc.)
#   * ENTRY-unsafe implicit-external promotion for sane.asm-style files
#   * .pch tool-patch files in glob (+25 files)
#   * Sibling all.macros/special.macros/*.Macros auto-pre-include
#   * User-macro override of built-in mnemonics (bcsl/stax/movl)
#   * Per-expansion @-local label mangling (bcc @dontTake -> @dontTake@M1)
#   * BREAK opcode alias for MPW GSBug debug stops
#   * RECORD-scoped * evaluates to current record offset (not gen PC)
#   * JMP (abs,X) reclassified as CPU_65C02 (was gated 65816-only)
#   * Macro-local @name@M<id> targets skip the 5-byte fwd-branch reserve
#   * Deprecated-file first-line marker filter (prchooser.asm)
#   * @-local labels scoped per outer non-local label (not per PROC) so
#     nested subroutines MatchTypeListEntry/MatchTypeList can each redefine
#     @NoMatch/@Loop without conflict
#   * symtab_set_case_sensitive rehashes existing buckets (fixes MacRez
#     case-on mid-file causing pass-2 lookups to land in wrong bucket)
#   * Pass-2 unresolved-external conditional branches auto-expand to
#     inverted+BRL (linker resolves, matches MPW -unsafe)
#   * Basename fallback for includes: if the MPW-path-resolved filename
#     doesn't exist, try just the basename against every -I path.
#     Unlocks files whose Mac-style "::zzMain Source:foo.macros"
#     references a parent directory that wasn't in the distribution.
#   * Hard-coded file-rename aliases for the handful of GSOS-era
#     renames that source files never got updated for:
#       game.macros/equates/globals -> anim.macros/equates/globals
#       Monitor.macros.aii -> Firmware.macros.aii
#   * GSFirmware + GS.OS/NetBoot/Logon added to corpus cross-include dirs
#   * Prose-leading-file filter drops GSToolbox/TextEdit/extra.asm
#     (unterminated C-style block of TextEdit design notes, never
#     wired into the MakeFile)
# See git log for history and run_corpus.cmake for the filtering logic.
if(EXISTS "${CMAKE_SOURCE_DIR}/docs/source/gsos-src")
    add_test(
        NAME asmiigs_corpus_gsos_601
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DASMIIGS=$<TARGET_FILE:asmiigs>
                -DCORPUS_DIR=${CMAKE_SOURCE_DIR}/docs/source/gsos-src
                -DCORPUS_MIN_PASS=557
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_corpus.cmake
    )
    set_tests_properties(asmiigs_corpus_gsos_601 PROPERTIES
        TIMEOUT 600
        LABELS corpus
    )
endif()

# Optional secondary corpus: GNO (IIgs UNIX-like env) source tree.
# Uses ORCA/M syntax with a number of project-specific conventions
# (mcopy/keep/gequ, short/long with flag args, ph2/ph4/pl2/pl4,
# subroutine/return macros).  Not a hard gate — tracks our ORCA/M
# compatibility progress.  Looks under GNO_CORPUS_DIR (can be set
# from the command line) or a local third-party corpus location if
# present.
if(NOT DEFINED GNO_CORPUS_DIR)
    foreach(CANDIDATE
        "third-party/gno-master"
        "${CMAKE_SOURCE_DIR}/docs/source/gno-master")
        if(EXISTS "${CANDIDATE}")
            set(GNO_CORPUS_DIR "${CANDIDATE}")
            break()
        endif()
    endforeach()
endif()
if(DEFINED GNO_CORPUS_DIR AND EXISTS "${GNO_CORPUS_DIR}")
    add_test(
        NAME asmiigs_corpus_gno
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DASMIIGS=$<TARGET_FILE:asmiigs>
                -DGNO_CORPUS_DIR=${GNO_CORPUS_DIR}
                -DGNO_MIN_PASS=70
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_gno_corpus.cmake
    )
    set_tests_properties(asmiigs_corpus_gno PROPERTIES
        TIMEOUT 600
        LABELS "corpus;gno"
    )
endif()

# =============================================================================
# E-INGEST unit test (test_ingest)
# Registered OUTSIDE the `asmiigs|liblink|linkiigs` ctest regex group (the test
# name is `test_ingest`, mirroring lib65816's `test_omf_records` #31) so the
# golden 35/35 count is preserved. Compiles ingest.c directly (no extra deps).
# =============================================================================
add_executable(test_ingest
    tests/test_ingest.c
    src/ingest.c
)
target_include_directories(test_ingest
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)
if(MSVC)
    target_compile_definitions(test_ingest PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME test_ingest COMMAND test_ingest)

# =============================================================================
# =============================================================================
# C-TOOL desugar-equivalence gate (tool_desugar)
# Drives the asmiigs binary to prove `_TOOL Mgr:Func in:(...) out:(...) err:L`
# desugars BYTE-IDENTICALLY to the hand-rolled toolglue.aii pea/ldx/jsl/pla
# frame, self-numbers the right call numbers from the C-SIGDB (GetNewID=$2003,
# NOT GetTick $2503), is default-OFF fail-loud, and that `.TOOL` == `_TOOL`.
# Registered OUTSIDE the `asmiigs|liblink|linkiigs` ctest regex group (name
# `tool_desugar`) so the golden 35/35 count is preserved. See ROSETTA_MASTER_PLAN.md.
# =============================================================================
add_test(
    NAME tool_desugar
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DCMAKE_CURRENT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_tool_desugar.cmake
)

# =============================================================================
# C-GSOSREC exit-criterion gate (gsosrec_reloc)
# Drives asmiigs + dumpiigs to prove the class-1 GS/OS param-block builder/caller
# (_GSOSREC / _GSOSCALL) auto-RELOCATES @ptr pointer fields (a cRELOC) where the
# pain-8 `dc i4'Label'` form emits NONE, lays the block byte-EXACT to the C-SIGDB
# struct shape, self-numbers the class-1 selector ($2006 for GetFileInfoGS), and
# is default-OFF fail-loud. Registered OUTSIDE the `asmiigs|liblink|linkiigs`
# regex group (name `gsosrec_reloc`) so the golden 37/37 count is preserved.
# See ROSETTA_MASTER_PLAN.md item C-GSOSREC.
# =============================================================================
add_test(
    NAME gsosrec_reloc
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DDUMPIIGS=$<TARGET_FILE:dumpiigs>
            -DCMAKE_CURRENT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_gsosrec_reloc.cmake
)

# =============================================================================
# S-SCOPE gate (scope2): the scope-keyed symtab + cc65 trampoline.
# Asserts ROSETTA_SCOPE2 OFF==ON is byte-identical (mangle-retire is a no-op),
# cont01 reused across PROCs resolves per-PROC (no duplicate-label collapse), and
# a synthetic GEQU global object links. Registered OUTSIDE the
# `asmiigs|liblink|linkiigs` regex group (name `scope2`) so the golden 35/35
# count is preserved. See ROSETTA_MASTER_PLAN.md item S-SCOPE.
# =============================================================================
add_test(
    NAME scope2
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DCMAKE_CURRENT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_scope2.cmake
)

# =============================================================================
# GS/OS + ORCA source corpus (ledger ASM-25/26/27, TST-10).
#
# The largest EXTERNAL oracle available to asmiigs: 128 self-contained modules
# of Apple's GS/OS 6.0.1 toolbox source and 96 GS.OS masters, assembled against
# the ByteWorks ORCA E16/M16 interfaces.  It had never been registered as a
# test -- it existed only as a script someone had to remember to run, which is
# how three severity-1 classification defects survived in a tree whose CTest
# suite was green.
#
# Both trees are licensed and not redistributable, so the roots come from the
# environment.  The script exits 77 when either is absent and SKIP_RETURN_CODE
# makes CTest record `Skipped`, never a pass (TST-01's rule).
#
#   GSOS_SRC       = the dir containing GSToolbox/  (Apple GS/OS 6.0.1 source)
#   ORCA_AINCLUDE  = the dir containing AInclude/   (ORCA Libraries)
#
# --max-failures is a RATCHET at the measured count, so a regression fails the
# gate; --min-selected refuses to report success over an empty selection (the
# gate used to do exactly that whenever GSOS_SRC was given with forward
# slashes -- see TST-10).
#
# 2026-08-29, ledger ASM-29 and TST-10:
#
#   * The ratchets stay at 1 and 3, which is the MEASURED count: 126 of 128
#     toolbox modules (1 excluded as self-marked obsolete, 1 failing) and 93 of
#     96 masters.  Those four failures are ledger ASM-29.
#
#     A cautionary note, because it cost a wrong conclusion: this script reads
#     **ASMIIGS**, not ASMIIGS_BIN.  Setting the wrong name does not error -- it
#     silently falls back to auto-detecting `build/apps/asmiigs/asmiigs.exe`,
#     which in a tree that uses an out-of-source build directory is whatever was
#     left there last.  A measurement taken that way is of a binary nobody
#     chose.  CTest sets ASMIIGS correctly via the ENVIRONMENT property below.
#
#   * --baseline makes the gate COMPARE the output hash it has always recorded.
#     Until now it recorded a SHA-256 per file and never looked at it, which is
#     why CLAUDE.md classed this as a *syntax* proof: it established that
#     asmiigs ACCEPTS the corpus and nothing about the bytes.  It now fails if
#     any of the 223 modules emits different bytes.
#
#     The baseline is Rosetta's own output, so this is byte-STABILITY, not
#     byte-identity with Apple -- category (b), like `byte_diff_ad35driver`.
#     Verified to bite (when written): `ROSETTA_FIXEDORG_ABS=1` moved 1 hash
#     and `ROSETTA_RELOC_ORG_OFFSET=1` moved 9.  The 2026-11-16 measurement of
#     every gate is docs/internal/ENV_GATE_AUDIT_2026-11-16.md (FIXEDORG_ABS
#     is removed, ASM-181; RELOC_ORG_OFFSET now moves none).
# =============================================================================
# The root list file's find_package(Python3) runs AFTER add_subdirectory, so
# Python3_EXECUTABLE is empty here and the guard below would silently register
# nothing -- the exact trap documented at CMakeLists.txt:3291.  find_package is
# idempotent; call it locally.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND OR Python3_EXECUTABLE)
    add_test(
        NAME asmiigs_gsos_corpus
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/gsos_corpus.py
                # Ratchet tightened to ZERO 2026-08-29 (ledger ASM-29): the last
                # failing toolbox module, windmgr.asm, assembles.  128 files,
                # one self-marked obsolete, 127 accepted, none failing.
                --min-selected 120 --max-failures 0
                --suffixes .asm
                --baseline ${CMAKE_CURRENT_SOURCE_DIR}/tests/baselines/gsos_corpus_toolbox.json)
    set_tests_properties(asmiigs_gsos_corpus PROPERTIES
        LABELS "asmiigs;corpus;leg-1"
        SKIP_RETURN_CODE 77
        ENVIRONMENT "ASMIIGS=$<TARGET_FILE:asmiigs>")

# Reported from a product build 2026-08-30 (ledger ASM-45/46/47).
#  ASM-45: `dc i2'Label'` emitted no relocation, so a room table survived a
#          based binary link with its pointers unrelocated.  QuickDraw's
#          `PushLong #WideOpen` was emitting `00 00` with no extern ref.
#  ASM-46: ~200 `codegen_error` sites printed a diagnostic, wrote the object
#          and exited 0, so build scripts kept going.
#  ASM-47: `lda $0000,x` narrowed to dp,X with nothing said about it.
add_test(NAME asmiigs_typed_dc_reloc
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_typed_dc_reloc.py
)
set_tests_properties(asmiigs_typed_dc_reloc PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;DUMPIIGS_BIN=$<TARGET_FILE:dumpiigs>;LINKIIGS_BIN=$<TARGET_FILE:linkiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

add_test(NAME asmiigs_codegen_error_exit
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_codegen_error_exit.py
)
set_tests_properties(asmiigs_codegen_error_exit PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

add_test(NAME asmiigs_incbin_bounds
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_incbin_bounds.py
)
set_tests_properties(asmiigs_incbin_bounds PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    LABELS "asmiigs;regression"
    TIMEOUT 120)

add_test(NAME asmiigs_dp_narrowing_warning
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dp_narrowing_warning.py
)
set_tests_properties(asmiigs_dp_narrowing_warning PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-28.  Three defects found while trying to unpin EQUSECT/EQUDS:
# the macro LABEL parameter was matched by NAME against {lab,lbl,l,label} so
# `&sectname` ate the first argument; a relational with an EMPTY left operand
# was absorbed into the token, so `IF &x <> ''` answered TRUE for an empty &x;
# and `GBLA` re-zeroed its variable on every expansion (1 1 1, not 1 2 3).
add_test(NAME asmiigs_macro_scope
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_scope.py
)
set_tests_properties(asmiigs_macro_scope PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# A negative DCB count (a pass-1 / layout-settle estimate gone below zero, wrapped
# into uint32) must be reported on the emit pass, not written out as 4 GB of fill:
# `DCB.B -1,0` took ~7 s per settle walk and NuMustang.aii ran for minutes.
add_test(NAME asmiigs_dcb_negative_run
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dcb_negative_run.py
)
set_tests_properties(asmiigs_dcb_negative_run PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# `@N` is a local label whenever the current @ scope defines it (forward
# references included), in PROC, SEG and flat file-scope code alike; an unbound
# all-octal `@77` stays octal.  Replaces the ROSETTA_ATLOCAL_NUM switch.
add_test(NAME asmiigs_at_forward_num
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_at_forward_num.py
)
set_tests_properties(asmiigs_at_forward_num PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# X1.  An ENTRY inside a PROC binds the next label of that name in that PROC
# (WDefProc.asm `bra setLong`), and a short branch into a later PROC counts the
# whole packed PROC order; the shipped TOOL014/TOOL029 bytes are the oracle.
add_test(NAME asmiigs_entry_inproc_binding
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_entry_inproc_binding.py
)
set_tests_properties(asmiigs_entry_inproc_binding PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;LINKIIGS_BIN=$<TARGET_FILE:linkiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# A2.  `&LEN(&param)` is the length of the parameter's value (delimiters
# included for an MPW-policy parameter), `&LEN('lit')` of a literal's characters;
# with `&v[start:length]` and a doubled delimiter in &CONCAT's literal arguments
# this is what makes Apple's DCI macro (GSFirmware/Firmware.macros.aii) correct.
add_test(NAME asmiigs_macro_len_param
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_len_param.py
)
set_tests_properties(asmiigs_macro_len_param PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger GSOS61-47.  &SYSNDX was not a preprocessor name, and &SYSCNT stayed
# at 1 because the expansion id was never stored.  One index per invocation.
add_test(NAME asmiigs_sysndx
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_sysndx.py
)
set_tests_properties(asmiigs_sysndx PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-28.  `parse_atom` in the macro preprocessor handled `*`, `(`,
# `C:`, `&name`, `$hex` and decimals; a BARE assembler symbol fell to a
# `return 0` that did not consume the characters, so `&EVAL('(A35DRIVER+
# A35LGTH)-<here>')` was 0 and `FillTo` emitted nothing.  A literal argument
# always worked, which is why the macro looked correct on Port7 -- the one
# module with an Apple-built reference.
add_test(NAME asmiigs_preproc_symbols
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_preproc_symbols.py
)
set_tests_properties(asmiigs_preproc_symbols PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-24.  The assertion the reachability test cannot make: SHORTA and
# SHORTI DID reach the dispatcher and did nothing, because their only bodies
# were in `dir_disabled.c`, a file entirely inside `#if 0`.  `SHORTA` followed
# by `lda #1` assembled three bytes instead of two, exit 0.  Width is settled
# by the emitted byte count, so that is what this counts.
add_test(NAME asmiigs_width_directives
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_width_directives.py
)
set_tests_properties(asmiigs_width_directives PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-24, second half.  The text-level parity test above compares two
# arrays; it cannot tell a reachable directive from an unreachable one, which
# is how 224 names sat on its baseline while their handlers were dead code.
# This drives EVERY name in the dispatch table through the assembler and
# asserts none reports "unknown", with a genuinely-unknown name as the control
# and the three pre-dispatch exemptions proven rather than assumed.
add_test(NAME asmiigs_directive_reachable
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_directive_reachable.py
)
set_tests_properties(asmiigs_directive_reachable PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;DIRECTIVES_C=${CMAKE_CURRENT_SOURCE_DIR}/src/directive_table.c;PARSER_C=${CMAKE_CURRENT_SOURCE_DIR}/src/parser.c"
    SKIP_RETURN_CODE 77
    TIMEOUT 600
    LABELS "asmiigs;regression")

# Ledger ASM-40.  A Record Export member's bare alias was defined only when the
# name was absent, so it kept its PASS 1 value while the qualified spelling
# tracked the settled layout -- two coordinate systems for one member, exit 0.
# Measured on Apple's System Loader: `sta save_a` assembled as $0074 at two
# sites and $00A0 at two others in ONE build, and $0074 is `File_Buff`.
add_test(NAME asmiigs_record_export_bare
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_record_export_bare.py
)
set_tests_properties(asmiigs_record_export_bare PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-44.  `ORG *-N` followed by `DS N` is the self-modifying-code
# overlay idiom -- rewind over emitted bytes so a label can name a JMP's
# operand field.  ASM-20's gap check tested `!=` where it meant `>`, so
# asmiigs refused it, and refused Apple's own P8 loader with it.  Invisible
# until ASM-43 was fixed: MliSrc.aii failed earlier and never reached the ORG.
add_test(NAME asmiigs_org_overlay
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_org_overlay.py
)
set_tests_properties(asmiigs_org_overlay PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;DUMPIIGS_BIN=$<TARGET_FILE:dumpiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# ad3.5 ORG overlay (gsos61 Phase 12).  `ORG label` back into already-emitted
# bytes, fields written in place, bare `ORG` back to the high-water mark.
# Apple's AD3.5.data / ad3.5.src and MliSrc's `jsr 0 / org *-2 / dc.w 0` use it;
# asmiigs used to reject the first and double-emit the second.
add_test(NAME asmiigs_org_overlay_fields
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_org_overlay_fields.py
)
set_tests_properties(asmiigs_org_overlay_fields PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# NuMustang card code (gsos61 Phase 12 unit 10).  `(*-Card_code)<TAB>and $FF` ended
# the operand at the TAB (tab + letter = comment), dropping `and $FF`; the page
# pads then went negative.  A binary word operator followed by an operand
# continues the operand whichever blank precedes it.
add_test(NAME asmiigs_underscore_ends_scope
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_underscore_ends_scope.py
)
set_tests_properties(asmiigs_underscore_ends_scope PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

add_test(NAME asmiigs_entry_proc_name
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_entry_proc_name.py
)
set_tests_properties(asmiigs_entry_proc_name PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

add_test(NAME asmiigs_if_goto_undefined
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_if_goto_undefined.py
)
set_tests_properties(asmiigs_if_goto_undefined PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

add_test(NAME asmiigs_macro_if_tab_connective
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_if_tab_connective.py
)
set_tests_properties(asmiigs_macro_if_tab_connective PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

add_test(NAME asmiigs_macro_default_function
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_default_function.py
)
set_tests_properties(asmiigs_macro_default_function PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

add_test(NAME asmiigs_star_comment_after_blanks
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_star_comment_after_blanks.py
)
set_tests_properties(asmiigs_star_comment_after_blanks PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

add_test(NAME asmiigs_dc_operand_ends_at_blank
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dc_operand_ends_at_blank.py
)
set_tests_properties(asmiigs_dc_operand_ends_at_blank PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-109.  A `$`-number or `(` comment after a TAB ends a DC operand list
# (ControlMgr's function table).
add_test(NAME asmiigs_dc_tab_comment_hex
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dc_tab_comment_hex.py
)
set_tests_properties(asmiigs_dc_tab_comment_hex PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-111.  A macro .label line is assembled; GOTO/AGO/AIF land on it (New.Stack.Macros ExitCode).
add_test(NAME asmiigs_macro_goto_label_op
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_goto_label_op.py
)
set_tests_properties(asmiigs_macro_goto_label_op PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-112.  --ds-words: a size-less DS counts words, as MPW AsmIIGS does (NetPrinterCDEV).
add_test(NAME asmiigs_ds_words
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_ds_words.py
)
set_tests_properties(asmiigs_ds_words PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-113.  --mv-long-banks: MVN/MVP operands are addresses, as in MPW AsmIIGS (TOOL032).
add_test(NAME asmiigs_mv_long_banks
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mv_long_banks.py
)
set_tests_properties(asmiigs_mv_long_banks PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-114.  MSB ON sets the high bit on a DCB character fill (ATResponder).
add_test(NAME asmiigs_dcb_msb_char
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dcb_msb_char.py
)
set_tests_properties(asmiigs_dcb_msb_char PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-115.  `name EQU *-3` is a relocatable address (ATResponder).
add_test(NAME asmiigs_equ_star_offset_reloc
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_equ_star_offset_reloc.py
)
set_tests_properties(asmiigs_equ_star_offset_reloc PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;DUMPIIGS_BIN=$<TARGET_FILE:dumpiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-116.  Blanks then a glued `*` after a complete operand start a comment (Epson, LW).
add_test(NAME asmiigs_space_star_comment
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_space_star_comment.py
)
set_tests_properties(asmiigs_space_star_comment PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-117.  A DC list continues after a comma and a double TAB (ACE).
add_test(NAME asmiigs_dc_comma_tabs
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dc_comma_tabs.py
)
set_tests_properties(asmiigs_dc_comma_tabs PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-118.  MPW macro preprocessor: ENDW, &MIN/&MAX in SETA, %binary (ACE).
add_test(NAME asmiigs_mpw_macro_preproc
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mpw_macro_preproc.py
)
set_tests_properties(asmiigs_mpw_macro_preproc PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-119.  A macro &Eval reads the symbol the current PROC sees (Apple.Midi).
add_test(NAME asmiigs_eval_proc_local
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_eval_proc_local.py
)
set_tests_properties(asmiigs_eval_proc_local PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-120.  Under BLANKS OFF a blank ends the operand (NoteSynth, StdFile).
add_test(NAME asmiigs_blanks_off
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_blanks_off.py
)
set_tests_properties(asmiigs_blanks_off PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-121.  Open-code IF/ELSEIF/WHILE read the PROC-local symbol (Locator.pch).
add_test(NAME asmiigs_if_proc_local
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_if_proc_local.py
)
set_tests_properties(asmiigs_if_proc_local PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-122.  Under MSB ON a character constant in an operand has bit 7 set (CDAMenu).
add_test(NAME asmiigs_msb_char_operand
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_msb_char_operand.py
)
set_tests_properties(asmiigs_msb_char_operand PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-123: MPW STACKDP (~direct), SegAttr Bank, first module's private bit under Seg.
add_test(NAME asmiigs_stackdp_segattr
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_stackdp_segattr.py)
set_tests_properties(asmiigs_stackdp_segattr PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-124: an ENTRY code label is a private GLOBAL ($4D, priv 1) at its definition.
add_test(NAME asmiigs_entry_private_global
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_entry_private_global.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_entry_private_global PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-125: a plain PROC inside a Seg section is file-private (Installer SetUp).
add_test(NAME asmiigs_seg_proc_private
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_seg_proc_private.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_seg_proc_private PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-126: a string longer than a word in dc.w is its characters (Installer Pathname).
add_test(NAME asmiigs_dcw_long_string
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dcw_long_string.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_dcw_long_string PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-127: A--B is exclusive-or, as in MPW AsmIIGS (Installer bPreventBoot--$FFFF).
add_test(NAME asmiigs_double_minus_xor
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_double_minus_xor.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_double_minus_xor PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-128: a backslash in a character constant is a character (Installer ScriptHelpEnd '\\').
add_test(NAME asmiigs_char_backslash_literal
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_char_backslash_literal.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_char_backslash_literal PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-129: tabs after a comma continue the list before a name (Loader `entry alloc_mem,<tab><tab>do_alloc`).
add_test(NAME asmiigs_comma_tab_continues
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_comma_tab_continues.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_comma_tab_continues PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-130: an IMPORT is not satisfied by another module's unexported label (Installer VolTotalBlocks).
add_test(NAME asmiigs_import_over_module_local
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_import_over_module_local.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_import_over_module_local PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-196: ORCA/M MNOTE prints its message and its error level is checked against
# MERR; in an MPW file both are errors.  (Replaces faillout_e2e, whose only site was
# the misread strict-emit MNOTE severity.)
add_test(NAME asmiigs_mnote_merr
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mnote_merr.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_mnote_merr PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-198: in an ORCA/M file the first unquoted blank ends the operand and a
# column-one `!` is a comment (ORCA/M 2.0 pp. 25, 26, 307, 315); MPW keeps its rules.
add_test(NAME asmiigs_orca_operand_blank
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_operand_blank.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_operand_blank PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-200: ORCA/M APPEND transfers to the named file and ignores the rest of the
# file holding it (ORCA/M 2.0 p. 319); MPW has no APPEND.
add_test(NAME asmiigs_orca_append
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_append.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_append PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-201: a located error prints once and counts once over all source walks.
add_test(NAME asmiigs_error_once
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_error_once.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_error_once PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-202: ORCA/M macro libraries -- MCOPY list, MLOAD, MDROP (ORCA/M pp. 351-352).
add_test(NAME asmiigs_orca_macro_libs
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_macro_libs.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_macro_libs PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-203: ORCA/M dotted macro names (p. 335); bytes checked.
add_test(NAME asmiigs_orca_dotted_macro_names
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_dotted_macro_names.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_dotted_macro_names PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-204: ORCA/M L: and C: label attributes (pp. 343-344); bytes checked.
add_test(NAME asmiigs_orca_length_attribute
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_length_attribute.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_length_attribute PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-205: ORCA/M quoted macro arguments (FSntx SWORD2, p. 344); bytes checked.
add_test(NAME asmiigs_orca_quoted_macro_args
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_quoted_macro_args.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_quoted_macro_args PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-206: ORCA/M C:/L: of a label in AIF and SETA (pp. 343-344); bytes checked.
add_test(NAME asmiigs_orca_aif_label_attributes
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_aif_label_attributes.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_aif_label_attributes PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-207: an ORCA/M label may start with `~` and a digit (`BCC ~&SYSCNT`); bytes checked.
add_test(NAME asmiigs_orca_tilde_digit_labels
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_tilde_digit_labels.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_tilde_digit_labels PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-208: SETB evaluates the substituted operand, as SETA does (FSntx SETB1); bytes checked.
add_test(NAME asmiigs_orca_setb_substitution
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_setb_substitution.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_setb_substitution PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-209: ORCA/M unary .NOT. in macro SETA/SETB/AIF (p. 313, FEval EV5); bytes checked.
add_test(NAME asmiigs_orca_macro_not
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_macro_not.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_macro_not PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-210: ORCA/M DC repeat counts and the bare A type (pp. 320, 322); bytes checked.
add_test(NAME asmiigs_orca_dc_repeat_and_address
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_dc_repeat_and_address.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_dc_repeat_and_address PROPERTIES
    LABELS "asmiigs;regression")

# CI Unit Tests 32_dc_p2_pstr2: DC.P / DC.P2 (Rosetta aliases of PSTR / PSTR2); bytes checked.
add_test(NAME asmiigs_dc_p_pstr
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dc_p_pstr.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_dc_p_pstr PROPERTIES
    LABELS "asmiigs;regression")

# CI Unit Tests 37/38: TESTRUN starts each TEST in the assembled CPU mode and classifies stops by stop_reason.
add_test(NAME asmiigs_testrun_modes
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_testrun_modes.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_testrun_modes PROPERTIES
    LABELS "asmiigs;regression")

# CI Unit Tests 37: DEBUG_SYMBOLS FORMAT "name" and "name"[,FORMAT]; no quoted file names.
add_test(NAME asmiigs_debug_symbols_names
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_debug_symbols_names.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_debug_symbols_names PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-211: ORCA/M period after a symbolic parameter (p. 341, Forml EV1); bytes checked.
add_test(NAME asmiigs_orca_symbolic_period
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_symbolic_period.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_symbolic_period PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-212: ORCA/M `~` in symbolic variable names (pp. 24-26; ~SETM/~RESTM); bytes checked.
add_test(NAME asmiigs_orca_tilde_variables
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_tilde_variables.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_tilde_variables PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-213: `STA 2+import` is two bytes with an EXPR (ORCA p. 309; MOVE4 `STA 2+&T`); bytes and records checked.
add_test(NAME asmiigs_orca_import_operand_width
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_import_operand_width.py
            --asmiigs $<TARGET_FILE:asmiigs> --dumpiigs $<TARGET_FILE:dumpiigs>)
set_tests_properties(asmiigs_orca_import_operand_width PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-214: an ORCA/APW `label ENTRY` is a public GLOBAL of type N (ORCA pp. 326, 332, 494); records and a two-file link checked.
add_test(NAME asmiigs_orca_entry_global
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_entry_global.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_orca_entry_global PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-215: ORCA operand or comment by column (User's Manual p. 25; Forml SOPRF); macro bytes checked.
add_test(NAME asmiigs_orca_comment_column
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_comment_column.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_comment_column PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-216: an ORCA/APW object writes references as EXPR ($87 own-segment displacement, $83 name), never
# cRELOC/cINTERSEG (Asm65816 FKeep SKEXP2; ORCA Linker 2.0.3 pass 1 refuses those); terms, link and MPW checked.
add_test(NAME asmiigs_orca_expr_records
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_expr_records.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs> --dumpiigs $<TARGET_FILE:dumpiigs>)
set_tests_properties(asmiigs_orca_expr_records PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-217: a grouped operand that is an address (`(lab)+1`, `(a-b)+c`) keeps its relocation; both dialects.
add_test(NAME asmiigs_grouped_reloc
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_grouped_reloc.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_grouped_reloc PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-218/219: labels that cancel do not hide an import or another segment's label beside them.
add_test(NAME asmiigs_cancel_terms
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cancel_terms.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_cancel_terms PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-220: an ORCA/APW object's expression records carry Asm65816's opcode (EXPR/ZEXPR/BKEXPR/LEXPR).
add_test(NAME asmiigs_orca_expr_opcode
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_expr_opcode.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_expr_opcode PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-228: ORCA `dc r'label'` hard references ($E5, no bytes).
add_test(NAME asmiigs_orca_dc_r
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_dc_r.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_dc_r PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-227: ORCA object LOCAL/EQU/GEQU/GLOBAL/USING definition records.
add_test(NAME asmiigs_orca_defrecs
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_defrecs.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_defrecs PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-225: ORCA `dc s1'..'`..`dc s4'..'` soft references (weak $82 label pushes).
add_test(NAME asmiigs_orca_dc_s
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_dc_s.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_dc_s PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-224: ORCA `dc i5'..'`..`dc i8'..'` as Asm65816 FSntx SDCI8 reads them.
add_test(NAME asmiigs_orca_dc_i8
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_dc_i8.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_orca_dc_i8 PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-194: a redefined EQU and an out-of-scope @-label follow the file's dialect.
add_test(NAME asmiigs_redefinition_per_dialect
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_redefinition_per_dialect.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_redefinition_per_dialect PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-195: EXPORT in one module does not bind another module's local EQU (IW.ASM PtrType).
add_test(NAME asmiigs_export_over_module_local_equ
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_export_over_module_local_equ.py
            --asmiigs $<TARGET_FILE:asmiigs> --dumpiigs $<TARGET_FILE:dumpiigs>)
set_tests_properties(asmiigs_export_over_module_local_equ PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-131: an @-local label in a data operand is relocatable (Installer Data.asm `dc.l @1`).
add_test(NAME asmiigs_atlocal_data_reloc
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_atlocal_data_reloc.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_atlocal_data_reloc PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-132: `ORG field` inside a RECORD names that record's field (TextEdit TempStyle).
add_test(NAME asmiigs_record_org_field_scope
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_record_org_field_scope.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_record_org_field_scope PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-133: the one's complement operator spelled in UTF-8 (E2 89 88), as ProDOS.FST:208.
add_test(NAME asmiigs_utf8_complement
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_utf8_complement.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_utf8_complement PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-134: a -D NAME=VALUE symbol is an absolute constant (NetBoot reloc.aii).
add_test(NAME asmiigs_define_absolute
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_define_absolute.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_define_absolute PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-135: an EQU naming an undefined symbol warns (error under --strict-symbols).
add_test(NAME asmiigs_equ_undefined_name
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_equ_undefined_name.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_equ_undefined_name PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-136: the built-in PROCNAME means what Apple's procname macro means.
add_test(NAME asmiigs_procname_builtin_private
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_procname_builtin_private.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_procname_builtin_private PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-137: a branch to another PROC of the same file is left to the linker (RELEXPR).
add_test(NAME asmiigs_branch_cross_proc_relexpr
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_branch_cross_proc_relexpr.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>
            --dumpiigs $<TARGET_FILE:dumpiigs>)
set_tests_properties(asmiigs_branch_cross_proc_relexpr PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-138: an EXPORTed label whose name starts with `_` is a public definition.
add_test(NAME asmiigs_export_underscore_label
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_export_underscore_label.py
            --asmiigs $<TARGET_FILE:asmiigs> --dumpiigs $<TARGET_FILE:dumpiigs>)
set_tests_properties(asmiigs_export_underscore_label PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-139: a SET inside a PROC is local to that PROC.
add_test(NAME asmiigs_set_proc_local
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_set_proc_local.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_set_proc_local PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-140: a parenthesised difference of two imports reaches the linker.
add_test(NAME asmiigs_diff_parenthesised
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_diff_parenthesised.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_diff_parenthesised PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-141: a RECORD field does not shadow a real equate of the same bare name.
add_test(NAME asmiigs_record_field_no_shadow
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_record_field_no_shadow.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_record_field_no_shadow PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-142: &I2S with a negative width fills with zeros.
add_test(NAME asmiigs_i2s_zero_fill
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_i2s_zero_fill.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_i2s_zero_fill PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-143: &SysDate and &SysTime are MPW's built-in date and time strings.
add_test(NAME asmiigs_sysdate_systime
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_sysdate_systime.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_sysdate_systime PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-144: `name RECORD ENTRY` is a data module, like RECORD EXPORT.
add_test(NAME asmiigs_record_entry_data
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_record_entry_data.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_record_entry_data PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-145: &TYPE / &GETENV, &-functions in an open-code IF, answer frozen at pass 1
add_test(NAME asmiigs_type_open_code
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_type_open_code.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_type_open_code PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-146: WITH takes a list; a typed import's fields resolve under it
add_test(NAME asmiigs_with_list
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_with_list.py
            --asmiigs $<TARGET_FILE:asmiigs> --dumpiigs $<TARGET_FILE:dumpiigs>)
set_tests_properties(asmiigs_with_list PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-147: a macro's IF on a bare symbol reads its value
add_test(NAME asmiigs_macro_if_symbol
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_if_symbol.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_macro_if_symbol PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-148: `name RECORD IMPORT` fields are offsets from the imported storage
add_test(NAME asmiigs_record_import
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_record_import.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>
            --dumpiigs $<TARGET_FILE:dumpiigs>)
set_tests_properties(asmiigs_record_import PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-149: END inside a LOAD-mapped symbol file ends that file only
add_test(NAME asmiigs_load_end
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_load_end.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_load_end PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-242: a LOAD never writes the file it names (no DUMP inside a LOAD-mapped file)
add_test(NAME asmiigs_load_no_write
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_load_no_write.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_load_no_write PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-243: an in-range branch to another PROC's label (PROC name or ENTRY) stays 2 bytes in default mode
add_test(NAME asmiigs_branch_unmeasured
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_branch_unmeasured.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_branch_unmeasured PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-244: text after a complete DC item is Operand Syntax (Asm65816 FSntx DC8), not dropped
add_test(NAME asmiigs_dc_item_end
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dc_item_end.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_dc_item_end PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-245: MPW Asm -w and PRINT [NO]WARN suppress warning messages
add_test(NAME asmiigs_nowarn
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_nowarn.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_nowarn PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-246: a data-record EQU does not take another module's exported label
add_test(NAME asmiigs_record_field_vs_global
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_record_field_vs_global.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_record_field_vs_global PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-247: @-labels inside a data record keep their outer-label scope
add_test(NAME asmiigs_record_at_label_scope
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_record_at_label_scope.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_record_at_label_scope PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-248: &FINDSYM in an open-code IF (Apple's AIIGSIncludes E16.* guards)
add_test(NAME asmiigs_findsym_open_code
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_findsym_open_code.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_findsym_open_code PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-249: &NEWSYMTBL/&ENTERSYM/&FINDSYM/&DELSYMTBL, &SYSLOCAL, and hard errors for undeterminable cases
add_test(NAME asmiigs_symtbl_functions
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_symtbl_functions.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_symtbl_functions PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-250: SETC of the symbol-table functions (open code and macro body); &INTTOSTR/&STRTOINT/&UPCASE/&LOWCASE
add_test(NAME asmiigs_setc_symtbl
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_setc_symtbl.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_setc_symtbl PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-251: --format bin applies a relocatable operand's shift (#^label, label>>16 in an ORG'd segment)
add_test(NAME asmiigs_bin_reloc_shift
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_bin_reloc_shift.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_bin_reloc_shift PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-150: a bare ORG inside a RECORD template returns to the highest offset
add_test(NAME asmiigs_record_org_realign
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_record_org_realign.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_record_org_realign PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-151: an EQU constant inside a RECORD is not offset by a typed import
add_test(NAME asmiigs_record_equ_const
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_record_equ_const.py
            --asmiigs $<TARGET_FILE:asmiigs> --dumpiigs $<TARGET_FILE:dumpiigs>)
set_tests_properties(asmiigs_record_equ_const PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-152: inside a data record its own labels come first
add_test(NAME asmiigs_data_record_scope
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_data_record_scope.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_data_record_scope PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-153: a field-width literal in dc.w / dc.l is its characters in reading order
add_test(NAME asmiigs_dc_string_order
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dc_string_order.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_dc_string_order PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-154: a label inside `PROC temporg ADDR` is that fixed address
add_test(NAME asmiigs_temporg_export_absolute
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_temporg_export_absolute.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>
            --dumpiigs $<TARGET_FILE:dumpiigs>)
set_tests_properties(asmiigs_temporg_export_absolute PROPERTIES
    LABELS "asmiigs;regression")

# Ledger ASM-155: `name PROC align 256` sets the segment's ALIGN
add_test(NAME asmiigs_proc_align
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_proc_align.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_proc_align PROPERTIES
    LABELS "asmiigs;regression")

# ASM-156: a BRL into another segment is a RELEXPR naming its target.
add_test(NAME asmiigs_brl_relexpr
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_brl_relexpr.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>
            --dumpiigs $<TARGET_FILE:dumpiigs>)
set_tests_properties(asmiigs_brl_relexpr PROPERTIES
    LABELS "asmiigs;regression")

# ASM-157: a tab inside an open parenthesis, after an operator, does not end
# the operand (Apple's hfs.fst.btree register masks).
add_test(NAME asmiigs_tab_inside_paren_operand
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_tab_inside_paren_operand.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_tab_inside_paren_operand PROPERTIES
    LABELS "asmiigs;regression")

# ASM-158: under WITH, a record field comes before a PROC label of that name
# (Apple's pascal.fst.aii p_create_date).
add_test(NAME asmiigs_with_field_before_proc_label
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_with_field_before_proc_label.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_with_field_before_proc_label PROPERTIES
    LABELS "asmiigs;regression")

# ASM-159: blanks after a PROC's `org` keyword never start a comment (Apple's
# GS.OS Cache, Bank0 and Dispatcher headers kept their ORG).
add_test(NAME asmiigs_org_blank_operand
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_org_blank_operand.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_org_blank_operand PROPERTIES
    LABELS "asmiigs;regression")

# ASM-160: a PROC `org` operand that starts with a number is still an
# expression (`org $1000-hl` kept $1000 and dropped `-hl`).
add_test(NAME asmiigs_org_number_expression
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_org_number_expression.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_org_number_expression PROPERTIES
    LABELS "asmiigs;regression")

# ASM-163: a `\` continuation keeps two words apart (SCSI drivers
# `IF c = true\` / `AND b = false THEN` read `trueAND`).
add_test(NAME asmiigs_continuation_word_break
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_continuation_word_break.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_continuation_word_break PROPERTIES
    LABELS "asmiigs;regression")

# ASM-164: `short` with no operand is both m and x (SCSI Filter startup
# `short` / `ldx #$0005` is sep #$30 / ldx #$05 in Apple's SCSICD.DRIVER).
add_test(NAME asmiigs_short_bare_mx
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_short_bare_mx.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_short_bare_mx PROPERTIES
    LABELS "asmiigs;regression")

# ASM-166: a constant first, then + an import, still relocates (SCSI
# `lda |inq.group+internal_buff`).
add_test(NAME asmiigs_const_first_import
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_const_first_import.py
            --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_const_first_import PROPERTIES
    LABELS "asmiigs;regression")

# ASM-165: `long` with no operand or a mode letter is the REP, not four-byte
# data (the table's first LONG row is DIR_DL4).
add_test(NAME asmiigs_long_mode_form
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_long_mode_form.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_long_mode_form PROPERTIES
    LABELS "asmiigs;regression")

# ASM-167: a DCB with a quoted fill repeats the string in the STRING format
# (SCSIM.Header `string pascal` / `dcb.b 20,' '` is twenty 01 20 pairs).
add_test(NAME asmiigs_dcb_string_format
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dcb_string_format.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_dcb_string_format PROPERTIES
    LABELS "asmiigs;regression")

# ASM-168: after tabs, a spaced operator continues the expression
# (DOS3.3.FST `dc.w entry_num<TAB><TAB>- g<TAB>+ dec`).
add_test(NAME asmiigs_tab_continued_operator
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_tab_continued_operator.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_tab_continued_operator PROPERTIES
    LABELS "asmiigs;regression")

# ASM-169: ++ is MPW inclusive OR, one level with -- and below the shifts
# (DOS3.3.FST copy_tbl).
add_test(NAME asmiigs_mpw_or_operator
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mpw_or_operator.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_mpw_or_operator PROPERTIES
    LABELS "asmiigs;regression")

# ASM-170: SPACE [n] is a listing directive (BASIC.SYSTEM Main).
add_test(NAME asmiigs_space_directive
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_space_directive.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_space_directive PROPERTIES
    LABELS "asmiigs;regression")

# ASM-171: an inline IF ... GOTO inside a GOTO skip is not executed (Debugger debug.aii).
add_test(NAME asmiigs_goto_skip_inline_goto
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_goto_skip_inline_goto.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_goto_skip_inline_goto PROPERTIES
    LABELS "asmiigs;regression")

add_test(NAME asmiigs_nbr_parenthesised_sublist
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_nbr_parenthesised_sublist.py
)
set_tests_properties(asmiigs_nbr_parenthesised_sublist PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

add_test(NAME asmiigs_char_constant_doubled_quote
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_char_constant_doubled_quote.py
)
set_tests_properties(asmiigs_char_constant_doubled_quote PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

add_test(NAME asmiigs_branch_boundary_samename
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_branch_boundary_samename.py
)
set_tests_properties(asmiigs_branch_boundary_samename PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# ROS-003 (external audit 2026-12-25): branch boundary and program-bank matrix.
add_test(NAME asmiigs_branch_bank_matrix
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_branch_bank_matrix.py
)
set_tests_properties(asmiigs_branch_bank_matrix PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    LABELS "asmiigs;regression")

add_test(NAME asmiigs_tab_word_operator
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_tab_word_operator.py
)
set_tests_properties(asmiigs_tab_word_operator PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-43.  Pass 1 sizes forward branches long, so a conditional-assembly
# guard that measures a distance gets the conservative answer; if the arm that
# answer selects errors, those pass-1 errors used to DISABLE the layout-settle
# walk that would have tightened the very layout the guard asked about, and
# pass 2 repeated them.  Asserts both directions: a guard the settled layout
# satisfies now assembles, and a genuinely violated one still fails -- the
# second is what stops the fix from becoming "ignore errors a walk does not
# reproduce".
add_test(NAME asmiigs_provisional_layout
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_provisional_layout.py
)
set_tests_properties(asmiigs_provisional_layout PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

    add_test(
        NAME asmiigs_gsos_corpus_masters
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/gsos_corpus.py
                # Ratchet 3 -> 2 -> 1 -> 0 on 2026-08-29 (ledger ASM-41,
                # ASM-42, then ASM-43 + ASM-44).  ALL 96 masters assemble.
                # MliSrc.aii was the last, and it needed two fixes stacked:
                # its ProcFour size guard was answered on the provisional
                # pass-1 layout (ASM-43), and behind that -- invisible until
                # the first was fixed -- its P8 loader uses the backward
                # `org *-2 / ds.b 2` overlay idiom that asmiigs refused as a
                # gap (ASM-44).
                --min-selected 90 --max-failures 0
                --baseline ${CMAKE_CURRENT_SOURCE_DIR}/tests/baselines/gsos_corpus_masters.json)
    set_tests_properties(asmiigs_gsos_corpus_masters PROPERTIES
        LABELS "asmiigs;corpus;leg-1"
        SKIP_RETURN_CODE 77
        ENVIRONMENT "ASMIIGS=$<TARGET_FILE:asmiigs>;GSOS_CORPUS_SCOPE=gsos")

    # =========================================================================
    # ORCA-ABSENT gates.  Ledger ORCA-02.
    #
    # `stdlib/orca-compat/` exists so ORCA-dialect source assembles without
    # ORCA's AInclude/ installed, and "byte-identical with ORCA absent" was
    # quoted as fact in five files -- including both agent-instruction files --
    # on the strength of a script that is not in the tree.  Nothing registered
    # ever assembled the corpus against the layer: both gates above SKIPPED
    # without ORCA, so the layer's whole reason for existing was untested.
    #
    # These two assemble the corpus with ORCA forced out and compare against
    # the SAME blessed baselines the ORCA-present gates use.  That is the real
    # claim, stated as a test: every module the layer can build emits the same
    # bytes as one built against ORCA itself.  Measured 2026-08-31 --
    # toolbox 117 compared / 117 identical / 0 moved, masters 69 / 69 / 0
    # after the September 7 direct/inline call interfaces.
    #
    # `--max-absent` bounds what the layer CANNOT build (10 and 27, modules
    # whose includes ship only with the ORCA product).  Verified tight: the
    # toolbox gate passes at 10 and fails at 9, so the layer silently covering
    # less cannot pass as success.
    #
    # These need the Apple corpus but NOT ORCA, so they run for anyone who has
    # fetched the freely-available GS/OS source -- the documented common case,
    # which until now got no corpus coverage at all.
    # =========================================================================
    add_test(
        NAME asmiigs_corpus_orca_absent
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/gsos_corpus.py
                --min-selected 117 --max-failures 0 --max-absent 10
                --suffixes .asm
                --baseline ${CMAKE_CURRENT_SOURCE_DIR}/tests/baselines/gsos_corpus_toolbox.json)
    set_tests_properties(asmiigs_corpus_orca_absent PROPERTIES
        LABELS "asmiigs;corpus;orca-compat;leg-1"
        SKIP_RETURN_CODE 77
        ENVIRONMENT "ASMIIGS=$<TARGET_FILE:asmiigs>;ROSETTA_ORCA_MODE=compat")

    add_test(
        NAME asmiigs_corpus_masters_orca_absent
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/gsos_corpus.py
                --min-selected 69 --max-failures 0 --max-absent 27
                --baseline ${CMAKE_CURRENT_SOURCE_DIR}/tests/baselines/gsos_corpus_masters.json)
    set_tests_properties(asmiigs_corpus_masters_orca_absent PROPERTIES
        LABELS "asmiigs;corpus;orca-compat;leg-1"
        SKIP_RETURN_CODE 77
        ENVIRONMENT "ASMIIGS=$<TARGET_FILE:asmiigs>;GSOS_CORPUS_SCOPE=gsos;ROSETTA_ORCA_MODE=compat")

    # GSOS61-45.  100 self-contained .a/.aii modules measured 2026-10-23:
    # 95 accepted, 5 failed. Ceiling 5. The baseline is this run's own
    # output hashes. The .asm baseline is a different file and is not
    # rewritten. Failures: four Animation modules cannot include
    # AIIGSRecords.AII, and TextEdit debug.aii rejects macro movl.
    add_test(
        NAME asmiigs_gsos_corpus_a
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/gsos_corpus.py
                --suffixes .a,.aii
                --min-selected 100 --max-failures 5
                --baseline ${CMAKE_CURRENT_SOURCE_DIR}/tests/baselines/gsos_corpus_toolbox_a.json)
    set_tests_properties(asmiigs_gsos_corpus_a PROPERTIES
        LABELS "asmiigs;corpus;leg-1"
        SKIP_RETURN_CODE 77
        TIMEOUT 1800
        ENVIRONMENT "ASMIIGS=$<TARGET_FILE:asmiigs>")

    # GSOS61-45.  The fixture fails while toolbox selection is .asm only.
    add_test(
        NAME asmiigs_corpus_suffix
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_corpus_suffix.py
                --asmiigs $<TARGET_FILE:asmiigs>)
    set_tests_properties(asmiigs_corpus_suffix PROPERTIES
        LABELS "asmiigs;corpus;regression"
        TIMEOUT 60)

    # Reference files are not in this tree. Absence is a declared skip,
    # taken before the assemble. A present directory compares objects and
    # reports differing-byte counts and offsets.
    add_test(
        NAME asmiigs_corpus_external_oracle
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/gsos_corpus.py
                --require-external-oracle
                --suffixes .a,.aii
                --min-selected 1
                --max-failures 1000
                --external-budget 0)
    set_tests_properties(asmiigs_corpus_external_oracle PROPERTIES
        LABELS "asmiigs;corpus"
        SKIP_RETURN_CODE 77
        TIMEOUT 1800
        ENVIRONMENT "ASMIIGS=$<TARGET_FILE:asmiigs>")
endif()

# Macro argument grammar is captured at definition, independent of pipe binding.
# Owned byte oracles also reject values too large to preserve before output.
if(Python3_Interpreter_FOUND OR Python3_EXECUTABLE)
    add_test(NAME asmiigs_macro_arguments
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_arguments.py
                --asmiigs $<TARGET_FILE:asmiigs>)
    add_test(NAME asmiigs_macro_argument_limits
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_argument_limits.py
                --asmiigs $<TARGET_FILE:asmiigs>)
    set_tests_properties(asmiigs_macro_arguments asmiigs_macro_argument_limits
        PROPERTIES LABELS "asmiigs;regression" TIMEOUT 60)
endif()

# =============================================================================
# Orchard 6.1 build census: asmiigs silent wrong-code defects (program plan rows
# GSOS61-30..36).  Each emitted wrong bytes or relocations with exit 0; each
# test below fails against the pre-fix assembler.
# =============================================================================

# Defect C (GSOS61-32).  `jsr deref` (deref equ $01FC38) assembled `20 38 FC`:
# JSR/JMP have no absolute-long opcode, so the "> 16 bits -> long" promotion
# found nothing and the bank byte was dropped.  MPW emits JSL/JML -- the
# shipped CHAR.FST and the IIgs ROM 3 image carry the long forms.
add_test(NAME asmiigs_jsr_long_promotion
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_jsr_long_promotion.py)
set_tests_properties(asmiigs_jsr_long_promotion PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Defect A (GSOS61-30).  `DC.W text-*` emitted a cRELOC: the relocation-term
# scanner read `*` as the multiply operator, so the rel-rel cancellation never
# ran.  Apple's ERROR.MSG holds 122 such fields and no relocation records.
add_test(NAME asmiigs_pc_difference_absolute
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_pc_difference_absolute.py)
set_tests_properties(asmiigs_pc_difference_absolute PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;DUMPIIGS_BIN=$<TARGET_FILE:dumpiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Defect D (GSOS61-33).  Character.FST's `jmp (|cmd_tbl-2,x)` assembled with
# no relocation: a DATA record's name had segment 0, and the `|` left inside an
# indirect operand hid the symbol from the relocation classifier.  Links real
# objects and checks the linked operand values.
add_test(NAME asmiigs_record_and_indirect_reloc
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_record_and_indirect_reloc.py)
set_tests_properties(asmiigs_record_and_indirect_reloc PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;LINKIIGS_BIN=$<TARGET_FILE:linkiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Defect J (GSOS61-34).  `sizeA equ @end-@start` stored 0: the EQU name opened
# a new @-local scope before the operand was evaluated.  `dc.l @end-@start`
# on the previous line was 8.  Resource.a templateSize, ApTalk diac_count
# and Glib AnimPtr are the three census sites.
add_test(NAME asmiigs_local_equ
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_local_equ.py)
set_tests_properties(asmiigs_local_equ PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# First-principles step 1.  `@31 equ *` defines an @-local LABEL (it read as the
# octal literal 31 and was a bare global, so reuse was a MULTIDEF), and an EQU
# name ends the @ scope after its operand is evaluated.
add_test(NAME asmiigs_at_equ_scope
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_at_equ_scope.py)
set_tests_properties(asmiigs_at_equ_scope PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# First-principles step 2.  A bare `GOTO .label` / `AGO .label` outside a macro
# is a jump; it used to assemble the lines it was written to skip.
add_test(NAME asmiigs_open_code_goto
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_open_code_goto.py)
set_tests_properties(asmiigs_open_code_goto PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# First-principles step 3 / A3.  Blanks before the line terminator are not part
# of the line's length: `END` plus 1,280 blanks is `END` (CloseView Core.aii,
# NDA.aii).  A line whose content is too long still fails.
add_test(NAME asmiigs_trailing_blank_lines
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_trailing_blank_lines.py)
set_tests_properties(asmiigs_trailing_blank_lines PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# First-principles step 3 / A5, decision D2.  An explicit `<` is the
# direct-page selector: the operand byte is the value's low byte
# (GSOS.CDA.src: D = $BD00, `lda <gsos_dir_page,x` is `B5 00`), accepted
# without a diagnostic in every strict-emit mode.
add_test(NAME asmiigs_explicit_dp_selector
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_explicit_dp_selector.py)
set_tests_properties(asmiigs_explicit_dp_selector PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Defect B (GSOS61-31).  'won''t use' emitted the eight bytes of "wont use"
# and, under STRING PASCAL, dropped the length byte as well.  A lone DC.B
# before any STRING directive must stay raw: pass 2 used to keep the mode
# pass 1 finished in.
add_test(NAME asmiigs_doubled_quote
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_doubled_quote.py)
set_tests_properties(asmiigs_doubled_quote PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Defect K (GSOS61-35).  M16.Util2 `pushword #imm` under LONGA ON expanded
# to LDA #/PHA.  The PEA path is ("#"="#").AND.(S:LONGA).  LONGA OFF must
# stay LDA/PHA.  A memory operand and a bare pushword stay LDA/PHA and PHA.
add_test(NAME asmiigs_pushword_imm
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_pushword_imm.py)
set_tests_properties(asmiigs_pushword_imm PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# ASM-MACRO-COMPARE / ASM-MACRO-STATUS.  (2+2)=4 was a string compare, and
# 1+S:LONGI=2 stayed false after the live setting was substituted.  A quoted
# S:LONGA in the macro body must stay those characters.
add_test(NAME asmiigs_macro_arith_status
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_arith_status.py)
set_tests_properties(asmiigs_macro_arith_status PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Audit 2026-10-25.  The macro preprocessor's expression evaluator had no MOD, so
# GS.OS Stack_Cleanup (IF .. OR (n MOD 2)<>0) emitted a zero stack adjust for
# every two-byte cleanup (Loader.a, +7 bytes x 7 sites).
add_test(NAME asmiigs_macro_mod_condition
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_mod_condition.py)
set_tests_properties(asmiigs_macro_mod_condition PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Audit 2026-10-25.  00cf3e4 made IF &addr-'' THEN (pushword/pushlong's
# "operand not empty") numeric, dropping the lda of every pushword >Sym+2.
add_test(NAME asmiigs_macro_empty_test
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_empty_test.py)
set_tests_properties(asmiigs_macro_empty_test PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# badb56f left every ENTRY name in a per-file set, so a same-named plain label in another
# PROC (CDAMenu.asm: ENTRY DONE, and Done in another PROC) warned MULTIDEF.  The first
# definition in a pass is the ENTRY; a label in another PROC is that PROC's local.
add_test(NAME asmiigs_entry_name_reuse_other_proc
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_entry_name_reuse_other_proc.py)
set_tests_properties(asmiigs_entry_name_reuse_other_proc PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# GS.OS/Common/common.equ.src walk.  Apple's own MPW listing (common.equ.src.lst) gives the
# value of each of 308 equates; the unchanged source must reproduce all of them.
add_test(NAME asmiigs_gsos_common_equ_listing
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_gsos_common_equ_listing.py)
set_tests_properties(asmiigs_gsos_common_equ_listing PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;GSOS_SRC=${CMAKE_SOURCE_DIR}/external/GSOS_6.0.1_source"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# f2fc6a1 side effect, pinned late: a bare @label address word (dc.w/dc.l) is relocated, a
# label difference is not.  Fails on a8ac889 (before f2fc6a1).
add_test(NAME asmiigs_label_address_words_reloc
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_label_address_words_reloc.py)
set_tests_properties(asmiigs_label_address_words_reloc PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;DUMPIIGS_BIN=$<TARGET_FILE:dumpiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

add_test(NAME asmiigs_include_slash_rename
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_include_slash_rename.py)
set_tests_properties(asmiigs_include_slash_rename PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# External audit 2026-12-17, ledger EXT-07.  An include search path joined past
# 1023 bytes, an INCLUDE name past 255, or a name that is a directory used to be
# cut (or opened) and assembled; a decoy at the cut path was included.  Each is
# now refused with a diagnostic.  Fails 7 of 9 checks on d1fb81af.
add_test(NAME asmiigs_include_path_truncation
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_include_path_truncation.py)
set_tests_properties(asmiigs_include_path_truncation PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    LABELS "asmiigs;regression")

# GS.OS/Boot/ProBoot.src walk.  MSB ON is a source-order mode.  Pass 1 left
# the latch on, and pass 2 set the high bit on every DC.B string above the
# directive.  The test also reads the unchanged Apple file when GSOS_SRC is set.
add_test(NAME asmiigs_msb_source_order
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_msb_source_order.py)
set_tests_properties(asmiigs_msb_source_order PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")
# ASM-SYMDIFF-ABS.  A difference of two labels (lda #p8_jump_end-p8_jumper,
# ldx #@nakend-@nak-2) is an absolute constant.  The DSM-33 immediate branch
# gave it a cRELOC, so the linker added the load address to a length.  Shipped
# 6.0.1 files carry no relocation on any of 198 located differences
# (docs/internal/ASM_SYMDIFF_ABS_MEASUREMENT.md).
add_test(NAME asmiigs_symdiff_immediate_absolute
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_symdiff_immediate_absolute.py)
set_tests_properties(asmiigs_symdiff_immediate_absolute PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;LINKIIGS_BIN=$<TARGET_FILE:linkiigs>;GSOS_SRC=${CMAKE_SOURCE_DIR}/external/GSOS_6.0.1_source"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")
# ASM-SYMDIFF-ABS part 2.  DC.W getfstname-jump_table names labels in two PROCs
# (two segments here).  The assembler emits a two-label EXPR and linkiigs folds
# it to a constant wherever it knows the layout (ASM-71; the old
# ROSETTA_SYMDIFF_XSEG gate is gone).  Shipped PRODOS holds $03D4.
add_test(NAME asmiigs_symdiff_cross_proc
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_symdiff_cross_proc.py)
set_tests_properties(asmiigs_symdiff_cross_proc PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;LINKIIGS_BIN=$<TARGET_FILE:linkiigs>;GSOS_SRC=${CMAKE_SOURCE_DIR}/external/GSOS_6.0.1_source"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")
# Ledger ASM-71.  A difference whose subtracted term is an import, or a label of
# another segment, was folded to a constant that dropped one name: `dc.w Z-A1`
# with Z imported came out as Z alone.  The object now carries both names as an
# expression, and the linked image is executed at two load addresses.
# sim_runner is defined later, by the top-level CMakeLists (see linkiigs).
if(LIB65816_BUILD_TESTS)
    add_test(NAME asmiigs_symbol_difference
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_symbol_difference.py
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>)
    set_tests_properties(asmiigs_symbol_difference PROPERTIES
        LABELS "asmiigs;omf;regression;behavioral")
endif()
# Ledger ASM-72.  A data record's label that an earlier PROC IMPORTs stayed an
# import of value 0: MSDos's two FST dispatch bounds were wrong.
if(LIB65816_BUILD_TESTS)
    add_test(NAME asmiigs_data_record_import
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_data_record_import.py
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>)
    set_tests_properties(asmiigs_data_record_import PROPERTIES
        LABELS "asmiigs;omf;regression;behavioral")
endif()
# Ledger ASM-73.  Relocatable terms that cancel kept a relocation when their
# order mixed - and + (`A3-A1-A2+A4`, `A2-+A1`); an operand whose bases net
# to neither 0 nor 1 is refused; a RECORD template's `*` is an offset.
if(LIB65816_BUILD_TESTS)
    add_test(NAME asmiigs_net_reloc_sign
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_net_reloc_sign.py
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>)
    set_tests_properties(asmiigs_net_reloc_sign PROPERTIES
        LABELS "asmiigs;omf;regression;behavioral")
    # Ledger ASM-74: an EQU of several relocatable terms carries their net
    # count of bases, so `K equ A3-A1-A2; dc.w K+A1` folds and `dc.w L`
    # with `L equ A1+A2` is refused.
    add_test(NAME asmiigs_equate_net_bases
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_equate_net_bases.py
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>)
    set_tests_properties(asmiigs_equate_net_bases PROPERTIES
        LABELS "asmiigs;omf;regression;behavioral")
    # Ledger ASM-75: an imported name in a direct-page operand (direct or
    # indirect) is a ZEXPR the linker range-checks.
    add_test(NAME asmiigs_dp_import_operand
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dp_import_operand.py
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>)
    set_tests_properties(asmiigs_dp_import_operand PROPERTIES
        LABELS "asmiigs;omf;regression;behavioral")
    # Ledger ASM-76: a block move naming an import does not fail (and so
    # abort) the layout-settle walk.
    add_test(NAME asmiigs_block_move_settle_walk
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_block_move_settle_walk.py
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>)
    set_tests_properties(asmiigs_block_move_settle_walk PROPERTIES
        LABELS "asmiigs;omf;regression;behavioral")
endif()
# Defect P (GSOS61-36).  A cross-segment BRL was rewritten to JMP absolute.
# The object keeps $82 and a relocation.  The linker writes the displacement
# when both ends share a load segment, and fails the link when they do not.
add_test(NAME asmiigs_cross_segment_brl
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cross_segment_brl.py)
set_tests_properties(asmiigs_cross_segment_brl PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;LINKIIGS_BIN=$<TARGET_FILE:linkiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Defect E (GSOS61-37).  EXPORT name:equ inside a Record dropped the equate.
# The object must carry a GEQU whose value is the length.  A name that was
# not exported stays private.  The linker resolves the GEQU.
add_test(NAME asmiigs_record_export_equ
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_record_export_equ.py)
set_tests_properties(asmiigs_record_export_equ PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;DUMPIIGS_BIN=$<TARGET_FILE:dumpiigs>;LINKIIGS_BIN=$<TARGET_FILE:linkiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Defect F (GSOS61-38).  A bare label inside a template record was a public
# GEQU.  Two objects that include the template must link, and the field
# offsets must still assemble.  The opt-in that published them again,
# ROSETTA_EXPORT_RECORD_MEMBERS, was removed by ledger ASM-186.
add_test(NAME asmiigs_record_field_export
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_record_field_export.py)
set_tests_properties(asmiigs_record_field_export PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;DUMPIIGS_BIN=$<TARGET_FILE:dumpiigs>;LINKIIGS_BIN=$<TARGET_FILE:linkiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Defect G (GSOS61-39).  ENTRY is visible to every segment of one assembly
# and is not an OMF GLOBAL.  A second object may publish a PROC of the same
# name.  EXPORT stays public.  An ENTRY equate stays a GEQU.
add_test(NAME asmiigs_entry_file_scope
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_entry_file_scope.py)
set_tests_properties(asmiigs_entry_file_scope PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;DUMPIIGS_BIN=$<TARGET_FILE:dumpiigs>;LINKIIGS_BIN=$<TARGET_FILE:linkiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Defect H (GSOS61-40).  tempOrg inside an ORG'd SEG recorded patch sites
# at logical_pc - segment ORG and left the temporary PC in force after ENDP.
add_test(NAME asmiigs_org_proc_reloc
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_org_proc_reloc.py)
set_tests_properties(asmiigs_org_proc_reloc PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;DUMPIIGS_BIN=$<TARGET_FILE:dumpiigs>;LINKIIGS_BIN=$<TARGET_FILE:linkiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Defect L (GSOS61-41).  DS of a RECORD whose origin is negative reserved
# that origin as a byte count.  The span is reserved instead, and an error
# inside an include names the include.
add_test(NAME asmiigs_neg_record_ds
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_neg_record_ds.py)
set_tests_properties(asmiigs_neg_record_ds PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# ASM-77: an MPW PROC/FUNC without EXPORT is a private module (KIND $4000,
# private GLOBAL), as Apple's Applesoft.obj shows; linkiigs scopes it (LNK-26).
add_test(NAME asmiigs_mpw_proc_private
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mpw_proc_private.py
            --asmiigs $<TARGET_FILE:asmiigs>
            --linkiigs $<TARGET_FILE:linkiigs>
            --dumpiigs $<TARGET_FILE:dumpiigs>)
set_tests_properties(asmiigs_mpw_proc_private PROPERTIES
    LABELS "asmiigs;mpw-compat;regression"
    TIMEOUT 180)
# Ledger ASM-78: `name PROC ORG expr` evaluates the expression (Apple's
# APPLESOFT.aii `ROMASOFT PROC ORG ROMLOC` -> ORG $D000, as Applesoft.obj).
add_test(NAME asmiigs_mpw_proc_org_symbol
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mpw_proc_org_symbol.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_mpw_proc_org_symbol PROPERTIES
    LABELS "asmiigs;mpw-compat;regression"
    TIMEOUT 180)
# Ledger ASM-79: a backward branch that pass 1 expands is a relaxation site
# (Apple's Applesoft: BMI DATLOP +127 and BNE FCERR +126 stay 2 bytes).
add_test(NAME asmiigs_backward_branch_site
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_backward_branch_site.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_backward_branch_site PROPERTIES
    LABELS "asmiigs;regression"
    TIMEOUT 180)
# Ledger ASM-80: an EQU inside a RECORD template is a plain-name member like a
# DS member; Apple's APPLESOFT.aii then assembles to Apple's Applesoft exactly.
add_test(NAME asmiigs_record_equ_member
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_record_equ_member.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_record_equ_member PROPERTIES
    LABELS "asmiigs;mpw-compat;regression"
    TIMEOUT 180)
# Ledger ASM-82: a relocatable value below its segment's ORG is still rebased;
# Apple's Applesoft.make chain then rebuilds Apple's Applesoft byte for byte.
add_test(NAME asmiigs_reloc_below_org
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_reloc_below_org.py
            --asmiigs $<TARGET_FILE:asmiigs>
            --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_reloc_below_org PROPERTIES
    LABELS "asmiigs;linkiigs;mpw-compat;regression"
    TIMEOUT 300)
# Ledger ASM-83: a macro call's label is defined by the macro body.
add_test(NAME asmiigs_macro_label_deferred
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_label_deferred.py
            --asmiigs $<TARGET_FILE:asmiigs>
            --dumpiigs $<TARGET_FILE:dumpiigs>)
set_tests_properties(asmiigs_macro_label_deferred PROPERTIES
    LABELS "asmiigs;mpw-compat;regression"
    TIMEOUT 180)
# Ledger ASM-84: --build-json writes valid JSON (paths, quotes, Mac Roman bytes escaped).
add_test(NAME asmiigs_build_json_record
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_build_json_record.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_build_json_record PROPERTIES
    LABELS "asmiigs;regression"
    TIMEOUT 120)
# Ledger ASM-85: a macro body keeps going after a nested macro call.
add_test(NAME asmiigs_macro_reentrant
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_reentrant.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_macro_reentrant PROPERTIES
    LABELS "asmiigs;mpw-compat;regression"
    TIMEOUT 120)
# Ledger ASM-86: immediate width follows LONGA/LONGI, never REP/SEP/XCE.
add_test(NAME asmiigs_longa_wins
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_longa_wins.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_longa_wins PROPERTIES
    LABELS "asmiigs;mpw-compat;regression"
    TIMEOUT 120)
# Ledger ASM-87: an `org X,skip` guard does not move the labels before it.
# Ledger ASM-103: a PROC outside a SEG has the LOADNAME `main`, as MPW AsmIIGS writes it.
# Ledger ASM-105: --no-branch-expand keeps MPW's never-expand rule through pass 1.
add_test(NAME asmiigs_no_branch_expand
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_no_branch_expand.py
            --asmiigs $<TARGET_FILE:asmiigs>
            --linkiigs $<TARGET_FILE:linkiigs>)
set_tests_properties(asmiigs_no_branch_expand PROPERTIES
    LABELS "asmiigs;mpw-compat;regression"
    TIMEOUT 600)

# Ledger ASM-107: a macro IF comparing an identifier with a quoted string compares text.
add_test(NAME asmiigs_macro_if_quoted_ident
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_if_quoted_ident.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_macro_if_quoted_ident PROPERTIES
    LABELS "asmiigs;mpw-compat;regression"
    TIMEOUT 120)

# Ledger ASM-108: an ENTRY name that starts with `_` is a file-scope entry (menumgr.asm _320_mask).
add_test(NAME asmiigs_entry_underscore_name
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_entry_underscore_name.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_entry_underscore_name PROPERTIES
    LABELS "asmiigs;mpw-compat;regression"
    TIMEOUT 120)

# Ledger ASM-106: &SETTING reads STRING/LONGA/LONGI in force where the macro expands.
add_test(NAME asmiigs_setting_function
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_setting_function.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_setting_function PROPERTIES
    LABELS "asmiigs;mpw-compat;regression"
    TIMEOUT 120)

# Ledger ASM-104: inside a macro, SETA reads a label's value (GSFirmware FillTo).
add_test(NAME asmiigs_macro_seta_label
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_seta_label.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_macro_seta_label PROPERTIES
    LABELS "asmiigs;mpw-compat;regression"
    TIMEOUT 300)

add_test(NAME asmiigs_mpw_loadname
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mpw_loadname.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_mpw_loadname PROPERTIES
    LABELS "asmiigs;mpw-compat;regression"
    TIMEOUT 120)

add_test(NAME asmiigs_org_skip_guard
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_org_skip_guard.py
            --asmiigs $<TARGET_FILE:asmiigs>
            --dumpiigs $<TARGET_FILE:dumpiigs>)
set_tests_properties(asmiigs_org_skip_guard PROPERTIES
    LABELS "asmiigs;mpw-compat;regression"
    TIMEOUT 120)

# Ledger ASM-case-pass: a CASE directive applies from where it stands, on every pass
# (Teach's MacRez.asm: `case on` after `bne Decompress` made pass 2 miss `decompress`).
add_test(NAME asmiigs_case_per_pass
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_case_per_pass.py
)
set_tests_properties(asmiigs_case_per_pass PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;regression")

# Ledger ASM-case-object: CASE OBJECT (and OBJ) compares names without case and keeps
# their spelling (Teach's MacRez.asm: `dc.w ButtonItem` against E16.Dialog's buttonItem).
add_test(NAME asmiigs_case_object
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_case_object.py
)
set_tests_properties(asmiigs_case_object PROPERTIES
    ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
    SKIP_RETURN_CODE 77
    LABELS "asmiigs;mpw-compat;regression")

# ASM-252: MPW word operator DIV is integer division (reloc.aii `ldx #FullPages div 256`).
# Currently fails: DIV is not implemented and the left operand is passed through.
# assembler.c / expressions.c are not changed here; the fix is queued.
add_test(NAME asmiigs_mpw_div
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mpw_div.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_mpw_div PROPERTIES LABELS "asmiigs;mpw-compat;regression")

# ASM-253: UTF-8 U+2260 in `IF &mode≠''` is not treated as the empty-string
# relop, so a bare `native` skips ELSE `long`. Currently fails on the UTF-8
# omitted-&mode case; Mac Roman 0xAD, ASCII `<>`, and `native long` pass.
# macro_preproc.c is not changed here; the fix is queued.
add_test(NAME asmiigs_macro_if_utf8_ne
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_if_utf8_ne.py
            --asmiigs $<TARGET_FILE:asmiigs>)
set_tests_properties(asmiigs_macro_if_utf8_ne PROPERTIES LABELS "asmiigs;mpw-compat;regression")

# Opus 5.6 audit (v3.0.1): out-of-range DC values and operands are diagnosed.
add_test(NAME asmiigs_opus_value_ranges
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_opus_ranges.py
            --asmiigs $<TARGET_FILE:asmiigs>
            --reziigs $<TARGET_FILE:reziigs>)
set_tests_properties(asmiigs_opus_value_ranges PROPERTIES
    LABELS "asmiigs;reziigs;regression" TIMEOUT 120)
