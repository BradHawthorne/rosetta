# R7 regression: a crafted WOZ2 with bit_count=0xFFFFFFFF must NOT crash diskiigs
# (no ~512MB malloc, no heap OOB read).  Generate the fixture, then run woz-scan
# and woz-extract-track over it and require a clean (non-crashing) exit.
#
# Inputs: DISKIIGS, PYTHON, GEN (generator .py), WORKDIR.
if(NOT DEFINED DISKIIGS OR NOT DEFINED PYTHON OR NOT DEFINED GEN OR NOT DEFINED WORKDIR)
    message(FATAL_ERROR "DISKIIGS, PYTHON, GEN, WORKDIR must be set")
endif()

set(fixture "${WORKDIR}/_r7_bitcount_attack.woz")

execute_process(
    COMMAND "${PYTHON}" "${GEN}" "${fixture}"
    RESULT_VARIABLE gen_rc
    OUTPUT_VARIABLE gen_out ERROR_VARIABLE gen_err
)
if(NOT gen_rc EQUAL 0)
    message(FATAL_ERROR "fixture generation failed (rc=${gen_rc}):\n${gen_out}${gen_err}")
endif()

# A "clean" exit is 0 (success) or 1 (graceful diskiigs error).  A crash on
# Windows surfaces as a large/negative code (e.g. 0xC0000005 access violation,
# 0xC0000409 stack/heap overrun) or SIGABRT; any of those FAILS the test.
function(run_clean label)
    execute_process(
        COMMAND ${ARGN}
        RESULT_VARIABLE rc
        OUTPUT_VARIABLE out ERROR_VARIABLE err
        TIMEOUT 60
    )
    if(NOT (rc EQUAL 0 OR rc EQUAL 1))
        message(FATAL_ERROR
            "${label}: diskiigs exited abnormally (rc=${rc}) on the bit_count=0xFFFFFFFF "
            "WOZ2 -- R7 clamp missing/regressed.\n${out}${err}")
    endif()
    message(STATUS "${label}: clean exit rc=${rc} (R7 clamp held)")
endfunction()

run_clean("woz-scan"          "${DISKIIGS}" woz-scan "${fixture}")
run_clean("woz-extract-track" "${DISKIIGS}" woz-extract-track "${fixture}" 0 "${WORKDIR}/_r7_track0.nib")

file(REMOVE "${fixture}" "${WORKDIR}/_r7_track0.nib")
message(STATUS "R7 WOZ2 bit_count clamp regression: PASS")
