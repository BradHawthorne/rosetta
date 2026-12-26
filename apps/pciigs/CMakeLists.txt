# pciigs - Pascal Cross-Compiler for Apple IIgs
#
# Front-end only; links against libcg (shared code generator) and lib65816.
# Generates 65816 assembly text for asmiigs.

cmake_minimum_required(VERSION 3.10)
project(pciigs VERSION 0.1.0 LANGUAGES C)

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
# pciigs executable
#==============================================================================

add_executable(pciigs
    src/main.c
    src/scanner.c
    src/types.c
    src/symbols.c
    src/parser.c
    src/sema.c
)

target_include_directories(pciigs PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/platform/include         # platform_compat.h
    ${CMAKE_SOURCE_DIR}/libs/libcg/include   # libcg headers
)

target_link_libraries(pciigs PRIVATE
    libcg
)

# Ledger P-iface.  The ORCA/MPW Pascal interface units (tools/gen_orca_p.py ->
# include/orca/*.p) built to .sym in dependency order; pciigs searches the folder after
# its -I paths (main.c, PCIIGS_UNITS overrides).
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(PCIIGS_UNIT_DIR "${CMAKE_BINARY_DIR}/apps/pciigs/orca_units")
target_compile_definitions(pciigs PRIVATE PCIIGS_SYSTEM_UNIT_DIR="${PCIIGS_UNIT_DIR}")
file(GLOB PCIIGS_ORCA_UNITS "${CMAKE_CURRENT_SOURCE_DIR}/include/orca/*.p")
add_custom_command(
    OUTPUT "${PCIIGS_UNIT_DIR}/.stamp"
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${PCIIGS_UNIT_DIR}"
    COMMAND ${Python3_EXECUTABLE} -I "${CMAKE_SOURCE_DIR}/scripts/build_orca_units.py"
            --pciigs $<TARGET_FILE:pciigs> --src "${CMAKE_CURRENT_SOURCE_DIR}/include/orca"
            --out "${PCIIGS_UNIT_DIR}"
    COMMAND ${CMAKE_COMMAND} -E touch "${PCIIGS_UNIT_DIR}/.stamp"
    DEPENDS pciigs ${PCIIGS_ORCA_UNITS} "${CMAKE_SOURCE_DIR}/scripts/build_orca_units.py"
    COMMENT "Building the ORCA/MPW Pascal interface units"
    VERBATIM
)
add_custom_target(pciigs_orca_units ALL DEPENDS "${PCIIGS_UNIT_DIR}/.stamp")

#==============================================================================
# Tests
#==============================================================================

option(BUILD_PCIIGS_TESTS "Build pciigs unit tests" ON)
if(BUILD_PCIIGS_TESTS)
    enable_testing()

    add_executable(test_pc_scanner tests/test_scanner.c src/scanner.c)
    target_include_directories(test_pc_scanner PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
    )
    add_test(NAME test_pc_scanner COMMAND test_pc_scanner)

    add_executable(test_pc_parser tests/test_parser.c
        src/scanner.c src/types.c src/symbols.c src/parser.c)
    target_include_directories(test_pc_parser PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
    )
    add_test(NAME test_pc_parser COMMAND test_pc_parser)

    add_executable(test_pc_codegen tests/test_codegen.c
        src/scanner.c src/types.c src/symbols.c src/parser.c src/sema.c)
    target_include_directories(test_pc_codegen PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
        ${CMAKE_SOURCE_DIR}/libs/libcg/include
    )
    target_link_libraries(test_pc_codegen PRIVATE libcg)
    add_test(NAME test_pc_codegen COMMAND test_pc_codegen)

    # End-to-end pipeline test (pciigs -> asmiigs -> OMF)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_e2e.py)
        message(FATAL_ERROR "Missing required test: pciigs/tests/test_e2e.py")
    endif()
    # Ledger PC-13 / RT-03.  The eight SANE built-ins had no symbol-table entry,
    # so a call kept the VOID type; and libcg called the ABI => S routines through
    # the "result in A" path, discarding a 10-byte result and leaving ~Round's
    # stack 8 bytes high.  Asserted on the EMITTED ASSEMBLY because the simulator
    # stubs bank $E1 -- see the sane_through_sim_stub xfail in the value harness.
    add_test(NAME pciigs_sane_abi
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_sane_abi.py
                --pciigs $<TARGET_FILE:pciigs>)
    set_tests_properties(pciigs_sane_abi PROPERTIES
        LABELS "pciigs;codegen;regression")

    add_test(NAME pciigs_e2e
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_e2e.py
                --pciigs $<TARGET_FILE:pciigs>
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --rt-omf ${CMAKE_BINARY_DIR}/stdlib/rt.omf
                --crt0-omf ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
    )

    # Focused regression: `ch IN ['0'..'9']` below the range must keep a FALSE
    # result on the stack (last-range lower-bound fjp must reach the false-push,
    # not skip past it to the end label).  Runs the single e2e test in isolation
    # so it fails independently if the stack-imbalance defect regresses.
    add_test(NAME pciigs_in_range_below
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_e2e.py
                --pciigs $<TARGET_FILE:pciigs>
                --asmiigs $<TARGET_FILE:asmiigs>
                --filter in_range_below
    )
endif()

# Category-E corpus gate (reference-GS/OS acceptance corpus).
# Tracks how many .p / .pii files in the GS/OS 6.0.1 source tree
# pciigs can parse end-to-end standalone.  Ratchet floor set at
# current pass count (5 of 54).
#
# The bulk of the 49 known failures are MPW/TML Pascal features
# pciigs doesn't yet parse (inline assembly blocks, unit USES with
# Mac-specific declarations, CR-only line terminators on one-line
# source files, extended set-member syntaxes).  Closing these is
# the path toward a real category-E gate.
# Generate .sym (compiled Pascal symbol files) from the APW .p
# interface units at build time.  The sym/ directory lives in the
# build tree so it doesn't pollute the source repo with derived
# artifacts.  Three compile passes resolve forward dependencies
# (Types → everything else; interface units uses each other).
file(GLOB APW_PASCAL_UNITS "${CMAKE_SOURCE_DIR}/apps/pciigs/includes/*.p")
set(PCIIGS_SYM_DIR "${CMAKE_BINARY_DIR}/apps/pciigs/sym")
file(MAKE_DIRECTORY "${PCIIGS_SYM_DIR}")

set(PCIIGS_SYM_STAMP "${PCIIGS_SYM_DIR}/.sym_stamp")
add_custom_command(
    OUTPUT "${PCIIGS_SYM_STAMP}"
    COMMAND ${CMAKE_COMMAND}
            "-DPCIIGS=$<TARGET_FILE:pciigs>"
            "-DSRC_DIR=${CMAKE_SOURCE_DIR}/apps/pciigs/includes"
            "-DSYM_DIR=${PCIIGS_SYM_DIR}"
            -P "${CMAKE_SOURCE_DIR}/apps/pciigs/cmake/build_sym.cmake"
    COMMAND ${CMAKE_COMMAND} -E touch "${PCIIGS_SYM_STAMP}"
    DEPENDS pciigs ${APW_PASCAL_UNITS}
    COMMENT "Generating pciigs .sym interface files from APW .p units"
    VERBATIM
)
add_custom_target(pciigs_sym ALL DEPENDS "${PCIIGS_SYM_STAMP}")

# Point GSOS_PASCAL_CORPUS_DIR at a local checkout of the GS/OS 6.0.1
# Pascal source tree to enable this gate; it is skipped when the
# directory is absent.
set(GSOS_PASCAL_CORPUS_DIR "${CMAKE_SOURCE_DIR}/docs/source/gsos-corpus"
    CACHE PATH "GS/OS 6.0.1 Pascal source corpus directory for the category-E gate")
if(EXISTS "${GSOS_PASCAL_CORPUS_DIR}")
    # System-include path points at the generated sym/ directory
    # (compiled from apps/pciigs/includes/*.p — canonical APW Pascal
    # interface units from APDA's APW IIgs Interfaces / P-R-GSIncludes
    # / PIIGSIncludes, Apple © 1986-91).  pciigs' -I flag is the
    # "Symbol file search path (for uses clause)", so USES Memory /
    # Types / QuickDraw in the corpus resolves against these.
    add_test(
        NAME pciigs_corpus_gsos_601
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DTOOL=$<TARGET_FILE:pciigs>
                -DCORPUS_DIR=${GSOS_PASCAL_CORPUS_DIR}
                "-DPATTERNS=*.p;*.pii"
                -DINCLUDE_ARG=-I
                "-DEXTRA_INCLUDE_DIRS=${PCIIGS_SYM_DIR}"
                "-DPREBUILD_SYM_DIR=${CMAKE_BINARY_DIR}/apps/pciigs/corpus_sym"
                -DCORPUS_MIN_PASS=36
                -DTOOL_LABEL=pciigs
                -P ${CMAKE_SOURCE_DIR}/scripts/run_generic_corpus.cmake
    )
    set_tests_properties(pciigs_corpus_gsos_601 PROPERTIES
        TIMEOUT 600
        LABELS "corpus;category-E"
    )
endif()

# Ledger PC-18.  `parse_type`'s final fallback returned `pc_type_integer()` with
# no error, so an unknown type name -- a typo, or a legal case-insensitive
# shadow -- compiled as a 2-byte integer and every field access on it read the
# frame.  Exit code 0, wrong value.  Asserts both directions: unknown names are
# refused, and forward pointer targets / same-block types / unit-imported types
# still compile, because refusing everything would pass the first half alone.
add_test(NAME pciigs_unknown_type_name
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_unknown_type_name.py
)
set_tests_properties(pciigs_unknown_type_name PROPERTIES
    ENVIRONMENT "PCIIGS_BIN=$<TARGET_FILE:pciigs>"
    SKIP_RETURN_CODE 77
    LABELS "pciigs;regression")

# Ledger P1: a .sym VAR carries its kind tag and declared type name, and the
# format is versioned (PCSYM;2): imported variables keep their types, stale or
# malformed interface files are refused with a diagnostic naming the unit.
add_test(NAME pciigs_sym_var_types
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_sym_var_types.py
)
set_tests_properties(pciigs_sym_var_types PROPERTIES
    ENVIRONMENT "PCIIGS_BIN=$<TARGET_FILE:pciigs>"
    SKIP_RETURN_CODE 77
    LABELS "pciigs;regression")

# Ledger P2: T(v) of a variable is a variable reference (storage reinterpreted),
# oracle = the same expression with v declared as T.
add_test(NAME pciigs_typecast_lvalue
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_typecast_lvalue.py
)
set_tests_properties(pciigs_typecast_lvalue PROPERTIES
    ENVIRONMENT "PCIIGS_BIN=$<TARGET_FILE:pciigs>"
    SKIP_RETURN_CODE 77
    LABELS "pciigs;regression")

# --interface-unit: APW interface-only units (bodiless routines) compile to a
# .sym instead of "interface procedure has no implementation".  Missing-library
# audit: the Pascal sources' `uses Types, Memory, QuickDraw...` units.
add_test(NAME pciigs_interface_unit
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_interface_unit.py
)
set_tests_properties(pciigs_interface_unit PROPERTIES
    ENVIRONMENT "PCIIGS_BIN=$<TARGET_FILE:pciigs>"
    SKIP_RETURN_CODE 77
    LABELS "pciigs;regression")

# A global (var/procedure/function) named like the program aliased the program
# body: both were emitted as the same label, asmiigs kept the body's, and every
# store to the variable overwrote executed code.  Found by the LOOPX-03 write
# footprint in the value harness (pc12_string_truncates).
if(Python3_EXECUTABLE)  # asmiigs is added after this directory; $<TARGET_FILE> resolves at generate time
    add_test(NAME pciigs_program_name_collision
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_program_name_collision.py
                --pciigs $<TARGET_FILE:pciigs>
                --asmiigs $<TARGET_FILE:asmiigs>)
    set_tests_properties(pciigs_program_name_collision PROPERTIES
        LABELS "pciigs;codegen;regression"
        TIMEOUT 120)
endif()

#==============================================================================
# Installation
#==============================================================================

install(TARGETS pciigs RUNTIME DESTINATION bin)

# Ledger P-iface (GSOS61-106): unit exports, packed/variant layout in .sym, uses order,
# units compiled from source, nested names, {$J+}, a type used before its declaration.
add_test(NAME pciigs_unit_link_names
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_unit_link_names.py
)
set_tests_properties(pciigs_unit_link_names PROPERTIES
    ENVIRONMENT "PCIIGS_BIN=$<TARGET_FILE:pciigs>;ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;LINKIIGS_BIN=$<TARGET_FILE:linkiigs>"
    SKIP_RETURN_CODE 77
    LABELS "pciigs;regression")

# Ledger PC-sym-tool / PC-tool-num: TOOL and PRODOS routines are toolbox and GS/OS
# calls through `uses` (.sym format 5), with the Tool Locator's (func << 8) | toolset.
add_test(NAME pciigs_sym_tool_calls
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_sym_tool_calls.py
)
set_tests_properties(pciigs_sym_tool_calls PROPERTIES
    ENVIRONMENT "PCIIGS_BIN=$<TARGET_FILE:pciigs>;ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;LINKIIGS_BIN=$<TARGET_FILE:linkiigs>"
    SKIP_RETURN_CODE 77
    LABELS "pciigs;regression")

# Ledger P-iface: the owned ORCA/MPW Pascal units are the generator's output and compile.
add_test(NAME pciigs_orca_units
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orca_units.py
)
set_tests_properties(pciigs_orca_units PROPERTIES
    ENVIRONMENT "PCIIGS_BIN=$<TARGET_FILE:pciigs>"
    SKIP_RETURN_CODE 77
    LABELS "pciigs;regression")
