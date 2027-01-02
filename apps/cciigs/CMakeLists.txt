# cciigs - C89 Cross-Compiler for Apple IIgs
#
# Front-end only; links against libcg (shared code generator) and lib65816.
# Generates 65816 assembly text for asmiigs.

cmake_minimum_required(VERSION 3.10)
project(cciigs VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Platform detection
if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    add_compile_definitions(_CRT_NONSTDC_NO_DEPRECATE)
    add_compile_options(/utf-8 /W4)
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -pedantic)
endif()

#==============================================================================
# cciigs executable
#==============================================================================

add_executable(cciigs
    src/main.c
    src/scanner.c
    src/preproc.c
    src/types.c
    src/symbols.c
    src/parser.c
    src/sema.c
)
# CC-09: the bundled headers are cciigs's system include path.
target_compile_definitions(cciigs PRIVATE
    CCIIGS_SYSTEM_INCLUDE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/include")

target_include_directories(cciigs PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/platform/include         # platform_compat.h
    ${CMAKE_SOURCE_DIR}/libs/libcg/include   # libcg headers
)

target_link_libraries(cciigs PRIVATE
    libcg
)

#==============================================================================
# Tests
#==============================================================================

option(BUILD_CCIIGS_TESTS "Build cciigs unit tests" ON)
if(BUILD_CCIIGS_TESTS)
    enable_testing()

    add_executable(test_scanner tests/test_scanner.c src/scanner.c)
    target_include_directories(test_scanner PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
    )
    add_test(NAME test_scanner COMMAND test_scanner)

    add_executable(test_preproc tests/test_preproc.c src/scanner.c src/preproc.c)
    target_include_directories(test_preproc PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
    )
    add_test(NAME test_preproc COMMAND test_preproc)

    add_executable(test_parser tests/test_parser.c
        src/scanner.c src/preproc.c src/types.c src/symbols.c src/parser.c src/sema.c)
    target_include_directories(test_parser PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
        ${CMAKE_SOURCE_DIR}/libs/libcg/include
    )
    target_link_libraries(test_parser PRIVATE libcg)
    add_test(NAME test_parser COMMAND test_parser)

    add_executable(test_codegen tests/test_codegen.c
        src/scanner.c src/preproc.c src/types.c src/symbols.c src/parser.c src/sema.c)
    target_include_directories(test_codegen PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
        ${CMAKE_SOURCE_DIR}/libs/libcg/include
    )
    target_link_libraries(test_codegen PRIVATE libcg)
    add_test(NAME test_codegen COMMAND test_codegen)

    # End-to-end pipeline test (cciigs -> asmiigs -> OMF)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_e2e.py)
        message(FATAL_ERROR "Missing required test: cciigs/tests/test_e2e.py")
    endif()
    add_test(NAME cciigs_e2e
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_e2e.py
                --cciigs $<TARGET_FILE:cciigs>
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --rt-omf ${CMAKE_BINARY_DIR}/stdlib/rt.omf
                --crt0-omf ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
    )

    # Toolbox-macro call-number regression lock (2026-06-19 audit).
    # Every stdlib/toolbox macro with an APW inline() ground-truth entry must
    # emit that exact toolbox call number. 171 were found wrong and corrected; this
    # prevents silent drift. (Macros without an APW entry are tracked separately.)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/validate_toolbox_macros.py)
        add_test(NAME validate_toolbox_macros
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/validate_toolbox_macros.py)
    endif()

    # ROS-3 known issue 12: the stdlib/toolbox call macros are generated from
    # data/sigdb.tsv (scripts/gen_toolbox_macros.py).  Byte-level check of every
    # macro's push sequence (result space, parameter order and sizes, call
    # number, destination pull), misuse errors, the named known-issue cases, and
    # that minimal_app.s, the four templates, the template host and the
    # rosetta.macros.asm umbrella assemble.
    add_test(NAME stdlib_toolbox_macros
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/scripts/test_toolbox_macros.py
                --asmiigs $<TARGET_FILE:asmiigs>)
    # ROS-3: every inline GS/OS call in stdlib/ names a real call, and the
    # GS<Name> equates and _GS<Name> wrappers match data/sigdb.tsv.
    add_test(NAME stdlib_gsos_macros
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/scripts/check_gsos_macros.py)
endif()

# Category-D corpus gate (reference-GS/OS acceptance corpus).
# Tracks how many .c files in the GS/OS 6.0.1 source tree cciigs
# can parse end-to-end standalone.  Ratchet floor currently equals
# the filtered file count — all 16 non-deprecated .c files pass.
# The 5 deprecated files (ASPCalls.c / DirectConnect.c /
# ErrorHandling.c / GSOS.c / myglobals.c in A.U.G/CtlPanel/
# DirectConnectCDEV/) open with "This source file is no longer in
# use" and are filtered out by run_generic_corpus.cmake.
# Headers (.h) are excluded — they are intended for inclusion, not
# standalone compilation.
# Point GSOS_C_CORPUS_DIR at a local checkout of the GS/OS 6.0.1 C
# source tree to enable this gate; it is skipped when the directory
# is absent.
set(GSOS_C_CORPUS_DIR "${CMAKE_SOURCE_DIR}/docs/source/gsos-corpus"
    CACHE PATH "GS/OS 6.0.1 C source corpus directory for the category-D gate")
if(EXISTS "${GSOS_C_CORPUS_DIR}")
    # System-include path points at apps/cciigs/includes/ which ships
    # the canonical APW C header set (56 headers sourced from APDA's
    # APW IIgs Interfaces, Apple © 1986-91), LF-normalized from
    # classic Mac CR line endings.  The GS/OS 6.0.1 C corpus
    # references ~23 of these headers (<GSOS.h>, <Window.h>,
    # <MiscTool.h>, ...) — without them, parses fail at first
    # unresolved toolbox declaration.
    add_test(
        NAME cciigs_corpus_gsos_601
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DTOOL=$<TARGET_FILE:cciigs>
                -DCORPUS_DIR=${GSOS_C_CORPUS_DIR}
                "-DPATTERNS=*.c"
                -DINCLUDE_ARG=-I
                "-DEXTRA_INCLUDE_DIRS=${CMAKE_SOURCE_DIR}/apps/cciigs/includes"
                -DCORPUS_MIN_PASS=16
                -DTOOL_LABEL=cciigs
                -P ${CMAKE_SOURCE_DIR}/scripts/run_generic_corpus.cmake
    )
    set_tests_properties(cciigs_corpus_gsos_601 PROPERTIES
        TIMEOUT 600
        LABELS "corpus;category-D"
    )
endif()

#==============================================================================
# Installation
#==============================================================================

install(TARGETS cciigs RUNTIME DESTINATION bin)

# Ledger CC-01: <iigs/records.h> was not self-contained (its tb* typedefs lived
# in tbox.h, and tbByte nowhere), an unknown member type was discarded silently
# taking the rest of the struct with it, and unknown-width fields added phantom
# bytes -- so every toolbox record's sizeof was wrong or zero.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND AND TARGET cciigs)
    add_test(NAME cciigs_source_locations
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_source_locations.py
                --cciigs $<TARGET_FILE:cciigs>)
    set_tests_properties(cciigs_source_locations PROPERTIES
        LABELS "cciigs;libcg;regression;debug-info" TIMEOUT 120)
    # Ledger CC-12: only literals, identifiers and asm blocks had a location,
    # so a diagnostic about an operator, statement or declaration said `:0:`.
    add_test(NAME cciigs_diagnostic_locations
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_diagnostic_locations.py
                --cciigs $<TARGET_FILE:cciigs>)
    set_tests_properties(cciigs_diagnostic_locations PROPERTIES
        LABELS "cciigs;regression;diagnostics" TIMEOUT 120)
    # Ledger CC-void-value: a void expression has no value (C99 6.3.2.2), so
    # using one -- emit() == 0, !emit(), int x = emit(), (int)emit() -- is an
    # error naming its line; discarded uses and the legal forms still compile,
    # and the legal forms plus an int-returning u_write-style compare run.
    add_test(NAME cciigs_void_value_diag
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_void_value_diag.py
                --cciigs $<TARGET_FILE:cciigs>
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_void_value_diag PROPERTIES
        LABELS "cciigs;regression;diagnostics" TIMEOUT 180)
    # Ledger CC-06 / CC-07.  `-E` set a flag nothing read, so it ran a full
    # compile; and every libcg capacity check was a bare `return;` -- the worst
    # being the peephole's fixed 4096-line buffer, which at -O1/-O2 discarded a
    # long function's tail, RTL and ENDP included, with exit 0.
    add_test(NAME cciigs_limits_and_preprocess
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_limits_and_preprocess.py
                --cciigs $<TARGET_FILE:cciigs>)
    set_tests_properties(cciigs_limits_and_preprocess PROPERTIES
        LABELS "cciigs;libcg;regression"
        TIMEOUT 300)

    # A C source's line terminator (LF, CRLF, lone CR) must not change the
    # output or the diagnostics: ORCA/C's files end their lines in CR, and the
    # whole GSOS C tree is CR-only.  The scanner only knew LF, so those files
    # compiled to an empty module with exit 0.
    add_test(NAME cciigs_line_terminators
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_line_terminators.py
                --cciigs $<TARGET_FILE:cciigs>)
    set_tests_properties(cciigs_line_terminators PROPERTIES
        LABELS "cciigs;regression" TIMEOUT 120)

    # Macro replacement and #if against the C standard's own EXAMPLEs (CC-28):
    # the text-based expander split string arguments at their commas, stopped
    # MAX(MAX(a,b),c) after two levels and dropped output past 1024 tokens,
    # and the #if evaluator read 010 as ten -- all with exit 0.
    add_test(NAME cciigs_macro_expansion
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_macro_expansion.py
                --cciigs $<TARGET_FILE:cciigs>)
    set_tests_properties(cciigs_macro_expansion PROPERTIES
        LABELS "cciigs;regression" TIMEOUT 300)

    # ORCA/C `inline(code, addr)` toolbox declarators (blocker register A4): every
    # ORCACDefs tool header; the call lowers to the toolbox frame, LDX #code / JSL addr.
    add_test(NAME cciigs_orca_inline_toolcall
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_inline_toolcall.py
                --cc $<TARGET_FILE:cciigs>)
    set_tests_properties(cciigs_orca_inline_toolcall PROPERTIES
        LABELS "cciigs;regression" TIMEOUT 120)

    # A declaration with no type specifier is int under C89 (blocker register A4f).
    add_test(NAME cciigs_implicit_int_file_scope
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_implicit_int_file_scope.py
                --cc $<TARGET_FILE:cciigs>)
    set_tests_properties(cciigs_implicit_int_file_scope PROPERTIES
        LABELS "cciigs;regression" TIMEOUT 120)

    # ORCA/C asm { ... } blocks (blocker register A4e): mini-assembler text, `;` comments,
    # operand identifiers resolved to assembly labels, dcb/dcw/dcl data.
    add_test(NAME cciigs_asm_block
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_asm_block.py
                --cc $<TARGET_FILE:cciigs> --asm $<TARGET_FILE:asmiigs>)
    set_tests_properties(cciigs_asm_block PROPERTIES
        LABELS "cciigs;regression" TIMEOUT 120)

    # The preprocessor macro table has no fixed capacity (blocker register A4b): at 1024
    # macros add_macro() failed silently and `#define NAME BODY` leaked BODY into the tokens.
    add_test(NAME cciigs_preproc_macro_capacity
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_preproc_macro_capacity.py
                --cc $<TARGET_FILE:cciigs>)
    set_tests_properties(cciigs_preproc_macro_capacity PROPERTIES
        LABELS "cciigs;regression" TIMEOUT 120)

    # A4c: the `;` after a struct/union's LAST member may be omitted (APW Quickdraw.h, ASPDefs.h).
    add_test(NAME cciigs_struct_last_member_no_semicolon
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_struct_last_member_no_semicolon.py
                --cc $<TARGET_FILE:cciigs>)
    set_tests_properties(cciigs_struct_last_member_no_semicolon PROPERTIES
        LABELS "cciigs;regression" TIMEOUT 120)
    # A4d: #include <name> falls back to the including file's directory, after the -I paths.
    add_test(NAME cciigs_include_angle_fallback
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_include_angle_fallback.py
                --cc $<TARGET_FILE:cciigs>)
    set_tests_properties(cciigs_include_angle_fallback PROPERTIES
        LABELS "cciigs;regression" TIMEOUT 120)

    add_test(NAME cciigs_record_sizes
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_record_sizes.py
                --cciigs $<TARGET_FILE:cciigs>
                --include ${CMAKE_CURRENT_SOURCE_DIR}/include)
    set_tests_properties(cciigs_record_sizes PROPERTIES
        LABELS "cciigs;headers;regression"
        TIMEOUT 120)

    # C-iface / CC-point-arg: the ORCA/C interface headers by their ORCA names
    # (<Types.h>, <Control.h> ...), generated by tools/gen_orca_c.py from the fact
    # tables, resolve with no -I; a Point by value fills two toolbox words.
    add_test(NAME cciigs_orca_headers
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_headers.py
                --cciigs $<TARGET_FILE:cciigs>
                --include ${CMAKE_CURRENT_SOURCE_DIR}/include
                --gen ${CMAKE_SOURCE_DIR}/tools/gen_orca_c.py)
    set_tests_properties(cciigs_orca_headers PROPERTIES
        LABELS "cciigs;headers;regression"
        TIMEOUT 300)
endif()
