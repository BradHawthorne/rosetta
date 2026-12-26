# Ratchet test: assembles SOURCE through asmiigs and, if FILLTO
# target-exceeded errors occur, asserts the cumulative overflow
# (measured as max(current_pc - target_pc)) stays within a budget.
# The budget is a ratchet — catches regressions where future code
# changes make the assembly more pessimized, without failing the
# build for the already-accepted known excess.
#
# Skips gracefully when the fixture source isn't present.
#
# Required variables:
#   ASMIIGS         — path to asmiigs binary
#   SOURCE          — path to source file
#   INCLUDE_DIRS    — semicolon-separated include paths
#   BUDGET_BYTES    — maximum overflow bytes tolerated (inclusive)

if(NOT DEFINED ASMIIGS OR NOT DEFINED SOURCE OR NOT DEFINED BUDGET_BYTES)
    message(FATAL_ERROR "ASMIIGS, SOURCE, BUDGET_BYTES must be set")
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
list(APPEND CMD "${SOURCE}" -o "${CMAKE_CURRENT_BINARY_DIR}/fillto_tmp.omf")

execute_process(
    COMMAND ${CMD}
    RESULT_VARIABLE rc
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
    TIMEOUT 60
)

# Parse the FILLTO overflow message.  Format:
#   Error at line N: FILLTO: target address $XXXX already passed (current $YYYY)
# Asmiigs emits one error per pass (pass 1 = pessimistic pre-relaxation
# reservation, pass 2 = final post-relaxation state).  The LAST match
# reflects the final state after branch relaxation has settled, which
# is what we want to ratchet.  If no FILLTO errors, overflow is 0.
set(combined "${out}${err}")

set(final_overflow 0)
set(final_log "")
string(REGEX MATCHALL
    "FILLTO: target address \\$([0-9A-Fa-f]+) already passed \\(current \\$([0-9A-Fa-f]+)\\)"
    matches "${combined}")

foreach(m ${matches})
    string(REGEX MATCH "\\$([0-9A-Fa-f]+) already.*\\$([0-9A-Fa-f]+)" _ "${m}")
    set(target_hex "${CMAKE_MATCH_1}")
    set(current_hex "${CMAKE_MATCH_2}")
    math(EXPR target_dec "0x${target_hex}" OUTPUT_FORMAT DECIMAL)
    math(EXPR current_dec "0x${current_hex}" OUTPUT_FORMAT DECIMAL)
    math(EXPR overflow "${current_dec} - ${target_dec}")
    set(final_overflow "${overflow}")
    set(final_log "target=\$${target_hex}, current=\$${current_hex}, overflow=${overflow}")
endforeach()

message(STATUS "FILLTO final overflow: ${final_overflow} bytes (budget: ${BUDGET_BYTES})")
if(final_log)
    message(STATUS "  post-relaxation FILLTO: ${final_log}")
endif()

if(final_overflow GREATER BUDGET_BYTES)
    message(FATAL_ERROR
        "FILLTO overflow regressed past budget — got ${final_overflow} bytes, budget ${BUDGET_BYTES}.\n"
        "Full asmiigs output:\n${combined}")
endif()
