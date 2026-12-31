cmake_minimum_required(VERSION 3.10)

project(deasmiigs
    VERSION 2.0.0
    DESCRIPTION "65816 Disassembler/Decompiler for Apple IIgs"
    LANGUAGES C
)

# =============================================================================
# Disassembler Sources
# =============================================================================

set(DEASMIIGS_SOURCES
    src/main.c              # Entry point and CLI handling
    src/disasm.c            # Disassembly engine (analysis, symbols, core logic)
    src/coverage.c          # Source-bound runtime segment coverage mappings
    src/output.c            # Output formatting (JSON, DOT, Markdown, HTML)
    src/strings.c           # String detection (Pascal, C, GS/OS)
    src/cfg.c               # Control flow graph analysis (CFG, dominators)
    src/loops.c             # Loop analysis (structure, variables, nesting)
    src/call_analysis.c     # Call site analysis (parameters, conventions)
    src/dataflow.c          # Data flow analysis (register tracking)
    src/patterns.c          # Pattern recognition (Toolbox, GS/OS, hardware)
    src/dead_code.c         # Dead code detection (unreachable code)
    src/func_analysis.c     # Function analysis (register usage, calling conventions)
    src/jump_tables.c       # Jump table resolution (dispatch patterns)
    src/stack_analysis.c    # Stack balance tracking (push/pull analysis)
    src/tail_calls.c        # Tail call detection (sibling/trampoline calls)
    src/liveness.c          # Register liveness analysis (dataflow)
    src/opt_hints.c         # Pattern-based optimization hints
    src/stack_frame.c       # Stack frame reconstruction
    src/func_signature.c    # Function signature inference
    src/const_prop.c        # Constant propagation analysis
    src/type_inference.c    # Type inference engine
    src/switch_case.c       # Switch/case detection
    src/xref.c              # Cross-reference generation
    src/expr_simplify.c     # Expression simplification
    src/stack_depth.c       # Stack depth tracking
    # src/data_type_infer.c removed - superseded by type_inference.c
    src/hw/io_patterns.c    # IIgs I/O pattern database (Phase 1)
    src/hw_context.c        # Hardware context state tracker (Phase 2)
    src/symbol_lookup.c     # Unified symbol lookup (Phase 2)
    src/toolbox_db.c        # IIgs Toolbox call database (Phase 2)
    src/gsos_db.c           # GS/OS and ProDOS call database (Phase 2)
    src/symbolic_annotate.c # Symbolic annotation engine (Phase 3)
    src/user_symbols.c      # User symbol database (Phase 3)
    src/luma_equates.c      # LUMA system equates database (Phase 4)
    src/luma_patterns.c     # LUMA pattern database (Phase 4)
    src/luma_idioms.c       # LUMA idiom recognition (Phase 4)
    src/luma_synonyms.c     # LUMA synonym database (Phase 4)
    src/pseudocode.c        # C-like pseudocode generation (Phase 6)
    src/structs.c           # Structure type management (Phase 6)
    src/project.c           # Project file management (Phase 6)
    src/validate.c          # Round-trip validation (Phase 7)
    src/inspect.c           # OMF file inspection (Phase 7)
    src/compare.c           # OMF/ASM comparison tools (Phase 7)
    src/ollama.c            # Ollama LLM client (Phase 8)
    src/ai_assist.c         # AI-assisted analysis (Phase 8)
    src/ir.c                # Intermediate representation (Phase 8)
    src/prodos8.c           # ProDOS 8 / Apple II support (Phase 8)
    src/name_inference.c    # Pattern-based function name inference (Pass 4A)
    src/export_analysis.c   # Comprehensive analysis export to JSON
    src/pcode_format.c      # UCSD Pascal .CODE file parser (Iteration 29)
    src/pcode_opcodes.c     # P-code opcode table (Iteration 29)
    src/pcode_disasm.c      # P-code bytecode disassembler (Iteration 29)
    src/pcode_analysis.c    # P-code multi-pass analysis engine (Iteration 33)
)

# Add getopt implementation for MSVC only
if(MSVC)
    list(APPEND DEASMIIGS_SOURCES ${CMAKE_SOURCE_DIR}/platform/src/getopt.c)
endif()

set(DEASMIIGS_CORE_SOURCES ${DEASMIIGS_SOURCES})
list(REMOVE_ITEM DEASMIIGS_CORE_SOURCES src/main.c)

set(DEASMIIGS_HEADERS
    include/deasmiigs.h     # Main disassembler API
)

# =============================================================================
# Build Disassembler
# =============================================================================

add_executable(deasmiigs ${DEASMIIGS_SOURCES})

target_include_directories(deasmiigs
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include  # For rosetta_version.h
)

# Link against lib65816 for opcodes, OMF, symbols, utilities
target_link_libraries(deasmiigs PRIVATE lib65816)

# HTTP client for AI-assisted decompilation (Sprint 8.1; src/ollama.c).
# Windows always uses WinHTTP, which is part of the system (ledger BLD-05).
# Linking libcurl there tied deasmiigs to whatever libcurl configure found --
# MSYS2's libcurl-4.dll and its chain of DLLs in ucrt64\bin -- so the binary
# could not start anywhere that directory was not on PATH, and each launch put
# a modal "libcurl-4.dll was not found" box on the desktop (200 of them in one
# test run, 17 Nov 2026).  Which backend got linked also depended on PATH at
# configure time, through the compile check below.  ollama.c has a complete
# WinHTTP path; elsewhere libcurl stays optional.
if(NOT WIN32)
find_package(CURL QUIET)
endif()
if(CURL_FOUND)
    # Finding headers/libraries is insufficient on hosts with several compiler
    # environments. In particular, MSVC must not consume MinGW's CRT headers
    # merely because that curl package appears on PATH. Prove the dependency
    # can compile AND link with the selected compiler before enabling it.
    include(CMakePushCheckState)
    include(CheckCSourceCompiles)
    cmake_push_check_state(RESET)
    set(CMAKE_REQUIRED_INCLUDES ${CURL_INCLUDE_DIRS})
    set(CMAKE_REQUIRED_LIBRARIES ${CURL_LIBRARIES})
    unset(ROSETTA_CURL_LINKS CACHE)
    check_c_source_compiles("#include <curl/curl.h>
        int main(void) {
            CURL *handle = curl_easy_init();
            curl_easy_cleanup(handle);
            return 0;
        }" ROSETTA_CURL_LINKS)
    cmake_pop_check_state()
    if(NOT ROSETTA_CURL_LINKS)
        message(STATUS "libcurl was found but cannot compile/link with this compiler")
        set(CURL_FOUND FALSE)
    endif()
endif()
if(CURL_FOUND)
    message(STATUS "libcurl found - AI features enabled (libcurl)")
    target_compile_definitions(deasmiigs PRIVATE HAVE_LIBCURL)
    target_include_directories(deasmiigs PRIVATE ${CURL_INCLUDE_DIRS})
    target_link_libraries(deasmiigs PRIVATE ${CURL_LIBRARIES})
elseif(WIN32)
    message(STATUS "AI features enabled (WinHTTP, ledger BLD-05)")
    target_link_libraries(deasmiigs PRIVATE winhttp)
else()
    message(STATUS "compatible libcurl unavailable - AI features disabled")
endif()

# Suppress MSVC warnings about "unsafe" CRT functions
if(MSVC)
    target_compile_definitions(deasmiigs PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# =============================================================================
# Tests
# =============================================================================

enable_testing()

# I/O Patterns test
add_executable(test_io_patterns
    tests/test_io_patterns.c
    src/hw/io_patterns.c
)

target_include_directories(test_io_patterns
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
)

target_link_libraries(test_io_patterns PRIVATE lib65816)

if(MSVC)
    target_compile_definitions(test_io_patterns PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_test(NAME test_io_patterns COMMAND test_io_patterns)

# Hardware Context test (Phase 2)
add_executable(test_hw_context
    tests/test_hw_context.c
    src/hw_context.c
    src/hw/io_patterns.c
)

target_include_directories(test_hw_context
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
)

target_link_libraries(test_hw_context PRIVATE lib65816)

if(MSVC)
    target_compile_definitions(test_hw_context PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_test(NAME test_hw_context COMMAND test_hw_context)

# Symbol Lookup test (Phase 2)
add_executable(test_symbol_lookup
    tests/test_symbol_lookup.c
    src/symbol_lookup.c
    src/toolbox_db.c
    src/gsos_db.c
    src/hw/io_patterns.c
    src/luma_equates.c
    src/luma_synonyms.c
)

target_include_directories(test_symbol_lookup
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
)

target_link_libraries(test_symbol_lookup PRIVATE lib65816)

if(MSVC)
    target_compile_definitions(test_symbol_lookup PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_test(NAME test_symbol_lookup COMMAND test_symbol_lookup)

# Symbolic Annotation test (Phase 3)
add_executable(test_symbolic_annotate
    tests/test_symbolic_annotate.c
    src/symbolic_annotate.c
    src/symbol_lookup.c
    src/toolbox_db.c
    src/gsos_db.c
    src/hw/io_patterns.c
    src/luma_equates.c
    src/luma_synonyms.c
)

target_include_directories(test_symbolic_annotate
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
)

target_link_libraries(test_symbolic_annotate PRIVATE lib65816)

if(MSVC)
    target_compile_definitions(test_symbolic_annotate PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_test(NAME test_symbolic_annotate COMMAND test_symbolic_annotate)

# User Symbols test (Phase 3)
add_executable(test_user_symbols
    tests/test_user_symbols.c
    src/user_symbols.c
)

target_include_directories(test_user_symbols
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
)

target_link_libraries(test_user_symbols PRIVATE lib65816)

if(MSVC)
    target_compile_definitions(test_user_symbols PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_test(NAME test_user_symbols COMMAND test_user_symbols)

# Loops Extended test (Phase 4)
add_executable(test_loops_extended
    tests/test_loops_extended.c
    tests/instr_cache_stub.c
    src/loops.c
    src/cfg.c
    src/dead_code.c
    src/patterns.c
    src/symbol_lookup.c
    src/toolbox_db.c
    src/gsos_db.c
    src/luma_equates.c
    src/luma_synonyms.c
    src/luma_patterns.c
    src/hw/io_patterns.c
)

target_include_directories(test_loops_extended
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
)

target_link_libraries(test_loops_extended PRIVATE lib65816)

if(MSVC)
    target_compile_definitions(test_loops_extended PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_test(NAME test_loops_extended COMMAND test_loops_extended)

# CFG back-edge classification regression (subroutine-before-caller must not
# fabricate a spurious loop from a backward EDGE_CALL)
add_executable(test_cfg_backedge
    tests/test_cfg_backedge.c
    src/cfg.c
)

target_include_directories(test_cfg_backedge
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
)

target_link_libraries(test_cfg_backedge PRIVATE lib65816)

if(MSVC)
    target_compile_definitions(test_cfg_backedge PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_test(NAME test_cfg_backedge COMMAND test_cfg_backedge)

# Stack Frame Extended test (Phase 4)
add_executable(test_stack_frame_extended
    tests/test_stack_frame_extended.c
    src/stack_frame.c
)

target_include_directories(test_stack_frame_extended
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
)

target_link_libraries(test_stack_frame_extended PRIVATE lib65816)

if(MSVC)
    target_compile_definitions(test_stack_frame_extended PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_test(NAME test_stack_frame_extended COMMAND test_stack_frame_extended)

# Output Formats test (Phase 4) - standalone test, functions copied inline
add_executable(test_output_formats
    tests/test_output_formats.c
)

target_include_directories(test_output_formats
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
)

target_link_libraries(test_output_formats PRIVATE lib65816)

if(MSVC)
    target_compile_definitions(test_output_formats PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_test(NAME test_output_formats COMMAND test_output_formats)

# Analysis Pipeline Integration test (Sprint 7)
add_executable(test_analysis_pipeline
    tests/test_analysis_pipeline.c
    tests/instr_cache_stub.c
    src/jump_tables.c
    src/tail_calls.c
    src/call_analysis.c
    src/func_analysis.c
    src/stack_frame.c
    src/stack_analysis.c
    src/liveness.c
    src/patterns.c
    src/symbol_lookup.c
    src/toolbox_db.c
    src/gsos_db.c
    src/hw/io_patterns.c
    src/luma_equates.c
    src/luma_synonyms.c
    src/luma_patterns.c
    src/luma_idioms.c
)

target_include_directories(test_analysis_pipeline
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
)

target_link_libraries(test_analysis_pipeline PRIVATE lib65816)

if(MSVC)
    target_compile_definitions(test_analysis_pipeline PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_test(NAME test_analysis_pipeline COMMAND test_analysis_pipeline)

# Name Inference test (Pass 4A)
add_executable(test_name_inference
    tests/test_name_inference.c
    src/name_inference.c
    src/xref.c
    src/prodos8.c
    src/symbol_lookup.c
    src/toolbox_db.c
    src/gsos_db.c
    src/hw/io_patterns.c
    src/luma_equates.c
    src/luma_synonyms.c
)

target_include_directories(test_name_inference
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
)

target_link_libraries(test_name_inference PRIVATE lib65816)

if(MSVC)
    target_compile_definitions(test_name_inference PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_test(NAME test_name_inference COMMAND test_name_inference)

# Export analysis JSON test (confidence + variables)
add_executable(test_export_analysis_json
    tests/test_export_analysis_json.c
    src/export_analysis.c
    src/hw/io_patterns.c
    # Ledger DSM-09.  Until the `analyses` section existed, this target did
    # not need these four files at all -- which is the clearest measure of
    # how thoroughly their query accessors had no consumer: an executable
    # built around export_analysis.c linked without a single reference to
    # constant propagation, type inference, switch detection or stack depth.
    src/const_prop.c
    src/type_inference.c
    src/switch_case.c
    src/stack_depth.c
)

target_include_directories(test_export_analysis_json
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
)

target_link_libraries(test_export_analysis_json PRIVATE lib65816)

if(MSVC)
    target_compile_definitions(test_export_analysis_json PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_test(NAME test_export_analysis_json COMMAND test_export_analysis_json)

# CIDAR recovery mechanics regression (reloc/interseg heuristic targets)
add_executable(test_cidar_recovery
    tests/test_cidar_recovery.c
    ${DEASMIIGS_CORE_SOURCES}
)

target_include_directories(test_cidar_recovery
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
)

target_link_libraries(test_cidar_recovery PRIVATE lib65816)

if(CURL_FOUND)
    target_compile_definitions(test_cidar_recovery PRIVATE HAVE_LIBCURL)
    target_include_directories(test_cidar_recovery PRIVATE ${CURL_INCLUDE_DIRS})
    target_link_libraries(test_cidar_recovery PRIVATE ${CURL_LIBRARIES})
elseif(WIN32)
    target_link_libraries(test_cidar_recovery PRIVATE winhttp)
endif()

if(MSVC)
    target_compile_definitions(test_cidar_recovery PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_test(NAME test_cidar_recovery COMMAND test_cidar_recovery)

# External audit 2026-12-17 (ledger EXT-04): no read past the end of the input.
# The image is placed against an unreadable guard page, so an operand read past
# its end faults in any build (Release included), not only under ASan.
add_executable(test_operand_at_end
    tests/test_operand_at_end.c
    ${DEASMIIGS_CORE_SOURCES}
)
target_include_directories(test_operand_at_end
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
)
target_link_libraries(test_operand_at_end PRIVATE lib65816)
if(CURL_FOUND)
    target_compile_definitions(test_operand_at_end PRIVATE HAVE_LIBCURL)
    target_include_directories(test_operand_at_end PRIVATE ${CURL_INCLUDE_DIRS})
    target_link_libraries(test_operand_at_end PRIVATE ${CURL_LIBRARIES})
elseif(WIN32)
    target_link_libraries(test_operand_at_end PRIVATE winhttp)
endif()
if(MSVC)
    target_compile_definitions(test_operand_at_end PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME deasmiigs_operand_at_end COMMAND test_operand_at_end)
set_tests_properties(deasmiigs_operand_at_end PROPERTIES
    LABELS "deasmiigs;regression" TIMEOUT 600)

# CIDAR end-to-end regression test (strict pass/fail)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cidar_regression.py)
    message(FATAL_ERROR "Missing required test: deasmiigs/tests/test_cidar_regression.py")
endif()
add_test(NAME test_cidar_regression
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cidar_regression.py
            --deasmiigs $<TARGET_FILE:deasmiigs>
            --asmiigs $<TARGET_FILE:asmiigs>
)

# Ledger INT-12/13/14: the --coverage contract.
#
# `--coverage` ingests an execution bitmap from a gssquared run.  Nothing
# exercised it, and an audit "verified" its contract with an all-zero bitmap --
# an experiment whose passing observation is identical to the feature being
# inert.  This test asserts in BOTH directions: evidence must change the
# recovered source in a named way, absence must change nothing, a proven byte
# must never be re-marked as data, and every malformed bitmap must be reported.
# It generates its own 64-byte fixture, so it needs no emulator and cannot
# drift from the assertions that describe it.
add_test(NAME test_coverage_contract
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_coverage_contract.py
            --deasmiigs $<TARGET_FILE:deasmiigs>
)
set_tests_properties(test_coverage_contract PROPERTIES
    LABELS "deasmiigs;cidar;coverage;regression"
    TIMEOUT 120)

# CIDAR-TUNE-006 regression: .dproj schema validity.  Gracefully
# skips when the testrom shipped fixture isn't in the checkout;
# fails hard if the schema is malformed or regresses (e.g. spurious
# caller=0 edges, missing call_graph, JSON parse errors).
add_test(NAME test_dproj_format
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dproj_format.py
            --deasmiigs $<TARGET_FILE:deasmiigs>
            --fixture ${CMAKE_BINARY_DIR}/gsos_acceptance/testrom/testrom_shipped.bin
)

# Ledger DSM-09.  `dataflow_state_t.valid` meant both "slot taken" and "slot
# holds a computed state", and `get_dataflow_state` sets it on ALLOCATION -- so
# the propagation's first-arrival branch never ran and every successor merged a
# blank unknown over the real out-state.  The analysis computed correct states
# and discarded all of them; `output.c`'s effective-address annotation looked
# dead because the data it asked for was never there.
add_test(NAME deasmiigs_dataflow_propagation
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dataflow_propagation.py
            --deasmiigs $<TARGET_FILE:deasmiigs>
)
set_tests_properties(deasmiigs_dataflow_propagation PROPERTIES
    LABELS "deasmiigs;cidar;regression")

# Ledger DSM-09.  Four analysis passes ran on every disassembly, printed a
# report, and had their results destroyed -- every query accessor
# (constprop_get_value, type_infer_get, switch_is_case_target, the three
# _get_stats, ...) had no caller outside its own file.  They now emit through
# `--export-analysis`, which is what gives them one.
add_test(NAME deasmiigs_analysis_export
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_analysis_export.py
            --deasmiigs $<TARGET_FILE:deasmiigs>
)
set_tests_properties(deasmiigs_analysis_export PROPERTIES
    LABELS "deasmiigs;cidar;regression")

# Ledger DSM-10.  Liveness had no CFG (predecessors were array adjacency), it
# seeded live_out = A|X|Y at the exit and then READ THAT BACK as both params
# and returns, and its use table omitted every ALU read of A -- CMP was in
# neither table.  A loop that never mentions Y reported params(Y), and every
# function reported returning A, X and Y.
add_test(NAME deasmiigs_liveness_signature
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_liveness_signature.py
            --deasmiigs $<TARGET_FILE:deasmiigs>
)
set_tests_properties(deasmiigs_liveness_signature PROPERTIES
    LABELS "deasmiigs;cidar;regression")

# Ledger DSM-09.  `refine_loop_structure` classified loops from
# `loop->branch_opcode`, a field NOTHING ever assigned, and then overwrote the
# correct `LOOP_INFINITE` that cfg.c had set from the edge type.  Every
# non-counted loop reported `while`, so `NOP / BRA *-1` was a while loop and
# the one shape that came out right was right by accident.
add_test(NAME deasmiigs_loop_classification
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_loop_classification.py
            --deasmiigs $<TARGET_FILE:deasmiigs>
)
set_tests_properties(deasmiigs_loop_classification PROPERTIES
    LABELS "deasmiigs;cidar;regression")

# =============================================================================
# Label uniqueness (ledger DSM-11).  Name inference used to stop deduplicating
# at `_99` and then emit the still-taken name; asmiigs reports the resulting
# MULTIDEF as a warning and exits 0, so the corrupted rebuild assembled cleanly.
# The fixture drives the dedup path 199 times, twice past the old bound.
# =============================================================================
# =============================================================================
# Deep flow graphs (ledger DSM-06).  12,000 nested branches used to overflow the
# stack: exit 127, a zero-byte .s and no message.  The ratio assertion is what
# distinguishes the fix (defer and drain) from a depth cap that gives up.
# =============================================================================
# Ledger DSM-18 / DSM-19.  A .dproj round trip was lossy and produced invalid
# JSON: the field loop stepped over the closing brace and swallowed the next
# annotations (three loaded as one), `address` was read with the JSON *string*
# parser so a bare number became 0, `original_name`/`type_hint` were written and
# never read, and the writer emitted raw control characters while the decoder
# mangled \uXXXX escapes.
add_test(NAME deasmiigs_dproj_roundtrip
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dproj_roundtrip.py
            --deasmiigs $<TARGET_FILE:deasmiigs>
)
set_tests_properties(deasmiigs_dproj_roundtrip PROPERTIES
    LABELS "deasmiigs;cidar;regression")

add_test(NAME deasmiigs_toolbox_selector_names
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_toolbox_selector_names.py
            --deasmiigs $<TARGET_FILE:deasmiigs>
            --sigdb ${CMAKE_SOURCE_DIR}/data/sigdb.tsv
)
set_tests_properties(deasmiigs_toolbox_selector_names PROPERTIES
    LABELS "deasmiigs;cidar;regression")

add_test(NAME deasmiigs_deep_flow
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_deep_flow.py
            --deasmiigs $<TARGET_FILE:deasmiigs>
)
set_tests_properties(deasmiigs_deep_flow PROPERTIES
    LABELS "deasmiigs;cidar;regression")

add_test(NAME deasmiigs_label_uniqueness
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_label_uniqueness.py
            --deasmiigs $<TARGET_FILE:deasmiigs>
)
set_tests_properties(deasmiigs_label_uniqueness PROPERTIES
    LABELS "deasmiigs;cidar;regression")

# LOOPX-04.  A linkiigs `--load-file` image stores each cINTERSEG field already
# resolved (the target's link-time address), not the record's unshifted offset
# an object stores, so the DSM-49/50/81 "stored value equals the target" guard
# declined every site and deasmiigs emitted literals: the relinked FIRST had no
# relocation records, exit 0.  Only `--coverage` hid it.  Builds the two-segment
# load file in-test, decompiles WITHOUT coverage, relinks, and compares the
# relocation set (kind, size, shift, target) and the image bytes; a planted
# lost `&SEGREF` must be detected.  ($<TARGET_FILE> resolves at generate time,
# so dumpiigs being added after this directory is fine.)
add_test(NAME deasmiigs_interseg_nocov
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_interseg_nocov.py
            --asmiigs $<TARGET_FILE:asmiigs>
            --linkiigs $<TARGET_FILE:linkiigs>
            --deasmiigs $<TARGET_FILE:deasmiigs>
            --dumpiigs $<TARGET_FILE:dumpiigs>
            --work ${CMAKE_CURRENT_BINARY_DIR}/interseg_nocov
)
set_tests_properties(deasmiigs_interseg_nocov PROPERTIES
    LABELS "deasmiigs;round-trip;regression"
    TIMEOUT 180)

# Ledger DSM-139.  A SUPER INTERSEG1-12 site (3-byte field holding offset and
# segment number) decompiles to `&SEGREF` without coverage, and relinks
# byte-identical.
add_test(NAME deasmiigs_super_interseg3_nocov
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_super_interseg3_nocov.py
            --asmiigs $<TARGET_FILE:asmiigs>
            --linkiigs $<TARGET_FILE:linkiigs>
            --deasmiigs $<TARGET_FILE:deasmiigs>
)
set_tests_properties(deasmiigs_super_interseg3_nocov PROPERTIES
    LABELS "deasmiigs;round-trip;regression"
    TIMEOUT 180)

# Audit 2026-10-24.  GSOS61-36 made a cross-segment BRL stay a BRL with a
# cINTERSEG on its operand; deasmiigs printed `brl *+3`/a local label and the
# reassembly lost the record (reloc_fidelity 16900/0 -> 16652/249 missing).
add_test(NAME deasmiigs_brl_interseg
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_brl_interseg.py
            --asmiigs $<TARGET_FILE:asmiigs>
            --deasmiigs $<TARGET_FILE:deasmiigs>
            --dumpiigs $<TARGET_FILE:dumpiigs>
)
set_tests_properties(deasmiigs_brl_interseg PROPERTIES
    LABELS "deasmiigs;round-trip;regression"
    TIMEOUT 120)

# Ledger DSM-140.  A cross-segment Bcc (origin-1 RELEXPR) left in a data run
# lost its record, and a PROC name declared in another case was defined twice
# (ListMgr listmgr, deasmiigs_linked_roundtrip 73 of 74).
# ROS-3: the DSM-59 suppressed-name list is freed (omf_reader_fuzz saw the
# LeakSanitizer report as a HANG under ASan).
add_test(NAME deasmiigs_suppress_leak
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_suppress_leak.py
            --deasmiigs $<TARGET_FILE:deasmiigs>)
set_tests_properties(deasmiigs_suppress_leak PROPERTIES
    LABELS "deasmiigs;sanitizer;regression" TIMEOUT 150)

add_test(NAME deasmiigs_bcc_relexpr
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_bcc_relexpr.py
            --asmiigs $<TARGET_FILE:asmiigs>
            --deasmiigs $<TARGET_FILE:deasmiigs>
            --linkiigs $<TARGET_FILE:linkiigs>
)
set_tests_properties(deasmiigs_bcc_relexpr PROPERTIES
    LABELS "deasmiigs;round-trip;regression"
    TIMEOUT 120)

# GSOS61-36 follow-up.  A cross-segment BRL whose record sits one stride in front
# of a tag/pointer table was read as the table's first entry and demoted to data
# (87 reloc_fidelity sites).
add_test(NAME deasmiigs_brl_interseg_table
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_brl_interseg_table.py
            --asmiigs $<TARGET_FILE:asmiigs>
            --deasmiigs $<TARGET_FILE:deasmiigs>
            --dumpiigs $<TARGET_FILE:dumpiigs>
)
set_tests_properties(deasmiigs_brl_interseg_table PROPERTIES
    LABELS "deasmiigs;round-trip;regression"
    TIMEOUT 120)

# Audit 2026-10-25.  The last reloc_fidelity MISSING site (IW Draftprocs+0x81): an
# address-table candidate swallowed the opcode of a BIT whose operand is a record.
add_test(NAME deasmiigs_table_unrelocated_entry
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_table_unrelocated_entry.py
            --asmiigs $<TARGET_FILE:asmiigs>
            --deasmiigs $<TARGET_FILE:deasmiigs>
            --dumpiigs $<TARGET_FILE:dumpiigs>
)
set_tests_properties(deasmiigs_table_unrelocated_entry PROPERTIES
    LABELS "deasmiigs;round-trip;regression"
    TIMEOUT 120)

# GSOS61-39 follow-up.  pea AnRTL-1<<8 (Tool Locator Dispatch) lost its cRELOC
# once ENTRY stopped being a GLOBAL and the rotated label had no name.
add_test(NAME deasmiigs_pea_rotate_unnamed
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_pea_rotate_unnamed.py
            --asmiigs $<TARGET_FILE:asmiigs>
            --deasmiigs $<TARGET_FILE:deasmiigs>
            --dumpiigs $<TARGET_FILE:dumpiigs>
)
set_tests_properties(deasmiigs_pea_rotate_unnamed PROPERTIES
    LABELS "deasmiigs;round-trip;regression"
    TIMEOUT 120)

# Ledger DSM-97: --validate scratch files are private to the process.
add_test(NAME deasmiigs_validate_temp_unique
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_validate_temp_unique.py
            --asmiigs $<TARGET_FILE:asmiigs>
            --deasmiigs $<TARGET_FILE:deasmiigs>
)
set_tests_properties(deasmiigs_validate_temp_unique PROPERTIES
    LABELS "deasmiigs;regression"
    TIMEOUT 120)

# =============================================================================
# Installation
# =============================================================================

install(TARGETS deasmiigs
    RUNTIME DESTINATION bin
)

# Opus 5.6 audit (v3.0.1): raw binaries keep low-address operands.
if(Python3_Interpreter_FOUND OR Python3_EXECUTABLE)
    add_test(NAME deasmiigs_opus_raw_low_address
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_opus_deasm_raw.py
                --deasmiigs $<TARGET_FILE:deasmiigs>
                --asmiigs $<TARGET_FILE:asmiigs>)
    set_tests_properties(deasmiigs_opus_raw_low_address PROPERTIES
        LABELS "deasmiigs;regression" TIMEOUT 300)
endif()
