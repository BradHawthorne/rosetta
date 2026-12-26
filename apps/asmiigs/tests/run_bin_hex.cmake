# Assemble SOURCE to a flat binary and compare to EXPECTED_HEX (lowercase).
# Required: ASMIIGS, SOURCE, OUT_BIN, EXPECTED_HEX
# Optional: EXTRA_ARGS (semicolon-separated list, e.g. --format;bin;--cpu;65C02)

if(NOT DEFINED ASMIIGS OR NOT DEFINED SOURCE OR NOT DEFINED OUT_BIN OR NOT DEFINED EXPECTED_HEX)
    message(FATAL_ERROR "ASMIIGS, SOURCE, OUT_BIN, EXPECTED_HEX must be set")
endif()

if(NOT EXISTS "${SOURCE}")
    message(FATAL_ERROR "source missing: ${SOURCE}")
endif()

set(CMD "${ASMIIGS}" "${SOURCE}" -o "${OUT_BIN}")
if(DEFINED EXTRA_ARGS)
    foreach(A ${EXTRA_ARGS})
        list(APPEND CMD "${A}")
    endforeach()
endif()

# Ledger TST-04.  Delete the output BEFORE the run.  `if(NOT EXISTS ...)` only
# catches a file that was NEVER created; a leftover from a prior run satisfies
# it, and these drivers write into ${CMAKE_BINARY_DIR}, which persists across
# builds.  Measured with a shim tool that exits 0 and writes nothing, over a
# pre-seeded output: the driver reported `bin hex match` and exited 0.
file(REMOVE "${OUT_BIN}")

execute_process(
    COMMAND ${CMD}
    RESULT_VARIABLE rc
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
    TIMEOUT 60
)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "asmiigs exit ${rc}\n${out}${err}")
endif()
if(NOT EXISTS "${OUT_BIN}")
    message(FATAL_ERROR "no binary written: ${OUT_BIN}")
endif()

file(READ "${OUT_BIN}" actual HEX)
string(TOLOWER "${actual}" actual)
string(TOLOWER "${EXPECTED_HEX}" expected)
if(NOT actual STREQUAL expected)
    message(FATAL_ERROR "binary mismatch: expected ${expected}, got ${actual}")
endif()
message(STATUS "bin hex match: ${expected}")
