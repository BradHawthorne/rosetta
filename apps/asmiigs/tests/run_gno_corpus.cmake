#[==[
GNO (IIgs UNIX-like environment) source corpus.

GNO was built with ORCA/M — compatible syntax to the MPW tree but with
several ORCA-specific conventions (mcopy, keep, gequ, short/long with
args, ph2/ph4, subroutine/return macros).  This corpus is an auxiliary
benchmark for ORCA/M compatibility; failures here do NOT fail the
build, they are informational.

Each .asm file is tried with sibling <basename>.mac and m/<basename>.mac
auto-pre-included (the ORCA build convention — the .asm source relies
on the matching .mac to define subroutine/return and local helper
macros).
]==]
cmake_minimum_required(VERSION 3.10)

if(NOT DEFINED ASMIIGS OR NOT DEFINED GNO_CORPUS_DIR)
    message(FATAL_ERROR "ASMIIGS and GNO_CORPUS_DIR must be defined")
endif()

if(NOT EXISTS "${GNO_CORPUS_DIR}")
    message(STATUS "GNO corpus directory not found: ${GNO_CORPUS_DIR}")
    message(STATUS "Skipping GNO corpus check (informational, not a regression)")
    return()
endif()

file(GLOB_RECURSE SRC_LIST "${GNO_CORPUS_DIR}/*.asm")

if(NOT SRC_LIST)
    message(STATUS "No GNO corpus sources under ${GNO_CORPUS_DIR}")
    return()
endif()

# Filter out files whose .asm extension is misleading — usr.bin/awk/tests
# ships toy input for the awk interpreter, written in a pseudo-assembly
# that isn't 65816.  Excluding lets the corpus number reflect actual
# compilable 65816 files.
set(FILTERED)
foreach(F ${SRC_LIST})
    if(NOT F MATCHES "/awk/tests/")
        list(APPEND FILTERED "${F}")
    endif()
endforeach()
set(SRC_LIST ${FILTERED})

list(LENGTH SRC_LIST TOTAL)
message(STATUS "GNO corpus: ${TOTAL} .asm sources under ${GNO_CORPUS_DIR}")

# Common include paths (ORCA-style libraries would go here — we don't
# have them, so most files will fail with unresolved externals).
get_filename_component(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(SYS_I
    -I "${REPO_ROOT}/sdk/system"
    -I "${REPO_ROOT}/sdk/orca"
    -I "${REPO_ROOT}/sdk/apw"
)

set(TMP_OMF "${CMAKE_BINARY_DIR}/gno_corpus_probe.omf")
set(PASS 0)
set(INC_FAIL 0)
set(REAL_FAIL 0)

foreach(SRC ${SRC_LIST})
    get_filename_component(DIR "${SRC}" DIRECTORY)
    get_filename_component(BASE "${SRC}" NAME_WE)

    # Auto-preinclude sibling <basename>.mac + m/<basename>.mac + M/<basename>.mac
    # Plus a project-wide macro file if present (gsh.mac, <projdirname>.mac,
    # common.mac) — the GNO build uses MACGEN to merge a per-project
    # macro file with the per-file one, but we don't have MACGEN, so
    # pre-include both.
    set(PRE_INC_ARGS)
    get_filename_component(PROJ_NAME "${DIR}" NAME)
    # ORCA-style drivers use `.macros` (full word) while GSH-style
    # macro-per-file uses `.mac` — accept both conventions, and fall
    # back to the project-name prefix as well.
    # `.mac`, `.macros`, and `.macro` are all ORCA-era conventions —
    # lsaneglue's saneglue.asm for example mcopies `saneglue.mac` but the
    # distributed file is actually `saneglue.macro` (just the three-letter
    # variant of the same idea).
    foreach(MACRO_PATH
            "${DIR}/${PROJ_NAME}.mac"
            "${DIR}/${PROJ_NAME}.macros"
            "${DIR}/${PROJ_NAME}.macro"
            "${DIR}/common.mac"
            "${DIR}/common.macros"
            "${DIR}/common.macro"
            "${DIR}/${BASE}.mac"
            "${DIR}/${BASE}.macros"
            "${DIR}/${BASE}.macro"
            "${DIR}/m/${BASE}.mac"
            "${DIR}/M/${BASE}.mac")
        if(EXISTS "${MACRO_PATH}")
            list(APPEND PRE_INC_ARGS --pre-include "${MACRO_PATH}")
        endif()
    endforeach()
    # Pull in SANE FPROCENTRY/FABSX/FNEGX/etc. macros from the bundled
    # ORCA SDK (sdk/orca/M16.SANE).  Needed for lsaneglue sources.
    # In-repo and tracked — the corpus test stays self-contained rather
    # than depending on the gitignored GS/OS source tree.
    if(SRC MATCHES "lsaneglue" AND EXISTS "${REPO_ROOT}/sdk/orca/M16.SANE")
        list(APPEND PRE_INC_ARGS --pre-include "${REPO_ROOT}/sdk/orca/M16.SANE")
    endif()
    # GNO macro-name aliases for macros that were renamed between GNO
    # releases without corresponding source updates.  Only applied to
    # bin/gsh/ sources where the renames actually matter (oldorca.asm
    # uses `Set_LInfo` — later versions use `SetLInfoGS`).
    if(SRC MATCHES "bin/gsh/" AND
       EXISTS "${CMAKE_CURRENT_LIST_DIR}/fixtures/gno/gno_aliases.mac")
        list(APPEND PRE_INC_ARGS --pre-include
             "${CMAKE_CURRENT_LIST_DIR}/fixtures/gno/gno_aliases.mac")
    endif()

    # Expand -I to include m/ and M/ subdirs of the source dir so that
    # other .mac files (referenced by mcopy from within the pre-included
    # macro file) can be found by basename fallback.  GSH in particular
    # uses `mcopy /obj/gno/bin/gsh/alias.mac` but the file lives at
    # `bin/gsh/M/alias.mac` — adding M/ as -I makes basename fallback
    # resolve it.
    set(EXTRA_I -I "${DIR}")
    if(EXISTS "${DIR}/m")
        list(APPEND EXTRA_I -I "${DIR}/m")
    endif()
    # lsaneglue .asm files `mcopy` .mac names that live in libc/stdlib
    # (shared ORCA csub/ret macros).  Add the stdlib directory to -I
    # so basename-fallback resolves the include.
    if(EXISTS "${GNO_CORPUS_DIR}/lib/libc/stdlib")
        list(APPEND EXTRA_I -I "${GNO_CORPUS_DIR}/lib/libc/stdlib")
    endif()
    # bin/date/date.asm has `copy 13/asmdefs/gno/e16.ioctl` but the
    # GNO SDK "volume 13" was never distributed with the repo.  The
    # fixtures/gno/ directory ships a minimal e16.ioctl equates file
    # that satisfies date.asm; basename-fallback picks it up via the
    # -I path below.
    list(APPEND EXTRA_I -I "${CMAKE_CURRENT_LIST_DIR}/fixtures/gno")
    if(EXISTS "${DIR}/M")
        list(APPEND EXTRA_I -I "${DIR}/M")
    endif()

    execute_process(
        COMMAND "${ASMIIGS}" ${EXTRA_I} ${SYS_I} ${PRE_INC_ARGS}
                "${SRC}" -o "${TMP_OMF}"
        RESULT_VARIABLE RC
        OUTPUT_QUIET
        ERROR_VARIABLE ERR
        TIMEOUT 15
    )
    if(RC EQUAL 0)
        math(EXPR PASS "${PASS} + 1")
    elseif(ERR MATCHES "Cannot include file")
        math(EXPR INC_FAIL "${INC_FAIL} + 1")
    else()
        math(EXPR REAL_FAIL "${REAL_FAIL} + 1")
    endif()
endforeach()

file(REMOVE "${TMP_OMF}")

math(EXPR PCT "(${PASS} * 100) / ${TOTAL}")
message(STATUS "GNO corpus result: ${PASS}/${TOTAL} pass (${PCT}%), ${INC_FAIL} inc-fail, ${REAL_FAIL} real-fail")

if(DEFINED GNO_MIN_PASS AND PASS LESS GNO_MIN_PASS)
    message(FATAL_ERROR
        "GNO corpus pass rate dropped below floor: ${PASS} < ${GNO_MIN_PASS}.")
endif()
