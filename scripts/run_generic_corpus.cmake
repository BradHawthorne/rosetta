#[==[
Generic corpus assemble/compile-rate check.

Walks CORPUS_DIR for files matching PATTERNS (semicolon-separated globs),
attempts to run TOOL on each (with optional INCLUDE_ARG per-file dir),
and counts PASS vs FAIL.  Fails the build if the pass count drops below
CORPUS_MIN_PASS.  Designed for non-assembly categories (Rez / C /
Pascal) where the filtering logic is "just try each file"; asmiigs has
its own run_corpus.cmake with richer content-sniffing.

Required variables:
    TOOL             — path to the executable
    CORPUS_DIR       — root directory to walk
    PATTERNS         — semicolon-separated glob list (e.g. "*.c;*.h")
    CORPUS_MIN_PASS  — ratchet floor; lower means harder to pass
Optional:
    INCLUDE_ARG      — flag used to pass per-file directory (e.g. "-I").
                       Empty string disables.  Default empty.
    EXTRA_INCLUDE_DIRS — semicolon-separated list of additional include
                         directories to pass (each preceded by
                         INCLUDE_ARG).  Used for system headers that
                         aren't colocated with sources (e.g.
                         apps/reziigs/includes for IIGS Rez templates).
                         Only applied when INCLUDE_ARG is non-empty.
                         Default empty.
    SKIP_REGEX       — regex of filenames to skip (e.g. common header
                       inclusions that don't stand alone).  Empty
                       disables.  Default empty.
    TIMEOUT_SECS     — per-file timeout.  Default 15.
    TOOL_LABEL       — human name for the summary line.  Default "TOOL".
]==]
cmake_minimum_required(VERSION 3.10)

if(NOT DEFINED TOOL OR NOT DEFINED CORPUS_DIR OR NOT DEFINED PATTERNS OR NOT DEFINED CORPUS_MIN_PASS)
    message(FATAL_ERROR "TOOL, CORPUS_DIR, PATTERNS, CORPUS_MIN_PASS must be defined")
endif()
if(NOT DEFINED INCLUDE_ARG)
    set(INCLUDE_ARG "")
endif()
if(NOT DEFINED EXTRA_INCLUDE_DIRS)
    set(EXTRA_INCLUDE_DIRS "")
endif()
if(NOT DEFINED SKIP_REGEX)
    set(SKIP_REGEX "")
endif()
if(NOT DEFINED TIMEOUT_SECS)
    set(TIMEOUT_SECS 15)
endif()
if(NOT DEFINED TOOL_LABEL)
    set(TOOL_LABEL "TOOL")
endif()

if(NOT EXISTS "${CORPUS_DIR}")
    message(STATUS "Corpus directory not found: ${CORPUS_DIR}")
    message(STATUS "Skipping ${TOOL_LABEL} corpus pass-rate check")
    return()
endif()

set(SRC_LIST)
foreach(P ${PATTERNS})
    file(GLOB_RECURSE MATCHES "${CORPUS_DIR}/${P}")
    list(APPEND SRC_LIST ${MATCHES})
endforeach()

if(NOT SRC_LIST)
    message(STATUS "No ${TOOL_LABEL} corpus sources under ${CORPUS_DIR}")
    return()
endif()

# Apply SKIP_REGEX filter if provided
if(NOT SKIP_REGEX STREQUAL "")
    set(FILTERED_LIST)
    foreach(SRC ${SRC_LIST})
        if(NOT SRC MATCHES "${SKIP_REGEX}")
            list(APPEND FILTERED_LIST "${SRC}")
        endif()
    endforeach()
    set(SRC_LIST ${FILTERED_LIST})
endif()

# Deprecation-marker filter: files that open with English prose
# explicitly marking the source as obsolete are NOT validation targets.
# Matches asmiigs' run_corpus.cmake filter for consistency.  Apple's
# convention was to leave obsoleted files in the tree with a leading
# sentinel so reviewers could find what a .aii / .c / .r / .p was
# replaced by.  Common Apple variants:
#   "This source file is no longer in use"
#   "This sourcefile is no longer used"            (one word, Pascal .pii)
#   "This file is no longer used"                  (Time.pii)
#   "This file has been replaced by sound.aii"    (Sound.pii)
#   "NOTE:  This file is no longer used!"         (Monitor.pii prefix)
# We also filter "*.inc.*" filename infix — Apple's APW convention for
# include-fragment sources that are $include'd into a parent unit and
# never compile standalone.
set(FILTERED_LIST)
foreach(SRC ${SRC_LIST})
    # Filename-infix filter: .inc.p / .inc.pii / .inc.c / .inc.r
    get_filename_component(SRC_BASE "${SRC}" NAME)
    if(SRC_BASE MATCHES "\\.inc\\.")
        continue()
    endif()

    file(READ "${SRC}" HEADER LIMIT 256)
    # Normalize CR-only line endings (classic Mac source) so the regex
    # sees the first lines, not the whole file as one run-on.
    string(REPLACE "\r" "\n" HEADER "${HEADER}")
    # Deprecation markers (any of these patterns in the first ~256 bytes):
    if(HEADER MATCHES "[Tt]his sou?rcefile is no longer"
        OR HEADER MATCHES "[Tt]his file is no longer (used|being used)"
        OR HEADER MATCHES "[Tt]his source file is no longer"
        OR HEADER MATCHES "[Tt]his file has been replaced")
        continue()
    endif()
    # Pascal fragment-at-col-1: files that open with PROCEDURE /
    # FUNCTION at column 1 are include fragments meant to be
    # $include'd into a parent unit (e.g. Teach/AboutBox.P).  A real
    # Pascal compilation unit begins with UNIT or PROGRAM.
    if(SRC_BASE MATCHES "\\.[pP]$" OR SRC_BASE MATCHES "\\.pii$")
        if(HEADER MATCHES "^[ \t]*\n*[ \t]*(PROCEDURE|FUNCTION|procedure|function|Procedure|Function)")
            continue()
        endif()
        # $i include-directive parents: Teach's u*.p unit wrappers have
        # IMPLEMENTATION sections consisting solely of "{$i uFoo.inc.p}".
        # Phase 18 added scanner-level $i support so these are no longer
        # blanket-excluded — they're now exercised by the corpus pass.
        # Pre-Phase-18 this filter was needed because pciigs silently
        # ignored $i and the interface procs looked like "no
        # implementation".
    endif()
    list(APPEND FILTERED_LIST "${SRC}")
endforeach()
set(SRC_LIST ${FILTERED_LIST})

list(LENGTH SRC_LIST TOTAL)

# Optional pre-build pass: compile every corpus source into a shared
# scratch dir so intra-corpus dependencies (one .pii's USES-clause
# referencing another) resolve on the second pass.  Three iterations to
# let forward deps converge (Types → MiscTool → Windows → Finder).
# Enabled by setting PREBUILD_SYM_DIR.  Only useful for tools whose
# -I flag resolves include-by-name — e.g. pciigs's .sym lookup.
if(DEFINED PREBUILD_SYM_DIR AND NOT PREBUILD_SYM_DIR STREQUAL ""
    AND NOT INCLUDE_ARG STREQUAL "")
    file(MAKE_DIRECTORY "${PREBUILD_SYM_DIR}")
    foreach(PASS_NUM RANGE 1 3)
        foreach(SRC ${SRC_LIST})
            get_filename_component(SRC_BASE "${SRC}" NAME_WE)
            set(SIM_SYM "${PREBUILD_SYM_DIR}/${SRC_BASE}.sym")
            if(EXISTS "${SIM_SYM}")
                continue()
            endif()
            get_filename_component(DIR "${SRC}" DIRECTORY)
            set(PB_CMD "${TOOL}" "${INCLUDE_ARG}" "${DIR}")
            foreach(EXTRA_DIR ${EXTRA_INCLUDE_DIRS})
                list(APPEND PB_CMD "${INCLUDE_ARG}" "${EXTRA_DIR}")
            endforeach()
            list(APPEND PB_CMD "${INCLUDE_ARG}" "${PREBUILD_SYM_DIR}")
            list(APPEND PB_CMD "${SRC}" -o "${PREBUILD_SYM_DIR}/${SRC_BASE}.s")
            execute_process(
                COMMAND ${PB_CMD}
                OUTPUT_QUIET ERROR_QUIET
                TIMEOUT "${TIMEOUT_SECS}"
            )
        endforeach()
    endforeach()
    file(GLOB STRAY_S "${PREBUILD_SYM_DIR}/*.s")
    if(STRAY_S)
        file(REMOVE ${STRAY_S})
    endif()
    file(GLOB PREBUILT_SYMS "${PREBUILD_SYM_DIR}/*.sym")
    list(LENGTH PREBUILT_SYMS PREBUILT_COUNT)
    message(STATUS "${TOOL_LABEL} pre-build: ${PREBUILT_COUNT} corpus-internal "
            ".sym files cached in ${PREBUILD_SYM_DIR}")
endif()

set(PASS 0)
set(FAIL 0)
set(FAIL_SAMPLES "")
foreach(SRC ${SRC_LIST})
    get_filename_component(DIR "${SRC}" DIRECTORY)
    set(OUT "${CMAKE_CURRENT_BINARY_DIR}/corpus_tmp")

    set(CMD "${TOOL}")
    if(NOT INCLUDE_ARG STREQUAL "")
        list(APPEND CMD "${INCLUDE_ARG}" "${DIR}")
        foreach(EXTRA_DIR ${EXTRA_INCLUDE_DIRS})
            list(APPEND CMD "${INCLUDE_ARG}" "${EXTRA_DIR}")
        endforeach()
        # Include the pre-built corpus sym dir so intra-corpus
        # uses-clauses resolve.
        if(DEFINED PREBUILD_SYM_DIR AND NOT PREBUILD_SYM_DIR STREQUAL "")
            list(APPEND CMD "${INCLUDE_ARG}" "${PREBUILD_SYM_DIR}")
        endif()
    endif()
    list(APPEND CMD "${SRC}" -o "${OUT}")

    execute_process(
        COMMAND ${CMD}
        RESULT_VARIABLE RC
        OUTPUT_QUIET
        ERROR_QUIET
        TIMEOUT "${TIMEOUT_SECS}"
    )
    if(RC EQUAL 0)
        math(EXPR PASS "${PASS} + 1")
    else()
        math(EXPR FAIL "${FAIL} + 1")
        list(LENGTH FAIL_SAMPLES SAMPLE_COUNT)
        if(SAMPLE_COUNT LESS 5)
            list(APPEND FAIL_SAMPLES "${SRC}")
        endif()
    endif()
endforeach()

message(STATUS "${TOOL_LABEL} corpus: ${PASS} / ${TOTAL} pass (floor ${CORPUS_MIN_PASS})")
if(PASS LESS CORPUS_MIN_PASS)
    message("${TOOL_LABEL} corpus regression — failing samples:")
    foreach(S ${FAIL_SAMPLES})
        message("  ${S}")
    endforeach()
    message(FATAL_ERROR
        "${TOOL_LABEL} corpus pass count dropped below floor: ${PASS} < ${CORPUS_MIN_PASS}.\n"
        "Update CORPUS_MIN_PASS only when a legitimate regression is understood.")
endif()
