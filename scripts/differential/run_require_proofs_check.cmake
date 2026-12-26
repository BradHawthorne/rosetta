if(NOT DEFINED PYTHON OR NOT DEFINED RUN_ALL)
    message(FATAL_ERROR "PYTHON and RUN_ALL must be set")
endif()

execute_process(
    COMMAND "${PYTHON}" "${RUN_ALL}"
            --require-proofs byte-diff=999
            --require-proofs behavioral=999
    RESULT_VARIABLE rc
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
)

set(combined "${out}${err}")

if(NOT rc EQUAL 3)
    message(FATAL_ERROR
        "Expected run_all.py to exit 3 for missing proof levels, got ${rc}\n${combined}")
endif()

if(NOT combined MATCHES "acceptance-grade proof requirements NOT met")
    message(FATAL_ERROR "Missing proof-requirement failure message\n${combined}")
endif()

if(NOT combined MATCHES "proof-level 'byte-diff' requires 999 passing, got [0-9]+")
    message(FATAL_ERROR "Missing byte-diff shortfall message\n${combined}")
endif()

if(NOT combined MATCHES "proof-level 'behavioral' requires 999 passing, got [0-9]+")
    message(FATAL_ERROR "Missing behavioral shortfall message\n${combined}")
endif()

execute_process(
    COMMAND "${PYTHON}" "${RUN_ALL}"
            --require-proofs byte-diff=-1
    RESULT_VARIABLE invalid_rc
    OUTPUT_VARIABLE invalid_out
    ERROR_VARIABLE invalid_err
)

set(invalid_combined "${invalid_out}${invalid_err}")

if(NOT invalid_rc EQUAL 2)
    message(FATAL_ERROR
        "Expected run_all.py to exit 2 for negative proof count, got ${invalid_rc}\n${invalid_combined}")
endif()

if(NOT invalid_combined MATCHES "requires a non-negative integer")
    message(FATAL_ERROR "Missing negative-proof-count parse error\n${invalid_combined}")
endif()
