# libcg - Rosetta Code Generator Library
# Shared backend for cciigs (C) and pciigs (Pascal) compilers
# Accepts p-code IR and generates 65816 assembly text for asmiigs

cmake_minimum_required(VERSION 3.10)
project(libcg VERSION 0.1.0 LANGUAGES C)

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

# Library sources
set(LIBCG_SOURCES
    src/ir.c
    src/gen.c
    src/gen_acc.c
    src/emit_asm.c
    src/optimize.c
    src/peephole.c
    src/dag.c
    src/ssa.c
    # C-CCITOOLBOX Phase 0: the C-SIGDB lookup TU (the ONE place that pulls in
    # the static sigdb_gen.h tables) so cciigs/libcg can resolve toolbox call
    # numbers + ABI kinds at lowering time, exactly as the asm-side _TOOL does.
    # asmiigs compiles its OWN copy of this file and does NOT link libcg, so
    # there is no double-definition.  The sigdb_gen.h arrays are file-local
    # `static`, so this TU is the sole owner of the table here too.
    ${CMAKE_SOURCE_DIR}/apps/asmiigs/src/sigdb.c
)

# Public headers
set(LIBCG_HEADERS
    include/libcg.h
    include/libcg_types.h
    include/libcg_ir.h
    include/libcg_codegen.h
    include/libcg_emit.h
)

# Create static library
add_library(libcg STATIC ${LIBCG_SOURCES})

# Include directories
target_include_directories(libcg
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
        # C-CCITOOLBOX Phase 0: sigdb.h / sigdb_gen.h live under asmiigs/include.
        # PUBLIC so cciigs (which consumes the lookup surface in sema.c) sees them.
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/apps/asmiigs/include>
    PRIVATE
        ${CMAKE_SOURCE_DIR}/platform/include
)

# Tests
option(BUILD_LIBCG_TESTS "Build libcg unit tests" ON)
if(BUILD_LIBCG_TESTS)
    enable_testing()

    add_executable(test_libcg tests/test_libcg.c)
    target_link_libraries(test_libcg libcg)
    add_test(NAME test_libcg COMMAND test_libcg)
endif()

# Ledger INT-06: test_ir_json is registered at the TOP-LEVEL CMakeLists.txt,
# AFTER the cciigs target exists.  libs/ is added before apps/, so an
# if(TARGET cciigs) here is simply false and the test silently does not
# register -- which is exactly the class of defect TST-01..TST-04 record.
# Same split, and same reason, as lib65816's test_exec_omf_bridge.

# Installation
install(TARGETS libcg
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
)

install(FILES ${LIBCG_HEADERS}
    DESTINATION include/libcg
)
