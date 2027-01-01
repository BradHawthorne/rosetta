cmake_minimum_required(VERSION 3.16)

project(Rosetta
    VERSION 3.2.2
    DESCRIPTION "Apple IIgs Cross-Development Toolchain"
    LANGUAGES C CXX
)

# Use C11 standard
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Build type defaults to Release for single-config generators
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Compiler warnings
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
    # Enable GNU extensions for getopt_long on Linux/macOS
    add_compile_definitions(_GNU_SOURCE)
elseif(MSVC)
    add_compile_options(/W4)
endif()

# =============================================================================
# Build Optimization (Iteration 46)
# =============================================================================

# Release build optimizations
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options($<$<CONFIG:Release>:-O3> $<$<CONFIG:RelWithDebInfo>:-O3>)

    # Enable Link-Time Optimization (LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT LTO_SUPPORTED OUTPUT LTO_ERROR)
    if(LTO_SUPPORTED)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELWITHDEBINFO TRUE)
        message(STATUS "LTO enabled for Release builds")
    else()
        message(STATUS "LTO not supported: ${LTO_ERROR}")
    endif()

    # CPU-specific optimizations (optional, user can override)
    option(ROSETTA_NATIVE_ARCH "Enable -march=native for local optimization" OFF)
    if(ROSETTA_NATIVE_ARCH)
        add_compile_options(-march=native)
        message(STATUS "Native architecture optimizations enabled")
    endif()

    # Additional performance flags.
    # NOTE: -ffast-math is deliberately NOT used. This toolchain must be
    # deterministic and byte-exact across build configs; -ffast-math permits
    # reassociation and breaks NaN/Inf handling, risking Debug/Release output
    # divergence in any host float path (SANE constant folding, value parsing).
    add_compile_options($<$<CONFIG:Release>:-fomit-frame-pointer> $<$<CONFIG:RelWithDebInfo>:-fomit-frame-pointer>)

elseif(MSVC)
    # MSVC Release optimizations
    add_compile_options($<$<CONFIG:Release>:/O2> $<$<CONFIG:Release>:/Oi> $<$<CONFIG:Release>:/Ot> $<$<CONFIG:Release>:/GL>)
    add_compile_options($<$<CONFIG:RelWithDebInfo>:/O2> $<$<CONFIG:RelWithDebInfo>:/Oi> $<$<CONFIG:RelWithDebInfo>:/Ot> $<$<CONFIG:RelWithDebInfo>:/GL>)
    set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} /LTCG")
    set(CMAKE_SHARED_LINKER_FLAGS_RELEASE "${CMAKE_SHARED_LINKER_FLAGS_RELEASE} /LTCG")
    set(CMAKE_STATIC_LINKER_FLAGS_RELEASE "${CMAKE_STATIC_LINKER_FLAGS_RELEASE} /LTCG")
    set(CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO} /LTCG")
    set(CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO} /LTCG")
    set(CMAKE_STATIC_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_STATIC_LINKER_FLAGS_RELWITHDEBINFO} /LTCG")
    # MSVC reserves a 1 MB stack by default; Linux and macOS give 8 MB.
    # asmiigs recurses through nested macro expansion and deasmiigs through
    # nested control flow, so on MSVC a self-recursive macro died with a
    # stack overflow (0xC00000FD) before printing its diagnostic
    # (asmiigs_fail_loud), and deasmiigs_deep_flow overflowed in Debug.
    # Reserve the same 8 MB the other hosts have.
    add_link_options(/STACK:8388608)
endif()

# Debug build flags
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options($<$<CONFIG:Debug>:-g3> $<$<CONFIG:Debug>:-O0>)
    # Enable sanitizers in Debug mode (optional)
    option(ROSETTA_SANITIZE "Enable AddressSanitizer and UBSan" OFF)
    if(ROSETTA_SANITIZE)
        add_compile_options($<$<CONFIG:Debug>:-fsanitize=address,undefined>)
        add_link_options($<$<CONFIG:Debug>:-fsanitize=address,undefined>)
        message(STATUS "Sanitizers enabled for Debug builds")
    endif()
elseif(MSVC)
    add_compile_options($<$<CONFIG:Debug>:/Od> $<$<CONFIG:Debug>:/Zi>)
endif()

# Strip symbols in Release for smaller binaries
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        add_link_options(-s)
    endif()
endif()

# Global include directory for shared headers
include_directories(${CMAKE_SOURCE_DIR}/platform/include)

# ROS-3: every tool's --version names the git commit it was built from.  The
# header is written at configure time (so it exists before any compile) and
# refreshed on every build by rosetta_build_commit; it changes only when the
# commit does.  -DROSETTA_GIT_COMMIT=<hash> names it for a tree with no .git.
set(ROSETTA_GIT_COMMIT "" CACHE STRING "git commit to report in --version (default: ask git)")
set(ROSETTA_BUILD_COMMIT_H ${CMAKE_BINARY_DIR}/generated/rosetta_build_commit.h)
execute_process(COMMAND ${CMAKE_COMMAND} -DSRC_DIR=${CMAKE_SOURCE_DIR}
                        -DOUT=${ROSETTA_BUILD_COMMIT_H} -DOVERRIDE=${ROSETTA_GIT_COMMIT}
                        -P ${CMAKE_SOURCE_DIR}/scripts/gen_build_commit.cmake)
add_custom_target(rosetta_build_commit ALL
    COMMAND ${CMAKE_COMMAND} -DSRC_DIR=${CMAKE_SOURCE_DIR}
            -DOUT=${ROSETTA_BUILD_COMMIT_H} -DOVERRIDE=${ROSETTA_GIT_COMMIT}
            -P ${CMAKE_SOURCE_DIR}/scripts/gen_build_commit.cmake
    BYPRODUCTS ${ROSETTA_BUILD_COMMIT_H}
    COMMENT "Recording the git commit for --version"
    VERBATIM)
include_directories(${CMAKE_BINARY_DIR}/generated)

# =============================================================================
# Testing
# =============================================================================

enable_testing()

# Ledger TST-24: a test must fail, not put a modal error box on the desktop.
# A plain `ctest` starts each test with Windows' default error mode (CMake's
# interactive debug mode; the Kitware build passes CREATE_DEFAULT_ERROR_MODE,
# measured 17 Nov 2026), and everything the test starts inherits it, so a DLL
# the loader cannot find or a crash raised a box and the test waited for a
# click.  rosetta_testlaunch (platform/src/testlaunch.c) sets the no-dialog
# mode and runs the test command unchanged; the test's whole process tree
# inherits that mode.  Tests whose COMMAND is a target get it through
# CMAKE_TEST_LAUNCHER; every other add_test names ${ROSETTA_TEST_WRAP} first,
# which is empty off Windows.  platform/tests/test_test_launcher.py checks both in the
# generated CTestTestfile.cmake files, so a new test cannot leave it out.
if(WIN32)
    add_executable(rosetta_testlaunch platform/src/testlaunch.c)
    # Fixture for platform_test_launcher: an executable whose DLL is built into
    # a directory of its own, so the test can make the loader fail on purpose.
    add_library(rosetta_testlaunch_fixture_dll SHARED platform/tests/testlaunch_fixture_dll.c)
    set_target_properties(rosetta_testlaunch_fixture_dll PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/testlaunch_fixture_dll")
    add_executable(rosetta_testlaunch_fixture platform/tests/testlaunch_fixture.c)
    target_link_libraries(rosetta_testlaunch_fixture PRIVATE rosetta_testlaunch_fixture_dll)
    set(ROSETTA_TEST_WRAP "$<TARGET_FILE:rosetta_testlaunch>")
    set(CMAKE_TEST_LAUNCHER "${ROSETTA_TEST_WRAP}")
else()
    set(ROSETTA_TEST_WRAP "")
endif()

# Ledger LOOPX-01 part D: a machine that HAS the GSSquared oracle says so at
# configure time.  Every gssquared-labelled test then runs with
# ROSETTA_REQUIRE_GSSQUARED=1 (a missing oracle FAILS instead of skipping), and
# their names go to oracle_machine_tests.txt for
# `check_ctest_coverage.py --oracle-tests`, which rejects a log where any of
# them skipped or did not run.  A cache option rather than a CMakePresets.json:
# the tree has no presets, the setting belongs to a machine rather than a
# build flavour, and an option is visible in every configure summary.
option(ROSETTA_ORACLE_MACHINE "This machine has GSSquared: gssquared tests may not skip" OFF)
set(ROSETTA_ORACLE_TESTS_FILE "${CMAKE_BINARY_DIR}/oracle_machine_tests.txt")
file(WRITE "${ROSETTA_ORACLE_TESTS_FILE}" "")
# Call at the END of each directory that registers gssquared tests: test
# properties can only be set from the directory that created the test.
function(rosetta_apply_oracle_machine)
    if(NOT ROSETTA_ORACLE_MACHINE)
        return()
    endif()
    get_property(_tests DIRECTORY PROPERTY TESTS)
    foreach(_t IN LISTS _tests)
        get_test_property(${_t} LABELS _labels)
        if(_labels AND "gssquared" IN_LIST _labels)
            set_property(TEST ${_t} APPEND PROPERTY ENVIRONMENT "ROSETTA_REQUIRE_GSSQUARED=1")
            file(APPEND "${ROSETTA_ORACLE_TESTS_FILE}" "${_t}\n")
        endif()
    endforeach()
endfunction()

# Exercise the MSVC argument parser on every host; system getopt otherwise
# hides Windows-only CLI failures from the GCC/Clang test lanes.
add_executable(test_getopt_compat
    platform/tests/test_getopt_compat.c platform/src/getopt.c)
target_compile_definitions(test_getopt_compat PRIVATE ROSETTA_BUNDLED_GETOPT=1)
add_test(NAME platform_getopt_compat COMMAND test_getopt_compat)
set_tests_properties(platform_getopt_compat PROPERTIES
    LABELS "platform;cli;regression" TIMEOUT 30)

# =============================================================================
# ARCHITECTURE: All tools depend on lib65816 (single source of truth)
#
#                    ┌──────────────────────────────────┐
#                    │            lib65816              │
#                    │  • opcodes   (CPU instructions)  │
#                    │  • omf       (OMF read/write)    │
#                    │  • symbols   (symbol table)      │
#                    │  • util      (common utilities)  │
#                    └──────────────────────────────────┘
#                                    ▲
#                    ┌───────────────┼───────────────┐
#                    │               │               │
#                    │    ┌─────────────────────┐    │
#                    │    │       liblink       │    │
#                    │    │  • archive (libs)   │    │
#                    │    │  • address assign   │    │
#                    │    │  • relocation       │    │
#                    │    │  • expressload      │    │
#                    │    │  • tool writer      │    │
#                    │    └─────────────────────┘    │
#                    │               ▲               │
#                    │               │               │
#             ┌──────┴──────┐ ┌──────┴──────┐ ┌──────┴──────┐
#             │   asmiigs   │ │  linkiigs   │ │  deasmiigs  │
#             └─────────────┘ └─────────────┘ └─────────────┘
#
# =============================================================================

# Build shared library first (all tools depend on it)
add_subdirectory(libs/lib65816)

# Build liblink (linker support library, depends on lib65816)
add_subdirectory(libs/liblink)

# Build libcg (code generator library for cciigs/pciigs compilers)
add_subdirectory(libs/libcg)

# Build compilers (link against libcg)
add_subdirectory(apps/cciigs)
add_subdirectory(apps/pciigs)

# Build tools (each links against lib65816 and/or liblink)
add_subdirectory(apps/asmiigs)
add_subdirectory(apps/linkiigs)
add_subdirectory(apps/deasmiigs)
add_subdirectory(apps/dumpiigs)
add_subdirectory(apps/reziigs)
add_subdirectory(apps/lspiigs)
add_subdirectory(libs/libdisk)
add_subdirectory(apps/diskiigs)
add_subdirectory(apps/runiigs)
add_subdirectory(apps/rosetta-cli)
# pkgiigs and testiigs are not built by default: aspirational tools whose
# jobs are covered by ad-hoc workflows + CTest, respectively.
# romiigs is a Python/PySide6 app (no compiled target); its CMakeLists registers
# the pytest suite as ctest gates (romiigs_core fast, romiigs_gui slow).
add_subdirectory(apps/romiigs)
add_subdirectory(apps/fesextract)
foreach(_rbc_tool asmiigs linkiigs deasmiigs cciigs pciigs reziigs diskiigs
                 dumpiigs fesextract lspiigs runiigs rosetta)
    if(TARGET ${_rbc_tool})
        add_dependencies(${_rbc_tool} rosetta_build_commit)
    endif()
endforeach()

# =============================================================================
# Runtime Library (assembled by asmiigs for cciigs/pciigs)
# =============================================================================

file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/stdlib)

add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/stdlib/rt.omf
    COMMAND $<TARGET_FILE:asmiigs>
            ${CMAKE_SOURCE_DIR}/stdlib/runtime/rt.s
            -o ${CMAKE_BINARY_DIR}/stdlib/rt.omf
    # rt.s COPYs the shared runtime and the SANE float layer (GSNUX_R0 section 7),
    # so it rebuilds when any of the four sources changes.
    DEPENDS asmiigs ${CMAKE_SOURCE_DIR}/stdlib/runtime/rt.s
            ${CMAKE_SOURCE_DIR}/stdlib/runtime/rt_core1.s
            ${CMAKE_SOURCE_DIR}/stdlib/runtime/rt_sane.s
            ${CMAKE_SOURCE_DIR}/stdlib/runtime/rt_core2.s
    COMMENT "Assembling runtime library (rt.s)"
)

add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
    COMMAND $<TARGET_FILE:asmiigs>
            ${CMAKE_SOURCE_DIR}/stdlib/runtime/crt0.s
            -o ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
    DEPENDS asmiigs ${CMAKE_SOURCE_DIR}/stdlib/runtime/crt0.s
    COMMENT "Assembling CRT startup (crt0.s)"
)

add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/stdlib/rt_fixed.omf
    COMMAND $<TARGET_FILE:asmiigs>
            ${CMAKE_SOURCE_DIR}/stdlib/runtime/rt_fixed.s
            -o ${CMAKE_BINARY_DIR}/stdlib/rt_fixed.omf
    # rt_fixed.s COPYs the shared runtime around its float layer, so the fixed
    # runtime is self-contained (a true drop-in for rt.omf).
    DEPENDS asmiigs ${CMAKE_SOURCE_DIR}/stdlib/runtime/rt_fixed.s
            ${CMAKE_SOURCE_DIR}/stdlib/runtime/rt_core1.s
            ${CMAKE_SOURCE_DIR}/stdlib/runtime/rt_core2.s
    COMMENT "Assembling fixed-point runtime library (rt_fixed.s)"
)

add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/stdlib/resource_glue.omf
    COMMAND $<TARGET_FILE:asmiigs>
            ${CMAKE_SOURCE_DIR}/stdlib/toolbox/resource_glue.s
            -o ${CMAKE_BINARY_DIR}/stdlib/resource_glue.omf
    DEPENDS asmiigs ${CMAKE_SOURCE_DIR}/stdlib/toolbox/resource_glue.s
    COMMENT "Assembling C-callable Resource Manager glue (resource_glue.s)"
)

# Ledger TST-11.  The 97 runtime fixtures below listed only the `runtime_lib`
# TARGET in their DEPENDS.  A target dependency on an add_custom_command is
# order-only under Ninja: changing rt.s rebuilt rt.omf and did NOT relink the
# fixtures, so every console-output bridge test could be exercising a stale
# runtime.  Measured live: a fix to ~WriteIntW in rt.s reassembled rt.omf and
# left exec_writew_linked.omf untouched, and the bridge test kept reporting the
# pre-fix output.  Naming the FILES makes the dependency content-sensitive.
set(RT_OMF   ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
set(CRT0_OMF ${CMAKE_BINARY_DIR}/stdlib/crt0.omf)

# Ledger R-mpw-libs: the owned MPW IIGS runtime libraries PLib and CLib (one
# runtime under both names, decision 9): rt.omf's helpers plus _toolErr's
# storage, written as a MakeLibIIGS library by mpwmake's own LIBDICT writer.
# The GS/OS makefiles reach them as {PIIGSLibraries} / {CIIGSLibrary}.
# find_package(Python3) runs later in this file; on a fresh configure
# Python3_EXECUTABLE would still be empty here.
find_package(Python3 COMPONENTS Interpreter QUIET)
add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/stdlib/mpw_toolerr.omf
    COMMAND $<TARGET_FILE:asmiigs>
            ${CMAKE_SOURCE_DIR}/stdlib/runtime/mpw_toolerr.s
            -o ${CMAKE_BINARY_DIR}/stdlib/mpw_toolerr.omf
    DEPENDS asmiigs ${CMAKE_SOURCE_DIR}/stdlib/runtime/mpw_toolerr.s
    COMMENT "Assembling _toolErr storage (mpw_toolerr.s)"
)
add_custom_command(
    # Ledger R-pstart: Teach's {PIIGSLibraries}PStart.obj is crt0, the shared startup.
    OUTPUT ${CMAKE_BINARY_DIR}/stdlib/mpw/PLib ${CMAKE_BINARY_DIR}/stdlib/mpw/CLib
           ${CMAKE_BINARY_DIR}/stdlib/mpw/PStart.obj
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/build_mpw_libs.py
            ${CMAKE_BINARY_DIR}/stdlib/mpw
            ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            ${CMAKE_BINARY_DIR}/stdlib/mpw_toolerr.omf
            ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
    DEPENDS ${CMAKE_SOURCE_DIR}/scripts/build_mpw_libs.py ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py
            ${CMAKE_BINARY_DIR}/stdlib/rt.omf ${CMAKE_BINARY_DIR}/stdlib/mpw_toolerr.omf
            ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
    COMMENT "Building the owned MPW libraries PLib and CLib and the startup PStart.obj"
)

add_custom_target(runtime_lib ALL
    DEPENDS ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
            ${CMAKE_BINARY_DIR}/stdlib/rt_fixed.omf
            ${CMAKE_BINARY_DIR}/stdlib/resource_glue.omf
            ${CMAKE_BINARY_DIR}/stdlib/mpw/PLib
)

# =============================================================================
# lib65816 OMF bridge test (Iteration 7 Tier 1)
#
# Pre-assembles a tiny fixture via asmiigs so test_exec_omf_bridge can
# exercise the real .s → .omf → sim pipeline.  Placed here (not in
# libs/lib65816/CMakeLists.txt) because asmiigs is added after lib65816
# via add_subdirectory, so TARGET asmiigs is not yet known inside
# lib65816.  Guard with LIB65816_BUILD_TESTS to keep behavior consistent
# with the foreach test loop.
# =============================================================================

if(LIB65816_BUILD_TESTS AND TARGET asmiigs)
    set(OMF_FIXTURE_SRC_DIR ${CMAKE_SOURCE_DIR}/libs/lib65816/tests/fixtures)
    set(OMF_FIXTURE_OUT_DIR ${CMAKE_BINARY_DIR}/libs/lib65816)

    set(OMF_FIXTURE_MINIMAL_SRC ${OMF_FIXTURE_SRC_DIR}/exec_minimal.s)
    set(OMF_FIXTURE_MINIMAL_OUT ${OMF_FIXTURE_OUT_DIR}/exec_minimal.omf)
    add_custom_command(
        OUTPUT ${OMF_FIXTURE_MINIMAL_OUT}
        COMMAND $<TARGET_FILE:asmiigs> ${OMF_FIXTURE_MINIMAL_SRC} -o ${OMF_FIXTURE_MINIMAL_OUT}
        DEPENDS asmiigs ${OMF_FIXTURE_MINIMAL_SRC}
        COMMENT "Assembling exec_minimal OMF fixture"
    )

    set(OMF_FIXTURE_JSL_SUB_SRC ${OMF_FIXTURE_SRC_DIR}/exec_jsl_sub.s)
    set(OMF_FIXTURE_JSL_SUB_OUT ${OMF_FIXTURE_OUT_DIR}/exec_jsl_sub.omf)
    add_custom_command(
        OUTPUT ${OMF_FIXTURE_JSL_SUB_OUT}
        COMMAND $<TARGET_FILE:asmiigs> ${OMF_FIXTURE_JSL_SUB_SRC} -o ${OMF_FIXTURE_JSL_SUB_OUT}
        DEPENDS asmiigs ${OMF_FIXTURE_JSL_SUB_SRC}
        COMMENT "Assembling exec_jsl_sub OMF fixture"
    )

    # pciigs end-to-end fixture via the linker path: Pascal → pciigs →
    # asmiigs → .omf, plus wrapper.s → asmiigs → .omf, both → linkiigs
    # → linked .omf.  Compilers now emit EXPORT for PROCs and globals
    # (libcg.cg_emit_proc_start / cg_emit_ds), so the linker resolves
    # the wrapper's IMPORT directive without source-level concatenation.
    set(OMF_FIXTURE_PCIIGS_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(PCIIGS_FIXTURE_P     ${OMF_FIXTURE_SRC_DIR}/exec_pciigs_add.p)
        set(PCIIGS_FIXTURE_S     ${OMF_FIXTURE_OUT_DIR}/exec_pciigs_add.s)
        set(PCIIGS_FIXTURE_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_pciigs_add.omf)
        set(PCIIGS_WRAPPER_S     ${OMF_FIXTURE_SRC_DIR}/exec_pciigs_wrapper.s)
        set(PCIIGS_WRAPPER_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_pciigs_wrapper.omf)
        set(PCIIGS_LINKED_OMF    ${OMF_FIXTURE_OUT_DIR}/exec_pciigs_linked.omf)

        add_custom_command(
            OUTPUT ${PCIIGS_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${PCIIGS_FIXTURE_P} -o ${PCIIGS_FIXTURE_S}
            DEPENDS pciigs ${PCIIGS_FIXTURE_P}
            COMMENT "pciigs: exec_pciigs_add.p -> exec_pciigs_add.s"
        )
        add_custom_command(
            OUTPUT ${PCIIGS_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${PCIIGS_FIXTURE_S} -o ${PCIIGS_FIXTURE_OMF}
            DEPENDS asmiigs ${PCIIGS_FIXTURE_S}
            COMMENT "asmiigs: exec_pciigs_add.s -> exec_pciigs_add.omf"
        )
        add_custom_command(
            OUTPUT ${PCIIGS_WRAPPER_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${PCIIGS_WRAPPER_S} -o ${PCIIGS_WRAPPER_OMF}
            DEPENDS asmiigs ${PCIIGS_WRAPPER_S}
            COMMENT "asmiigs: exec_pciigs_wrapper.s"
        )
        add_custom_command(
            OUTPUT ${PCIIGS_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${PCIIGS_LINKED_OMF}
                    ${PCIIGS_WRAPPER_OMF} ${PCIIGS_FIXTURE_OMF}
            DEPENDS linkiigs ${PCIIGS_WRAPPER_OMF} ${PCIIGS_FIXTURE_OMF}
            COMMENT "linkiigs: pciigs wrapper + output -> linked.omf"
        )
        set(OMF_FIXTURE_PCIIGS_OUT ${PCIIGS_LINKED_OMF})
    endif()

    # Hello-world fixture: pciigs writeln('hello') compiled, linked with
    # crt0 + rt, run with trap_bank_e1 capturing TextTools WriteChar
    # output.  Bridge test asserts captured_output contains "hello".
    set(OMF_FIXTURE_HELLO_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(HELLO_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_hello.p)
        set(HELLO_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_hello.s)
        set(HELLO_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_hello.omf)
        set(HELLO_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_hello_linked.omf)
        add_custom_command(
            OUTPUT ${HELLO_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${HELLO_FIXTURE_P} -o ${HELLO_FIXTURE_S}
            DEPENDS pciigs ${HELLO_FIXTURE_P}
            COMMENT "pciigs: hello.p -> .s")
        add_custom_command(
            OUTPUT ${HELLO_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${HELLO_FIXTURE_S} -o ${HELLO_FIXTURE_OMF}
            DEPENDS asmiigs ${HELLO_FIXTURE_S}
            COMMENT "asmiigs: hello.s -> .omf")
        add_custom_command(
            OUTPUT ${HELLO_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${HELLO_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${HELLO_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${HELLO_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + hello + rt -> hello_linked.omf")
        set(OMF_FIXTURE_HELLO_OUT ${HELLO_LINKED_OMF})
    endif()

    # WriteIntW fixture (ledger PC-15): `write(x:w)` was parsed, attached as
    # fmt_width and then DROPPED -- the runtime had no width-aware writer, so
    # every formatted Pascal report came out unformatted with only a warning.
    set(OMF_FIXTURE_WRITEW_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(WRITEW_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_writew.p)
        set(WRITEW_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_writew.s)
        set(WRITEW_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_writew.omf)
        set(WRITEW_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_writew_linked.omf)
        add_custom_command(
            OUTPUT ${WRITEW_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${WRITEW_FIXTURE_P} -o ${WRITEW_FIXTURE_S}
            DEPENDS pciigs ${WRITEW_FIXTURE_P}
            COMMENT "pciigs: writew.p -> .s")
        add_custom_command(
            OUTPUT ${WRITEW_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${WRITEW_FIXTURE_S} -o ${WRITEW_FIXTURE_OMF}
            DEPENDS asmiigs ${WRITEW_FIXTURE_S}
            COMMENT "asmiigs: writew.s -> .omf")
        add_custom_command(
            OUTPUT ${WRITEW_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${WRITEW_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${WRITEW_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${WRITEW_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + writew + rt -> writew_linked.omf")
        set(OMF_FIXTURE_WRITEW_OUT ${WRITEW_LINKED_OMF})
    endif()

    # WriteInt fixture: pciigs `write('ans=');write(42);writeln;` exercises
    # ~WriteString + ~WriteInt + ~WriteLn through the runtime to verify
    # multiple rt.s functions run correctly under per-segment label scoping.
    set(OMF_FIXTURE_WRITEINT_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(WRITEINT_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_writeint.p)
        set(WRITEINT_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_writeint.s)
        set(WRITEINT_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_writeint.omf)
        set(WRITEINT_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_writeint_linked.omf)
        add_custom_command(
            OUTPUT ${WRITEINT_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${WRITEINT_FIXTURE_P} -o ${WRITEINT_FIXTURE_S}
            DEPENDS pciigs ${WRITEINT_FIXTURE_P}
            COMMENT "pciigs: writeint.p -> .s")
        add_custom_command(
            OUTPUT ${WRITEINT_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${WRITEINT_FIXTURE_S} -o ${WRITEINT_FIXTURE_OMF}
            DEPENDS asmiigs ${WRITEINT_FIXTURE_S}
            COMMENT "asmiigs: writeint.s -> .omf")
        add_custom_command(
            OUTPUT ${WRITEINT_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${WRITEINT_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${WRITEINT_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${WRITEINT_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + writeint + rt -> writeint_linked.omf")
        set(OMF_FIXTURE_WRITEINT_OUT ${WRITEINT_LINKED_OMF})
    endif()

    # Wizardry I OPTIONS port: validation port of vintage Apple Pascal 1.1
    # source through the ucsd_compat shim unit.  First real-world Pascal
    # fixture; surfaces parser/codegen/runtime gaps that synthetic tests
    # don't reach.  Lives under validation/wizardry_port/ to keep it
    # separate from synthetic fixtures.
    set(OMF_FIXTURE_OPTIONS_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(OPTIONS_DIR ${CMAKE_SOURCE_DIR}/validation/wizardry_port)
        set(OPTIONS_COMPAT_P  ${OPTIONS_DIR}/ucsd_compat.p)
        set(OPTIONS_FIXTURE_P ${OPTIONS_DIR}/options.p)
        set(OPTIONS_OUT_DIR   ${CMAKE_BINARY_DIR}/validation/wizardry_port)
        file(MAKE_DIRECTORY ${OPTIONS_OUT_DIR})
        set(OPTIONS_COMPAT_S  ${OPTIONS_OUT_DIR}/ucsd_compat.s)
        set(OPTIONS_COMPAT_OMF ${OPTIONS_OUT_DIR}/ucsd_compat.omf)
        set(OPTIONS_FIXTURE_S ${OPTIONS_OUT_DIR}/options.s)
        set(OPTIONS_FIXTURE_OMF ${OPTIONS_OUT_DIR}/options.omf)
        set(OPTIONS_LINKED_OMF ${OPTIONS_OUT_DIR}/options_linked.omf)
        add_custom_command(
            OUTPUT ${OPTIONS_COMPAT_S}
            COMMAND $<TARGET_FILE:pciigs> ${OPTIONS_COMPAT_P} -o ${OPTIONS_COMPAT_S}
            DEPENDS pciigs ${OPTIONS_COMPAT_P}
            COMMENT "pciigs: ucsd_compat.p -> .s")
        add_custom_command(
            OUTPUT ${OPTIONS_COMPAT_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${OPTIONS_COMPAT_S} -o ${OPTIONS_COMPAT_OMF}
            DEPENDS asmiigs ${OPTIONS_COMPAT_S}
            COMMENT "asmiigs: ucsd_compat.s -> .omf")
        add_custom_command(
            OUTPUT ${OPTIONS_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${OPTIONS_FIXTURE_P} -o ${OPTIONS_FIXTURE_S}
            DEPENDS pciigs ${OPTIONS_FIXTURE_P} ${OPTIONS_COMPAT_S}   # uses ucsd_compat: wait for its .sym
            COMMENT "pciigs: options.p -> .s")
        add_custom_command(
            OUTPUT ${OPTIONS_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${OPTIONS_FIXTURE_S} -o ${OPTIONS_FIXTURE_OMF}
            DEPENDS asmiigs ${OPTIONS_FIXTURE_S}
            COMMENT "asmiigs: options.s -> .omf")
        add_custom_command(
            OUTPUT ${OPTIONS_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${OPTIONS_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${OPTIONS_FIXTURE_OMF}
                    ${OPTIONS_COMPAT_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${OPTIONS_FIXTURE_OMF} ${OPTIONS_COMPAT_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + options + ucsd_compat + rt -> options_linked.omf")
        set(OMF_FIXTURE_OPTIONS_OUT ${OPTIONS_LINKED_OMF})
    endif()

    # Wizardry I OPTIONS — C edition.  Parallel of options.p; produces
    # equivalent output via shared libcg backend.  Surfaces frontend-
    # specific bugs (cciigs IR-emit) that the Pascal port can't.
    set(OMF_FIXTURE_OPTIONS_C_OUT "")
    if(TARGET cciigs AND TARGET linkiigs)
        set(OPTIONS_DIR ${CMAKE_SOURCE_DIR}/validation/wizardry_port)
        set(OPTIONS_C_FIXTURE   ${OPTIONS_DIR}/options.c)
        set(OPTIONS_C_COMPAT_C  ${OPTIONS_DIR}/ucsd_compat.c)
        set(OPTIONS_C_BRIDGE_S  ${OPTIONS_DIR}/c_bridge.s)
        set(OPTIONS_C_OUT_DIR   ${CMAKE_BINARY_DIR}/validation/wizardry_port)
        file(MAKE_DIRECTORY ${OPTIONS_C_OUT_DIR})
        set(OPTIONS_C_FIXTURE_S   ${OPTIONS_C_OUT_DIR}/options_c.s)
        set(OPTIONS_C_FIXTURE_OMF ${OPTIONS_C_OUT_DIR}/options_c.omf)
        set(OPTIONS_C_COMPAT_S    ${OPTIONS_C_OUT_DIR}/ucsd_compat_c.s)
        set(OPTIONS_C_COMPAT_OMF  ${OPTIONS_C_OUT_DIR}/ucsd_compat_c.omf)
        set(OPTIONS_C_BRIDGE_OMF  ${OPTIONS_C_OUT_DIR}/c_bridge.omf)
        set(OPTIONS_C_LINKED_OMF  ${OPTIONS_C_OUT_DIR}/options_c_linked.omf)
        add_custom_command(
            OUTPUT ${OPTIONS_C_FIXTURE_S}
            COMMAND $<TARGET_FILE:cciigs> -I${OPTIONS_DIR} ${OPTIONS_C_FIXTURE} -o ${OPTIONS_C_FIXTURE_S}
            DEPENDS cciigs ${OPTIONS_C_FIXTURE} ${OPTIONS_DIR}/ucsd_compat.h
            COMMENT "cciigs: options.c -> .s")
        add_custom_command(
            OUTPUT ${OPTIONS_C_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${OPTIONS_C_FIXTURE_S} -o ${OPTIONS_C_FIXTURE_OMF}
            DEPENDS asmiigs ${OPTIONS_C_FIXTURE_S}
            COMMENT "asmiigs: options_c.s -> .omf")
        add_custom_command(
            OUTPUT ${OPTIONS_C_COMPAT_S}
            COMMAND $<TARGET_FILE:cciigs> -I${OPTIONS_DIR} ${OPTIONS_C_COMPAT_C} -o ${OPTIONS_C_COMPAT_S}
            DEPENDS cciigs ${OPTIONS_C_COMPAT_C} ${OPTIONS_DIR}/ucsd_compat.h
            COMMENT "cciigs: ucsd_compat.c -> .s")
        add_custom_command(
            OUTPUT ${OPTIONS_C_COMPAT_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${OPTIONS_C_COMPAT_S} -o ${OPTIONS_C_COMPAT_OMF}
            DEPENDS asmiigs ${OPTIONS_C_COMPAT_S}
            COMMENT "asmiigs: ucsd_compat_c.s -> .omf")
        add_custom_command(
            OUTPUT ${OPTIONS_C_BRIDGE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${OPTIONS_C_BRIDGE_S} -o ${OPTIONS_C_BRIDGE_OMF}
            DEPENDS asmiigs ${OPTIONS_C_BRIDGE_S}
            COMMENT "asmiigs: c_bridge.s -> .omf")
        add_custom_command(
            OUTPUT ${OPTIONS_C_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${OPTIONS_C_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${OPTIONS_C_FIXTURE_OMF}
                    ${OPTIONS_C_COMPAT_OMF}
                    ${OPTIONS_C_BRIDGE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF}   # ledger TST-11: FILE-level dep
                    ${OPTIONS_C_FIXTURE_OMF} ${OPTIONS_C_COMPAT_OMF}
                    ${OPTIONS_C_BRIDGE_OMF}
            COMMENT "linkiigs: crt0 + options.c + compat.c + bridge + rt -> options_c_linked.omf")
        set(OMF_FIXTURE_OPTIONS_C_OUT ${OPTIONS_C_LINKED_OMF})
    endif()

    # CHARSTATS port — second Wizardry-style validation pair.  Exercises
    # records (Pascal) / structs (C) — the codegen path OPTIONS missed.
    # Models a simplified character record similar to Wizardry I's TCHAR.
    set(OMF_FIXTURE_CHARSTATS_OUT "")
    set(OMF_FIXTURE_CHARSTATS_C_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(WIZ_DIR ${CMAKE_SOURCE_DIR}/validation/wizardry_port)
        set(WIZ_OUT ${CMAKE_BINARY_DIR}/validation/wizardry_port)
        add_custom_command(
            OUTPUT ${WIZ_OUT}/charstats.s
            COMMAND $<TARGET_FILE:pciigs> ${WIZ_DIR}/charstats.p -o ${WIZ_OUT}/charstats.s
            # `uses ucsd_compat`: its .sym is written by the ucsd_compat.s
            # command; without this edge a parallel build read the stale one
            # (PC-sym-tool's format bump refused it).
            DEPENDS pciigs ${WIZ_DIR}/charstats.p ${OPTIONS_COMPAT_S}
            COMMENT "pciigs: charstats.p -> .s")
        add_custom_command(
            OUTPUT ${WIZ_OUT}/charstats.omf
            COMMAND $<TARGET_FILE:asmiigs> ${WIZ_OUT}/charstats.s -o ${WIZ_OUT}/charstats.omf
            DEPENDS asmiigs ${WIZ_OUT}/charstats.s
            COMMENT "asmiigs: charstats.s")
        add_custom_command(
            OUTPUT ${WIZ_OUT}/charstats_linked.omf
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${WIZ_OUT}/charstats_linked.omf
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${WIZ_OUT}/charstats.omf
                    ${WIZ_OUT}/ucsd_compat.omf
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF}   # ledger TST-11: FILE-level dep
                    ${WIZ_OUT}/charstats.omf
                    ${WIZ_OUT}/ucsd_compat.omf
            COMMENT "linkiigs: charstats Pascal port")
        set(OMF_FIXTURE_CHARSTATS_OUT ${WIZ_OUT}/charstats_linked.omf)
    endif()
    if(TARGET cciigs AND TARGET linkiigs)
        set(WIZ_DIR ${CMAKE_SOURCE_DIR}/validation/wizardry_port)
        set(WIZ_OUT ${CMAKE_BINARY_DIR}/validation/wizardry_port)
        add_custom_command(
            OUTPUT ${WIZ_OUT}/charstats_c.s
            COMMAND $<TARGET_FILE:cciigs> -I${WIZ_DIR} ${WIZ_DIR}/charstats.c -o ${WIZ_OUT}/charstats_c.s
            DEPENDS cciigs ${WIZ_DIR}/charstats.c ${WIZ_DIR}/ucsd_compat.h
            COMMENT "cciigs: charstats.c -> .s")
        add_custom_command(
            OUTPUT ${WIZ_OUT}/charstats_c.omf
            COMMAND $<TARGET_FILE:asmiigs> ${WIZ_OUT}/charstats_c.s -o ${WIZ_OUT}/charstats_c.omf
            DEPENDS asmiigs ${WIZ_OUT}/charstats_c.s
            COMMENT "asmiigs: charstats_c.s")
        add_custom_command(
            OUTPUT ${WIZ_OUT}/charstats_c_linked.omf
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${WIZ_OUT}/charstats_c_linked.omf
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${WIZ_OUT}/charstats_c.omf
                    ${WIZ_OUT}/ucsd_compat_c.omf
                    ${WIZ_OUT}/c_bridge.omf
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF}   # ledger TST-11: FILE-level dep
                    ${WIZ_OUT}/charstats_c.omf
                    ${WIZ_OUT}/ucsd_compat_c.omf
                    ${WIZ_OUT}/c_bridge.omf
            COMMENT "linkiigs: charstats C port")
        set(OMF_FIXTURE_CHARSTATS_C_OUT ${WIZ_OUT}/charstats_c_linked.omf)

        # cflow: for-loop / switch / pointer-init / array-decay inside a
        # non-main function — leak-in-function codegen regressions.
        add_custom_command(
            OUTPUT ${WIZ_OUT}/cflow_c.s
            COMMAND $<TARGET_FILE:cciigs> -I${WIZ_DIR} ${WIZ_DIR}/cflow.c -o ${WIZ_OUT}/cflow_c.s
            DEPENDS cciigs ${WIZ_DIR}/cflow.c ${WIZ_DIR}/ucsd_compat.h
            COMMENT "cciigs: cflow.c -> .s")
        add_custom_command(
            OUTPUT ${WIZ_OUT}/cflow_c.omf
            COMMAND $<TARGET_FILE:asmiigs> ${WIZ_OUT}/cflow_c.s -o ${WIZ_OUT}/cflow_c.omf
            DEPENDS asmiigs ${WIZ_OUT}/cflow_c.s
            COMMENT "asmiigs: cflow_c.s")
        add_custom_command(
            OUTPUT ${WIZ_OUT}/cflow_c_linked.omf
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${WIZ_OUT}/cflow_c_linked.omf
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${WIZ_OUT}/cflow_c.omf
                    ${WIZ_OUT}/ucsd_compat_c.omf
                    ${WIZ_OUT}/c_bridge.omf
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF}   # ledger TST-11: FILE-level dep
                    ${WIZ_OUT}/cflow_c.omf
                    ${WIZ_OUT}/ucsd_compat_c.omf
                    ${WIZ_OUT}/c_bridge.omf
            COMMENT "linkiigs: cflow C regression")
        set(OMF_FIXTURE_CFLOW_C_OUT ${WIZ_OUT}/cflow_c_linked.omf)
    endif()

    # CLASSBONUS port — third Wizardry-style validation pair.  Exercises
    # enums + CASE/switch + user function returning int.  Models class-
    # based attribute bonuses similar to Wizardry I's TCLASS dispatcher.
    set(OMF_FIXTURE_CLASSBONUS_OUT "")
    set(OMF_FIXTURE_CLASSBONUS_C_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(WIZ_DIR ${CMAKE_SOURCE_DIR}/validation/wizardry_port)
        set(WIZ_OUT ${CMAKE_BINARY_DIR}/validation/wizardry_port)
        add_custom_command(
            OUTPUT ${WIZ_OUT}/classbonus.s
            COMMAND $<TARGET_FILE:pciigs> ${WIZ_DIR}/classbonus.p -o ${WIZ_OUT}/classbonus.s
            DEPENDS pciigs ${WIZ_DIR}/classbonus.p ${OPTIONS_COMPAT_S}   # uses ucsd_compat
            COMMENT "pciigs: classbonus.p")
        add_custom_command(
            OUTPUT ${WIZ_OUT}/classbonus.omf
            COMMAND $<TARGET_FILE:asmiigs> ${WIZ_OUT}/classbonus.s -o ${WIZ_OUT}/classbonus.omf
            DEPENDS asmiigs ${WIZ_OUT}/classbonus.s
            COMMENT "asmiigs: classbonus.s")
        add_custom_command(
            OUTPUT ${WIZ_OUT}/classbonus_linked.omf
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${WIZ_OUT}/classbonus_linked.omf
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${WIZ_OUT}/classbonus.omf
                    ${WIZ_OUT}/ucsd_compat.omf
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF}   # ledger TST-11: FILE-level dep
                    ${WIZ_OUT}/classbonus.omf
                    ${WIZ_OUT}/ucsd_compat.omf
            COMMENT "linkiigs: classbonus Pascal port")
        set(OMF_FIXTURE_CLASSBONUS_OUT ${WIZ_OUT}/classbonus_linked.omf)
    endif()
    if(TARGET cciigs AND TARGET linkiigs)
        set(WIZ_DIR ${CMAKE_SOURCE_DIR}/validation/wizardry_port)
        set(WIZ_OUT ${CMAKE_BINARY_DIR}/validation/wizardry_port)
        add_custom_command(
            OUTPUT ${WIZ_OUT}/classbonus_c.s
            COMMAND $<TARGET_FILE:cciigs> -I${WIZ_DIR} ${WIZ_DIR}/classbonus.c -o ${WIZ_OUT}/classbonus_c.s
            DEPENDS cciigs ${WIZ_DIR}/classbonus.c ${WIZ_DIR}/ucsd_compat.h
            COMMENT "cciigs: classbonus.c")
        add_custom_command(
            OUTPUT ${WIZ_OUT}/classbonus_c.omf
            COMMAND $<TARGET_FILE:asmiigs> ${WIZ_OUT}/classbonus_c.s -o ${WIZ_OUT}/classbonus_c.omf
            DEPENDS asmiigs ${WIZ_OUT}/classbonus_c.s
            COMMENT "asmiigs: classbonus_c.s")
        add_custom_command(
            OUTPUT ${WIZ_OUT}/classbonus_c_linked.omf
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${WIZ_OUT}/classbonus_c_linked.omf
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${WIZ_OUT}/classbonus_c.omf
                    ${WIZ_OUT}/ucsd_compat_c.omf
                    ${WIZ_OUT}/c_bridge.omf
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF}   # ledger TST-11: FILE-level dep
                    ${WIZ_OUT}/classbonus_c.omf
                    ${WIZ_OUT}/ucsd_compat_c.omf
                    ${WIZ_OUT}/c_bridge.omf
            COMMENT "linkiigs: classbonus C port")
        set(OMF_FIXTURE_CLASSBONUS_C_OUT ${WIZ_OUT}/classbonus_c_linked.omf)
    endif()

    # LEVELUP port — fourth Wizardry-style validation pair.  Exercises
    # Pascal VAR parameter / C pointer-to-struct param.  Models the
    # PROCEDURE LevelUp(VAR ch: TCHAR) pattern Wizardry uses
    # extensively to mutate party-member state.
    set(OMF_FIXTURE_LEVELUP_OUT "")
    set(OMF_FIXTURE_LEVELUP_C_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(WIZ_DIR ${CMAKE_SOURCE_DIR}/validation/wizardry_port)
        set(WIZ_OUT ${CMAKE_BINARY_DIR}/validation/wizardry_port)
        add_custom_command(
            OUTPUT ${WIZ_OUT}/levelup.s
            COMMAND $<TARGET_FILE:pciigs> ${WIZ_DIR}/levelup.p -o ${WIZ_OUT}/levelup.s
            DEPENDS pciigs ${WIZ_DIR}/levelup.p ${OPTIONS_COMPAT_S}   # uses ucsd_compat
            COMMENT "pciigs: levelup.p")
        add_custom_command(
            OUTPUT ${WIZ_OUT}/levelup.omf
            COMMAND $<TARGET_FILE:asmiigs> ${WIZ_OUT}/levelup.s -o ${WIZ_OUT}/levelup.omf
            DEPENDS asmiigs ${WIZ_OUT}/levelup.s
            COMMENT "asmiigs: levelup.s")
        add_custom_command(
            OUTPUT ${WIZ_OUT}/levelup_linked.omf
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${WIZ_OUT}/levelup_linked.omf
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${WIZ_OUT}/levelup.omf
                    ${WIZ_OUT}/ucsd_compat.omf
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF}   # ledger TST-11: FILE-level dep
                    ${WIZ_OUT}/levelup.omf
                    ${WIZ_OUT}/ucsd_compat.omf
            COMMENT "linkiigs: levelup Pascal port")
        set(OMF_FIXTURE_LEVELUP_OUT ${WIZ_OUT}/levelup_linked.omf)
    endif()
    if(TARGET cciigs AND TARGET linkiigs)
        set(WIZ_DIR ${CMAKE_SOURCE_DIR}/validation/wizardry_port)
        set(WIZ_OUT ${CMAKE_BINARY_DIR}/validation/wizardry_port)
        add_custom_command(
            OUTPUT ${WIZ_OUT}/levelup_c.s
            COMMAND $<TARGET_FILE:cciigs> -I${WIZ_DIR} ${WIZ_DIR}/levelup.c -o ${WIZ_OUT}/levelup_c.s
            DEPENDS cciigs ${WIZ_DIR}/levelup.c ${WIZ_DIR}/ucsd_compat.h
            COMMENT "cciigs: levelup.c")
        add_custom_command(
            OUTPUT ${WIZ_OUT}/levelup_c.omf
            COMMAND $<TARGET_FILE:asmiigs> ${WIZ_OUT}/levelup_c.s -o ${WIZ_OUT}/levelup_c.omf
            DEPENDS asmiigs ${WIZ_OUT}/levelup_c.s
            COMMENT "asmiigs: levelup_c.s")
        add_custom_command(
            OUTPUT ${WIZ_OUT}/levelup_c_linked.omf
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${WIZ_OUT}/levelup_c_linked.omf
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${WIZ_OUT}/levelup_c.omf
                    ${WIZ_OUT}/ucsd_compat_c.omf
                    ${WIZ_OUT}/c_bridge.omf
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF}   # ledger TST-11: FILE-level dep
                    ${WIZ_OUT}/levelup_c.omf
                    ${WIZ_OUT}/ucsd_compat_c.omf
                    ${WIZ_OUT}/c_bridge.omf
            COMMENT "linkiigs: levelup C port")
        set(OMF_FIXTURE_LEVELUP_C_OUT ${WIZ_OUT}/levelup_c_linked.omf)
    endif()

    # Nested-procedure fixture: validates that nested procs are emitted
    # as sibling functions in the asm output and that the parent's body
    # (containing the call to the nested proc) survives codegen.  Was a
    # silent-corruption bug pre-fix: nested cg_begin/end_function clobbered
    # current_func and dropped parent body.
    set(OMF_FIXTURE_NESTED_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(NESTED_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_nested.p)
        set(NESTED_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_nested.s)
        set(NESTED_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_nested.omf)
        set(NESTED_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_nested_linked.omf)
        add_custom_command(
            OUTPUT ${NESTED_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${NESTED_FIXTURE_P} -o ${NESTED_FIXTURE_S}
            DEPENDS pciigs ${NESTED_FIXTURE_P}
            COMMENT "pciigs: nested.p")
        add_custom_command(
            OUTPUT ${NESTED_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${NESTED_FIXTURE_S} -o ${NESTED_FIXTURE_OMF}
            DEPENDS asmiigs ${NESTED_FIXTURE_S}
            COMMENT "asmiigs: nested.s")
        add_custom_command(
            OUTPUT ${NESTED_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${NESTED_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${NESTED_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${NESTED_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + nested + rt")
        set(OMF_FIXTURE_NESTED_OUT ${NESTED_LINKED_OMF})
    endif()

    # longint1: longint mixed arithmetic and signed comparisons.
    set(OMF_FIXTURE_LONGINT1_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(LONGINT1_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_longint1.p)
        set(LONGINT1_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_longint1.s)
        set(LONGINT1_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_longint1.omf)
        set(LONGINT1_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_longint1_linked.omf)
        add_custom_command(
            OUTPUT ${LONGINT1_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${LONGINT1_FIXTURE_P} -o ${LONGINT1_FIXTURE_S}
            DEPENDS pciigs ${LONGINT1_FIXTURE_P}
            COMMENT "pciigs: longint1.p")
        add_custom_command(
            OUTPUT ${LONGINT1_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${LONGINT1_FIXTURE_S} -o ${LONGINT1_FIXTURE_OMF}
            DEPENDS asmiigs ${LONGINT1_FIXTURE_S}
            COMMENT "asmiigs: longint1.s")
        add_custom_command(
            OUTPUT ${LONGINT1_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${LONGINT1_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${LONGINT1_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${LONGINT1_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + longint1 + rt")
        set(OMF_FIXTURE_LONGINT1_OUT ${LONGINT1_LINKED_OMF})
    endif()

    # rec_set_op: set ops (union, diff) on record's set field.
    set(OMF_FIXTURE_REC_SET_OP_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(REC_SET_OP_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_rec_set_op.p)
        set(REC_SET_OP_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_rec_set_op.s)
        set(REC_SET_OP_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_rec_set_op.omf)
        set(REC_SET_OP_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_rec_set_op_linked.omf)
        add_custom_command(
            OUTPUT ${REC_SET_OP_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${REC_SET_OP_FIXTURE_P} -o ${REC_SET_OP_FIXTURE_S}
            DEPENDS pciigs ${REC_SET_OP_FIXTURE_P}
            COMMENT "pciigs: rec_set_op.p")
        add_custom_command(
            OUTPUT ${REC_SET_OP_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${REC_SET_OP_FIXTURE_S} -o ${REC_SET_OP_FIXTURE_OMF}
            DEPENDS asmiigs ${REC_SET_OP_FIXTURE_S}
            COMMENT "asmiigs: rec_set_op.s")
        add_custom_command(
            OUTPUT ${REC_SET_OP_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${REC_SET_OP_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${REC_SET_OP_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${REC_SET_OP_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + rec_set_op + rt")
        set(OMF_FIXTURE_REC_SET_OP_OUT ${REC_SET_OP_LINKED_OMF})
    endif()

    # rec_nest: nested record (record-in-record) field access.
    set(OMF_FIXTURE_REC_NEST_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(REC_NEST_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_rec_nest.p)
        set(REC_NEST_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_rec_nest.s)
        set(REC_NEST_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_rec_nest.omf)
        set(REC_NEST_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_rec_nest_linked.omf)
        add_custom_command(
            OUTPUT ${REC_NEST_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${REC_NEST_FIXTURE_P} -o ${REC_NEST_FIXTURE_S}
            DEPENDS pciigs ${REC_NEST_FIXTURE_P}
            COMMENT "pciigs: rec_nest.p")
        add_custom_command(
            OUTPUT ${REC_NEST_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${REC_NEST_FIXTURE_S} -o ${REC_NEST_FIXTURE_OMF}
            DEPENDS asmiigs ${REC_NEST_FIXTURE_S}
            COMMENT "asmiigs: rec_nest.s")
        add_custom_command(
            OUTPUT ${REC_NEST_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${REC_NEST_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${REC_NEST_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${REC_NEST_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + rec_nest + rt")
        set(OMF_FIXTURE_REC_NEST_OUT ${REC_NEST_LINKED_OMF})
    endif()

    # arr_rec_nest: array of record-with-nested-record (bag[i].sub.a access).
    set(OMF_FIXTURE_ARR_REC_NEST_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(ARR_REC_NEST_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_arr_rec_nest.p)
        set(ARR_REC_NEST_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_arr_rec_nest.s)
        set(ARR_REC_NEST_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_arr_rec_nest.omf)
        set(ARR_REC_NEST_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_arr_rec_nest_linked.omf)
        add_custom_command(
            OUTPUT ${ARR_REC_NEST_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${ARR_REC_NEST_FIXTURE_P} -o ${ARR_REC_NEST_FIXTURE_S}
            DEPENDS pciigs ${ARR_REC_NEST_FIXTURE_P}
            COMMENT "pciigs: arr_rec_nest.p")
        add_custom_command(
            OUTPUT ${ARR_REC_NEST_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${ARR_REC_NEST_FIXTURE_S} -o ${ARR_REC_NEST_FIXTURE_OMF}
            DEPENDS asmiigs ${ARR_REC_NEST_FIXTURE_S}
            COMMENT "asmiigs: arr_rec_nest.s")
        add_custom_command(
            OUTPUT ${ARR_REC_NEST_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${ARR_REC_NEST_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${ARR_REC_NEST_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${ARR_REC_NEST_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + arr_rec_nest + rt")
        set(OMF_FIXTURE_ARR_REC_NEST_OUT ${ARR_REC_NEST_LINKED_OMF})
    endif()

    # bigrec: function returning a 6-byte record (large struct return).
    set(OMF_FIXTURE_BIGREC_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(BIGREC_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_bigrec.p)
        set(BIGREC_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_bigrec.s)
        set(BIGREC_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_bigrec.omf)
        set(BIGREC_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_bigrec_linked.omf)
        add_custom_command(
            OUTPUT ${BIGREC_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${BIGREC_FIXTURE_P} -o ${BIGREC_FIXTURE_S}
            DEPENDS pciigs ${BIGREC_FIXTURE_P}
            COMMENT "pciigs: bigrec.p")
        add_custom_command(
            OUTPUT ${BIGREC_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${BIGREC_FIXTURE_S} -o ${BIGREC_FIXTURE_OMF}
            DEPENDS asmiigs ${BIGREC_FIXTURE_S}
            COMMENT "asmiigs: bigrec.s")
        add_custom_command(
            OUTPUT ${BIGREC_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${BIGREC_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${BIGREC_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${BIGREC_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + bigrec + rt")
        set(OMF_FIXTURE_BIGREC_OUT ${BIGREC_LINKED_OMF})
    endif()

    # bigrec_str: function returning a record-with-string-field.
    set(OMF_FIXTURE_BIGREC_STR_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(BIGREC_STR_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_bigrec_str.p)
        set(BIGREC_STR_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_bigrec_str.s)
        set(BIGREC_STR_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_bigrec_str.omf)
        set(BIGREC_STR_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_bigrec_str_linked.omf)
        add_custom_command(
            OUTPUT ${BIGREC_STR_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${BIGREC_STR_FIXTURE_P} -o ${BIGREC_STR_FIXTURE_S}
            DEPENDS pciigs ${BIGREC_STR_FIXTURE_P}
            COMMENT "pciigs: bigrec_str.p")
        add_custom_command(
            OUTPUT ${BIGREC_STR_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${BIGREC_STR_FIXTURE_S} -o ${BIGREC_STR_FIXTURE_OMF}
            DEPENDS asmiigs ${BIGREC_STR_FIXTURE_S}
            COMMENT "asmiigs: bigrec_str.s")
        add_custom_command(
            OUTPUT ${BIGREC_STR_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${BIGREC_STR_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${BIGREC_STR_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${BIGREC_STR_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + bigrec_str + rt")
        set(OMF_FIXTURE_BIGREC_STR_OUT ${BIGREC_STR_LINKED_OMF})
    endif()

    # bigrec_chain: chained big-record ops (return + VAR param + value param).
    set(OMF_FIXTURE_BIGREC_CHAIN_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(BIGREC_CHAIN_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_bigrec_chain.p)
        set(BIGREC_CHAIN_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_bigrec_chain.s)
        set(BIGREC_CHAIN_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_bigrec_chain.omf)
        set(BIGREC_CHAIN_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_bigrec_chain_linked.omf)
        add_custom_command(
            OUTPUT ${BIGREC_CHAIN_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${BIGREC_CHAIN_FIXTURE_P} -o ${BIGREC_CHAIN_FIXTURE_S}
            DEPENDS pciigs ${BIGREC_CHAIN_FIXTURE_P}
            COMMENT "pciigs: bigrec_chain.p")
        add_custom_command(
            OUTPUT ${BIGREC_CHAIN_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${BIGREC_CHAIN_FIXTURE_S} -o ${BIGREC_CHAIN_FIXTURE_OMF}
            DEPENDS asmiigs ${BIGREC_CHAIN_FIXTURE_S}
            COMMENT "asmiigs: bigrec_chain.s")
        add_custom_command(
            OUTPUT ${BIGREC_CHAIN_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${BIGREC_CHAIN_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${BIGREC_CHAIN_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${BIGREC_CHAIN_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + bigrec_chain + rt")
        set(OMF_FIXTURE_BIGREC_CHAIN_OUT ${BIGREC_CHAIN_LINKED_OMF})
    endif()

    # bigrec_arr: function returning record-with-array-field (22 bytes).
    set(OMF_FIXTURE_BIGREC_ARR_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(BIGREC_ARR_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_bigrec_arr.p)
        set(BIGREC_ARR_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_bigrec_arr.s)
        set(BIGREC_ARR_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_bigrec_arr.omf)
        set(BIGREC_ARR_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_bigrec_arr_linked.omf)
        add_custom_command(
            OUTPUT ${BIGREC_ARR_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${BIGREC_ARR_FIXTURE_P} -o ${BIGREC_ARR_FIXTURE_S}
            DEPENDS pciigs ${BIGREC_ARR_FIXTURE_P}
            COMMENT "pciigs: bigrec_arr.p")
        add_custom_command(
            OUTPUT ${BIGREC_ARR_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${BIGREC_ARR_FIXTURE_S} -o ${BIGREC_ARR_FIXTURE_OMF}
            DEPENDS asmiigs ${BIGREC_ARR_FIXTURE_S}
            COMMENT "asmiigs: bigrec_arr.s")
        add_custom_command(
            OUTPUT ${BIGREC_ARR_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${BIGREC_ARR_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${BIGREC_ARR_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${BIGREC_ARR_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + bigrec_arr + rt")
        set(OMF_FIXTURE_BIGREC_ARR_OUT ${BIGREC_ARR_LINKED_OMF})
    endif()

    # ptr_rec: pointer-to-record dereferenced field access (p^.field).
    set(OMF_FIXTURE_PTR_REC_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(PTR_REC_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_ptr_rec.p)
        set(PTR_REC_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_ptr_rec.s)
        set(PTR_REC_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_ptr_rec.omf)
        set(PTR_REC_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_ptr_rec_linked.omf)
        add_custom_command(
            OUTPUT ${PTR_REC_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${PTR_REC_FIXTURE_P} -o ${PTR_REC_FIXTURE_S}
            DEPENDS pciigs ${PTR_REC_FIXTURE_P}
            COMMENT "pciigs: ptr_rec.p")
        add_custom_command(
            OUTPUT ${PTR_REC_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${PTR_REC_FIXTURE_S} -o ${PTR_REC_FIXTURE_OMF}
            DEPENDS asmiigs ${PTR_REC_FIXTURE_S}
            COMMENT "asmiigs: ptr_rec.s")
        add_custom_command(
            OUTPUT ${PTR_REC_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${PTR_REC_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${PTR_REC_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${PTR_REC_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + ptr_rec + rt")
        set(OMF_FIXTURE_PTR_REC_OUT ${PTR_REC_LINKED_OMF})
    endif()

    # bigrec_recur: recursive function returning a 6-byte record.
    set(OMF_FIXTURE_BIGREC_RECUR_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(BIGREC_RECUR_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_bigrec_recur.p)
        set(BIGREC_RECUR_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_bigrec_recur.s)
        set(BIGREC_RECUR_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_bigrec_recur.omf)
        set(BIGREC_RECUR_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_bigrec_recur_linked.omf)
        add_custom_command(
            OUTPUT ${BIGREC_RECUR_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${BIGREC_RECUR_FIXTURE_P} -o ${BIGREC_RECUR_FIXTURE_S}
            DEPENDS pciigs ${BIGREC_RECUR_FIXTURE_P}
            COMMENT "pciigs: bigrec_recur.p")
        add_custom_command(
            OUTPUT ${BIGREC_RECUR_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${BIGREC_RECUR_FIXTURE_S} -o ${BIGREC_RECUR_FIXTURE_OMF}
            DEPENDS asmiigs ${BIGREC_RECUR_FIXTURE_S}
            COMMENT "asmiigs: bigrec_recur.s")
        add_custom_command(
            OUTPUT ${BIGREC_RECUR_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${BIGREC_RECUR_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${BIGREC_RECUR_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${BIGREC_RECUR_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + bigrec_recur + rt")
        set(OMF_FIXTURE_BIGREC_RECUR_OUT ${BIGREC_RECUR_LINKED_OMF})
    endif()

    # unit_init: unit with BEGIN ... END initialization block, called
    # explicitly by host program.  Validates that pciigs accepts the
    # init syntax, surfaces <unitname>_init in the .sym, and that it's
    # callable from the host via `uses`.
    set(OMF_FIXTURE_UNIT_INIT_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(MYUNIT_FIXTURE_P     ${OMF_FIXTURE_SRC_DIR}/MyUnit.p)
        set(MYUNIT_FIXTURE_S     ${OMF_FIXTURE_OUT_DIR}/MyUnit.s)
        set(MYUNIT_FIXTURE_OMF   ${OMF_FIXTURE_OUT_DIR}/MyUnit.omf)
        set(MYUNIT_FIXTURE_SYM   ${OMF_FIXTURE_OUT_DIR}/MyUnit.sym)
        set(UNIT_INIT_FIXTURE_P  ${OMF_FIXTURE_SRC_DIR}/exec_unit_init.p)
        set(UNIT_INIT_FIXTURE_S  ${OMF_FIXTURE_OUT_DIR}/exec_unit_init.s)
        set(UNIT_INIT_FIXTURE_OMF ${OMF_FIXTURE_OUT_DIR}/exec_unit_init.omf)
        set(UNIT_INIT_LINKED_OMF ${OMF_FIXTURE_OUT_DIR}/exec_unit_init_linked.omf)
        add_custom_command(
            OUTPUT ${MYUNIT_FIXTURE_S} ${MYUNIT_FIXTURE_SYM}
            COMMAND $<TARGET_FILE:pciigs> ${MYUNIT_FIXTURE_P} -o ${MYUNIT_FIXTURE_S}
            DEPENDS pciigs ${MYUNIT_FIXTURE_P}
            COMMENT "pciigs: MyUnit.p -> MyUnit.s + .sym")
        add_custom_command(
            OUTPUT ${MYUNIT_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${MYUNIT_FIXTURE_S} -o ${MYUNIT_FIXTURE_OMF}
            DEPENDS asmiigs ${MYUNIT_FIXTURE_S}
            COMMENT "asmiigs: MyUnit.s")
        add_custom_command(
            OUTPUT ${UNIT_INIT_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> -I ${OMF_FIXTURE_OUT_DIR}
                    ${UNIT_INIT_FIXTURE_P} -o ${UNIT_INIT_FIXTURE_S}
            DEPENDS pciigs ${UNIT_INIT_FIXTURE_P} ${MYUNIT_FIXTURE_SYM}
            COMMENT "pciigs: exec_unit_init.p (uses MyUnit)")
        add_custom_command(
            OUTPUT ${UNIT_INIT_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${UNIT_INIT_FIXTURE_S} -o ${UNIT_INIT_FIXTURE_OMF}
            DEPENDS asmiigs ${UNIT_INIT_FIXTURE_S}
            COMMENT "asmiigs: exec_unit_init.s")
        add_custom_command(
            OUTPUT ${UNIT_INIT_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${UNIT_INIT_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${UNIT_INIT_FIXTURE_OMF}
                    ${MYUNIT_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF}   # ledger TST-11: FILE-level dep
                    ${UNIT_INIT_FIXTURE_OMF} ${MYUNIT_FIXTURE_OMF}
            COMMENT "linkiigs: crt0 + exec_unit_init + MyUnit + rt")
        set(OMF_FIXTURE_UNIT_INIT_OUT ${UNIT_INIT_LINKED_OMF})
    endif()

    # linklist_fwd: Phase 10 — cross-decl forward type reference.
    set(OMF_FIXTURE_LINKLIST_FWD_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(LINKLIST_FWD_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_linklist_fwd.p)
        set(LINKLIST_FWD_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_linklist_fwd.s)
        set(LINKLIST_FWD_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_linklist_fwd.omf)
        set(LINKLIST_FWD_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_linklist_fwd_linked.omf)
        add_custom_command(
            OUTPUT ${LINKLIST_FWD_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${LINKLIST_FWD_FIXTURE_P} -o ${LINKLIST_FWD_FIXTURE_S}
            DEPENDS pciigs ${LINKLIST_FWD_FIXTURE_P}
            COMMENT "pciigs: linklist_fwd.p")
        add_custom_command(
            OUTPUT ${LINKLIST_FWD_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${LINKLIST_FWD_FIXTURE_S} -o ${LINKLIST_FWD_FIXTURE_OMF}
            DEPENDS asmiigs ${LINKLIST_FWD_FIXTURE_S}
            COMMENT "asmiigs: linklist_fwd.s")
        add_custom_command(
            OUTPUT ${LINKLIST_FWD_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${LINKLIST_FWD_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${LINKLIST_FWD_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${LINKLIST_FWD_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + linklist_fwd + rt")
        set(OMF_FIXTURE_LINKLIST_FWD_OUT ${LINKLIST_FWD_LINKED_OMF})
    endif()

    # unit_ident: Phase 22 — UNIT as ordinary identifier (contextual keyword).
    set(OMF_FIXTURE_UNIT_IDENT_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(UNIT_IDENT_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_unit_ident.p)
        set(UNIT_IDENT_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_unit_ident.s)
        set(UNIT_IDENT_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_unit_ident.omf)
        set(UNIT_IDENT_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_unit_ident_linked.omf)
        add_custom_command(
            OUTPUT ${UNIT_IDENT_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${UNIT_IDENT_FIXTURE_P} -o ${UNIT_IDENT_FIXTURE_S}
            DEPENDS pciigs ${UNIT_IDENT_FIXTURE_P}
            COMMENT "pciigs: unit_ident.p")
        add_custom_command(
            OUTPUT ${UNIT_IDENT_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${UNIT_IDENT_FIXTURE_S} -o ${UNIT_IDENT_FIXTURE_OMF}
            DEPENDS asmiigs ${UNIT_IDENT_FIXTURE_S}
            COMMENT "asmiigs: unit_ident.s")
        add_custom_command(
            OUTPUT ${UNIT_IDENT_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${UNIT_IDENT_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${UNIT_IDENT_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${UNIT_IDENT_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + unit_ident + rt")
        set(OMF_FIXTURE_UNIT_IDENT_OUT ${UNIT_IDENT_LINKED_OMF})
    endif()

    # seginc: Phase 11 — $I include directive + SEGMENT PROCEDURE/FUNCTION.
    set(OMF_FIXTURE_SEGINC_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(SEGINC_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_seginc.p)
        set(SEGINC_FIXTURE_INC  ${OMF_FIXTURE_SRC_DIR}/exec_seginc_body.inc)
        set(SEGINC_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_seginc.s)
        set(SEGINC_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_seginc.omf)
        set(SEGINC_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_seginc_linked.omf)
        add_custom_command(
            OUTPUT ${SEGINC_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${SEGINC_FIXTURE_P} -o ${SEGINC_FIXTURE_S}
            DEPENDS pciigs ${SEGINC_FIXTURE_P} ${SEGINC_FIXTURE_INC}
            COMMENT "pciigs: seginc.p (with $I include)")
        add_custom_command(
            OUTPUT ${SEGINC_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${SEGINC_FIXTURE_S} -o ${SEGINC_FIXTURE_OMF}
            DEPENDS asmiigs ${SEGINC_FIXTURE_S}
            COMMENT "asmiigs: seginc.s")
        add_custom_command(
            OUTPUT ${SEGINC_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${SEGINC_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${SEGINC_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${SEGINC_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + seginc + rt")
        set(OMF_FIXTURE_SEGINC_OUT ${SEGINC_LINKED_OMF})
    endif()

    # label_scope: Phase 7 — per-procedure label scoping (P7).
    set(OMF_FIXTURE_LABEL_SCOPE_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(LABEL_SCOPE_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_label_scope.p)
        set(LABEL_SCOPE_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_label_scope.s)
        set(LABEL_SCOPE_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_label_scope.omf)
        set(LABEL_SCOPE_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_label_scope_linked.omf)
        add_custom_command(
            OUTPUT ${LABEL_SCOPE_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${LABEL_SCOPE_FIXTURE_P} -o ${LABEL_SCOPE_FIXTURE_S}
            DEPENDS pciigs ${LABEL_SCOPE_FIXTURE_P}
            COMMENT "pciigs: label_scope.p")
        add_custom_command(
            OUTPUT ${LABEL_SCOPE_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${LABEL_SCOPE_FIXTURE_S} -o ${LABEL_SCOPE_FIXTURE_OMF}
            DEPENDS asmiigs ${LABEL_SCOPE_FIXTURE_S}
            COMMENT "asmiigs: label_scope.s")
        add_custom_command(
            OUTPUT ${LABEL_SCOPE_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${LABEL_SCOPE_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${LABEL_SCOPE_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${LABEL_SCOPE_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + label_scope + rt")
        set(OMF_FIXTURE_LABEL_SCOPE_OUT ${LABEL_SCOPE_LINKED_OMF})
    endif()

    # with_multi: Phase 7 — WITH-multi-designator field routing (P2).
    set(OMF_FIXTURE_WITH_MULTI_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(WITH_MULTI_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_with_multi.p)
        set(WITH_MULTI_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_with_multi.s)
        set(WITH_MULTI_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_with_multi.omf)
        set(WITH_MULTI_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_with_multi_linked.omf)
        add_custom_command(
            OUTPUT ${WITH_MULTI_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${WITH_MULTI_FIXTURE_P} -o ${WITH_MULTI_FIXTURE_S}
            DEPENDS pciigs ${WITH_MULTI_FIXTURE_P}
            COMMENT "pciigs: with_multi.p")
        add_custom_command(
            OUTPUT ${WITH_MULTI_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${WITH_MULTI_FIXTURE_S} -o ${WITH_MULTI_FIXTURE_OMF}
            DEPENDS asmiigs ${WITH_MULTI_FIXTURE_S}
            COMMENT "asmiigs: with_multi.s")
        add_custom_command(
            OUTPUT ${WITH_MULTI_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${WITH_MULTI_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${WITH_MULTI_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${WITH_MULTI_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + with_multi + rt")
        set(OMF_FIXTURE_WITH_MULTI_OUT ${WITH_MULTI_LINKED_OMF})
    endif()

    # set_enum: Phase 6 — set-of-enum constructor with IDENT-of-constant
    # elements.  Pre-fix SET_CTOR ignored IDENT elements, bitmap was 0.
    set(OMF_FIXTURE_SET_ENUM_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(SET_ENUM_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_set_enum.p)
        set(SET_ENUM_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_set_enum.s)
        set(SET_ENUM_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_set_enum.omf)
        set(SET_ENUM_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_set_enum_linked.omf)
        add_custom_command(
            OUTPUT ${SET_ENUM_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${SET_ENUM_FIXTURE_P} -o ${SET_ENUM_FIXTURE_S}
            DEPENDS pciigs ${SET_ENUM_FIXTURE_P}
            COMMENT "pciigs: set_enum.p")
        add_custom_command(
            OUTPUT ${SET_ENUM_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${SET_ENUM_FIXTURE_S} -o ${SET_ENUM_FIXTURE_OMF}
            DEPENDS asmiigs ${SET_ENUM_FIXTURE_S}
            COMMENT "asmiigs: set_enum.s")
        add_custom_command(
            OUTPUT ${SET_ENUM_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${SET_ENUM_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${SET_ENUM_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${SET_ENUM_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + set_enum + rt")
        set(OMF_FIXTURE_SET_ENUM_OUT ${SET_ENUM_LINKED_OMF})
    endif()

    # proc_var: Phase 6 — proc-typed variable assignment + indirect call.
    set(OMF_FIXTURE_PROC_VAR_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(PROC_VAR_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_proc_var.p)
        set(PROC_VAR_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_proc_var.s)
        set(PROC_VAR_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_proc_var.omf)
        set(PROC_VAR_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_proc_var_linked.omf)
        add_custom_command(
            OUTPUT ${PROC_VAR_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${PROC_VAR_FIXTURE_P} -o ${PROC_VAR_FIXTURE_S}
            DEPENDS pciigs ${PROC_VAR_FIXTURE_P}
            COMMENT "pciigs: proc_var.p")
        add_custom_command(
            OUTPUT ${PROC_VAR_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${PROC_VAR_FIXTURE_S} -o ${PROC_VAR_FIXTURE_OMF}
            DEPENDS asmiigs ${PROC_VAR_FIXTURE_S}
            COMMENT "asmiigs: proc_var.s")
        add_custom_command(
            OUTPUT ${PROC_VAR_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${PROC_VAR_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${PROC_VAR_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${PROC_VAR_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + proc_var + rt")
        set(OMF_FIXTURE_PROC_VAR_OUT ${PROC_VAR_LINKED_OMF})
    endif()

    # variant_overlay: Phase 5 — variant record arm overlay regression.
    # Writes `i: integer` then reads back via the (c1, c2: char) arm.
    # Pre-fix arms stacked sequentially; post-fix arms share offset.
    set(OMF_FIXTURE_VARIANT_OVERLAY_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(VARIANT_OVERLAY_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_variant_overlay.p)
        set(VARIANT_OVERLAY_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_variant_overlay.s)
        set(VARIANT_OVERLAY_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_variant_overlay.omf)
        set(VARIANT_OVERLAY_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_variant_overlay_linked.omf)
        add_custom_command(
            OUTPUT ${VARIANT_OVERLAY_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${VARIANT_OVERLAY_FIXTURE_P} -o ${VARIANT_OVERLAY_FIXTURE_S}
            DEPENDS pciigs ${VARIANT_OVERLAY_FIXTURE_P}
            COMMENT "pciigs: variant_overlay.p")
        add_custom_command(
            OUTPUT ${VARIANT_OVERLAY_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${VARIANT_OVERLAY_FIXTURE_S} -o ${VARIANT_OVERLAY_FIXTURE_OMF}
            DEPENDS asmiigs ${VARIANT_OVERLAY_FIXTURE_S}
            COMMENT "asmiigs: variant_overlay.s")
        add_custom_command(
            OUTPUT ${VARIANT_OVERLAY_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${VARIANT_OVERLAY_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${VARIANT_OVERLAY_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${VARIANT_OVERLAY_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + variant_overlay + rt")
        set(OMF_FIXTURE_VARIANT_OVERLAY_OUT ${VARIANT_OVERLAY_LINKED_OMF})
    endif()

    # unit_type: cross-unit TYPE/REC import — record type with 3 integer
    # fields imported via `uses TypeUnit`.  Validates parser.c's REC handler
    # accumulates field offsets correctly (pre-fix all fields landed at
    # offset 6 because pc_type_add_field was called with NULL ftype on top
    # of an already-sized record).
    set(OMF_FIXTURE_UNIT_TYPE_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(TYPEUNIT_FIXTURE_P     ${OMF_FIXTURE_SRC_DIR}/TypeUnit.p)
        set(TYPEUNIT_FIXTURE_S     ${OMF_FIXTURE_OUT_DIR}/TypeUnit.s)
        set(TYPEUNIT_FIXTURE_OMF   ${OMF_FIXTURE_OUT_DIR}/TypeUnit.omf)
        set(TYPEUNIT_FIXTURE_SYM   ${OMF_FIXTURE_OUT_DIR}/TypeUnit.sym)
        set(UNIT_TYPE_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_unit_type.p)
        set(UNIT_TYPE_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_unit_type.s)
        set(UNIT_TYPE_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_unit_type.omf)
        set(UNIT_TYPE_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_unit_type_linked.omf)
        add_custom_command(
            OUTPUT ${TYPEUNIT_FIXTURE_S} ${TYPEUNIT_FIXTURE_SYM}
            COMMAND $<TARGET_FILE:pciigs> ${TYPEUNIT_FIXTURE_P} -o ${TYPEUNIT_FIXTURE_S}
            DEPENDS pciigs ${TYPEUNIT_FIXTURE_P}
            COMMENT "pciigs: TypeUnit.p -> TypeUnit.s + .sym")
        add_custom_command(
            OUTPUT ${TYPEUNIT_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${TYPEUNIT_FIXTURE_S} -o ${TYPEUNIT_FIXTURE_OMF}
            DEPENDS asmiigs ${TYPEUNIT_FIXTURE_S}
            COMMENT "asmiigs: TypeUnit.s")
        add_custom_command(
            OUTPUT ${UNIT_TYPE_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> -I ${OMF_FIXTURE_OUT_DIR}
                    ${UNIT_TYPE_FIXTURE_P} -o ${UNIT_TYPE_FIXTURE_S}
            DEPENDS pciigs ${UNIT_TYPE_FIXTURE_P} ${TYPEUNIT_FIXTURE_SYM}
            COMMENT "pciigs: exec_unit_type.p (uses TypeUnit)")
        add_custom_command(
            OUTPUT ${UNIT_TYPE_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${UNIT_TYPE_FIXTURE_S} -o ${UNIT_TYPE_FIXTURE_OMF}
            DEPENDS asmiigs ${UNIT_TYPE_FIXTURE_S}
            COMMENT "asmiigs: exec_unit_type.s")
        add_custom_command(
            OUTPUT ${UNIT_TYPE_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${UNIT_TYPE_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${UNIT_TYPE_FIXTURE_OMF}
                    ${TYPEUNIT_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF}   # ledger TST-11: FILE-level dep
                    ${UNIT_TYPE_FIXTURE_OMF} ${TYPEUNIT_FIXTURE_OMF}
            COMMENT "linkiigs: crt0 + exec_unit_type + TypeUnit + rt")
        set(OMF_FIXTURE_UNIT_TYPE_OUT ${UNIT_TYPE_LINKED_OMF})
    endif()

    # proc_param: function takes a function as parameter (procedural param).
    set(OMF_FIXTURE_PROC_PARAM_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(PROC_PARAM_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_proc_param.p)
        set(PROC_PARAM_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_proc_param.s)
        set(PROC_PARAM_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_proc_param.omf)
        set(PROC_PARAM_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_proc_param_linked.omf)
        add_custom_command(
            OUTPUT ${PROC_PARAM_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${PROC_PARAM_FIXTURE_P} -o ${PROC_PARAM_FIXTURE_S}
            DEPENDS pciigs ${PROC_PARAM_FIXTURE_P}
            COMMENT "pciigs: proc_param.p")
        add_custom_command(
            OUTPUT ${PROC_PARAM_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${PROC_PARAM_FIXTURE_S} -o ${PROC_PARAM_FIXTURE_OMF}
            DEPENDS asmiigs ${PROC_PARAM_FIXTURE_S}
            COMMENT "asmiigs: proc_param.s")
        add_custom_command(
            OUTPUT ${PROC_PARAM_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${PROC_PARAM_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${PROC_PARAM_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${PROC_PARAM_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + proc_param + rt")
        set(OMF_FIXTURE_PROC_PARAM_OUT ${PROC_PARAM_LINKED_OMF})
    endif()

    # string_ops: regression for Pascal ~INSERT / ~DELETE / ~FILLCHAR /
    # ~MOVELEFT / ~MOVERIGHT wraps (Phase 1 batch 2).
    set(OMF_FIXTURE_STRING_OPS_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(STRING_OPS_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_string_ops.p)
        set(STRING_OPS_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_string_ops.s)
        set(STRING_OPS_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_string_ops.omf)
        set(STRING_OPS_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_string_ops_linked.omf)
        add_custom_command(
            OUTPUT ${STRING_OPS_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${STRING_OPS_FIXTURE_P} -o ${STRING_OPS_FIXTURE_S}
            DEPENDS pciigs ${STRING_OPS_FIXTURE_P}
            COMMENT "pciigs: string_ops.p")
        add_custom_command(
            OUTPUT ${STRING_OPS_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${STRING_OPS_FIXTURE_S} -o ${STRING_OPS_FIXTURE_OMF}
            DEPENDS asmiigs ${STRING_OPS_FIXTURE_S}
            COMMENT "asmiigs: string_ops.s")
        add_custom_command(
            OUTPUT ${STRING_OPS_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${STRING_OPS_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${STRING_OPS_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${STRING_OPS_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + string_ops + rt")
        set(OMF_FIXTURE_STRING_OPS_OUT ${STRING_OPS_LINKED_OMF})
    endif()

    # dp_stress: regression for crt0 DP normalization + ~NEW wrap.
    # Deep procedure frame forces DP non-zero before new() calls; pre-fix
    # this triggered identical pointers from distinct new() calls.
    set(OMF_FIXTURE_DP_STRESS_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(DP_STRESS_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_dp_stress.p)
        set(DP_STRESS_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_dp_stress.s)
        set(DP_STRESS_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_dp_stress.omf)
        set(DP_STRESS_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_dp_stress_linked.omf)
        add_custom_command(
            OUTPUT ${DP_STRESS_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${DP_STRESS_FIXTURE_P} -o ${DP_STRESS_FIXTURE_S}
            DEPENDS pciigs ${DP_STRESS_FIXTURE_P}
            COMMENT "pciigs: dp_stress.p")
        add_custom_command(
            OUTPUT ${DP_STRESS_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${DP_STRESS_FIXTURE_S} -o ${DP_STRESS_FIXTURE_OMF}
            DEPENDS asmiigs ${DP_STRESS_FIXTURE_S}
            COMMENT "asmiigs: dp_stress.s")
        add_custom_command(
            OUTPUT ${DP_STRESS_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${DP_STRESS_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${DP_STRESS_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${DP_STRESS_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + dp_stress + rt")
        set(OMF_FIXTURE_DP_STRESS_OUT ${DP_STRESS_LINKED_OMF})
    endif()

    # proc_param_td: procedural param via TYPE alias (`type IntFun = function(...)`).
    set(OMF_FIXTURE_PROC_PARAM_TD_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(PROC_PARAM_TD_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_proc_param_td.p)
        set(PROC_PARAM_TD_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_proc_param_td.s)
        set(PROC_PARAM_TD_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_proc_param_td.omf)
        set(PROC_PARAM_TD_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_proc_param_td_linked.omf)
        add_custom_command(
            OUTPUT ${PROC_PARAM_TD_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${PROC_PARAM_TD_FIXTURE_P} -o ${PROC_PARAM_TD_FIXTURE_S}
            DEPENDS pciigs ${PROC_PARAM_TD_FIXTURE_P}
            COMMENT "pciigs: proc_param_td.p")
        add_custom_command(
            OUTPUT ${PROC_PARAM_TD_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${PROC_PARAM_TD_FIXTURE_S} -o ${PROC_PARAM_TD_FIXTURE_OMF}
            DEPENDS asmiigs ${PROC_PARAM_TD_FIXTURE_S}
            COMMENT "asmiigs: proc_param_td.s")
        add_custom_command(
            OUTPUT ${PROC_PARAM_TD_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${PROC_PARAM_TD_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${PROC_PARAM_TD_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${PROC_PARAM_TD_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + proc_param_td + rt")
        set(OMF_FIXTURE_PROC_PARAM_TD_OUT ${PROC_PARAM_TD_LINKED_OMF})
    endif()

    # set_val: SET passed by value (not VAR) — has5(s).
    set(OMF_FIXTURE_SET_VAL_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(SET_VAL_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_set_val.p)
        set(SET_VAL_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_set_val.s)
        set(SET_VAL_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_set_val.omf)
        set(SET_VAL_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_set_val_linked.omf)
        add_custom_command(
            OUTPUT ${SET_VAL_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${SET_VAL_FIXTURE_P} -o ${SET_VAL_FIXTURE_S}
            DEPENDS pciigs ${SET_VAL_FIXTURE_P}
            COMMENT "pciigs: set_val.p")
        add_custom_command(
            OUTPUT ${SET_VAL_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${SET_VAL_FIXTURE_S} -o ${SET_VAL_FIXTURE_OMF}
            DEPENDS asmiigs ${SET_VAL_FIXTURE_S}
            COMMENT "asmiigs: set_val.s")
        add_custom_command(
            OUTPUT ${SET_VAL_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${SET_VAL_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${SET_VAL_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${SET_VAL_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + set_val + rt")
        set(OMF_FIXTURE_SET_VAL_OUT ${SET_VAL_LINKED_OMF})
    endif()

    # func_set: function returning a SET.
    set(OMF_FIXTURE_FUNC_SET_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(FUNC_SET_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_func_set.p)
        set(FUNC_SET_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_func_set.s)
        set(FUNC_SET_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_func_set.omf)
        set(FUNC_SET_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_func_set_linked.omf)
        add_custom_command(
            OUTPUT ${FUNC_SET_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${FUNC_SET_FIXTURE_P} -o ${FUNC_SET_FIXTURE_S}
            DEPENDS pciigs ${FUNC_SET_FIXTURE_P}
            COMMENT "pciigs: func_set.p")
        add_custom_command(
            OUTPUT ${FUNC_SET_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${FUNC_SET_FIXTURE_S} -o ${FUNC_SET_FIXTURE_OMF}
            DEPENDS asmiigs ${FUNC_SET_FIXTURE_S}
            COMMENT "asmiigs: func_set.s")
        add_custom_command(
            OUTPUT ${FUNC_SET_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${FUNC_SET_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${FUNC_SET_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${FUNC_SET_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + func_set + rt")
        set(OMF_FIXTURE_FUNC_SET_OUT ${FUNC_SET_LINKED_OMF})
    endif()

    # rec_set: SET as a record field; assign and test membership.
    set(OMF_FIXTURE_REC_SET_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(REC_SET_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_rec_set.p)
        set(REC_SET_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_rec_set.s)
        set(REC_SET_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_rec_set.omf)
        set(REC_SET_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_rec_set_linked.omf)
        add_custom_command(
            OUTPUT ${REC_SET_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${REC_SET_FIXTURE_P} -o ${REC_SET_FIXTURE_S}
            DEPENDS pciigs ${REC_SET_FIXTURE_P}
            COMMENT "pciigs: rec_set.p")
        add_custom_command(
            OUTPUT ${REC_SET_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${REC_SET_FIXTURE_S} -o ${REC_SET_FIXTURE_OMF}
            DEPENDS asmiigs ${REC_SET_FIXTURE_S}
            COMMENT "asmiigs: rec_set.s")
        add_custom_command(
            OUTPUT ${REC_SET_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${REC_SET_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${REC_SET_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${REC_SET_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + rec_set + rt")
        set(OMF_FIXTURE_REC_SET_OUT ${REC_SET_LINKED_OMF})
    endif()

    # set_var: SET passed as VAR — procedure adds elements.
    set(OMF_FIXTURE_SET_VAR_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(SET_VAR_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_set_var.p)
        set(SET_VAR_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_set_var.s)
        set(SET_VAR_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_set_var.omf)
        set(SET_VAR_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_set_var_linked.omf)
        add_custom_command(
            OUTPUT ${SET_VAR_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${SET_VAR_FIXTURE_P} -o ${SET_VAR_FIXTURE_S}
            DEPENDS pciigs ${SET_VAR_FIXTURE_P}
            COMMENT "pciigs: set_var.p")
        add_custom_command(
            OUTPUT ${SET_VAR_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${SET_VAR_FIXTURE_S} -o ${SET_VAR_FIXTURE_OMF}
            DEPENDS asmiigs ${SET_VAR_FIXTURE_S}
            COMMENT "asmiigs: set_var.s")
        add_custom_command(
            OUTPUT ${SET_VAR_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${SET_VAR_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${SET_VAR_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${SET_VAR_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + set_var + rt")
        set(OMF_FIXTURE_SET_VAR_OUT ${SET_VAR_LINKED_OMF})
    endif()

    # with_str: WITH statement on record with string field.
    set(OMF_FIXTURE_WITH_STR_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(WITH_STR_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_with_str.p)
        set(WITH_STR_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_with_str.s)
        set(WITH_STR_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_with_str.omf)
        set(WITH_STR_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_with_str_linked.omf)
        add_custom_command(
            OUTPUT ${WITH_STR_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${WITH_STR_FIXTURE_P} -o ${WITH_STR_FIXTURE_S}
            DEPENDS pciigs ${WITH_STR_FIXTURE_P}
            COMMENT "pciigs: with_str.p")
        add_custom_command(
            OUTPUT ${WITH_STR_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${WITH_STR_FIXTURE_S} -o ${WITH_STR_FIXTURE_OMF}
            DEPENDS asmiigs ${WITH_STR_FIXTURE_S}
            COMMENT "asmiigs: with_str.s")
        add_custom_command(
            OUTPUT ${WITH_STR_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${WITH_STR_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${WITH_STR_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${WITH_STR_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + with_str + rt")
        set(OMF_FIXTURE_WITH_STR_OUT ${WITH_STR_LINKED_OMF})
    endif()

    # arr_rec_str: array of records with string field.  Wizardry-like.
    set(OMF_FIXTURE_ARR_REC_STR_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(ARR_REC_STR_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_arr_rec_str.p)
        set(ARR_REC_STR_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_arr_rec_str.s)
        set(ARR_REC_STR_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_arr_rec_str.omf)
        set(ARR_REC_STR_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_arr_rec_str_linked.omf)
        add_custom_command(
            OUTPUT ${ARR_REC_STR_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${ARR_REC_STR_FIXTURE_P} -o ${ARR_REC_STR_FIXTURE_S}
            DEPENDS pciigs ${ARR_REC_STR_FIXTURE_P}
            COMMENT "pciigs: arr_rec_str.p")
        add_custom_command(
            OUTPUT ${ARR_REC_STR_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${ARR_REC_STR_FIXTURE_S} -o ${ARR_REC_STR_FIXTURE_OMF}
            DEPENDS asmiigs ${ARR_REC_STR_FIXTURE_S}
            COMMENT "asmiigs: arr_rec_str.s")
        add_custom_command(
            OUTPUT ${ARR_REC_STR_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${ARR_REC_STR_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${ARR_REC_STR_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${ARR_REC_STR_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + arr_rec_str + rt")
        set(OMF_FIXTURE_ARR_REC_STR_OUT ${ARR_REC_STR_LINKED_OMF})
    endif()

    # ptr_str: pointer to string, deref via ^.
    set(OMF_FIXTURE_PTR_STR_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(PTR_STR_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_ptr_str.p)
        set(PTR_STR_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_ptr_str.s)
        set(PTR_STR_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_ptr_str.omf)
        set(PTR_STR_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_ptr_str_linked.omf)
        add_custom_command(
            OUTPUT ${PTR_STR_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${PTR_STR_FIXTURE_P} -o ${PTR_STR_FIXTURE_S}
            DEPENDS pciigs ${PTR_STR_FIXTURE_P}
            COMMENT "pciigs: ptr_str.p")
        add_custom_command(
            OUTPUT ${PTR_STR_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${PTR_STR_FIXTURE_S} -o ${PTR_STR_FIXTURE_OMF}
            DEPENDS asmiigs ${PTR_STR_FIXTURE_S}
            COMMENT "asmiigs: ptr_str.s")
        add_custom_command(
            OUTPUT ${PTR_STR_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${PTR_STR_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${PTR_STR_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${PTR_STR_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + ptr_str + rt")
        set(OMF_FIXTURE_PTR_STR_OUT ${PTR_STR_LINKED_OMF})
    endif()

    # arr_str: array of string[10] — index, write, read.
    set(OMF_FIXTURE_ARR_STR_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(ARR_STR_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_arr_str.p)
        set(ARR_STR_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_arr_str.s)
        set(ARR_STR_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_arr_str.omf)
        set(ARR_STR_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_arr_str_linked.omf)
        add_custom_command(
            OUTPUT ${ARR_STR_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${ARR_STR_FIXTURE_P} -o ${ARR_STR_FIXTURE_S}
            DEPENDS pciigs ${ARR_STR_FIXTURE_P}
            COMMENT "pciigs: arr_str.p")
        add_custom_command(
            OUTPUT ${ARR_STR_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${ARR_STR_FIXTURE_S} -o ${ARR_STR_FIXTURE_OMF}
            DEPENDS asmiigs ${ARR_STR_FIXTURE_S}
            COMMENT "asmiigs: arr_str.s")
        add_custom_command(
            OUTPUT ${ARR_STR_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${ARR_STR_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${ARR_STR_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${ARR_STR_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + arr_str + rt")
        set(OMF_FIXTURE_ARR_STR_OUT ${ARR_STR_LINKED_OMF})
    endif()

    # rec_str: record with string field, init/show via VAR param.
    set(OMF_FIXTURE_REC_STR_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(REC_STR_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_rec_str.p)
        set(REC_STR_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_rec_str.s)
        set(REC_STR_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_rec_str.omf)
        set(REC_STR_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_rec_str_linked.omf)
        add_custom_command(
            OUTPUT ${REC_STR_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${REC_STR_FIXTURE_P} -o ${REC_STR_FIXTURE_S}
            DEPENDS pciigs ${REC_STR_FIXTURE_P}
            COMMENT "pciigs: rec_str.p")
        add_custom_command(
            OUTPUT ${REC_STR_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${REC_STR_FIXTURE_S} -o ${REC_STR_FIXTURE_OMF}
            DEPENDS asmiigs ${REC_STR_FIXTURE_S}
            COMMENT "asmiigs: rec_str.s")
        add_custom_command(
            OUTPUT ${REC_STR_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${REC_STR_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${REC_STR_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${REC_STR_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + rec_str + rt")
        set(OMF_FIXTURE_REC_STR_OUT ${REC_STR_LINKED_OMF})
    endif()

    # strops1: combined string/function probes — double_str() and len_of()
    # using by-value string params and string returns.
    set(OMF_FIXTURE_STROPS1_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(STROPS1_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_strops1.p)
        set(STROPS1_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_strops1.s)
        set(STROPS1_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_strops1.omf)
        set(STROPS1_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_strops1_linked.omf)
        add_custom_command(
            OUTPUT ${STROPS1_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${STROPS1_FIXTURE_P} -o ${STROPS1_FIXTURE_S}
            DEPENDS pciigs ${STROPS1_FIXTURE_P}
            COMMENT "pciigs: strops1.p")
        add_custom_command(
            OUTPUT ${STROPS1_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${STROPS1_FIXTURE_S} -o ${STROPS1_FIXTURE_OMF}
            DEPENDS asmiigs ${STROPS1_FIXTURE_S}
            COMMENT "asmiigs: strops1.s")
        add_custom_command(
            OUTPUT ${STROPS1_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${STROPS1_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${STROPS1_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${STROPS1_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + strops1 + rt")
        set(OMF_FIXTURE_STROPS1_OUT ${STROPS1_LINKED_OMF})
    endif()

    # funcstr4: function returns its string param directly (no concat).
    set(OMF_FIXTURE_FUNCSTR4_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(FUNCSTR4_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_funcstr4.p)
        set(FUNCSTR4_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_funcstr4.s)
        set(FUNCSTR4_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_funcstr4.omf)
        set(FUNCSTR4_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_funcstr4_linked.omf)
        add_custom_command(
            OUTPUT ${FUNCSTR4_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${FUNCSTR4_FIXTURE_P} -o ${FUNCSTR4_FIXTURE_S}
            DEPENDS pciigs ${FUNCSTR4_FIXTURE_P}
            COMMENT "pciigs: funcstr4.p")
        add_custom_command(
            OUTPUT ${FUNCSTR4_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${FUNCSTR4_FIXTURE_S} -o ${FUNCSTR4_FIXTURE_OMF}
            DEPENDS asmiigs ${FUNCSTR4_FIXTURE_S}
            COMMENT "asmiigs: funcstr4.s")
        add_custom_command(
            OUTPUT ${FUNCSTR4_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${FUNCSTR4_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${FUNCSTR4_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${FUNCSTR4_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + funcstr4 + rt")
        set(OMF_FIXTURE_FUNCSTR4_OUT ${FUNCSTR4_LINKED_OMF})
    endif()

    # funcstr3: function returns concat of two literals (no params).
    set(OMF_FIXTURE_FUNCSTR3_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(FUNCSTR3_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_funcstr3.p)
        set(FUNCSTR3_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_funcstr3.s)
        set(FUNCSTR3_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_funcstr3.omf)
        set(FUNCSTR3_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_funcstr3_linked.omf)
        add_custom_command(
            OUTPUT ${FUNCSTR3_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${FUNCSTR3_FIXTURE_P} -o ${FUNCSTR3_FIXTURE_S}
            DEPENDS pciigs ${FUNCSTR3_FIXTURE_P}
            COMMENT "pciigs: funcstr3.p")
        add_custom_command(
            OUTPUT ${FUNCSTR3_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${FUNCSTR3_FIXTURE_S} -o ${FUNCSTR3_FIXTURE_OMF}
            DEPENDS asmiigs ${FUNCSTR3_FIXTURE_S}
            COMMENT "asmiigs: funcstr3.s")
        add_custom_command(
            OUTPUT ${FUNCSTR3_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${FUNCSTR3_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${FUNCSTR3_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${FUNCSTR3_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + funcstr3 + rt")
        set(OMF_FIXTURE_FUNCSTR3_OUT ${FUNCSTR3_LINKED_OMF})
    endif()

    # funcstr2: function returns string literal directly (no concat).
    set(OMF_FIXTURE_FUNCSTR2_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(FUNCSTR2_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_funcstr2.p)
        set(FUNCSTR2_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_funcstr2.s)
        set(FUNCSTR2_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_funcstr2.omf)
        set(FUNCSTR2_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_funcstr2_linked.omf)
        add_custom_command(
            OUTPUT ${FUNCSTR2_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${FUNCSTR2_FIXTURE_P} -o ${FUNCSTR2_FIXTURE_S}
            DEPENDS pciigs ${FUNCSTR2_FIXTURE_P}
            COMMENT "pciigs: funcstr2.p")
        add_custom_command(
            OUTPUT ${FUNCSTR2_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${FUNCSTR2_FIXTURE_S} -o ${FUNCSTR2_FIXTURE_OMF}
            DEPENDS asmiigs ${FUNCSTR2_FIXTURE_S}
            COMMENT "asmiigs: funcstr2.s")
        add_custom_command(
            OUTPUT ${FUNCSTR2_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${FUNCSTR2_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${FUNCSTR2_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${FUNCSTR2_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + funcstr2 + rt")
        set(OMF_FIXTURE_FUNCSTR2_OUT ${FUNCSTR2_LINKED_OMF})
    endif()

    # String concat probe: s := 'hi ' + 'there' without function call.
    set(OMF_FIXTURE_CONCAT1_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(CONCAT1_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_concat1.p)
        set(CONCAT1_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_concat1.s)
        set(CONCAT1_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_concat1.omf)
        set(CONCAT1_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_concat1_linked.omf)
        add_custom_command(
            OUTPUT ${CONCAT1_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${CONCAT1_FIXTURE_P} -o ${CONCAT1_FIXTURE_S}
            DEPENDS pciigs ${CONCAT1_FIXTURE_P}
            COMMENT "pciigs: concat1.p")
        add_custom_command(
            OUTPUT ${CONCAT1_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${CONCAT1_FIXTURE_S} -o ${CONCAT1_FIXTURE_OMF}
            DEPENDS asmiigs ${CONCAT1_FIXTURE_S}
            COMMENT "asmiigs: concat1.s")
        add_custom_command(
            OUTPUT ${CONCAT1_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${CONCAT1_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${CONCAT1_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${CONCAT1_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + concat1 + rt")
        set(OMF_FIXTURE_CONCAT1_OUT ${CONCAT1_LINKED_OMF})
    endif()

    # Function returning string.  ORCA-P / Borland feature.
    set(OMF_FIXTURE_FUNCSTR_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(FUNCSTR_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_funcstr.p)
        set(FUNCSTR_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_funcstr.s)
        set(FUNCSTR_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_funcstr.omf)
        set(FUNCSTR_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_funcstr_linked.omf)
        add_custom_command(
            OUTPUT ${FUNCSTR_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${FUNCSTR_FIXTURE_P} -o ${FUNCSTR_FIXTURE_S}
            DEPENDS pciigs ${FUNCSTR_FIXTURE_P}
            COMMENT "pciigs: funcstr.p")
        add_custom_command(
            OUTPUT ${FUNCSTR_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${FUNCSTR_FIXTURE_S} -o ${FUNCSTR_FIXTURE_OMF}
            DEPENDS asmiigs ${FUNCSTR_FIXTURE_S}
            COMMENT "asmiigs: funcstr.s")
        add_custom_command(
            OUTPUT ${FUNCSTR_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${FUNCSTR_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${FUNCSTR_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${FUNCSTR_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + funcstr + rt")
        set(OMF_FIXTURE_FUNCSTR_OUT ${FUNCSTR_LINKED_OMF})
    endif()

    # Negative consts and arithmetic edge cases (div, mod, abs).
    set(OMF_FIXTURE_NEGCONST_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(NEGCONST_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_negconst.p)
        set(NEGCONST_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_negconst.s)
        set(NEGCONST_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_negconst.omf)
        set(NEGCONST_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_negconst_linked.omf)
        add_custom_command(
            OUTPUT ${NEGCONST_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${NEGCONST_FIXTURE_P} -o ${NEGCONST_FIXTURE_S}
            DEPENDS pciigs ${NEGCONST_FIXTURE_P}
            COMMENT "pciigs: negconst.p")
        add_custom_command(
            OUTPUT ${NEGCONST_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${NEGCONST_FIXTURE_S} -o ${NEGCONST_FIXTURE_OMF}
            DEPENDS asmiigs ${NEGCONST_FIXTURE_S}
            COMMENT "asmiigs: negconst.s")
        add_custom_command(
            OUTPUT ${NEGCONST_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${NEGCONST_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${NEGCONST_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${NEGCONST_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + negconst + rt")
        set(OMF_FIXTURE_NEGCONST_OUT ${NEGCONST_LINKED_OMF})
    endif()

    # strparm2: simple by-value string param (length, write contents).
    set(OMF_FIXTURE_STRPARM2_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(STRPARM2_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_strparm2.p)
        set(STRPARM2_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_strparm2.s)
        set(STRPARM2_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_strparm2.omf)
        set(STRPARM2_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_strparm2_linked.omf)
        add_custom_command(
            OUTPUT ${STRPARM2_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${STRPARM2_FIXTURE_P} -o ${STRPARM2_FIXTURE_S}
            DEPENDS pciigs ${STRPARM2_FIXTURE_P}
            COMMENT "pciigs: strparm2.p")
        add_custom_command(
            OUTPUT ${STRPARM2_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${STRPARM2_FIXTURE_S} -o ${STRPARM2_FIXTURE_OMF}
            DEPENDS asmiigs ${STRPARM2_FIXTURE_S}
            COMMENT "asmiigs: strparm2.s")
        add_custom_command(
            OUTPUT ${STRPARM2_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${STRPARM2_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${STRPARM2_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${STRPARM2_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + strparm2 + rt")
        set(OMF_FIXTURE_STRPARM2_OUT ${STRPARM2_LINKED_OMF})
    endif()

    # String parameters: by-value (copy) and by-var (modify caller's).
    set(OMF_FIXTURE_STRPARM_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(STRPARM_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_strparm.p)
        set(STRPARM_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_strparm.s)
        set(STRPARM_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_strparm.omf)
        set(STRPARM_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_strparm_linked.omf)
        add_custom_command(
            OUTPUT ${STRPARM_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${STRPARM_FIXTURE_P} -o ${STRPARM_FIXTURE_S}
            DEPENDS pciigs ${STRPARM_FIXTURE_P}
            COMMENT "pciigs: strparm.p")
        add_custom_command(
            OUTPUT ${STRPARM_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${STRPARM_FIXTURE_S} -o ${STRPARM_FIXTURE_OMF}
            DEPENDS asmiigs ${STRPARM_FIXTURE_S}
            COMMENT "asmiigs: strparm.s")
        add_custom_command(
            OUTPUT ${STRPARM_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${STRPARM_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${STRPARM_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${STRPARM_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + strparm + rt")
        set(OMF_FIXTURE_STRPARM_OUT ${STRPARM_LINKED_OMF})
    endif()

    # Function returning record: makept(a,b) returns Point with x=a, y=b.
    set(OMF_FIXTURE_FUNCREC_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(FUNCREC_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_funcrec.p)
        set(FUNCREC_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_funcrec.s)
        set(FUNCREC_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_funcrec.omf)
        set(FUNCREC_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_funcrec_linked.omf)
        add_custom_command(
            OUTPUT ${FUNCREC_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${FUNCREC_FIXTURE_P} -o ${FUNCREC_FIXTURE_S}
            DEPENDS pciigs ${FUNCREC_FIXTURE_P}
            COMMENT "pciigs: funcrec.p")
        add_custom_command(
            OUTPUT ${FUNCREC_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${FUNCREC_FIXTURE_S} -o ${FUNCREC_FIXTURE_OMF}
            DEPENDS asmiigs ${FUNCREC_FIXTURE_S}
            COMMENT "asmiigs: funcrec.s")
        add_custom_command(
            OUTPUT ${FUNCREC_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${FUNCREC_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${FUNCREC_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${FUNCREC_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + funcrec + rt")
        set(OMF_FIXTURE_FUNCREC_OUT ${FUNCREC_LINKED_OMF})
    endif()

    # Variant record: tagged union with int / char branches.
    set(OMF_FIXTURE_VARIANT1_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(VARIANT1_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_variant1.p)
        set(VARIANT1_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_variant1.s)
        set(VARIANT1_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_variant1.omf)
        set(VARIANT1_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_variant1_linked.omf)
        add_custom_command(
            OUTPUT ${VARIANT1_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${VARIANT1_FIXTURE_P} -o ${VARIANT1_FIXTURE_S}
            DEPENDS pciigs ${VARIANT1_FIXTURE_P}
            COMMENT "pciigs: variant1.p")
        add_custom_command(
            OUTPUT ${VARIANT1_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${VARIANT1_FIXTURE_S} -o ${VARIANT1_FIXTURE_OMF}
            DEPENDS asmiigs ${VARIANT1_FIXTURE_S}
            COMMENT "asmiigs: variant1.s")
        add_custom_command(
            OUTPUT ${VARIANT1_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${VARIANT1_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${VARIANT1_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${VARIANT1_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + variant1 + rt")
        set(OMF_FIXTURE_VARIANT1_OUT ${VARIANT1_LINKED_OMF})
    endif()

    # FOR with char loop variable: for c := 'A' to 'F'.
    set(OMF_FIXTURE_FORCHAR_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(FORCHAR_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_forchar.p)
        set(FORCHAR_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_forchar.s)
        set(FORCHAR_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_forchar.omf)
        set(FORCHAR_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_forchar_linked.omf)
        add_custom_command(
            OUTPUT ${FORCHAR_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${FORCHAR_FIXTURE_P} -o ${FORCHAR_FIXTURE_S}
            DEPENDS pciigs ${FORCHAR_FIXTURE_P}
            COMMENT "pciigs: forchar.p")
        add_custom_command(
            OUTPUT ${FORCHAR_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${FORCHAR_FIXTURE_S} -o ${FORCHAR_FIXTURE_OMF}
            DEPENDS asmiigs ${FORCHAR_FIXTURE_S}
            COMMENT "asmiigs: forchar.s")
        add_custom_command(
            OUTPUT ${FORCHAR_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${FORCHAR_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${FORCHAR_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${FORCHAR_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + forchar + rt")
        set(OMF_FIXTURE_FORCHAR_OUT ${FORCHAR_LINKED_OMF})
    endif()

    # const_str: const string + string assignment.
    # Pre-fix: pciigs's PC_SYM_CONSTANT path only handled int consts;
    # `s := T` for string T did BLKMOV from address $0000 (silent
    # zero-page garbage).  Fix: register string consts as static
    # strings + load_string at the IDENT site.
    set(OMF_FIXTURE_CONST_STR_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(CONST_STR_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_const_str.p)
        set(CONST_STR_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_const_str.s)
        set(CONST_STR_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_const_str.omf)
        set(CONST_STR_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_const_str_linked.omf)
        add_custom_command(
            OUTPUT ${CONST_STR_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${CONST_STR_FIXTURE_P} -o ${CONST_STR_FIXTURE_S}
            DEPENDS pciigs ${CONST_STR_FIXTURE_P}
            COMMENT "pciigs: const_str.p")
        add_custom_command(
            OUTPUT ${CONST_STR_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${CONST_STR_FIXTURE_S} -o ${CONST_STR_FIXTURE_OMF}
            DEPENDS asmiigs ${CONST_STR_FIXTURE_S}
            COMMENT "asmiigs: const_str.s")
        add_custom_command(
            OUTPUT ${CONST_STR_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${CONST_STR_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${CONST_STR_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${CONST_STR_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + const_str + rt")
        set(OMF_FIXTURE_CONST_STR_OUT ${CONST_STR_LINKED_OMF})
    endif()

    # setchar5: test bare string output to see if assignment works at all.
    set(OMF_FIXTURE_SETCHAR5_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(SETCHAR5_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_setchar5.p)
        set(SETCHAR5_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_setchar5.s)
        set(SETCHAR5_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_setchar5.omf)
        set(SETCHAR5_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_setchar5_linked.omf)
        add_custom_command(
            OUTPUT ${SETCHAR5_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${SETCHAR5_FIXTURE_P} -o ${SETCHAR5_FIXTURE_S}
            DEPENDS pciigs ${SETCHAR5_FIXTURE_P}
            COMMENT "pciigs: setchar5.p")
        add_custom_command(
            OUTPUT ${SETCHAR5_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${SETCHAR5_FIXTURE_S} -o ${SETCHAR5_FIXTURE_OMF}
            DEPENDS asmiigs ${SETCHAR5_FIXTURE_S}
            COMMENT "asmiigs: setchar5.s")
        add_custom_command(
            OUTPUT ${SETCHAR5_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${SETCHAR5_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${SETCHAR5_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${SETCHAR5_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + setchar5 + rt")
        set(OMF_FIXTURE_SETCHAR5_OUT ${SETCHAR5_LINKED_OMF})
    endif()

    # setchar4: test ord() on string indexing to determine if write(char) or s[i] is broken.
    set(OMF_FIXTURE_SETCHAR4_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(SETCHAR4_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_setchar4.p)
        set(SETCHAR4_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_setchar4.s)
        set(SETCHAR4_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_setchar4.omf)
        set(SETCHAR4_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_setchar4_linked.omf)
        add_custom_command(
            OUTPUT ${SETCHAR4_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${SETCHAR4_FIXTURE_P} -o ${SETCHAR4_FIXTURE_S}
            DEPENDS pciigs ${SETCHAR4_FIXTURE_P}
            COMMENT "pciigs: setchar4.p")
        add_custom_command(
            OUTPUT ${SETCHAR4_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${SETCHAR4_FIXTURE_S} -o ${SETCHAR4_FIXTURE_OMF}
            DEPENDS asmiigs ${SETCHAR4_FIXTURE_S}
            COMMENT "asmiigs: setchar4.s")
        add_custom_command(
            OUTPUT ${SETCHAR4_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${SETCHAR4_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${SETCHAR4_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${SETCHAR4_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + setchar4 + rt")
        set(OMF_FIXTURE_SETCHAR4_OUT ${SETCHAR4_LINKED_OMF})
    endif()

    # setchar3: diagnostic — print each char of a string via s[i].
    set(OMF_FIXTURE_SETCHAR3_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(SETCHAR3_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_setchar3.p)
        set(SETCHAR3_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_setchar3.s)
        set(SETCHAR3_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_setchar3.omf)
        set(SETCHAR3_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_setchar3_linked.omf)
        add_custom_command(
            OUTPUT ${SETCHAR3_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${SETCHAR3_FIXTURE_P} -o ${SETCHAR3_FIXTURE_S}
            DEPENDS pciigs ${SETCHAR3_FIXTURE_P}
            COMMENT "pciigs: setchar3.p")
        add_custom_command(
            OUTPUT ${SETCHAR3_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${SETCHAR3_FIXTURE_S} -o ${SETCHAR3_FIXTURE_OMF}
            DEPENDS asmiigs ${SETCHAR3_FIXTURE_S}
            COMMENT "asmiigs: setchar3.s")
        add_custom_command(
            OUTPUT ${SETCHAR3_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${SETCHAR3_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${SETCHAR3_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${SETCHAR3_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + setchar3 + rt")
        set(OMF_FIXTURE_SETCHAR3_OUT ${SETCHAR3_LINKED_OMF})
    endif()

    # setchar2: diagnostic version of setchar with explicit prints.
    set(OMF_FIXTURE_SETCHAR2_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(SETCHAR2_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_setchar2.p)
        set(SETCHAR2_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_setchar2.s)
        set(SETCHAR2_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_setchar2.omf)
        set(SETCHAR2_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_setchar2_linked.omf)
        add_custom_command(
            OUTPUT ${SETCHAR2_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${SETCHAR2_FIXTURE_P} -o ${SETCHAR2_FIXTURE_S}
            DEPENDS pciigs ${SETCHAR2_FIXTURE_P}
            COMMENT "pciigs: setchar2.p")
        add_custom_command(
            OUTPUT ${SETCHAR2_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${SETCHAR2_FIXTURE_S} -o ${SETCHAR2_FIXTURE_OMF}
            DEPENDS asmiigs ${SETCHAR2_FIXTURE_S}
            COMMENT "asmiigs: setchar2.s")
        add_custom_command(
            OUTPUT ${SETCHAR2_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${SETCHAR2_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${SETCHAR2_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${SETCHAR2_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + setchar2 + rt")
        set(OMF_FIXTURE_SETCHAR2_OUT ${SETCHAR2_LINKED_OMF})
    endif()

    # Char-set membership: count vowels in a string via SET OF CHAR.
    set(OMF_FIXTURE_SETCHAR_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(SETCHAR_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_setchar.p)
        set(SETCHAR_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_setchar.s)
        set(SETCHAR_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_setchar.omf)
        set(SETCHAR_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_setchar_linked.omf)
        add_custom_command(
            OUTPUT ${SETCHAR_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${SETCHAR_FIXTURE_P} -o ${SETCHAR_FIXTURE_S}
            DEPENDS pciigs ${SETCHAR_FIXTURE_P}
            COMMENT "pciigs: setchar.p")
        add_custom_command(
            OUTPUT ${SETCHAR_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${SETCHAR_FIXTURE_S} -o ${SETCHAR_FIXTURE_OMF}
            DEPENDS asmiigs ${SETCHAR_FIXTURE_S}
            COMMENT "asmiigs: setchar.s")
        add_custom_command(
            OUTPUT ${SETCHAR_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${SETCHAR_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${SETCHAR_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${SETCHAR_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + setchar + rt")
        set(OMF_FIXTURE_SETCHAR_OUT ${SETCHAR_LINKED_OMF})
    endif()

    # CASE with range labels (1..3, 4..7, 8..10).
    set(OMF_FIXTURE_CASERNG_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(CASERNG_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_caserng.p)
        set(CASERNG_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_caserng.s)
        set(CASERNG_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_caserng.omf)
        set(CASERNG_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_caserng_linked.omf)
        add_custom_command(
            OUTPUT ${CASERNG_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${CASERNG_FIXTURE_P} -o ${CASERNG_FIXTURE_S}
            DEPENDS pciigs ${CASERNG_FIXTURE_P}
            COMMENT "pciigs: caserng.p")
        add_custom_command(
            OUTPUT ${CASERNG_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${CASERNG_FIXTURE_S} -o ${CASERNG_FIXTURE_OMF}
            DEPENDS asmiigs ${CASERNG_FIXTURE_S}
            COMMENT "asmiigs: caserng.s")
        add_custom_command(
            OUTPUT ${CASERNG_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${CASERNG_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${CASERNG_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${CASERNG_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + caserng + rt")
        set(OMF_FIXTURE_CASERNG_OUT ${CASERNG_LINKED_OMF})
    endif()

    # Enum used as array index and case label.  Wizardry-like.
    set(OMF_FIXTURE_ENUM2_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(ENUM2_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_enum2.p)
        set(ENUM2_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_enum2.s)
        set(ENUM2_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_enum2.omf)
        set(ENUM2_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_enum2_linked.omf)
        add_custom_command(
            OUTPUT ${ENUM2_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${ENUM2_FIXTURE_P} -o ${ENUM2_FIXTURE_S}
            DEPENDS pciigs ${ENUM2_FIXTURE_P}
            COMMENT "pciigs: enum2.p")
        add_custom_command(
            OUTPUT ${ENUM2_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${ENUM2_FIXTURE_S} -o ${ENUM2_FIXTURE_OMF}
            DEPENDS asmiigs ${ENUM2_FIXTURE_S}
            COMMENT "asmiigs: enum2.s")
        add_custom_command(
            OUTPUT ${ENUM2_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${ENUM2_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${ENUM2_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${ENUM2_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + enum2 + rt")
        set(OMF_FIXTURE_ENUM2_OUT ${ENUM2_LINKED_OMF})
    endif()

    # Enumerated type with ord().  CharClass = (F,M,C,T) → ord 0..3.
    set(OMF_FIXTURE_ENUM1_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(ENUM1_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_enum1.p)
        set(ENUM1_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_enum1.s)
        set(ENUM1_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_enum1.omf)
        set(ENUM1_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_enum1_linked.omf)
        add_custom_command(
            OUTPUT ${ENUM1_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${ENUM1_FIXTURE_P} -o ${ENUM1_FIXTURE_S}
            DEPENDS pciigs ${ENUM1_FIXTURE_P}
            COMMENT "pciigs: enum1.p")
        add_custom_command(
            OUTPUT ${ENUM1_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${ENUM1_FIXTURE_S} -o ${ENUM1_FIXTURE_OMF}
            DEPENDS asmiigs ${ENUM1_FIXTURE_S}
            COMMENT "asmiigs: enum1.s")
        add_custom_command(
            OUTPUT ${ENUM1_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${ENUM1_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${ENUM1_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${ENUM1_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + enum1 + rt")
        set(OMF_FIXTURE_ENUM1_OUT ${ENUM1_LINKED_OMF})
    endif()

    # arrrec_v4: trace points inside heal2 to diagnose v3 failure.
    set(OMF_FIXTURE_ARRREC_V4_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(ARRREC_V4_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_arrrec_v4.p)
        set(ARRREC_V4_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_v4.s)
        set(ARRREC_V4_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_v4.omf)
        set(ARRREC_V4_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_v4_linked.omf)
        add_custom_command(
            OUTPUT ${ARRREC_V4_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${ARRREC_V4_FIXTURE_P} -o ${ARRREC_V4_FIXTURE_S}
            DEPENDS pciigs ${ARRREC_V4_FIXTURE_P}
            COMMENT "pciigs: arrrec_v4.p")
        add_custom_command(
            OUTPUT ${ARRREC_V4_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${ARRREC_V4_FIXTURE_S} -o ${ARRREC_V4_FIXTURE_OMF}
            DEPENDS asmiigs ${ARRREC_V4_FIXTURE_S}
            COMMENT "asmiigs: arrrec_v4.s")
        add_custom_command(
            OUTPUT ${ARRREC_V4_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${ARRREC_V4_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${ARRREC_V4_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${ARRREC_V4_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + arrrec_v4 + rt")
        set(OMF_FIXTURE_ARRREC_V4_OUT ${ARRREC_V4_LINKED_OMF})
    endif()

    # arrrec_v3: outer-for + direct VAR-array write (no inner-for).
    set(OMF_FIXTURE_ARRREC_V3_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(ARRREC_V3_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_arrrec_v3.p)
        set(ARRREC_V3_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_v3.s)
        set(ARRREC_V3_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_v3.omf)
        set(ARRREC_V3_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_v3_linked.omf)
        add_custom_command(
            OUTPUT ${ARRREC_V3_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${ARRREC_V3_FIXTURE_P} -o ${ARRREC_V3_FIXTURE_S}
            DEPENDS pciigs ${ARRREC_V3_FIXTURE_P}
            COMMENT "pciigs: arrrec_v3.p")
        add_custom_command(
            OUTPUT ${ARRREC_V3_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${ARRREC_V3_FIXTURE_S} -o ${ARRREC_V3_FIXTURE_OMF}
            DEPENDS asmiigs ${ARRREC_V3_FIXTURE_S}
            COMMENT "asmiigs: arrrec_v3.s")
        add_custom_command(
            OUTPUT ${ARRREC_V3_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${ARRREC_V3_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${ARRREC_V3_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${ARRREC_V3_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + arrrec_v3 + rt")
        set(OMF_FIXTURE_ARRREC_V3_OUT ${ARRREC_V3_LINKED_OMF})
    endif()

    # arrrec_v2: arrrec minus the str:=-1 write to isolate.
    set(OMF_FIXTURE_ARRREC_V2_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(ARRREC_V2_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_arrrec_v2.p)
        set(ARRREC_V2_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_v2.s)
        set(ARRREC_V2_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_v2.omf)
        set(ARRREC_V2_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_v2_linked.omf)
        add_custom_command(
            OUTPUT ${ARRREC_V2_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${ARRREC_V2_FIXTURE_P} -o ${ARRREC_V2_FIXTURE_S}
            DEPENDS pciigs ${ARRREC_V2_FIXTURE_P}
            COMMENT "pciigs: arrrec_v2.p")
        add_custom_command(
            OUTPUT ${ARRREC_V2_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${ARRREC_V2_FIXTURE_S} -o ${ARRREC_V2_FIXTURE_OMF}
            DEPENDS asmiigs ${ARRREC_V2_FIXTURE_S}
            COMMENT "asmiigs: arrrec_v2.s")
        add_custom_command(
            OUTPUT ${ARRREC_V2_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${ARRREC_V2_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${ARRREC_V2_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${ARRREC_V2_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + arrrec_v2 + rt")
        set(OMF_FIXTURE_ARRREC_V2_OUT ${ARRREC_V2_LINKED_OMF})
    endif()

    # Find-max-then-write probe (between mid and full arrrec test).
    set(OMF_FIXTURE_ARRREC_MAX_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(ARRREC_MAX_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_arrrec_max.p)
        set(ARRREC_MAX_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_max.s)
        set(ARRREC_MAX_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_max.omf)
        set(ARRREC_MAX_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_max_linked.omf)
        add_custom_command(
            OUTPUT ${ARRREC_MAX_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${ARRREC_MAX_FIXTURE_P} -o ${ARRREC_MAX_FIXTURE_S}
            DEPENDS pciigs ${ARRREC_MAX_FIXTURE_P}
            COMMENT "pciigs: arrrec_max.p")
        add_custom_command(
            OUTPUT ${ARRREC_MAX_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${ARRREC_MAX_FIXTURE_S} -o ${ARRREC_MAX_FIXTURE_OMF}
            DEPENDS asmiigs ${ARRREC_MAX_FIXTURE_S}
            COMMENT "asmiigs: arrrec_max.s")
        add_custom_command(
            OUTPUT ${ARRREC_MAX_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${ARRREC_MAX_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${ARRREC_MAX_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${ARRREC_MAX_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + arrrec_max + rt")
        set(OMF_FIXTURE_ARRREC_MAX_OUT ${ARRREC_MAX_LINKED_OMF})
    endif()

    # Intermediate array-of-records: FOR loop + conditional inside proc.
    set(OMF_FIXTURE_ARRREC_MID_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(ARRREC_MID_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_arrrec_mid.p)
        set(ARRREC_MID_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_mid.s)
        set(ARRREC_MID_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_mid.omf)
        set(ARRREC_MID_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_mid_linked.omf)
        add_custom_command(
            OUTPUT ${ARRREC_MID_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${ARRREC_MID_FIXTURE_P} -o ${ARRREC_MID_FIXTURE_S}
            DEPENDS pciigs ${ARRREC_MID_FIXTURE_P}
            COMMENT "pciigs: arrrec_mid.p")
        add_custom_command(
            OUTPUT ${ARRREC_MID_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${ARRREC_MID_FIXTURE_S} -o ${ARRREC_MID_FIXTURE_OMF}
            DEPENDS asmiigs ${ARRREC_MID_FIXTURE_S}
            COMMENT "asmiigs: arrrec_mid.s")
        add_custom_command(
            OUTPUT ${ARRREC_MID_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${ARRREC_MID_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${ARRREC_MID_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${ARRREC_MID_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + arrrec_mid + rt")
        set(OMF_FIXTURE_ARRREC_MID_OUT ${ARRREC_MID_LINKED_OMF})
    endif()

    # Minimal array-of-records VAR-param store probe.
    set(OMF_FIXTURE_ARRREC_MIN_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(ARRREC_MIN_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_arrrec_min.p)
        set(ARRREC_MIN_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_min.s)
        set(ARRREC_MIN_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_min.omf)
        set(ARRREC_MIN_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_min_linked.omf)
        add_custom_command(
            OUTPUT ${ARRREC_MIN_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${ARRREC_MIN_FIXTURE_P} -o ${ARRREC_MIN_FIXTURE_S}
            DEPENDS pciigs ${ARRREC_MIN_FIXTURE_P}
            COMMENT "pciigs: arrrec_min.p")
        add_custom_command(
            OUTPUT ${ARRREC_MIN_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${ARRREC_MIN_FIXTURE_S} -o ${ARRREC_MIN_FIXTURE_OMF}
            DEPENDS asmiigs ${ARRREC_MIN_FIXTURE_S}
            COMMENT "asmiigs: arrrec_min.s")
        add_custom_command(
            OUTPUT ${ARRREC_MIN_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${ARRREC_MIN_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${ARRREC_MIN_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${ARRREC_MIN_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + arrrec_min + rt")
        set(OMF_FIXTURE_ARRREC_MIN_OUT ${ARRREC_MIN_LINKED_OMF})
    endif()

    # Array-of-records: party-of-characters Wizardry-like scenario.
    # Tests x[i].field load/store, VAR-param array passing, and
    # nested loops with array index + record field.
    set(OMF_FIXTURE_ARRREC_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(ARRREC_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_arrrec.p)
        set(ARRREC_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_arrrec.s)
        set(ARRREC_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_arrrec.omf)
        set(ARRREC_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_arrrec_linked.omf)
        add_custom_command(
            OUTPUT ${ARRREC_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${ARRREC_FIXTURE_P} -o ${ARRREC_FIXTURE_S}
            DEPENDS pciigs ${ARRREC_FIXTURE_P}
            COMMENT "pciigs: arrrec.p")
        add_custom_command(
            OUTPUT ${ARRREC_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${ARRREC_FIXTURE_S} -o ${ARRREC_FIXTURE_OMF}
            DEPENDS asmiigs ${ARRREC_FIXTURE_S}
            COMMENT "asmiigs: arrrec.s")
        add_custom_command(
            OUTPUT ${ARRREC_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${ARRREC_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${ARRREC_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${ARRREC_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + arrrec + rt")
        set(OMF_FIXTURE_ARRREC_OUT ${ARRREC_LINKED_OMF})
    endif()

    # FOR DOWNTO loop with longint multiplication.
    # 10! = 3,628,800 — needs 32-bit arithmetic via ~MUL32.
    set(OMF_FIXTURE_FORDOWN_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(FORDOWN_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_fordown.p)
        set(FORDOWN_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_fordown.s)
        set(FORDOWN_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_fordown.omf)
        set(FORDOWN_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_fordown_linked.omf)
        add_custom_command(
            OUTPUT ${FORDOWN_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${FORDOWN_FIXTURE_P} -o ${FORDOWN_FIXTURE_S}
            DEPENDS pciigs ${FORDOWN_FIXTURE_P}
            COMMENT "pciigs: fordown.p")
        add_custom_command(
            OUTPUT ${FORDOWN_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${FORDOWN_FIXTURE_S} -o ${FORDOWN_FIXTURE_OMF}
            DEPENDS asmiigs ${FORDOWN_FIXTURE_S}
            COMMENT "asmiigs: fordown.s")
        add_custom_command(
            OUTPUT ${FORDOWN_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${FORDOWN_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${FORDOWN_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${FORDOWN_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + fordown + rt")
        set(OMF_FIXTURE_FORDOWN_OUT ${FORDOWN_LINKED_OMF})
    endif()

    # REPEAT...UNTIL loop with set membership test.  Skip 1,4,7;
    # sum 1..10 minus those = 44.  Tests REPEAT loop control flow
    # (post-test) and `n IN set` operator codegen.
    set(OMF_FIXTURE_REPEAT1_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(REPEAT1_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_repeat1.p)
        set(REPEAT1_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_repeat1.s)
        set(REPEAT1_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_repeat1.omf)
        set(REPEAT1_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_repeat1_linked.omf)
        add_custom_command(
            OUTPUT ${REPEAT1_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${REPEAT1_FIXTURE_P} -o ${REPEAT1_FIXTURE_S}
            DEPENDS pciigs ${REPEAT1_FIXTURE_P}
            COMMENT "pciigs: repeat1.p")
        add_custom_command(
            OUTPUT ${REPEAT1_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${REPEAT1_FIXTURE_S} -o ${REPEAT1_FIXTURE_OMF}
            DEPENDS asmiigs ${REPEAT1_FIXTURE_S}
            COMMENT "asmiigs: repeat1.s")
        add_custom_command(
            OUTPUT ${REPEAT1_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${REPEAT1_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${REPEAT1_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${REPEAT1_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + repeat1 + rt")
        set(OMF_FIXTURE_REPEAT1_OUT ${REPEAT1_LINKED_OMF})
    endif()

    # WITH statement: shortcut record-field access via `with rec do`.
    # Heavily used in GS/OS source.  Tests that field references inside
    # the WITH block resolve correctly via the with-record context.
    set(OMF_FIXTURE_WITH1_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(WITH1_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_with1.p)
        set(WITH1_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_with1.s)
        set(WITH1_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_with1.omf)
        set(WITH1_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_with1_linked.omf)
        add_custom_command(
            OUTPUT ${WITH1_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${WITH1_FIXTURE_P} -o ${WITH1_FIXTURE_S}
            DEPENDS pciigs ${WITH1_FIXTURE_P}
            COMMENT "pciigs: with1.p")
        add_custom_command(
            OUTPUT ${WITH1_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${WITH1_FIXTURE_S} -o ${WITH1_FIXTURE_OMF}
            DEPENDS asmiigs ${WITH1_FIXTURE_S}
            COMMENT "asmiigs: with1.s")
        add_custom_command(
            OUTPUT ${WITH1_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${WITH1_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${WITH1_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${WITH1_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + with1 + rt")
        set(OMF_FIXTURE_WITH1_OUT ${WITH1_LINKED_OMF})
    endif()

    # Linked list: build a 3-node singly-linked list, traverse with
    # WHILE p<>nil, sum the values.  Combines record-with-pointer,
    # multiple NEW allocs, ^.field access, NIL comparison, WHILE loop.
    set(OMF_FIXTURE_LINKLIST_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(LINKLIST_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_linklist.p)
        set(LINKLIST_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_linklist.s)
        set(LINKLIST_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_linklist.omf)
        set(LINKLIST_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_linklist_linked.omf)
        add_custom_command(
            OUTPUT ${LINKLIST_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${LINKLIST_FIXTURE_P} -o ${LINKLIST_FIXTURE_S}
            DEPENDS pciigs ${LINKLIST_FIXTURE_P}
            COMMENT "pciigs: linklist.p")
        add_custom_command(
            OUTPUT ${LINKLIST_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${LINKLIST_FIXTURE_S} -o ${LINKLIST_FIXTURE_OMF}
            DEPENDS asmiigs ${LINKLIST_FIXTURE_S}
            COMMENT "asmiigs: linklist.s")
        add_custom_command(
            OUTPUT ${LINKLIST_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${LINKLIST_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${LINKLIST_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${LINKLIST_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + linklist + rt")
        set(OMF_FIXTURE_LINKLIST_OUT ${LINKLIST_LINKED_OMF})
    endif()

    # FORWARD + mutual recursion: function is_even calls is_odd, which
    # calls is_even.  Exercises FORWARD declaration resolution and
    # mutual references through a forward-only call graph.
    set(OMF_FIXTURE_FWD1_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(FWD1_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_fwd1.p)
        set(FWD1_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_fwd1.s)
        set(FWD1_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_fwd1.omf)
        set(FWD1_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_fwd1_linked.omf)
        add_custom_command(
            OUTPUT ${FWD1_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${FWD1_FIXTURE_P} -o ${FWD1_FIXTURE_S}
            DEPENDS pciigs ${FWD1_FIXTURE_P}
            COMMENT "pciigs: fwd1.p")
        add_custom_command(
            OUTPUT ${FWD1_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${FWD1_FIXTURE_S} -o ${FWD1_FIXTURE_OMF}
            DEPENDS asmiigs ${FWD1_FIXTURE_S}
            COMMENT "asmiigs: fwd1.s")
        add_custom_command(
            OUTPUT ${FWD1_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${FWD1_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${FWD1_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${FWD1_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + fwd1 + rt")
        set(OMF_FIXTURE_FWD1_OUT ${FWD1_LINKED_OMF})
    endif()

    # Pointer fixture: two ^integer allocs via NEW, write/read via ^,
    # dispose.  Exercises NewHandle stub, ^ deref load + store paths.
    set(OMF_FIXTURE_PTR1_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(PTR1_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_ptr1.p)
        set(PTR1_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_ptr1.s)
        set(PTR1_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_ptr1.omf)
        set(PTR1_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_ptr1_linked.omf)
        add_custom_command(
            OUTPUT ${PTR1_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${PTR1_FIXTURE_P} -o ${PTR1_FIXTURE_S}
            DEPENDS pciigs ${PTR1_FIXTURE_P}
            COMMENT "pciigs: ptr1.p")
        add_custom_command(
            OUTPUT ${PTR1_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${PTR1_FIXTURE_S} -o ${PTR1_FIXTURE_OMF}
            DEPENDS asmiigs ${PTR1_FIXTURE_S}
            COMMENT "asmiigs: ptr1.s")
        add_custom_command(
            OUTPUT ${PTR1_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${PTR1_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${PTR1_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${PTR1_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + ptr1 + rt")
        set(OMF_FIXTURE_PTR1_OUT ${PTR1_LINKED_OMF})
    endif()

    # CASE statement fixture with ELSE/OTHERWISE default branch.
    # Pre-fix: pciigs only accepted OTHERWISE; ELSE rejected with
    # "expected expression (got ELSE)".  Apple/Turbo/Borland/Free Pascal
    # all use ELSE — fix accepts both.
    set(OMF_FIXTURE_CASE1_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(CASE1_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_case1.p)
        set(CASE1_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_case1.s)
        set(CASE1_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_case1.omf)
        set(CASE1_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_case1_linked.omf)
        add_custom_command(
            OUTPUT ${CASE1_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${CASE1_FIXTURE_P} -o ${CASE1_FIXTURE_S}
            DEPENDS pciigs ${CASE1_FIXTURE_P}
            COMMENT "pciigs: case1.p")
        add_custom_command(
            OUTPUT ${CASE1_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${CASE1_FIXTURE_S} -o ${CASE1_FIXTURE_OMF}
            DEPENDS asmiigs ${CASE1_FIXTURE_S}
            COMMENT "asmiigs: case1.s")
        add_custom_command(
            OUTPUT ${CASE1_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${CASE1_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${CASE1_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${CASE1_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + case1 + rt")
        set(OMF_FIXTURE_CASE1_OUT ${CASE1_LINKED_OMF})
    endif()

    # Records fixture: type Player = record hp,str,lvl: integer end.
    # Exercises field access (load and store), record alignment, and
    # statement compilation for x.field := expr.
    set(OMF_FIXTURE_RECORD1_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(RECORD1_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_record1.p)
        set(RECORD1_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_record1.s)
        set(RECORD1_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_record1.omf)
        set(RECORD1_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_record1_linked.omf)
        add_custom_command(
            OUTPUT ${RECORD1_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${RECORD1_FIXTURE_P} -o ${RECORD1_FIXTURE_S}
            DEPENDS pciigs ${RECORD1_FIXTURE_P}
            COMMENT "pciigs: record1.p")
        add_custom_command(
            OUTPUT ${RECORD1_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${RECORD1_FIXTURE_S} -o ${RECORD1_FIXTURE_OMF}
            DEPENDS asmiigs ${RECORD1_FIXTURE_S}
            COMMENT "asmiigs: record1.s")
        add_custom_command(
            OUTPUT ${RECORD1_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${RECORD1_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${RECORD1_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${RECORD1_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + record1 + rt")
        set(OMF_FIXTURE_RECORD1_OUT ${RECORD1_LINKED_OMF})
    endif()

    # Recursion fixture: factorial(5).  Exercises recursive function
    # call (factorial calls itself), 16-bit multiply via ~MUL16, and
    # boolean comparison codegen for `n <= 1`.  Wizardry uses heavy
    # recursion for dungeon descents; bug here would blow stacks.
    set(OMF_FIXTURE_RECURSE_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(RECURSE_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_recurse.p)
        set(RECURSE_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_recurse.s)
        set(RECURSE_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_recurse.omf)
        set(RECURSE_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_recurse_linked.omf)
        add_custom_command(
            OUTPUT ${RECURSE_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${RECURSE_FIXTURE_P} -o ${RECURSE_FIXTURE_S}
            DEPENDS pciigs ${RECURSE_FIXTURE_P}
            COMMENT "pciigs: recurse.p")
        add_custom_command(
            OUTPUT ${RECURSE_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${RECURSE_FIXTURE_S} -o ${RECURSE_FIXTURE_OMF}
            DEPENDS asmiigs ${RECURSE_FIXTURE_S}
            COMMENT "asmiigs: recurse.s")
        add_custom_command(
            OUTPUT ${RECURSE_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${RECURSE_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${RECURSE_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${RECURSE_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + recurse + rt")
        set(OMF_FIXTURE_RECURSE_OUT ${RECURSE_LINKED_OMF})
    endif()

    # 3-level nested: inner reads/writes outer's local (2 hops up the
    # SL chain) and middle's local (1 hop).  Exercises multi-level
    # static-link chasing through proc_at_level[].sl_param_offset.
    set(OMF_FIXTURE_NESTED3_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(NESTED3_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_nested3.p)
        set(NESTED3_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_nested3.s)
        set(NESTED3_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_nested3.omf)
        set(NESTED3_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_nested3_linked.omf)
        add_custom_command(
            OUTPUT ${NESTED3_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${NESTED3_FIXTURE_P} -o ${NESTED3_FIXTURE_S}
            DEPENDS pciigs ${NESTED3_FIXTURE_P}
            COMMENT "pciigs: nested3.p")
        add_custom_command(
            OUTPUT ${NESTED3_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${NESTED3_FIXTURE_S} -o ${NESTED3_FIXTURE_OMF}
            DEPENDS asmiigs ${NESTED3_FIXTURE_S}
            COMMENT "asmiigs: nested3.s")
        add_custom_command(
            OUTPUT ${NESTED3_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${NESTED3_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${NESTED3_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${NESTED3_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + nested3 + rt")
        set(OMF_FIXTURE_NESTED3_OUT ${NESTED3_LINKED_OMF})
    endif()

    # Nested-with-static-link fixture: nested proc accesses parent's
    # local via static-link chain.  Validates that calls from a parent
    # body to a not-yet-emitted nested child push the static link
    # correctly (relies on prepass_proc_levels in pciigs sema).
    set(OMF_FIXTURE_NESTED_SL_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(NESTED_SL_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_nested_sl.p)
        set(NESTED_SL_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_nested_sl.s)
        set(NESTED_SL_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_nested_sl.omf)
        set(NESTED_SL_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_nested_sl_linked.omf)
        add_custom_command(
            OUTPUT ${NESTED_SL_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${NESTED_SL_FIXTURE_P} -o ${NESTED_SL_FIXTURE_S}
            DEPENDS pciigs ${NESTED_SL_FIXTURE_P}
            COMMENT "pciigs: nested_sl.p")
        add_custom_command(
            OUTPUT ${NESTED_SL_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${NESTED_SL_FIXTURE_S} -o ${NESTED_SL_FIXTURE_OMF}
            DEPENDS asmiigs ${NESTED_SL_FIXTURE_S}
            COMMENT "asmiigs: nested_sl.s")
        add_custom_command(
            OUTPUT ${NESTED_SL_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${NESTED_SL_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${NESTED_SL_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${NESTED_SL_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + nested_sl + rt")
        set(OMF_FIXTURE_NESTED_SL_OUT ${NESTED_SL_LINKED_OMF})
    endif()

    # MultiDim fixture: 2D array indexing.  Pascal grid[i,j] used by
    # Wizardry's maze (PACKED ARRAY[0..19,0..19]).  Validates row-major
    # index arithmetic codegen + nested for-loop control flow.
    set(OMF_FIXTURE_MULTIDIM_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(MULTIDIM_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_multidim.p)
        set(MULTIDIM_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_multidim.s)
        set(MULTIDIM_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_multidim.omf)
        set(MULTIDIM_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_multidim_linked.omf)
        add_custom_command(
            OUTPUT ${MULTIDIM_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${MULTIDIM_FIXTURE_P} -o ${MULTIDIM_FIXTURE_S}
            DEPENDS pciigs ${MULTIDIM_FIXTURE_P}
            COMMENT "pciigs: multidim.p")
        add_custom_command(
            OUTPUT ${MULTIDIM_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${MULTIDIM_FIXTURE_S} -o ${MULTIDIM_FIXTURE_OMF}
            DEPENDS asmiigs ${MULTIDIM_FIXTURE_S}
            COMMENT "asmiigs: multidim.s")
        add_custom_command(
            OUTPUT ${MULTIDIM_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${MULTIDIM_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${MULTIDIM_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${MULTIDIM_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + multidim + rt")
        set(OMF_FIXTURE_MULTIDIM_OUT ${MULTIDIM_LINKED_OMF})
    endif()

    # StrPos fixture: Pascal `pos(p, s)` exercises ~POS substring search.
    set(OMF_FIXTURE_STRPOS_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(STRPOS_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_strpos.p)
        set(STRPOS_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_strpos.s)
        set(STRPOS_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_strpos.omf)
        set(STRPOS_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_strpos_linked.omf)
        add_custom_command(
            OUTPUT ${STRPOS_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${STRPOS_FIXTURE_P} -o ${STRPOS_FIXTURE_S}
            DEPENDS pciigs ${STRPOS_FIXTURE_P}
            COMMENT "pciigs: strpos.p")
        add_custom_command(
            OUTPUT ${STRPOS_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${STRPOS_FIXTURE_S} -o ${STRPOS_FIXTURE_OMF}
            DEPENDS asmiigs ${STRPOS_FIXTURE_S}
            COMMENT "asmiigs: strpos.s")
        add_custom_command(
            OUTPUT ${STRPOS_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${STRPOS_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${STRPOS_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${STRPOS_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + strpos + rt")
        set(OMF_FIXTURE_STRPOS_OUT ${STRPOS_LINKED_OMF})
    endif()

    # StrConcat fixture: Pascal `c := a + b` exercises ~COPY + ~CONCAT.
    set(OMF_FIXTURE_STRCONCAT_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(STRCONCAT_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_strconcat.p)
        set(STRCONCAT_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_strconcat.s)
        set(STRCONCAT_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_strconcat.omf)
        set(STRCONCAT_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_strconcat_linked.omf)
        add_custom_command(
            OUTPUT ${STRCONCAT_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${STRCONCAT_FIXTURE_P} -o ${STRCONCAT_FIXTURE_S}
            DEPENDS pciigs ${STRCONCAT_FIXTURE_P}
            COMMENT "pciigs: strconcat.p")
        add_custom_command(
            OUTPUT ${STRCONCAT_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${STRCONCAT_FIXTURE_S} -o ${STRCONCAT_FIXTURE_OMF}
            DEPENDS asmiigs ${STRCONCAT_FIXTURE_S}
            COMMENT "asmiigs: strconcat.s")
        add_custom_command(
            OUTPUT ${STRCONCAT_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${STRCONCAT_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${STRCONCAT_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${STRCONCAT_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + strconcat + rt")
        set(OMF_FIXTURE_STRCONCAT_OUT ${STRCONCAT_LINKED_OMF})
    endif()

    # StrCmp fixture: Pascal `if s1 = s2` exercises ~SCMP runtime.
    set(OMF_FIXTURE_STRCMP_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(STRCMP_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_strcmp.p)
        set(STRCMP_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_strcmp.s)
        set(STRCMP_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_strcmp.omf)
        set(STRCMP_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_strcmp_linked.omf)
        add_custom_command(
            OUTPUT ${STRCMP_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${STRCMP_FIXTURE_P} -o ${STRCMP_FIXTURE_S}
            DEPENDS pciigs ${STRCMP_FIXTURE_P}
            COMMENT "pciigs: strcmp.p")
        add_custom_command(
            OUTPUT ${STRCMP_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${STRCMP_FIXTURE_S} -o ${STRCMP_FIXTURE_OMF}
            DEPENDS asmiigs ${STRCMP_FIXTURE_S}
            COMMENT "asmiigs: strcmp.s")
        add_custom_command(
            OUTPUT ${STRCMP_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${STRCMP_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${STRCMP_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${STRCMP_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + strcmp + rt")
        set(OMF_FIXTURE_STRCMP_OUT ${STRCMP_LINKED_OMF})
    endif()

    # Sets fixture: Pascal SET OF + IN/UNION exercises ~SET* runtime.
    set(OMF_FIXTURE_SETS_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(SETS_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_sets.p)
        set(SETS_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_sets.s)
        set(SETS_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_sets.omf)
        set(SETS_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_sets_linked.omf)
        add_custom_command(
            OUTPUT ${SETS_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${SETS_FIXTURE_P} -o ${SETS_FIXTURE_S}
            DEPENDS pciigs ${SETS_FIXTURE_P}
            COMMENT "pciigs: sets.p")
        add_custom_command(
            OUTPUT ${SETS_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${SETS_FIXTURE_S} -o ${SETS_FIXTURE_OMF}
            DEPENDS asmiigs ${SETS_FIXTURE_S}
            COMMENT "asmiigs: sets.s")
        add_custom_command(
            OUTPUT ${SETS_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${SETS_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${SETS_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${SETS_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + sets + rt")
        set(OMF_FIXTURE_SETS_OUT ${SETS_LINKED_OMF})
    endif()

    # Heap fixture: Pascal new(p)/dispose(p) + pointer deref.  Exercises
    # ~NEW/~DISPOSE rt.s functions which call the GS/OS Memory Manager
    # NewHandle/DisposeHandle.  The sim's bank-$E1 trap stubs both with
    # a bump-pointer "fake heap" so the rt.s code can complete.
    set(OMF_FIXTURE_HEAP_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(HEAP_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_heap.p)
        set(HEAP_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_heap.s)
        set(HEAP_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_heap.omf)
        set(HEAP_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_heap_linked.omf)
        add_custom_command(
            OUTPUT ${HEAP_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${HEAP_FIXTURE_P} -o ${HEAP_FIXTURE_S}
            DEPENDS pciigs ${HEAP_FIXTURE_P}
            COMMENT "pciigs: heap.p")
        add_custom_command(
            OUTPUT ${HEAP_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${HEAP_FIXTURE_S} -o ${HEAP_FIXTURE_OMF}
            DEPENDS asmiigs ${HEAP_FIXTURE_S}
            COMMENT "asmiigs: heap.s")
        add_custom_command(
            OUTPUT ${HEAP_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${HEAP_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${HEAP_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${HEAP_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + heap + rt")
        set(OMF_FIXTURE_HEAP_OUT ${HEAP_LINKED_OMF})
    endif()

    # LongInt fixture: writeln(x) where x is a 32-bit longint — exercises
    # ~WriteLong's 32-bit decimal conversion path in rt.s.
    set(OMF_FIXTURE_LONGINT_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(LONGINT_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_longint.p)
        set(LONGINT_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_longint.s)
        set(LONGINT_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_longint.omf)
        set(LONGINT_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_longint_linked.omf)
        add_custom_command(
            OUTPUT ${LONGINT_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${LONGINT_FIXTURE_P} -o ${LONGINT_FIXTURE_S}
            DEPENDS pciigs ${LONGINT_FIXTURE_P}
            COMMENT "pciigs: longint.p")
        add_custom_command(
            OUTPUT ${LONGINT_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${LONGINT_FIXTURE_S} -o ${LONGINT_FIXTURE_OMF}
            DEPENDS asmiigs ${LONGINT_FIXTURE_S}
            COMMENT "asmiigs: longint.s")
        add_custom_command(
            OUTPUT ${LONGINT_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${LONGINT_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${LONGINT_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${LONGINT_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + longint + rt")
        set(OMF_FIXTURE_LONGINT_OUT ${LONGINT_LINKED_OMF})
    endif()

    # Boolean fixture: pciigs writeln(true)/writeln(false) — exercises
    # ~WriteBool to verify the boolean code path.
    set(OMF_FIXTURE_BOOL_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(BOOL_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_bool.p)
        set(BOOL_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_bool.s)
        set(BOOL_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_bool.omf)
        set(BOOL_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_bool_linked.omf)
        add_custom_command(
            OUTPUT ${BOOL_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${BOOL_FIXTURE_P} -o ${BOOL_FIXTURE_S}
            DEPENDS pciigs ${BOOL_FIXTURE_P}
            COMMENT "pciigs: bool.p -> .s")
        add_custom_command(
            OUTPUT ${BOOL_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${BOOL_FIXTURE_S} -o ${BOOL_FIXTURE_OMF}
            DEPENDS asmiigs ${BOOL_FIXTURE_S}
            COMMENT "asmiigs: bool.s -> .omf")
        add_custom_command(
            OUTPUT ${BOOL_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${BOOL_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${BOOL_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${BOOL_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + bool + rt -> bool_linked.omf")
        set(OMF_FIXTURE_BOOL_OUT ${BOOL_LINKED_OMF})
    endif()

    # Arithmetic + control-flow fixture: pciigs for-loop summing 1..5.
    # Exercises integer arithmetic, conditional branches, and globals.
    set(OMF_FIXTURE_ARITH_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(ARITH_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_arith.p)
        set(ARITH_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_arith.s)
        set(ARITH_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_arith.omf)
        set(ARITH_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_arith_linked.omf)
        add_custom_command(
            OUTPUT ${ARITH_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${ARITH_FIXTURE_P} -o ${ARITH_FIXTURE_S}
            DEPENDS pciigs ${ARITH_FIXTURE_P}
            COMMENT "pciigs: arith.p -> .s")
        add_custom_command(
            OUTPUT ${ARITH_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${ARITH_FIXTURE_S} -o ${ARITH_FIXTURE_OMF}
            DEPENDS asmiigs ${ARITH_FIXTURE_S}
            COMMENT "asmiigs: arith.s -> .omf")
        add_custom_command(
            OUTPUT ${ARITH_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${ARITH_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${ARITH_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${ARITH_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + arith + rt -> arith_linked.omf")
        set(OMF_FIXTURE_ARITH_OUT ${ARITH_LINKED_OMF})
    endif()

    # crt0 end-to-end fixture: link crt0 + a pciigs program named `main`
    # through the real distribution layout.  crt0 calls TextStartUp /
    # SANEStartUp via JSL $E10000 (bank-$E1 trap), JSLs main, then
    # SANEShutDown, then GS/OS QuitGS via JSL $E100A8 (GS/OS-specific
    # trap that stops the sim).  Tests the complete production startup
    # sequence in the sim.
    set(OMF_FIXTURE_CRT0_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(CRT0_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_crt0_main.p)
        set(CRT0_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_crt0_main.s)
        set(CRT0_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_crt0_main.omf)
        set(CRT0_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_crt0_pciigs.omf)
        add_custom_command(
            OUTPUT ${CRT0_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${CRT0_FIXTURE_P} -o ${CRT0_FIXTURE_S}
            DEPENDS pciigs ${CRT0_FIXTURE_P}
            COMMENT "pciigs: exec_crt0_main.p -> .s"
        )
        add_custom_command(
            OUTPUT ${CRT0_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${CRT0_FIXTURE_S} -o ${CRT0_FIXTURE_OMF}
            DEPENDS asmiigs ${CRT0_FIXTURE_S}
            COMMENT "asmiigs: exec_crt0_main.s -> .omf"
        )
        add_custom_command(
            OUTPUT ${CRT0_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${CRT0_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${CRT0_FIXTURE_OMF}
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${CRT0_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + main -> crt0_pciigs.omf"
        )
        set(OMF_FIXTURE_CRT0_OUT ${CRT0_LINKED_OMF})
    endif()

    # cciigs end-to-end fixture: same shape as pciigs.  Linker path.
    set(OMF_FIXTURE_CCIIGS_OUT "")
    if(TARGET cciigs AND TARGET linkiigs)
        set(CCIIGS_FIXTURE_C     ${OMF_FIXTURE_SRC_DIR}/exec_cciigs_add.c)
        set(CCIIGS_FIXTURE_S     ${OMF_FIXTURE_OUT_DIR}/exec_cciigs_add.s)
        set(CCIIGS_FIXTURE_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_cciigs_add.omf)
        set(CCIIGS_WRAPPER_S     ${OMF_FIXTURE_SRC_DIR}/exec_cciigs_wrapper.s)
        set(CCIIGS_WRAPPER_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_cciigs_wrapper.omf)
        set(CCIIGS_LINKED_OMF    ${OMF_FIXTURE_OUT_DIR}/exec_cciigs_linked.omf)

        add_custom_command(
            OUTPUT ${CCIIGS_FIXTURE_S}
            COMMAND $<TARGET_FILE:cciigs> ${CCIIGS_FIXTURE_C} -o ${CCIIGS_FIXTURE_S}
            DEPENDS cciigs ${CCIIGS_FIXTURE_C}
            COMMENT "cciigs: exec_cciigs_add.c -> exec_cciigs_add.s"
        )
        add_custom_command(
            OUTPUT ${CCIIGS_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${CCIIGS_FIXTURE_S} -o ${CCIIGS_FIXTURE_OMF}
            DEPENDS asmiigs ${CCIIGS_FIXTURE_S}
            COMMENT "asmiigs: exec_cciigs_add.s -> exec_cciigs_add.omf"
        )
        add_custom_command(
            OUTPUT ${CCIIGS_WRAPPER_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${CCIIGS_WRAPPER_S} -o ${CCIIGS_WRAPPER_OMF}
            DEPENDS asmiigs ${CCIIGS_WRAPPER_S}
            COMMENT "asmiigs: exec_cciigs_wrapper.s"
        )
        add_custom_command(
            OUTPUT ${CCIIGS_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${CCIIGS_LINKED_OMF}
                    ${CCIIGS_WRAPPER_OMF} ${CCIIGS_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${CCIIGS_WRAPPER_OMF} ${CCIIGS_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: cciigs wrapper + output + rt -> linked.omf"
        )
        set(OMF_FIXTURE_CCIIGS_OUT ${CCIIGS_LINKED_OMF})
    endif()

    # linkiigs extern-ref fixture: two .s files linked together to
    # produce a single segment with EXTERN reference records.  Tests
    # the sim bridge's extern_ref resolution path.  Verbose linker
    # output is suppressed via the default mode.
    set(OMF_FIXTURE_LINKED_OUT "")
    if(TARGET linkiigs)
        set(LINKED_MAIN_S    ${OMF_FIXTURE_SRC_DIR}/exec_linked_main.s)
        set(LINKED_HELPER_S  ${OMF_FIXTURE_SRC_DIR}/exec_linked_helper.s)
        set(LINKED_MAIN_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_linked_main.omf)
        set(LINKED_HELPER_OMF ${OMF_FIXTURE_OUT_DIR}/exec_linked_helper.omf)
        set(LINKED_OUTPUT_OMF ${OMF_FIXTURE_OUT_DIR}/exec_linked.omf)

        add_custom_command(
            OUTPUT ${LINKED_MAIN_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${LINKED_MAIN_S} -o ${LINKED_MAIN_OMF}
            DEPENDS asmiigs ${LINKED_MAIN_S}
            COMMENT "asmiigs: exec_linked_main.s"
        )
        add_custom_command(
            OUTPUT ${LINKED_HELPER_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${LINKED_HELPER_S} -o ${LINKED_HELPER_OMF}
            DEPENDS asmiigs ${LINKED_HELPER_S}
            COMMENT "asmiigs: exec_linked_helper.s"
        )
        add_custom_command(
            OUTPUT ${LINKED_OUTPUT_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${LINKED_OUTPUT_OMF}
                    ${LINKED_MAIN_OMF} ${LINKED_HELPER_OMF}
            DEPENDS linkiigs ${LINKED_MAIN_OMF} ${LINKED_HELPER_OMF}
            COMMENT "linkiigs: main + helper -> exec_linked.omf"
        )
        set(OMF_FIXTURE_LINKED_OUT ${LINKED_OUTPUT_OMF})
    endif()

    # charbyte: 1-byte char scalar store/load must not clobber adjacent vars.
    set(OMF_FIXTURE_CHARBYTE_OUT "")
    if(TARGET pciigs AND TARGET linkiigs)
        set(CHARBYTE_FIXTURE_P    ${OMF_FIXTURE_SRC_DIR}/exec_charbyte.p)
        set(CHARBYTE_FIXTURE_S    ${OMF_FIXTURE_OUT_DIR}/exec_charbyte.s)
        set(CHARBYTE_FIXTURE_OMF  ${OMF_FIXTURE_OUT_DIR}/exec_charbyte.omf)
        set(CHARBYTE_LINKED_OMF   ${OMF_FIXTURE_OUT_DIR}/exec_charbyte_linked.omf)
        add_custom_command(
            OUTPUT ${CHARBYTE_FIXTURE_S}
            COMMAND $<TARGET_FILE:pciigs> ${CHARBYTE_FIXTURE_P} -o ${CHARBYTE_FIXTURE_S}
            DEPENDS pciigs ${CHARBYTE_FIXTURE_P}
            COMMENT "pciigs: charbyte.p")
        add_custom_command(
            OUTPUT ${CHARBYTE_FIXTURE_OMF}
            COMMAND $<TARGET_FILE:asmiigs> ${CHARBYTE_FIXTURE_S} -o ${CHARBYTE_FIXTURE_OMF}
            DEPENDS asmiigs ${CHARBYTE_FIXTURE_S}
            COMMENT "asmiigs: charbyte.s")
        add_custom_command(
            OUTPUT ${CHARBYTE_LINKED_OMF}
            COMMAND $<TARGET_FILE:linkiigs> --base 0x8000 -o ${CHARBYTE_LINKED_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                    ${CHARBYTE_FIXTURE_OMF}
                    ${CMAKE_BINARY_DIR}/stdlib/rt.omf
            DEPENDS linkiigs runtime_lib
                    ${RT_OMF} ${CRT0_OMF} ${CHARBYTE_FIXTURE_OMF}   # ledger BLD-01: the fixture's own .omf, uncommented
            COMMENT "linkiigs: crt0 + charbyte + rt")
        set(OMF_FIXTURE_CHARBYTE_OUT ${CHARBYTE_LINKED_OMF})
    endif()

    add_custom_target(lib65816_fixtures ALL
        DEPENDS ${OMF_FIXTURE_MINIMAL_OUT} ${OMF_FIXTURE_JSL_SUB_OUT}
                ${OMF_FIXTURE_PCIIGS_OUT} ${OMF_FIXTURE_CCIIGS_OUT}
                ${OMF_FIXTURE_LINKED_OUT} ${OMF_FIXTURE_CRT0_OUT}
                ${OMF_FIXTURE_HELLO_OUT} ${OMF_FIXTURE_WRITEINT_OUT}
                ${OMF_FIXTURE_WRITEW_OUT}
                ${OMF_FIXTURE_ARITH_OUT} ${OMF_FIXTURE_BOOL_OUT}
                ${OMF_FIXTURE_OPTIONS_OUT} ${OMF_FIXTURE_OPTIONS_C_OUT}
                ${OMF_FIXTURE_CHARSTATS_OUT} ${OMF_FIXTURE_CHARSTATS_C_OUT}
                ${OMF_FIXTURE_CLASSBONUS_OUT} ${OMF_FIXTURE_CLASSBONUS_C_OUT}
                ${OMF_FIXTURE_LEVELUP_OUT} ${OMF_FIXTURE_LEVELUP_C_OUT}
                ${OMF_FIXTURE_LONGINT_OUT} ${OMF_FIXTURE_HEAP_OUT}
                ${OMF_FIXTURE_SETS_OUT} ${OMF_FIXTURE_STRCMP_OUT}
                ${OMF_FIXTURE_STRCONCAT_OUT} ${OMF_FIXTURE_STRPOS_OUT}
                ${OMF_FIXTURE_MULTIDIM_OUT} ${OMF_FIXTURE_NESTED_OUT}
                ${OMF_FIXTURE_NESTED_SL_OUT} ${OMF_FIXTURE_NESTED3_OUT}
                ${OMF_FIXTURE_RECURSE_OUT} ${OMF_FIXTURE_RECORD1_OUT}
                ${OMF_FIXTURE_CASE1_OUT} ${OMF_FIXTURE_PTR1_OUT}
                ${OMF_FIXTURE_FWD1_OUT} ${OMF_FIXTURE_LINKLIST_OUT}
                ${OMF_FIXTURE_WITH1_OUT} ${OMF_FIXTURE_REPEAT1_OUT}
                ${OMF_FIXTURE_FORDOWN_OUT} ${OMF_FIXTURE_ARRREC_OUT}
                ${OMF_FIXTURE_ARRREC_MIN_OUT} ${OMF_FIXTURE_ARRREC_MID_OUT}
                ${OMF_FIXTURE_ARRREC_MAX_OUT} ${OMF_FIXTURE_ARRREC_V2_OUT}
                ${OMF_FIXTURE_ARRREC_V3_OUT} ${OMF_FIXTURE_ARRREC_V4_OUT}
                ${OMF_FIXTURE_ENUM1_OUT} ${OMF_FIXTURE_ENUM2_OUT}
                ${OMF_FIXTURE_CASERNG_OUT} ${OMF_FIXTURE_SETCHAR_OUT}
                ${OMF_FIXTURE_SETCHAR2_OUT} ${OMF_FIXTURE_SETCHAR3_OUT}
                ${OMF_FIXTURE_SETCHAR4_OUT} ${OMF_FIXTURE_SETCHAR5_OUT}
                ${OMF_FIXTURE_CONST_STR_OUT} ${OMF_FIXTURE_FORCHAR_OUT}
                ${OMF_FIXTURE_VARIANT1_OUT} ${OMF_FIXTURE_FUNCREC_OUT}
                ${OMF_FIXTURE_STRPARM_OUT} ${OMF_FIXTURE_STRPARM2_OUT}
                ${OMF_FIXTURE_NEGCONST_OUT} ${OMF_FIXTURE_FUNCSTR_OUT}
                ${OMF_FIXTURE_CONCAT1_OUT} ${OMF_FIXTURE_FUNCSTR2_OUT}
                ${OMF_FIXTURE_FUNCSTR3_OUT} ${OMF_FIXTURE_FUNCSTR4_OUT}
                ${OMF_FIXTURE_STROPS1_OUT} ${OMF_FIXTURE_REC_STR_OUT}
                ${OMF_FIXTURE_ARR_STR_OUT} ${OMF_FIXTURE_PTR_STR_OUT}
                ${OMF_FIXTURE_ARR_REC_STR_OUT} ${OMF_FIXTURE_WITH_STR_OUT}
                ${OMF_FIXTURE_SET_VAR_OUT} ${OMF_FIXTURE_REC_SET_OUT}
                ${OMF_FIXTURE_FUNC_SET_OUT} ${OMF_FIXTURE_SET_VAL_OUT}
                ${OMF_FIXTURE_REC_SET_OP_OUT} ${OMF_FIXTURE_LONGINT1_OUT}
                ${OMF_FIXTURE_REC_NEST_OUT} ${OMF_FIXTURE_ARR_REC_NEST_OUT}
                ${OMF_FIXTURE_BIGREC_OUT} ${OMF_FIXTURE_BIGREC_STR_OUT}
                ${OMF_FIXTURE_BIGREC_CHAIN_OUT} ${OMF_FIXTURE_BIGREC_ARR_OUT}
                ${OMF_FIXTURE_PTR_REC_OUT} ${OMF_FIXTURE_BIGREC_RECUR_OUT}
                ${OMF_FIXTURE_UNIT_INIT_OUT} ${OMF_FIXTURE_PROC_PARAM_OUT}
                ${OMF_FIXTURE_PROC_PARAM_TD_OUT} ${OMF_FIXTURE_DP_STRESS_OUT}
                ${OMF_FIXTURE_STRING_OPS_OUT} ${OMF_FIXTURE_UNIT_TYPE_OUT}
                ${OMF_FIXTURE_VARIANT_OVERLAY_OUT} ${OMF_FIXTURE_SET_ENUM_OUT}
                ${OMF_FIXTURE_PROC_VAR_OUT} ${OMF_FIXTURE_LABEL_SCOPE_OUT}
                ${OMF_FIXTURE_WITH_MULTI_OUT} ${OMF_FIXTURE_LINKLIST_FWD_OUT}
                ${OMF_FIXTURE_SEGINC_OUT} ${OMF_FIXTURE_UNIT_IDENT_OUT}
                ${OMF_FIXTURE_CHARBYTE_OUT} ${OMF_FIXTURE_CFLOW_C_OUT})

    # =========================================================================
    # Iteration 5 (lite): asmiigs self-determinism gate
    #
    # First populated leg-1 (byte-identical) scenario.  Asserts that
    # asmiigs produces the same OMF when run twice on the same input.
    # Self-determinism is a precondition for byte-comparison against any
    # external reference (APW, etc.) — a tool that's non-deterministic
    # against itself can't be deterministic against another build.
    #
    # Manifest at validation/scenarios/asmiigs_self_determinism.yaml.
    # =========================================================================
    foreach(DETERM_SRC
            stdlib/runtime/rt.s
            stdlib/runtime/crt0.s
            stdlib/runtime/rt_fixed.s
            libs/lib65816/tests/fixtures/exec_minimal.s
            libs/lib65816/tests/fixtures/exec_jsl_sub.s
            libs/lib65816/tests/fixtures/exec_linked_main.s
            libs/lib65816/tests/fixtures/exec_linked_helper.s
            libs/lib65816/tests/fixtures/exec_pciigs_wrapper.s
            libs/lib65816/tests/fixtures/exec_cciigs_wrapper.s)
        get_filename_component(_DETERM_NAME ${DETERM_SRC} NAME_WE)
        add_test(
            NAME asmiigs_determinism_${_DETERM_NAME}
            COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DTOOL=$<TARGET_FILE:asmiigs>
                -DSOURCE=${CMAKE_SOURCE_DIR}/${DETERM_SRC}
                -P ${CMAKE_SOURCE_DIR}/scripts/check_determinism.cmake)
    endforeach()

    # ORCA RECORD/WITH semantics used by GS/OS FST masters: DC fields advance
    # template offsets without emitting storage; WITH resolves bare members.
    #
    # Ledger ASM-07: this test used to omit --strict-symbols, which is exactly
    # why CI never saw the flag collision that made that option unusable on any
    # ORCA source containing a RECORD -- five false "duplicate symbol" errors
    # and exit 127 on this very fixture.  The flag is now part of the test, so
    # the regression cannot return unobserved.  docs/SHARED_FOUNDATION.md tells
    # every consumer to use it; the suite must therefore exercise it.
    add_test(
        NAME asmiigs_orca_record_with
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/integration/orca_record_with.s
            -DOUT_BIN=${CMAKE_BINARY_DIR}/asmiigs_orca_record_with.bin
            -DEXPECTED_HEX=a500a602a506a520a521a521a534
            "-DEXTRA_ARGS=--format;bin;--strict-symbols"
            -P ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/run_bin_hex.cmake)
    set_tests_properties(asmiigs_orca_record_with PROPERTIES
        LABELS "asmiigs;orca;gsos;regression"
        # This fixture exercises explicitly-terminated, non-emitting RECORD
        # templates reached through WITH.  A template always has an operand
        # (MPW 3.0 Assembler Reference p. 76), so both use `record 0`; an
        # operandless RECORD is a data module (storage), covered by
        # asmiigs_orca_dsect_proc_equ.  Ledger ASM-189: until 2026-11-18 this
        # test set ROSETTA_MPW_RECORDS=0 to read `Layout record` as a template,
        # a reading no original assembler has.
        )

    # Ledger ASM-191: ORCA/M and APW AIF/AGO outside a macro, forward and
    # backward to a sequence symbol, `^` backward-only (ORCA/M 2.0 Assembler
    # Reference pp. 343, 347-348; APW Assembler Reference pp. 6-20/6-21).
    # Before ASM-191 every open-code AIF but `C:` was ignored.
    add_test(
        NAME asmiigs_orca_open_aif
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/integration/orca_open_aif.s
            -DOUT_BIN=${CMAKE_BINARY_DIR}/asmiigs_orca_open_aif.bin
            -DEXPECTED_HEX=0a0a0a0a4a4a4a0112020160
            "-DEXTRA_ARGS=--format;bin;--strict-symbols"
            -P ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/run_bin_hex.cmake)
    set_tests_properties(asmiigs_orca_open_aif PROPERTIES
        LABELS "asmiigs;orca;regression")

    # find_package(Python3) runs later in this file, so Python3_EXECUTABLE is
    # EMPTY here and an `if(Python3_EXECUTABLE ...)` guard silently registers
    # nothing -- the same trap that hid test_ir_json (ledger INT-06) and the
    # TST-01..TST-04 class generally.  Caught by checking `ctest -N` count, not
    # by a green run.  Call it here too; it is cached and idempotent.
    find_package(Python3 COMPONENTS Interpreter QUIET)

    # Ledger GSOS61-46: segment_code raised IndexError on a short non-OMF
    # file whose BYTECNT still fit, instead of returning None.
    if(Python3_EXECUTABLE)
        add_test(NAME corpus_segment_code_short
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_segment_code_short.py)
        set_tests_properties(corpus_segment_code_short PROPERTIES
            LABELS "deasmiigs;regression"
            TIMEOUT 60)
    endif()

    # Ledger TST-22: segment_code read a RELEXPR's width from its origin, so
    # the record reserved no bytes; makebiniigs zero-filled expression records
    # a load file cannot hold.
    if(Python3_EXECUTABLE)
        add_test(NAME corpus_segment_code_exprs
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_segment_code_exprs.py)
        set_tests_properties(corpus_segment_code_exprs PROPERTIES
            LABELS "deasmiigs;regression"
            TIMEOUT 60)
    endif()

    # Ledger GSOS61-49: MakeBinIIGS split/reloc and the MPW constructs a
    # GS/OS makefile uses.  Each test fails while its script or flag is absent.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME makebiniigs_split
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_makebiniigs_split.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --makebin ${CMAKE_SOURCE_DIR}/scripts/makebiniigs.py
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(makebiniigs_split PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-53: APW's MakeBinIIGS command line (-org, -t, in place).
        add_test(NAME makebiniigs_apw_flags
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_makebiniigs_apw_flags.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --makebin ${CMAKE_SOURCE_DIR}/scripts/makebiniigs.py
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(makebiniigs_apw_flags PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-60: MakeBinIIGS skips ~ExpressLoad (Apple's Applesoft.rel).
        add_test(NAME makebiniigs_expressload
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_makebiniigs_expressload.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --makebiniigs ${CMAKE_SOURCE_DIR}/scripts/makebiniigs.py)
        set_tests_properties(makebiniigs_expressload PROPERTIES
            LABELS "linkiigs;mpw;orca-compat;regression"
            TIMEOUT 180)
        # Ledger GSOS61-54: AsmIIGS with no -o writes <source>.obj.
        add_test(NAME mpwmake_asm_default_output
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_asm_default_output.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_asm_default_output PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-55: MPW variable and built-in names are case-insensitive.
        add_test(NAME mpwmake_name_case
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_name_case.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_name_case PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger R-mpw-libs: the owned PLib/CLib resolve an MPW program's runtime.
        add_test(NAME mpwmake_mpw_libs
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpw_libs.py
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --pciigs $<TARGET_FILE:pciigs>
                    --libdir ${CMAKE_BINARY_DIR}/stdlib/mpw)
        set_tests_properties(mpwmake_mpw_libs PROPERTIES
            LABELS "linkiigs;mpw;pciigs;regression"
            TIMEOUT 180)
        # Ledger M-link-opts: MPW LinkIIGS -w/-wN dropped (unresolved stays an error);
        # -a NAME=VALUE dropped with a note, nothing defined (FindFileGS).
        add_test(NAME mpwmake_link_opts
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_link_opts.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_link_opts PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-56: {AIIGSIncludes} from --var, searched by AsmIIGS after -i.
        add_test(NAME mpwmake_aiigsincludes
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_aiigsincludes.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_aiigsincludes PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-57: dependency lines merge; a rule with no commands
        # uses the matching suffix rule or is up to date with its dependencies.
        add_test(NAME mpwmake_rule_merge
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_rule_merge.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_rule_merge PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-89: a default rule may name dependencies after its source
        # suffix (A.U.G/Finder/Finder.make: `.obj ƒ .aii DP.equ Finder.equ ...`).
        add_test(NAME mpwmake_suffix_extra_deps
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_suffix_extra_deps.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_suffix_extra_deps PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-58: an unset MPW variable in a command expands to nothing.
        add_test(NAME mpwmake_undefined_variable
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_undefined_variable.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_undefined_variable PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-82: MPW `Set` and backtick command substitution (TextEdit's .aii.obj rule).
        add_test(NAME mpwmake_set_backtick
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_set_backtick.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_set_backtick PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-94: a recipe If on one line, `if cond; command; end`.
        add_test(NAME mpwmake_one_line_if
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_one_line_if.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_one_line_if PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-95: SetFile's padded OSType file type, and -m/-d dates.
        add_test(NAME mpwmake_setfile_ostype
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_setfile_ostype.py
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_setfile_ostype PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 120)
        # Ledger GSOS61-96: MPW `Unset NAME...` in a recipe.
        add_test(NAME mpwmake_unset
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_unset.py
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_unset PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 120)
        # Ledger GSOS61-83: MPW `AsmIIGS -c` assembles for side effects, keeps no object.
        add_test(NAME mpwmake_asm_syntax_check
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_asm_syntax_check.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_asm_syntax_check PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-59: AsmIIGS -l is a switch, -lo names the listing.
        add_test(NAME mpwmake_asm_listing_options
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_asm_listing_options.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_asm_listing_options PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-61: Echo, Quote (`Directory` substitution) and the `dup` alias.
        add_test(NAME mpwmake_console
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_console.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_console PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-62: a step must write its -o output; untranslated MPW options are refused.
        add_test(NAME mpwmake_tool_output
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_tool_output.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_tool_output PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-64: LinkIIGS `-lseg:KIND NAME` keeps NAME as the segment name.
        add_test(NAME mpwmake_lseg
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_lseg.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_lseg PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-65.  An MPW LinkIIGS step makes a load file.
        add_test(NAME mpwmake_link_load_file
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_loadfile.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_link_load_file PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-66.  An MPW LinkIIGS step writes ExpressLoad unless -x.
        add_test(NAME mpwmake_link_expressload
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_expressload.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_link_expressload PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-67.  AsmIIGS -h and -wt change no byte (Applesoft.make).
        add_test(NAME mpwmake_asm_h_wt
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_asm_hwt.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py
                    --makebin ${CMAKE_SOURCE_DIR}/scripts/makebiniigs.py)
        set_tests_properties(mpwmake_asm_h_wt PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 600)
        # Ledger GSOS61-69.  makefile_defines passes the makefiles' DebugSymbols=0.
        add_test(NAME corpus_makefile_defines_debugsymbols
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_makefile_defines_debugsymbols.py)
        set_tests_properties(corpus_makefile_defines_debugsymbols PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 60)
        # Ledger GSOS61-72.  MPW LinkIIGS -l >file writes the link map to the file.
        add_test(NAME mpwmake_link_listing
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_link_listing.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_link_listing PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 120)
        # Ledger GSOS61-73.  MPW Make matches a target name whatever its case.
        add_test(NAME mpwmake_target_case
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_target_case.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_target_case PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 120)
        # Ledger GSOS61-71.  MPW AsmIIGS -unsafe, -wi and -w change no output byte.
        add_test(NAME mpwmake_asm_unsafe
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_asm_unsafe.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_asm_unsafe PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 120)

        # Ledger GSOS61-92: AsmIIGS -f changes no output byte; mpwmake drops it.
        add_test(NAME mpwmake_asm_f
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_asm_f.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_asm_f PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 120)
        # Ledger GSOS61-93: --vars-script runs GS.OS/Scripts/GSOSvariables; --target is expanded.
        add_test(NAME mpwmake_vars_script
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_vars_script.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_vars_script PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 120)
        # Ledger GSOS61-70.  A commented-out line inside a continued makefile line drops only itself.
        add_test(NAME mpwmake_comment_continuation
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_comment_continuation.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_comment_continuation PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-68.  MPW AsmIIGS steps use the never-expand branch rule.
        add_test(NAME mpwmake_asm_no_branch_expand
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_no_branch_expand.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_asm_no_branch_expand PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-75.  MPW AsmIIGS `-o DIR:` writes DIR:<source leaf>.obj.
        add_test(NAME mpwmake_asm_output_dir
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_asm_output_dir.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_asm_output_dir PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-76.  mpwmake runs the MPW shell Directory, Delete and Rename.
        add_test(NAME mpwmake_shell_commands
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_shell_commands.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_shell_commands PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-77.  MPW Duplicate -d / -r copy one fork.
        add_test(NAME mpwmake_duplicate_forks
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_duplicate_forks.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_duplicate_forks PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-78.  MPW LinkIIGS -lib FILE searches a library.
        add_test(NAME mpwmake_link_lib
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_link_lib.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_link_lib PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 180)
        # Ledger LNK-50.  A library member's expression record pulls the member defining its name.
        add_test(NAME mpwmake_lib_expr_pull
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_lib_expr_pull.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_lib_expr_pull PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-79.  MakeLibIIGS writes Apple's LIBDICT (oracle: Installer/Objects/GSOString.lib).
        add_test(NAME mpwmake_makelib_dict
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_makelib_dict.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_makelib_dict PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-97.  MakeLibIIGS names a member by its leaf (make.MSDos's ::Object: paths).
        add_test(NAME mpwmake_makelib_mpw_paths
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_makelib_mpw_paths.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_makelib_mpw_paths PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-98.  Set NAME "`Directory`" in a recipe holds the shell folder (make.as.fst).
        add_test(NAME mpwmake_set_directory
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_set_directory.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_set_directory PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-99.  An MPW name with / is the file the archive spells with _ (SCSIHD).
        add_test(NAME mpwmake_slash_name
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_slash_name.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_slash_name PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-100.  An MPW variable name may hold . and ( ) (SCSI.Manager(1meg)).
        add_test(NAME mpwmake_dotted_variable
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_dotted_variable.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_dotted_variable PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-101.  A target named only on commandless ƒƒ lines uses its default rule (ATInit).
        add_test(NAME mpwmake_multi_default_rule
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_multi_default_rule.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_multi_default_rule PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-103.  --asm-flag adds a flag to every AsmIIGS command (the sweep's -MD).
        add_test(NAME mpwmake_asm_flag
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_asm_flag.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_asm_flag PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 180)
        # Ledger GSOS61-104.  AD35Driver.make's LinkIIgs020 is LinkIIGS (ROM 4 oracle).
        add_test(NAME mpwmake_linkiigs020
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_linkiigs020.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_linkiigs020 PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 180)
        # Ledger ASM-161.  A file-level data record is its own segment (make.MSDos's MSDos.lib).
        add_test(NAME asmiigs_record_module_segments
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_record_module_segments.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(asmiigs_record_module_segments PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger ASM-172.  A file-level data record is KIND DATA, private unless exported (GSOString.lib).
        add_test(NAME asmiigs_record_module_kind
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_record_module_kind.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_record_module_kind PROPERTIES
            LABELS "asmiigs;omf;regression"
            TIMEOUT 180)
        # Ledger ASM-173.  An &CONCAT argument whose value begins with a space keeps it (DCI 'x ').
        add_test(NAME asmiigs_concat_space_arg
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_concat_space_arg.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_concat_space_arg PROPERTIES
            LABELS "asmiigs;macro;regression"
            TIMEOUT 180)
        # Ledger ASM-174.  &SETTING('MSB') reads the MSB setting in force (DCI's save and restore).
        add_test(NAME asmiigs_setting_msb
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_setting_msb.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_setting_msb PROPERTIES
            LABELS "asmiigs;macro;regression"
            TIMEOUT 180)
        # Ledger ASM-175.  A `NAME.&mod` macro takes a suffix of any length (OPCODE.zpg).
        add_test(NAME asmiigs_macro_long_suffix
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_macro_long_suffix.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_macro_long_suffix PROPERTIES
            LABELS "asmiigs;macro;regression"
            TIMEOUT 180)
        # Ledger ASM-176.  WRITELN prints its message; a `###` message is a warning.
        add_test(NAME asmiigs_writeln
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_writeln.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_writeln PROPERTIES
            LABELS "asmiigs;macro;regression"
            TIMEOUT 180)
        # Ledger ASM-177.  SETC keeps the quotes of a function result (&CONCAT).
        add_test(NAME asmiigs_setc_function_quotes
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_setc_function_quotes.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_setc_function_quotes PROPERTIES
            LABELS "asmiigs;macro;regression"
            TIMEOUT 180)
        # Ledger ASM-162.  A template EQU whose location terms cancel is a constant under WITH (MSDos id_disk).
        add_test(NAME asmiigs_template_size_equ
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_template_size_equ.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_template_size_equ PROPERTIES
            LABELS "asmiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger LNK-60.  MPW library order: a reference moves its name to its chain head (make.MSDos).
        add_test(NAME linkiigs_mpw_reference_order
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_mpw_reference_order.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(linkiigs_mpw_reference_order PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 180)
        # Ledger LNK-61.  A relocatable ZEXPR links as its offset in the output segment (SCSI.MANAGER).
        add_test(NAME linkiigs_zexpr_relocatable_offset
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_zexpr_relocatable_offset.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_zexpr_relocatable_offset PROPERTIES
            LABELS "linkiigs;omf;regression"
            TIMEOUT 180)
        # Ledger LNK-62.  A ( in an input directory is not a segment selector (SCSI.Manager(1meg)).
        add_test(NAME linkiigs_paren_directory_input
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_paren_directory_input.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_paren_directory_input PROPERTIES
            LABELS "linkiigs;omf;regression"
            TIMEOUT 180)
        # Ledger LNK-63.  A later -org places the input after it (Monitor.make's LASTWORD).
        add_test(NAME linkiigs_positional_org
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_positional_org.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_positional_org PROPERTIES
            LABELS "linkiigs;omf;regression"
            TIMEOUT 180)
        # Ledger LNK-64.  A DATA segment keeps input order beside the code (Installer GSTRERRORCODE).
        add_test(NAME linkiigs_data_input_order
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_data_input_order.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_data_input_order PROPERTIES
            LABELS "linkiigs;omf;regression"
            TIMEOUT 180)
        # Ledger LNK-65.  A load segment takes the whole KIND of its first module (DOS3.3.FST $4001).
        add_test(NAME linkiigs_first_module_kind
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_first_module_kind.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_first_module_kind PROPERTIES
            LABELS "linkiigs;omf;regression"
            TIMEOUT 180)
        # Ledger GSOS61-50.  MakeLibIIGS writes a LIBDICT the linker queries.
        add_test(NAME mpwmake_makelib
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake.py
                    --mode makelib
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(mpwmake_makelib PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 120)
        foreach(mode suffix dirmap define nowarn colon)
            add_test(NAME mpwmake_${mode}
                COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                        ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake.py
                        --mode ${mode}
                        --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py
                        --asmiigs $<TARGET_FILE:asmiigs>)
            set_tests_properties(mpwmake_${mode} PROPERTIES
                LABELS "mpw;regression"
                TIMEOUT 120)
        endforeach()
    endif()
    if(Python3_EXECUTABLE)
        foreach(mode catenate duplicate duplicateiigs doubledep quotednames setfile conditional overlay fill buildiwem)
            add_test(NAME mpwmake_${mode}
                COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                        ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake.py
                        --mode ${mode}
                        --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
            set_tests_properties(mpwmake_${mode} PROPERTIES
                LABELS "mpw;regression"
                TIMEOUT 60)
        endforeach()
        add_test(NAME mpwmake_rez_type
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake.py
                    --mode rez
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(mpwmake_rez_type PROPERTIES
            LABELS "mpw;regression"
            TIMEOUT 60)
        # Ledger GSOS61-63: RezIIGS writes <file>.rsrc, stamps -t/-c, honours -d.
        if(TARGET reziigs)
            add_test(NAME mpwmake_reziigs
                COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                        ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_reziigs.py
                        --reziigs $<TARGET_FILE:reziigs>
                        --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
            set_tests_properties(mpwmake_reziigs PROPERTIES
                LABELS "reziigs;mpw;regression"
                TIMEOUT 120)
            # Ledger GSOS61-102: `. ƒ .r` makes a suffixless target (SoundCDEV/Sounds).
            add_test(NAME mpwmake_empty_suffix_rule
                COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                        ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_empty_suffix_rule.py
                        --reziigs $<TARGET_FILE:reziigs>
                        --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
            set_tests_properties(mpwmake_empty_suffix_rule PROPERTIES
                LABELS "reziigs;mpw;regression"
                TIMEOUT 120)
        endif()
        # Ledger GSOS61-48.  Controls always run.  Exit 77 when the
        # reference census inputs are absent.  No Apple bytes are read.
        add_test(NAME gsos601_census_ratchet
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/gsos601_census_ratchet.py)
        set_tests_properties(gsos601_census_ratchet PROPERTIES
            LABELS "mpw;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 60)
        # Ledger GSOS61-106.  The owner chose cciigs and pciigs for the C and
        # Pascal deliverables (gsos61 DECISIONS 9); mpwmake runs MPW CIIgs and
        # PascalIIgs with them.  This replaces the exclusion skip.
        if(TARGET cciigs AND TARGET pciigs)
            add_test(NAME mpwmake_c_pascal
                COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                        ${CMAKE_SOURCE_DIR}/scripts/test_mpwmake_c_pascal.py
                        --asmiigs $<TARGET_FILE:asmiigs>
                        --linkiigs $<TARGET_FILE:linkiigs>
                        --cciigs $<TARGET_FILE:cciigs>
                        --pciigs $<TARGET_FILE:pciigs>
                        --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
            set_tests_properties(mpwmake_c_pascal PROPERTIES
                LABELS "mpw;regression"
                TIMEOUT 300)
        endif()
    endif()

    # Ledger DSK-01: pack_prodos_time() used (hour << 6) | minute, so every
    # timestamp libdisk wrote stored hour/4 and a minute polluted by the hour's
    # low bits.  SOURCE_DATE_EPOCH pins the expected word so the assertion is
    # computable rather than wall-clock dependent.
    if(Python3_EXECUTABLE AND TARGET diskiigs)
        add_test(NAME diskiigs_prodos_timestamp
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/diskiigs/tests/test_prodos_timestamp.py
                    --diskiigs $<TARGET_FILE:diskiigs>)
        set_tests_properties(diskiigs_prodos_timestamp PROPERTIES
            LABELS "diskiigs;libdisk;regression"
            TIMEOUT 120)
    endif()

    # Ledger ASM-09: RECORD/DSECT template members were marked SYMF_EXPORTED by
    # three separate sites, so assembly-time offsets became $E6 GLOBALs in ~MAIN
    # (AD35driver: 1 global -> 104, ~MAIN 61 -> 2699 bytes).
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET dumpiigs)
        add_test(NAME asmiigs_record_globals
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_record_globals.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>
                    --fixtures ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/integration)
        set_tests_properties(asmiigs_record_globals PROPERTIES
            LABELS "asmiigs;orca;regression"
            TIMEOUT 120)
    endif()

    # Ledger DSM-03: four independent causes, one outcome -- wrong bytes with
    # exit 0 from both tools, because asmiigs resolves an undefined symbol to 0
    # and freezes duplicate EQUs, warning in both cases and exiting 0.
    if(Python3_EXECUTABLE AND TARGET deasmiigs AND TARGET asmiigs)
        add_test(NAME deasmiigs_symbol_definitions
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_symbol_definitions.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_symbol_definitions PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    # Ledger DSM-05: .dproj `user_name` values were substituted into operands
    # unvalidated, while the same field from -s SYMFILE goes through
    # usym_is_valid_name().  The sidecar auto-loads and deasmiigs writes one by
    # default, so a name carrying a newline injected source lines.
    if(Python3_EXECUTABLE AND TARGET deasmiigs)
        add_test(NAME deasmiigs_dproj_name_validation
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_dproj_name_validation.py
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_dproj_name_validation PROPERTIES
            LABELS "deasmiigs;regression"
            TIMEOUT 120)
    endif()

    # Ledger DSM-04: every comparison site in compare.c read `data_size` (the
    # realloc capacity, never zero-filled) instead of `data_len`, so --compare
    # ran over uninitialised heap and two identical runs disagreed.
    if(Python3_EXECUTABLE AND TARGET deasmiigs AND TARGET asmiigs)
        add_test(NAME deasmiigs_compare_determinism
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_compare_determinism.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_compare_determinism PROPERTIES
            LABELS "deasmiigs;determinism;regression"
            TIMEOUT 120)
    endif()

    # Ledger DSM-01: deasmiigs emitted `MACHINE 65816` and no LONGA/LONGI, but
    # MACHINE only selects the CPU -- asmiigs starts native and 16-bit -- so every
    # immediate before the first REP/SEP re-assembled a byte wider, exit 0 from
    # both tools.  25 of these 60 seeded inputs fail against the pre-fix emitter.
    if(Python3_EXECUTABLE AND TARGET deasmiigs AND TARGET asmiigs)
        add_test(NAME deasmiigs_roundtrip_65816
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_roundtrip_65816.py
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --count 60)
        set_tests_properties(deasmiigs_roundtrip_65816 PROPERTIES
            LABELS "deasmiigs;validate;round-trip;regression"
            TIMEOUT 900)
    endif()

    # Ledger DSM-02: `--validate` read the OMF version from offset 14 (NUMLEN)
    # instead of 15, so it rejected every OMF this toolchain produces -- printing
    # "Skipped", while --validate-json still claimed content_verified.  No test
    # exercised --validate at all, which is why it shipped dead.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs)
        add_test(NAME deasmiigs_validate_gate
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_validate_gate.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_validate_gate PROPERTIES
            LABELS "deasmiigs;validate;regression"
            TIMEOUT 300)
    endif()

    # Ledger TST-13: 136 lines of resource-fork deploy integration that no
    # CMakeLists referenced, so it had never run.  It is the only end-to-end
    # coverage of reziigs -> diskiigs there is: a PVSC theme wraps as an
    # rCustomScheme resource, goes through `add-forked` onto a ProDOS volume, and
    # comes back byte-identical via `extract --rsrc`.  It passes; it just was not
    # running.  Needs no licensed tree.
    if(Python3_EXECUTABLE AND TARGET reziigs AND TARGET diskiigs)
        add_test(NAME theme_resource_deploy
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/tools/theme/test_theme_deploy.py
                    --reziigs  $<TARGET_FILE:reziigs>
                    --diskiigs $<TARGET_FILE:diskiigs>)
        set_tests_properties(theme_resource_deploy PROPERTIES
            LABELS "reziigs;diskiigs;integration;regression"
            TIMEOUT 300)
    endif()

    if(Python3_EXECUTABLE)
        add_test(NAME theme_pictdecode_cicn
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -B
                    ${CMAKE_SOURCE_DIR}/tools/theme/test_pictdecode_cicn.py)
        set_tests_properties(theme_pictdecode_cicn PROPERTIES
            LABELS "theme;regression"
            TIMEOUT 120)
    endif()

    # Ledger L65-13: the complete cc/pc -> asm -> link pipeline. Positional
    # GLOBAL emission removes the former two-failure allowance.
    if(Python3_EXECUTABLE AND TARGET cciigs AND TARGET pciigs
                          AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME toolchain_pipeline
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_pipeline.py
                    --cciigs  $<TARGET_FILE:cciigs>
                    --pciigs  $<TARGET_FILE:pciigs>
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --max-failures 0)
        set_tests_properties(toolchain_pipeline PROPERTIES
            LABELS "pipeline;integration;regression"
            TIMEOUT 300)
    endif()

    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME linkiigs_positional_writer
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_positional_writer.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --sim $<TARGET_FILE:sim_runner>)
        set_tests_properties(linkiigs_positional_writer PROPERTIES
            LABELS "asmiigs;linkiigs;omf;execution;regression" TIMEOUT 180)
        add_test(NAME asmiigs_immediate_selectors
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_immediate_selectors.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --sim $<TARGET_FILE:sim_runner>)
        set_tests_properties(asmiigs_immediate_selectors PROPERTIES
            LABELS "asmiigs;omf;execution;regression" TIMEOUT 180)
    endif()
    if(Python3_EXECUTABLE)
        add_test(NAME omf_image_diff_gate
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/tests/test_omf_image_diff.py)
        set_tests_properties(omf_image_diff_gate PROPERTIES
            LABELS "omf;byte-diff;regression" TIMEOUT 30)
        add_test(NAME omf_structure_gate
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/tests/test_omf_structure.py)
        set_tests_properties(omf_structure_gate PROPERTIES
            LABELS "omf;pipeline;regression" TIMEOUT 30)
    endif()
    if(Python3_EXECUTABLE AND TARGET deasmiigs)
        add_test(NAME deasmiigs_coverage_mapping
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_coverage_mapping.py
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_coverage_mapping PROPERTIES
            LABELS "deasmiigs;coverage;regression" TIMEOUT 180)
    endif()
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs
                          AND TARGET deasmiigs AND TARGET diskiigs)
        add_test(NAME gssquared_coverage_mapping
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/differential/test_coverage_mapping_live.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --diskiigs $<TARGET_FILE:diskiigs>)
        set_tests_properties(gssquared_coverage_mapping PROPERTIES
            LABELS "differential;coverage;behavioral;gssquared"
            SKIP_RETURN_CODE 77 TIMEOUT 180 RUN_SERIAL TRUE)
    endif()

    # Ledger LNK-11: does the linker patch relocations to the right addresses?
    # DSM-33 promoted the LINKED image to the arbiter of round-trip correctness
    # without the linker itself ever being checked adversarially -- if linkiigs
    # mis-patches, that number measures its defects as much as the decompiler's.
    # Each fixture knows the right answer by construction (a marker at the
    # target), and each is required to DISCRIMINATE: if the operand already held
    # the answer before linking, the case is reported USELESS rather than passed,
    # because a linker that did nothing would pass it.  No licensed tree needed.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME linkiigs_reloc_addresses
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/link_reloc_check.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_reloc_addresses PROPERTIES
            LABELS "linkiigs;relocation;regression"
            TIMEOUT 300)
    endif()

    # Ledger DSM-33: round trip measured on the LINKED image -- what actually
    # runs.  Every other round-trip number here compares the object's code bytes
    # before linking, which is silent about relocations; `mm` has byte-identical
    # unlinked code and 340 differing bytes after linking.  Ratcheted at the
    # measured 37 of 75 comparable modules.  Needs the licensed trees; exits 77.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET linkiigs)
        add_test(NAME deasmiigs_linked_roundtrip
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/linked_roundtrip.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    # 44 -> 46 on 2026-09-02 with DSM-80: the bank word of an
                    # address now comes back as the bank word, so two more
                    # modules link byte-identical; -> 47 with `^&SEGREF`,
                    # DSM-78 and DSM-81 the same day; -> 48 with DSM-79;
                    # -> 58 with DSM-82/83/84 and the bank word in tables;
                    # -> 65 with DSM-85 (the width oracle), 66 with its
                    # label-artifact refinement; -> 68 with DSM-90 (the record
                    # beyond the window) and DSM-91 (a target inside a decoded
                    # instruction re-marks it); -> 72 with DSM-92 (the DSM-70
                    # start map now sees the segment as the emitter does).
                    # -> 70 on 2026-09-05 after Accepted OMF-ADDEND/ASM-SELECT:
                    # Patch_Patch2_tl: ORIGINAL_WONT_LINK (honest IMPORT-1 $EB);
                    # MM_mm: 1 linked byte lost, I2/-8 unrecovered (DSM-33).
                    # Evidence: build-acceptance-20260905/linked-named-{current,positional}.log
                    # -> 74 on 2026-10-28: measured 74 (82 ORIGINAL_WONT_LINK) at
                    # 6e00932 and at d03e97a.
                    # -> 73 on 2026-11-05 with ASM-85 (nested macro lines restored):
                    # StdFile_sf now differs by 4 linked bytes, unlinked code
                    # identical.  Its dispatch tables after `jmp (tbl,X)` hold a
                    # $0CE4 entry that deasmiigs decodes as `cpx $0C` instead of
                    # `DW label`, dropping 2 relocations (seg15+$38E/$3AA).  Open as
                    # DSM-96; restore 74 when it closes.
                    # -> 74 on 2026-11-05: measured 74 at bebee27 (DSM-105),
                    # 82 ORIGINAL_WONT_LINK, no module differing: every module
                    # whose original links is byte-identical linked, StdFile_sf
                    # included.
                    --min-identical 74)
        set_tests_properties(deasmiigs_linked_roundtrip PROPERTIES
            LABELS "deasmiigs;linkiigs;round-trip;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 900)
    endif()

    # Ledger DSM-32: a decompile that keeps the code bytes and drops the
    # RELOCATIONS produces a byte-identical segment and an image that loads at the
    # wrong address -- and every other round-trip number in this tree compares code
    # bytes, so nothing could see it.  1,559 intersegment relocations do not come
    # back and only 3 modules of ~150 reproduce their counts.  Ratcheted at the
    # measured deviation so it cannot get worse while it is worked on.  The gate
    # is total |reassembled - original| per record type, NOT "modules that lose
    # relocations": DSM-35 removed a pile of SPURIOUS relocations, taking $F5
    # from 2949 to 2096 against an original 2095, and the old metric scored that
    # unambiguous improvement as a regression.  Needs the
    # licensed trees; exits 77 (Skipped) without them, like the corpus gates.
    #
    #
    #
    #
    #
    #
    #
    #
    # 8717 -> 5079 on 2026-08-31 (ledger DSM-32, closed): deasmiigs now emits
    # `&SEGREF(segment, offset)` for an operand its INTERSEG records cover, so those
    # relocations come back instead of being flattened to a literal.  Relocated sites
    # KEPT went 2082 -> 5716 and reassembled `$F6` 284 -> 5461.  `--max-wrongly-added` had to
    # LOOSEN 371 -> 455, the only axis that worsened: +84 inventions against +3634 kept.
    # 8711 -> 8717 on 2026-08-31 (ledger ASM-53), and invented TIGHTENED 378 -> 371:
    # `ControlMgr/StatTextProc.asm` now links, so it enters the set with its own
    # relocations (+6 deviation) while seven fabrications go away.  code-identical
    # 139 -> 140 and DECOMPILED_WONT_LINK 2 -> 1 in the same step.
    #
    #
    #
    # 5225 -> 5194 on 2026-08-31 (ledger DSM-49), and this one moves the RIGHT way:
    # the table emitters now emit `&SEGREF` for an entry the object relocates across
    # segments, so kept sites rise 5703 -> 5735 with invented unchanged at 312 and code
    # identity held at 157 of 157.  It only became possible once ASM-54 stopped `DW`
    # splitting the argument list at its comma.
    # deviation 5193 -> 5225, invented 344 -> 312 on 2026-08-31 (ledger DSM-48), the
    # same trade once more: 32 fabricated pointers removed, and the count metric reads
    # their removal as deviation.  What it bought is code-identical 156 -> 157 OF 157
    # and the last DECOMPILED_WONT_LINK clearing, so --min-code-identical is now 157.
    # deviation 5076 -> 5193 and invented 445 -> 344 on 2026-08-31 (ledger DSM-46).
    # The count metric is blind here in the way DSM-39 documents: a `DW` naming a label
    # in the WRONG segment still relocates, so removing it reads as a LOST site (-26)
    # even though the bytes become correct.  What says which way it went is that
    # code-identical modules jumped 146 -> 154 of 157 and inventions fell by 101.
    # `deasmiigs_corpus_roundtrip --min-code-identical` now guards that axis directly.
    # 8619 -> 8711, invented 366 -> 378 on 2026-08-31 (ledger DSM-44), and this is the
    # last time coverage moves them for this reason: the final refused module now
    # decompiles, so the corpus refusal count is ZERO and every module is measured.
    # 8617 -> 8619 on 2026-08-31 (ledger DSM-42): two sites out of ~11,000, in modules
    # too small to reach this gate's top-12 listing.  That change is carried on an
    # EXTERNAL oracle rather than on these numbers -- Apple's own `qdaux.asm` says the
    # immediate is three bytes -- and code-identical stayed flat at 138, which is the
    # check that would have shown a decode getting worse.
    # 8205 -> 8617, invented 330 -> 366 on 2026-08-31 (ledger DSM-41), for the same
    # reason again: two more modules stopped being refused and entered the set.  Kept
    # sites went 1987 -> 2077 in the same step, which is the shape of coverage rather
    # than of regression -- refusals fell 3 -> 1 and code-identical 137 -> 138.
    # 5781 -> 8205 and invented 249 -> 330 on 2026-08-31 (ledger DSM-40), because NINE
    # more modules entered the measurement: they used to be REFUSED by deasmiigs and
    # excluded entirely.  Both numbers are ratchets over a module set that grows as
    # refusals fall, so coverage raises them; what says DSM-40 is a fix is that kept
    # sites went 1742 -> 1987, code-identical modules 131 -> 137, and linked-identical
    # 39 -> 40.  --max-wrongly-added still catches DSM-39's removal, which takes it to 3123.
    # 2137 -> 5781 on 2026-08-31 (ledger DSM-39), and the number went up because the
    # deviation is a RECORD COUNT and cannot tell a lost relocation from a removed
    # FABRICATION.  deasmiigs emitted `DW <segment name>` for a stored $0000 -- 52 of
    # the 54 named entries in SANE/elems.asm -- which reassembles to a live
    # intersegment pointer where the original held a literal zero.  Removing those
    # took invented SITES from 3123 to 249 and kept sites UP, and the count-based
    # number scored it as a regression.  --max-wrongly-added is the gate that can see it:
    # a site the reassembly relocates and the original does not is an invention, and
    # the original is the authority on what is an address.  It fails loudly (249 ->
    # 3123) if the DSM-39 guard is removed, which makes it that fix's regression test.
    # 1576 -> 2137 on 2026-08-31 (ledger TST-16), and the number went UP because the
    # gate started measuring less: it ignored deasmiigs's EXIT CODE and counted the
    # relocations of objects built from source deasmiigs had already REFUSED.
    # `PrinterDrivers/LW/lw.asm` is one -- 1776 symbolic DW entries, refused, 1185 of
    # deviation.  Excluding refusals also changes which modules are measured, so this
    # number moves when refusals move; it is a ratchet against regression, not an
    # absolute.  Same defect linked_roundtrip.py records fixing.
    # Ledger DSM-50: `format_operand` asked the object about a relocation in two
    # of its seventeen addressing-mode cases, so every relocation on an INDEXED
    # operand was dropped -- 244 sites across the corpus.  The fixture also pins
    # the two guards that measuring it produced: decline when the target segment
    # is the implicit `~MAIN` (which reassembles and then will not LINK), and
    # decline when the stored operand is a placeholder the linker overwrites
    # (which would trade code-byte identity for a byte no program sees).
    # Ledger DSM-51: a `DB` carries no relocation, so a byte run that swallowed
    # a relocated field dropped it -- 8132 relocated bytes across the corpus.
    # Emitting the field as its own directive with an `&SEGREF` operand took
    # relocation sites kept from 5979 to 7475.  The fixture also pins the guard
    # that measuring it produced: a field is one directive and must not span a
    # label, or the orphan walk and the emitter disagree and deasmiigs refuses
    # its own output (three real modules did).
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_data_run_reloc
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_data_run_reloc.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_data_run_reloc PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs
       AND TARGET dumpiigs AND TARGET linkiigs)
        add_test(NAME deasmiigs_indexed_interseg
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_indexed_interseg.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(deasmiigs_indexed_interseg PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    # Ledger DSM-80 + DSM-77.  The bank word of an address (`pea ^Label`, a
    # shift=-16 record) is byte-identical to the low word in the object, so
    # only the record can say which it is; deasmiigs named the value and the
    # bank word came back as a low-word patch -- 361 sites in the corpus,
    # scored CORRECT until the gate kept the shift (TST-15).  And a declined
    # `&SEGREF` fell through to a local lookup of a foreign offset (DSM-77).
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_bankword_roundtrip
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_bankword_roundtrip.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_bankword_roundtrip PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    # Ledger DSM-33 / ASM-SELECT: `lda #>Label` (shift=-8) must come back as
    # shift=-8, not a literal or a DB run.  Companion to deasmiigs_bankword_roundtrip.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_selector_roundtrip
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_selector_roundtrip.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_selector_roundtrip PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    # Ledger DSM-33 residual: size=2 immediate relocs under an 8-bit linear walk
    # must force 16-bit decode (QDAux Fake* vector patches), not DB $A9,$00,$00.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_force_imm16_reloc
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_force_imm16_reloc.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_force_imm16_reloc PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    # Ledger DSM-78.  An operand is named only when a record STARTS at it with
    # its size; "some byte is covered" let a mis-decoded instruction adopt a
    # record starting inside its operand, and an OMF with zero records was
    # read as "no evidence" and had every operand named.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_record_start_rule
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_record_start_rule.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_record_start_rule PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    # Ledger DSM-79.  The table behind `jmp (table,X)` was found and used for
    # labels, but never marked as DATA, so the gap-recovery pass decoded its
    # entries as instructions and every entry's relocation was lost; the
    # resolver also read the segment-relative operand as a flat address and
    # ran past the end of a segment.  Two PROCs, so the rebase is exercised.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_jump_table_roundtrip
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_jump_table_roundtrip.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_jump_table_roundtrip PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    # Ledger DSM-84 / DSM-83 / DSM-80 in data.  A same-segment four-byte
    # pointer in a table fell through to two `DW` lines (382 corpus sites, the
    # largest class); a bank word stored in data was swallowed by a `DB` run;
    # a short-indexed operand was never named from its record.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_table_roundtrip
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_table_roundtrip.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_table_roundtrip PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    # Ledger DSM-85.  A relocation record is a width oracle: a decode that
    # covers a record's first byte anywhere but at opcode+1 with the matching
    # size contradicts the object, and the width decision counts it like a
    # straddled label.  124 corpus sites sat under `brk #$xx` before.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_width_oracle
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_width_oracle.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_width_oracle PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    # Ledger DSM-90.  The record that decides a width may sit beyond DSM-85's
    # eight-instruction window; the oracle now walks each reading to the first
    # record ahead, at whatever distance.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_width_oracle_deep
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_width_oracle_deep.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_width_oracle_deep PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    # Ledger DSM-91 / DSM-92.  A relocation TARGET inside a decoded instruction
    # contradicts the decode unless the reference is a store; the covering
    # instruction is re-marked as data so the target can carry a label.  The
    # instruction-start map it consults now sees the segment as the emitter
    # does (DSM-92), and exists even when no data region was detected.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_target_contradiction
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_target_contradiction.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_target_contradiction PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    # Ledger DSM-93.  `Proc-1` (the RTL-adds-one dispatch convention, relocated
    # since ASM-60) is a reference to a label, not a location: a target one
    # byte before a labelled address gets no label of its own and the field is
    # spelled `Proc-1`.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_dispatch_minus_one
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_dispatch_minus_one.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_dispatch_minus_one PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    # Ledger DSM-33 / DSM-93: call-table NotImp-1 (mid-operand -1 target) must
    # keep its size=4 cRELOC; seed Entry and spell label-1, not a DB run.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_calltable_notimp
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_calltable_notimp.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_calltable_notimp PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    # Ledger DSM-33: GS/OS inline ADRL/DC.L pBlock must keep size=4
    # cRELOC (R4) and cINTERSEG (I4); primary gsos.macros.src spells DC.L &params.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_gsos_adrl_pblock
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_gsos_adrl_pblock.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_gsos_adrl_pblock PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)

        add_test(NAME deasmiigs_r2_abs_anchor_delta
                 COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_r2_abs_anchor_delta.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_r2_abs_anchor_delta PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 120)

        add_test(NAME deasmiigs_r2_abs_pea_labelm1
                 COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_r2_abs_pea_labelm1.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_r2_abs_pea_labelm1 PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 120)

        add_test(NAME deasmiigs_r4_dl_adjacent_str
                 COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_r4_dl_adjacent_str.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_r4_dl_adjacent_str PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)

        add_test(NAME deasmiigs_r4_dl_mediactl_mvn
                 COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_r4_dl_mediactl_mvn.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_r4_dl_mediactl_mvn PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)

        add_test(NAME deasmiigs_r3_long_anchor_delta
                 COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_r3_long_anchor_delta.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_r3_long_anchor_delta PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 120)

        add_test(NAME deasmiigs_i2_toolcall_xwidth
                 COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_i2_toolcall_xwidth.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_i2_toolcall_xwidth PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)

        add_test(NAME deasmiigs_i2_abs_force
                 COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_i2_abs_force.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_i2_abs_force PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 120)


        add_test(NAME deasmiigs_i2_tooltable_dw
                 COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_i2_tooltable_dw.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_i2_tooltable_dw PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)

        add_test(NAME deasmiigs_controlmgr_imm16_cluster
                 COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_controlmgr_imm16_cluster.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_controlmgr_imm16_cluster PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 120)

        add_test(NAME deasmiigs_qdaux_dw_table_branchish
                 COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_qdaux_dw_table_branchish.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_qdaux_dw_table_branchish PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 120)

        add_test(NAME deasmiigs_bankword_anchor_delta
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_bankword_anchor_delta.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_bankword_anchor_delta PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)

        add_test(NAME deasmiigs_lw_adb_imm8_cluster_guard
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_lw_adb_imm8_cluster_guard.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_lw_adb_imm8_cluster_guard PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)

        # Ledger DSM-98: a relocation record that agrees with the current width
        # keeps it against an unreferenced straddled label (Epson PrPicFile).
        add_test(NAME deasmiigs_record_keeps_width
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_record_keeps_width.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_record_keeps_width PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)

        # Ledger DSM-99: a relocated (abs,X)/(abs) operand with a mid-instruction
        # target is spelled anchor+delta, not with an absolute orphan equate.
        add_test(NAME deasmiigs_indirect_orphan_anchor
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_indirect_orphan_anchor.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_indirect_orphan_anchor PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 120)

        # Ledger DSM-100: a four-byte relocated table entry `dc.L Name-1`
        # keeps its record (Apple's Setup tool call tables).
        add_test(NAME deasmiigs_table_long_minus1
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_table_long_minus1.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_table_long_minus1 PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)

        # Ledger DSM-101: a pointer table continues over painted code where a
        # two-byte record starts at the entry (Apple's MIDISynth NoteOn VGtbl).
        add_test(NAME deasmiigs_table_record_outranks_paint
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_table_record_outranks_paint.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_table_record_outranks_paint PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)

        # Ledger DSM-102: a label referenced only by a self-modifying store is
        # not an instruction boundary (Apple's MIDISynth NoteOn VGvec).
        add_test(NAME deasmiigs_smc_label_not_boundary
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_smc_label_not_boundary.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_smc_label_not_boundary PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)

        # Ledger DSM-103: a relocated 16-bit immediate with an unnamed target is
        # spelled anchor+delta (Apple's Console driver `ldx #<buf / ldy #^buf`).
        add_test(NAME deasmiigs_imm_anchor_delta
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_imm_anchor_delta.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_imm_anchor_delta PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # Ledger DSM-104: a block move's relocated bank bytes are operands, spelled
        # as addresses (Apple's AppleDisk5.25 `mvn xtra_dstat1,dstat1`).
        add_test(NAME deasmiigs_block_move_bank
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_block_move_bank.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_block_move_bank PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)

        add_test(NAME deasmiigs_dsm33_last3_idx_pea
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_dsm33_last3_idx_pea.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_dsm33_last3_idx_pea PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)

        add_test(NAME deasmiigs_dsm33_super_idx_orphan_equ
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_dsm33_super_idx_orphan_equ.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_dsm33_super_idx_orphan_equ PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)

        add_test(NAME deasmiigs_dsm33_super_addr_table_dw
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_dsm33_super_addr_table_dw.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_dsm33_super_addr_table_dw PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)

        add_test(NAME deasmiigs_dsm33_super_qdaux_wind_pea
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_dsm33_super_qdaux_wind_pea.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_dsm33_super_qdaux_wind_pea PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)

        add_test(NAME deasmiigs_dsm33_super_tl_scrap_imm
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_dsm33_super_tl_scrap_imm.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_dsm33_super_tl_scrap_imm PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)

    endif()

    # Ledger DSM-86.  The target of an intersegment call is a code entry; the
    # tracer followed INTERSEG records only while under a quarter of the image
    # was code, so a PROC reached only from another segment was a `DB` run.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_call_seeding
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_call_seeding.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_call_seeding PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 180)
    endif()

    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_reloc_fidelity
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/reloc_fidelity.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>
                    # Ledger DSM-64.  Deviation went 2982 -> 2991 while INVENTED
                    # sites went 235 -> 213.  That is the artifact DSM-39
                    # documents in reloc_fidelity.py itself: deviation counts
                    # RECORDS and cannot tell a lost relocation from a removed
                    # FABRICATION -- it once scored the removal of 2874 invented
                    # intersegment pointers as a regression.  Site counts are the
                    # authority here, and three of them tightened in the same
                    # change: lost 3196 -> 3190, invented 235 -> 213, modules
                    # losing 107 -> 106.
                    # 1787 -> 1741 with DSM-80: 208 bank-word records that
                    # came back with the wrong shift now come back right, and
                    # 150 intersegment ones that came back wrong are no longer
                    # emitted at all -- which this RECORD count scores as loss,
                    # exactly as DSM-35 warned.  The site numbers are the
                    # authority; this one guards against gross regression.
                    # 1742 -> 1601 with the bank-word SEGREF (DSM-80, second
                    # half), DSM-78 and DSM-81 on 2026-09-02; -> 1278 with
                    # DSM-79 (jump tables emitted as data).
                    # -> 794 with DSM-82/83/84 and the bank word in tables,
                    # -> 353 with DSM-85 (width oracle), DSM-86 (call seeding)
                    # and DSM-87 (the tracer resolves call targets by record);
                    # -> 318 with DSM-88 (mid-instruction targets seeded unless
                    # a store references them); -> 317 with DSM-89.
                    # 2026-09-05: 88 (positional) -> 112 (current) as ASM-SELECT
                    # emits more F5/F6/E3 records that deasm does not fully
                    # return; site-level non-SUPER ratchet is authoritative.
                    # -> 105 after DSM-33 selector recovery (XCE width + #>):
                    # I2/-8 25->21, non-SUPER missing 123->122; record deviation
                    # fell with the recovered immediates.
                    # After SUPER address-table DW dsm51 (2026-09-06 CT):
                    # SANE 5 R2 absnum + MISC 2 R2 orphan-EQU via dsm51_reloc_field
                    # in address-table emit (Label-1 / landable / anchor+$delta).
                    # SUPER-missing 13->6; correct 16873->16880; deviation 9->8;
                    # losing 2->1. SANE cleared from losing modules.
                    # deasmiigs_dsm33_super_addr_table_dw registered.
                    # Evidence: reloc-fidelity-after-sane-misc-dw-detail.log,
                    # classify-super-resid13-sites.log,
                    # sane-misc-dw-fail-before-pass-after-note.txt.
                                        # DSM-33 IMM symdiff + PHD narrow (2026-09-06 CT):
                    # asmiigs IMM symdiff cRELOC for #End-Start; deasm spells
                    # GLOBAL pairs + ENTRY for emitted names; PHD;TSC 16/16 only
                    # with SEC;SBC #. non-SUPER 3->0; correct 16893->16896;
                    # SUPER-missing 4; deviation 3->0; losing 3->0.
                    # Evidence: reloc-fidelity-after-phd-symdiff.log,
                    # linked-roundtrip-after-phd-symdiff.log,
                    # ctest-probes-after-phd-symdiff.log,
                    # phd-overseed / phd-fix-retest notes.
--max-deviation 0
                    # Ledger TST-15 (2026-09-02).  Every site number below was
                    # re-baselined when the gate learned to read `$F7` SUPER
                    # page lists.  The old key saw 9269 / 1858 / 83 at the same
                    # commit; the full view is 12693 correct / 2262 missing /
                    # 98 wrongly added, plus 363 relocated on both sides with a
                    # DIFFERENT shift or kind, which the old key scored as
                    # correct.  72 of the old 83 "wrongly added" were correct
                    # recoveries of SUPER-packed sites; 628 of the missing were
                    # never counted at all.
                    # 98 -> 89 with DSM-78: an operand is named only when a
                    # record STARTS at it with its size, so a mis-decoded
                    # instruction that merely overlaps a record no longer
                    # acquires an invented reference, and a record-free OMF
                    # names nothing.  89 -> 87 with DSM-79.
                    --max-wrongly-added 87
                    # Ledger DOC-16.  Nothing gated the two numbers this file
                    # quotes most: SITES LOST (the DSM-33 headline, moved
                    # 5392 -> 3207 by DSM-50/51/52/54) and the count of modules
                    # losing anything.  --max-deviation counts RECORDS and
                    # --max-wrongly-added counts relocations we add that the original lacks; neither pins losses,
                    # so the whole gain was unprotected.
                    # Tightened with DSM-57's emitter half (2026-08-31):
                    # 3207 -> 3196 lost.  --max-wrongly-added moved 234 -> 235 in the
                    # same change, which is the trade that half makes: eleven
                    # relocations recovered for one fabricated, with code
                    # identity holding at 157 of 157 and whole-object identity
                    # 14 -> 16.
                    # 2262 -> 2412 with DSM-80: the 150 bank-word INTERSEG
                    # sites (`pea ^OtherSegLabel`, `DW ^OtherSegLabel`) that
                    # used to come back with the wrong shift are now declined
                    # -- `^&SEGREF` does not assemble -- and counted as the
                    # honest misses they are.
                    # 2412 -> 2263 once the assembler could spell
                    # `^&SEGREF` (150 of those misses came back) and DSM-81
                    # named the 16-bit immediates the object relocates;
                    # -> 1851 with DSM-79: the entries of every table behind
                    # `jmp (table,X)` come back as relocated words.
                    # -> 1241 with DSM-82, DSM-83 (short-indexed operands
                    # named from their records), DSM-84 (same-segment DL in
                    # pointer tables) and `DW ^Label` inside byte runs;
                    # -> 633 with DSM-85, DSM-86 and DSM-87; -> 575 with DSM-88;
                    # -> 573 with DSM-89 (the cross-reference pass resolves
                    # operands through the object's records); -> 353 with
                    # DSM-90 and DSM-91; -> 157 with DSM-92.
                    # ASM-60/ASM-61 changed the ORIGINALS: `dc.l Proc-1` and
                    # every other `label +/- const` data field now carries its
                    # record, so the denominator grew by ~1500 sites and the
                    # numbers before and after are not comparable.  On the
                    # corrected objects: 1213 -> 391 (ASM-61's $E3 offsets
                    # printed in full) -> 245 with DSM-93 (`Entry-1`).
                    # 2026-09-05: total MISSING 255 with 132 SUPER. Gate NON-SUPER 123.
                    # Positional originals: 231/99; current adds I2/-8 + R2/-8
                    # selector sites unrecovered (ASM-SELECT honesty / DSM-33).
                    # After selector recovery (same day): MISSING 257 / SUPER 135 /
                    # non-SUPER 122; I2/-8 25->21. R2/-8 still 2. SUPER open.
                    # Evidence: build-acceptance-20260905/reloc-fidelity-after-dsm33-detail.log
                    # and ctest-dsm33-reloc-linked.log.
                    # After DSM-93 NotImp-1 entry seeding (2026-09-05): non-SUPER 115->99,
                    # deviation 98->91, min-correct 16633->16696, max-losing 38->35.
                    # After GS/OS inline ADRL pBlock reloc (2026-09-05): non-SUPER 99->84,
                    # deviation 91->76, min-correct 16696->16711, max-losing 35->33;
                    # R4 21->10, I4 4->0. Evidence: reloc-fidelity-after-adrl-detail.log.
                    # After R2 ABS sta/pea use-site anchor+$delta (2026-09-05): non-SUPER 84->73,
                    # deviation 76->69, min-correct 16711->16747, max-losing 33->30;
                    # R2 ABS 17->7 (ABS:sta cleared). Evidence: reloc-fidelity-after-r2abs-detail.log.
                    # After R3 LONG ABS use-site >anchor+$delta (2026-09-05): non-SUPER 73->67,
                    # deviation 69->63, min-correct 16747->16757, max-losing 30->28;
                    # ListMgr 4 R3 SMC cleared. Evidence: reloc-fidelity-after-r3long-detail.log.
                    # After I2 toolbox ldx #$tttt / jsl $E10000 X-width force (2026-09-05):
                    # non-SUPER 67->62, deviation 63->58, min-correct 16757->16761, max-losing 28;
                    # I2 28->22; tl ResetIt lda #UserDummyTable recovered.
                    # Evidence: reloc-fidelity-after-i2toolcall-detail.log, i2-toolcall-{fail-before,pass-after}.log.
                    # After I2 ABS/BIT force + string-guard (2026-09-05):
                    # non-SUPER 62->46, deviation 58->42, min-correct 16761->16779, max-losing 28->21;
                    # R2 ABS:pea Label-1/<<8: non-SUPER 46->39, deviation 42->35, min-correct 16779->16803, max-losing 21->17;
                    # R4 DL/DW Entry-1 adjacent-data (2026-09-06): non-SUPER 39->33, deviation 35->29,
                    # min-correct 16803->16816, max-losing 17->15; R4 8->2 (MediaCtl OldPrefix/DriverPath remain).
                    # Evidence: reloc-fidelity-after-r4dl-detail.log, classify-nonsuper-after-r4dl.log,
                    # r4dl-{fail-before,pass-after}.log.
                    # I2 22->14 (I2+DB_run 8->0). Evidence: reloc-fidelity-after-i2absforce-detail.log.
                    # DSM-33 I2 tool-table DW (2026-09-06 CT): demote dc.b toolNum
                    # tag on size=2 mark_data fallthrough. tl startstop @startupTable
                    # I2 14->6; non-SUPER 31->24; correct 16818->16825; deviation 27->19;
                    # losing 14. deasmiigs_i2_tooltable_dw registered.
                    # Evidence: reloc-fidelity-after-i2tooltable-detail.log,
                    # classify-nonsuper-after-i2tooltable.log,
                    # i2-tooltable-{fail-before,pass-after}.log.
                    # DSM-33 ControlMgr IMM16 cluster + QDAux DW branchish (2026-09-06 CT):
                    # clustered size=2 after imm-mx forces LONGA/LONGI; reloc-covered
                    # opc skips force_imm16 (DW high-byte $09 as ORA#). non-SUPER 24->14;
                    # correct 16825->16838; deviation 19->9; losing 14->11; I2 6->2.
                    # ControlMgr + QDAux_qdaux cleared. deasmiigs_controlmgr_imm16_cluster
                    # + deasmiigs_qdaux_dw_table_branchish registered.
                    # Evidence: reloc-fidelity-after-cm-qdaux-detail.log,
                    # classify-nonsuper-after-cm-qdaux.log.
                    # DSM-33 IW bankword pea>>16 + MM/IW DW_labelish (2026-09-06 CT):
                    # seed bankword targets + landable_fix; spell bare ^Name;
                    # orphan DW requires landable else anchor+$delta. non-SUPER 14->10;
                    # correct 16838->16848; deviation 9->7; losing 11->9. IW+MM cleared.
                    # deasmiigs_bankword_anchor_delta registered. seedfill R2/-16 residual
                    # (blackPat zero/BRK; Sym+$delta>>16 declined to avoid wrong-kind).
                    # Evidence: reloc-fidelity-after-bankword-detail.log,
                    # classify-nonsuper-after-bankword.log,
                    # bankword-{fail-before,pass-after}.log.
                    # DSM-33 LW StatusLaser + ADB INITSKI imm8 cluster guard (2026-09-06 CT):
                    # ControlMgr IMM16 cluster force must not widen an 8-bit IMM that
                    # DSM-90 already agrees with (lda #CReturn/sta String; ldx #^INTSRQ).
                    # non-SUPER 10->4; correct 16848->16854; deviation 7 (unchanged); losing 9->6.
                    # LW+ADB+AppleTalk cleared (STA abs force rejected: Epson ABS:and regression).
                    # deasmiigs_lw_adb_imm8_cluster_guard registered.
                    # Residual: seedfill R2/-16 IMM, SANE/WindMgr IDX, tl_mount DB.
                    # Evidence: reloc-fidelity-after-lw-adb-detail.log,
                    # classify-nonsuper-after-lw-adb.log, lw-adb-{fail-before,pass-after}.log.
                    # DSM-33 QDAux seedfill BlackPat bankword (2026-09-06 CT):
                    # bankword landable_fix demote must also clear instr_starts whose
                    # opcode length would swallow the target even when is_code[target]
                    # is clear (ColorTable $FFFF at $0B93 as 4-byte SBC past $0B95).
                    # non-SUPER 4->3; correct 16854->16856; losing 6->5; deviation 7->8
                    # (+1 count delta from ColorTable/BlackPat reshape; seedfill R2/-16 cleared).
                    # deasmiigs_bankword_anchor_delta now hard-gates seedfill #^.
                    # Residual: SANE IDX:lda, WindMgr IDX:dispatch, tl_mount PEA DB.
                    # Evidence: reloc-fidelity-after-seedfill-detail.log,
                    # classify-nonsuper-after-seedfill.log.
                    # DSM-33 last-3 IDX/PEA (2026-09-06 CT):
                    # SANE ABS_Y anchor+$delta; WindMgr (abs,X) &SEGREF + asmiigs
                    # nested-paren SEGREF parse; tl_mount force PEA for R2/-16
                    # plus demote prior instr swallowing PEA opcode (TextMount).
                    # non-SUPER 3->0; correct 16856->16863; losing 5->2;
                    # deviation 8->9 (+1 count delta from PEA reshape / F5+7 F7-2).
                    # deasmiigs_dsm33_last3_idx_pea registered.
                    # Evidence: reloc-fidelity-after-last3-detail.log,
                    # ctest-dsm33-last3.log.
                    --max-missing-non-super 0
                    # Ledger DSM-77 / DSM-80.  A site the reassembly relocates
                    # with the wrong kind (INTERSEG -> local) or the wrong shift
                    # (bank word -> low word) is a wrong reference that links
                    # to the wrong address; before TST-15 it counted as kept.
                    # 363 -> 361 with DSM-77 (the two INTERSEG-as-local
                    # references are now honest MISSING sites: 2260 -> 2262),
                    # 361 -> 3 with DSM-80: 206 local bank words carry `^`,
                    # and the 150 intersegment ones are `^&SEGREF` now that
                    # the assembler spells it.  The 2 left are `R2/-16 -> R2`
                    # whose target the orphan walk called an EQU while the
                    # emitter labelled it (DSM-82), so deasmiigs withheld the
                    # `^`.  (DSM-79 took the last `R4 -> R2`: a table the
                    # resolver had read across a segment end.)
                    # -> 0 with DSM-82: the orphan walk no longer defines a
                    # name twice.  0 is a real ratchet here, not "do not gate".
                    --max-wrong-kind 0
                    # A floor on the successes.  The maxima cannot see a smaller
                    # corpus -- a mis-set ORCA_AINCLUDE turns 4 assemble failures
                    # into 66 and every count FALLS -- so this is the one number
                    # that fails when the denominator quietly shrinks.
                    # 12693 -> 12695 with ASM-58: two exported labels moved to
                    # their real offsets in the ORIGINAL object, and the
                    # decompile had been reproducing the right ones all along.
                    # 12695 -> 12901 with DSM-80, -> 13052 with its
                    # `^&SEGREF` half, DSM-78 and DSM-81, -> 13465 with DSM-79.
                    # -> 14077 with DSM-82/83/84, -> 14685 with DSM-85/86/87,
                    # -> 14743 with DSM-88, -> 14745 with DSM-89.
                    # 2026-09-05: 16706 (positional) -> 16631 (current); floor tracks kept sites
                    # after ASM-SELECT emits unrecovered I2/-8/R2/-8 (DSM-33).
                    # -> 16629 with selector recovery: XCE width tracking on the
                    # instr_starts scan recovered #> immediates but also changed
                    # decode of a few SUPER-adjacent modules (SUPER missing
                    # 132->135; explicit-from-SUPER correct 19->26). Net -2
                    # correct / -1 non-SUPER missing. Not a silent loosen --
                    # headline selector and non-SUPER metrics improved.
                    # After SUPER R2/R3 IDX orphan-EQU reorder (2026-09-06 CT):
                    # ABS,X/Y (+ LONG indexed) spell landable anchor+$delta before
                    # accepting orphan EQU. seedfill 7 + MediaCtl 2 + qdaux 1 R3;
                    # SUPER-missing 23->13; correct 16863->16873; non-SUPER 0 held.
                    # Evidence: reloc-fidelity-after-super-idx-detail.log,
                    # classify-super-r2r3-{before,after}.log,
                    # super-idx-anchor-fail-before-pass-after-note.txt.
                    # After QDAux R3 dsm51 sz=3 ADR + WindMgr pea
                    # Label+$80000000>>16 (2026-09-06 CT): SUPER-missing 6->3;
                    # correct 16880->16883. Remaining: MISC IDX:lsr desync,
                    # WindMgr IMM:ldx #@end-@start-2 (@-local reloc), StdFile
                    # JMP:jsr abs desync. deasmiigs_dsm33_super_qdaux_wind_pea
                    # registered.
                    # After tl_startstop/Scrap SUPER IMM clear (2026-09-06 CT):
                    # local #End-Start[-N] + BRK/COP demote for load-IMM
                    # address targets. SUPER-missing 4->0; correct 16896->16900.
                    # 16900 -> 16895 (2026-10-25 audit, measured on a clean build of
                    # 3bdbe2c): the corpus is now 16896 sites (16895 correct + 1 MISSING
                    # SUPER-carried R2, IW Draftprocs+0x81), was 16901 at d8b2a9f.  The 5
                    # sites are not lost relocations: symdiff f2fc6a1 made the assembler
                    # stop emitting records for size-2 label-difference words, so the
                    # ORIGINAL objects carry 5 fewer sites (denominator shrank; every
                    # other ratchet -- deviation 0, wrong-kind 0, wrongly-added <= 87,
                    # non-SUPER missing 0, losing 0 -- is unchanged and passes).
                    # 16895 -> 16896 once the last SUPER-carried R2 (IW Draftprocs+0x81)
                    # was recovered (deasmiigs_table_unrelocated_entry): 16896 correct,
                    # 0 MISSING, 0 wrongly added.
                    # 16896 -> 16882 (2026-10-25, FIRST_PRINCIPLES step 1+2): step 1
                    # (@N EQU binds to its value) took the module set to 16911 correct
                    # (+15, 0 MISSING/ADDED/WRONG); step 2 (a bare GOTO/AGO skips the text
                    # it jumps over, 046b379) then stopped assembling the other-variant
                    # text in IW.ASM's include files, which carried 29 sites (IW.ASM 1721
                    # -> 1692 correct; no other module moved -- per-module comparison of
                    # the two builds).  Denominator shrank, same as the symdiff note above;
                    # deviation 0, wrong-kind 0, wrongly-added <= 87, missing 0, losing 0.
                    # 16882 -> 16817 with ASM-156 (2026-11-09): a BRL into another
                    # segment is a RELEXPR naming its target, as MPW AsmIIGS writes it,
                    # not a 2-byte INTERSEG.  Those 321 sites leave this count and are
                    # measured as expression records below.  The same corpus before
                    # and after: sites 17138 -> 16817 (-321), expression records kept
                    # 3505 -> 3829 (+324), missing 13 -> 10; the total of 20656 is
                    # unchanged.  0 MISSING, 0 wrongly added, deviation 0.
                    --min-correct 16817
                    # DSM-94: the imports.  0 kept of 3314 before it (every
                    # import came back as its placeholder); 3232 after, none
                    # invented.  Most of the 82 sit in library segments the
                    # tracer never reaches, emitted as DB.
                    # 3232 -> 3279 with DSM-95: the routines a tool's call
                    # table names are traced in the dispatcher's 16/16.
                    # 3279 -> 3829 (2026-11-09, ASM-156): measured 3505 before
                    # it; +321 are the BRLs above, +3 are records the old tools
                    # lost too (WindMgr, TEXT.TOOLS, ControlMgr).  Only MediaCtrlMgr's
                    # 10 remain missing.
                    --min-expr-kept 3829
                    --max-expr-added 0
                    # 106 -> 107 with DSM-80 (a module whose only intersegment
                    # bank-word entries were emitted WRONG emitted none; by
                    # record count that is "losing" -- DSM-35's artifact), and
                    # back to 106 once `^&SEGREF` could carry them, and 99
                    # with DSM-79, 82 with DSM-82/83/84, 66 with DSM-85/86/87,
                    # 65 with DSM-88.
                    --max-losing 0)
        set_tests_properties(deasmiigs_reloc_fidelity PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 900)
    endif()

    # Ledger DSM-27: an instruction must not be decoded across a known label.
    # The fixture is adb.asm's defect in nine lines; note that its byte-comparison
    # assertion PASSES against the pre-fix build -- the bad decode resynchronises at
    # the same byte count, which is exactly why no whole-object check could see it.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs)
        add_test(NAME deasmiigs_width_anchor
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_width_anchor.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_width_anchor PROPERTIES
            LABELS "deasmiigs;validate;regression"
            TIMEOUT 300)
    endif()

    # Ledger DSM-32: `&SEGREF(<segment>, <offset>)` is the language change that row's
    # STOP NOTICE asks for -- "the label at offset M of segment N" without exporting it.
    # The `$E3`/`$F6` INTERSEG record names a segment and an offset, not a symbol, so the
    # source was strictly less expressive than the format it targets, and five attempts
    # to work around that were reverted.  The test asserts the target is NOT exported:
    # if it is, this is `ENTRY` with extra syntax and carries the cost that reverted
    # attempts 4 and 5.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs AND TARGET dumpiigs)
        add_test(NAME asmiigs_segref
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_segref.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_segref PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 300)
    endif()

    # Ledger ASM-54: DW/DL found each operand's end with `strchr(p, ',')` -- the first
    # comma anywhere -- so an expression function's argument list was cut in half:
    # `DW &SEGREF(SEGB,$0004)` became `&SEGREF(SEGB` plus `$0004)`, two words where the
    # source wrote one.  The fix is scoped to operands starting with `&`, and the third
    # assertion is why: counting paren depth over EVERY operand moved ControlMgr.asm,
    # whose data operands carry comments like `(added oct 3 88)`.  Parens in prose are
    # not syntax.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET dumpiigs)
        add_test(NAME asmiigs_data_function_operand
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_data_function_operand.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_data_function_operand PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
    endif()

    # Ledger ASM-62: ORCA/M's SALID table takes 56 Mac OS Roman bytes as letters in a
    # label, ORCA/C's charKinds 73; asmiigs took none, so a C name ORCA/C accepts
    # (conformance C24.0.3) could not be assembled.  Asserts on the object's bytes:
    # A-umlaut and a-umlaut stay two values, the $B3 glyph after a name is still >=,
    # a segment name keeps its bytes, and $A9 is still no letter.  The twin check
    # compares the records against the same program with ASCII names: a label the
    # definition and reference sides classed differently came back as a constant
    # with no relocation.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET dumpiigs)
        add_test(NAME asmiigs_mac_roman_labels
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_mac_roman_labels.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_mac_roman_labels PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
    endif()

    # Ledger ASM-63: a block move's label operand is an address whose BANK the
    # loader fixes.  ORCA/M keeps it as an expression shifted -16 (FSntx.asm
    # MV3); asmiigs assembled the label's offset low byte with no relocation,
    # so Apple's ATPatch drivers copied their command tables out of bank $5A.
    # The assertion is on the relocation records, not the exit code.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET dumpiigs)
        add_test(NAME asmiigs_block_move_reloc
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_block_move_reloc.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_block_move_reloc PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # ASM-88: a block-move operand may be &SEGREF(seg,off); the operands
        # split at the first comma outside parentheses.
        add_test(NAME asmiigs_block_move_segref
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_block_move_segref.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_block_move_segref PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # ASM-89: the SEP/REP pseudo-instructions (longmx, shortm, data16, ...)
        # emit their bytes and set the width.
        add_test(NAME asmiigs_mode_emit_pseudos
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_mode_emit_pseudos.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_mode_emit_pseudos PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # ASM-90: ORCA's ph2/ph4/pl2/pl4 built-ins assemble as their expansions.
        add_test(NAME asmiigs_orca_push_pull
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_push_pull.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_orca_push_pull PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # DSM-105: an 8-bit immediate holding the low or high byte of an
        # address (`ldx #<Str / ldy #>Str`) keeps its size-1 record.
        add_test(NAME deasmiigs_imm8_byte_window
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_imm8_byte_window.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_imm8_byte_window PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-106: a size-1 `#<`/`#>` record after an immediate opcode fixes
        # its width, as the `#^` bank byte already did (DSM-33).
        add_test(NAME deasmiigs_imm8_byte_window_width
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_imm8_byte_window_width.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_imm8_byte_window_width PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-107: with no width flag, an OMF object's entry width (and a
        # segment's, where its own records disagree) follows its relocation
        # records; --emulation forces 8/8.
        add_test(NAME deasmiigs_entry_width_auto
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_entry_width_auto.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_entry_width_auto PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 600)
        # DSM-108: an ORG'd segment keeps its ORG (`PROC EXPORT,ORG $6800`)
        # and its records, whose fields hold value + ORG.
        add_test(NAME deasmiigs_seg_org
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_seg_org.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_seg_org PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 600)
        # DSM-109: a mid-instruction label in an ORG'd segment is EQU'd at
        # ORG + offset, not at the image base plus the offset.
        add_test(NAME deasmiigs_seg_org_orphan
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_seg_org_orphan.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_seg_org_orphan PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-110: both halves of a flagged proc pointer (Label+$80000000)
        # keep the flag in their record values, named or as anchor+delta.
        add_test(NAME deasmiigs_flag_low_word
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_flag_low_word.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_flag_low_word PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # ASM-93: re-entering a SEG continues it (unconditional since ASM-184);
        # GS.OS Loader.a's LoaderInit no longer lands over CallTable.
        add_test(NAME asmiigs_seg_resume
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_seg_resume.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_seg_resume PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # ASM-94: reused PROC labels bind to their own PROC by default; the
        # retired ROSETTA_PROC_SCOPE / ROSETTA_PROC_LOCAL_REF_ABS do nothing.
        add_test(NAME asmiigs_proc_flags_retired
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_proc_flags_retired.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_proc_flags_retired PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # ASM-184: the 26 class A env switches are gone; every corpus scope with
        # all of them set to 0, then 1, still equals its blessed baseline.
        # ROS-3: one test per piece.  The single test ran all three scopes
        # twice and timed out at 1800 s; the binary-name check needs no corpus
        # and now runs on every host.
        add_test(NAME asmiigs_env_gates_removed_names
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_env_gates_removed.py
                    --asmiigs $<TARGET_FILE:asmiigs> --scope names)
        set_tests_properties(asmiigs_env_gates_removed_names PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 120)
        foreach(_egr_scope toolbox_asm toolbox_a masters)
            add_test(NAME asmiigs_env_gates_removed_${_egr_scope}
                COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                        ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_env_gates_removed.py
                        --asmiigs $<TARGET_FILE:asmiigs> --scope ${_egr_scope})
            set_tests_properties(asmiigs_env_gates_removed_${_egr_scope} PROPERTIES
                LABELS "asmiigs;corpus;regression"
                SKIP_RETURN_CODE 77
                TIMEOUT 1800)
        endforeach()
        # ASM-95: a forward branch to label+/-N tightens like one to label.
        add_test(NAME asmiigs_branch_addend_relax
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_branch_addend_relax.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_branch_addend_relax PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # ASM-96: a pad ORG at a SEG's end does not move the origin that
        # INTERSEG targets into that segment are rebased against.
        add_test(NAME asmiigs_seg_pad_org_interseg
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_seg_pad_org_interseg.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_seg_pad_org_interseg PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # ASM-97: an ORG value below an ORG'd segment's start is an offset
        # from it, padded with zeros (BASIC.SYSTEM/BLaunch.aii).
        add_test(NAME asmiigs_org_offset_in_orgd_proc
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_org_offset_in_orgd_proc.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_org_offset_in_orgd_proc PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # ASM-98: an ENTRY's label wins over an earlier PROC's private label.
        add_test(NAME asmiigs_entry_label_over_private
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_entry_label_over_private.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_entry_label_over_private PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # ASM-99: an EXPORTed label of a file-scope ENTRY name takes it over.
        add_test(NAME asmiigs_entry_export_takes_over
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_entry_export_takes_over.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_entry_export_takes_over PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # ASM-100: a PROC of an ENTRY name defines it; a later label stays local.
        add_test(NAME asmiigs_entry_proc_then_private
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_entry_proc_then_private.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_entry_proc_then_private PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # ASM-101: in a shared SEG a PROC replaces an earlier private label of its name.
        add_test(NAME asmiigs_proc_replaces_private_in_seg
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_proc_replaces_private_in_seg.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_proc_replaces_private_in_seg PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # ASM-102: an in-PROC ENTRY inside a SEG names that PROC's label.
        add_test(NAME asmiigs_inproc_entry_in_seg
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_inproc_entry_in_seg.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_inproc_entry_in_seg PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # DSM-111: a segment that opens with rep #$30 is decoded native.
        add_test(NAME deasmiigs_leading_rep_native
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_leading_rep_native.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_leading_rep_native PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-112: an unreached segment that opens with code is decoded; a
        # table of pointers is not.
        add_test(NAME deasmiigs_unreached_seg_seed
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_unreached_seg_seed.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_unreached_seg_seed PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-113: record-free segments -- width from a clean 16/16 straight
        # decode (ControlMgr IsItSuper), EXPR records as evidence, BRL
        # interseg targets seeded, record-free leaf routines seeded.
        add_test(NAME deasmiigs_norecord_seg_width
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_norecord_seg_width.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_norecord_seg_width PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-114: an unreached opening that runs into traced code in the
        # same width is seeded (Events' Mouse).
        add_test(NAME deasmiigs_join_traced_seed
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_join_traced_seed.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_join_traced_seed PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-115: a record-free segment's width from where its branches
        # land; an opening forward brl (MPW debug name) judged at its target.
        add_test(NAME deasmiigs_branch_align_width
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_branch_align_width.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_branch_align_width PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-116: an OMF object's seeds keep DSM-107's state; `[abs]` keeps
        # its relocation; an exported entry after a return is seeded; an XCE
        # back to emulation states LONGA/LONGI OFF.
        add_test(NAME deasmiigs_omf_entry_state
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_entry_state.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_entry_state PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-117: an OMF object without an ENTRY field enters at offset 0;
        # MLI parameter blocks keep their record; after a flow end the emit
        # walk takes the traced width.
        add_test(NAME deasmiigs_omf_first_entry
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_first_entry.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_first_entry PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-118: GS/OS inline calls are stepped over; call targets keep
        # the width their callers traced.
        add_test(NAME deasmiigs_omf_gsos_inline
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_gsos_inline.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_gsos_inline PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-119: a block move's two bank records do not contradict the
        # width of the immediate before it.
        add_test(NAME deasmiigs_omf_block_move_width
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_block_move_width.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_block_move_width PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-121: an exported code label nothing in the object reaches is
        # traced when its bytes read as code.
        add_test(NAME deasmiigs_omf_exported_unreached
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_exported_unreached.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_exported_unreached PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-122: exported labels inside a segment keep their export.
        add_test(NAME deasmiigs_omf_interior_exports
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_interior_exports.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_interior_exports PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-123: a shift=-8/+8 record in a data field keeps its record
        # (`DW Label-1<<8`).
        add_test(NAME deasmiigs_omf_selector_data
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_selector_data.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_selector_data PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-124: gap recovery continues only from a traced instruction
        # that falls into the gap.
        add_test(NAME deasmiigs_gap_fallthrough
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_gap_fallthrough.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_gap_fallthrough PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-125: a direct-page operand keeps its size=1 cINTERSEG
        # (`sta <&SEGREF(seg,off)`).
        add_test(NAME deasmiigs_omf_dp_interseg
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_dp_interseg.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_dp_interseg PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-126: `lda #far>>8` across segments keeps its shift=-8
        # cINTERSEG (`lda #&SEGREF(seg,off)>>8`).
        add_test(NAME deasmiigs_omf_imm_interseg_shift8
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_imm_interseg_shift8.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_imm_interseg_shift8 PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-127: jump-table targets are traced in the state their
        # dispatch runs in.
        add_test(NAME deasmiigs_jump_table_dispatch_state
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_jump_table_dispatch_state.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_jump_table_dispatch_state PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-128: an INTERSEG field into an ORG-ed segment keeps its
        # record (field = target ORG + offset).
        add_test(NAME deasmiigs_omf_interseg_org_target
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_interseg_org_target.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_interseg_org_target PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-129: an object with a ZEXPR import is read as OMF and
        # keeps it (lib65816 reader).
        add_test(NAME deasmiigs_omf_zexpr_import
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_zexpr_import.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_zexpr_import PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-130: an OMF-shaped file the reader refuses is reported
        # on stderr, not silently decoded as a raw binary.
        add_test(NAME deasmiigs_omf_read_failure_warns
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_read_failure_warns.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_read_failure_warns PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-131: a byte-window immediate into an ORG-ed segment
        # keeps its record (field = byte of ORG + offset).
        add_test(NAME deasmiigs_omf_org_byte_window
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_org_byte_window.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_org_byte_window PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-132: an INTERSEG with a wrapped offset into an ORG-ed
        # segment keeps its record (32-bit ORG + offset).
        add_test(NAME deasmiigs_omf_interseg_org_wrapped
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_interseg_org_wrapped.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_interseg_org_wrapped PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-133: a RELOC with a wrapped value in an ORG-ed segment
        # keeps its record (#PROC+value).
        add_test(NAME deasmiigs_omf_reloc_org_wrapped
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_reloc_org_wrapped.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_reloc_org_wrapped PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-134: a 7C byte inside a traced operand is not read as
        # a jmp (abs,X) dispatch.
        add_test(NAME deasmiigs_jump_table_dispatch_in_operand
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_jump_table_dispatch_in_operand.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_jump_table_dispatch_in_operand PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-135: a decode that cuts a relocation record is not code
        # (tracer and gap recovery).
        add_test(NAME deasmiigs_decode_misfits_records
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_decode_misfits_records.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_decode_misfits_records PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-136: a reference to the end of its own segment keeps its record
        # (the name of the next segment no longer blocks the anchor).
        add_test(NAME deasmiigs_omf_reloc_segment_end
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_omf_reloc_segment_end.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_omf_reloc_segment_end PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-137: a relocated (abs,X) target before its segment keeps its
        # record (spelled as the segment name minus the distance).
        add_test(NAME deasmiigs_indirect_x_below_segment
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_indirect_x_below_segment.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_indirect_x_below_segment PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # DSM-138: the records set an immediate width (forced --longa/--longi
        # over 8-bit code; tracer and gap recovery).
        add_test(NAME deasmiigs_native_imm_width_from_records
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_native_imm_width_from_records.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_native_imm_width_from_records PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
        # ASM-91: a SUPER RELOC2/RELOC3 packs only records whose field holds
        # the value (not an ORG'd segment's ORG-relative ones).
        add_test(NAME asmiigs_super_org
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_super_org.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_super_org PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # ASM-92: &SEGREF(seg,off) into an ORG'd segment is that segment's
        # address (ORG + off), so its INTERSEG operand is off and its field ORG+off.
        add_test(NAME asmiigs_segref_org
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_segref_org.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_segref_org PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
        # ASM-64: an undeclared name carries the IMPORT form's relocation in
        # every operand form, not only as a lone name.
        add_test(NAME asmiigs_implicit_extern_reloc
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_implicit_extern_reloc.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_implicit_extern_reloc PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
    endif()

    # Ledger ASM-65: a branch or PER to an external symbol is a RELEXPR for the
    # linker (ORCA/M FSntx RL7 / FKeep SKREL), not a displacement from the
    # import's placeholder 0.  Asserted on the records and on the linked image.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET dumpiigs AND TARGET linkiigs)
        add_test(NAME asmiigs_branch_extern_reloc
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_branch_extern_reloc.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_branch_extern_reloc PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 300)
    endif()

    # Ledger ASM-53: `expressions.c` scans `RECORD.field` in a reference -- it must,
    # because ORCA's RECORD construct generates `<name>.RecordSize` and asmiigs reads
    # exactly such symbols out of OMF objects -- while the LABEL field stopped at the
    # dot.  So the name could be referenced and never defined: the reference became an
    # import, the assembler exited 0, and the link failed.  The assertion is on the
    # RELOCATION, not the exit code: a same-segment reference must produce a cRELOC and
    # no EXPR.  The undotted twin is the control that says the dot is the only variable.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs AND TARGET dumpiigs)
        add_test(NAME asmiigs_dotted_label
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_dotted_label.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_dotted_label PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 300)
    endif()

    # Ledger ASM-52: ASM-51's sibling in the DATA directives.  `DW nowhere`, with
    # the name in no symbol table anywhere, emitted CONST $0000 -- no external
    # reference, no diagnostic, and a link that SUCCEEDED, so a wrong object shipped
    # with every stage exiting 0.  The guard that would have caught it was already in
    # dir_data.c behind a default-OFF env var, which is why this test drives the
    # DEFAULT invocation: one that set ASM_EXPR_STRICT would have passed for years
    # while every real build stayed silent.  The ENTRY case is the control -- a
    # legitimate cross-segment reference must still relocate and must not warn.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs AND TARGET dumpiigs)
        add_test(NAME asmiigs_data_unresolved
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_data_unresolved.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_data_unresolved PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 300)
    endif()

    # Ledger DSM-45: a detected string may not cross a segment boundary.  The decoder
    # already refuses to (DSM-29) and the byte-run emitter already stops at one; the two
    # string paths did neither, so a run beginning near a segment's end swallowed the
    # next segment's opening bytes and emitted them in the wrong PROC.  Asserted on the
    # SEGMENT SIZES: the bytes are all still present and in order, so a flat comparison
    # of the whole image passes while every segment after the first is wrong.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs)
        add_test(NAME deasmiigs_string_segment_boundary
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_string_segment_boundary.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_string_segment_boundary PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
    endif()

    # Ledger DSM-32, the end-to-end half: deasmiigs emits `&SEGREF` for an operand its
    # INTERSEG records cover, so the relocation survives the round trip.  Asserted on
    # the RECORD, not the code bytes -- the whole point of DSM-32 is that code bytes can
    # match while the image is broken, so a byte comparison would pass against the very
    # defect this exists to catch.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_interseg_roundtrip
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_interseg_roundtrip.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_interseg_roundtrip PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
    endif()

    # Ledger DSM-94: an import named in an expression record -- `jsl FarFn`,
    # `pea ^DataW`, `brl TailFn` (a RELEXPR), `dc a4'Tab4'` -- survives the round
    # trip.  Asserted on the records: the defect kept every code byte.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs)
        add_test(NAME deasmiigs_extern_roundtrip
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_extern_roundtrip.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_extern_roundtrip PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
    endif()

    # Ledger DSM-95: a tool's routines are decoded as the dispatcher enters
    # them (16/16 after GluJoin's `rep #$30`), including an unexported ENTRY
    # behind a `brl`, a native RTS dispatch table, a label inside a Pascal
    # string and a PLP's restored widths.  Asserts the decoded instructions as
    # well as bytes, sites and records.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs AND TARGET dumpiigs)
        add_test(NAME deasmiigs_tool_dispatch_roundtrip
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_tool_dispatch_roundtrip.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(deasmiigs_tool_dispatch_roundtrip PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
    endif()

    # Ledger DSM-44: the orphan walk simulates the emitter's linear walk, so the two
    # must land on the same addresses.  The emitter refuses to decode an instruction
    # ACROSS a segment boundary and emits its first byte as data (DSM-29); this walk
    # did not, so it stepped over the boundary, landed one byte into the next segment,
    # and marked that address landable -- a label there got no EQU and the run refused.
    # qdaux was the last module in the corpus that still refused; this took refusals
    # to zero.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs)
        add_test(NAME deasmiigs_orphan_walk_boundary
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_orphan_walk_boundary.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_orphan_walk_boundary PROPERTIES
            LABELS "deasmiigs;validate;regression"
            TIMEOUT 300)
    endif()

    # Ledger DSM-42: DSM-27 breaks an ambiguous immediate's width by asking which
    # reading survives longer before covering one of the object's labels.  Comparing
    # only the DEPTH of the first straddle ties whenever both readings cover the same
    # label -- which is guaranteed when the label sits on the immediate's own OPERAND
    # byte, the shape self-modifying code makes.  Counting separates them.  Apple's
    # `QDAux/qdaux.asm` is the oracle: `lda #QDAuxVersion` is three bytes and
    # `QDAuxStatus sta 7,s` is at offset 3, and before this the walk read the
    # immediate 8-bit and misaligned everything after it.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs)
        add_test(NAME deasmiigs_width_straddle_count
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_width_straddle_count.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_width_straddle_count PROPERTIES
            LABELS "deasmiigs;validate;regression"
            TIMEOUT 300)
    endif()

    # Ledger DSM-47: an object of nothing but named, ZERO-LENGTH segments lost all but
    # the first.  `load_omf` returned as soon as the total data size was zero, before
    # the segment-boundary analysis, so the emitter saw no structure and declared no
    # PROCs.  Segment numbers are what INTERSEG records are written against (DSM-37).
    # Asserted on the segment NAMES: a PROC under the wrong name keeps the count right
    # and still renumbers everything those records point at.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs)
        add_test(NAME deasmiigs_empty_segment_survives
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_empty_segment_survives.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_empty_segment_survives PROPERTIES
            LABELS "deasmiigs;round-trip;regression"
            TIMEOUT 300)
    endif()

    # Ledger DSM-41: when a segment's remaining bytes cannot form a whole instruction
    # the emitter falls back to raw DB -- on purpose, so the tail degrades to data
    # rather than to the next segment's contents (DSM-29) -- and that path printed
    # twelve spaces where the label column belongs.  A symbol sitting on those bytes
    # was referenced elsewhere and defined nowhere, and deasmiigs refused its own
    # output.  Two of the three modules it still refused were exactly this.  The
    # assertion that discriminates is the DEFINITION: in the fixture the reference is
    # emitted as a literal, so a missing definition changes no byte there -- it does in
    # the corpus, where the reference uses the name.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs)
        add_test(NAME deasmiigs_segment_tail_label
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_segment_tail_label.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_segment_tail_label PROPERTIES
            LABELS "deasmiigs;validate;regression"
            TIMEOUT 300)
    endif()

    # Ledger DSM-38: a branch target that lands inside another instruction is
    # emitted as an equate, and the address used was the FLAT image offset while
    # the referencing branch is reassembled inside a PROC that starts at zero
    # again -- so for every segment but the first the displacement came back wrong
    # by that segment's base, with exit 0.  Across the toolbox corpus this alone
    # took code-identical modules from 112 to 125.  The fixture needs TWO branches
    # to the mid-instruction target: one nearby reference is emitted `*+N`, which
    # is correct in either address space and would prove nothing.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs)
        add_test(NAME deasmiigs_orphan_equ_space
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_orphan_equ_space.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_orphan_equ_space PROPERTIES
            LABELS "deasmiigs;validate;regression"
            TIMEOUT 300)
    endif()

    # Ledger DSM-26: DSM-03 checked only the names deasmiigs READS from a file
    # (equates, -s symbols, .dproj entries) and never the ones it INVENTS for
    # branch and call targets, which is most of them.  A decompile emitting
    # `jsl >sub_00001F` with that label defined nowhere exited 0.  The test
    # asserts both directions: undefined names are reported, and a clean source
    # still exits 0 -- an over-eager check would break 161 corpus modules.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET deasmiigs)
        add_test(NAME deasmiigs_undefined_name_gate
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_undefined_name_gate.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_undefined_name_gate PROPERTIES
            LABELS "deasmiigs;validate;regression"
            TIMEOUT 300)
    endif()

    # Ledger BLD-01: `cmake --install` aborted after four tools because two root
    # install(DIRECTORY) rules named the pre-v3 layout.  Nothing in the suite ran
    # an install, so a four-character path error made the whole prefix unusable.
    add_test(
        NAME install_prefix
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DBUILD_DIR=${CMAKE_BINARY_DIR}
            -DPREFIX=${CMAKE_BINARY_DIR}/_install_test
            -DCONFIG=$<CONFIG>
            -P ${CMAKE_SOURCE_DIR}/scripts/check_install.cmake)
    set_tests_properties(install_prefix PROPERTIES
        LABELS "build;packaging;regression"
        TIMEOUT 300)

    # Ledger ASM-10/11/12/13: four asmiigs defects with one shape -- a problem
    # detected (or a directive not implemented) and assembly continuing with
    # exit 0.  Division by zero returned the numerator, macro overflow was
    # discarded, the directive layer's report_error() was a no-op stub, and six
    # directives emitted nothing.
    if(Python3_EXECUTABLE AND TARGET asmiigs)
        add_test(NAME asmiigs_fail_loud
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_fail_loud.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_fail_loud PROPERTIES
            LABELS "asmiigs;fail-loud;regression"
            TIMEOUT 180)

        # Ledger ASM-30.  Signed overflow in the expression evaluator was
        # undefined behaviour: a `-fsanitize=undefined -fsanitize-undefined-trap-on-error`
        # build aborted with exit 132 and an EMPTY stderr on `LDA #$7FFFFFFF+1`,
        # and every other build silently substituted the wrapped value.  The test
        # asserts the arithmetic is now defined, located AND byte-stable -- the
        # third being what stops a "fix" that also changes every existing golden.
        add_test(NAME asmiigs_expr_overflow
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_expr_overflow.py)
        set_tests_properties(asmiigs_expr_overflow PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "asmiigs;expressions;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 180)

        # Queue ASM-FLAG-WIRING.  Five registry flags were accepted with exit 0
        # and byte-identical output because no assembler path read them.  They
        # now refuse, as does --eval-expr (LNK-67); a wired flag stays accepted.
        add_test(NAME asmiigs_flag_wiring
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_flag_wiring.py)
        # Ledger Appendix B ASM-33.  A literal wider than 32 bits ($1_2345_6789)
        # was truncated silently in every radix; it now takes the ASM-30 located
        # overflow report with the same low-32-bit bytes.
        add_test(NAME asmiigs_wide_literal
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_wide_literal.py)
        set_tests_properties(asmiigs_wide_literal PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "asmiigs;expressions;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 120)

        # Ledger Appendix B ASM-29.  `LDA.B $12` / `LDA.A $1234` left the
        # suffix glued to the operand: an invented external, `AD 00 00`.
        add_test(NAME asmiigs_width_suffix
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_width_suffix.py)
        set_tests_properties(asmiigs_width_suffix PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "asmiigs;parser;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 120)

        set_tests_properties(asmiigs_flag_wiring PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "asmiigs;fail-loud;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 120)

        # Ledger ASM-29.  ORCA/M source carries its comment in a free-form fourth
        # field with no `;`, and the parser keeps a tab whose next token starts
        # with a digit -- so `GrayRgn equ rgnptr2+4<TAB>192 $C0 Handle of desktop
        # region.` reached the evaluator whole.  parse_expr stopped at the tab so
        # the VALUE was right; the relocatability fold did not, and the prose word
        # `desktop` matched WindMgr's own `Desktop PROC`.  A direct-page constant
        # came out relocatable -- in PASS 2 only, the PROC being 2600 lines below
        # the equate.  Loud half: 93 rejected `lda [GrayRgn]` operands, windmgr.asm
        # would not assemble.  Silent half: relocations attached to absolute
        # constants, including `size=1` cINTERSEG records on one-byte DP offsets,
        # which cannot legally exist.  Four toolbox modules lost a spurious
        # relocation when this was fixed.
        add_test(NAME asmiigs_orca_comment_operand
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_comment_operand.py)
        set_tests_properties(asmiigs_orca_comment_operand PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "asmiigs;expressions;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 180)

        # Ledger ASM-33 / ASM-34.  `IF cond GOTO label` was detected only so it
        # would not push the block stack, then discarded -- the branch never
        # happened and every guarded line assembled.  GS/OS ExpressLoad shipped
        # 116 bytes of debug instrumentation (including `sta >Rom_debug+2`, a
        # write to ROM) and the NetBoot console shipped a `Brk` trap on Delete,
        # both behind `IF debug_on=0 GOTO .nobug`-style guards.  The same defect
        # made P8's own `aerror 'loader overflows $2C80'` fire on a loader that is
        # exactly the right size.  The test also pins the two companion changes:
        # AERROR is asserted against the FINAL layout (pass 1 sizes every forward
        # branch long, and a pass-1 error disables the settle walk that would
        # tighten it), and it now gates the exit status instead of printing
        # `Error at line N` and exiting 0 with the object written.
        add_test(NAME asmiigs_inline_goto
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_inline_goto.py)
        set_tests_properties(asmiigs_inline_goto PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "asmiigs;conditionals;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 180)

        # Ledger ASM-36 / ASM-38 / ASM-39.  Five defects met inside the one macro
        # Apple ships for pixel maps (`hex` in all.macros), and every one was
        # silent: &LEN unimplemented and &STRLEN(unquoted) returning 0; the macro
        # condition evaluator answering `(12 AND 1) <> 0` from the token `12`;
        # &concat splitting the separator `',$'` at its own comma; a macro
        # parameter of `0000...` stored as the NUMBER 0 and measured 1 character
        # long; assignments running inside a not-taken IF branch; and
        # is_preproc_directive stepping over a comment's `;` so that
        # `; while there's something...` opened a WHILE.  A 28-character icon row
        # emitted ONE byte -- or none -- with rc 0.  The oracle is Apple's own
        # `dc.w 20,28` geometry beside the data it describes.
        add_test(NAME asmiigs_orca_macro_hex
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_macro_hex.py)
        set_tests_properties(asmiigs_orca_macro_hex PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "asmiigs;macros;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 180)

        # Ledger ASM-35 / ASM-37.  Apple's classic-Mac sources use ORCA's native
        # operator spellings: `//` for modulo and the mac_roman glyphs for the
        # relations.  Neither was recognised, and both failed the same way -- the
        # evaluator stopped at the operator and answered from the left operand,
        # so `IF DummyPC>=$FE` became `IF DummyPC` (always true) and a modulo
        # guard compared a quotient.  An assertion whose operator was dropped is
        # an assertion that is not being made, so the FALSE cases are asserted
        # beside the true ones.
        add_test(NAME asmiigs_orca_operators
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_operators.py)
        set_tests_properties(asmiigs_orca_operators PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "asmiigs;expressions;dialect"
            SKIP_RETURN_CODE 77
            TIMEOUT 180)

        # Ledger ASM-41.  `DCB count,value` sliced its count into a 32-byte buffer,
        # so any expression of 32 characters or more was cut -- typically in the
        # middle of a symbol name, which then read as an undefined 0.  GS/OS
        # GSHeader.a builds two identical restart headers; the Loader_LC one's
        # pad count is 35 characters and became `header_length-(*-zloader_lc_hea`,
        # giving -118725, while the Loader one's is exactly 32 and lost only its
        # closing paren.  One of two identical headers broke.  The oracle is the
        # source's own arithmetic: the pad must land exactly on the segment's
        # declared origin.
        add_test(NAME asmiigs_dcb_long_count_expr
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_dcb_long_count_expr.py)
        set_tests_properties(asmiigs_dcb_long_count_expr PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "asmiigs;directives;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 180)

        # Ledger ASM-42.  The ASM-02 direct-page guard opens "The 65816 has NO
        # absolute-indirect-long mode".  It has exactly one: `JML [abs]`, opcode
        # $DC with a TWO-byte operand, which lib65816's own table carries.
        # select_addr_mode labels any bracketed operand AM_DP_INDIRECT_LONG and
        # the JMP -> JML fix-up runs hundreds of lines later, so SCM.src's
        # `jmp [handler_addr]` was rejected as a one-byte field while this very
        # assembler encoded it as `DC` + 16 bits + a size-2 relocation.  The
        # guard now fires only when the instruction HAS the direct-page form its
        # message names -- and the test asserts the other direction too, because
        # a guard can always be "fixed" by deleting it.
        add_test(NAME asmiigs_jmp_indirect_long
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_jmp_indirect_long.py)
        set_tests_properties(asmiigs_jmp_indirect_long PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "asmiigs;encoding;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 180)

        # Ledger ASM-28.  Two silent defects in the macro engine's assignment
        # directives.  `SETC` stored a character literal WITH its quotes, so
        # `&val SETC '0'` filled with $30 instead of $00 -- and where the value
        # is a symbol NAME (`&NewExpIPoint SETC 'New3BExpIPoint'`, which is how
        # GS/OS ace.asm builds addressing modes) `ora &NewExpIPoint,x` assembled
        # as `1F 74 6E 69`: ORA long,X with the operand taken from the string's
        # own ASCII.  And `SETA` evaluated its operand RAW while `SETC`
        # substituted first, so `&PCadrs SETA &EVAL(&expr)` reached an evaluator
        # that knows only arithmetic and produced 0 -- the last unfixed link in
        # the FillTo chain.  The fixture reproduces FillTo whole, because every
        # piece of it worked in isolation.
        add_test(NAME asmiigs_macro_setc_seta
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_macro_setc_seta.py)
        set_tests_properties(asmiigs_macro_setc_seta PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "asmiigs;macros;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 180)

        # Ledger ASM-24.  The counted repeat block was entirely non-functional:
        # `REPT` and `TIMES` sat in directives.c's dispatch table and were
        # REJECTED by parser.c's whitelist, `ENDREP` likewise, and `REPEAT`
        # parsed without repeating -- so `REPT 3 / nop / ENDR` emitted ONE nop
        # and blamed the wrong construct ("ENDR without matching RECORD").  The
        # parity baseline blessed all four names, which is the objection this
        # entry raises: a baseline reads as "known and accepted" when it means
        # "never tried".  The boundaries are what this asserts -- `REPT 0` is a
        # legal repeat that assembles nothing, a RECORD's `ENDR` is untouched
        # (widening ENDR is how this change could break every record), and an
        # unresolvable count is an error rather than a silently deleted body.
        add_test(NAME asmiigs_repeat_block
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_repeat_block.py)
        set_tests_properties(asmiigs_repeat_block PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "asmiigs;directives;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 180)

        # Ledger DOC-05.  Precedence, the value-prefix operators, `**` as bitwise
        # AND and the boolean-normalising dotted operators are DIALECT decisions
        # that lived only in code comments -- two of which stated the opposite of
        # the code.  A comment cannot fail.  The corpus deliberately mixes cases
        # that diverge from C with cases that agree with it by coincidence: a
        # test carrying only the divergent ones would report "fixed" if someone
        # made the dialect C-shaped, which would silently break every source.
        add_test(NAME asmiigs_expr_precedence
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_expr_precedence.py)
        set_tests_properties(asmiigs_expr_precedence PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "asmiigs;expressions;dialect"
            SKIP_RETURN_CODE 77
            TIMEOUT 180)

        # Ledger DSM-08 / DSM-20 / DSM-21.  Three defects stacked in one path:
        # the report was unreachable (a return value conflated "failed" with
        # "unbalanced"); with it reachable the answer was exactly inverted for
        # all three fixture functions (JSR and the terminating RTS were charged
        # to the wrong function's balance); and the surviving annotation went to
        # the previous function, because find_containing_func tested an
        # exclusive `end` inclusively.  Each hid the next.
        add_test(NAME deasmiigs_stack_imbalance
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_stack_imbalance.py)
        set_tests_properties(deasmiigs_stack_imbalance PROPERTIES
            ENVIRONMENT "DEASMIIGS_BIN=$<TARGET_FILE:deasmiigs>"
            LABELS "deasmiigs;analysis;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 180)

        # Ledger DSM-16.  `--load $2000` silently meant 0 -- the ORCA/Merlin
        # spelling, i.e. the most likely thing a user types, was the most
        # silently wrong -- and the input's basename was interpolated into a
        # popen() command where cmd.exe expands %NAME% inside double quotes.
        # Every rejected spelling is asserted beside an accepted neighbour, so
        # the guard cannot be satisfied by refusing everything.
        add_test(NAME deasmiigs_addr_args
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_addr_args.py)
        set_tests_properties(deasmiigs_addr_args PROPERTIES
            ENVIRONMENT "DEASMIIGS_BIN=$<TARGET_FILE:deasmiigs>"
            LABELS "deasmiigs;cli;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 300)

        # Ledger DSM-13 + BLD-02.  41 equate names were corrupted at source and
        # patched only in the GENERATOR, so the shipped .equ files looked right
        # while deasmiigs itself emitted the corruption at runtime -- and the
        # generator could not run at all (pre-`apps/` paths, exit 1 on its first
        # lookup), so nothing noticed that the shipped files were also stale by
        # 28 entries, one wrong symbol and five wrong ROM addresses.
        add_test(NAME deasmiigs_equate_names
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_equate_names.py)
        set_tests_properties(deasmiigs_equate_names PROPERTIES
            ENVIRONMENT "ROSETTA_ROOT=${CMAKE_SOURCE_DIR}"
            LABELS "deasmiigs;equates;regression"
            TIMEOUT 180)

        # Ledger DMP-01 + TST-07.  The dumper's EXPR operand table disagreed with
        # lib65816's evaluator on four opcodes, and it could not read the house
        # extern-ref framing its own assembler writes -- 104 of 1375 objects
        # aborted, 100% of them on $EB.  The blessed baseline could not have
        # caught it: --histogram never called expr_walk, so the same bytes gave
        # aborted=true rc=1 in text/JSON and aborted=false rc=0 in histogram.
        add_test(NAME dumpiigs_expr_decode
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/dumpiigs/tests/test_expr_decode.py)
        set_tests_properties(dumpiigs_expr_decode PROPERTIES
            ENVIRONMENT "DUMPIIGS_BIN=$<TARGET_FILE:dumpiigs>"
            LABELS "dumpiigs;omf;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 300)

        # Ledger DMP-02.  The house extern shape was recognised at the top of the
        # generic walk, so a spec push of a five-letter name (four in a GEQU)
        # printed as a nameless house reference.
        add_test(NAME dumpiigs_spec_expr_names
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/dumpiigs/tests/test_spec_expr_names.py)
        set_tests_properties(dumpiigs_spec_expr_names PROPERTIES
            ENVIRONMENT "DUMPIIGS_BIN=$<TARGET_FILE:dumpiigs>"
            LABELS "dumpiigs;omf;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 300)

        # Ledger PC-14.  `pc_type_compatible` returned true for any two types of
        # the same kind, and nothing called it on assignment -- so `s := i`
        # block-moved 11 bytes FROM THE VALUE of i treated as an address.  The
        # 15 accepted assignments matter as much as the 5 refused ones: a
        # checker added to a working compiler can only do real damage by
        # rejecting programs that used to build.
        add_test(NAME pciigs_type_check
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/pciigs/tests/test_type_check.py)
        set_tests_properties(pciigs_type_check PROPERTIES
            ENVIRONMENT "PCIIGS_BIN=$<TARGET_FILE:pciigs>"
            LABELS "pciigs;types;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 300)

        # Ledger PC-22.  An identifier declared twice in one region compiled
        # silently (ORCA/Pascal: error 30).  Twelve refusals and nine legal
        # neighbours: shadowing, FORWARD, forward pointer types, unit
        # interface/implementation, fields named like variables.
        add_test(NAME pciigs_duplicate_ident
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/apps/pciigs/tests/test_duplicate_ident.py)
        set_tests_properties(pciigs_duplicate_ident PROPERTIES
            ENVIRONMENT "PCIIGS_BIN=$<TARGET_FILE:pciigs>"
            LABELS "pciigs;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 300)

        # Ledger DSM-17.  The JSON export carried its own 17-entry subsystem
        # name table in an order unrelated to the enum, so EVERY key was
        # mislabelled -- `"keyboard"` was the UNKNOWN count -- and a `i < 17`
        # bound dropped ROM, VIDEO and LANGUAGE_CARD entirely.  The fixture
        # touches two of the three dropped ones on purpose.
        add_test(NAME deasmiigs_export_subsystems
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_export_subsystems.py)
        set_tests_properties(deasmiigs_export_subsystems PROPERTIES
            ENVIRONMENT "DEASMIIGS_BIN=$<TARGET_FILE:deasmiigs>"
            LABELS "deasmiigs;export;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 180)

        # Ledger DSM-12 + DSM-22.  Both call tables were hand-written with no
        # generator and had drifted: 331 of 408 toolbox names and 27 of 43 GS/OS
        # calls disagreed with data/sigdb.tsv, from a uniform off-by-one (every
        # tool set's $01 is xxBootInit, and the tables started at xxStartUp).
        # Recovered source called $7904 `DrawString` when it is `FrameRgn` -- a
        # confident wrong answer in the artefact CIDAR exists to produce.
        add_test(NAME deasmiigs_call_tables
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_call_tables.py)
        set_tests_properties(deasmiigs_call_tables PROPERTIES
            ENVIRONMENT "ROSETTA_ROOT=${CMAKE_SOURCE_DIR};DEASMIIGS_BIN=$<TARGET_FILE:deasmiigs>"
            LABELS "deasmiigs;toolbox;regression"
            TIMEOUT 300)

        # Ledger DSM-07.  Four ways the NAMING features corrupted the bytes they
        # exist to make readable: a 64-byte operand buffer ate the `,X` off a
        # long-symbol operand; an unknown I/O address was returned as a symbol
        # and emitted as `$C02A EQU $C02A`; the user-symbol paths omitted the
        # `!` force-absolute the equate paths emit; and the RTS jump-table
        # emitter wrote resolved targets where the image held target-1.  The
        # round-trip legs are the row's actual acceptance.
        add_test(NAME deasmiigs_recovery_fidelity
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_recovery_fidelity.py)
        set_tests_properties(deasmiigs_recovery_fidelity PROPERTIES
            ENVIRONMENT "DEASMIIGS_BIN=$<TARGET_FILE:deasmiigs>;ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "deasmiigs;round-trip;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 300)

        # Ledger DSM-09.  `--structs FILE` was loaded, stat-printed under
        # --verbose, and freed -- nothing read it, so the option could not change
        # a byte of output.  A documented flag that provably does nothing is
        # worse than an absent feature: a caller who passes it believes their
        # definitions were applied.  The offset assertions are the load-bearing
        # ones -- emitting the field NAMES with index-derived offsets would pass
        # a "does it mention PBlock" check and be useless.
        add_test(NAME deasmiigs_structs_option
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_structs_option.py)
        set_tests_properties(deasmiigs_structs_option PROPERTIES
            ENVIRONMENT "DEASMIIGS_BIN=$<TARGET_FILE:deasmiigs>;ASMIIGS_BIN=$<TARGET_FILE:asmiigs>"
            LABELS "deasmiigs;cli;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 300)

        # Ledger DSM-09.  `output.c` implements five alternate whole-program
        # emitters -- JSON, listing, DOT, markdown and HTML -- and `disasm.c`
        # dispatches on `options.output_format` to reach them.  NOTHING EVER
        # ASSIGNED that field, so all five were unreachable from the CLI while
        # CLAUDE.md described the module as "Multi-format output (ASM with
        # equates, JSON, DOT, HTML)".  `--output-format` selects them now.  Each
        # is asserted to produce output recognisably OF that format and to differ
        # from the assembly emitter -- a dead dispatch would return assembly for
        # all six and satisfy "it ran".
        add_test(NAME deasmiigs_output_formats
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/deasmiigs/tests/test_output_formats.py
                    --deasmiigs $<TARGET_FILE:deasmiigs>)
        set_tests_properties(deasmiigs_output_formats PROPERTIES
            LABELS "deasmiigs;cli;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 300)

        # Ledger LSP-05.  `Position.character` is a UTF-16 code-unit offset and
        # lspiigs used it as a byte offset, so on any line with a non-ASCII
        # character the spec-correct index missed and the byte index -- which no
        # conforming client sends -- hit.  Asserted over the wire against the
        # real server, because a unit test of the conversion alone would not
        # have caught that the handlers never called it.
        add_test(NAME lsp_utf16_positions
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/lspiigs/tests/test_utf16_positions.py)
        set_tests_properties(lsp_utf16_positions PROPERTIES
            ENVIRONMENT "LSPIIGS_BIN=$<TARGET_FILE:lspiigs>"
            LABELS "lspiigs;protocol;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 180)
    endif()

    # Ledger LNK-06: linkiigs wrote ExpressLoad files that its own --verify
    # rejected (the OMF name region was mis-sized), dropped every relocation
    # silently, never encoded the tool number, and -E did nothing at all.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs AND TARGET dumpiigs)
        add_test(NAME linkiigs_expressload
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_expressload.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(linkiigs_expressload PROPERTIES
            LABELS "linkiigs;liblink;regression"
            TIMEOUT 180)
    endif()

    # Ledger LNK-03: imports arrive in seg->extern_refs[], not seg->symbols[],
    # and nothing registered them -- so resolve_libraries() scanned for undefined
    # externals, found none, and never queried the archive it had just opened.
    # NO REGISTERED TEST LINKED AN ARCHIVE, which is why it survived.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs AND TARGET dumpiigs)
        add_test(NAME linkiigs_library_archive
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_library_archive.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>
                    --sim $<TARGET_FILE:sim_runner>)
        set_tests_properties(linkiigs_library_archive PROPERTIES
            LABELS "linkiigs;liblink;library;regression"
            TIMEOUT 180)
    endif()

    # Ledger LNK-13 + ASM-55: symbol identity is case-insensitive by DEFAULT and
    # case-sensitive under --case-sensitive / -c.  Both halves are needed and
    # both were broken in opposite directions: the linker folded case
    # unconditionally, so ORCA's own C library reported three non-duplicates as
    # "defined twice"; and the assembler's pending-export list folded case even
    # under -c, so it could not emit the pair the flag exists to link.  Making
    # the linker unconditionally sensitive is what this test pins as WRONG --
    # it breaks `IMPORT main` against a folded `EXPORT main`, which is how
    # linkiigs_library_archive caught it.
    # Ledger ASM-56: ADR wrote three bytes and no relocation, so a 3-byte
    # pointer field was never fixed up.  Known and worked around (see the
    # ROSETTA_DC_A_ADDR comment in dir_data.c) rather than fixed.  It survived
    # because the GS/OS tree contains ZERO ADR uses, so no corpus hash and no
    # byte-diff reference could ever move -- the external oracle could not see it.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET dumpiigs)
        add_test(NAME asmiigs_adr_reloc
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_adr_reloc.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_adr_reloc PROPERTIES
            LABELS "asmiigs;omf;regression"
            TIMEOUT 120)
    endif()

    # Ledger ASM-58: an ENTRY label that a later PROC also IMPORTs was referenced
    # across segments at its pass-1 address, before forward branches in front of
    # it were tightened.  Apple's ControlMgr placed CMDieHorribly six bytes past
    # the label, inside a PEA operand.  The corpus gates could not see it: the
    # wrong value was in the baseline they compare against, and every in-segment
    # branch resolved through a per-PROC alias that WAS shifted.  GSOS61-39: the
    # label is not a public GLOBAL; the cINTERSEG and the jmp operand pin the
    # relaxed address.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET dumpiigs)
        add_test(NAME asmiigs_entry_import_relax
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_entry_import_relax.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_entry_import_relax PROPERTIES
            LABELS "asmiigs;omf;regression"
            TIMEOUT 120)
    endif()

    # GSOS61-39 follow-up.  An ENTRY label defined inside a SEG block stayed an
    # undefined forward symbol (reuse_plain_fallback consumed it), so another
    # SEG's IMPORT of it became an unresolvable EXPR instead of a cINTERSEG.
    # Apple's SERIAL.aii (GETSTAT) stopped linking; byte_diff_serial caught it.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET dumpiigs AND TARGET linkiigs)
        add_test(NAME asmiigs_entry_cross_seg_import
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_entry_cross_seg_import.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_entry_cross_seg_import PROPERTIES
            LABELS "asmiigs;omf;regression"
            TIMEOUT 120)
        # Ledger LNK-libsel: a library named with segment selectors is searched as a library.
        add_test(NAME linkiigs_lib_selector
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_lib_selector.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --clib ${CMAKE_BINARY_DIR}/stdlib/mpw/CLib)
        set_tests_properties(linkiigs_lib_selector PROPERTIES
            LABELS "linkiigs;omf;regression"
            TIMEOUT 120)
        # Ledger ASM-seg-reset: a SEG after the PROCs leaves them as they were.
        add_test(NAME asmiigs_seg_after_proc
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_seg_after_proc.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_seg_after_proc PROPERTIES
            LABELS "asmiigs;omf;regression"
            TIMEOUT 120)
    endif()

    # Ledger ASM-60.  A data field whose operand is `label +/- constant`
    # (`dc.l Proc-1`, the tool-set call-table convention) assembled to its
    # folded segment offset with NO relocation record, while the bare label
    # and every instruction operand relocated.  The correct behaviour sat
    # behind two default-OFF environment flags for baseline byte-identity; 46
    # toolbox modules change bytes with it on.  The flags remain as off
    # switches, and the fixture checks the switch still sees the difference.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET dumpiigs)
        add_test(NAME asmiigs_data_addend_reloc
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_data_addend_reloc.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(asmiigs_data_addend_reloc PROPERTIES
            LABELS "asmiigs;omf;regression"
            TIMEOUT 120)
    endif()

    # Ledger ASM-66.  A shifted piece of an address -- `pea L+4>>16`,
    # `dc.w (L+2)>>16`, `lda #L>>8`, `lda #(L-1)<<8`, `dc.w ^X+2`, `dc.b X>>16`
    # -- carried no record, an unshifted one, or (for an import) an EXPR that
    # dropped the shift; only a lone `Sym>>16` was right.  Executed: the
    # fixture is linked and loaded two bytes below a bank boundary, and the
    # pre-fix assembler reads back wrong on all but one of its fields.
    # sim_runner is defined further down: `TARGET sim_runner` is false here,
    # and with it in the guard this test never registered (2026-10-28).
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME asmiigs_shifted_address_reloc
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_shifted_address_reloc.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --sim $<TARGET_FILE:sim_runner>)
        set_tests_properties(asmiigs_shifted_address_reloc PROPERTIES
            LABELS "asmiigs;omf;regression;value"
            TIMEOUT 120)
    endif()

    # Ledger ASM-69: `POpen ds openParms` names storage, and `POpen.refNum` is
    # an address in it.  Each field was a pass-1 exported equate -- no
    # relocation, the pass-1 address frozen past any instruction that shrank
    # in pass 2, and a GEQU per field.  Executed after loading at a bank
    # boundary; every field reference reads back wrong before the fix.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs AND TARGET dumpiigs)
        add_test(NAME asmiigs_record_instance_fields
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_record_instance_fields.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>
                    --sim $<TARGET_FILE:sim_runner>)
        set_tests_properties(asmiigs_record_instance_fields PROPERTIES
            LABELS "asmiigs;omf;regression;value"
            TIMEOUT 120)
    endif()

    # Ledger ASM-70: `Y equ X+2` over an import, and a typed import's fields
    # (`import X:rec` / `sta >X.fb`, GS.OS Init2-Init4), assembled as the bare
    # constant -- a store to bank 0.  Two linked files, executed with X+2 in
    # the next bank; every field reads back wrong before the fix.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME asmiigs_import_based_names
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_import_based_names.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --sim $<TARGET_FILE:sim_runner>)
        set_tests_properties(asmiigs_import_based_names PROPERTIES
            LABELS "asmiigs;omf;regression;value"
            TIMEOUT 120)
    endif()

    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs AND TARGET dumpiigs)
        add_test(NAME linkiigs_case_policy
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_case_policy.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(linkiigs_case_policy PROPERTIES
            LABELS "linkiigs;asmiigs;liblink;regression"
            TIMEOUT 180)
    endif()

    # Ledger L65-14: when both symbol strides walk a segment cleanly the fit
    # says nothing, and the tie was broken by preferring the house layout.  A
    # conformant object whose walk happens to fit the house stride was read with
    # a layout it does not have, and the bytes taken as the symbol's address
    # were its type byte and whatever followed -- silently, because the walk
    # still lands on END.  17 symbols in ORCA's own libraries, including
    # `strtoumax` and `~strtoull`.  Those trees cannot ship, so the fixture is
    # built in the test.
    if(Python3_EXECUTABLE AND TARGET linkiigs AND TARGET dumpiigs)
        add_test(NAME lib65816_sym_layout_probe
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/libs/lib65816/tests/test_sym_layout_probe.py
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(lib65816_sym_layout_probe PROPERTIES
            LABELS "lib65816;omf;regression"
            TIMEOUT 120)
    endif()

    # Ledger L65-19: OMF version 1 (APW 1.0's format; ORCA/M 2.0 App. B pp.
    # 487-494) was read as version 2, so every APW object was refused as
    # "truncated or corrupt".  v1/v2 twins must link to the same bytes.
    if(Python3_EXECUTABLE AND TARGET linkiigs AND TARGET dumpiigs)
        add_test(NAME lib65816_omf_v1_read
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/libs/lib65816/tests/test_omf_v1_read.py
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(lib65816_omf_v1_read PROPERTIES
            LABELS "lib65816;omf;liblink;linkiigs;dumpiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger L65-20.  APW 1.0's load files are OMF v1 with LABLEN 10 (fixed,
    # space-padded names; ORCA/M 2.0 p. 490); a label inside a record is refused.
    if(Python3_EXECUTABLE AND TARGET linkiigs AND TARGET dumpiigs)
        add_test(NAME lib65816_omf_v1_lablen
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/libs/lib65816/tests/test_omf_v1_lablen.py
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(lib65816_omf_v1_lablen PROPERTIES
            LABELS "lib65816;omf;liblink;linkiigs;dumpiigs;regression"
            TIMEOUT 120)
    endif()

    # Ledger LNK-05: a truncated or corrupt object linked to a 63-byte empty
    # image with rc=0 -- the segment walk broke without setting has_error, and
    # nothing on the linker side read has_error anyway.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME linkiigs_damaged_input
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_damaged_input.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_damaged_input PROPERTIES
            LABELS "linkiigs;liblink;regression"
            TIMEOUT 120)
    endif()

    # Ledger LNK-68: a segment name referenced by a bare EXPR was "Undefined
    # symbol" while the same name in any other expression resolved (LNK-23).
    # ORCA Linker 2.0.3 pass1 DefineSegment: every segment name is a symbol.
    if(Python3_EXECUTABLE AND TARGET linkiigs)
        add_test(NAME linkiigs_segment_name_bare_ref
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_segment_name_bare_ref.py
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_segment_name_bare_ref PROPERTIES
            LABELS "linkiigs;liblink;regression"
            TIMEOUT 120)
    endif()
    # Ledger LNK-69.  OMF LENGTH includes RESSPC (ORCA/M 2.0 p. 489; APW
    # BusyBox UG.ROOT); the GS/OS loader allocates LENGTH and ignores RESSPC.
    if(Python3_EXECUTABLE AND TARGET linkiigs)
        add_test(NAME linkiigs_resspc_length
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_resspc_length.py
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_resspc_length PROPERTIES
            LABELS "linkiigs;liblink;regression"
            TIMEOUT 120)
    endif()
    # Ledger LNK-71.  A shifted relocatable BKEXPR (`lda #^Other`, ASM-220) is
    # checked as ORCA Linker 2.0.3 BExpr does: loadOrg + the shifted segment offset.
    if(Python3_EXECUTABLE AND TARGET linkiigs AND TARGET asmiigs)
        add_test(NAME linkiigs_bexpr_shift
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_bexpr_shift.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_bexpr_shift PROPERTIES
            LABELS "linkiigs;liblink;regression"
            TIMEOUT 120)
    endif()
    # Ledger LNK-72.  ORCA data areas: a LOCAL/EQU name is reached only through a
    # USING before the reference (ORCA Linker 2.2.0 symbol.asm, pass2.asm Using).
    if(Python3_EXECUTABLE AND TARGET linkiigs AND TARGET asmiigs)
        add_test(NAME linkiigs_orca_using
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_orca_using.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_orca_using PROPERTIES
            LABELS "linkiigs;liblink;regression"
            TIMEOUT 120)
    endif()
    # Ledger LNK-73.  ORCA L:/T: of a label outside the segment arrive as $84/$85
    # expression terms (ASM-231); ORCA Linker exp.asm AttrLength/AttrType push the
    # length/type Define stored from the defining record (segment name: 0, 'N').
    if(Python3_EXECUTABLE AND TARGET linkiigs AND TARGET asmiigs)
        add_test(NAME linkiigs_orca_attr_link
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_orca_attr_link.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_orca_attr_link PROPERTIES
            LABELS "linkiigs;liblink;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-229.  ORCA expression records carry * / and bitwise operators on
    # imports in FEval postfix order; the linker decides (exp.asm NoRelocate2).
    if(Python3_EXECUTABLE AND TARGET linkiigs AND TARGET asmiigs)
        add_test(NAME asmiigs_orca_ext_muldiv
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_ext_muldiv.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_orca_ext_muldiv PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-230.  ORCA relational/logical operators on imports go into the
    # expression record; ORCA labels hold no '.' (Asm65816 SANID).
    if(Python3_EXECUTABLE AND TARGET linkiigs AND TARGET asmiigs)
        add_test(NAME asmiigs_orca_ext_logic
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_ext_logic.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_orca_ext_logic PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-231.  ORCA L:/T: of a label not in the segment: $84/$85 + name.
    if(Python3_EXECUTABLE AND TARGET asmiigs)
        add_test(NAME asmiigs_orca_ext_attr
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_ext_attr.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_orca_ext_attr PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-232.  In an ORCA AIF (macro or open code) a label that is not
    # defined is $8000 (Asm65816 FEval SUSTN; FSntx AIF1 has no unresolved check).
    if(Python3_EXECUTABLE AND TARGET asmiigs)
        add_test(NAME asmiigs_orca_aif_undef
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_aif_undef.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_orca_aif_undef PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-226.  An ORCA/APW EQU inside a segment belongs to that segment
    # (Asm65816 FPas1 P3-P4, SENDP, SLCHK); other segments see an external.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME asmiigs_orca_equ_scope
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_equ_scope.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_orca_equ_scope PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-233.  An import inside parentheses, or beside another base,
    # is never dropped: it reaches the link, or the operand is an error.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME asmiigs_import_paren
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_import_paren.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_import_paren PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-235.  An ORCA/APW EQU whose operand is no constant is an
    # expression label (Asm65816 LBEXPR, SLEXP): FAsmb SCPCS `LEN EQU ENDPROG-ASM41-2`.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME asmiigs_orca_expr_equ
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_expr_equ.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_orca_expr_equ PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-241.  An ORCA equate kept as an expression (LBEXPR) whose text
    # is an attribute of an external label (`y equ l:nowhere`, SATRB TOK_ISP 3)
    # assembles at each use as the attribute written in place; it was 0.
    if(Python3_EXECUTABLE AND TARGET asmiigs)
        add_test(NAME asmiigs_orca_equ_attr_ext
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_equ_attr_ext.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_orca_equ_attr_ext PROPERTIES
            LABELS "asmiigs;orca;regression"
            TIMEOUT 120)
    endif()
    # Ledger LNK-74.  An ORCA MakeLib library (every SEGNUM 0) is read by the
    # dictionary's file offsets, and an entry private to a source file is pulled
    # for a USING or reference from a member of that file (ORCA Linker 2.0.3
    # seg.asm NextLibrarySeg, symbol.asm NeedSegment; SysLib ~IOCOM/~GSOSIO).
    # sim_runner is defined further down, so it is not in the guard (see
    # asmiigs_shifted_address_reloc).
    if(Python3_EXECUTABLE AND TARGET linkiigs)
        add_test(NAME linkiigs_orca_library_private_using
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_orca_library_private_using.py
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --sim $<TARGET_FILE:sim_runner>)
        set_tests_properties(linkiigs_orca_library_private_using PROPERTIES
            LABELS "linkiigs;orca;regression;behavioral"
            TIMEOUT 120)
    endif()
    # Ledger SAFE-STRCPY-TLS.  An ORCA AIF on L: of a label not in the segment is
    # 0 with no error (Asm65816 SATRB LB4-LB7, SUSTN); thread-local copies had
    # carried the name through a miscompiled (template-address) copy.
    if(Python3_EXECUTABLE AND TARGET asmiigs)
        add_test(NAME asmiigs_orca_aif_attr_undef
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_aif_attr_undef.py
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(asmiigs_orca_aif_attr_undef PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger L65-21.  An OMF v2 segment with LABLEN != 0 (coff2019 bin/*/coff,
    # APW/Merlin load files) has a fixed-length SEGNAME; the GS/OS Loader honours
    # LABLEN for SEGNAME in any version.  Label-naming records are refused.
    if(Python3_EXECUTABLE AND TARGET linkiigs AND TARGET dumpiigs)
        add_test(NAME lib65816_omf_v2_lablen
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/libs/lib65816/tests/test_omf_v2_lablen.py
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(lib65816_omf_v2_lablen PROPERTIES
            LABELS "lib65816;omf;liblink;linkiigs;dumpiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-240.  ORCA/APW `X EQU` with no operand is Asm65816 error 6 'Missing Operand'.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME asmiigs_orca_equ_no_operand
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_equ_no_operand.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_orca_equ_no_operand PROPERTIES
            LABELS "asmiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-239.  An ORCA pipe shift of a ~label is the shifted relocation
    # (`PEA +(~L1-1)|-16` from the PH4/PUTS macros; TextSamples Hello and CLine).
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME asmiigs_orca_tilde_pipe
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_tilde_pipe.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_orca_tilde_pipe PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-238.  ORCA keyword macro parameters `name=value` (FMcro SMOPN EN8-EN15):
    # `puts #'Hello world.',cr=t` sets &CR, not the next positional parameter.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME asmiigs_orca_keyword_params
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_keyword_params.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_orca_keyword_params PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-237.  ORCA/APW open code has symbolic parameters (Asm65816 FORML):
    # open-code GBLx/SETx, &name expansion, ORCA's &SYSDATE (HodgePodge Dialog.asm).
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME asmiigs_orca_open_symbolic
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_open_symbolic.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_orca_open_symbolic PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-236.  A long label on an ORCA macro call reaches its `&LAB ANOP`
    # (HodgePodge `bne ThereIsOne` / `ThereIsOne ph4 WhichWindow`).
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME asmiigs_orca_anop_label
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_anop_label.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_orca_anop_label PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-221.  An ORCA/APW object has no empty ~MAIN and no GLOBAL for a
    # segment's own name (Asm65816 FKeep SKLDF; ORCA Linker pass1 DefineSegment).
    if(Python3_EXECUTABLE AND TARGET linkiigs AND TARGET asmiigs)
        add_test(NAME asmiigs_orca_no_main
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_no_main.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_orca_no_main PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-222.  An ORCA/APW object's LOADNAME is ten blanks unless START names
    # a load segment (Asm65816 FSntx START1); --omf1 then names the load segment as APW.
    if(Python3_EXECUTABLE AND TARGET linkiigs AND TARGET asmiigs)
        add_test(NAME asmiigs_orca_loadname
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_loadname.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_orca_loadname PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger ASM-223.  In an ORCA object a BRL to a segment name of the same file
    # (PRIVATE too) is a RELEXPR the linker resolves; it was refused.
    if(Python3_EXECUTABLE AND TARGET linkiigs AND TARGET asmiigs)
        add_test(NAME asmiigs_orca_brl_segname
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_brl_segname.py
                    --asmiigs $<TARGET_FILE:asmiigs> --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(asmiigs_orca_brl_segname PROPERTIES
            LABELS "asmiigs;linkiigs;regression"
            TIMEOUT 120)
    endif()
    # Ledger LNK-70.  --omf1: the load file as APW 1.0's linker writes it (OMF
    # v1, LABLEN 10, cRELOC/cINTERSEG by offset, shifted values at the sites).
    if(Python3_EXECUTABLE AND TARGET linkiigs AND TARGET dumpiigs)
        add_test(NAME linkiigs_omf1_apw_load
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_omf1_apw_load.py
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(linkiigs_omf1_apw_load PROPERTIES
            LABELS "linkiigs;liblink;regression"
            TIMEOUT 120)
    endif()

    # Ledger DOC-08.  Six private absolute paths were tracked -- machine-specific
    # roots that tell a reader nothing about the CLASS of input required and
    # cannot be acted on by anyone else.  They were replaced by descriptions;
    # this keeps them out.
    if(Python3_EXECUTABLE)
        add_test(NAME no_private_paths
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/check_no_private_paths.py
                    --root ${CMAKE_SOURCE_DIR})
        set_tests_properties(no_private_paths PROPERTIES
            LABELS "docs;regression" TIMEOUT 120)
    endif()

    # Ledger DOC-13.  A `\0` written through a shell heredoc can lose its
    # backslash and leave a real NUL byte in the source.  It compiles to exactly
    # the same thing, so no build and no test catches it -- but grep, git diff
    # and editors all reclassify the file as BINARY and stop showing its
    # contents, which is how it went unnoticed in eight tracked sources.
    if(Python3_EXECUTABLE)
        add_test(NAME no_nul_bytes
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/check_no_nul_bytes.py
                    --root ${CMAKE_SOURCE_DIR})
        set_tests_properties(no_nul_bytes PROPERTIES
            LABELS "docs;regression" TIMEOUT 120)
    endif()

    # Ledger DOC-14.  `sigdb_gen.h` ships inside asmiigs, and its banner claimed
    # "vendored Apple/ByteWorks ORCACDefs/*.h (frozen copy)" -- a redistribution
    # claim the file did not match and which contradicted the CHANGELOG.  It is
    # a fact table: names, call numbers, offsets, widths, each with exactly one
    # correct value.  Three rows genuinely did carry vendor DECLARATION text
    # (an unsplit multi-declarator line) and were removed with the unusable
    # `FILE` entry around them.  This keeps facts and source expression apart.
    if(Python3_EXECUTABLE)
        add_test(NAME sigdb_no_vendor_text
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/check_sigdb_no_vendor_text.py
                    --header ${CMAKE_SOURCE_DIR}/apps/asmiigs/include/sigdb_gen.h)
        set_tests_properties(sigdb_no_vendor_text PROPERTIES
            LABELS "docs;asmiigs;regression" TIMEOUT 120)
    endif()

    # ROS-2 (2026-12-16): the record tables _GSOSREC lays out are self-consistent
    # (counts, no 0-wide or overlapping field, sizes) and agree with GS/OS facts.
    if(Python3_EXECUTABLE)
        add_test(NAME sigdb_struct_layout
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/check_sigdb_struct_layout.py
                    --header ${CMAKE_SOURCE_DIR}/apps/asmiigs/include/sigdb_gen.h)
        set_tests_properties(sigdb_struct_layout PROPERTIES
            LABELS "asmiigs;regression" TIMEOUT 120)
    endif()

    # tools/gen_sigdb.py is the offline generator for those tables, restored
    # from rosetta v1 for v3 (2026-12-15).  It is not run by the build; this
    # feeds it a synthetic header directory given as an argument.
    if(Python3_EXECUTABLE)
        add_test(NAME gen_sigdb_offline
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/tools/test_gen_sigdb.py)
        set_tests_properties(gen_sigdb_offline PROPERTIES
            LABELS "asmiigs;tools;regression" TIMEOUT 120)
    endif()

    # stdlib/wozix/core/a2gspu.s and float.s, restored from rosetta v1/v2 as
    # source only (2026-12-15).  No default build uses them; this keeps them
    # assembling and linking with v3's tools.
    if(Python3_EXECUTABLE)
        add_test(NAME wozix_a2gspu_assemble
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/test_wozix_a2gspu.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --rt ${RT_OMF})
        set_tests_properties(wozix_a2gspu_assemble PROPERTIES
            LABELS "asmiigs;linkiigs;stdlib;regression" TIMEOUT 120)
    endif()

    # Ledger ORCA-01.  `stdlib/orca-compat/` lets ORCA-dialect source assemble
    # without ORCA's AInclude/ installed -- a DEPENDENCY fix, not a licensing
    # one (DOC-07 measured that no ByteWorks code is in the tree).  The
    # end-to-end proof assembles 157 corpus modules against the layer and
    # requires byte-identical output, but that needs GSOS_SRC and so skips on
    # hosted CI.  THIS gate needs no licensed tree: every macro must reduce to a
    # known dispatcher call whose number agrees with our own data/sigdb.tsv.
    if(Python3_EXECUTABLE)
        add_test(NAME orca_compat_layer
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/check_orca_compat.py
                    --layer ${CMAKE_SOURCE_DIR}/stdlib/orca-compat
                    --sigdb ${CMAKE_SOURCE_DIR}/data/sigdb.tsv)
        set_tests_properties(orca_compat_layer PROPERTIES
            LABELS "asmiigs;orca;regression" TIMEOUT 120)
    endif()

    # Ledger DOC-12.  The tree had no NOTICE/THIRD-PARTY/COPYING file, one
    # bundled source with no copyright holder, and a byte-identical dead
    # duplicate of it claiming a DIFFERENT origin.  Two provenance stories for
    # the same bytes is worse than none -- each lends the other unearned
    # credibility.  This keeps the resolution from eroding: vendoring a file is
    # normal, vendoring it silently is what this catches.
    if(Python3_EXECUTABLE)
        add_test(NAME provenance
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/check_provenance.py
                    --root ${CMAKE_SOURCE_DIR})
        set_tests_properties(provenance PROPERTIES
            LABELS "docs;licensing;regression" TIMEOUT 120)
    endif()

    # Ledger DOC-11.  `docs/INDEX.md` declares `docs/README.md` canonical, and
    # that canonical index held 12 link targets against 687 files, omitted 14 of
    # the 17 top-level docs/*.md, and left two subdirectories out of its
    # structure block.  An index BELIEVED complete is worse than one known
    # partial: a reader who does not find `bugs/` concludes there is no bugs/.
    # The load-bearing check is the deny-list one -- `docs/gsos/` was advertised
    # by CLAUDE.md and AGENTS.md while .gitignore kept it out of every clone, a
    # defect invisible from inside the working tree because the author's own
    # click succeeds.
    if(Python3_EXECUTABLE)
        add_test(NAME docs_index
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/check_docs_index.py
                    --root ${CMAKE_SOURCE_DIR})
        set_tests_properties(docs_index PROPERTIES
            LABELS "docs;regression" TIMEOUT 120)
    endif()

    # Ledger DSM-23 / DSM-24.  CIDAR's byte-identical round trip is measured on
    # RANDOM binaries -- single-segment, flat, generated by the same process that
    # checks them.  This runs it over 161 modules of REAL Apple toolbox source
    # instead, and the number is 14 (9%), most of them equates files with little
    # code.  That is not a regression; it is the first measurement of a claim
    # whose scope was never stated against real code.  The ratchet holds the
    # number so it can only go up.
    #
    # It is also the only reproducer for DSM-24: `GSToolbox/FontMgr/scale.asm`
    # spun forever in compute_dominators, and no synthetic CFG reproduced it, so
    # a timeout is a first-class failure here.  Needs the licensed trees; skips
    # cleanly without them.
    if(Python3_EXECUTABLE)
        add_test(NAME deasmiigs_corpus_roundtrip
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/corpus_roundtrip.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    # 16 -> 46 on 2026-10-28: measured 46 of 161 at 6e00932
                    # (DSM-94) and again at d03e97a (DSM-95); the floor had not
                    # followed the DSM-78..DSM-92 work.
                    # 46 -> 49 on 2026-11-06: measured 49 at 1b52d21 (DSM-107,
                    # entry width from the records), as DSM-96 predicted for a
                    # native entry on the toolbox; code identical 157 of 157.
                    --min-roundtrip 49
                    --max-undefined-name 0
                    --min-code-identical 157)
        set_tests_properties(deasmiigs_corpus_roundtrip PROPERTIES
            LABELS "deasmiigs;cidar;corpus;round-trip" TIMEOUT 3600
            SKIP_RETURN_CODE 77)
    endif()

    # Ledger L65-07.  Fuzz the OMF readers against mutated real objects.  The
    # readers parse input this toolchain did not write and had three stride
    # defects found by hand in one day; the self-check from L65-06 makes a
    # divergence loud, which is a far better oracle here than a crash -- the
    # defects that shipped did not crash, they resumed mid-record.  On its FIRST
    # run this found the canonical table applying the symbol tail to $E7 GEQU,
    # which always carries the 4-byte attribute block.
    # Raised 120 -> 400 on 2026-08-30: at 120 this gate was green while three
    # real defects sat in reach of it (L65-08, L65-09, L65-10).  400 costs ~27s
    # and is the point where those reproduce.
    if(Python3_EXECUTABLE)
        add_test(NAME omf_reader_fuzz
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/fuzz_omf_readers.py
                    --dumpiigs $<TARGET_FILE:dumpiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --deasmiigs $<TARGET_FILE:deasmiigs>
                    --corpus ${CMAKE_BINARY_DIR}/stdlib
                    --iterations 400 --seed 20260830
                    --save-dir ${CMAKE_BINARY_DIR}/fuzz-omf-repros)
        set_tests_properties(omf_reader_fuzz PROPERTIES
            LABELS "omf;fuzz;regression" TIMEOUT 1800
            SKIP_RETURN_CODE 77)
    endif()

    # Ledger L65-06.  This repository has THREE hand-maintained OMF record-stride
    # tables -- lib65816, liblink, dumpiigs -- and nothing checked they agreed.
    # A format correction has to be applied three times, and on 2026-08-30 the
    # same defect recurred TWICE IN ONE DAY because a fix reached two of them:
    # L65-01 missed `ll_lexpr` and L65-03 missed `ll_local`, and both times the
    # linker silently fell back to raw data, discarded a segment's relocations
    # and symbols, and exited ZERO while the dumper read the same file cleanly.
    #
    # This drives every reader over the same objects and requires them all to
    # consume every record.  It reads the DIAGNOSTICS, not the exit codes --
    # neither tool fails loudly, which is how a green suite coexisted with a
    # broken reader.  The ORCA leg matters most: those are the only objects here
    # Rosetta did not write, so they are the only inputs that can catch a reader
    # that merely agrees with our own writer's quirks.
    if(Python3_EXECUTABLE)
        add_test(NAME omf_reader_agreement
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/dumpiigs/tests/test_reader_agreement.py
                    --dumpiigs $<TARGET_FILE:dumpiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --build-dir ${CMAKE_BINARY_DIR})
        set_tests_properties(omf_reader_agreement PROPERTIES
            LABELS "omf;dumpiigs;linkiigs;regression" TIMEOUT 900
            SKIP_RETURN_CODE 77)
        # Ledger TST-23: the agreement test reads private copies, so a parallel
        # test deleting its own temporary object cannot fail it.
        add_test(NAME omf_reader_agreement_snapshot
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/dumpiigs/tests/test_reader_agreement_snapshot.py)
        set_tests_properties(omf_reader_agreement_snapshot PROPERTIES
            LABELS "omf;dumpiigs;regression" TIMEOUT 60)
    endif()

    # Ledger LNK-09.  A $F7 SUPER record carries no value, so the linker reads
    # the patch value back out of the code data -- and treated it as an
    # INTRA-SEGMENT OFFSET when what is stored is the ABSOLUTE address the
    # assembler resolved.  The two differ by the segment's ORG, so for any
    # ORG'd segment `seg_addr + value` double-counts: Apple's SERIAL firmware
    # (ORG $FF0000) had every long operand land one BANK low, 26 sites, with
    # the assembler's own listing showing the correct bytes.  Every other link
    # in this tree is ORG-0, where the missing subtraction is zero -- which is
    # exactly why nothing caught it.  The test checks both directions.
    if(Python3_EXECUTABLE)
        add_test(NAME linkiigs_org_long_reloc
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_org_long_reloc.py)
        set_tests_properties(linkiigs_org_long_reloc PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;LINKIIGS_BIN=$<TARGET_FILE:linkiigs>"
            LABELS "linkiigs;omf;regression" TIMEOUT 300
            SKIP_RETURN_CODE 77)
    endif()

    # Ledger L65-01.  The OMF EXPR family was read and written in a house
    # framing (`opcode len op_size <expr>`) that no producer emits; the format
    # is `opcode numbytes <expr> $00`.  Both directions were broken: no
    # spec-conformant consumer could read a Rosetta object, and any foreign
    # object desynchronised all three readers.  The test builds an object with
    # an external reference, parses it with a parser written from the FORMAT
    # (sharing no code with the toolchain), links it, and checks the legacy
    # escape hatch still round-trips.  With ORCA_AINCLUDE it also reads ORCA's
    # own libraries -- PasLib and BASICLib now with zero aborts.
    if(Python3_EXECUTABLE)
        add_test(NAME dumpiigs_expr_framing
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/dumpiigs/tests/test_expr_framing.py)
        set_tests_properties(dumpiigs_expr_framing PROPERTIES
            ENVIRONMENT "ASMIIGS_BIN=$<TARGET_FILE:asmiigs>;LINKIIGS_BIN=$<TARGET_FILE:linkiigs>;DUMPIIGS_BIN=$<TARGET_FILE:dumpiigs>"
            LABELS "dumpiigs;omf;regression" TIMEOUT 300
            SKIP_RETURN_CODE 77)

        # Ledger HYG-05.  An impossible BYTECNT ended the walk silently and the
        # file read as "0 segment(s), aborted=false", exit 0; garbage after a
        # valid segment was ignored the same way.  Zero padding stays clean.
        add_test(NAME dumpiigs_malformed_header
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/dumpiigs/tests/test_malformed_header.py
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(dumpiigs_malformed_header PROPERTIES
            LABELS "dumpiigs;omf;fail-loud;regression" TIMEOUT 120)
    endif()

    # Ledger RT-05.  `rt.s` uses two incompatible calling conventions and used to
    # document both with identical wording, which is the ancestor of CG-01, RT-03
    # and RT-09 -- three defects, one missing contract.  `docs/design/RUNTIME_ABI.md`
    # introduced the `=> A` / `=> S` markers and gave every routine a countable
    # `args N . SP +-K` line, but nothing COMPARED a header against the code
    # beneath it, so the contract could drift again exactly as RT-12 records it
    # drifting before.  This check does not trust the header: it measures the
    # epilogue -- the return-address slide, the TSC/TCS adjustment, or the
    # save-adjust-rebuild shape the widening conversions use -- and compares.
    # 139 of 139 code routines are measured; `--max-unmeasured 0` is a ratchet, so
    # a change that makes the runtime's stack discipline unreadable to this check
    # fails it rather than being silently skipped.
    if(Python3_EXECUTABLE)
        add_test(NAME runtime_abi_contract
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/check_runtime_abi.py
                    --root ${CMAKE_SOURCE_DIR}
                    --max-unmeasured 0)
        set_tests_properties(runtime_abi_contract PROPERTIES
            LABELS "runtime;stdlib;regression" TIMEOUT 120
            SKIP_RETURN_CODE 77)
    endif()

    # Ledger DOC-09.  CLAUDE.md and AGENTS.md are ~85% byte-identical BY DESIGN --
    # different agent harnesses look for different filenames -- and neither is
    # generated from the other, so every correction has to be applied twice.  As
    # of the 2026-08-28 audit four errors were unique to CLAUDE.md because that
    # did not happen.  Byte-identity is the wrong check (title and audience
    # differ on purpose); this asserts that the FACTS agree, cross-checks the
    # version against rosetta_version.h, and cross-checks the stated test total
    # against a live `ctest -N`.
    if(Python3_EXECUTABLE)
        add_test(NAME agent_docs_pair
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/check_agent_docs_pair.py
                    # Ledger DOC-15.  The comment above claimed this gate
                    # cross-checked the stated test total against a live
                    # `ctest -N`, but nothing ever passed the count, so that
                    # check SKIPPED on every run -- and the stated total was in
                    # fact stale.  Pass the build directory and let it count.
                    --ctest-dir ${CMAKE_BINARY_DIR}
                    --config $<CONFIG>
                    --root ${CMAKE_SOURCE_DIR})
        set_tests_properties(agent_docs_pair PROPERTIES
            LABELS "docs;regression" TIMEOUT 60)
    endif()

    # GSOS61-52. The promotion gate itself is a private checker. This test
    # only keeps the queue list: every required row is named, the private
    # instrument rows are marked absent, and the section cannot say the
    # gate is open.
    if(Python3_EXECUTABLE)
        add_test(NAME program_gate_list
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/check_program_gate_list.py
                    --root ${CMAKE_SOURCE_DIR})
        set_tests_properties(program_gate_list PROPERTIES
            LABELS "docs;regression" TIMEOUT 30)
    endif()

    # Ledger DOC-03.  Only linkiigs reported the canonical version; asmiigs and
    # deasmiigs said 2.0.0, diskiigs 2.2.0, cciigs/pciigs 0.1.0, rosetta-cli
    # hard-coded v1.0.0, three tools had no --version at all, and
    # `lspiigs --version` IGNORED the flag and started the language server.
    if(Python3_EXECUTABLE)
        add_test(NAME tool_versions
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/check_tool_versions.py
                    --root ${CMAKE_SOURCE_DIR}
                    --tool $<TARGET_FILE:asmiigs>
                    --tool $<TARGET_FILE:linkiigs>
                    --tool $<TARGET_FILE:deasmiigs>
                    --tool $<TARGET_FILE:diskiigs>
                    --tool $<TARGET_FILE:reziigs>
                    --tool $<TARGET_FILE:cciigs>
                    --tool $<TARGET_FILE:pciigs>
                    --tool $<TARGET_FILE:dumpiigs>
                    --tool $<TARGET_FILE:fesextract>
                    --tool $<TARGET_FILE:runiigs>
                    --tool $<TARGET_FILE:lspiigs>
                    --tool $<TARGET_FILE:rosetta>)
        set_tests_properties(tool_versions PROPERTIES
            LABELS "packaging;regression" TIMEOUT 120)
    endif()

    # ROS-3.  The hardware-proof desktop app (docs/guides/HARDWARE_PROOF.md):
    # assemble, link, and place it on a blank ProDOS volume as SYSTEM/START.
    # No Apple file is needed; booting it is the owner's hardware step.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs AND TARGET dumpiigs AND TARGET diskiigs)
        add_test(NAME hwproof_app_builds
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/validation/hwproof/test_hwproof_builds.py
                    --root ${CMAKE_SOURCE_DIR}
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>
                    --diskiigs $<TARGET_FILE:diskiigs>)
        set_tests_properties(hwproof_app_builds PROPERTIES
            LABELS "packaging;hardware-proof;regression" TIMEOUT 120)
    endif()

    # ROS-4.  The Rosetta Christmas 2026 showcase disk (validation/xmas2026):
    # an S16 with a reziigs resource fork, a floating NDA, a User Tool
    # (TOOL061) and a Finder ICONS file, each built with ZERO warnings,
    # load-file conformant, deterministic, and placed on an 800K volume.
    # Set ROSETTA_GSOS_DONOR (your own GS/OS 6.0.1 image or extract-all
    # directory) for the bootable disk; without it the same files go on a
    # blank volume.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs AND TARGET reziigs AND TARGET diskiigs)
        add_test(NAME xmas2026_demo_builds
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/validation/xmas2026/test_xmas2026_builds.py
                    --root ${CMAKE_SOURCE_DIR}
                    --build ${CMAKE_BINARY_DIR}
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --reziigs $<TARGET_FILE:reziigs>
                    --diskiigs $<TARGET_FILE:diskiigs>)
        set_tests_properties(xmas2026_demo_builds PROPERTIES
            LABELS "packaging;hardware-proof;regression" TIMEOUT 120)
    endif()

    # Ledger LNK-07 / LNK-09.  A symbol defined by two objects resolved first-wins
    # with the warning behind --verbose, while generate_output() re-emitted one
    # $E6 per INPUT symbol looked up BY NAME -- so the second object's symbol
    # shipped with the first object's address.  And --load-file, which strips the
    # symbol records a GS/OS load file must not carry, was not in the incremental
    # cache signature, so a relink that added it reported "up-to-date".  The
    # unchanged-relink negative control is what keeps the second half honest.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs AND TARGET dumpiigs)
        add_test(NAME linkiigs_duplicate_and_cache
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_duplicate_and_cache.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(linkiigs_duplicate_and_cache PROPERTIES
            LABELS "linkiigs;liblink;regression"
            TIMEOUT 120)
    endif()

    # Ledger LNK-10: a corrupt body record made liblink discard every relocation,
    # interseg and symbol it had parsed and re-read the record stream as raw
    # data, silently.  Separately liblink_omf_file_write() checked no fwrite and
    # no fclose, and returned bool into a `< 0` test, so a failed write reported
    # success.  Both halves, with their valid neighbours.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME linkiigs_degraded_parse
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_degraded_parse.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_degraded_parse PROPERTIES
            LABELS "linkiigs;liblink;regression"
            TIMEOUT 120)
    endif()

    # Ledger LNK-08: only $E2/$E3 checked a relocation's patch site against the
    # segment length.  $F5 cRELOC, $F6 cINTERSEG and $F7 SUPER had no check, an
    # out-of-range site was skipped SILENTLY at apply time, and generate_output()
    # re-emitted the record with the bogus offset for the GS/OS loader to apply.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME linkiigs_reloc_bounds
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_reloc_bounds.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_reloc_bounds PROPERTIES
            LABELS "linkiigs;liblink;regression"
            TIMEOUT 120)
    endif()

    # Ledger LNK-01: asmiigs emitted reloc/GLOBAL values ORG-absolute while the
    # linker added the segment's assigned address, so an ORG'd segment counted
    # its origin twice.  Nothing here assembled a non-zero-ORG segment at all.
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs AND TARGET dumpiigs)
        add_test(NAME linkiigs_org_relocation
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_org_relocation.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(linkiigs_org_relocation PROPERTIES
            LABELS "linkiigs;asmiigs;regression"
            TIMEOUT 120)
    endif()

    # Ledger LNK-02: a segment assigned below --base underflowed an unsigned
    # subtraction, so the link emitted a relocation at $FFFFF003 and exited 0.
    # The runner also asserts NO output file, because "reports an error and
    # writes the image anyway" is the exact failure being guarded.
    add_test(
        NAME linkiigs_org_below_base
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DLINKIIGS=$<TARGET_FILE:linkiigs>
            -DSOURCE=${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/org_below_base.s
            -DOBJECT=${CMAKE_BINARY_DIR}/linkiigs_org_below_base.omf
            -DOUTPUT=${CMAKE_BINARY_DIR}/linkiigs_org_below_base.out
            -DTARGET_CPU=65816
            "-DEXTRA_ARGS=--base 0x2000"
            -DEXPECT_NO_OUTPUT=ON
            -DREGEX=below the output base
            -P ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/run_link_expected_fail.cmake)
    set_tests_properties(linkiigs_org_below_base PROPERTIES
        LABELS "linkiigs;regression")

    # Ledger DSK-02/DSK-03: deleting a forked file leaked every block it owned
    # (rc=0, file gone from the listing -- only the volume's own free-block
    # accounting showed it), and header_pointer was never written on any entry.
    if(Python3_EXECUTABLE AND TARGET diskiigs)
        add_test(NAME diskiigs_prodos_entry_integrity
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/diskiigs/tests/test_prodos_entry_integrity.py
                    --diskiigs $<TARGET_FILE:diskiigs>)
        set_tests_properties(diskiigs_prodos_entry_integrity PROPERTIES
            LABELS "diskiigs;libdisk;regression"
            TIMEOUT 120)
    endif()

    # Ledger DSK-04: diskiigs kept its own copy of prodos_header_valid with
    # offsets +2 too high, so the tool rejected every ProDOS volume it had just
    # written.  The duplicate is deleted; this covers the four user-visible
    # surfaces that were wrong.
    if(Python3_EXECUTABLE AND TARGET diskiigs)
        add_test(NAME diskiigs_prodos_header_detect
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/diskiigs/tests/test_prodos_header_detect.py
                    --diskiigs $<TARGET_FILE:diskiigs>)
        set_tests_properties(diskiigs_prodos_header_detect PROPERTIES
            LABELS "diskiigs;libdisk;regression"
            TIMEOUT 120)
    endif()

    # Ledger ASM-06: INCBIN advanced the PC twice on pass 2, so labels after it
    # were reported 4 bytes late while the emitted image was correct -- only the
    # pointers into it were wrong.  The trailing DW is the assertion: it must
    # read $2005, not $2009.  Runs from the fixture directory so the relative
    # INCBIN path resolves.
    add_test(
        NAME asmiigs_incbin_pc_once
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/integration/incbin_pc_once.s
            -DOUT_BIN=${CMAKE_BINARY_DIR}/asmiigs_incbin_pc_once.bin
            -DEXPECTED_HEX=eaaabbccddea0520
            "-DEXTRA_ARGS=--format;bin"
            -P ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/run_bin_hex.cmake)
    set_tests_properties(asmiigs_incbin_pc_once PROPERTIES
        LABELS "asmiigs;regression"
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/integration)

    # Ledger ASM-04: DS/DCB/FILL/ALIGN emitted real bytes inside a DSECT,
    # bypassing the in_dsect gate that DC/DB/DW respect.  The expected bytes
    # are NOP + three absolute loads + RTL; the loads' operands double as the
    # assertion that the template's field offsets are still right.
    add_test(
        NAME asmiigs_dsect_emits_nothing
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/integration/dsect_emits_nothing.s
            -DOUT_BIN=${CMAKE_BINARY_DIR}/asmiigs_dsect_emits_nothing.bin
            -DEXPECTED_HEX=eaad0400ad0600ad10006b
            "-DEXTRA_ARGS=--format;bin"
            -P ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/run_bin_hex.cmake)
    set_tests_properties(asmiigs_dsect_emits_nothing PROPERTIES
        LABELS "asmiigs;orca;regression")

    # Ledger ASM-02: `[label]` on a symbol that is not a direct-page offset was
    # encoded as the two-byte DP form with the symbol's LOW BYTE -- silently.
    # Now FATAL (2026-08-29): the field is one byte, so there is no encoding to
    # fall back to.  It was a warning only while rt.s still contained 35 such
    # operands; RT-02 converted all twelve routines, so the guard is absolute.
    add_test(
        NAME asmiigs_reject_dp_indirect_reloc
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/integration/warn_dp_indirect_long.s
            -DOUTPUT=${CMAKE_BINARY_DIR}/asmiigs_reject_dp_indirect_reloc.omf
            -DREGEX=one-byte direct-page offset
            -P ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/run_expected_fail.cmake)
    set_tests_properties(asmiigs_reject_dp_indirect_reloc PROPERTIES
        LABELS "asmiigs;regression")

    # Ledger ASM-03 boundary, from the legal side: a 63-character label must
    # still assemble.  Registered as a clean-assembly test because the failure
    # this guards against is a FALSE POSITIVE -- refusing correct source is
    # worse than the aliasing the companion expected-fail fixture covers.
    add_test(
        NAME asmiigs_valid_63char_label
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/integration/valid_63char_label.s
            -DOUT_OMF=${CMAKE_BINARY_DIR}/asmiigs_valid_63char_label.omf
            -DWARN_BUDGET=0
            -DSIZE_BUDGET=0
            -P ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/run_clean_assembly.cmake)
    set_tests_properties(asmiigs_valid_63char_label PROPERTIES
        LABELS "asmiigs;regression")

    # ORCA/M STRING changes the representation of subsequent DC.B character
    # constants: raw, one-byte Pascal length, two-byte GS length, or C NUL.
    # This is used directly by shipped GS/OS headers and must not depend on an
    # environment personality switch.
    add_test(
        NAME asmiigs_orca_string_modes
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/integration/orca_string_modes.s
            -DOUT_BIN=${CMAKE_BINARY_DIR}/asmiigs_orca_string_modes.bin
            -DEXPECTED_HEX=4142034142430200444546004748
            "-DEXTRA_ARGS=--format;bin"
            -P ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/run_bin_hex.cmake)
    set_tests_properties(asmiigs_orca_string_modes PROPERTIES
        LABELS "asmiigs;orca;gsos;regression")

    add_test(
        NAME asmiigs_orca_bitwise_and
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/unit/40_orca_bitwise_and.asm
            -DOUT_BIN=${CMAKE_BINARY_DIR}/asmiigs_orca_bitwise_and.bin
            -DEXPECTED_HEX=F4053002
            "-DEXTRA_ARGS=--format;bin"
            -P ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/run_bin_hex.cmake)
    set_tests_properties(asmiigs_orca_bitwise_and PROPERTIES
        LABELS "asmiigs;orca;expressions;regression")

    add_test(
        NAME asmiigs_orca_long_data_expression
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/unit/41_orca_long_addition.asm
            -DOUT_BIN=${CMAKE_BINARY_DIR}/asmiigs_orca_long_data_expression.bin
            -DEXPECTED_HEX=247E
            "-DEXTRA_ARGS=--format;bin"
            -P ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/run_bin_hex.cmake)
    set_tests_properties(asmiigs_orca_long_data_expression PROPERTIES
        LABELS "asmiigs;orca;expressions;regression")

    # =========================================================================
    # rt_fixed transcendental correctness gate (audit fix)
    #
    # Beyond assemble-clean, asserts the -ffixed runtime's quarter-wave sine
    # LUT assembles to the mathematically correct bytes: a MONOTONIC quarter
    # wave sin(0)=$0000 -> sin(pi/4)=$B504 -> sin(pi/2)=$FFFF.  The pre-fix
    # table had the wrong shape/amplitude (rose only to $7FFF at the midpoint
    # then mirrored back to $0000, so sin(pi/2) read as 0.0), silently
    # corrupting every fixed sin()/cos().  This gate FAILS on the broken
    # table and PASSES on the corrected one — a runtime-VALUE assertion on
    # the shipped LUT that needs no emulator.  See
    # stdlib/runtime/check_rt_fixed_transcendentals.cmake.
    # =========================================================================
    add_test(
        NAME rt_fixed_transcendentals
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DTOOL=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_SOURCE_DIR}/stdlib/runtime/rt_fixed.s
            -P ${CMAKE_SOURCE_DIR}/stdlib/runtime/check_rt_fixed_transcendentals.cmake)
    set_tests_properties(rt_fixed_transcendentals PROPERTIES
        LABELS "stdlib;runtime;regression")

    # =========================================================================
    # rt_fixed ~FMUL runtime VALUE-harness (audit #86, item 3): the on-silicon
    # follow-up the transcendentals gate above explicitly defers to ("proven
    # correct out-of-band by exhaustive simulation; a runiigs value-harness is
    # the follow-up test").  The cmake gate proves the 16x16->32 multiply has
    # the non-truncating STRUCTURE; this proves it computes the correct VALUE.
    #
    # It assembles fixtures/fmul_value.s + the shipped rt_fixed.s, links a flat
    # binary that CALLS the real ~FMUL, injects it into our gssquared oracle
    # (A2GSPU_RUN_BIN@$7E0000), and asserts the stored product byte-for-byte
    # (A2GSPU_ASSERT peek:).  Test value 256.0 x 1/256 = 1.0 ($00010000) routes
    # through the exact $0100*$0100 inner multiply the audit fixed — which
    # returned 0 pre-fix, so ~FMUL gave 0.0 instead of 1.0.  A negative control
    # (assert the broken value) must FAIL the gate, proving the harness checks
    # the value, not just that the program ran.  An ABSENT GSSquared is a
    # declared skip (exit 77; ROSETTA_REQUIRE_GSSQUARED makes it fatal).  A
    # PRESENT one that crashes, refuses the binary, leaves no artifact, or runs
    # a program that faults after storing its result is a FAILURE (LOOPA-09):
    # it used to exit 0 here with no SKIP_RETURN_CODE, i.e. CTest "Passed".
    # See scripts/differential/fixed_value_harness.py; its negative controls
    # (a fake emulator, BRK/wild/oversize fixtures) are registered from
    # scripts/differential/CMakeLists.txt.
    # =========================================================================
    # (find_package(Python3) runs later in this file; call it here too — it's
    #  idempotent — so Python3_EXECUTABLE is defined at this point.)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_EXECUTABLE)
        add_test(
            NAME rt_fixed_fmul_value
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/scripts/differential/fixed_value_harness.py
                --asmiigs  $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --rt-fixed ${CMAKE_SOURCE_DIR}/stdlib/runtime/rt_fixed.s
                --fixture  ${CMAKE_SOURCE_DIR}/scripts/differential/fixtures/fmul_value.s
                --workdir  ${CMAKE_BINARY_DIR}/rt_fixed_fmul)
        set_tests_properties(rt_fixed_fmul_value PROPERTIES
            LABELS "stdlib;runtime;regression;behavioral;gssquared"
            SKIP_RETURN_CODE 77 TIMEOUT 300)
    endif()

    # =========================================================================
    # asm-expr regression: INT32_MIN / -1 signed-overflow guard
    #
    # The expression evaluator used to compute INT32_MIN / -1 (and % -1)
    # directly, which is signed-overflow UB that raises SIGFPE on x86 —
    # crashing asmiigs on a reachable constant expression.  This fixture
    # assembles those exact expressions; run_clean_assembly asserts a clean
    # (exit 0, no errors) run, so a re-introduced crash surfaces as a
    # non-zero exit and FAILS the test.
    # =========================================================================
    add_test(
        NAME asmiigs_intmin_div_guard
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DASMIIGS=$<TARGET_FILE:asmiigs>
                -DSOURCE=${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/unit/39_intmin_div_guard.asm
                -DOUT_OMF=${CMAKE_BINARY_DIR}/intmin_div_guard.omf
                -DWARN_BUDGET=0
                -DSIZE_BUDGET=0
                -P ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/run_clean_assembly.cmake)
    set_tests_properties(asmiigs_intmin_div_guard PROPERTIES
        LABELS "asmiigs;expr;regression")

    # =========================================================================
    # SANE runtime (rt.s) audit-fix gate: emulator-free structural assertions
    # for two fixes — ~NEW must guard NewHandle's carry (OOM) instead of
    # dereferencing a garbage handle, and ~WriteReal's not-yet-implemented
    # float formatter must stay a LOUD, documented gap (not a silently-wrong
    # placeholder).  See stdlib/runtime/check_rt_writereal_new.cmake.
    # =========================================================================
    add_test(
        NAME rt_writereal_new
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DTOOL=$<TARGET_FILE:asmiigs>
            -DSOURCE=${CMAKE_SOURCE_DIR}/stdlib/runtime/rt_core1.s
            -P ${CMAKE_SOURCE_DIR}/stdlib/runtime/check_rt_writereal_new.cmake)
    set_tests_properties(rt_writereal_new PROPERTIES
        LABELS "stdlib;runtime;regression")

    # Linker self-determinism: link the same inputs twice, expect
    # byte-identical output.  Catches non-determinism in segment
    # ordering, address assignment, etc.
    add_test(
        NAME linkiigs_determinism_minimal
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DTOOL=$<TARGET_FILE:linkiigs>
            -DLINKER_MODE=ON
            "-DSOURCE=${OMF_FIXTURE_OUT_DIR}/exec_linked_main.omf;${OMF_FIXTURE_OUT_DIR}/exec_linked_helper.omf"
            "-DEXTRA_ARGS=--base;0x8000"
            -P ${CMAKE_SOURCE_DIR}/scripts/check_determinism.cmake)

    # Fuzz smoke test: run scripts/fuzz_smoke.py against the corpus
    # at low intensity (~30 seconds total).  Catches low-hanging
    # crash modes from truncation + byte-flip mutations.  Tagged
    # "fuzz" so it can be opt-out-ed via ctest -LE fuzz when iterating
    # quickly.  Real fuzz coverage is the libFuzzer harness in
    # apps/reziigs/fuzz/ (clang-only).
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_FOUND)
        add_test(
            NAME fuzz_smoke
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/scripts/fuzz_smoke.py
                ${CMAKE_BINARY_DIR})
        set_tests_properties(fuzz_smoke PROPERTIES
            LABELS "fuzz"
            TIMEOUT 120)
    endif()

    # Linker output regression: assert linked-OMF bytes match the
    # captured reference.  Catches changes in upstream tools (asmiigs
    # evolution, libcg edits) that flow through to linker output.
    # Reference is exec_linked.omf snapshotted at S5.2 time.
    # Public tree: the Apple reference files under validation/references/ are
    # kept in a private oracle checkout.  ROSETTA_ORACLE_DIR names that checkout,
    # which uses the same relative layout.  A private working tree that still
    # has validation/references/ keeps using it.  When neither is present the
    # four byte-diff gates below stay registered and skip with a declared reason.
    set(ROSETTA_REFERENCE_ROOT "${CMAKE_SOURCE_DIR}/validation/references")
    if(DEFINED ENV{ROSETTA_ORACLE_DIR} AND NOT "$ENV{ROSETTA_ORACLE_DIR}" STREQUAL "")
        set(ROSETTA_REFERENCE_ROOT "$ENV{ROSETTA_ORACLE_DIR}/validation/references")
    endif()
    set(ROSETTA_ORACLE_PRESENT OFF)
    if(EXISTS "${ROSETTA_REFERENCE_ROOT}")
        set(ROSETTA_ORACLE_PRESENT ON)
    endif()

    if(TRUE)
        add_test(
            NAME linkiigs_regression_minimal
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/oracle_gate.py ${CMAKE_SOURCE_DIR} -- ${CMAKE_COMMAND} -E compare_files
                ${OMF_FIXTURE_OUT_DIR}/exec_linked.omf
                ${ROSETTA_REFERENCE_ROOT}/linker_minimal/exec_linked.expected.omf)
        set_tests_properties(linkiigs_regression_minimal PROPERTIES
            LABELS "byte-diff;regression"
            SKIP_RETURN_CODE 77)
    endif()

    # =========================================================================
    # Byte-diff scenario: atalk_port7 (Apple-reference comparison)
    #
    # First populated leg-1 scenario against an Apple-built reference.
    # Manifest at validation/scenarios/atalk_port7.yaml documents the
    # accepted divergences (structural segment-count, segment-naming,
    # DS-vs-LCONST encoding boundaries).  Initial CMake check uses a
    # size window — full divergence-manifest enforcement comes when
    # check_byte_diff.cmake learns to parse the YAML.
    # =========================================================================
    if(TRUE)
        # Image-identity check: loaded-memory bytes match the Apple
        # reference exactly, regardless of OMF encoding choices.  This
        # is the meaningful leg-1 byte-diff for Port7.
        add_test(
            NAME byte_diff_atalk_port7
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/oracle_gate.py ${CMAKE_SOURCE_DIR} -- ${CMAKE_COMMAND}
                -DTOOL=$<TARGET_FILE:asmiigs>
                -DSOURCE=${ROSETTA_REFERENCE_ROOT}/atalk_port7/Port7.aii
                "-DINCLUDE_DIRS=${ROSETTA_REFERENCE_ROOT}/atalk_port7"
                -DREFERENCE=${ROSETTA_REFERENCE_ROOT}/atalk_port7/Port7.expected.omf
                -DIMAGE_IDENTITY=ON
                -P ${CMAKE_SOURCE_DIR}/scripts/check_byte_diff.cmake)
        set_tests_properties(byte_diff_atalk_port7 PROPERTIES
            LABELS "byte-diff;leg-1"
            SKIP_RETURN_CODE 77)
    endif()

    # Deterministic-build snapshot for AD3.5Driver.  Re-assembles the
    # GSFirmware/AD3.5Driver top-level and asserts image-identity against
    # validation/references/ad35driver/AD35driver.expected.omf — a
    # snapshot of the current asmiigs output (captured 2026-05-16,
    # RE-BASELINED 2026-06-27).
    # Catches codegen regressions and assembler non-determinism.  Promoting
    # to a true Apple-shipped byte-diff is a one-line REFERENCE= swap when
    # the shipped firmware reference becomes available.
    #
    # RE-BASELINE 2026-06-27 (reviewable/revertible via git): the prior
    # snapshot (16671-byte OMF / 22016-byte image) was captured against an
    # OLDER asmiigs that left forward Jxx targets UNRESOLVED, emitting the
    # $7F sentinel as a placeholder (155x "JSR $007F" + 10x "JML $00007F"
    # in the old reference image).  The round-1/round-2 forward-ref and
    # branch-relax hardening this session (incl. "asmiigs: reserve 5 bytes
    # for unresolved Jxx forward refs (fix phase error)", 0c6168e3) now
    # RESOLVES every forward reference to its real target, so the new
    # reference (15620-byte OMF / same 22016-byte image) has ZERO $7F
    # placeholders.  The 12360-byte data-table tail ($25B8..end) is
    # byte-identical between old and new — only the forward-ref-bearing code
    # region changed.  This is an intended correctness FIX, not a regression
    # (build stayed gate-green: boot golden 8F4CD9894D71D06F held, asmiigs|
    # liblink|linkiigs 37/37 + owned 23/23 pass).  Refresh procedure +
    # rationale in validation/references/ad35driver/README.md.
    # External GS/OS firmware source tree for the re-assembly (not shipped).
    # Defaults to a generic reference dir so the test stays inert unless the
    # expected reference is present; override with -DFIRMWARE_SRC_ROOT=<path>
    # to point at a licensed firmware source tree.
    set(FIRMWARE_SRC_ROOT "${ROSETTA_REFERENCE_ROOT}/ad35driver/source"
        CACHE PATH "Root of the GS/OS firmware source tree for byte-diff re-assembly")
    if(TRUE)
        add_test(
            NAME byte_diff_ad35driver
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/oracle_gate.py ${CMAKE_SOURCE_DIR} -- ${CMAKE_COMMAND}
                -DTOOL=$<TARGET_FILE:asmiigs>
                -DSOURCE=${FIRMWARE_SRC_ROOT}/GSFirmware/AD3.5Driver/AD35driver.aii
                "-DINCLUDE_DIRS=${FIRMWARE_SRC_ROOT}/GSFirmware/AD3.5Driver;${FIRMWARE_SRC_ROOT}/GSFirmware"
                -DREFERENCE=${ROSETTA_REFERENCE_ROOT}/ad35driver/AD35driver.expected.omf
                -DIMAGE_IDENTITY=ON
                -P ${CMAKE_SOURCE_DIR}/scripts/check_byte_diff.cmake)
        set_tests_properties(byte_diff_ad35driver PROPERTIES
            LABELS "byte-diff;leg-1;determinism"
            SKIP_RETURN_CODE 77)
    endif()

    # Larger byte-diff: prototype12 SERIAL.aii vs Apple's shipped
    # serial.bin slice of bank $FF.  Asmiigs builds OMF, linkiigs
    # flattens to binary at base $FFC100, compare bytes against
    # the 7174-byte reference.
    if(TRUE)
        # Reference is a 7174-byte slice of bank $FF taken at offset $0000.
        # Our linked binary covers $FF0000 through the slot ROMs at $FFC2FF.
        #
        # 2026-08-30: THE COMPARISON WINDOW WAS 3078 BYTES TOO WIDE, and that
        # is where most of the "difference" lived.  SERIAL.aii ends its driver
        # with `FillTo $1000` followed immediately by ENDP/END, so the segment
        # this source defines is exactly $1000 = 4096 bytes.  The reference
        # slice is 7174, so bytes $1000..$1BFF are OTHER content from the same
        # ROM bank -- it does not look like serial firmware at all, but like
        # sampled data oscillating around $80 -- and we were comparing our
        # zero-fill against it.  Measured: 3072 of the 4056 differences (76%)
        # were exactly that, "ours is zero, ref is not", outside anything this
        # source claims to produce.  A number built mostly from a mis-sized
        # window cannot be reasoned about, which is why it sat unexamined at a
        # quoted 71.9% for months.
        #
        # COMPARE_LIMIT is now $1000, the extent the source defines.  Inside it
        # the divergence is REAL and worth attacking: 984 of 4096 bytes (24%),
        # dominated by address operands that drift because our code layout is
        # one byte short of Apple's somewhere before $0C2A (the first diff is
        # `JSR $0C29` where Apple has `JSR $0C2A`).  Ledger ASM-49.
        #
        # Ratchet: fails on regression, does not block on full byte-identity.
        # Bump MAX_DIFFS DOWN as fixes land; never up without explanation.
        # 5878 -> 984 on 2026-08-30 with the window correction; the old value
        # carried 1822 bytes of slack over even the old measurement.
        # 984 -> 964 the same day: ledger LNK-09 fixed 20 long operands that the
        # linker had been pointing one bank low.
        # 964 -> 10 on 2026-11-05 with ledger ASM-86: immediate width follows
        # LONGA/LONGI, never REP/SEP/XCE (MPW's rule). Measured 960 differing bytes
        # with ROSETTA_LONGA_WINS=0 and 10 with the default, against Apple's
        # shipped serial.bin.
        #
        # History: 5872 -> 5878 on 2026-06-27 (+6, forward-ref/branch-relax
        # hardening shifted SERIAL's layout; address-operand bytes only).  The
        # reference is Apple's SHIPPED serial.bin and is immutable -- it is NOT
        # re-captured, which is what makes this the one byte-diff here with a
        # genuinely external oracle.  The "FILLTO: target $FF1000 already
        # passed" warning quoted in that note no longer fires: the driver now
        # ends at $0F12, inside its $1000 budget.
        add_test(
            NAME byte_diff_serial
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/oracle_gate.py ${CMAKE_SOURCE_DIR} -- ${CMAKE_COMMAND}
                -DTOOL=$<TARGET_FILE:asmiigs>
                -DLINKIIGS=$<TARGET_FILE:linkiigs>
                -DSOURCE=${ROSETTA_REFERENCE_ROOT}/serial/SERIAL.aii
                "-DINCLUDE_DIRS=${ROSETTA_REFERENCE_ROOT}/serial"
                -DREFERENCE=${ROSETTA_REFERENCE_ROOT}/serial/serial.expected.bin
                # Ledger LNK-66: Apple's GSFirmware/Serial/Serial.make links the three
                # SEGs (C1SEG, C2SEG, SERIAL) with no -lseg, and MakeBinIIgs's third
                # output, Serial.3, is Serial.bin.  The flat image at $FF0000 this test
                # used to link existed only because linkiigs sorted SERIAL first.
                -DLINK_ARGS=--loadname-segments
                -DMAKEBIN=${CMAKE_SOURCE_DIR}/scripts/makebiniigs.py
                -DMAKEBIN_SEG=3
                -DEXACT_MATCH=ON
                -DCOMPARE_LIMIT=4096
                -DMAX_DIFFS=10
                -P ${CMAKE_SOURCE_DIR}/scripts/check_byte_diff.cmake)
        set_tests_properties(byte_diff_serial PROPERTIES
            LABELS "byte-diff;leg-1;ratchet"
            SKIP_RETURN_CODE 77)
    endif()


    add_executable(test_exec_omf_bridge
        libs/lib65816/tests/test_exec_omf_bridge.c)
    target_link_libraries(test_exec_omf_bridge PRIVATE lib65816)
    target_compile_definitions(test_exec_omf_bridge PRIVATE
        OMF_FIXTURE_MINIMAL="${OMF_FIXTURE_MINIMAL_OUT}"
        OMF_FIXTURE_JSL_SUB="${OMF_FIXTURE_JSL_SUB_OUT}")
    # Pass pciigs fixture path when available — test currently uses it
    # for diagnostic dumps only; see test file for why the actual
    # execute-and-verify subtest is still deferred.
    if(OMF_FIXTURE_PCIIGS_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_PCIIGS="${OMF_FIXTURE_PCIIGS_OUT}")
    endif()
    if(OMF_FIXTURE_CCIIGS_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_CCIIGS="${OMF_FIXTURE_CCIIGS_OUT}")
    endif()
    if(OMF_FIXTURE_LINKED_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_LINKED="${OMF_FIXTURE_LINKED_OUT}")
    endif()
    if(OMF_FIXTURE_CRT0_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_CRT0="${OMF_FIXTURE_CRT0_OUT}")
    endif()
    if(OMF_FIXTURE_HELLO_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_HELLO="${OMF_FIXTURE_HELLO_OUT}")
    endif()
    if(OMF_FIXTURE_WRITEINT_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_WRITEINT="${OMF_FIXTURE_WRITEINT_OUT}")
    endif()
    if(OMF_FIXTURE_WRITEW_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_WRITEW="${OMF_FIXTURE_WRITEW_OUT}")
    endif()
    if(OMF_FIXTURE_ARITH_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_ARITH="${OMF_FIXTURE_ARITH_OUT}")
    endif()
    if(OMF_FIXTURE_BOOL_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_BOOL="${OMF_FIXTURE_BOOL_OUT}")
    endif()
    if(OMF_FIXTURE_OPTIONS_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_OPTIONS="${OMF_FIXTURE_OPTIONS_OUT}")
    endif()
    if(OMF_FIXTURE_OPTIONS_C_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_OPTIONS_C="${OMF_FIXTURE_OPTIONS_C_OUT}")
    endif()
    if(OMF_FIXTURE_CHARSTATS_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_CHARSTATS="${OMF_FIXTURE_CHARSTATS_OUT}")
    endif()
    if(OMF_FIXTURE_CHARBYTE_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_CHARBYTE="${OMF_FIXTURE_CHARBYTE_OUT}")
    endif()
    if(OMF_FIXTURE_CFLOW_C_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_CFLOW_C="${OMF_FIXTURE_CFLOW_C_OUT}")
    endif()
    if(OMF_FIXTURE_CHARSTATS_C_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_CHARSTATS_C="${OMF_FIXTURE_CHARSTATS_C_OUT}")
    endif()
    if(OMF_FIXTURE_CLASSBONUS_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_CLASSBONUS="${OMF_FIXTURE_CLASSBONUS_OUT}")
    endif()
    if(OMF_FIXTURE_CLASSBONUS_C_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_CLASSBONUS_C="${OMF_FIXTURE_CLASSBONUS_C_OUT}")
    endif()
    if(OMF_FIXTURE_LEVELUP_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_LEVELUP="${OMF_FIXTURE_LEVELUP_OUT}")
    endif()
    if(OMF_FIXTURE_LEVELUP_C_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_LEVELUP_C="${OMF_FIXTURE_LEVELUP_C_OUT}")
    endif()
    if(OMF_FIXTURE_LONGINT_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_LONGINT="${OMF_FIXTURE_LONGINT_OUT}")
    endif()
    if(OMF_FIXTURE_HEAP_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_HEAP="${OMF_FIXTURE_HEAP_OUT}")
    endif()
    if(OMF_FIXTURE_SETS_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_SETS="${OMF_FIXTURE_SETS_OUT}")
    endif()
    if(OMF_FIXTURE_STRCMP_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_STRCMP="${OMF_FIXTURE_STRCMP_OUT}")
    endif()
    if(OMF_FIXTURE_STRCONCAT_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_STRCONCAT="${OMF_FIXTURE_STRCONCAT_OUT}")
    endif()
    if(OMF_FIXTURE_STRPOS_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_STRPOS="${OMF_FIXTURE_STRPOS_OUT}")
    endif()
    if(OMF_FIXTURE_MULTIDIM_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_MULTIDIM="${OMF_FIXTURE_MULTIDIM_OUT}")
    endif()
    if(OMF_FIXTURE_NESTED_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_NESTED="${OMF_FIXTURE_NESTED_OUT}")
    endif()
    if(OMF_FIXTURE_NESTED_SL_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_NESTED_SL="${OMF_FIXTURE_NESTED_SL_OUT}")
    endif()
    if(OMF_FIXTURE_NESTED3_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_NESTED3="${OMF_FIXTURE_NESTED3_OUT}")
    endif()
    if(OMF_FIXTURE_RECURSE_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_RECURSE="${OMF_FIXTURE_RECURSE_OUT}")
    endif()
    if(OMF_FIXTURE_RECORD1_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_RECORD1="${OMF_FIXTURE_RECORD1_OUT}")
    endif()
    if(OMF_FIXTURE_CASE1_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_CASE1="${OMF_FIXTURE_CASE1_OUT}")
    endif()
    if(OMF_FIXTURE_PTR1_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_PTR1="${OMF_FIXTURE_PTR1_OUT}")
    endif()
    if(OMF_FIXTURE_FWD1_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_FWD1="${OMF_FIXTURE_FWD1_OUT}")
    endif()
    if(OMF_FIXTURE_LINKLIST_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_LINKLIST="${OMF_FIXTURE_LINKLIST_OUT}")
    endif()
    if(OMF_FIXTURE_WITH1_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_WITH1="${OMF_FIXTURE_WITH1_OUT}")
    endif()
    if(OMF_FIXTURE_REPEAT1_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_REPEAT1="${OMF_FIXTURE_REPEAT1_OUT}")
    endif()
    if(OMF_FIXTURE_FORDOWN_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_FORDOWN="${OMF_FIXTURE_FORDOWN_OUT}")
    endif()
    if(OMF_FIXTURE_ARRREC_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_ARRREC="${OMF_FIXTURE_ARRREC_OUT}")
    endif()
    if(OMF_FIXTURE_ARRREC_MIN_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_ARRREC_MIN="${OMF_FIXTURE_ARRREC_MIN_OUT}")
    endif()
    if(OMF_FIXTURE_ARRREC_MID_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_ARRREC_MID="${OMF_FIXTURE_ARRREC_MID_OUT}")
    endif()
    if(OMF_FIXTURE_ARRREC_MAX_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_ARRREC_MAX="${OMF_FIXTURE_ARRREC_MAX_OUT}")
    endif()
    if(OMF_FIXTURE_ARRREC_V2_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_ARRREC_V2="${OMF_FIXTURE_ARRREC_V2_OUT}")
    endif()
    if(OMF_FIXTURE_ARRREC_V3_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_ARRREC_V3="${OMF_FIXTURE_ARRREC_V3_OUT}")
    endif()
    if(OMF_FIXTURE_ARRREC_V4_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_ARRREC_V4="${OMF_FIXTURE_ARRREC_V4_OUT}")
    endif()
    if(OMF_FIXTURE_ENUM1_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_ENUM1="${OMF_FIXTURE_ENUM1_OUT}")
    endif()
    if(OMF_FIXTURE_ENUM2_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_ENUM2="${OMF_FIXTURE_ENUM2_OUT}")
    endif()
    if(OMF_FIXTURE_CASERNG_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_CASERNG="${OMF_FIXTURE_CASERNG_OUT}")
    endif()
    if(OMF_FIXTURE_SETCHAR_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_SETCHAR="${OMF_FIXTURE_SETCHAR_OUT}")
    endif()
    if(OMF_FIXTURE_SETCHAR2_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_SETCHAR2="${OMF_FIXTURE_SETCHAR2_OUT}")
    endif()
    if(OMF_FIXTURE_SETCHAR3_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_SETCHAR3="${OMF_FIXTURE_SETCHAR3_OUT}")
    endif()
    if(OMF_FIXTURE_SETCHAR4_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_SETCHAR4="${OMF_FIXTURE_SETCHAR4_OUT}")
    endif()
    if(OMF_FIXTURE_SETCHAR5_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_SETCHAR5="${OMF_FIXTURE_SETCHAR5_OUT}")
    endif()
    if(OMF_FIXTURE_CONST_STR_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_CONST_STR="${OMF_FIXTURE_CONST_STR_OUT}")
    endif()
    if(OMF_FIXTURE_FORCHAR_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_FORCHAR="${OMF_FIXTURE_FORCHAR_OUT}")
    endif()
    if(OMF_FIXTURE_VARIANT1_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_VARIANT1="${OMF_FIXTURE_VARIANT1_OUT}")
    endif()
    if(OMF_FIXTURE_FUNCREC_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_FUNCREC="${OMF_FIXTURE_FUNCREC_OUT}")
    endif()
    if(OMF_FIXTURE_STRPARM_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_STRPARM="${OMF_FIXTURE_STRPARM_OUT}")
    endif()
    if(OMF_FIXTURE_STRPARM2_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_STRPARM2="${OMF_FIXTURE_STRPARM2_OUT}")
    endif()
    if(OMF_FIXTURE_NEGCONST_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_NEGCONST="${OMF_FIXTURE_NEGCONST_OUT}")
    endif()
    if(OMF_FIXTURE_FUNCSTR_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_FUNCSTR="${OMF_FIXTURE_FUNCSTR_OUT}")
    endif()
    if(OMF_FIXTURE_CONCAT1_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_CONCAT1="${OMF_FIXTURE_CONCAT1_OUT}")
    endif()
    if(OMF_FIXTURE_FUNCSTR2_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_FUNCSTR2="${OMF_FIXTURE_FUNCSTR2_OUT}")
    endif()
    if(OMF_FIXTURE_FUNCSTR3_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_FUNCSTR3="${OMF_FIXTURE_FUNCSTR3_OUT}")
    endif()
    if(OMF_FIXTURE_FUNCSTR4_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_FUNCSTR4="${OMF_FIXTURE_FUNCSTR4_OUT}")
    endif()
    if(OMF_FIXTURE_STROPS1_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_STROPS1="${OMF_FIXTURE_STROPS1_OUT}")
    endif()
    if(OMF_FIXTURE_REC_STR_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_REC_STR="${OMF_FIXTURE_REC_STR_OUT}")
    endif()
    if(OMF_FIXTURE_ARR_STR_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_ARR_STR="${OMF_FIXTURE_ARR_STR_OUT}")
    endif()
    if(OMF_FIXTURE_PTR_STR_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_PTR_STR="${OMF_FIXTURE_PTR_STR_OUT}")
    endif()
    if(OMF_FIXTURE_ARR_REC_STR_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_ARR_REC_STR="${OMF_FIXTURE_ARR_REC_STR_OUT}")
    endif()
    if(OMF_FIXTURE_WITH_STR_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_WITH_STR="${OMF_FIXTURE_WITH_STR_OUT}")
    endif()
    if(OMF_FIXTURE_SET_VAR_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_SET_VAR="${OMF_FIXTURE_SET_VAR_OUT}")
    endif()
    if(OMF_FIXTURE_REC_SET_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_REC_SET="${OMF_FIXTURE_REC_SET_OUT}")
    endif()
    if(OMF_FIXTURE_FUNC_SET_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_FUNC_SET="${OMF_FIXTURE_FUNC_SET_OUT}")
    endif()
    if(OMF_FIXTURE_SET_VAL_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_SET_VAL="${OMF_FIXTURE_SET_VAL_OUT}")
    endif()
    if(OMF_FIXTURE_REC_SET_OP_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_REC_SET_OP="${OMF_FIXTURE_REC_SET_OP_OUT}")
    endif()
    if(OMF_FIXTURE_LONGINT1_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_LONGINT1="${OMF_FIXTURE_LONGINT1_OUT}")
    endif()
    if(OMF_FIXTURE_REC_NEST_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_REC_NEST="${OMF_FIXTURE_REC_NEST_OUT}")
    endif()
    if(OMF_FIXTURE_ARR_REC_NEST_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_ARR_REC_NEST="${OMF_FIXTURE_ARR_REC_NEST_OUT}")
    endif()
    if(OMF_FIXTURE_BIGREC_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_BIGREC="${OMF_FIXTURE_BIGREC_OUT}")
    endif()
    if(OMF_FIXTURE_BIGREC_STR_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_BIGREC_STR="${OMF_FIXTURE_BIGREC_STR_OUT}")
    endif()
    if(OMF_FIXTURE_BIGREC_CHAIN_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_BIGREC_CHAIN="${OMF_FIXTURE_BIGREC_CHAIN_OUT}")
    endif()
    if(OMF_FIXTURE_BIGREC_ARR_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_BIGREC_ARR="${OMF_FIXTURE_BIGREC_ARR_OUT}")
    endif()
    if(OMF_FIXTURE_PTR_REC_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_PTR_REC="${OMF_FIXTURE_PTR_REC_OUT}")
    endif()
    if(OMF_FIXTURE_BIGREC_RECUR_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_BIGREC_RECUR="${OMF_FIXTURE_BIGREC_RECUR_OUT}")
    endif()
    if(OMF_FIXTURE_UNIT_INIT_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_UNIT_INIT="${OMF_FIXTURE_UNIT_INIT_OUT}")
    endif()
    if(OMF_FIXTURE_PROC_PARAM_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_PROC_PARAM="${OMF_FIXTURE_PROC_PARAM_OUT}")
    endif()
    if(OMF_FIXTURE_PROC_PARAM_TD_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_PROC_PARAM_TD="${OMF_FIXTURE_PROC_PARAM_TD_OUT}")
    endif()
    if(OMF_FIXTURE_DP_STRESS_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_DP_STRESS="${OMF_FIXTURE_DP_STRESS_OUT}")
    endif()
    if(OMF_FIXTURE_STRING_OPS_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_STRING_OPS="${OMF_FIXTURE_STRING_OPS_OUT}")
    endif()
    if(OMF_FIXTURE_UNIT_TYPE_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_UNIT_TYPE="${OMF_FIXTURE_UNIT_TYPE_OUT}")
    endif()
    if(OMF_FIXTURE_VARIANT_OVERLAY_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_VARIANT_OVERLAY="${OMF_FIXTURE_VARIANT_OVERLAY_OUT}")
    endif()
    if(OMF_FIXTURE_SET_ENUM_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_SET_ENUM="${OMF_FIXTURE_SET_ENUM_OUT}")
    endif()
    if(OMF_FIXTURE_PROC_VAR_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_PROC_VAR="${OMF_FIXTURE_PROC_VAR_OUT}")
    endif()
    if(OMF_FIXTURE_LABEL_SCOPE_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_LABEL_SCOPE="${OMF_FIXTURE_LABEL_SCOPE_OUT}")
    endif()
    if(OMF_FIXTURE_WITH_MULTI_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_WITH_MULTI="${OMF_FIXTURE_WITH_MULTI_OUT}")
    endif()
    if(OMF_FIXTURE_LINKLIST_FWD_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_LINKLIST_FWD="${OMF_FIXTURE_LINKLIST_FWD_OUT}")
    endif()
    if(OMF_FIXTURE_SEGINC_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_SEGINC="${OMF_FIXTURE_SEGINC_OUT}")
    endif()
    if(OMF_FIXTURE_UNIT_IDENT_OUT)
        target_compile_definitions(test_exec_omf_bridge PRIVATE
            OMF_FIXTURE_UNIT_IDENT="${OMF_FIXTURE_UNIT_IDENT_OUT}")
    endif()
    add_dependencies(test_exec_omf_bridge lib65816_fixtures)
    add_test(NAME test_exec_omf_bridge COMMAND test_exec_omf_bridge)

    # =========================================================================
    # Tier-1 value harness: compile/assemble/link/run/assert-VALUE.
    #
    # Closes systemic pattern #8 (the gate asserts SUCCESS, not VALUES). The
    # sim_runner loads an OMF into lib65816, runs it, and asserts memory. The
    # harness drives cciigs/asmiigs/linkiigs over a regression battery that
    # guards every value-wrong codegen bug fixed 2026-07-22 (32/64-bit shift
    # ABIs, (int)(expr) truncation, char truncation) plus an xfail for the open
    # float-storage subsystem. The Python harness SKIPS gracefully (exit 0)
    # when a tool is absent, so it never blocks a partial build.
    # =========================================================================
    add_executable(sim_runner tools/sim_runner.c)
    target_link_libraries(sim_runner PRIVATE lib65816)
    set_target_properties(sim_runner PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

    # Ledger LOOPA-04 / LOOPAUDIT A07: the value oracle must report HOW a
    # program stopped.  Its "did not stop (cycle limit)" check was dead code,
    # so a program that spun forever, hit BRK/COP/WAI or ran off its end into
    # zeroed memory passed whenever the asserted bytes held the right value.
    # Ledger LOOPX-03 extends it to the outcome vector: registers and SP at
    # exit, stack balance, the write set and the write footprint.
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_EXECUTABLE AND TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME sim_runner_outcome
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/tools/test_sim_runner_outcome.py
                    --as  $<TARGET_FILE:asmiigs>
                    --ln  $<TARGET_FILE:linkiigs>
                    --sim $<TARGET_FILE:sim_runner>)
        set_tests_properties(sim_runner_outcome PROPERTIES
            LABELS "simulator;value-harness;regression;behavioral"
            TIMEOUT 300)
        # ROS-4: sim_runner frees the OMF and the simulator on its refusal
        # paths; a leak report there stalled linkiigs_foreign_equate_expressions
        # under LeakSanitizer.
        add_test(NAME sim_runner_refusal_leak
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/tools/test_sim_runner_refusal_leak.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --sim $<TARGET_FILE:sim_runner>)
        set_tests_properties(sim_runner_refusal_leak PROPERTIES
            LABELS "simulator;sanitizer;regression" TIMEOUT 240)
        # Ledger LOOPA-15 / LOOPAUDIT A49: the harness's cached runtime object
        # was one %TEMP%\vh_rt.o shared by every build tree and process.
        add_test(NAME value_harness_rt_cache
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/tools/test_value_harness_rt_cache.py
                    --as $<TARGET_FILE:asmiigs>)
        set_tests_properties(value_harness_rt_cache PROPERTIES
            LABELS "value-harness;regression"
            TIMEOUT 300)
    endif()

    # Ledger INT-21: prove the emulator's CTRL rail is drivable from Rosetta.
    #
    # Rosetta drove only the env/spike surface -- boot, regex stdout, exit --
    # while the emulator exposes 62 CTRL verbs whose only client was PowerShell.
    # This opens a session, writes a value into guest RAM, reads it back through
    # `assert`, and confirms a WRONG assertion fails.  The negative control is
    # the point: the rail's assert passes an unevaluable clause under != / < /
    # <= (GSQ-07), so a green assert on its own proves nothing.
    # Skips without an emulator; ROSETTA_REQUIRE_GSSQUARED=1 makes that fatal.
    if(Python3_EXECUTABLE)
        add_test(NAME ctrl_session
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/differential/ctrl_session_check.py)
        set_tests_properties(ctrl_session PROPERTIES
            LABELS "differential;behavioral;gssquared;ctrl"
            SKIP_RETURN_CODE 77 TIMEOUT 300)
        # INT-25: subprocess timeouts must retain partial emulator evidence.
        add_test(NAME emulator_timeout_diagnostics
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/differential/test_emulator_timeout.py)
        set_tests_properties(emulator_timeout_diagnostics PROPERTIES
            LABELS "differential;regression;gssquared"
            TIMEOUT 30)
        # LOOP-02: enumerate failure-mode contract beyond INT-24/25 foundations.
        add_test(NAME loop02_failure_contract
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/differential/test_loop02_failure_contract.py)
        set_tests_properties(loop02_failure_contract PROPERTIES
            LABELS "differential;regression;gssquared;loop02"
            TIMEOUT 60)
        # LOOPA-12 A40: the SPIKE driver carries a value obligation.  Replays
        # recorded fork transcripts; no emulator needed.
        add_test(NAME driver_assert_obligation
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/differential/test_driver_asserts.py)
        set_tests_properties(driver_assert_obligation PROPERTIES
            LABELS "differential;regression;gssquared;loop02"
            TIMEOUT 60)
    endif()

    # Ledger INT-06: p-code IR asserted as data.  Registered here, not in
    # libs/libcg/, because libs/ is added before apps/ and cciigs does not
    # exist yet at that point.
    if(Python3_EXECUTABLE AND TARGET cciigs)
        add_test(NAME test_ir_json
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/libs/libcg/tests/test_ir_json.py
                    --cciigs $<TARGET_FILE:cciigs>)
        set_tests_properties(test_ir_json PROPERTIES
            LABELS "libcg;codegen;regression;ir"
            TIMEOUT 120)
    endif()

    find_package(Python3 COMPONENTS Interpreter QUIET)
    # Ledger INT-19: pass the binaries from THIS build tree explicitly.  The
    # harness previously probed ${CMAKE_SOURCE_DIR}/build/ regardless of where
    # it was configured, so `ctest` in any other build directory measured stale
    # binaries without saying so.  Generator expressions make the dependency
    # exact; the harness treats a given-but-missing path as a hard error.
    # Ledger RT-01: ~S2X/~X2S passed FOZ2X/FOX2Z + format 0 (EXTENDED) where the
    # routine's whole purpose is format 2 (Single), so SANE read 10 bytes from a
    # 4-byte source and wrote 10 into a 4-byte destination.  Ledger LOOPA-01: the
    # check now holds every conversion and ELEMS816 opword to APPLE'S encoding
    # (sane.asm Eight16: format in bits 8-10; elems.asm ELEMSTAB) instead of the
    # `fmt << 5` encoding it was written from, which the real SANE never reads.
    if(Python3_EXECUTABLE)
        add_test(NAME rt_sane_format_codes
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/tools/check_sane_format_codes.py
                    --rt ${CMAKE_SOURCE_DIR}/stdlib/runtime/rt_sane.s)
        set_tests_properties(rt_sane_format_codes PROPERTIES
            LABELS "runtime;stdlib;regression"
            TIMEOUT 60)
    endif()

    # Ledger TST-06, second gap: the two compiler end-to-end suites -- 201 Pascal
    # cases and the C set -- exist in the tree and were NEVER REGISTERED, so a
    # green `ctest` said nothing about either.  They are compile/assemble gates,
    # not value oracles (that is what value_harness is for), but an unregistered
    # test is worth exactly nothing.
    if(Python3_EXECUTABLE AND TARGET pciigs AND TARGET asmiigs)
        add_test(NAME pciigs_e2e
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/pciigs/tests/test_e2e.py
                    --pciigs $<TARGET_FILE:pciigs>
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(pciigs_e2e PROPERTIES
            LABELS "pciigs;codegen;regression"
            TIMEOUT 900)
        # Ledger PC-26.  A unit's .sym is named after the unit, in the output's folder.
        add_test(NAME pciigs_sym_unit_name
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/pciigs/tests/test_sym_unit_name.py
                    --pciigs $<TARGET_FILE:pciigs>)
        set_tests_properties(pciigs_sym_unit_name PROPERTIES
            LABELS "pciigs;regression"
            TIMEOUT 120)
    endif()
    if(Python3_EXECUTABLE AND TARGET cciigs AND TARGET asmiigs)
        add_test(NAME cciigs_e2e
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_e2e.py
                    --cciigs $<TARGET_FILE:cciigs>
                    --asmiigs $<TARGET_FILE:asmiigs>)
        set_tests_properties(cciigs_e2e PROPERTIES
            LABELS "cciigs;codegen;regression"
            TIMEOUT 900)
    endif()

    # Ledger TST-06: the Pascal lane.  Before it, no test anywhere asserted what
    # a Pascal program COMPUTES -- pciigs coverage was entirely "the emitted text
    # contains this instruction" -- and eight severity-1 defects (PC-01..PC-08)
    # were living in that gap.  pciigs and dumpiigs are passed for it: dumpiigs
    # resolves a global's address in the linked image so a case can assert on a
    # named Pascal variable instead of a hard-coded layout.
    if(Python3_EXECUTABLE AND TARGET cciigs AND TARGET asmiigs AND TARGET linkiigs
       AND TARGET pciigs AND TARGET dumpiigs)
        add_test(NAME value_harness
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/tools/value_harness.py
                    --cc   $<TARGET_FILE:cciigs>
                    --pc   $<TARGET_FILE:pciigs>
                    --as   $<TARGET_FILE:asmiigs>
                    --ln   $<TARGET_FILE:linkiigs>
                    --dump $<TARGET_FILE:dumpiigs>
                    --sim  $<TARGET_FILE:sim_runner>)
        set_tests_properties(value_harness PROPERTIES
            LABELS "cciigs;pciigs;codegen;regression;behavioral;value-harness"
            TIMEOUT 900)

        # Ledger LOOPX-19: per-source-line machine profiles.  sim_runner
        # --profile writes a2profile-v1 (the fork's `cov counts` shape) with
        # per-PC CPU-state, access-class and toolbox counters; tools/
        # lineprofile.py joins it to the linked -g sidecar and the cciigs
        # markers.  Exact per-line counts at -O0 and -O2, plus NOP, placement,
        # deleted-row, unplaced and missing-placement negative controls.
        add_test(NAME lineprofile_sim
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/tools/test_lineprofile.py
                    --cc   $<TARGET_FILE:cciigs>
                    --asm  $<TARGET_FILE:asmiigs>
                    --link $<TARGET_FILE:linkiigs>
                    --sim  $<TARGET_FILE:sim_runner>
                    --rt   ${RT_OMF}
                    --root ${CMAKE_SOURCE_DIR})
        set_tests_properties(lineprofile_sim PROPERTIES
            LABELS "cciigs;codegen;behavioral;closed-loop;loopx19;regression"
            TIMEOUT 300)

        # Ledger CG-05: every access to a volatile object is performed at
        # -O0/-O1/-O2.  sim_runner --watch counts the bytes each line reads
        # inside the volatile objects themselves; a non-volatile control
        # must still lose its reload at -O2.
        add_test(NAME cg05_volatile_access
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/tools/test_volatile_access.py
                    --cc   $<TARGET_FILE:cciigs>
                    --asm  $<TARGET_FILE:asmiigs>
                    --link $<TARGET_FILE:linkiigs>
                    --sim  $<TARGET_FILE:sim_runner>
                    --rt   ${RT_OMF}
                    --root ${CMAKE_SOURCE_DIR})
        set_tests_properties(cg05_volatile_access PROPERTIES
            LABELS "cciigs;codegen;behavioral;regression"
            TIMEOUT 300)

        # Ledger CG-03: *(volatile T *)CONST is one long-absolute access per
        # word.  Per-line instruction counts at the ideal, values and write
        # widths exact, and two back-to-back volatile reads stay two (the
        # -O2 redundant-load pass must not merge a numeric long operand).
        add_test(NAME cg03_const_addr
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/tools/test_const_addr.py
                    --cc   $<TARGET_FILE:cciigs>
                    --asm  $<TARGET_FILE:asmiigs>
                    --link $<TARGET_FILE:linkiigs>
                    --sim  $<TARGET_FILE:sim_runner>
                    --rt   ${RT_OMF}
                    --root ${CMAKE_SOURCE_DIR})
        set_tests_properties(cg03_const_addr PROPERTIES
            LABELS "cciigs;codegen;behavioral;loopx19;regression"
            TIMEOUT 300)

        # Ledger CG-04: a store through a local's address is a store to its
        # slot, a load through it a load of it, and a constant index into a
        # local array folds into the slot.  Values exact at -O0/-O1/-O2; no
        # TDC/ADC address build in functions that take no address.
        add_test(NAME cg04_local_store
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/tools/test_local_store.py
                    --cc   $<TARGET_FILE:cciigs>
                    --asm  $<TARGET_FILE:asmiigs>
                    --link $<TARGET_FILE:linkiigs>
                    --sim  $<TARGET_FILE:sim_runner>
                    --rt   ${RT_OMF})
        set_tests_properties(cg04_local_store PROPERTIES
            LABELS "cciigs;codegen;behavioral;regression"
            TIMEOUT 300)

        # Ledger CG-06: a conditional whose arms differ in type yields one
        # value of the conditional's own type.  Values for each arm of
        # several width pairs, a discarded mixed conditional, and SP back at
        # its entry value at STP, at -O0/-O1/-O2.
        add_test(NAME cg06_cond_types
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/tools/test_cond_types.py
                    --cc   $<TARGET_FILE:cciigs>
                    --asm  $<TARGET_FILE:asmiigs>
                    --link $<TARGET_FILE:linkiigs>
                    --sim  $<TARGET_FILE:sim_runner>
                    --rt   ${RT_OMF})
        set_tests_properties(cg06_cond_types PROPERTIES
            LABELS "cciigs;codegen;behavioral;regression"
            TIMEOUT 300)

        # Ledger CG-07: a member reached through a pointer is addressed with
        # an add that carries into the bank (ORCA/C: pc_inc on cgULong).
        # A struct at $01FFFE, every access path, -O0/-O1/-O2.
        add_test(NAME cg07_field_carry
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/tools/test_field_carry.py
                    --cc   $<TARGET_FILE:cciigs>
                    --asm  $<TARGET_FILE:asmiigs>
                    --link $<TARGET_FILE:linkiigs>
                    --sim  $<TARGET_FILE:sim_runner>
                    --rt   ${RT_OMF})
        set_tests_properties(cg07_field_carry PROPERTIES
            LABELS "cciigs;codegen;behavioral;regression"
            TIMEOUT 300)

        # The same per-line profile on the second oracle: GSSquared's
        # `cov counts` over the flat image, joined with the same sidecar.
        # Per-C-line instruction counts must agree with sim_runner exactly;
        # cycles are reported as witnesses.  Skips (77) without the emulator.
        add_test(NAME lineprofile_dual
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/tools/test_lineprofile_dual.py
                    --cc   $<TARGET_FILE:cciigs>
                    --as   $<TARGET_FILE:asmiigs>
                    --ln   $<TARGET_FILE:linkiigs>
                    --sim  $<TARGET_FILE:sim_runner>
                    --rt   ${RT_OMF}
                    --out  ${CMAKE_BINARY_DIR}/lineprofile_dual)
        set_tests_properties(lineprofile_dual PROPERTIES
            LABELS "cciigs;behavioral;closed-loop;gssquared;loopx19"
            SKIP_RETURN_CODE 77 TIMEOUT 600 RUN_SERIAL TRUE)

        # Ledger LOOPX-05: the same battery on a second oracle.  Every eligible
        # case (bank-0 load, no toolbox call) also runs in one GSSquared CTRL
        # session and must agree with sim_runner on every asserted byte, the
        # result window, A/X/Y/SP/P and the instruction count.  Skips (77)
        # without GSSquared; ROSETTA_REQUIRE_GSSQUARED makes that a failure.
        add_test(NAME value_harness_dual
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/tools/value_dual.py
                    --cc   $<TARGET_FILE:cciigs>
                    --pc   $<TARGET_FILE:pciigs>
                    --as   $<TARGET_FILE:asmiigs>
                    --ln   $<TARGET_FILE:linkiigs>
                    --dump $<TARGET_FILE:dumpiigs>
                    --sim  $<TARGET_FILE:sim_runner>
                    --out  ${CMAKE_BINARY_DIR}/value_dual)
        set_tests_properties(value_harness_dual PROPERTIES
            LABELS "cciigs;pciigs;codegen;behavioral;gssquared;value-harness;loopx05"
            SKIP_RETURN_CODE 77 TIMEOUT 1800 RUN_SERIAL TRUE)

        # Ledger LOOPA-01 (closed-loop audit A06): the value harness's `bank`
        # lane models a GS/OS launch, but its SANE is a model.  This is the
        # real loop: a compiled C float program, linked with the shipped crt0
        # and rt.s as an S16, installed as SYSTEM/START on a COPY of the GS/OS
        # Finder disk and booted under a private copy of GSSquared, with the
        # results peeked from guest RAM and a negative control that must fail.
        # Before LOOPA-01 every value read 0.  Declared skip (77) without the
        # emulator or Finder disk; ROSETTA_REQUIRE_GSSQUARED=1 makes it fatal.
        add_test(NAME gsos_float_gssquared
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/differential/gsos_float_gate.py
                    --cciigs   $<TARGET_FILE:cciigs>
                    --asmiigs  $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --diskiigs $<TARGET_FILE:diskiigs>
                    --runtime-dir ${CMAKE_SOURCE_DIR}/stdlib/runtime
                    --include  ${CMAKE_SOURCE_DIR}/apps/cciigs/include
                    --work     ${CMAKE_BINARY_DIR}/gsos_float_gssquared)
        set_tests_properties(gsos_float_gssquared PROPERTIES
            LABELS "runtime;stdlib;behavioral;gssquared"
            SKIP_RETURN_CODE 77 RUN_SERIAL TRUE TIMEOUT 900)

        # Ledger CG-shape-gsos.  The shape fuzz's programs (CG-shape-fuzz),
        # launched by GS/OS under GSSquared in the default (idealized) shape
        # and --shape=mpw; every result word read from the bank $E1 dump must
        # be the oracle's; a negative control must fail.  Declared skip (77)
        # without the emulator or Finder disk.
        add_test(NAME cciigs_shape_gsos
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/scripts/differential/gsos_shape_gate.py
                    --cciigs   $<TARGET_FILE:cciigs>
                    --asmiigs  $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --diskiigs $<TARGET_FILE:diskiigs>
                    --runtime-dir ${CMAKE_SOURCE_DIR}/stdlib/runtime
                    --include  ${CMAKE_SOURCE_DIR}/apps/cciigs/include
                    --work     ${CMAKE_BINARY_DIR}/cciigs_shape_gsos)
        set_tests_properties(cciigs_shape_gsos PROPERTIES
            LABELS "cciigs;codegen;behavioral;gssquared;fuzz"
            SKIP_RETURN_CODE 77 RUN_SERIAL TRUE TIMEOUT 900)

        # Ledger TST-25: every GSSquared launch from the harness is headless
        # (SDL offscreen driver via GssquaredDriver._spawn_env); no emulator run.
        add_test(NAME differential_headless_launch
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/differential/test_headless_launch.py)
        set_tests_properties(differential_headless_launch PROPERTIES
            LABELS "differential;regression")

        # Ledger LOOPX-06 step 1.  LOOP-01 and SIM-10 were gitignored
        # one-time scripts.  These ports build the S16, install it as
        # SYSTEM/START, and boot it.  A spec longer than 511 bytes is
        # refused before launch.  Declared skip (77) without the emulator
        # or the Finder disk.
        add_test(NAME loop01_gsos
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/scripts/differential/gsos_lane/loop01.py
                    --asmiigs  $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --diskiigs $<TARGET_FILE:diskiigs>
                    --work     ${CMAKE_BINARY_DIR}/gsos_lane/loop01)
        add_test(NAME sim10_rom_sane
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/scripts/differential/gsos_lane/sim10.py
                    --asmiigs  $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --diskiigs $<TARGET_FILE:diskiigs>
                    --work     ${CMAKE_BINARY_DIR}/gsos_lane/sim10)
        set_tests_properties(loop01_gsos sim10_rom_sane PROPERTIES
            LABELS "slow;gssquared;runtime;behavioral"
            SKIP_RETURN_CODE 77 RUN_SERIAL TRUE TIMEOUT 1800)

        add_test(NAME gsos_value_batch
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/scripts/differential/gsos_lane/batch.py
                    --cciigs   $<TARGET_FILE:cciigs>
                    --asmiigs  $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --diskiigs $<TARGET_FILE:diskiigs>
                    --include  ${CMAKE_SOURCE_DIR}/apps/cciigs/include
                    --runtime-dir ${CMAKE_SOURCE_DIR}/stdlib/runtime
                    --work     ${CMAKE_BINARY_DIR}/gsos_lane/batch)
        set_tests_properties(gsos_value_batch PROPERTIES
            LABELS "slow;gssquared;runtime;behavioral"
            SKIP_RETURN_CODE 77 RUN_SERIAL TRUE TIMEOUT 1800)

        add_test(NAME gsos_pascal_batch
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/scripts/differential/gsos_lane/pascal_batch.py
                    --pciigs   $<TARGET_FILE:pciigs>
                    --asmiigs  $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --diskiigs $<TARGET_FILE:diskiigs>
                    --runtime-dir ${CMAKE_SOURCE_DIR}/stdlib/runtime
                    --work     ${CMAKE_BINARY_DIR}/gsos_lane/pascal)
        set_tests_properties(gsos_pascal_batch PROPERTIES
            LABELS "slow;gssquared;runtime;behavioral"
            SKIP_RETURN_CODE 77 RUN_SERIAL TRUE TIMEOUT 1800)

        # LOOPA-12 A40 and A48: the real driver against the real fork.
        add_test(NAME driver_live_vocabulary
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I
                    ${CMAKE_SOURCE_DIR}/scripts/differential/gsos_lane/driver_live.py
                    --asmiigs  $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --diskiigs $<TARGET_FILE:diskiigs>
                    --work     ${CMAKE_BINARY_DIR}/gsos_lane/driver_live)
        set_tests_properties(driver_live_vocabulary PROPERTIES
            LABELS "slow;gssquared;runtime;behavioral"
            SKIP_RETURN_CODE 77 RUN_SERIAL TRUE TIMEOUT 1800)
    endif()
endif()

# =============================================================================
# Installation
# =============================================================================

if(MSVC)
    include(InstallRequiredSystemLibraries)
endif()

# Ledger BLD-01.  These two DIRECTORY rules still named the v2 layout
# (`lib65816/include/`, `liblink/include/`) instead of `libs/...`.  Because the
# ROOT install rules run BEFORE every subdirectory's cmake_install.cmake, the
# missing directory aborted the whole install -- so `cmake --install` copied
# four tools and then failed with
#     file INSTALL cannot find ".../rosetta_v3/lib65816/include": File exists.
# leaving every per-app and per-lib rule unreachable.  Four characters were the
# difference between four installed files and a working prefix.
#
# The TARGETS list also named only those four tools.  All thirteen are listed
# now, each guarded so a configure that excluded one (romiigs is Python, and the
# GUI/emulator targets are optional) still installs the rest.
set(_rosetta_install_tools "")
foreach(_t asmiigs linkiigs deasmiigs reziigs cciigs pciigs diskiigs dumpiigs
           fesextract lspiigs runiigs rosetta-cli)
    if(TARGET ${_t})
        list(APPEND _rosetta_install_tools ${_t})
    endif()
endforeach()
install(TARGETS ${_rosetta_install_tools}
    RUNTIME DESTINATION bin
)

install(DIRECTORY libs/lib65816/include/
    DESTINATION include/lib65816
)

install(DIRECTORY libs/liblink/include/
    DESTINATION include/liblink
)

install(DIRECTORY libs/libcg/include/
    DESTINATION include/libcg
)

install(DIRECTORY libs/libdisk/include/
    DESTINATION include/libdisk
)

# Data the tools need at run time.  `rosetta new` reads templates/ from the
# install prefix (ledger CLI-01), the compilers' output needs stdlib/, and
# --equates needs the .equ files.
install(DIRECTORY ${CMAKE_SOURCE_DIR}/templates/
    DESTINATION share/rosetta/templates
)
install(DIRECTORY ${CMAKE_SOURCE_DIR}/stdlib/
    DESTINATION share/rosetta/stdlib
)

# lib65816 tests
add_test(NAME lib65816_opcodes COMMAND test_opcodes)
add_test(NAME lib65816_omf COMMAND test_omf)
add_test(NAME lib65816_symbols COMMAND test_symbols)
add_test(NAME lib65816_cpu_state COMMAND test_cpu_state)

# libcg tests
add_test(NAME libcg COMMAND test_libcg)

# cciigs tests
add_test(NAME cciigs_scanner COMMAND test_scanner)
add_test(NAME cciigs_preproc COMMAND test_preproc)
add_test(NAME cciigs_parser COMMAND test_parser)
add_test(NAME cciigs_codegen COMMAND test_codegen)

# cciigs_e2e is registered in cciigs/CMakeLists.txt (requires Python3)

# asmiigs audit-fix regression gates (registered here so they run under ctest;
# names kept OUTSIDE the asmiigs|liblink|linkiigs golden-count regex group).
#   reloc_segrel        - OMF reloc offsets are segment-data-relative, not the
#                         load-address-biased running PC (nonzero-ORG segments).
#   macro_mexit_nesting - MEXIT / runaway-guard early returns keep the shared
#                         macro nesting depth balanced (no drain-loop desync).
add_test(
    NAME reloc_segrel
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -DDUMPIIGS=$<TARGET_FILE:dumpiigs>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/apps/asmiigs/tests/run_reloc_segrel.cmake
)
add_test(
    NAME macro_mexit_nesting
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DASMIIGS=$<TARGET_FILE:asmiigs>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/apps/asmiigs/tests/run_macro_mexit_nesting.cmake
)

# Differential testing harness (M0.5) — compares rebuilt artifacts
# against shipped baselines.  Skips gracefully when fixtures/emulators
# are absent; hard-fails when registered scenarios produce diffs.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME ctest_coverage_gate
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/scripts/tests/test_ctest_coverage.py)
    set_tests_properties(ctest_coverage_gate PROPERTIES
        LABELS "regression;build" TIMEOUT 30)

    add_test(NAME agent_docs_gate
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/scripts/tests/test_agent_docs_pair.py)
    set_tests_properties(agent_docs_gate PROPERTIES
        LABELS "regression;build" TIMEOUT 30)

    add_test(NAME linkiigs_verify_parse_errors
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_verify_parse_errors.py
                --linkiigs $<TARGET_FILE:linkiigs>)
    set_tests_properties(linkiigs_verify_parse_errors PROPERTIES
        LABELS "linkiigs;regression;validation" TIMEOUT 60)

    add_test(NAME omf_fuzz_exit_codes
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/scripts/tests/test_fuzz_omf_exit_codes.py)
    set_tests_properties(omf_fuzz_exit_codes PROPERTIES
        LABELS "omf;fuzz;regression" TIMEOUT 30)

    add_test(NAME linkiigs_absolute_exports
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_absolute_exports.py
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>)
    set_tests_properties(linkiigs_absolute_exports PROPERTIES
        LABELS "linkiigs;regression;behavioral" TIMEOUT 90)

    add_test(NAME corpus_discovery
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_corpus_discovery.py
                --asmiigs $<TARGET_FILE:asmiigs>)
    set_tests_properties(corpus_discovery PROPERTIES
        LABELS "asmiigs;corpus;regression" TIMEOUT 120)

    add_test(NAME linkiigs_cli_order
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_link_cli_order.py
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>)
    set_tests_properties(linkiigs_cli_order PROPERTIES
        LABELS "linkiigs;cli;regression" TIMEOUT 120)

    add_test(NAME linkiigs_foreign_positional_exports
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_foreign_positional_exports.py
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>)
    set_tests_properties(linkiigs_foreign_positional_exports PROPERTIES
        LABELS "linkiigs;omf;regression;behavioral" TIMEOUT 120)

    # Ledger LNK-19: a foreign $E1 ORG record is a forward displacement.
    add_test(NAME linkiigs_foreign_org_record
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_foreign_org_record.py
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>)
    set_tests_properties(linkiigs_foreign_org_record PROPERTIES
        LABELS "linkiigs;omf;regression;behavioral" TIMEOUT 120)

    add_test(NAME linkiigs_foreign_equate_expressions
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_foreign_equate_expressions.py
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>)
    set_tests_properties(linkiigs_foreign_equate_expressions PROPERTIES
        LABELS "linkiigs;omf;regression;behavioral" TIMEOUT 120)

    add_test(NAME asmiigs_orca_call_interfaces
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_orca_call_interfaces.py
                --asmiigs $<TARGET_FILE:asmiigs>)
    set_tests_properties(asmiigs_orca_call_interfaces PROPERTIES
        LABELS "asmiigs;orca;regression" TIMEOUT 120)

    add_test(NAME asmiigs_listing_final_pass
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_listing_final_pass.py
                $<TARGET_FILE:asmiigs>)
    set_tests_properties(asmiigs_listing_final_pass PROPERTIES
        LABELS "asmiigs;diagnostics;regression" TIMEOUT 90)

    add_test(NAME asmiigs_typed_strings
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_typed_strings.py
                --asmiigs $<TARGET_FILE:asmiigs>)
    set_tests_properties(asmiigs_typed_strings PROPERTIES
        LABELS "asmiigs;orca;regression" TIMEOUT 120)

    add_test(NAME asmiigs_pipe_binding
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_pipe_binding.py
                --asmiigs $<TARGET_FILE:asmiigs>)
    set_tests_properties(asmiigs_pipe_binding PROPERTIES
        LABELS "asmiigs;orca;regression" TIMEOUT 120)

    add_test(NAME asmiigs_macro_pipe_policy
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_pipe_macro_policy.py
                --asmiigs $<TARGET_FILE:asmiigs>)
    set_tests_properties(asmiigs_macro_pipe_policy PROPERTIES
        LABELS "asmiigs;orca;regression" TIMEOUT 120)

    add_test(NAME asmiigs_pipe_dependencies
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_pipe_dependencies.py
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>)
    set_tests_properties(asmiigs_pipe_dependencies PROPERTIES
        LABELS "asmiigs;orca;regression;behavioral" TIMEOUT 120)

    # ASM-178: `|` follows the dialect of the file it is written in (ORCA/APW shift, MPW IIGS OR), per file,
    # macros keep their defining file's dialect; --bind-pipe/--dialect-orca override (docs/reference/ASM_DIALECTS.md)
    add_test(NAME asmiigs_pipe_dialect
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_pipe_dialect.py
                --asmiigs $<TARGET_FILE:asmiigs>)
    set_tests_properties(asmiigs_pipe_dialect PROPERTIES
        LABELS "asmiigs;orca;mpw-compat;regression" TIMEOUT 120)
    # ASM-182/183: ORCA/M 2.0 manual ch.18 constants and expressions per dialect; an unparseable operand is an error
    add_test(NAME asmiigs_dialect_literals
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_dialect_literals.py
                --asmiigs $<TARGET_FILE:asmiigs>)
    set_tests_properties(asmiigs_dialect_literals PROPERTIES
        LABELS "asmiigs;orca;mpw-compat;regression" TIMEOUT 120)

    add_test(NAME linkiigs_cli_numbers
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_cli_numbers.py
                --linkiigs $<TARGET_FILE:linkiigs>)
    set_tests_properties(linkiigs_cli_numbers PROPERTIES
        LABELS "linkiigs;cli;regression" TIMEOUT 120)

    # Queue link-output-contracts follow-through: --rom-size smaller than the
    # linked code returned 0 and wrote a truncated image (silent unless
    # --verbose); a segment placed past the end vanished.  Now refused.
    add_test(NAME linkiigs_rom_size_overflow
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_rom_size.py
                --linkiigs $<TARGET_FILE:linkiigs>)
    set_tests_properties(linkiigs_rom_size_overflow PROPERTIES
        LABELS "linkiigs;rom;fail-loud;regression" TIMEOUT 120)

    # Ledger Appendix B LNK-11.  The segment renumber map held 256 entries, so
    # an INTERSEG naming segment 256+ kept its stale number: "unknown segment"
    # on a valid object, or a silent wrong target in a 256+-segment link.
    add_test(NAME linkiigs_interseg_high_segnum
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_interseg_high_segnum.py
                --linkiigs $<TARGET_FILE:linkiigs>)
    set_tests_properties(linkiigs_interseg_high_segnum PROPERTIES
        LABELS "linkiigs;relocation;regression" TIMEOUT 120)

    add_test(NAME linkiigs_orca_library_dictionary
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_orca_library_dictionary.py
                --linkiigs $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>)
    set_tests_properties(linkiigs_orca_library_dictionary PROPERTIES
        LABELS "linkiigs;orca;regression;behavioral" TIMEOUT 180)

    add_test(NAME cciigs_builtin_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_builtin_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_builtin_values PROPERTIES
        LABELS "cciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)

    add_test(NAME cciigs_scalar_conditions
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_scalar_conditions.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_scalar_conditions PROPERTIES
        LABELS "cciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)

    add_test(NAME cciigs_bool_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_bool_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_bool_values PROPERTIES
        LABELS "cciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)

    add_test(NAME cciigs_memory_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_memory_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_memory_values PROPERTIES
        LABELS "cciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)

    # GSnux's regression list: Linux-shaped C from the kernel differential runs,
    # each case a minimal reproducer of a defect it guards, run to its values.
    add_test(NAME cciigs_gsnux_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_gsnux_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_gsnux_values PROPERTIES
        LABELS "cciigs;codegen;regression;behavioral;value-harness;gsnux" TIMEOUT 600)

    add_test(NAME cciigs_fixed_round_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_fixed_round_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt_fixed.omf)
    set_tests_properties(cciigs_fixed_round_values PROPERTIES
        LABELS "cciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)

    # Burn-down RT-10: -ffixed float/double variables need rt_fixed's storage
    # conversions (~S2X ~X2S ~D2X ~X2D); they must link and keep their values.
    add_test(NAME cciigs_fixed_storage_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_fixed_storage_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt_fixed.omf)
    set_tests_properties(cciigs_fixed_storage_values PROPERTIES
        LABELS "cciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)

    # Burn-down RT-09: a -ffixed Pascal round() reaches rt_fixed's ~Round, which
    # must keep rt.s's contract (args 10, SP +8, a 2-byte integer) and round
    # halfway values away from zero, negatives included.
    add_test(NAME pciigs_fixed_round_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/pciigs/tests/test_fixed_round_values.py
                --pc $<TARGET_FILE:pciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --dump $<TARGET_FILE:dumpiigs>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt_fixed.omf)
    set_tests_properties(pciigs_fixed_round_values PROPERTIES
        LABELS "pciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)

    # rt_fixed.omf is the -ffixed drop-in for rt.omf and a program links ONE
    # runtime object, so it must carry the shared integer/64-bit/string/IO
    # routines as well as its float layer (GSNUX_R0_2026-10-15 section 7).
    add_test(NAME cciigs_fixed_runtime_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_fixed_runtime_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt_fixed.omf)
    set_tests_properties(cciigs_fixed_runtime_values PROPERTIES
        LABELS "cciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)
    add_test(NAME pciigs_fixed_runtime_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/pciigs/tests/test_fixed_runtime_values.py
                --pc $<TARGET_FILE:pciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --dump $<TARGET_FILE:dumpiigs>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt_fixed.omf)
    set_tests_properties(pciigs_fixed_runtime_values PROPERTIES
        LABELS "pciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)
    # Ledger PC-mpw-builtins: BAnd/BOr/BXor/BNot/ORD4 compute their LongInt values.
    add_test(NAME pciigs_mpw_builtins_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/pciigs/tests/test_mpw_builtins_values.py
                --pc $<TARGET_FILE:pciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf
                --dump $<TARGET_FILE:dumpiigs>)
    set_tests_properties(pciigs_mpw_builtins_values PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "pciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)
    # Ledger PC-tool-result: a TOOL function's result comes back through the
    # result space the caller pushes before the arguments.
    add_test(NAME pciigs_tool_result_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/pciigs/tests/test_tool_result_values.py
                --pc $<TARGET_FILE:pciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf
                --dump $<TARGET_FILE:dumpiigs>)
    set_tests_properties(pciigs_tool_result_values PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "pciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)
    # Ledger PC-inline: MPW IIGS Pascal INLINE routines emit their operand
    # bytes at the call (and the peephole keeps code around them).
    add_test(NAME pciigs_inline_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/pciigs/tests/test_inline_values.py
                --pc $<TARGET_FILE:pciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf
                --dump $<TARGET_FILE:dumpiigs>)
    set_tests_properties(pciigs_inline_values PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "pciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)
    # Ledger PC-tool-rec: a TOOL function with a record result of more than two
    # words (IntMath LongDivide's LongDivRec) takes it from its result space.
    add_test(NAME pciigs_tool_record_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/pciigs/tests/test_tool_record_values.py
                --pc $<TARGET_FILE:pciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf
                --dump $<TARGET_FILE:dumpiigs>)
    set_tests_properties(pciigs_tool_record_values PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "pciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)
    # Ledger P-sane-dec: MPW SANE Num2Str/Str2Num in the owned runtime, run
    # against the simulator's B2D and DecStr816 model.
    add_test(NAME pciigs_sane_decimal_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/pciigs/tests/test_sane_decimal_values.py
                --pc $<TARGET_FILE:pciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf
                --dump $<TARGET_FILE:dumpiigs>)
    # Ledger R-savedb: MPW C's SaveDB/RestoreDB (FolderPriv, Logon) in the
    # owned runtime, Apple's behaviour from Teach's MacRez.asm.
    add_test(NAME cciigs_savedb_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_savedb_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_savedb_values PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;runtime;behavioral;value-harness" TIMEOUT 180)
    # Ledger CC-strlen-width: strlen's word result is widened to its declared
    # type (size_t, 4 bytes) wherever it is used; the stack stays balanced.
    add_test(NAME cciigs_strlen_width
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_strlen_width.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_strlen_width PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger R-logon-clib: strncpy, toupper/tolower, c2pstr and p2cstr, the
    # C library routines Logon calls that MPW's CLib supplied.
    add_test(NAME cciigs_logon_clib_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_logon_clib_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_logon_clib_values PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;runtime;behavioral;value-harness" TIMEOUT 180)
    # Ledger CC-kr-typedef: a K&R parameter that reuses a typedef name (Logon's
    # BlinkControl(handle) CtlRecHndl handle;) is the parameter, not the type.
    add_test(NAME cciigs_kr_typedef_param
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_kr_typedef_param.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_kr_typedef_param PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;parser;behavioral;value-harness" TIMEOUT 180)
    # Ledger C-fstspecific: GS/OS FSTSpecific ($2033), FolderPriv's MPW C
    # spelling and ORCA's, lowers to the class-1 dispatch.
    add_test(NAME cciigs_fstspecific
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_fstspecific.py
                $<TARGET_FILE:cciigs>)
    set_tests_properties(cciigs_fstspecific PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;interfaces;regression" TIMEOUT 120)
    # Ledger CC-shape-gsos: --shape=mpw gives a GS/OS call MPW IIGS C's bytes
    # (Apple's FOLDERPRIV) and the _toolErr store; the default shape is unchanged.
    add_test(NAME cciigs_shape_mpw_gsos
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_shape_mpw_gsos.py
                $<TARGET_FILE:cciigs> $<TARGET_FILE:asmiigs>)
    set_tests_properties(cciigs_shape_mpw_gsos PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;regression" TIMEOUT 120)
    # Ledger CG-acc-1: the accumulator generator (gen_acc.c) under --shape=mpw:
    # Apple's FOLDERPRIV prologue/epilogue bytes, direct-page offsets, values.
    add_test(NAME cciigs_acc_frame
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_frame.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_frame PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-3: conditions tested in A and branched on the flags (Apple's
    # FOLDERPRIV idioms), one exit sequence per function, STZ; values.
    add_test(NAME cciigs_acc_branch
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_branch.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_branch PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-4: calls (PEI/PEA/PHA arguments, JSL, PLY per word; Apple's
    # FOLDERPRIV call sites), nested calls, recursion, both generators; values.
    add_test(NAME cciigs_acc_call
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_call.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_call PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-5: long and pointer values in A (low) and X (high), in
    # Apple's FOLDERPRIV idioms; values.
    add_test(NAME cciigs_acc_long
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_long.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_long PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-6: dereference and structure fields through a direct-page
    # pointer (Apple's FOLDERPRIV idioms); the reason a function falls back.
    add_test(NAME cciigs_acc_deref
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_deref.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_deref PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-7: toolbox and GS/OS calls in MPW's form; Apple's malloc
    # ($0803..$086E of FOLDERPRIV) reproduced byte for byte from its source.
    add_test(NAME cciigs_acc_tool
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_tool.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_tool PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness;oracle" TIMEOUT 180)
    # Ledger CG-acc-8: a value carried across a jump (?:), a stored long
    # reused in a test; Apple's OpenFile ($0F5E..$1037) from its source.
    add_test(NAME cciigs_acc_join
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_join.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_join PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness;oracle" TIMEOUT 180)
    # Ledger CG-acc-9: own data far, externs absolute; string addresses; long
    # + long in line; the first 76 instructions of Apple's getPath ($0E40).
    add_test(NAME cciigs_acc_global
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_global.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_global PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness;oracle" TIMEOUT 180)
    # Ledger CG-acc-10: chars as Apple's code has them (a word load masked,
    # SEP #$20 / STA / REP #$20), sign extension, a = b = v keeps A.
    add_test(NAME cciigs_acc_byte
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_byte.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_byte PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-11: calls through a pointer (~CALLIND), ++ and -- (INC dp /
    # DEC dp), an array index scaled as a word.
    add_test(NAME cciigs_acc_indirect
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_indirect.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_indirect PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CC-mpw-memcpy: an undeclared memcpy under --shape=mpw is MPW IIGS C's call.
    add_test(NAME cciigs_mpw_memcpy
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_mpw_memcpy.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_mpw_memcpy PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CC-mpw-falloff: reaching the closing brace under --shape=mpw sets no value.
    add_test(NAME cciigs_mpw_falloff
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_mpw_falloff.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_mpw_falloff PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CC-mpw-loop: MPW IIGS C's loop layout under --shape=mpw, the test after the body.
    add_test(NAME cciigs_mpw_loop
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_mpw_loop.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_mpw_loop PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-bytemask: a char masked within its low 7 bits is not sign-extended.
    add_test(NAME cciigs_acc_bytemask
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_bytemask.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_bytemask PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-bytestore: a value stored into a char does not sign-extend the chars it is made from.
    add_test(NAME cciigs_acc_bytestore
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_bytestore.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_bytestore PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CC-cond-jump: &&, || and ! in a condition jump; they make no 0 or 1 to test again.
    add_test(NAME cciigs_cond_jump
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_cond_jump.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_cond_jump PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-ugt: an unsigned > or <= that branches compares in source order, as MPW IIGS C.
    add_test(NAME cciigs_acc_ugt
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_ugt.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_ugt PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-andtest: a tested & ends with TAY, as MPW IIGS C.
    add_test(NAME cciigs_acc_andtest
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_andtest.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_andtest PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-orpush: a computed right operand of | is held on the stack, as MPW IIGS C.
    add_test(NAME cciigs_acc_orpush
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_orpush.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_orpush PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-mpw-switch: MPW IIGS C's table switch under --shape=mpw, the dispatch after the bodies.
    add_test(NAME cciigs_mpw_switch
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_mpw_switch.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_mpw_switch PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CC-loop-rotate: every shape tests a while or for after its body.
    add_test(NAME cciigs_loop_rotate
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_loop_rotate.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_loop_rotate PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-lines: the accumulator generator writes C source locations; -g changes none of its instructions.
    add_test(NAME cciigs_acc_lines
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_lines.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_lines PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;debug-info" TIMEOUT 180)
    # Ledger CG-acc-fixes: four accumulator-generator miscompiles, volatile functions, CC-assign-value.
    add_test(NAME cciigs_acc_fixes
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_fixes.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_fixes PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-default: the accumulator generator in the default shape; --gen=stack; CC-volatile-record.
    add_test(NAME cciigs_acc_default
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_default.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_default PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-index: an index scaled as a long (a word index's sign first); | & ^ of comparisons.
    add_test(NAME cciigs_acc_index
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_index.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_index PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-bigframe: locals the function only addresses go below the direct page when the frame does not fit.
    add_test(NAME cciigs_acc_bigframe
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_bigframe.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_bigframe PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-pick: cciigs keeps the smaller of the two generators' code for each function (--gen=best).
    add_test(NAME cciigs_acc_pick
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_pick.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_pick PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-far: a __far global long-addressed for every load and store (both generators; __far on a struct, union or enum type).
    add_test(NAME cciigs_acc_far
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_far.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_far PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-near: the idealized shape addresses the unit's own globals absolute; a long global argument is two loads and two pushes.
    add_test(NAME cciigs_acc_near
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_near.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_near PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-frameless: the accumulator generator sets no frame or direct page a function does not use.
    add_test(NAME cciigs_acc_frameless
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_frameless.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_frameless PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-sumglobal: a long sum adds a global operand from where it is.
    add_test(NAME cciigs_acc_sum_global
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_sum_global.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_sum_global PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-asmframe: an asm statement that cannot see the frame does not keep it.
    add_test(NAME cciigs_acc_asm_frameless
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_asm_frameless.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_asm_frameless PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-staleflags: a tested word whose code ends in something else's flags is tested in A.
    add_test(NAME cciigs_acc_staleflags
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_staleflags.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_staleflags PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-shape-fuzz: random C programs under every code shape, against an oracle (200 seeds + regressions).
    add_test(NAME cciigs_shape_fuzz
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_shape_fuzz.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf
                --seeds 200)
    set_tests_properties(cciigs_shape_fuzz PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness;fuzz" TIMEOUT 900)
    # Ledger CG-peep-accdp: the native peephole reads the accumulator generator's direct page.
    add_test(NAME cciigs_peephole_accdp
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_peephole_accdp.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_peephole_accdp PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-ldx: a long global's high word goes straight to X.
    add_test(NAME cciigs_acc_ldx
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_ldx.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_ldx PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-inca: plus or minus 1 or 2 with INC A / DEC A.
    add_test(NAME cciigs_acc_inca
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_inca.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_inca PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-frameply: a one- or two-word frame with PHA / PLY.
    add_test(NAME cciigs_acc_frameply
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_frameply.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_frameply PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-stx: a long stored to a global with STX for the high word.
    add_test(NAME cciigs_acc_stx
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_stx.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_stx PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-sumstore: a stored long sum stores its low word before it makes the high.
    add_test(NAME cciigs_acc_sumstore
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_sumstore.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_sumstore PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Wave 1 32-bit codegen optimizations: inline constant shifts, pow2 udiv/umod, compact const mul.
    add_test(NAME cciigs_acc_wide_opt
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_wide_opt.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_wide_opt PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Wave 3 inline 32-bit comparisons (gen_acc coverage + gen.c inline) and 64-bit optimizations.
    add_test(NAME cciigs_acc_cmp32
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_cmp32.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_cmp32 PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # stdlib sprite blits: reentrant stack frames, long pointers, exact masking.
    add_test(NAME stdlib_blit_masked
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/test_blitmasked.py
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>)
    set_tests_properties(stdlib_blit_masked PROPERTIES
        LABELS "asmiigs;stdlib;graphics;regression;value-harness"
        TIMEOUT 120)

    # Wave 4a: 32-bit constant multiply shift-add inlining and 16x16->32 range analysis.
    add_test(NAME cciigs_w4a_mul32
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_w4a_mul32.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_w4a_mul32 PROPERTIES
        LABELS "cciigs;codegen;behavioral;value-harness;regression" TIMEOUT 180)

    # Wave 4b: 32-bit unsigned divide/mod by constant, fast /10 & /3, and fused ~UDIVMOD32.
    add_test(NAME cciigs_w4b_divmod32
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_w4b_divmod32.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_w4b_divmod32 PROPERTIES
        LABELS "cciigs;codegen;behavioral;value-harness;regression" TIMEOUT 180)

    # Wave 4c: 16-bit mul/div/mod tuning and constant/simple-operand 16-bit shifts.
    add_test(NAME cciigs_w4c_word_shift
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_w4c_word_shift.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_w4c_word_shift PROPERTIES
        LABELS "cciigs;codegen;behavioral;value-harness;regression" TIMEOUT 180)

    # Wave 4d: 64-bit constant shifts, bitwise, add/sub, cmp0, and fast div/mod.
    add_test(NAME cciigs_w4d_quad64
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_w4d_quad64.py
                $<TARGET_FILE:cciigs>
                $<TARGET_FILE:asmiigs>
                $<TARGET_FILE:linkiigs>
                $<TARGET_FILE:sim_runner>
                ${CMAKE_BINARY_DIR}/stdlib/crt0.omf
                ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_w4d_quad64 PROPERTIES
        LABELS "cciigs;codegen;behavioral;value-harness;regression" TIMEOUT 180)

    # Wave 4e: signed 16/32-bit constant div/mod, hot GS/NUX divisors, pow2 fast path, c_num fusion.
    add_test(NAME cciigs_w4e_sdiv_const
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_w4e_sdiv_const.py
                $<TARGET_FILE:cciigs>
                $<TARGET_FILE:asmiigs>
                $<TARGET_FILE:linkiigs>
                $<TARGET_FILE:sim_runner>
                ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_w4e_sdiv_const PROPERTIES
        LABELS "cciigs;codegen;behavioral;value-harness;regression" TIMEOUT 180)
add_test(NAME cciigs_w4f_rt_fast
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_w4f_rt_fast.py
                $<TARGET_FILE:cciigs>
                $<TARGET_FILE:asmiigs>
                $<TARGET_FILE:linkiigs>
                $<TARGET_FILE:sim_runner>
                ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_w4f_rt_fast PROPERTIES
        LABELS "cciigs;codegen;behavioral;value-harness;regression" TIMEOUT 180)


    add_test(NAME cciigs_byte_extract_stack
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_byte_extract_stack.py
                $<TARGET_FILE:cciigs>
                $<TARGET_FILE:asmiigs>
                $<TARGET_FILE:linkiigs>
                $<TARGET_FILE:sim_runner>
                ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_byte_extract_stack PROPERTIES
        LABELS "cciigs;codegen;behavioral;regression" TIMEOUT 60)

    add_test(NAME cciigs_audit_miscompiles
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_audit_miscompiles.py
                $<TARGET_FILE:cciigs>
                $<TARGET_FILE:asmiigs>
                $<TARGET_FILE:linkiigs>
                $<TARGET_FILE:sim_runner>
                ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_audit_miscompiles PROPERTIES
        LABELS "cciigs;codegen;behavioral;regression" TIMEOUT 180)

    add_test(NAME cciigs_inline_const_mul
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_inline_const_mul.py
                $<TARGET_FILE:cciigs>)
    set_tests_properties(cciigs_inline_const_mul PROPERTIES
        LABELS "cciigs;codegen;regression" TIMEOUT 30)

    add_test(NAME cciigs_inline_const_div_size
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_inline_const_div_size.py
                $<TARGET_FILE:cciigs>
                $<TARGET_FILE:asmiigs>
                $<TARGET_FILE:linkiigs>
                $<TARGET_FILE:sim_runner>
                ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_inline_const_div_size PROPERTIES
        LABELS "cciigs;codegen;behavioral;regression" TIMEOUT 60)

    add_test(NAME rt_public_entries
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_rt_public_entries.py)
    set_tests_properties(rt_public_entries PROPERTIES
        LABELS "runtime;audit" TIMEOUT 30)

    # 32-bit divide/remainder helpers must survive an IRQ at every instruction
    # (no scratch at or below S).  Reported by GS/NUX.
    add_test(NAME cciigs_rt_div_irq
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_rt_div_irq.py
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_rt_div_irq PROPERTIES
        LABELS "cciigs;runtime;behavioral;value-harness;regression" TIMEOUT 300)

    # Wave 2 runtime reentrancy, bank-independence (DBR != 0), and 16-bit fast paths.
    add_test(NAME cciigs_rt_reentrant
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_rt_reentrant.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_rt_reentrant PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;runtime;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-sumspill: a long sum spilled to a scratch temp stores its low word first.
    add_test(NAME cciigs_acc_sumspill
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_sumspill.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_sumspill PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CC-voidbuiltin: a discarded call to free or exit pops nothing.
    add_test(NAME cciigs_cc_voidbuiltin
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_cc_voidbuiltin.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_cc_voidbuiltin PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-foldwide: long arithmetic on two constants is a long constant.
    add_test(NAME cciigs_acc_foldwide
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_foldwide.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_foldwide PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-retzero: a char function's closing return 0 is the accumulator generator's.
    add_test(NAME cciigs_acc_retzero
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_retzero.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_retzero PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-longval: two longs compared, as a value, are the accumulator generator's.
    add_test(NAME cciigs_acc_longval
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_longval.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_longval PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-condarith: a comparison's 0 or 1 is an operand of arithmetic.
    add_test(NAME cciigs_acc_condarith
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_condarith.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_condarith PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-mpw-data: MPW IIGS C's data layout (~globals, ~arrays) under --shape=mpw.
    add_test(NAME cciigs_mpw_data_layout
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_mpw_data_layout.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_mpw_data_layout PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-25: an assignment inside an expression.
    add_test(NAME cciigs_acc_midstore
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_midstore.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_midstore PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-24: `?:` inside `?:`.
    add_test(NAME cciigs_acc_nestcond
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_nestcond.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_nestcond PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-23: a comparison used as a value.
    add_test(NAME cciigs_acc_condval
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_condval.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_condval PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-22: a discarded postfix ++/--; ++/-- of a char.
    add_test(NAME cciigs_acc_postinc
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_postinc.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_postinc PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-21: a char argument, pushed as a word.
    add_test(NAME cciigs_acc_chararg
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_chararg.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_chararg PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-20: as many scratch words as a function needs; the callee
    # named in the reason a call is not covered.
    add_test(NAME cciigs_acc_scratch
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_scratch.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_scratch PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-19: pascal functions (the callee removes its arguments) and
    # calls to them.
    add_test(NAME cciigs_acc_pascal
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_pascal.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_pascal PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-18: a sparse switch with the selector in A (CMP #k / BEQ);
    # long logic on an address.
    add_test(NAME cciigs_acc_sparse
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_sparse.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_sparse PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-17: a switch through a jump table, Apple's dispatch.
    add_test(NAME cciigs_acc_switch
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_switch.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_switch PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-16: asm statements pass through the accumulator generator,
    # locals and parameters at their MPW-frame addresses.
    add_test(NAME cciigs_acc_asm
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_asm.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_asm PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-15: inline(code, address) calls under the MPW shape store
    # _toolErr; the accumulator generator covers them.
    add_test(NAME cciigs_acc_inline
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_inline.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_inline PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-14: two longs compared in line; a pointer plus a field
    # offset typed as a word.
    add_test(NAME cciigs_acc_longcmp
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_longcmp.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_longcmp PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-13: multiply, divide, shifts, long and/or/xor (Apple's
    # AND #lo / PHA / TXA / AND #hi / TAX / PLA; LSR A in line).
    add_test(NAME cciigs_acc_arith
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_arith.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_arith PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CG-acc-12: the address of a local (Apple's PEA $0000 / TDC / CLC /
    # ADC #offset / PHA), char results.
    add_test(NAME cciigs_acc_addr
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_acc_addr.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_acc_addr PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;shape;behavioral;value-harness" TIMEOUT 180)
    # Ledger CC-implicit-call: a call to an undeclared function (C89) is a
    # direct call by name; it was a call through a 16-bit variable.
    add_test(NAME cciigs_implicit_call
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_implicit_call.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_implicit_call PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)
    # Ledger CC-builtin-discard: a lowered string/memory built-in called as a
    # statement without a declaration is popped (it leaked its result).
    add_test(NAME cciigs_builtin_discard
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_builtin_discard.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_builtin_discard PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;codegen;regression;behavioral;value-harness" TIMEOUT 180)
    set_tests_properties(pciigs_sane_decimal_values PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "pciigs;runtime;sane;behavioral;value-harness" TIMEOUT 180)

    # A static float/double initializer is compile-time data and must be stored
    # in the float model's storage format (IEEE single/double under SANE, 16.16
    # under -ffixed); the integer constant folder stored `1.5f` as the integer 1.
    add_test(NAME cciigs_static_float_init_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_static_float_init_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_static_float_init_values PROPERTIES
        LABELS "cciigs;codegen;regression;behavioral;value-harness" TIMEOUT 300)
    # GNU keyword spellings (__typeof__, __const, __signed__, __restrict,
    # __volatile__, __inline__, ...), __extension__, and stray semicolons in
    # struct member lists and at file scope: the GSnux census's group A forms,
    # run to their values.
    add_test(NAME cciigs_gnu_spellings_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_gnu_spellings_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_gnu_spellings_values PROPERTIES
        LABELS "cciigs;codegen;regression;behavioral;value-harness;gsnux" TIMEOUT 300)
    # The GNU preprocessor forms the census found behind nearly every kernel
    # unit (group P): keyword-named macros, __COUNTER__, `, ##__VA_ARGS__`,
    # named variadics, __VA_OPT__, __has_attribute/__has_builtin, _Pragma.
    add_test(NAME cciigs_gnu_preprocessor_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_gnu_preprocessor_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_gnu_preprocessor_values PROPERTIES
        LABELS "cciigs;preprocessor;regression;behavioral;value-harness;gsnux" TIMEOUT 600)
    # GNU mode against the ISO/ORCA modes: '\e', sizeof(void), wide enumerators
    # and natural alignment are GNU mode's; the default mode keeps what it always
    # gave, with the diagnostics ISO requires.
    add_test(NAME cciigs_gnu_mode_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_gnu_mode_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_gnu_mode_values PROPERTIES
        LABELS "cciigs;codegen;regression;behavioral;value-harness;gsnux" TIMEOUT 600)
    # "\\p" Pascal strings (ORCA/C Scanner.pas): the length byte, the NUL, the
    # concatenation, the 255 limit; whole-object strings (embedded NUL, sized arrays).
    add_test(NAME cciigs_pstring_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_pstring_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_pstring_values PROPERTIES
        LABELS "cciigs;codegen;regression;behavioral;value-harness" TIMEOUT 600)
    # Integer static initializers from address arithmetic (member offsets,
    # element distances, offsetof's &((T *)0)->m) folded to 0.
    add_test(NAME cciigs_static_offset_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_static_offset_values.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_static_offset_values PROPERTIES
        LABELS "cciigs;codegen;regression;behavioral;value-harness" TIMEOUT 300)
    # The opt-in external-preprocessor mode (--cpp) with a GNU cpp -- the host
    # C compiler when it is GCC or Clang, else only #line is checked -- and
    # #line / line markers.
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        set(CCIIGS_TEST_CPP_ARGS --cpp-tool ${CMAKE_C_COMPILER})
    else()
        set(CCIIGS_TEST_CPP_ARGS)
    endif()
    add_test(NAME cciigs_external_cpp
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_external_cpp.py
                ${CCIIGS_TEST_CPP_ARGS}
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    # The owner's guardrail: an ORCA/C-era unit's default-mode output is locked.
    add_test(NAME cciigs_orca_era_default_mode
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_orca_era_default_mode.py
                --cc $<TARGET_FILE:cciigs>)
    set_tests_properties(cciigs_orca_era_default_mode PROPERTIES
        LABELS "cciigs;regression;compat;orca" TIMEOUT 120)
    set_tests_properties(cciigs_external_cpp PROPERTIES
        LABELS "cciigs;preprocessor;regression;behavioral;value-harness;gsnux" TIMEOUT 300)
    add_test(NAME cciigs_fixed_static_float_init_values
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_static_float_init_values.py
                --fixed
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt_fixed.omf)
    set_tests_properties(cciigs_fixed_static_float_init_values PROPERTIES
        LABELS "cciigs;codegen;regression;behavioral;value-harness" TIMEOUT 300)

    set(_rosetta_package_configs "")
    if(MSVC)
        # Debug CRT is not redistributable. Debug installation is exercised
        # by install_prefix; distributable packages use the release runtimes.
        set(_rosetta_package_configs CONFIGURATIONS Release RelWithDebInfo MinSizeRel)
    endif()
    add_test(NAME release_package
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_package.py
                --build-dir ${CMAKE_BINARY_DIR} --config $<CONFIG>
                --cmake ${CMAKE_COMMAND}
        ${_rosetta_package_configs})
    set_tests_properties(release_package PROPERTIES
        LABELS "build;packaging;regression" TIMEOUT 300)

    # M1a: build testrom artifacts so the differential scenario has
    # something to compare.  Guards on fixture presence so a fresh
    # clone without misc/gstestrom-main/ skips cleanly.
    set(TESTROM_ASM ${CMAKE_SOURCE_DIR}/misc/gstestrom-main/testrom.asm)
    set(TESTROM_FULLROM ${CMAKE_SOURCE_DIR}/misc/gstestrom-main/fullrom2.bin)
    if(EXISTS ${TESTROM_ASM} AND EXISTS ${TESTROM_FULLROM})
        file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/gsos_acceptance/testrom)
        # ASM-FIX-001 Phase 1: --relax-branches tightens the three
        # forward-reference BRAs in testrom, dropping the shipped-vs-
        # rebuilt diff from 410 to 344 bytes.  Enabled here specifically
        # so the M1a scenario measures with the optimizer on (it's still
        # off by default for general asmiigs use pending more corpus
        # validation).
        add_custom_command(
            OUTPUT ${CMAKE_BINARY_DIR}/gsos_acceptance/testrom/testrom_rosetta.omf
            COMMAND $<TARGET_FILE:asmiigs>
                    --relax-branches
                    ${TESTROM_ASM}
                    -o ${CMAKE_BINARY_DIR}/gsos_acceptance/testrom/testrom_rosetta.omf
            DEPENDS asmiigs ${TESTROM_ASM}
            COMMENT "M1a: assembling testrom.asm through Rosetta (--relax-branches)"
        )
        add_custom_command(
            OUTPUT ${CMAKE_BINARY_DIR}/gsos_acceptance/testrom/testrom_rosetta.bin
            COMMAND $<TARGET_FILE:linkiigs>
                    --format binary
                    -o ${CMAKE_BINARY_DIR}/gsos_acceptance/testrom/testrom_rosetta.bin
                    ${CMAKE_BINARY_DIR}/gsos_acceptance/testrom/testrom_rosetta.omf
            DEPENDS linkiigs ${CMAKE_BINARY_DIR}/gsos_acceptance/testrom/testrom_rosetta.omf
            COMMENT "M1a: linking testrom to flat binary"
        )
        # Extract the shipped 2KB region from fullrom2.bin at offset $F800
        add_custom_command(
            OUTPUT ${CMAKE_BINARY_DIR}/gsos_acceptance/testrom/testrom_shipped.bin
            COMMAND ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/scripts/differential/extract_testrom_shipped.py
                    ${TESTROM_FULLROM}
                    ${CMAKE_BINARY_DIR}/gsos_acceptance/testrom/testrom_shipped.bin
            DEPENDS ${TESTROM_FULLROM}
                    ${CMAKE_SOURCE_DIR}/scripts/differential/extract_testrom_shipped.py
            COMMENT "M1a: extracting shipped testrom bytes from fullrom2.bin"
        )
        add_custom_target(m1a_testrom_artifacts ALL
            DEPENDS
                ${CMAKE_BINARY_DIR}/gsos_acceptance/testrom/testrom_rosetta.bin
                ${CMAKE_BINARY_DIR}/gsos_acceptance/testrom/testrom_shipped.bin
        )
    endif()

    add_test(
        NAME differential_harness
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/scripts/differential/run_all.py
    )
    # Ledger INT-10.  This test now drives a real emulator boot when one is
    # present (scenario `gssquared_boot_behavioral`), so it needs a wall-clock
    # bound and a label CI can select on. Missing optional behavioral proof is
    # a declared skip; ROSETTA_REQUIRE_GSSQUARED=1 makes it a failure.
    set_tests_properties(differential_harness PROPERTIES
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        LABELS "differential;behavioral;gssquared"
        SKIP_RETURN_CODE 77
        TIMEOUT 600)

    add_test(
        NAME differential_harness_requires_proofs
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DPYTHON=${Python3_EXECUTABLE}
                -DRUN_ALL=${CMAKE_SOURCE_DIR}/scripts/differential/run_all.py
                -P ${CMAKE_SOURCE_DIR}/scripts/differential/run_require_proofs_check.cmake
    )
    set_tests_properties(differential_harness_requires_proofs PROPERTIES
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

    # LOOP-04: shared 65816 instruction-vector differential (lib65816 vs
    # GSSquared prebuilt libs). Builds both sides; skips (CTest 77) when the
    # reference lane or a C/C++ toolchain is absent. Source headers and selected
    # archives must match. ROSETTA_GSSQUARED_BUILD selects an out-of-tree build.
    add_test(
        NAME lib65816_cpu_differential
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/scripts/differential/run_cpu_differential.py
    )
    set_tests_properties(lib65816_cpu_differential PROPERTIES
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        ENVIRONMENT "ROSETTA_CPU_DIFF_WORKDIR=${CMAKE_BINARY_DIR}/cpu-differential"
        LABELS "differential;lib65816;behavioral;gssquared;loop04"
        TIMEOUT 300
        SKIP_RETURN_CODE 77)

    # LOOPA-09 / LOOPX-01: negative controls for the GSSquared-backed gates
    # (a fake emulator that prints a transcript and runs nothing must FAIL them).
    add_subdirectory(scripts/differential)
endif()

# Ledger BLD-05 / TST-24: the Windows no-dialog regression tests.  They are
# registered last so that the binary list sees every target in the tree.
if(WIN32 AND Python3_Interpreter_FOUND)
    function(rosetta_collect_binary_targets dir)
        get_property(_targets DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
        foreach(_t IN LISTS _targets)
            get_target_property(_type ${_t} TYPE)
            if(_type MATCHES "^(EXECUTABLE|SHARED_LIBRARY|MODULE_LIBRARY)$")
                set_property(GLOBAL APPEND PROPERTY ROSETTA_BINARY_TARGETS ${_t})
            endif()
        endforeach()
        get_property(_subdirs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
        foreach(_d IN LISTS _subdirs)
            rosetta_collect_binary_targets("${_d}")
        endforeach()
    endfunction()
    rosetta_collect_binary_targets("${CMAKE_SOURCE_DIR}")
    get_property(_rosetta_bins GLOBAL PROPERTY ROSETTA_BINARY_TARGETS)
    set(_rosetta_bin_list "")
    foreach(_t IN LISTS _rosetta_bins)
        string(APPEND _rosetta_bin_list "${_t}\t$<TARGET_FILE:${_t}>\n")
    endforeach()
    # One list per configuration.  Multi-config generators (Visual Studio)
    # evaluate file(GENERATE) once per configuration, and $<TARGET_FILE>
    # differs between Debug/ and Release/, so a single file name made CMake
    # fail with "Evaluation file to be written multiple times with different
    # content" (MSVC CI, run 49682970737).  Single-config generators write the
    # one file for CMAKE_BUILD_TYPE.
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/rosetta_binaries_$<CONFIG>.txt"
        CONTENT "${_rosetta_bin_list}")
    add_test(NAME platform_system_dlls_only
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/platform/tests/test_system_dlls.py
                ${CMAKE_BINARY_DIR}/rosetta_binaries_$<CONFIG>.txt)
    add_test(NAME platform_test_launcher
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/platform/tests/test_test_launcher.py
                --build-dir ${CMAKE_BINARY_DIR}
                --launcher $<TARGET_FILE:rosetta_testlaunch>
                --fixture $<TARGET_FILE:rosetta_testlaunch_fixture>)
    set_tests_properties(platform_system_dlls_only platform_test_launcher PROPERTIES
        LABELS "platform;regression" TIMEOUT 300 SKIP_RETURN_CODE 77)
endif()

# Tool tests will be added by subdirectories

rosetta_apply_oracle_machine()

# =============================================================================
# Summary
# =============================================================================

message(STATUS "")
message(STATUS "Rosetta v${PROJECT_VERSION} Configuration:")
message(STATUS "  Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "  C Compiler: ${CMAKE_C_COMPILER_ID}")
message(STATUS "  Install prefix: ${CMAKE_INSTALL_PREFIX}")
message(STATUS "  Oracle machine (gssquared tests may not skip): ${ROSETTA_ORACLE_MACHINE}")
message(STATUS "")
message(STATUS "Components:")
message(STATUS "  lib65816  - Shared 65816 library")
message(STATUS "  liblink   - Linker support library")
message(STATUS "  libcg     - Code generator library")
message(STATUS "  asmiigs   - Cross-assembler")
message(STATUS "  linkiigs  - Linker")
message(STATUS "  deasmiigs - Decompiler")
message(STATUS "  reziigs   - Resource compiler")
message(STATUS "  cciigs    - C89 cross-compiler")
message(STATUS "  pciigs    - Pascal cross-compiler")
message(STATUS "")

# Opus 5.6 audit (v3.0.1): shift result types, char parameters, parser recovery.
if(Python3_Interpreter_FOUND)
    add_test(NAME cciigs_opus_audit
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/cciigs/tests/test_opus_cciigs.py
                --cc $<TARGET_FILE:cciigs>
                --as $<TARGET_FILE:asmiigs>
                --ln $<TARGET_FILE:linkiigs>
                --sim $<TARGET_FILE:sim_runner>
                --rt ${CMAKE_BINARY_DIR}/stdlib/rt.omf)
    set_tests_properties(cciigs_opus_audit PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "cciigs;regression" TIMEOUT 180)
endif()

# Opus 5.6 audit (v3.0.1): --incremental hashes input contents.
if(Python3_Interpreter_FOUND)
    add_test(NAME linkiigs_opus_incremental_content
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/apps/linkiigs/tests/test_opus_incremental.py
                --linkiigs $<TARGET_FILE:linkiigs>
                --asmiigs $<TARGET_FILE:asmiigs>)
    set_tests_properties(linkiigs_opus_incremental_content PROPERTIES
        LABELS "linkiigs;regression" TIMEOUT 120)
endif()

# Rosetta Toolchain v3.0.2 audit regressions (ROS-006..ROS-012 + Opus 5.6).
if(Python3_Interpreter_FOUND)
    add_test(NAME v302_audit_regressions
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_SOURCE_DIR}/scripts/test_v302_audit_regressions.py
                --asmiigs $<TARGET_FILE:asmiigs>
                --linkiigs $<TARGET_FILE:linkiigs>
                --reziigs $<TARGET_FILE:reziigs>
                --diskiigs $<TARGET_FILE:diskiigs>)
    set_tests_properties(v302_audit_regressions PROPERTIES
        LABELS "regression" TIMEOUT 180)
endif()
