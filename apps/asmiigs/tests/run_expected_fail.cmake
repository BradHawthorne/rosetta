if(NOT DEFINED ASMIIGS OR NOT DEFINED SOURCE OR NOT DEFINED OUTPUT OR NOT DEFINED REGEX)
    message(FATAL_ERROR "ASMIIGS, SOURCE, OUTPUT, and REGEX must be set")
endif()

# Ledger TST-04.  Delete the output BEFORE the run.  `if(NOT EXISTS ...)` only
# catches a file that was NEVER created; a leftover from a prior run satisfies
# it, and these drivers write into ${CMAKE_BINARY_DIR}, which persists across
# builds.  Measured with a shim tool that exits 0 and writes nothing, over a
# pre-seeded output: the driver reported `bin hex match` and exited 0.
file(REMOVE "${OUTPUT}")

execute_process(
    COMMAND "${ASMIIGS}" "${SOURCE}" -o "${OUTPUT}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE stdout_text
    ERROR_VARIABLE stderr_text
)

set(combined_output "${stdout_text}${stderr_text}")

if(result EQUAL 0)
    message(FATAL_ERROR
        "Expected assembly failure but command succeeded.\n${combined_output}")
endif()

string(REGEX MATCH "${REGEX}" matched_text "${combined_output}")
if(NOT matched_text)
    message(FATAL_ERROR
        "Expected diagnostic not found: ${REGEX}\n${combined_output}")
endif()
