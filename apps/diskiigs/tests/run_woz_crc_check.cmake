# AUDIT_REMEDIATION K-9 (2026-04): WOZ header CRC enforcement.
#
# Verifies that woz-info:
#   1. Accepts a valid WOZ and reports "Header CRC: verified"
#   2. Rejects a WOZ with a corrupted payload byte (CRC mismatch) with
#      a non-zero exit + clear diagnostic
#   3. Allows --force-crc-mismatch to override

if(NOT DEFINED DISKIIGS OR NOT DEFINED FIXTURE_WOZ)
    message(FATAL_ERROR "DISKIIGS and FIXTURE_WOZ must be set")
endif()
if(NOT EXISTS "${FIXTURE_WOZ}")
    message(STATUS "K-9 regression skipped: fixture not present: ${FIXTURE_WOZ}")
    return()
endif()

# 1. Valid WOZ must be accepted and CRC reported as verified
execute_process(
    COMMAND "${DISKIIGS}" woz-info "${FIXTURE_WOZ}"
    RESULT_VARIABLE ok_result
    OUTPUT_VARIABLE ok_stdout
    ERROR_VARIABLE ok_stderr
)
if(NOT ok_result EQUAL 0)
    message(FATAL_ERROR "Valid WOZ rejected.\nstdout:\n${ok_stdout}\nstderr:\n${ok_stderr}")
endif()
string(FIND "${ok_stdout}" "Header CRC: verified" ok_idx)
if(ok_idx LESS 0)
    message(FATAL_ERROR
        "Expected 'Header CRC: verified' on valid WOZ.\n${ok_stdout}")
endif()

# 2. Corrupt the payload, expect hard-fail
file(READ "${FIXTURE_WOZ}" fixture_bytes HEX)
string(LENGTH "${fixture_bytes}" flen)
# Flip byte at hex-offset 200 (= file byte 100).  Just XOR the low nibble
# with F so both high and low bits change deterministically.
string(SUBSTRING "${fixture_bytes}" 0 200 bytes_prefix)
string(SUBSTRING "${fixture_bytes}" 200 2 target_byte)
string(SUBSTRING "${fixture_bytes}" 202 -1 bytes_suffix)
# Hex-lookup XOR byte 0xFF
set(hex_map "0123456789abcdef")
string(SUBSTRING "${target_byte}" 0 1 hi_ch)
string(SUBSTRING "${target_byte}" 1 1 lo_ch)
string(FIND "${hex_map}" "${hi_ch}" hi_idx)
string(FIND "${hex_map}" "${lo_ch}" lo_idx)
math(EXPR new_hi "15 - ${hi_idx}")
math(EXPR new_lo "15 - ${lo_idx}")
string(SUBSTRING "${hex_map}" ${new_hi} 1 new_hi_ch)
string(SUBSTRING "${hex_map}" ${new_lo} 1 new_lo_ch)
set(corrupted "${bytes_prefix}${new_hi_ch}${new_lo_ch}${bytes_suffix}")

set(BAD_WOZ "${CMAKE_CURRENT_BINARY_DIR}/k9_bad_crc.woz")
file(WRITE "${BAD_WOZ}" "")
# CMake file(WRITE) cannot write binary from hex directly; use file() HEX.
# Reconstruct via file(WRITE) with a tiny C program would be simpler, but
# that's infeasible here.  Use CMake's file(GENERATE ...) or direct write
# via configure_file is still text-mode.  Workaround: use PowerShell or
# Python if available; fall back to skipping if neither can be located.
find_program(PYTHON NAMES python3 python py HINTS ENV PATH)
if(NOT PYTHON)
    message(STATUS "K-9 corruption step skipped: no python in PATH")
    return()
endif()

execute_process(
    COMMAND "${PYTHON}" -c "
import shutil, sys
src, dst = sys.argv[1], sys.argv[2]
shutil.copy(src, dst)
with open(dst, 'r+b') as f:
    f.seek(100)
    b = f.read(1)
    f.seek(100)
    f.write(bytes([b[0] ^ 0xFF]))
"
    "${FIXTURE_WOZ}" "${BAD_WOZ}"
    RESULT_VARIABLE py_result
)
if(NOT py_result EQUAL 0)
    message(FATAL_ERROR "Failed to create corrupted WOZ fixture")
endif()

execute_process(
    COMMAND "${DISKIIGS}" woz-info "${BAD_WOZ}"
    RESULT_VARIABLE bad_result
    OUTPUT_VARIABLE bad_stdout
    ERROR_VARIABLE bad_stderr
)
# Must exit non-zero
if(bad_result EQUAL 0)
    message(FATAL_ERROR
        "Corrupted WOZ was accepted (exit 0) — K-9 regression.\n"
        "stderr:\n${bad_stderr}\nstdout:\n${bad_stdout}")
endif()
string(FIND "${bad_stderr}" "WOZ header CRC mismatch" crc_msg_idx)
if(crc_msg_idx LESS 0)
    message(FATAL_ERROR
        "Expected 'WOZ header CRC mismatch' diagnostic.\n${bad_stderr}")
endif()

# 3. --force-crc-mismatch must accept the corrupted image
execute_process(
    COMMAND "${DISKIIGS}" woz-info "${BAD_WOZ}" --force-crc-mismatch
    RESULT_VARIABLE force_result
    OUTPUT_VARIABLE force_stdout
    ERROR_VARIABLE force_stderr
)
if(NOT force_result EQUAL 0)
    message(FATAL_ERROR
        "--force-crc-mismatch should allow corrupted WOZ through.\n"
        "stderr:\n${force_stderr}")
endif()

message(STATUS "K-9 regression OK: verified / mismatch-rejected / force-override")
