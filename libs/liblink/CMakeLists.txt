# liblink - Apple IIgs Linker Library
# Provides linker functionality for linkiigs and other tools
# Standalone library - no external dependencies

cmake_minimum_required(VERSION 3.10)
project(liblink VERSION 1.0.0 LANGUAGES C)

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
set(LIBLINK_SOURCES
    src/liblink.c
    src/archive.c
    src/address.c
    src/relocation.c
    src/expressload.c
    src/tool.c
)

# Public headers
set(LIBLINK_HEADERS
    include/liblink.h
    include/liblink_archive.h
    include/liblink_address.h
    include/liblink_relocation.h
    include/liblink_expressload.h
    include/liblink_tool.h
)

# Create library
add_library(liblink STATIC ${LIBLINK_SOURCES})

# Include directories. S-CODEC: liblink's OMF read decode routes through the
# unified lib65816 record-descriptor table (the single opcode/name source), so
# it now also sees lib65816's public headers + links the core lib.
target_include_directories(liblink
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../lib65816/include>
)
if(TARGET lib65816)
    target_link_libraries(liblink PUBLIC lib65816)
endif()

# Install targets
install(TARGETS liblink
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
)

install(FILES ${LIBLINK_HEADERS}
    DESTINATION include/liblink
)

# Tests
option(BUILD_LIBLINK_TESTS "Build liblink unit tests" ON)
if(BUILD_LIBLINK_TESTS)
    enable_testing()

    # Test sources
    add_executable(test_liblink_archive tests/test_archive.c)
    target_link_libraries(test_liblink_archive liblink)
    add_test(NAME test_archive COMMAND test_liblink_archive)

    add_executable(test_liblink_address tests/test_address.c)
    target_link_libraries(test_liblink_address liblink)
    add_test(NAME test_address COMMAND test_liblink_address)

    add_executable(test_liblink_relocation tests/test_relocation.c)
    target_link_libraries(test_liblink_relocation liblink)
    add_test(NAME test_relocation COMMAND test_liblink_relocation)

    # Regression: reloc-collect read the wrong (never-populated) records[] array,
    # and fits_in_bank had no overflow guard near the top of the address space.
    add_executable(test_liblink_reloc_collect tests/test_reloc_collect.c)
    target_link_libraries(test_liblink_reloc_collect liblink)
    add_test(NAME test_reloc_collect COMMAND test_liblink_reloc_collect)

    add_executable(test_liblink_omf_roundtrip tests/test_omf_roundtrip.c)
    target_link_libraries(test_liblink_omf_roundtrip liblink)
    add_test(NAME test_omf_roundtrip COMMAND test_liblink_omf_roundtrip)

    # R6 regression: writer reserve-vs-emit heap overflow (long entry names).
    add_executable(test_liblink_omf_writer_overflow tests/test_omf_writer_overflow.c)
    target_link_libraries(test_liblink_omf_writer_overflow liblink)
    add_test(NAME test_omf_writer_overflow COMMAND test_liblink_omf_writer_overflow)

    # Pins omf_format.h (single-sourced OMF v2.1 offsets/sizes) so it can't drift.
    add_executable(test_liblink_omf_format tests/test_omf_format.c)
    target_link_libraries(test_liblink_omf_format liblink)
    add_test(NAME test_omf_format COMMAND test_liblink_omf_format)

    # I-HARNESS (Phase-0 instrument): round-trip + foreign-ingest conformance.
    # READ-ONLY w.r.t. corpus (adds no emit/codegen path). The self-leg
    # (read->re-emit->read->structural-equality) is the must-pass part; the
    # foreign-leg reads external ORCA-compatible OMF libraries to light the dark
    # EXPR/SUPER/EQU/LOCAL record paths and reports a $EB/$F7/$F0/$E7/$EF/$E2/$E3
    # reach histogram. WORKING_DIRECTORY points at tests/fixtures so the
    # external *.omf fixtures are found.
    add_executable(test_liblink_omf_conformance tests/test_omf_conformance.c)
    target_link_libraries(test_liblink_omf_conformance liblink)
    # The OMF-conformance *.omf corpus is a local/dev-only fixture set (not shipped
    # publicly); register the test only when that fixture directory is present.
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures)
        add_test(NAME test_omf_conformance
                 COMMAND test_liblink_omf_conformance
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures)
    endif()
endif()
