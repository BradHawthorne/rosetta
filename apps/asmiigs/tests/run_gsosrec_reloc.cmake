#[==[
C-GSOSREC exit-criterion gate (master-plan item C-GSOSREC, m0/ROSETTA_MASTER_PLAN.md).

Proves the class-1 GS/OS param-block builder + caller (_GSOSREC / _GSOSCALL) over
the C-SIGDB:
  - lays the param-block byte-EXACT to the DB struct shape, and
  - auto-RELOCATES @ptr pointer fields (a cRELOC).  The documented pain-8
    `dc i4'Label'` bug -- which emitted NONE -- was fixed at the root on
    2026-08-30, so assertion 2 below now requires the reloc it used to
    forbid, with an expression operand as the new negative control.

Assertions:
  1. EXIT CRITERION (the @ptr auto-reloc): a `_GSOSREC` block with an @ptr field
     and a `_GSOSCALL` with the inline param-block pointer BOTH produce a cRELOC
     (dumpiigs `$F5 cRELOC`) at the pointer offset.
  2. PAIN-8, CLOSED: the hand-rolled `dc i4'Label'` twin now emits a reloc
     too, and `dc i4'a-b'` -- an offset, not a pointer -- still does not.
  3. BYTE-EXACT PARAM-BLOCK: a `_GSOSREC FileInfoRecGS ...` block assembles
     BYTE-FOR-BYTE equal to a hand twin written as explicit `dc i2/dc a4/ds.b`
     at the DB offsets (pCount@0, pathname@2, access@6, fileType@8, fill->52).
  4. SELF-NUMBERING: `_GSOSCALL GetFileInfoGS,...` emits `jsl $E100A8` +
     `dc i2'$2006'` (the class-1 selector resolved from the C-SIGDB).
  5. TYPE-CHECK FAIL-LOUD: an unknown field, an unknown record type, and an
     @ptr tag on a non-4-byte field each fail to assemble (no object).
  6. FLAG-OFF FAIL-LOUD: without the emit gate, _GSOSREC/_GSOSCALL are errors.

Registered OUTSIDE the `asmiigs|liblink|linkiigs` ctest regex group (test name
`gsosrec_reloc`) so the golden 37/37 count is preserved (mirrors tool_desugar).
]==]
cmake_minimum_required(VERSION 3.10)

if(NOT DEFINED ASMIIGS)
    message(FATAL_ERROR "ASMIIGS must be defined")
endif()
if(NOT DEFINED DUMPIIGS)
    message(FATAL_ERROR "DUMPIIGS must be defined")
endif()
if(NOT EXISTS "${ASMIIGS}")
    message(FATAL_ERROR "asmiigs binary not found: ${ASMIIGS}")
endif()
if(NOT EXISTS "${DUMPIIGS}")
    message(FATAL_ERROR "dumpiigs binary not found: ${DUMPIIGS}")
endif()

set(WORK "${CMAKE_CURRENT_BINARY_DIR}/_gsosrec_reloc")
file(MAKE_DIRECTORY "${WORK}")

set(FAILS 0)
macro(fail msg)
    message(WARNING "${msg}")
    math(EXPR FAILS "${FAILS}+1")
endmacro()

# ---------------------------------------------------------------------------
# (1)+(4) EXIT CRITERION: _GSOSCALL + _GSOSREC with an @ptr field -> two cRELOCs.
# ---------------------------------------------------------------------------
set(FULL_SRC "${WORK}/full.s")
file(WRITE "${FULL_SRC}"
"         case  on\n"
"GTest    start\n"
"         clc\n"
"         xce\n"
"         rep  #$30\n"
"         _GSOSCALL GetFileInfoGS, fiBlk err:GErr\n"
"GErr     rtl\n"
"fiBlk    _GSOSREC FileInfoRecGS pCount:5, @pathname:thePath, access:0, fileType:6\n"
"thePath  dc   i2'4'\n"
"         dc   c'TEST'\n"
"         end\n")
set(FULL_OBJ "${WORK}/full.omf")
set(FULL_LST "${WORK}/full.lst")
execute_process(COMMAND "${ASMIIGS}" --tool-emit "${FULL_SRC}" -o "${FULL_OBJ}" -l "${FULL_LST}"
                RESULT_VARIABLE RC_F OUTPUT_QUIET ERROR_QUIET)
if(NOT RC_F EQUAL 0 OR NOT EXISTS "${FULL_OBJ}")
    fail("[exit] _GSOSCALL/_GSOSREC program failed to assemble (rc=${RC_F})")
else()
    execute_process(COMMAND "${DUMPIIGS}" "${FULL_OBJ}"
                    OUTPUT_VARIABLE DUMP_F RESULT_VARIABLE RC_DF)
    # Count cRELOC ($F5) records: expect exactly TWO (the inline block ptr in
    # _GSOSCALL + the @pathname field in _GSOSREC).
    string(REGEX MATCHALL "cRELOC" CRELOCS "${DUMP_F}")
    list(LENGTH CRELOCS NCRELOC)
    if(NCRELOC EQUAL 2)
        message(STATUS "[exit] _GSOSCALL + _GSOSREC @ptr -> ${NCRELOC} cRELOC records (the auto-reloc)")
    else()
        fail("[exit] expected 2 cRELOC records (call ptr + @ptr field), got ${NCRELOC}\n${DUMP_F}")
    endif()
    # Self-numbering: the class-1 selector $2006 (GetFileInfoGS) + dispatcher.
    # (cmake MATCHES treats `$` as an anchor, so match the unanchored tails.)
    file(READ "${FULL_LST}" FULL_LST)
    if(FULL_LST MATCHES "i2'.2006'")
        message(STATUS "[selfnum] GetFileInfoGS self-numbers to class-1 selector 2006")
    else()
        fail("[selfnum] GetFileInfoGS expected the class-1 selector 2006")
    endif()
    if(FULL_LST MATCHES "jsl  .E100A8")
        message(STATUS "[dispatch] class-1 dispatch jsl E100A8 emitted")
    else()
        fail("[dispatch] class-1 dispatch jsl E100A8 missing")
    endif()
endif()

# ---------------------------------------------------------------------------
# (3) BYTE-EXACT PARAM-BLOCK: _GSOSREC block == hand dc/ds twin.
# (2) PAIN-8 CONTRAST: the buggy dc i4 twin emits NO reloc.
# ---------------------------------------------------------------------------
set(REC_SRC "${WORK}/rec.s")
file(WRITE "${REC_SRC}"
"RTest    start\n"
"fiBlk    _GSOSREC FileInfoRecGS pCount:5, @pathname:thePath, access:0, fileType:6\n"
"thePath  dc   i2'4'\n"
"         end\n")
set(HAND_SRC "${WORK}/hand.s")   # correct hand form: dc a4 (relocatable)
file(WRITE "${HAND_SRC}"
"RTest    start\n"
"fiBlk    dc   i2'5'\n"
"         dc   a4'thePath'\n"
"         dc   i2'0'\n"
"         dc   i2'6'\n"
"         ds.b 42\n"
"thePath  dc   i2'4'\n"
"         end\n")
# Reported from a product build 2026-08-30 and FIXED: `dc i4'Label'` now
# relocates, so this fixture is no longer a "buggy twin" -- it is the same
# pointer written the other way, and it must carry a reloc too.  pain-8 was
# this defect; C-GSOSREC routed around it by emitting `a4` inside the macro
# rather than fixing `i4`, and this assertion then pinned the unfixed
# behaviour as a "contrast".  Apple's own GS/OS source settles it: `dc
# iN'<symbol>'` appears 20 times (including `dc I4'Application_Entry'` in
# the Character FST) and `dc aN'<symbol>'` appears ZERO times.
set(BUGGY_SRC "${WORK}/buggy.s") # dc i4'Label' -- now relocated too
file(WRITE "${BUGGY_SRC}"
"RTest    start\n"
"fiBlk    dc   i2'5'\n"
"         dc   i4'thePath'\n"
"         dc   i2'0'\n"
"         dc   i2'6'\n"
"         ds.b 42\n"
"thePath  dc   i2'4'\n"
"         end\n")
# The negative control that replaces it: a typed constant whose operand is
# an EXPRESSION, not a bare symbol.  `thePath-fiBlk` is an offset -- a
# number -- and must still emit no reloc, or "relocate typed constants"
# would have become "relocate everything".
set(CONST_SRC "${WORK}/constexpr.s")
file(WRITE "${CONST_SRC}"
"RTest    start
"
"fiBlk    dc   i2'5'
"
"         dc   i4'thePath-fiBlk'
"
"         dc   i2'0'
"
"thePath  dc   i2'4'
"
"         end
")
set(CONST_OBJ "${WORK}/constexpr.omf")

set(REC_OBJ "${WORK}/rec.omf")
set(HAND_OBJ "${WORK}/hand.omf")
set(BUGGY_OBJ "${WORK}/buggy.omf")
execute_process(COMMAND "${ASMIIGS}" --tool-emit "${REC_SRC}" -o "${REC_OBJ}" RESULT_VARIABLE RC_R OUTPUT_QUIET ERROR_QUIET)
execute_process(COMMAND "${ASMIIGS}" "${HAND_SRC}" -o "${HAND_OBJ}" RESULT_VARIABLE RC_H OUTPUT_QUIET ERROR_QUIET)
execute_process(COMMAND "${ASMIIGS}" "${BUGGY_SRC}" -o "${BUGGY_OBJ}" RESULT_VARIABLE RC_B OUTPUT_QUIET ERROR_QUIET)
execute_process(COMMAND "${ASMIIGS}" "${CONST_SRC}" -o "${CONST_OBJ}" RESULT_VARIABLE RC_C OUTPUT_QUIET ERROR_QUIET)
if(NOT RC_R EQUAL 0 OR NOT RC_H EQUAL 0 OR NOT RC_B EQUAL 0)
    fail("[byte-exact] rec/hand/buggy assembly failed (rc ${RC_R}/${RC_H}/${RC_B})")
else()
    file(MD5 "${REC_OBJ}" MD5_R)
    file(MD5 "${HAND_OBJ}" MD5_H)
    if(MD5_R STREQUAL MD5_H)
        message(STATUS "[byte-exact] _GSOSREC block == hand dc a4/ds twin (md5 ${MD5_R})")
    else()
        fail("[byte-exact] _GSOSREC block != hand twin (${MD5_R} vs ${MD5_H})")
    endif()
    # the _GSOSREC (and the correct hand twin) carry ONE cRELOC; the buggy
    # dc i4 twin carries NONE.
    # Ledger TST-04.  Both calls ran without a RESULT_VARIABLE, and the second
    # assertion below is NEGATIVE (`if(DB MATCHES "cRELOC") fail else PASS`) --
    # so an empty result from a crashed dumpiigs took the SUCCESS branch.  The
    # first call fails safe only by luck, because its assertion is positive.
    execute_process(COMMAND "${DUMPIIGS}" "${REC_OBJ}"
                    RESULT_VARIABLE DR_RC OUTPUT_VARIABLE DR)
    execute_process(COMMAND "${DUMPIIGS}" "${BUGGY_OBJ}"
                    RESULT_VARIABLE DB_RC OUTPUT_VARIABLE DB)
    if(NOT DR_RC EQUAL 0)
        fail("[reloc] dumpiigs exited ${DR_RC} on ${REC_OBJ}")
    endif()
    if(NOT DB_RC EQUAL 0)
        fail("[pain8] dumpiigs exited ${DB_RC} on ${BUGGY_OBJ}")
    endif()
    if(DB STREQUAL "")
        fail("[pain8] dumpiigs produced NO output -- the negative assertion below "
             "would otherwise report success")
    endif()
    if(DR MATCHES "cRELOC")
        message(STATUS "[reloc] _GSOSREC @pathname -> cRELOC present")
    else()
        fail("[reloc] _GSOSREC @pathname produced NO cRELOC")
    endif()
    # pain-8, closed 2026-08-30: `dc i4'Label'` relocates.  The assertion is
    # inverted from what it was, and deliberately -- it used to REQUIRE the
    # missing reloc that made a class-1 pathname pointer point at nothing.
    if(DB MATCHES "cRELOC" OR DB MATCHES "RELOC")
        message(STATUS "[pain8] `dc i4'Label'` now carries a reloc (pain-8 closed at the root)")
    else()
        fail("[pain8] `dc i4'Label'` carries NO reloc -- the class-1 pointer bug is back")
    endif()
    # ...and the control: an EXPRESSION operand is a number, not a pointer.
    execute_process(COMMAND "${DUMPIIGS}" "${CONST_OBJ}"
                    RESULT_VARIABLE DC_RC OUTPUT_VARIABLE DC_OUT)
    if(NOT DC_RC EQUAL 0 OR DC_OUT STREQUAL "")
        fail("[constexpr] dumpiigs failed on ${CONST_OBJ} -- the negative"
             " assertion below would otherwise report success")
    elseif(DC_OUT MATCHES "cRELOC" OR DC_OUT MATCHES "RELOC")
        fail("[constexpr] `dc i4'a-b'` (an offset) must NOT be relocated")
    else()
        message(STATUS "[constexpr] `dc i4'a-b'` stays absolute")
    endif()
endif()

# ---------------------------------------------------------------------------
# (5) TYPE-CHECK FAIL-LOUD.
# ---------------------------------------------------------------------------
macro(expect_fail tag body)
    set(S "${WORK}/${tag}.s")
    set(O "${WORK}/${tag}.omf")
    file(WRITE "${S}" "${body}")
    file(REMOVE "${O}")
    execute_process(COMMAND "${ASMIIGS}" --tool-emit "${S}" -o "${O}"
                    RESULT_VARIABLE RC OUTPUT_QUIET ERROR_QUIET)
    if(RC EQUAL 0)
        fail("[typecheck:${tag}] expected a hard error, got rc 0")
    else()
        message(STATUS "[typecheck:${tag}] fail-loud as expected")
    endif()
endmacro()

expect_fail(badfield
"T        start\nb        _GSOSREC FileInfoRecGS pCount:5, requestAccess:0\n         end\n")
expect_fail(badrec
"T        start\nb        _GSOSREC NotARealRecGS pCount:5\n         end\n")
expect_fail(ptrwidth
"T        start\nb        _GSOSREC FileInfoRecGS @access:lbl\nlbl      rtl\n         end\n")
expect_fail(badcall
"T        start\n         _GSOSCALL NotARealCallGS, b\nb        rtl\n         end\n")

# ---------------------------------------------------------------------------
# (6) FLAG-OFF FAIL-LOUD: _GSOSREC/_GSOSCALL with the gate EXPLICITLY OFF -> error.
#     The _TOOL family is now DEFAULT-ON (release-readiness flip); the fail-loud
#     path is reached via the explicit OFF override ROSETTA_TOOL_EMIT=0.
# ---------------------------------------------------------------------------
set(OFF_OBJ "${WORK}/off.omf")
file(REMOVE "${OFF_OBJ}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "ROSETTA_TOOL_EMIT=0"
                "${ASMIIGS}" "${REC_SRC}" -o "${OFF_OBJ}"
                RESULT_VARIABLE RC_OFF OUTPUT_VARIABLE O_OFF ERROR_VARIABLE E_OFF)
if(RC_OFF EQUAL 0)
    fail("[flag-off] _GSOSREC with the gate OFF should fail (got rc 0)")
elseif(EXISTS "${OFF_OBJ}")
    fail("[flag-off] _GSOSREC with the gate OFF wrote an object")
elseif(NOT "${O_OFF}${E_OFF}" MATCHES "tool-emit")
    fail("[flag-off] expected a --tool-emit located diagnostic")
else()
    message(STATUS "[flag-off] gate OFF -> fail-loud, no object")
endif()

if(FAILS GREATER 0)
    message(FATAL_ERROR "gsosrec_reloc: ${FAILS} assertion(s) FAILED")
endif()
message(STATUS "gsosrec_reloc: ALL C-GSOSREC exit-criterion contracts hold")
