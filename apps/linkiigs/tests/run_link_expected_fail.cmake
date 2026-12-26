if(NOT DEFINED ASMIIGS OR NOT DEFINED LINKIIGS OR NOT DEFINED SOURCE OR
   NOT DEFINED OBJECT OR NOT DEFINED OUTPUT OR NOT DEFINED TARGET_CPU OR
   NOT DEFINED REGEX)
    message(FATAL_ERROR
        "ASMIIGS, LINKIIGS, SOURCE, OBJECT, OUTPUT, TARGET_CPU, and REGEX must be set")
endif()

execute_process(
    COMMAND "${ASMIIGS}" "${SOURCE}" -o "${OBJECT}"
    RESULT_VARIABLE asm_result
    OUTPUT_VARIABLE asm_stdout
    ERROR_VARIABLE asm_stderr
)

if(NOT asm_result EQUAL 0)
    message(FATAL_ERROR
        "Expected assembly success but command failed.\n${asm_stdout}${asm_stderr}")
endif()

# Optional, both default-off so existing call sites are unchanged:
#   EXTRA_ARGS        extra linkiigs flags, whitespace-separated ("--base 0x2000")
#   EXPECT_NO_OUTPUT  also require that the failed link left no output behind.
# The second exists because "reports an error and writes the image anyway" is a
# real failure mode here: linkiigs discarded generate_output()'s return value, so
# a guard could print its diagnostic and still exit 0 with a file on disk
# (ledger LNK-02).
if(DEFINED EXTRA_ARGS)
    separate_arguments(extra_args NATIVE_COMMAND "${EXTRA_ARGS}")
else()
    set(extra_args "")
endif()

file(REMOVE "${OUTPUT}")

execute_process(
    COMMAND "${LINKIIGS}" "--cpu" "${TARGET_CPU}" "-o" "${OUTPUT}" "${OBJECT}" ${extra_args}
    RESULT_VARIABLE link_result
    OUTPUT_VARIABLE link_stdout
    ERROR_VARIABLE link_stderr
)

set(combined_output "${link_stdout}${link_stderr}")

if(link_result EQUAL 0)
    message(FATAL_ERROR
        "Expected link failure but command succeeded.\n${combined_output}")
endif()

string(REGEX MATCH "${REGEX}" matched_text "${combined_output}")
if(NOT matched_text)
    message(FATAL_ERROR
        "Expected diagnostic not found: ${REGEX}\n${combined_output}")
endif()

if(EXPECT_NO_OUTPUT AND EXISTS "${OUTPUT}")
    message(FATAL_ERROR
        "Link failed as expected but still wrote ${OUTPUT}.")
endif()
