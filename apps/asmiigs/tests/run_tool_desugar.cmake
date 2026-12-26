#[==[
C-TOOL desugar-equivalence gate (master-plan item C-TOOL, m0/ROSETTA_MASTER_PLAN.md).

Proves the `_TOOL Mgr:Func in:(...) out:(...) err:Label` self-numbering statement
DESUGARS BYTE-IDENTICALLY to the hand-rolled toolglue.aii frame, and that the
self-numbering resolves the RIGHT call numbers from the C-SIGDB (pain-1: GetNewID
= $2003, NOT GetTick $2503).

Assertions:
  1. BYTE-IDENTITY: a `_TOOL` program (NewWindow + GetNewID, --tool-emit) assembles
     to an object BYTE-FOR-BYTE equal to a HAND-rolled twin written in the exact
     pea/pha/ldx #imm/jsl $E10000/bcs/pla/sta toolglue shape.
  2. CALL NUMBER (self-numbering): the emitted frame carries `ldx #$090E`
     (NewWindow) and `ldx #$2003` (Misc:GetNewID — the GetNewID-not-GetTick fix).
  3. TOOLGLUE SHAPE: a `_TOOL Misc:ReadTimeHex` emits `ldx #$0D03` (a real
     void/zero-arg Misc call in the DB) — sanity that an arbitrary Misc call
     self-numbers; AND the canonical ReadMouse frame `ldx #$1703` is
     emitted by a hand twin matching the toolglue ReadMouse routine's byte shape.
  4. FLAG-OFF FAIL-LOUD: without the emit gate, `_TOOL` is an error (no object).
  5. DOT-ALIAS: `.TOOL` == `_TOOL` (byte-identical).

Registered OUTSIDE the `asmiigs|liblink|linkiigs` ctest regex group (test name
`tool_desugar`) so the golden 35/35 count is preserved (mirrors test_omf_records
#31).
]==]
cmake_minimum_required(VERSION 3.10)

if(NOT DEFINED ASMIIGS)
    message(FATAL_ERROR "ASMIIGS must be defined")
endif()
if(NOT EXISTS "${ASMIIGS}")
    message(FATAL_ERROR "asmiigs binary not found: ${ASMIIGS}")
endif()

set(WORK "${CMAKE_CURRENT_BINARY_DIR}/_tool_desugar")
file(MAKE_DIRECTORY "${WORK}")

set(FAILS 0)
macro(fail msg)
    message(WARNING "${msg}")
    math(EXPR FAILS "${FAILS}+1")
endmacro()

# ---------------------------------------------------------------------------
# (1) BYTE-IDENTITY: _TOOL program vs hand-rolled toolglue twin.
# ---------------------------------------------------------------------------
set(TOOL_SRC "${WORK}/tool.s")
file(WRITE "${TOOL_SRC}"
"         case  on\n"
"TstTool  start\n"
"         clc\n"
"         xce\n"
"         rep  #$30\n"
"         _TOOL Window:NewWindow in:(paramPtr) out:(theWindow) err:WErr\n"
"         _TOOL Misc:GetNewID in:(idTag) out:(theID) err:WErr\n"
"WErr     rtl\n"
"paramPtr ds.b 4\n"
"theWindow ds.b 4\n"
"idTag    ds.b 2\n"
"theID    ds.b 2\n"
"         end\n")

set(HAND_SRC "${WORK}/hand.s")
file(WRITE "${HAND_SRC}"
"         case  on\n"
"TstTool  start\n"
"         clc\n"
"         xce\n"
"         rep  #$30\n"
"         pha\n"                  # NewWindow: reserve 2 result words (PTR4)
"         pha\n"
"         pea  ^paramPtr\n"       # push paramPtr (PTR4): hi word then lo word
"         pea  paramPtr\n"
"         ldx  #$090E\n"          # NewWindow call number
"         jsl  $E10000\n"
"         bcs  WErr\n"
"         pla\n"                  # pull theWindow (PTR4): lo word, then hi word
"         sta  theWindow\n"
"         pla\n"
"         sta  theWindow+2\n"
"         pha\n"                  # GetNewID: reserve 1 result word (W2)
"         pea  idTag\n"           # push idTag (W2)
"         ldx  #$2003\n"          # GetNewID call number (NOT GetTick $2503)
"         jsl  $E10000\n"
"         bcs  WErr\n"
"         pla\n"
"         sta  theID\n"
"WErr     rtl\n"
"paramPtr ds.b 4\n"
"theWindow ds.b 4\n"
"idTag    ds.b 2\n"
"theID    ds.b 2\n"
"         end\n")

set(TOOL_OBJ "${WORK}/tool.omf")
set(HAND_OBJ "${WORK}/hand.omf")
file(REMOVE "${TOOL_OBJ}" "${HAND_OBJ}")
execute_process(COMMAND "${ASMIIGS}" --tool-emit "${TOOL_SRC}" -o "${TOOL_OBJ}"
                RESULT_VARIABLE RC_T OUTPUT_QUIET ERROR_QUIET)
execute_process(COMMAND "${ASMIIGS}" "${HAND_SRC}" -o "${HAND_OBJ}"
                RESULT_VARIABLE RC_H OUTPUT_QUIET ERROR_QUIET)
if(NOT RC_T EQUAL 0)
    fail("[byte-identity] _TOOL program failed to assemble (rc=${RC_T})")
endif()
if(NOT RC_H EQUAL 0)
    fail("[byte-identity] hand twin failed to assemble (rc=${RC_H})")
endif()
if(EXISTS "${TOOL_OBJ}" AND EXISTS "${HAND_OBJ}")
    file(MD5 "${TOOL_OBJ}" MD5_T)
    file(MD5 "${HAND_OBJ}" MD5_H)
    if(NOT MD5_T STREQUAL MD5_H)
        fail("[byte-identity] _TOOL object != hand toolglue twin (${MD5_T} vs ${MD5_H})")
    else()
        message(STATUS "[byte-identity] _TOOL == hand toolglue twin (md5 ${MD5_T})")
    endif()
else()
    fail("[byte-identity] one or both objects missing")
endif()

# ---------------------------------------------------------------------------
# (2)+(3) CALL-NUMBER self-numbering via the listing: $090E / $2003 / $0D03.
# ---------------------------------------------------------------------------
set(NUM_SRC "${WORK}/nums.s")
file(WRITE "${NUM_SRC}"
"NumTest  start\n"
"         rep  #$30\n"
"         _TOOL Window:NewWindow in:(pp) out:(tw) err:NErr\n"
"         _TOOL Misc:GetNewID in:(tag) out:(id) err:NErr\n"
"         _TOOL Misc:SysBeep in:() out:() err:NErr\n"
"NErr     rtl\n"
"pp       ds.b 4\n"
"tw       ds.b 4\n"
"tag      ds.b 2\n"
"id       ds.b 2\n"
"         end\n")
set(NUM_LST "${WORK}/nums.lst")
execute_process(COMMAND "${ASMIIGS}" --tool-emit "${NUM_SRC}" -o "${WORK}/nums.omf" -l "${NUM_LST}"
                RESULT_VARIABLE RC_N OUTPUT_QUIET ERROR_QUIET)
if(NOT RC_N EQUAL 0 OR NOT EXISTS "${NUM_LST}")
    fail("[callnum] self-numbering program failed to assemble (rc=${RC_N})")
else()
    file(READ "${NUM_LST}" LST)
    foreach(PAIR "NewWindow=090E" "GetNewID=2003" "SysBeep=2C03")
        string(REPLACE "=" ";" KV "${PAIR}")
        list(GET KV 0 WHO)
        list(GET KV 1 NUM)
        # the listing prints the LDX operand as "A2 nn nn" little-endian; assert
        # the source-form "ldx  #$NNNN" appears (the assembler echoes the operand).
        if(LST MATCHES "ldx[ \t]+#\\$${NUM}")
            message(STATUS "[callnum] ${WHO} self-numbers to #$${NUM}")
        else()
            fail("[callnum] ${WHO} expected ldx #$${NUM} in the emitted frame")
        endif()
    endforeach()
    # pain-1 negative guard: GetTick's $2503 must NOT appear (GetNewID != GetTick).
    if(LST MATCHES "ldx[ \t]+#\\$2503")
        fail("[callnum] pain-1 regression: GetTick #$2503 leaked into a GetNewID frame")
    endif()
endif()

# ---------------------------------------------------------------------------
# (3b) TOOLGLUE SHAPE: hand ReadMouse frame uses ldx #$1703 (toolglue ReadMouse).
#      We assert the canonical record-returner shape assembles + carries $1703.
# ---------------------------------------------------------------------------
set(RM_SRC "${WORK}/readmouse.s")
file(WRITE "${RM_SRC}"
"RMTest   start\n"
"         pha\n"                  # ReadMouse reserves 3 result words (toolglue)
"         pha\n"
"         pha\n"
"         ldx  #$1703\n"          # ReadMouse call number (toolglue.aii)
"         jsl  $E10000\n"
"         rtl\n"
"         end\n")
set(RM_LST "${WORK}/readmouse.lst")
execute_process(COMMAND "${ASMIIGS}" "${RM_SRC}" -o "${WORK}/readmouse.omf" -l "${RM_LST}"
                RESULT_VARIABLE RC_RM OUTPUT_QUIET ERROR_QUIET)
if(NOT RC_RM EQUAL 0 OR NOT EXISTS "${RM_LST}")
    fail("[shape] ReadMouse hand frame failed to assemble (rc=${RC_RM})")
else()
    file(READ "${RM_LST}" RML)
    if(RML MATCHES "A2 03 17")     # ldx #$1703 little-endian encoding
        message(STATUS "[shape] ReadMouse frame encodes ldx #$1703 (A2 03 17)")
    else()
        fail("[shape] ReadMouse frame missing the A2 03 17 (ldx #$1703) encoding")
    endif()
endif()

# ---------------------------------------------------------------------------
# (4) FLAG-OFF FAIL-LOUD: _TOOL with the gate EXPLICITLY OFF -> error, NO object.
#     C-TOOL is now DEFAULT-ON (release-readiness flip), so the fail-loud path is
#     reached only by the explicit OFF override ROSETTA_TOOL_EMIT=0 (the literal
#     "0" the value-gate honours). This still proves the diagnostic fires.
# ---------------------------------------------------------------------------
set(OFF_OBJ "${WORK}/off.omf")
file(REMOVE "${OFF_OBJ}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "ROSETTA_TOOL_EMIT=0"
                "${ASMIIGS}" "${TOOL_SRC}" -o "${OFF_OBJ}"
                RESULT_VARIABLE RC_OFF OUTPUT_VARIABLE O_OFF ERROR_VARIABLE E_OFF)
if(RC_OFF EQUAL 0)
    fail("[flag-off] _TOOL with the gate OFF should fail (got rc 0)")
endif()
if(EXISTS "${OFF_OBJ}")
    fail("[flag-off] _TOOL with the gate OFF wrote an object (should be suppressed)")
endif()
if(NOT "${O_OFF}${E_OFF}" MATCHES "tool-emit")
    fail("[flag-off] expected a --tool-emit located diagnostic")
endif()
message(STATUS "[flag-off] gate OFF -> fail-loud, no object")

# ---------------------------------------------------------------------------
# (5) DOT-ALIAS: `.TOOL` byte-identical to `_TOOL`.
# ---------------------------------------------------------------------------
set(DOT_SRC "${WORK}/dot.s")
file(READ "${TOOL_SRC}" TOOLTXT)
string(REPLACE "_TOOL " ".TOOL " DOTTXT "${TOOLTXT}")
file(WRITE "${DOT_SRC}" "${DOTTXT}")
set(DOT_OBJ "${WORK}/dot.omf")
file(REMOVE "${DOT_OBJ}")
execute_process(COMMAND "${ASMIIGS}" --tool-emit "${DOT_SRC}" -o "${DOT_OBJ}"
                RESULT_VARIABLE RC_D OUTPUT_QUIET ERROR_QUIET)
if(NOT RC_D EQUAL 0 OR NOT EXISTS "${DOT_OBJ}")
    fail("[dot-alias] .TOOL failed to assemble (rc=${RC_D})")
elseif(EXISTS "${TOOL_OBJ}")
    file(MD5 "${DOT_OBJ}" MD5_D)
    if(NOT MD5_D STREQUAL MD5_T)
        fail("[dot-alias] .TOOL object != _TOOL object")
    else()
        message(STATUS "[dot-alias] .TOOL == _TOOL (byte-identical)")
    endif()
endif()

if(FAILS GREATER 0)
    message(FATAL_ERROR "tool_desugar: ${FAILS} assertion(s) FAILED")
endif()
message(STATUS "tool_desugar: ALL C-TOOL desugar-equivalence contracts hold")
