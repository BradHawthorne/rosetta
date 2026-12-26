cmake_minimum_required(VERSION 3.10)

if(NOT DEFINED ASMIIGS OR NOT DEFINED SOURCE OR NOT DEFINED OUTPUT OR NOT DEFINED DEBUG)
    message(FATAL_ERROR "ASMIIGS, SOURCE, OUTPUT, and DEBUG must be defined")
endif()

# Ledger TST-04.  Delete the output BEFORE the run.  `if(NOT EXISTS ...)` only
# catches a file that was NEVER created; a leftover from a prior run satisfies
# it, and these drivers write into ${CMAKE_BINARY_DIR}, which persists across
# builds.  Measured with a shim tool that exits 0 and writes nothing, over a
# pre-seeded output: the driver reported `bin hex match` and exited 0.
file(REMOVE "${OUTPUT}")

execute_process(
    COMMAND "${ASMIIGS}" -g --debug-file "${DEBUG}" "${SOURCE}" -o "${OUTPUT}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE stdout
    ERROR_VARIABLE stderr
)

if(NOT result EQUAL 0)
    message(FATAL_ERROR "asmiigs failed (${result})\nSTDOUT:\n${stdout}\nSTDERR:\n${stderr}")
endif()

if(NOT EXISTS "${DEBUG}")
    message(FATAL_ERROR "Expected debug sidecar was not created: ${DEBUG}")
endif()

file(READ "${DEBUG}" debug_text)

set(required_patterns
    "\\.debug_files"
    "\\.debug_lines"
    "\\.debug_symbols"
    "file 0 \".*debug_sidecar_basic\\.s\""
    "segment \"Main\" num [0-9]+"
    "symbol \"value\" type EQU addr \\$001234 file 0 line 2"
    # ASM-FIX-003: plain (non-@/_/.) labels are now scoped per-segment (ORCA/MPW
    # PROC-local model), so the internal label `start` is stored `_s<seg>_start`.
    # The mangled name is the correct UNAMBIGUOUS debug symbol (two PROCs may each
    # define `start`).  ENTRY-declared names stay global/unscoped.
    "symbol \"_s[0-9]+_start\" type LABEL segment \"Main\" segnum [0-9]+ addr \\$000000 file 0 line 3"
)

foreach(pattern IN LISTS required_patterns)
    if(NOT debug_text MATCHES "${pattern}")
        message(FATAL_ERROR "Missing expected debug pattern: ${pattern}\n--- DEBUG ---\n${debug_text}")
    endif()
endforeach()
