#[==[
Segment-relative relocation-offset gate (reloc_segrel).

Regression test for the audit fix: OMF relocation-record offsets must be
SEGMENT-DATA-RELATIVE (0-based within the segment body), NOT the
load-address-biased running PC.  For a nonzero-ORG segment the old code recorded
`gen->pc - operand_size` (== org + data_cursor - operand_size), so every fixup in
an ORG'd PROC was recorded org bytes too deep — past the (much shorter) segment
body.  liblink's ll_reloc_site_in_bounds requires `offset <= data_len`, i.e. a
segment-relative offset, so the biased value is wrong on the linked path.

Fixture: a segment ORG'd at $8000 with same-segment relocatable references —
an instruction operand (`lda lbl`, codegen.c main reloc path) and two `dc a4'lbl'`
address words (dir_data.c DC/aN reloc path).  The dc a4 fixups land at segment
bytes 3 and 7; the instruction-operand fixup at byte 1.  The buggy build records
them org-biased ($8003=32771, $8007=32775, $8001=32769 — all in the $80xx / 327xx
range).

Hard assertions (dumpiigs --json):
  1. a reloc offset of exactly 3 is present   (first  dc a4, byte-exact)
  2. a reloc offset of exactly 7 is present   (second dc a4, byte-exact)
  3. NO reloc offset in the org-biased 327xx range is present (covers the
     instruction-operand fixup and both dc a4 fixups)
The dc a4 relocs are emitted unconditionally, so 1/2 are deterministic; assertion
3 also proves the codegen.c instruction-operand path is segment-relative.

A SECOND fixture (Test2, ORG $9000) exercises the DIR_DL4 path directly — two
`dc.l lbl2` 4-byte POINTER fields (the FST `DC.L appl_call` / System Loader
`CallTable: DC.L ...` shape).  Their fixups land at segment bytes 6 and 10:
  4. a reloc offset of exactly 6 is present    (first  DC.L, byte-exact)
  5. a reloc offset of exactly 10 is present   (second DC.L, byte-exact)
  6. NO reloc offset in the org-biased 368xx range ($9006/$900A) is present.
Assertion 6 is the residual gate: the DIR_DL4 reloc-emission sites
(dir_data.c 748/754/757) formerly passed the raw load-biased gen->pc, so this
FAILS before and PASSES after the segment-relative correction is applied there.

Registered under the name `reloc_segrel`, OUTSIDE the asmiigs|liblink|linkiigs
golden-count regex group, mirroring gsosrec_reloc / tool_desugar.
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

set(WORK "${CMAKE_CURRENT_BINARY_DIR}/_reloc_segrel")
file(MAKE_DIRECTORY "${WORK}")

set(FAILS 0)
macro(fail msg)
    message(WARNING "${msg}")
    math(EXPR FAILS "${FAILS}+1")
endmacro()

# A relocatable-reference segment loaded at a nonzero ORG.  `lbl` sits at the
# segment base ($8000); every reference resolves to it.
set(SRC "${WORK}/reloc_segrel.s")
file(WRITE "${SRC}"
"Test     start\n"
"         org   $8000\n"
"lbl      lda   lbl\n"
"         dc    a4'lbl'\n"
"         dc    a4'lbl'\n"
"         end\n")

set(OBJ "${WORK}/reloc_segrel.omf")
execute_process(COMMAND "${ASMIIGS}" "${SRC}" -o "${OBJ}"
                RESULT_VARIABLE RC OUTPUT_QUIET ERROR_QUIET)
if(NOT RC EQUAL 0 OR NOT EXISTS "${OBJ}")
    fail("[assemble] nonzero-ORG reloc fixture failed to assemble (rc=${RC})")
else()
    execute_process(COMMAND "${DUMPIIGS}" --json "${OBJ}"
                    OUTPUT_VARIABLE DUMP RESULT_VARIABLE RC_D)
    if(NOT RC_D EQUAL 0)
        fail("[dump] dumpiigs failed on the reloc fixture (rc=${RC_D})")
    else()
        # (1) first dc a4 fixup at the segment-relative byte 3.
        if(DUMP MATCHES "\"offset\":3,")
            message(STATUS "[dc.a4] first address-word reloc offset is segment-relative (3)")
        else()
            fail("[dc.a4] expected a segment-relative dc a4 reloc offset of 3\n${DUMP}")
        endif()
        # (2) second dc a4 fixup at the segment-relative byte 7.
        if(DUMP MATCHES "\"offset\":7,")
            message(STATUS "[dc.a4] second address-word reloc offset is segment-relative (7)")
        else()
            fail("[dc.a4] expected a segment-relative dc a4 reloc offset of 7\n${DUMP}")
        endif()
        # (3) NO reloc may carry the org-biased $80xx offset (327xx decimal:
        #     $8001=32769, $8003=32771, $8007=32775 are the buggy values).  This
        #     also covers the codegen.c instruction-operand fixup.
        if(DUMP MATCHES "\"offset\":327")
            fail("[biased] a load-address-biased reloc offset (org $8000 + rel) survived\n${DUMP}")
        else()
            message(STATUS "[biased] no org-biased reloc offsets present (instr + dc a4)")
        endif()
        # Informational: the instruction-operand fixup, when emitted, is at byte 1.
        if(DUMP MATCHES "\"offset\":1,")
            message(STATUS "[instr] operand reloc offset is segment-relative (1)")
        endif()
    endif()
endif()

# ---------------------------------------------------------------------------
# DC.L (DIR_DL4) coverage — the EXACT motivating shape.  The audit fix's
# residual was that the DC.L / DL / LONG / ADRL 4-byte reloc-emission sites
# (dir_data.c 748/754/757) still recorded the RAW load-biased gen->pc while the
# DC.W bare path (521) had been corrected.  A `DC.L samelabel` pointer field —
# the FST dispatch `DC.L appl_call`, the System Loader `CallTable: DC.L ...` —
# in a nonzero-ORG GS/OS segment therefore recorded an org-biased fixup offset.
#
# Fixture: a segment ORG'd at $9000.  `lbl2` sits at the base; 6 reserved bytes
# push the two `dc.l lbl2` pointer words to segment-relative bytes 6 and 10.
# The buggy build records them org-biased ($9006=36870, $900A=36874 — the
# "offset":368xx range).  The fixed build records 6 and 10.
set(SRC2 "${WORK}/reloc_segrel_dcl.s")
file(WRITE "${SRC2}"
"Test2    start\n"
"         org   $9000\n"
"lbl2     ds    6\n"
"         dc.l  lbl2\n"
"         dc.l  lbl2\n"
"         end\n")

set(OBJ2 "${WORK}/reloc_segrel_dcl.omf")
execute_process(COMMAND "${ASMIIGS}" "${SRC2}" -o "${OBJ2}"
                RESULT_VARIABLE RC2 OUTPUT_QUIET ERROR_QUIET)
if(NOT RC2 EQUAL 0 OR NOT EXISTS "${OBJ2}")
    fail("[assemble] nonzero-ORG DC.L reloc fixture failed to assemble (rc=${RC2})")
else()
    execute_process(COMMAND "${DUMPIIGS}" --json "${OBJ2}"
                    OUTPUT_VARIABLE DUMP2 RESULT_VARIABLE RC_D2)
    if(NOT RC_D2 EQUAL 0)
        fail("[dump] dumpiigs failed on the DC.L reloc fixture (rc=${RC_D2})")
    else()
        # (4) first DC.L pointer fixup at the segment-relative byte 6.
        if(DUMP2 MATCHES "\"offset\":6,")
            message(STATUS "[dc.l] first DC.L pointer reloc offset is segment-relative (6)")
        else()
            fail("[dc.l] expected a segment-relative DC.L reloc offset of 6\n${DUMP2}")
        endif()
        # (5) second DC.L pointer fixup at the segment-relative byte 10.
        if(DUMP2 MATCHES "\"offset\":10,")
            message(STATUS "[dc.l] second DC.L pointer reloc offset is segment-relative (10)")
        else()
            fail("[dc.l] expected a segment-relative DC.L reloc offset of 10\n${DUMP2}")
        endif()
        # (6) NO DC.L reloc may carry the org-biased $90xx offset (368xx decimal:
        #     $9006=36870, $900A=36874 are the buggy DIR_DL4 values).  This is the
        #     residual gate — FAILS on the raw-gen->pc build, PASSES once the
        #     segment-relative correction reaches lines 748/754/757.
        if(DUMP2 MATCHES "\"offset\":368")
            fail("[dc.l biased] an org-biased DC.L reloc offset (org $9000 + rel) survived\n${DUMP2}")
        else()
            message(STATUS "[dc.l biased] no org-biased DC.L reloc offsets present")
        endif()
    endif()
endif()

if(FAILS GREATER 0)
    message(FATAL_ERROR "reloc_segrel: ${FAILS} assertion(s) FAILED")
endif()
message(STATUS "reloc_segrel: OMF reloc offsets are segment-data-relative")
