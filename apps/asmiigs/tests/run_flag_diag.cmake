# Generic flag-aware assembler diagnostic runner.
#
#   ASMIIGS   path to the asmiigs binary
#   SOURCE    the .s fixture
#   OUTPUT    the .omf output path
#   EXPECT    "pass" => command must exit 0; "fail" => must exit non-zero
#   REGEX     (optional) a regex that MUST appear in combined stdout+stderr
#   NOREGEX   (optional) a regex that must NOT appear (e.g. the OFF-default case)
#   FLAGS     (optional) extra space-separated CLI flags (e.g. "--lint")
#
# Used to pin the flag-gated, default-OFF guards (--lint) and CheckSize, where
# the same fixture passes by default and changes behavior only under a flag.

if(NOT DEFINED ASMIIGS OR NOT DEFINED SOURCE OR NOT DEFINED OUTPUT OR NOT DEFINED EXPECT)
    message(FATAL_ERROR "ASMIIGS, SOURCE, OUTPUT, EXPECT must be set")
endif()

set(extra_args "")
if(DEFINED FLAGS AND NOT FLAGS STREQUAL "")
    separate_arguments(extra_args UNIX_COMMAND "${FLAGS}")
endif()

execute_process(
    COMMAND "${ASMIIGS}" "${SOURCE}" -o "${OUTPUT}" ${extra_args}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE stdout_text
    ERROR_VARIABLE stderr_text
)

set(combined_output "${stdout_text}${stderr_text}")

if(EXPECT STREQUAL "pass")
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Expected success but command failed (rc=${result}).\n${combined_output}")
    endif()
elseif(EXPECT STREQUAL "fail")
    if(result EQUAL 0)
        message(FATAL_ERROR "Expected failure but command succeeded.\n${combined_output}")
    endif()
else()
    message(FATAL_ERROR "EXPECT must be pass|fail, got '${EXPECT}'")
endif()

if(DEFINED REGEX AND NOT REGEX STREQUAL "")
    string(REGEX MATCH "${REGEX}" matched "${combined_output}")
    if(NOT matched)
        message(FATAL_ERROR "Expected diagnostic not found: ${REGEX}\n${combined_output}")
    endif()
endif()

if(DEFINED NOREGEX AND NOT NOREGEX STREQUAL "")
    string(REGEX MATCH "${NOREGEX}" nmatched "${combined_output}")
    if(nmatched)
        message(FATAL_ERROR "Forbidden diagnostic present: ${NOREGEX}\n${combined_output}")
    endif()
endif()
