#[==[
Corpus assemble-rate check.

Walks CORPUS_DIR for all MPW/APW assembly source files, attempts to
assemble each with ASMIIGS (per-file directory + parent + system-include
dirs on the search path), and counts PASS vs REAL-FAIL vs INC-FAIL.

This is informational by default — the test fails only if the count
drops below CORPUS_MIN_PASS. Set CORPUS_MIN_PASS to the current known
floor so a future regression that breaks previously-passing files turns
the test red without being tripped by environment noise.
]==]
cmake_minimum_required(VERSION 3.10)

if(NOT DEFINED ASMIIGS OR NOT DEFINED CORPUS_DIR OR NOT DEFINED CORPUS_MIN_PASS)
    message(FATAL_ERROR "ASMIIGS, CORPUS_DIR, CORPUS_MIN_PASS must be defined")
endif()

if(NOT EXISTS "${CORPUS_DIR}")
    message(STATUS "Corpus directory not found: ${CORPUS_DIR}")
    message(STATUS "Skipping corpus assemble-rate check (not a regression)")
    return()
endif()

# This is an ASSEMBLE-RATE compatibility gate: it measures whether each source
# file assembles, NOT whether it is strict-emit clean. strict-emit is now
# DEFAULT-ON (the release-readiness flip), and it correctly fail-louds on the
# handful of latent DP-direct / ACTR sites scattered through the GS/OS 6.0.1
# source tree (GSOS.CDA, GQuit, ace.asm, menumgr, WindMgr.pch, sf.asm). Those
# are pre-existing source issues this gate is NOT chartered to police, so we run
# it with the historical soft-warning path (strict OFF) — exactly as the owned
# golden-corpus build stays strict-exempt. (faillout_e2e, which owned the
# strict-emit contract, was retired by ledger ASM-196: its one site was MNOTE.)
# Surfacing these on a real build is the flip's intent.
set(ENV{ROSETTA_STRICT_EMIT} "0")

# Collect all assembly sources recursively
file(GLOB_RECURSE SRC_LIST
    "${CORPUS_DIR}/*.aii"
    "${CORPUS_DIR}/*.asm"
    "${CORPUS_DIR}/*.src"
    "${CORPUS_DIR}/*.a"
    "${CORPUS_DIR}/*.macros"
    "${CORPUS_DIR}/*.equ"
    "${CORPUS_DIR}/*.equs"
    "${CORPUS_DIR}/*.equates"
    "${CORPUS_DIR}/*.inc"
    "${CORPUS_DIR}/*.pch"       # MPW-style tool patches (e.g. GSToolbox/Patch/*.pch)
)

if(NOT SRC_LIST)
    message(STATUS "No corpus sources under ${CORPUS_DIR}")
    return()
endif()

# Filter out non-asm files sharing these extensions:
#   *.rez.equ     — Rez (C-like) resource-equate source
#   *.Src files that are PostScript (ImageWriter emulator etc.)
set(FILTERED_LIST)
foreach(SRC ${SRC_LIST})
    # Extension-based filter for Rez equate files
    if(SRC MATCHES "\\.rez\\.equ$")
        continue()
    endif()
    # Content-sniff the first 4 bytes for PostScript / C-preprocessor /
    # deprecated-file English prose headers.
    file(READ "${SRC}" HEAD LIMIT 4 HEX)
    # %!  = PostScript (25 21)
    # //  = C-style comment (2F 2F)
    # #d  = C #define (23 64)
    # {   = Rez block (7B)
    if(HEAD MATCHES "^2521"
        OR HEAD MATCHES "^2f2f"
        OR HEAD MATCHES "^2364"
        OR HEAD MATCHES "^7b")
        continue()
    endif()
    # Deprecation marker: file opens with literal English text
    # "This source file is no longer being used" (GSToolbox/PrintMgr/
    # prchooser.asm).  The author removed it from the build but left the
    # .asm around — honor that intent instead of failing the corpus gate.
    file(READ "${SRC}" FIRST_LINE LIMIT 96)
    if(FIRST_LINE MATCHES "^This source file is no longer being used")
        continue()
    endif()
    # Design-notes files: GSToolbox/TextEdit/extra.asm opens with an
    # unterminated C-style block of notes ("the TE control should...")
    # and was never wired into the MakeFile.  Detect any assembly source
    # whose first non-blank line starts with a lowercase English word —
    # real assembly begins with a label (uppercase/_), a comment (*/;), or
    # a tab/whitespace followed by a mnemonic/directive (usually uppercase).
    # A leading lowercase word plus a space is a strong prose signal.
    if(FIRST_LINE MATCHES "^[\r\n]*[a-z][a-z][a-z]+ ")
        continue()
    endif()
    list(APPEND FILTERED_LIST "${SRC}")
endforeach()
set(SRC_LIST ${FILTERED_LIST})

# Build a set of files that appear as INCLUDE operands from other files in
# the same directory — those are sub-inclusion units, not standalone sources.
# Master files (e.g. GS.OS/Loader/Loader.a) INCLUDE sub-files (Data.a,
# Files.a, Functions.a, ...) that aren't meant to be assembled on their own.
# Counting those as failures is a test-harness mismatch.
set(SUB_INCLUDE_PATHS)
foreach(SRC ${SRC_LIST})
    # Read the whole file; includes can appear anywhere (GS.OS/Loader
    # ExpressLoad master includes, Finder icons.aii INCLUDEs Icons2.aii
    # on line 5591 of a 115KB file, etc.). A byte limit would miss them.
    file(READ "${SRC}" CONTENT)
    # Normalize CR-only line endings (classic Mac) to LF for the regex
    string(REPLACE "\r" "\n" CONTENT "${CONTENT}")
    # Grab "INCLUDE 'name'" or "INCLUDE \"name\"" operands (case-insensitive)
    string(REGEX MATCHALL "[Ii][Nn][Cc][Ll][Uu][Dd][Ee][ \t]+['\"]([^'\"]+)['\"]"
           INCLUDES "${CONTENT}")
    get_filename_component(SRC_DIR "${SRC}" DIRECTORY)
    foreach(INC ${INCLUDES})
        if(INC MATCHES "['\"]([^'\"]+)['\"]")
            set(INC_NAME "${CMAKE_MATCH_1}")
            # Skip external system includes (paths or :prefixed MPW paths)
            if(NOT INC_NAME MATCHES "[:/]")
                # Lowercase for case-insensitive matching (Mac/Windows FS)
                string(TOLOWER "${SRC_DIR}/${INC_NAME}" INC_PATH_LC)
                list(APPEND SUB_INCLUDE_PATHS "${INC_PATH_LC}")
            endif()
        endif()
    endforeach()
endforeach()
list(REMOVE_DUPLICATES SUB_INCLUDE_PATHS)

# Second pass: drop any file whose lowercase path is in the sub-include set.
# Case-insensitive match because MPW-era INCLUDE case doesn't always match
# the on-disk filename case (e.g. sf.asm has INCLUDE 'CustomPopUp.aii' but
# the actual file is custompopup.aii).
set(MASTER_LIST)
foreach(SRC ${SRC_LIST})
    string(TOLOWER "${SRC}" SRC_LC)
    list(FIND SUB_INCLUDE_PATHS "${SRC_LC}" SUB_IDX)
    if(SUB_IDX EQUAL -1)
        list(APPEND MASTER_LIST "${SRC}")
    endif()
endforeach()
set(SRC_LIST ${MASTER_LIST})

list(LENGTH SRC_LIST TOTAL)
message(STATUS "Corpus: ${TOTAL} source files under ${CORPUS_DIR}")

# Common system include paths (relative to repo root, three levels up from this script)
get_filename_component(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(SYS_I
    -I "${REPO_ROOT}/sdk/system"
    -I "${REPO_ROOT}/sdk/orca"
    -I "${REPO_ROOT}/sdk/apw"
)
# Cross-cutting shared-include locations within the GS/OS source tree.
# Many files INCLUDE shorthand names (gsos.macros.src, cons.macros,
# Tool.Records) that live in a sibling Common/ or Console/ directory
# rather than the file's own dir.  Adding these paths lets per-file
# assembly succeed without each file needing hand-tailored -I args.
foreach(CROSS_I
    "${CORPUS_DIR}/GS.OS/Common"
    "${CORPUS_DIR}/GS.OS/NetBoot/Console"
    "${CORPUS_DIR}/GS.OS/NetBoot/Logon"
    "${CORPUS_DIR}/GS.OS/Drivers"
    "${CORPUS_DIR}/GS.OS/Loader"
    "${CORPUS_DIR}/GSFirmware"
    "${CORPUS_DIR}/GSToolbox/common"
    "${CORPUS_DIR}/GSToolbox/QDEquates"
    "${CORPUS_DIR}/GSToolbox/QD/QDEquates"
    "${CORPUS_DIR}/GSToolbox/TextEdit"
)
    if(EXISTS "${CROSS_I}")
        list(APPEND SYS_I -I "${CROSS_I}")
    endif()
endforeach()

set(TMP_OMF "${CMAKE_BINARY_DIR}/corpus_probe.omf")
set(PASS 0)
set(INC_FAIL 0)
set(REAL_FAIL 0)
set(REAL_SAMPLES "")

foreach(SRC ${SRC_LIST})
    get_filename_component(DIR "${SRC}" DIRECTORY)
    get_filename_component(PARENT "${DIR}" DIRECTORY)

    # MPW-style pre-include: many .aii source files rely on macros/equates
    # being pre-loaded by the MakeFile via "AsmIIGS -c dump.syms" before each
    # file is assembled. Mirror that by auto-pre-including sibling
    # all.macros / special.macros / GenerateDump / *.Macros / *.macros files
    # when they exist.  Order matters: canonical toolbox-call macros
    # (all.macros) first, then project-specific push/pop helpers
    # (special.macros), then anything else in the dir.
    set(PRE_INC_ARGS)
    set(PRE_LOADED)  # track paths already added (case-insensitive)
    foreach(CANDIDATE "all.macros" "special.macros" "GenerateDump")
        set(CAND_PATH "${DIR}/${CANDIDATE}")
        if(EXISTS "${CAND_PATH}" AND NOT "${SRC}" STREQUAL "${CAND_PATH}")
            list(APPEND PRE_INC_ARGS --pre-include "${CAND_PATH}")
            string(TOLOWER "${CAND_PATH}" LC)
            list(APPEND PRE_LOADED "${LC}")
        endif()
    endforeach()
    # Glob any other .macros siblings (e.g. Teach.Macros, Anim.macros,
    # TextEdit.macros).  Case-insensitive glob via explicit patterns since
    # CMake GLOB is case-sensitive on most filesystems.
    file(GLOB SIBLING_MACROS "${DIR}/*.macros" "${DIR}/*.Macros" "${DIR}/*.MACROS")
    foreach(MPATH ${SIBLING_MACROS})
        string(TOLOWER "${MPATH}" MLC)
        list(FIND PRE_LOADED "${MLC}" ALREADY)
        if(ALREADY EQUAL -1 AND NOT "${SRC}" STREQUAL "${MPATH}")
            list(APPEND PRE_INC_ARGS --pre-include "${MPATH}")
            list(APPEND PRE_LOADED "${MLC}")
        endif()
    endforeach()

    execute_process(
        COMMAND "${ASMIIGS}" -I "${DIR}" -I "${PARENT}" ${SYS_I} ${PRE_INC_ARGS} "${SRC}" -o "${TMP_OMF}"
        RESULT_VARIABLE RC
        OUTPUT_QUIET
        ERROR_VARIABLE ERR
        TIMEOUT 15
    )
    if(RC EQUAL 0)
        math(EXPR PASS "${PASS} + 1")
    elseif(ERR MATCHES "Cannot include file")
        math(EXPR INC_FAIL "${INC_FAIL} + 1")
        if(DEFINED CORPUS_DUMP_INC_FAIL)
            string(REGEX MATCHALL "Cannot include file: [^\r\n]*" INC_ERRS "${ERR}")
            list(APPEND REAL_SAMPLES "INC-FAIL ${SRC}: ${INC_ERRS}")
        endif()
    else()
        math(EXPR REAL_FAIL "${REAL_FAIL} + 1")
        if(NOT DEFINED CORPUS_FAIL_SAMPLE_LIMIT)
            set(CORPUS_FAIL_SAMPLE_LIMIT 5)
        endif()
        if(REAL_FAIL LESS_EQUAL ${CORPUS_FAIL_SAMPLE_LIMIT})
            string(REGEX REPLACE "\r?\n" " | " ERR_ONE "${ERR}")
            # Drop any leading warnings, keep just the error lines
            string(REGEX REPLACE "(Warning[^|]*\\| )+" "" ERR_ONE "${ERR_ONE}")
            string(SUBSTRING "${ERR_ONE}" 0 400 ERR_ONE)
            list(APPEND REAL_SAMPLES "${SRC}: ${ERR_ONE}")
        endif()
    endif()
endforeach()

file(REMOVE "${TMP_OMF}")

math(EXPR PCT "(${PASS} * 100) / ${TOTAL}")
message(STATUS "Corpus result: ${PASS}/${TOTAL} pass (${PCT}%), ${INC_FAIL} inc-fail, ${REAL_FAIL} real-fail")
foreach(SAMPLE ${REAL_SAMPLES})
    message(STATUS "  sample fail: ${SAMPLE}")
endforeach()

if(PASS LESS CORPUS_MIN_PASS)
    message(FATAL_ERROR
        "Corpus pass rate dropped below floor: ${PASS} < ${CORPUS_MIN_PASS}. "
        "A change broke previously-passing files. Either fix the regression "
        "or lower CORPUS_MIN_PASS to the new baseline if the change is "
        "intentional.")
endif()
