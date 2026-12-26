if(NOT DEFINED ASMIIGS OR NOT DEFINED LINKIIGS OR NOT DEFINED SOURCE OR
   NOT DEFINED OUT_OMF OR NOT DEFINED OUT_BIN OR NOT DEFINED EXPECTED_HEX)
    message(FATAL_ERROR
        "ASMIIGS, LINKIIGS, SOURCE, OUT_OMF, OUT_BIN, EXPECTED_HEX must be set")
endif()

execute_process(
    COMMAND "${ASMIIGS}" --relax-branches "${SOURCE}" -o "${OUT_OMF}"
    RESULT_VARIABLE rc_asm
    OUTPUT_VARIABLE out_asm
    ERROR_VARIABLE  err_asm
)
if(NOT rc_asm EQUAL 0)
    message(FATAL_ERROR "Assembly failed: ${out_asm}${err_asm}")
endif()

execute_process(
    COMMAND "${LINKIIGS}" --format binary -o "${OUT_BIN}" "${OUT_OMF}"
    RESULT_VARIABLE rc_link
    OUTPUT_VARIABLE out_link
    ERROR_VARIABLE  err_link
)
if(NOT rc_link EQUAL 0)
    message(FATAL_ERROR "Link failed: ${out_link}${err_link}")
endif()

file(READ "${OUT_BIN}" actual_hex HEX)
string(TOLOWER "${actual_hex}" actual_hex)
string(TOLOWER "${EXPECTED_HEX}" expected_hex)

if(NOT actual_hex STREQUAL expected_hex)
    message(FATAL_ERROR
        "Relaxed binary mismatch: expected ${expected_hex}, got ${actual_hex}")
endif()
