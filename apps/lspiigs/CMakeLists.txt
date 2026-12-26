cmake_minimum_required(VERSION 3.10)

project(lspiigs
    VERSION 0.1.0
    DESCRIPTION "Language Server for Rosetta"
    LANGUAGES C
)

set(LSP_SOURCES
    src/main.c
    src/jsonrpc.c
    src/transport.c
    src/document.c
    src/doc_manager.c
    src/lsp_state.c
    src/workspace.c
    src/analysis.c
    src/text_utils.c
    src/handlers/initialize.c
    src/handlers/text_document.c
    src/handlers/completion.c
    src/handlers/hover.c
    src/handlers/definition.c
    src/handlers/symbols.c
    src/handlers/workspace_symbols.c
    src/handlers/formatting.c
    src/handlers/semantic_tokens.c
    ../asmiigs/src/parser.c
    # Ledger ASM-24: parser.c's `is_directive` defers to the dispatch table's
    # name list, which lives here so the language server does not have to link
    # the whole directive handler tree to answer "is this word a directive".
    ../asmiigs/src/directive_table.c
)

add_executable(lspiigs ${LSP_SOURCES})

target_include_directories(lspiigs
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
        ${CMAKE_SOURCE_DIR}/apps/asmiigs/include
)

# Link against lib65816 for symbol parsing capabilities
target_link_libraries(lspiigs PRIVATE lib65816)

if(MSVC)
    target_compile_definitions(lspiigs PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

install(TARGETS lspiigs
    RUNTIME DESTINATION bin
)

add_executable(test_lsp_jsonrpc
    tests/test_jsonrpc.c
    src/jsonrpc.c
)
target_include_directories(test_lsp_jsonrpc
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)
add_test(NAME lsp_jsonrpc COMMAND test_lsp_jsonrpc)

add_executable(test_lsp_transport
    tests/test_transport.c
    src/jsonrpc.c
    src/transport.c
)
target_include_directories(test_lsp_transport
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)
add_test(NAME lsp_transport COMMAND test_lsp_transport)

add_executable(test_lsp_fuzz
    tests/test_fuzz.c
    src/jsonrpc.c
)
target_include_directories(test_lsp_fuzz
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)
add_test(NAME lsp_fuzz COMMAND test_lsp_fuzz)

add_executable(test_lsp_workspace
    tests/test_workspace.c
    src/jsonrpc.c
    src/workspace.c
)
target_include_directories(test_lsp_workspace
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)
add_test(NAME lsp_workspace COMMAND test_lsp_workspace)

add_executable(test_lsp_analysis
    tests/test_analysis.c
    src/analysis.c
    src/document.c
    ../asmiigs/src/parser.c
    # Ledger ASM-24: parser.c's `is_directive` defers to the dispatch table's
    # name list, which lives here so the language server does not have to link
    # the whole directive handler tree to answer "is this word a directive".
    ../asmiigs/src/directive_table.c
)
target_include_directories(test_lsp_analysis
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/platform/include
        ${CMAKE_SOURCE_DIR}/apps/asmiigs/include
)
target_link_libraries(test_lsp_analysis PRIVATE lib65816)
if(MSVC)
    target_compile_definitions(test_lsp_analysis PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME lsp_analysis COMMAND test_lsp_analysis)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME lsp_integration
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_integration.py
            $<TARGET_FILE:lspiigs> --timeout 12
    )
    set_tests_properties(lsp_integration PROPERTIES TIMEOUT 20)

    # Ledger LSP-01 / TST-07.  On Windows the CRT expanded the LF inside this
    # transport's CRLF, so every response header went out as CR CR LF CR CR LF
    # and the protocol's four-byte separator never appeared.  Neither existing
    # harness could see it: test_integration.py splits on newlines and
    # strips a trailing CR; test_transport.c writes to a tmpfile, not stdout.
    # This one reads the raw stdout of a real child process.
    add_test(NAME lsp_framing
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_framing.py
            --lspiigs $<TARGET_FILE:lspiigs>
    )
    set_tests_properties(lsp_framing PROPERTIES
        LABELS "lspiigs;transport;regression"
        TIMEOUT 60)

    # Ledger LSP-02.  The JSON token pool was a fixed 1024 entries, so a real
    # editor's initialize (tens of KB) was rejected; and the addressing-mode
    # retry ladder tried only DIRECT_PAGE after ABSOLUTE, so every relative
    # branch was reported as an invalid addressing mode.
    add_test(NAME lsp_capabilities
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_capabilities.py
            --lspiigs $<TARGET_FILE:lspiigs>
    )
    set_tests_properties(lsp_capabilities PROPERTIES
        LABELS "lspiigs;analysis;regression"
        TIMEOUT 120)
    # Ledger LSP-04 / LSP-03.  `lsp_read_message()` returned NULL for both a clean
    # EOF and a malformed message, and main() broke out of its loop on NULL -- so a
    # negative, saturating, missing or over-cap Content-Length each killed the
    # server with exit 0, no error response and no resynchronisation.  Each case
    # sends the malformed message FIRST and a well-formed initialize SECOND; the
    # assertion is that the second one is answered.
    add_test(NAME lsp_malformed_framing
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_malformed_framing.py
                --lspiigs $<TARGET_FILE:lspiigs>)
    set_tests_properties(lsp_malformed_framing PROPERTIES
        LABELS "lspiigs;transport;regression"
        TIMEOUT 120)

    # Ledger LSP-05, the three server contracts that were stated and not kept.
    # `hover` printed `Value: $0000 (0)` for EVERY equate because analysis.c
    # stored a hard-coded zero and hover.c printed it as fact; `didClose` never
    # published an empty diagnostics array, so errors from a closed file stayed
    # on screen for the session; and `LSPIIGS_SYNC` was read and then overwritten
    # by the client's requested change kind, so the override could not override.
    # Each is asserted in BOTH directions -- a real value where one is known, a
    # quoted operand where it is not; diagnostics present then cleared; the env
    # var winning, and an unrecognised value correctly deferring to the client.
    add_test(NAME lsp_server_contracts
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_server_contracts.py
                --lspiigs $<TARGET_FILE:lspiigs>)
    set_tests_properties(lsp_server_contracts PROPERTIES
        LABELS "lspiigs;protocol;regression"
        SKIP_RETURN_CODE 77
        TIMEOUT 180)

# Ledger LSP-05.  The analyser only ever saw the open buffer, so every file
# using stdlib/include/*.equ got an `Undefined symbol` hint on every hardware
# equate -- which trains the reader to ignore the problem list where the real
# diagnostics live.  INCLUDE/COPY/PUT/USE are now resolved and their symbols
# merged, recursively.  Asserts both directions plus the missing-include case.
add_test(NAME lsp_include_symbols
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_include_symbols.py
            --lspiigs $<TARGET_FILE:lspiigs>
)
set_tests_properties(lsp_include_symbols PROPERTIES
    SKIP_RETURN_CODE 77
    LABELS "lsp;regression")

    # Ledger LSP-04, second half.  The line index recorded WHERE each line
    # started and threw away HOW it ended, so `lsp_doc_to_string` rejoined with
    # LF and `formatting` -- which returns a WHOLE-DOCUMENT edit -- rewrote every
    # line ending in a CRLF file.  A CRLF and an LF document are asserted side by
    # side, because "always emit CRLF" would satisfy half the fix and be just as
    # wrong; the edit-position assertions guard the other half, since emitting
    # CRLF while still counting one byte per terminator would misplace every edit.
    add_test(NAME lsp_crlf_document
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_crlf_document.py
                --lspiigs $<TARGET_FILE:lspiigs>)
    set_tests_properties(lsp_crlf_document PROPERTIES
        LABELS "lspiigs;protocol;regression"
        SKIP_RETURN_CODE 77
        TIMEOUT 180)

endif()
