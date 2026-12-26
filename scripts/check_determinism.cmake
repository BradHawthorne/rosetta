# check_determinism.cmake
#
# Runs a Rosetta tool twice on the same input and asserts byte-identical
# output.  This is a "self-determinism" leg-1 gate — minimum viable
# byte-diff proof without needing an APW reference build.
#
# Catches:
#   - Random-data dependencies in the toolchain
#   - Uninitialized memory leaking into output
#   - Timestamp drift
#   - Order-non-determinism in symbol/segment emission
#
# Usage (from CMakeLists.txt):
#   add_test(NAME my_determinism_test
#       COMMAND ${CMAKE_COMMAND}
#               -DTOOL=$<TARGET_FILE:asmiigs>
#               -DSOURCE=path/to/source.s
#               -DEXTRA_ARGS="-I;some/path"   # optional, semicolon-list
#               -P scripts/check_determinism.cmake)
#
# Required variables:
#   TOOL         absolute path to the tool binary
#   SOURCE       absolute path to the input file
#   OUTPUT_EXT   file extension for tool output (default: omf)
# Optional variables:
#   EXTRA_ARGS   semicolon-separated additional CLI args
#   LINKER_MODE  if TRUE, treats SOURCE as a semicolon-separated list of
#                input OMFs and invokes TOOL with `-o OUT input1 input2 ...`
#                (matches linkiigs's CLI rather than asmiigs's)

if(NOT TOOL)
    message(FATAL_ERROR "TOOL must be set")
endif()
if(NOT SOURCE)
    message(FATAL_ERROR "SOURCE must be set")
endif()
if(NOT OUTPUT_EXT)
    set(OUTPUT_EXT "omf")
endif()

# Skip if any source file is missing (relevant when SOURCE is a list).
foreach(_S IN LISTS SOURCE)
    if(NOT EXISTS "${_S}")
        message(STATUS "SKIP: source not present: ${_S}")
        return()
    endif()
endforeach()

# Build two output paths in a per-invocation temp dir so parallel ctest
# doesn't collide.  Keep the source basename for readable diagnostics, but
# append a hash of the full invocation signature (tool + inputs + mode + args)
# so two tests that share a source *basename* (e.g. foo.s vs foo.omf) get
# DISTINCT temp dirs and cannot collide under `ctest -j`.
list(GET SOURCE 0 _FIRST_SRC)
get_filename_component(_SRC_NAME ${_FIRST_SRC} NAME_WE)
string(SHA256 _SIG "${TOOL}|${SOURCE}|${OUTPUT_EXT}|${LINKER_MODE}|${EXTRA_ARGS}")
string(SUBSTRING "${_SIG}" 0 12 _SIG)
set(_TMP "${CMAKE_CURRENT_BINARY_DIR}/_determinism_${_SRC_NAME}_${_SIG}")
file(MAKE_DIRECTORY ${_TMP})
set(_OUT1 "${_TMP}/${_SRC_NAME}.run1.${OUTPUT_EXT}")
set(_OUT2 "${_TMP}/${_SRC_NAME}.run2.${OUTPUT_EXT}")

# Build command lines.  Linker mode puts options before the inputs
# (linkiigs parses positionally: options first, then OMF inputs).
if(LINKER_MODE)
    set(_CMD1 ${TOOL} ${EXTRA_ARGS} -o ${_OUT1} ${SOURCE})
    set(_CMD2 ${TOOL} ${EXTRA_ARGS} -o ${_OUT2} ${SOURCE})
else()
    set(_CMD1 ${TOOL} ${SOURCE} -o ${_OUT1} ${EXTRA_ARGS})
    set(_CMD2 ${TOOL} ${SOURCE} -o ${_OUT2} ${EXTRA_ARGS})
endif()

# First run
execute_process(
    COMMAND ${_CMD1}
    RESULT_VARIABLE _RC1
    OUTPUT_QUIET
    ERROR_VARIABLE _ERR1
)
if(NOT _RC1 EQUAL 0)
    message(FATAL_ERROR "First run failed (rc=${_RC1}):\n${_ERR1}")
endif()

# Second run
execute_process(
    COMMAND ${_CMD2}
    RESULT_VARIABLE _RC2
    OUTPUT_QUIET
    ERROR_VARIABLE _ERR2
)
if(NOT _RC2 EQUAL 0)
    message(FATAL_ERROR "Second run failed (rc=${_RC2}):\n${_ERR2}")
endif()

# Compare hashes
file(SHA256 ${_OUT1} _HASH1)
file(SHA256 ${_OUT2} _HASH2)
if(NOT _HASH1 STREQUAL _HASH2)
    file(SIZE ${_OUT1} _SIZE1)
    file(SIZE ${_OUT2} _SIZE2)
    message(FATAL_ERROR
        "Determinism failure on ${SOURCE}\n"
        "  run1: ${_HASH1} (${_SIZE1} bytes)\n"
        "  run2: ${_HASH2} (${_SIZE2} bytes)\n"
        "  outputs preserved: ${_OUT1}, ${_OUT2}\n"
        "  Compare with: cmp -l ${_OUT1} ${_OUT2}")
endif()

# Cleanup on success
file(REMOVE ${_OUT1} ${_OUT2})
