cmake_minimum_required(VERSION 3.10)

project(dumpiigs
    VERSION 1.0.0
    DESCRIPTION "Record-level OMF object dumper for Apple IIgs (I-DUMPOBJ)"
    LANGUAGES C
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

# -----------------------------------------------------------------------------
# Core dump library (shared between the executable and the test)
# -----------------------------------------------------------------------------
add_library(dumpiigs_lib STATIC src/dump.c)

target_include_directories(dumpiigs_lib
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/liblink/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/lib65816/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../../platform/include
)

# Decode through the SAME S-CODEC table the linker uses (single-decoder
# discipline): omf_record_name lives in lib65816; the raw read helpers + OMF
# offsets live in liblink.
target_link_libraries(dumpiigs_lib PUBLIC liblink lib65816)

# -----------------------------------------------------------------------------
# Executable
# -----------------------------------------------------------------------------
add_executable(dumpiigs src/main.c)
target_link_libraries(dumpiigs PRIVATE dumpiigs_lib)

install(TARGETS dumpiigs RUNTIME DESTINATION bin)

# -----------------------------------------------------------------------------
# Tests (registered OUTSIDE the asmiigs|liblink|linkiigs regex group so the
# 35/35 count is preserved — these match neither prefix).
# -----------------------------------------------------------------------------
option(DUMPIIGS_BUILD_TESTS "Build dumpiigs tests" ON)

if(DUMPIIGS_BUILD_TESTS)
    enable_testing()

    add_executable(test_omf_entry_contract tests/test_omf_entry_contract.c)
    target_link_libraries(test_omf_entry_contract PRIVATE dumpiigs_lib)
    add_test(NAME omf_entry_contract COMMAND test_omf_entry_contract)
    set_tests_properties(omf_entry_contract PROPERTIES LABELS "omf;regression" TIMEOUT 60)

    add_executable(test_dumpiigs_histogram tests/test_dumpiigs_histogram.c)
    target_link_libraries(test_dumpiigs_histogram PRIVATE dumpiigs_lib)
    target_include_directories(test_dumpiigs_histogram
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/include
            ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/liblink/include
    )
    if(MSVC)
        target_compile_definitions(test_dumpiigs_histogram PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()

    # The vendored foreign ORCA fixtures (real ORCA objects) demonstrate
    # record-level decode of genuine third-party OMF.
    add_test(
        NAME dumpiigs_histogram
        COMMAND test_dumpiigs_histogram
                ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/liblink/tests/fixtures
    )

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME dumpiigs_positional_symbols
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_positional_symbols.py
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(dumpiigs_positional_symbols PROPERTIES
            LABELS "dumpiigs;omf;regression" TIMEOUT 60)
        # ROS-3: every SUPER site listed (text and JSON) and each record
        # labelled with its OMF 2.1 subtype (RELOC2/RELOC3/INTERSEGn).
        add_test(NAME dumpiigs_super_sites
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_super_sites.py
                    --dumpiigs $<TARGET_FILE:dumpiigs>
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(dumpiigs_super_sites PROPERTIES
            LABELS "dumpiigs;omf;regression" TIMEOUT 60)
    endif()
endif()
