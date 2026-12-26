# Smoke test: assemble SOURCE through asmiigs and assert
#   (a) exit code is 0
#   (b) no errors in output
#   (c) warning count is within WARN_BUDGET
#   (d) output OMF size is within SIZE_BUDGET bytes (0 = don't check)
#
# This catches two kinds of regressions on known-good modules:
#   - New errors would indicate a real assembly breakage.
#   - Warning/size growth indicates pessimization regression.
#
# Skips gracefully when the fixture source isn't present.
#
# Required variables:
#   ASMIIGS, SOURCE, OUT_OMF, WARN_BUDGET, SIZE_BUDGET (0 for no check)
# Optional:
#   INCLUDE_DIRS (semicolon-separated)

if(NOT DEFINED ASMIIGS OR NOT DEFINED SOURCE OR NOT DEFINED OUT_OMF OR
   NOT DEFINED WARN_BUDGET OR NOT DEFINED SIZE_BUDGET)
    message(FATAL_ERROR "ASMIIGS, SOURCE, OUT_OMF, WARN_BUDGET, SIZE_BUDGET must be set")
endif()

if(NOT EXISTS "${SOURCE}")
    message(STATUS "SKIP: fixture source not present: ${SOURCE}")
    return()
endif()

set(CMD "${ASMIIGS}")
if(DEFINED INCLUDE_DIRS)
    foreach(D ${INCLUDE_DIRS})
        list(APPEND CMD -I "${D}")
    endforeach()
endif()
list(APPEND CMD "${SOURCE}" -o "${OUT_OMF}")

# Ledger TST-04.  Delete the output BEFORE the run.  `if(NOT EXISTS ...)` only
# catches a file that was NEVER created; a leftover from a prior run satisfies
# it, and these drivers write into ${CMAKE_BINARY_DIR}, which persists across
# builds.  Measured with a shim tool that exits 0 and writes nothing, over a
# pre-seeded output: the driver reported `bin hex match` and exited 0.
file(REMOVE "${OUT_OMF}")

execute_process(
    COMMAND ${CMD}
    RESULT_VARIABLE rc
    OUTPUT_VARIABLE out
    ERROR_VARIABLE  err
    TIMEOUT 120
)

set(combined "${out}${err}")

if(NOT rc EQUAL 0)
    message(FATAL_ERROR "Assembly exited ${rc}.\nOutput:\n${combined}")
endif()

# Ledger TST-03.  This was `"^Error at "`.  CMake anchors `^` to the start of
# the WHOLE input string, not to each line, and offers no multiline flag -- so
# an error on any line but the first was invisible.  Measured on a two-error
# input: anchored=0, unanchored=2.  The exit code was no backstop either,
# because asmiigs demonstrably exits 0 on some diagnostics, so a build that
# printed located errors and returned 0 passed this gate outright.
string(REGEX MATCHALL "Error at " errors "${combined}")
list(LENGTH errors error_count)
if(error_count GREATER 0)
    message(FATAL_ERROR "Assembly reported ${error_count} errors.\nOutput:\n${combined}")
endif()

string(REGEX MATCHALL "Warning at line" warnings "${combined}")
list(LENGTH warnings warn_count)
if(warn_count GREATER WARN_BUDGET)
    message(FATAL_ERROR
        "Warning count regressed past budget — got ${warn_count}, budget ${WARN_BUDGET}.\n"
        "Output:\n${combined}")
endif()

if(SIZE_BUDGET GREATER 0)
    if(NOT EXISTS "${OUT_OMF}")
        message(FATAL_ERROR "Expected OMF at ${OUT_OMF} but none produced")
    endif()
    file(SIZE "${OUT_OMF}" actual_size)
    if(actual_size GREATER SIZE_BUDGET)
        message(FATAL_ERROR
            "OMF size regressed past budget — got ${actual_size} bytes, budget ${SIZE_BUDGET}.\n"
            "Likely cause: new pessimization in asmiigs or codegen.")
    endif()
    message(STATUS "${SOURCE}: ${warn_count} warnings, ${actual_size} bytes (budgets: ${WARN_BUDGET}/${SIZE_BUDGET})")
else()
    message(STATUS "${SOURCE}: ${warn_count} warnings (budget: ${WARN_BUDGET})")
endif()
