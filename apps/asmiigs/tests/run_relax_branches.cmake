# ASM-FIX-001: asserts that the size of SOURCE shrinks by exactly
# EXPECTED_DELTA bytes when relaxation is enabled vs disabled.
# Relaxation became the default 2026-04-23, so the OFF baseline
# explicitly passes --no-relax-branches.  Both runs must exit 0.
if(NOT DEFINED ASMIIGS OR NOT DEFINED SOURCE OR NOT DEFINED OUT_OFF OR
   NOT DEFINED OUT_ON OR NOT DEFINED EXPECTED_DELTA)
    message(FATAL_ERROR "ASMIIGS, SOURCE, OUT_OFF, OUT_ON, EXPECTED_DELTA must be set")
endif()

execute_process(
    COMMAND "${ASMIIGS}" --no-relax-branches "${SOURCE}" -o "${OUT_OFF}"
    RESULT_VARIABLE rc_off
    OUTPUT_VARIABLE out_off
    ERROR_VARIABLE  err_off
)
if(NOT rc_off EQUAL 0)
    message(FATAL_ERROR "Assembly OFF failed: ${out_off}${err_off}")
endif()

execute_process(
    COMMAND "${ASMIIGS}" --relax-branches "${SOURCE}" -o "${OUT_ON}"
    RESULT_VARIABLE rc_on
    OUTPUT_VARIABLE out_on
    ERROR_VARIABLE  err_on
)
if(NOT rc_on EQUAL 0)
    message(FATAL_ERROR "Assembly ON failed: ${out_on}${err_on}")
endif()

file(SIZE "${OUT_OFF}" size_off)
file(SIZE "${OUT_ON}"  size_on)
math(EXPR actual_delta "${size_off} - ${size_on}")

if(NOT actual_delta EQUAL EXPECTED_DELTA)
    message(FATAL_ERROR
        "Expected output size to shrink by ${EXPECTED_DELTA} bytes, got ${actual_delta} "
        "(OFF=${size_off} ON=${size_on})")
endif()
