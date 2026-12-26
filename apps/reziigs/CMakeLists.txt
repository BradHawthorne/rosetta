# reziigs - Apple IIgs Resource Compiler
# Part of the Rosetta toolchain

cmake_minimum_required(VERSION 3.15)
project(reziigs C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Source files
set(REZIIGS_SOURCES
    src/main.c
    src/lexer.c
    src/parser.c
    src/types.c
    src/output.c
    src/encoder.c
)

# Include directories
include_directories(
    include
    ${CMAKE_SOURCE_DIR}/platform/include
    ${CMAKE_SOURCE_DIR}/libs/lib65816/include
)

# Create executable
add_executable(reziigs ${REZIIGS_SOURCES})

# Link against lib65816 for OMF output
target_link_libraries(reziigs lib65816)

# Install
install(TARGETS reziigs DESTINATION bin)
install(DIRECTORY includes/ DESTINATION share/rosetta/rez)

# Platform-specific settings
if(WIN32)
    target_compile_definitions(reziigs PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

if(MSVC)
    target_compile_options(reziigs PRIVATE /W4)
else()
    target_compile_options(reziigs PRIVATE -Wall -Wextra)
endif()

# Tests
option(REZIIGS_BUILD_TESTS "Build reziigs tests" ON)

if(REZIIGS_BUILD_TESTS)
    add_executable(test_rez_lexer tests/test_lexer.c)
    target_include_directories(test_rez_lexer PRIVATE
        include
        ${CMAKE_SOURCE_DIR}/platform/include
    )
    if(WIN32)
        target_compile_definitions(test_rez_lexer PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    add_test(NAME test_rez_lexer COMMAND test_rez_lexer)

    add_executable(test_rez_types tests/test_types.c src/types.c)
    target_include_directories(test_rez_types PRIVATE
        include
        ${CMAKE_SOURCE_DIR}/platform/include
    )
    if(WIN32)
        target_compile_definitions(test_rez_types PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    add_test(NAME test_rez_types COMMAND test_rez_types)

    add_executable(test_rez_parser tests/test_parser.c src/parser.c src/lexer.c src/types.c src/encoder.c)
    target_include_directories(test_rez_parser PRIVATE
        include
        src
        ${CMAKE_SOURCE_DIR}/platform/include
    )
    if(WIN32)
        target_compile_definitions(test_rez_parser PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    add_test(NAME test_rez_parser COMMAND test_rez_parser)

    # Typed-template encoder: byte-exact fieldspec emission for the priority
    # chrome types (rMenuItem fixed-13, rWindParam1 fixed-layout) plus
    # the regression guard that untemplated rCustomScheme raw-hex is unchanged.
    add_executable(test_rez_encoder tests/test_encoder.c
        src/parser.c src/lexer.c src/types.c src/encoder.c)
    target_include_directories(test_rez_encoder PRIVATE
        include
        src
        ${CMAKE_SOURCE_DIR}/platform/include
    )
    if(WIN32)
        target_compile_definitions(test_rez_encoder PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    add_test(NAME test_rez_encoder COMMAND test_rez_encoder)

    # Golden-bytes test: pins the IIgs resource-fork output format (resHeader 140
    # + resMap + raw data) so it cannot silently drift back to the Mac-style
    # layout the real Resource Manager rejects.
    # types.c's rez_compile() calls rez_parse() (parser.c), which pulls in the
    # lexer and encoder — link the full internals set (as test_rez_parser does).
    add_executable(test_rez_output tests/test_output.c
        src/output.c src/types.c src/parser.c src/lexer.c src/encoder.c)
    target_include_directories(test_rez_output PRIVATE
        include
        src
        ${CMAKE_SOURCE_DIR}/platform/include
    )
    if(WIN32)
        target_compile_definitions(test_rez_output PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    add_test(NAME test_rez_output COMMAND test_rez_output)

    # Defect-fix regression tests: asserts the RUNTIME VALUES of three fixes —
    # the encodable-template raw fallback must not silently empty a resource,
    # the expression evaluator must honor C precedence incl. shifts, and the
    # lexer must decode string escapes ("\n" -> 0x0A).  Links the full parser
    # internals set (as test_rez_parser / test_rez_encoder do).
    add_executable(test_rez_fixes tests/test_fixes.c
        src/parser.c src/lexer.c src/types.c src/encoder.c)
    target_include_directories(test_rez_fixes PRIVATE
        include
        src
        ${CMAKE_SOURCE_DIR}/platform/include
    )
    if(WIN32)
        target_compile_definitions(test_rez_fixes PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    add_test(NAME test_rez_fixes COMMAND test_rez_fixes)

    # The root list file's find_package(Python3) runs AFTER add_subdirectory, so
    # Python3_EXECUTABLE is EMPTY here -- the trap documented at
    # apps/asmiigs/CMakeLists.txt:716 and CMakeLists.txt:3291.  Without this the
    # add_test below registers a COMMAND with no program and CTest reports
    # BAD_COMMAND / "inappropriate file type or format": a test that cannot run,
    # which is the failure this whole ledger is about.  find_package is
    # idempotent; call it locally.
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND OR Python3_EXECUTABLE)

    # Ledger REZ-01, the four items that were still open: `#ifdef` dropped BOTH
    # arms (the skip had no notion of `#else`, and every `#ifdef` was hardcoded
    # false because `#define` lives in the parser and the skip in the lexer); an
    # embedded NUL truncated every string via `strlen`; `data` and `read` were
    # lexed and then swallowed by the skip-unknown branch, compiling ZERO
    # resources; and a FourCC resource type was truncated to its last two
    # characters.  All four exited 0.
    add_test(NAME rez_preproc_raw
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_preproc_raw.py
    )
    set_tests_properties(rez_preproc_raw PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_if_expr
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_if_expr.py
    )
    set_tests_properties(rez_if_expr PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_define_forms
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_define_forms.py
    )
    set_tests_properties(rez_define_forms PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_adjacent_literals
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_adjacent_literals.py
    )
    set_tests_properties(rez_adjacent_literals PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_reversebytes
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_reversebytes.py
    )
    set_tests_properties(rez_reversebytes PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_types_r_codes
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_types_r_codes.py
    )
    set_tests_properties(rez_types_r_codes PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        LABELS "reziigs;regression")
    add_test(NAME rez_attr_bits
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_attr_bits.py
    )
    set_tests_properties(rez_attr_bits PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_char_field
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_char_field.py
    )
    set_tests_properties(rez_char_field PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    # Ledger REZ-17: wstring is a 2-byte LE count + chars (Apple Installer rDiskNames).
    add_test(NAME rez_wstring
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_wstring.py
    )
    set_tests_properties(rez_wstring PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_type_number
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_type_number.py
    )
    set_tests_properties(rez_type_number PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_data_raw
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_data_raw.py
    )
    set_tests_properties(rez_data_raw PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_dollar_escape
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_dollar_escape.py
    )
    set_tests_properties(rez_dollar_escape PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_string_define
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_string_define.py
    )
    set_tests_properties(rez_string_define PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    # Ledger REZ-19: a comment left open on a #define line ends with the line.
    add_test(NAME rez_define_open_comment
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_define_open_comment.py
    )
    set_tests_properties(rez_define_open_comment PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_macro_fieldspec
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_macro_fieldspec.py
    )
    set_tests_properties(rez_macro_fieldspec PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_optional_group
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_optional_group.py
    )
    set_tests_properties(rez_optional_group PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_newline_escape
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_newline_escape.py
    )
    set_tests_properties(rez_newline_escape PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_array_switch
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_array_switch.py
    )
    set_tests_properties(rez_array_switch PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_include_defines
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_include_defines.py
    )
    set_tests_properties(rez_include_defines PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_read_attrs
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_read_attrs.py
    )
    set_tests_properties(rez_read_attrs PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    # Ledger REZ-18: read/#include take MPW colon paths (Finder main.rez:107).
    add_test(NAME rez_mpw_colon_path
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_mpw_colon_path.py
    )
    set_tests_properties(rez_mpw_colon_path PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    add_test(NAME rez_deferred_expr
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_deferred_expr.py
    )
    set_tests_properties(rez_deferred_expr PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    # Ledger REZ-19: standalone reziigs -d[efine] name[=value] (Apple Rez).
    add_test(NAME rez_cli_define
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_cli_define.py
    )
    set_tests_properties(rez_cli_define PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    # Ledger REZ-20: rFileMemo from the output name and -t/-c (Installer).
    add_test(NAME rez_rfilememo
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rez_rfilememo.py
    )
    set_tests_properties(rez_rfilememo PROPERTIES
        ENVIRONMENT "REZIIGS_BIN=$<TARGET_FILE:reziigs>"
        SKIP_RETURN_CODE 77
        LABELS "reziigs;regression")
    endif()
endif()

# Category-C corpus gate (reference-GS/OS acceptance corpus).
# Tracks how many .r / .rez files in the GS/OS 6.0.1 source tree the
# resource compiler can parse end-to-end standalone.  Ratchet floor
# starts at 30; legitimate improvements raise it.
#
# System-include path wired to apps/reziigs/includes so that corpus
# .r sources can resolve "typesiigs.r" / "TypesIIGS.r".
#
# CORRECTION (2026-08-28 audit, ledger DOC-01): this comment previously described
# that file as "Apple's authoritative IIGS Rez templates ... installed with
# original Apple copyright header". The file actually present is 81 lines headed
# "Part of the Rosetta toolchain", carrying NO Apple copyright header — and it is
# installed. Claiming third-party provenance a file does not carry is the mirror
# image of the problem in validation/references/ (ledger DOC-07), and is worth
# correcting for the same reason: a provenance claim that cannot be checked
# against the artefact is worse than none. If the templates are in fact derived
# from Apple's RInclude set, that needs recording in a NOTICE; if they are
# re-authored, this comment was simply wrong.
# reziigs' include resolver does a case-insensitive fallback to
# match MPW/HFS convention.
#
# Point REZIIGS_CORPUS_DIR at a directory of .r/.rez sources (for
# example an extracted GS/OS 6.0.1 source tree) to enable this gate.
set(REZIIGS_CORPUS_DIR "${CMAKE_SOURCE_DIR}/corpus/rez" CACHE PATH
    "Directory of .r/.rez corpus sources for the reziigs corpus gate")
if(EXISTS "${REZIIGS_CORPUS_DIR}")
    add_test(
        NAME reziigs_corpus_gsos_601
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DTOOL=$<TARGET_FILE:reziigs>
                -DCORPUS_DIR=${REZIIGS_CORPUS_DIR}
                "-DPATTERNS=*.r;*.rez"
                -DINCLUDE_ARG=-I
                "-DEXTRA_INCLUDE_DIRS=${CMAKE_SOURCE_DIR}/apps/reziigs/includes"
                -DCORPUS_MIN_PASS=65
                -DTOOL_LABEL=reziigs
                -P ${CMAKE_SOURCE_DIR}/scripts/run_generic_corpus.cmake
    )
    set_tests_properties(reziigs_corpus_gsos_601 PROPERTIES
        TIMEOUT 600
        LABELS "corpus;category-C"
    )

    # libFuzzer harness — gated on clang.  Build only as a smoke
    # check that the entry point compiles; real fuzz runs happen
    # via apps/reziigs/fuzz/README.md instructions on Linux.  This
    # ensures the harness stays buildable as the parser evolves.
    option(REZIIGS_BUILD_FUZZER "Build libFuzzer harness (clang only)" OFF)
    if(REZIIGS_BUILD_FUZZER AND CMAKE_C_COMPILER_ID MATCHES "Clang")
        # Build a static library of reziigs internals (everything but main.c).
        # encoder.c is required: parser.c calls rez_encode_body /
        # rez_template_add_field / rez_template_free, all defined there.
        add_library(reziigs_lib STATIC
            src/lexer.c src/parser.c src/types.c src/output.c src/encoder.c)
        target_include_directories(reziigs_lib PUBLIC
            include
            ${CMAKE_SOURCE_DIR}/platform/include
            ${CMAKE_SOURCE_DIR}/libs/lib65816/include)

        add_executable(fuzz_rez_parse fuzz/fuzz_rez_parse.c)
        target_link_libraries(fuzz_rez_parse PRIVATE reziigs_lib lib65816)
        target_compile_options(fuzz_rez_parse PRIVATE
            -fsanitize=fuzzer,address -O1 -g)
        target_link_options(fuzz_rez_parse PRIVATE
            -fsanitize=fuzzer,address)
    endif()
endif()
