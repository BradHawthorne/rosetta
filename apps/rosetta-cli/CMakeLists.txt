cmake_minimum_required(VERSION 3.10)

project(rosetta-cli
    VERSION 1.0.0
    DESCRIPTION "Rosetta Unified CLI Wrapper"
    LANGUAGES C
)

add_executable(rosetta src/main.c)

# Set output name to just "rosetta"
set_target_properties(rosetta PROPERTIES
    OUTPUT_NAME "rosetta"
)

install(TARGETS rosetta
    RUNTIME DESTINATION bin
)

# Tests
option(ROSETTA_CLI_BUILD_TESTS "Build rosetta-cli tests" ON)

if(ROSETTA_CLI_BUILD_TESTS)
    add_executable(test_cli tests/test_cli.c)
    target_include_directories(test_cli PRIVATE
        ${CMAKE_SOURCE_DIR}/platform/include
    )
    if(WIN32)
        target_compile_definitions(test_cli PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    add_test(NAME test_cli COMMAND test_cli)
endif()

# Ledger CLI-01.  `rosetta new` scaffolded nothing (mixed-separator paths handed
# to xcopy, which parsed them as switches), accepted a path as a template name,
# and prompted when the destination existed.  Nothing tested `new` at all.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME rosetta_new_scaffold
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_new_scaffold.py
                --rosetta $<TARGET_FILE:rosetta>
                --source-root ${CMAKE_SOURCE_DIR})
    set_tests_properties(rosetta_new_scaffold PROPERTIES
        LABELS "rosetta-cli;regression"
        TIMEOUT 120)

    # Non-ASCII install prefix: template discovery must work without depending
    # on the process ACP (Windows CP1252 cannot round-trip Relocate_<katakana>).
    add_test(NAME rosetta_unicode_prefix
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_unicode_prefix.py
                --rosetta $<TARGET_FILE:rosetta>
                --source-root ${CMAKE_SOURCE_DIR})
    set_tests_properties(rosetta_unicode_prefix PROPERTIES
        LABELS "rosetta-cli;regression;unicode"
        TIMEOUT 120)

    # Ledger CLI-02 / TST-08: templates shipped as a bare main.s with
    # repo-root-relative includes and no build file, and two of them did not
    # assemble even from the repository root.  Scaffolds each into a temp
    # directory and builds it THERE -- building from the repo root would pass
    # with the defect still present.
    if(TARGET asmiigs AND TARGET linkiigs)
        add_test(NAME rosetta_template_build
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_template_build.py
                    --rosetta $<TARGET_FILE:rosetta>
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --source-root ${CMAKE_SOURCE_DIR})
        set_tests_properties(rosetta_template_build PROPERTIES
            LABELS "rosetta-cli;templates;regression"
            TIMEOUT 300)
    endif()
endif()
