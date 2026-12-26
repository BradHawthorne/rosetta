if(NOT DEFINED ASMIIGS OR NOT DEFINED SOURCE OR NOT DEFINED OUTPUT OR NOT DEFINED FORBIDDEN_REGEX)
    message(FATAL_ERROR "ASMIIGS, SOURCE, OUTPUT, and FORBIDDEN_REGEX must be set")
endif()

execute_process(
    COMMAND "${ASMIIGS}" "${SOURCE}" -o "${OUTPUT}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE stdout_text
    ERROR_VARIABLE stderr_text
)

set(combined_output "${stdout_text}${stderr_text}")

if(NOT result EQUAL 0)
    message(FATAL_ERROR
        "Expected assembly success but command failed.\n${combined_output}")
endif()

string(REGEX MATCH "${FORBIDDEN_REGEX}" matched_text "${combined_output}")
if(matched_text)
    message(FATAL_ERROR
        "Unexpected diagnostic emitted: ${matched_text}\n${combined_output}")
endif()
