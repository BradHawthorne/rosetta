# check_byte_diff.cmake — first version of the divergence-aware byte
# comparator framework.  Per DEBUG_ROADMAP D2.
#
# Initial mode is conservative: structural-equivalence check via
# segment count + size window.  Future versions will parse a YAML
# manifest with per-divergence acceptance rules.
#
# Required:
#   TOOL          asmiigs binary path
#   SOURCE        source file to assemble
#   REFERENCE     Apple-built reference OMF
#   INCLUDE_DIRS  optional; semicolon-separated includes
# Compare options (initial set):
#   SIZE_MIN      minimum acceptable byte size of our output
#   SIZE_MAX      maximum acceptable byte size of our output
# Or:
#   EXACT_MATCH   if TRUE, require byte-identical output (no
#                 divergence manifest applied)

if(NOT TOOL OR NOT SOURCE OR NOT REFERENCE)
    message(FATAL_ERROR "TOOL, SOURCE, REFERENCE must all be set")
endif()

# When LINKIIGS is provided, the flow is asmiigs SOURCE -> .omf, then
# linkiigs --format binary -> .bin, then compare .bin against REFERENCE.
# Without LINKIIGS, we compare the OMF output directly.
# When BASE_ADDR is provided, it's passed to linkiigs as --base.
# LINK_ARGS (optional) are extra linkiigs arguments placed before the input.
# MAKEBIN_SEG=N (optional, with MAKEBIN = scripts/makebiniigs.py) follows an
# Apple make file instead: linkiigs writes an OMF load file, MakeBinIIgs
# splits it into one binary per segment, and segment N is compared
# (ledger LNK-66: GSFirmware/Serial/Serial.make takes Serial.3).

# Ledger TST-01.  Registration is gated on the REFERENCE, which is tracked, but
# the test assembles a SOURCE that is not shipped for every reference here
# (`atalk_port7` and `serial` ship theirs; `ad35driver` does not).  Guarding only
# the reference meant a missing source sailed past this check and surfaced as
# `Build failed (rc=-1): ... error: Cannot open input file` -- a hard FAILURE for
# an input the checkout was never expected to contain.  The guard is now
# symmetric over every input the run needs.
#
# It exits 77 rather than returning, and the call sites set SKIP_RETURN_CODE 77,
# because a bare `return()` makes CTest record a PASS: the audit's central
# complaint is tests that are green for reasons unrelated to what they claim to
# check, and "skipped" reported as "passed" is that defect in the harness itself.
# Older CMake (< 3.29, below this driver's `cmake_language(EXIT)` requirement)
# falls back to the previous pass-as-skip so the guard never becomes a hard error
# on a toolchain that cannot express a skip.
macro(_byte_diff_skip _why)
    message(STATUS "SKIP: ${_why}")
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.29)
        cmake_language(EXIT 77)
    else()
        return()
    endif()
endmacro()

if(NOT EXISTS "${REFERENCE}")
    _byte_diff_skip("reference not present: ${REFERENCE}")
endif()
foreach(_S IN LISTS SOURCE)
    if(NOT EXISTS "${_S}")
        _byte_diff_skip("source not present: ${_S}")
    endif()
endforeach()
foreach(_D IN LISTS INCLUDE_DIRS)
    if(NOT IS_DIRECTORY "${_D}")
        _byte_diff_skip("include directory not present: ${_D}")
    endif()
endforeach()

get_filename_component(_NAME ${SOURCE} NAME_WE)
set(_TMP "${CMAKE_CURRENT_BINARY_DIR}/_byte_diff_${_NAME}")
file(MAKE_DIRECTORY ${_TMP})
set(_OUT "${_TMP}/${_NAME}.ours.omf")

set(CMD ${TOOL})
if(INCLUDE_DIRS)
    foreach(D ${INCLUDE_DIRS})
        list(APPEND CMD -I "${D}")
    endforeach()
endif()
list(APPEND CMD ${SOURCE} -o ${_OUT})

execute_process(
    COMMAND ${CMD}
    RESULT_VARIABLE rc
    OUTPUT_QUIET
    ERROR_VARIABLE err
)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "Build failed (rc=${rc}):\n${err}")
endif()

# If LINKIIGS is set, link the OMF to flat binary first.  Reference is
# expected to be a flat binary in this case.
if(LINKIIGS AND MAKEBIN_SEG)
    set(_OUT_REL "${_TMP}/${_NAME}.ours.rel")
    execute_process(
        COMMAND ${LINKIIGS} ${LINK_ARGS} -o ${_OUT_REL} ${_OUT}
        RESULT_VARIABLE _LINK_RC
        OUTPUT_QUIET
        ERROR_VARIABLE _LINK_ERR
    )
    if(NOT _LINK_RC EQUAL 0)
        message(FATAL_ERROR "Link failed (rc=${_LINK_RC}):\n${_LINK_ERR}")
    endif()
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(NOT Python3_FOUND)
        message(FATAL_ERROR "python3 needed for MAKEBIN_SEG mode")
    endif()
    set(_SPLIT "${_TMP}/${_NAME}.split")
    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${MAKEBIN} ${_OUT_REL} -o ${_SPLIT}
        RESULT_VARIABLE _MB_RC
        OUTPUT_QUIET
        ERROR_VARIABLE _MB_ERR
    )
    if(NOT _MB_RC EQUAL 0)
        message(FATAL_ERROR "makebiniigs failed (rc=${_MB_RC}):\n${_MB_ERR}")
    endif()
    if(MAKEBIN_SEG EQUAL 1)
        set(_OUT "${_SPLIT}")
    else()
        set(_OUT "${_SPLIT}.${MAKEBIN_SEG}")
    endif()
    if(NOT EXISTS "${_OUT}")
        message(FATAL_ERROR "makebiniigs wrote no segment ${MAKEBIN_SEG}")
    endif()
elseif(LINKIIGS)
    set(_OUT_BIN "${_TMP}/${_NAME}.ours.bin")
    set(_LINK_CMD ${LINKIIGS} --format binary)
    if(BASE_ADDR)
        list(APPEND _LINK_CMD --base ${BASE_ADDR})
    endif()
    list(APPEND _LINK_CMD ${LINK_ARGS} -o ${_OUT_BIN} ${_OUT})
    execute_process(
        COMMAND ${_LINK_CMD}
        RESULT_VARIABLE _LINK_RC
        OUTPUT_QUIET
        ERROR_VARIABLE _LINK_ERR
    )
    if(NOT _LINK_RC EQUAL 0)
        message(FATAL_ERROR "Link failed (rc=${_LINK_RC}):\n${_LINK_ERR}")
    endif()
    set(_OUT ${_OUT_BIN})
endif()

file(SIZE ${_OUT} _OUR_SIZE)
file(SIZE ${REFERENCE} _REF_SIZE)
file(SHA256 ${_OUT} _OUR_HASH)
file(SHA256 ${REFERENCE} _REF_HASH)

message(STATUS "byte-diff ${_NAME}: ours=${_OUR_SIZE} ref=${_REF_SIZE}")

if(EXACT_MATCH)
    # If COMPARE_LIMIT is set, compare only the first N bytes — useful when
    # our linked binary extends past the reference (e.g., reference is one
    # component slice and our build covers multiple).
    # If MAX_DIFFS is set, accept up to N byte differences (ratchet mode);
    # used when full byte-identity is multi-session work but we still want
    # to catch regressions.
    if(COMPARE_LIMIT)
        find_package(Python3 COMPONENTS Interpreter QUIET)
        if(NOT Python3_FOUND)
            message(FATAL_ERROR "python3 needed for COMPARE_LIMIT mode")
        endif()
        if(NOT MAX_DIFFS)
            set(MAX_DIFFS 0)
        endif()
        execute_process(
            COMMAND ${Python3_EXECUTABLE} -c "
import sys, hashlib
n = int(sys.argv[1])
budget = int(sys.argv[2])
with open(sys.argv[3], 'rb') as f: a = f.read(n)
with open(sys.argv[4], 'rb') as f: b = f.read(n)
diffs = [(i, a[i], b[i]) for i in range(min(len(a), len(b))) if a[i] != b[i]]
if len(diffs) <= budget:
    if len(diffs) == 0:
        print(f'OK: first {n} bytes byte-identical')
    else:
        print(f'OK: {len(diffs)} byte differences (budget {budget})')
    sys.exit(0)
print(f'REGRESSION: {len(diffs)} byte differences exceeds budget {budget}')
for i, x, y in diffs[:10]:
    print(f'  byte {i} (\${i:X}): ours=\${x:02X} ref=\${y:02X}')
if len(diffs) > 10: print(f'  ... and {len(diffs)-10} more')
sys.exit(1)
" ${COMPARE_LIMIT} ${MAX_DIFFS} ${_OUT} ${REFERENCE}
            RESULT_VARIABLE _CMP_RC
            OUTPUT_VARIABLE _CMP_OUT
        )
        if(NOT _CMP_RC EQUAL 0)
            message(FATAL_ERROR
                "Diff-budget exceeded:\n${_CMP_OUT}\n  Compare: ${_OUT} vs ${REFERENCE}")
        endif()
        message(STATUS "${_CMP_OUT}")
        file(REMOVE_RECURSE ${_TMP})
        return()
    endif()
    if(NOT _OUR_HASH STREQUAL _REF_HASH)
        message(FATAL_ERROR
            "Exact-match required but outputs differ.\n"
            "  ours: ${_OUR_HASH} (${_OUR_SIZE} bytes)\n"
            "  ref:  ${_REF_HASH} (${_REF_SIZE} bytes)\n"
            "  Compare: ${_OUT} vs ${REFERENCE}")
    endif()
    file(REMOVE_RECURSE ${_TMP})
    return()
endif()

# Image-identity mode: compare loaded-image bytes (after segment-org
# placement) rather than OMF byte-stream.  Sidesteps encoding choices
# (LCONST vs DS, segment naming, forward-decl patterns) and asks the
# semantic question: does running the loader produce the same bytes
# at the same addresses?  Process-equivalent in the leg-1 sense.
if(IMAGE_IDENTITY)
    find_package(Python3 COMPONENTS Interpreter)
    if(NOT Python3_FOUND)
        message(STATUS "SKIP: python3 not found, can't run image_diff")
        return()
    endif()
    execute_process(
        COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_LIST_DIR}/omf_image_diff.py
                ${_OUT} ${REFERENCE}
        RESULT_VARIABLE _DIFF_RC
        OUTPUT_VARIABLE _DIFF_OUT
    )
    if(NOT _DIFF_RC EQUAL 0)
        message(FATAL_ERROR
            "Image identity check failed (rc=${_DIFF_RC}):\n${_DIFF_OUT}\n"
            "  Compare: ${_OUT} vs ${REFERENCE}")
    endif()
    message(STATUS "${_DIFF_OUT}")
    file(REMOVE_RECURSE ${_TMP})
    return()
endif()

# Size-window mode: catches gross regressions without requiring full
# byte-identity (which is gated on the divergence manifest framework
# being implemented).
if(DEFINED SIZE_MIN AND _OUR_SIZE LESS SIZE_MIN)
    message(FATAL_ERROR
        "Output too small: ${_OUR_SIZE} < ${SIZE_MIN}.  "
        "Either a regression that lost content, or update the "
        "manifest if the size shrunk legitimately.")
endif()
if(DEFINED SIZE_MAX AND _OUR_SIZE GREATER SIZE_MAX)
    message(FATAL_ERROR
        "Output too large: ${_OUR_SIZE} > ${SIZE_MAX}.  "
        "Either a regression that bloated output (DS-emission "
        "regressing back to LCONST?), or update the manifest if "
        "the size grew legitimately.")
endif()

file(REMOVE_RECURSE ${_TMP})
