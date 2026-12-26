cmake_minimum_required(VERSION 3.10)

if(NOT DEFINED ASMIIGS OR NOT DEFINED LINKIIGS OR
   NOT DEFINED SOURCE OR NOT DEFINED OBJECT OR
   NOT DEFINED OBJECT_DEBUG OR NOT DEFINED OUTPUT OR
   NOT DEFINED FINAL_DEBUG)
    message(FATAL_ERROR "ASMIIGS, LINKIIGS, SOURCE, OBJECT, OBJECT_DEBUG, OUTPUT, and FINAL_DEBUG must be defined")
endif()

execute_process(
    COMMAND "${ASMIIGS}" -g --debug-file "${OBJECT_DEBUG}" "${SOURCE}" -o "${OBJECT}"
    RESULT_VARIABLE asm_result
    OUTPUT_VARIABLE asm_stdout
    ERROR_VARIABLE asm_stderr
)

if(NOT asm_result EQUAL 0)
    message(FATAL_ERROR "asmiigs failed (${asm_result})\nSTDOUT:\n${asm_stdout}\nSTDERR:\n${asm_stderr}")
endif()

set(link_cmd
    "${LINKIIGS}"
    -g
    --debug-file "${FINAL_DEBUG}"
    --format binary
    --base 0x2000
    -o "${OUTPUT}"
)

if(DEFINED DEBUG_INPUT_MAP AND NOT DEBUG_INPUT_MAP STREQUAL "")
    list(APPEND link_cmd --debug-input "${DEBUG_INPUT_MAP}")
endif()

list(APPEND link_cmd "${OBJECT}")

execute_process(
    COMMAND ${link_cmd}
    RESULT_VARIABLE link_result
    OUTPUT_VARIABLE link_stdout
    ERROR_VARIABLE link_stderr
)

if(NOT link_result EQUAL 0)
    message(FATAL_ERROR "linkiigs failed (${link_result})\nSTDOUT:\n${link_stdout}\nSTDERR:\n${link_stderr}")
endif()

if(NOT EXISTS "${FINAL_DEBUG}")
    message(FATAL_ERROR "Expected linked debug sidecar was not created: ${FINAL_DEBUG}")
endif()

file(READ "${FINAL_DEBUG}" debug_text)

set(required_patterns
    "\\.debug_files"
    "\\.debug_lines"
    "\\.debug_symbols"
    "\\.debug_segments"
    "segment 1 \"[^\"]*\" org \\$002000 length "
    "segment \"[^\"]*\" num 1\n  addr \\$000000 file 0 line 3 column 1 stmt"
    "symbol \"_s[0-9]+_start\" type LABEL addr \\$002000 file 0 line 3"
    "symbol \"value\" type EQU addr \\$001234 file 0 line 2"
)

foreach(pattern IN LISTS required_patterns)
    if(NOT debug_text MATCHES "${pattern}")
        message(FATAL_ERROR "Missing expected linked debug pattern: ${pattern}\n--- DEBUG ---\n${debug_text}")
    endif()
endforeach()
