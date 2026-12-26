cmake_minimum_required(VERSION 3.10)

project(lib65816
    VERSION 2.0.0
    DESCRIPTION "Shared 65816 CPU Library for Project Rosetta"
    LANGUAGES C
)

# =============================================================================
# Library Sources
# =============================================================================

set(LIB65816_SOURCES
    src/lib65816.c      # Library initialization and core functions
    src/opcodes.c       # 65816 opcode tables and encoding/decoding
    src/omf.c           # OMF v2.1 reading and writing
    src/omf_records.c   # S-CODEC unified record-descriptor table + symmetry assert
    src/symbols.c       # Symbol table management
    src/util.c          # Common utilities (endian, strings, errors)
    src/cpu_state.c     # CPU state tracking (M/X flags)
    src/sim.c           # Simulator core
    src/sim_mem.c       # Simulator memory management
)

set(LIB65816_HEADERS
    include/lib65816.h          # Main public API
    include/lib65816_opcodes.h  # Opcode definitions
    include/lib65816_omf.h      # OMF format definitions
    include/lib65816_omf_records.h # S-CODEC record-descriptor table
    include/lib65816_symbols.h  # Symbol table API
    include/lib65816_util.h     # Utility functions
    include/lib65816_cpu.h      # CPU state tracking
    include/lib65816_sim.h      # Simulator API
)

# =============================================================================
# Build Library
# =============================================================================

# Static library (default)
add_library(lib65816 STATIC ${LIB65816_SOURCES})

# The simulator's SANE model uses long-double math functions. Consumers of
# this static archive must link the math library on Unix hosts as well.
if(UNIX)
    target_link_libraries(lib65816 PUBLIC m)
endif()

target_include_directories(lib65816
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_SOURCE_DIR}/platform/include  # For rosetta_version.h
        ${CMAKE_CURRENT_SOURCE_DIR}/../../platform/include  # For platform_compat.h
)

# Set output name without "lib" prefix duplication
set_target_properties(lib65816 PROPERTIES
    OUTPUT_NAME "65816"
    VERSION ${PROJECT_VERSION}
)

if(MSVC)
    target_compile_definitions(lib65816 PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# =============================================================================
# Optional: Shared Library Build
# =============================================================================

option(LIB65816_BUILD_SHARED "Build shared library" OFF)

if(LIB65816_BUILD_SHARED)
    add_library(lib65816_shared SHARED ${LIB65816_SOURCES})
    if(UNIX)
        target_link_libraries(lib65816_shared PRIVATE m)
    endif()
    target_include_directories(lib65816_shared
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:include>
        PRIVATE
            ${CMAKE_SOURCE_DIR}/platform/include
    )
    set_target_properties(lib65816_shared PROPERTIES
        OUTPUT_NAME "65816"
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
    )
    if(MSVC)
        target_compile_definitions(lib65816_shared PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
endif()

# =============================================================================
# Tests
# =============================================================================

option(LIB65816_BUILD_TESTS "Build tests" ON)

if(LIB65816_BUILD_TESTS)
    foreach(TEST_NAME
            test_opcodes
            test_omf
            test_omf_records
            test_super_reloc_overflow
            test_omf_reader_hardening
            test_omf_entry_overread
            test_omf_interseg_file
            test_omf_super_file_seg
            test_expr_eval
            test_expr_reader_teeth
            test_faillout
            test_symbols
            test_util
            test_sim
            test_sim_32
            test_cycles
            test_cpu_state
            test_exec_harness
            test_sim_conformance
            test_sim_fidelity)
        add_executable(${TEST_NAME} tests/${TEST_NAME}.c)
        target_link_libraries(${TEST_NAME} PRIVATE lib65816)
        add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
    endforeach()

    # OMF bridge test is registered at the top-level CMakeLists.txt,
    # AFTER the asmiigs target is declared.  See: CMakeLists.txt near
    # the runtime_lib custom command.  Splitting the declaration keeps
    # the dependency ordering correct without requiring
    # add_subdirectory re-ordering.
endif()

# =============================================================================
# Installation
# =============================================================================

install(TARGETS lib65816
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
)

install(FILES ${LIB65816_HEADERS}
    DESTINATION include/lib65816
)
