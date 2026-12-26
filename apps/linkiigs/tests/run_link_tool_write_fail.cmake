# Regression test for AUDIT_REMEDIATION ID L-3:
# "Tool output path falls back to OMF and still reports success on writer failure"
#
# Prove supported tool output first, then force a real filesystem write error.
# An invalid tool-number control additionally uses a writable output path, so
# an OMF fallback could succeed there and must be rejected by this gate.
#
# This prevents the silent-fallback regression the 2026-02-12 validation
# audit flagged.

if(NOT DEFINED ASMIIGS OR NOT DEFINED LINKIIGS OR NOT DEFINED SOURCE OR
   NOT DEFINED OBJECT OR NOT DEFINED OUTPUT)
    message(FATAL_ERROR
        "ASMIIGS, LINKIIGS, SOURCE, OBJECT, OUTPUT must be set")
endif()

# Produce a valid minimal OMF, independent of the failure being induced.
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

# Delete any stale output before the run so we can detect silent writes
file(REMOVE "${OUTPUT}" "${OUTPUT}.meta")

# Positive control: tool output and its ProDOS attributes are supported.
execute_process(
    COMMAND "${LINKIIGS}" --format tool -T 1 -o "${OUTPUT}" "${OBJECT}"
    RESULT_VARIABLE link_result
    OUTPUT_VARIABLE link_stdout
    ERROR_VARIABLE link_stderr
)

if(NOT link_result EQUAL 0 OR NOT EXISTS "${OUTPUT}" OR NOT EXISTS "${OUTPUT}.meta")
    message(FATAL_ERROR
        "Tool output control failed (exit=${link_result}).\n${link_stdout}${link_stderr}")
endif()
file(SIZE "${OUTPUT}" output_size)
file(READ "${OUTPUT}.meta" metadata)
# COMP-03: Tool files are ProDOS $BA / aux $0000 (Apple File Type Notes; $B8 is
# an NDA); the tool number is recorded on the sidecar's tool_number line.
if(output_size EQUAL 0 OR NOT metadata MATCHES "file_type=0xBA" OR
   NOT metadata MATCHES "aux_type=0x0000" OR NOT metadata MATCHES "tool_number=1[\r\n]")
    message(FATAL_ERROR "Tool control has missing payload or wrong ProDOS metadata: ${metadata}")
endif()
execute_process(COMMAND "${LINKIIGS}" --verify "${OUTPUT}"
    RESULT_VARIABLE verify_result OUTPUT_VARIABLE verify_out ERROR_VARIABLE verify_err)
if(NOT verify_result EQUAL 0 OR NOT "${verify_out}${verify_err}" MATCHES "OMFCHECK PASS")
    message(FATAL_ERROR "Tool control is not a valid load file: ${verify_out}${verify_err}")
endif()
message(STATUS "Tool control: valid ExpressLoad payload, filetype BA/0000, tool number 1")

# A regular input file cannot be a parent directory. This induces fopen failure
# on Windows and Unix even with elevated privileges; permission bits do not.
set(blocked_output "${OBJECT}/blocked-tool.tol")
execute_process(
    COMMAND "${LINKIIGS}" --format tool -T 1 -o "${blocked_output}" "${OBJECT}"
    RESULT_VARIABLE link_result OUTPUT_VARIABLE link_stdout ERROR_VARIABLE link_stderr)
set(combined_output "${link_stdout}${link_stderr}")
if(link_result EQUAL 0 OR NOT combined_output MATCHES "ExpressLoad format write failed")
    message(FATAL_ERROR
        "Expected a real tool write failure and diagnostic (exit=${link_result}).\n${combined_output}")
endif()
if(EXISTS "${blocked_output}" OR EXISTS "${blocked_output}.meta")
    message(FATAL_ERROR "Tool write failure left an output/fallback artifact")
endif()
message(STATUS "Blocked parent: actual tool write failed with nonzero exit and no output")

# A writable destination makes any silent OMF fallback observable. Tool 300
# must not truncate to 44, and the invalid request must create no artifact.
file(REMOVE "${OUTPUT}" "${OUTPUT}.meta")
execute_process(
    COMMAND "${LINKIIGS}" --format tool -T 300 -o "${OUTPUT}" "${OBJECT}"
    RESULT_VARIABLE range_result OUTPUT_VARIABLE range_out ERROR_VARIABLE range_err)
if(range_result EQUAL 0 OR NOT "${range_out}${range_err}" MATCHES "[Ii]nvalid tool number")
    message(FATAL_ERROR
        "Tool 300 must fail without truncation (exit=${range_result}): ${range_out}${range_err}")
endif()
if(EXISTS "${OUTPUT}" OR EXISTS "${OUTPUT}.meta")
    message(FATAL_ERROR "Invalid tool number wrote an output/fallback artifact")
endif()
message(STATUS "Invalid tool number: writable destination remains absent, no OMF fallback")
