cmake_minimum_required(VERSION 3.10)

# Ledger LNK-16.  `asmiigs -g t.s -o t.omf` writes t.dbg; `linkiigs -g t.omf
# -o t.s16` defaults its own sidecar to t.dbg too -- the same file.  The link
# read the object's line table and then overwrote it with the load-file
# sidecar, exit 0, so every later link of t.omf read a sidecar with no segment
# rows and produced an EMPTY .debug_lines.  The link must refuse instead, and
# leave the object's sidecar untouched; with a distinct --debug-file it must
# succeed and carry the lines.

if(NOT DEFINED ASMIIGS OR NOT DEFINED LINKIIGS OR NOT DEFINED SOURCE OR NOT DEFINED WORKDIR)
    message(FATAL_ERROR "ASMIIGS, LINKIIGS, SOURCE and WORKDIR must be defined")
endif()

file(REMOVE_RECURSE "${WORKDIR}")
file(MAKE_DIRECTORY "${WORKDIR}")

execute_process(
    COMMAND "${ASMIIGS}" -g "${SOURCE}" -o t.omf
    WORKING_DIRECTORY "${WORKDIR}"
    RESULT_VARIABLE asm_result
    ERROR_VARIABLE asm_stderr)
if(NOT asm_result EQUAL 0 OR NOT EXISTS "${WORKDIR}/t.dbg")
    message(FATAL_ERROR "asmiigs -g failed (${asm_result}) or wrote no t.dbg\n${asm_stderr}")
endif()
file(SHA256 "${WORKDIR}/t.dbg" before)

execute_process(
    COMMAND "${LINKIIGS}" -g t.omf -o t.s16
    WORKING_DIRECTORY "${WORKDIR}"
    RESULT_VARIABLE link_result
    OUTPUT_VARIABLE link_stdout
    ERROR_VARIABLE link_stderr)
file(SHA256 "${WORKDIR}/t.dbg" after)

if(link_result EQUAL 0)
    message(FATAL_ERROR "linkiigs -g exited 0 although its sidecar t.dbg is the "
                        "object's own sidecar\nSTDERR:\n${link_stderr}")
endif()
if(NOT before STREQUAL after)
    message(FATAL_ERROR "linkiigs overwrote the input sidecar t.dbg")
endif()
if(NOT link_stderr MATCHES "would overwrite the input debug sidecar")
    message(FATAL_ERROR "refusal does not name the cause\nSTDERR:\n${link_stderr}")
endif()
if(NOT link_stderr MATCHES "--debug-file")
    message(FATAL_ERROR "refusal does not name the remedy (--debug-file)\nSTDERR:\n${link_stderr}")
endif()

# Control: the same link with a distinct sidecar succeeds and carries lines.
execute_process(
    COMMAND "${LINKIIGS}" -g --debug-file t.link.dbg t.omf -o t.s16
    WORKING_DIRECTORY "${WORKDIR}"
    RESULT_VARIABLE ok_result
    ERROR_VARIABLE ok_stderr)
if(NOT ok_result EQUAL 0)
    message(FATAL_ERROR "control link failed (${ok_result})\n${ok_stderr}")
endif()
file(READ "${WORKDIR}/t.link.dbg" linked)
if(NOT linked MATCHES "addr \\$[0-9A-F]+ file 0 line [0-9]+")
    message(FATAL_ERROR "control link sidecar has no line rows:\n${linked}")
endif()
