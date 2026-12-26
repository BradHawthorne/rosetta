#[==[
Scope contracts for PROC-local and @-cheap-local labels.

Ledger ASM-190 removed S-SCOPE (ROSETTA_SCOPE2 / --scope2) and its trampoline
(ROSETTA_SCOPE2_TRAMPOLINE): neither changed any output.  The contracts they
were written against stay:
  (B) a `cont01` defined in TWO PROCs, each branched-to intra-PROC, does not
      collapse to one symbol (ASM-FIX-003);
  (C) a GEQU defined in one assembly assembles and its global path is intact;
  (D) a forward @-ref defined later in its own scope binds LOCAL, never to a
      same-named far global;
  (E) a tightened forward conditional @-branch lands on its settled target.

Registered OUTSIDE the `asmiigs|liblink|linkiigs` ctest regex group (test name
`scope2`) so the golden 35/35 count is preserved (mirrors tool_desugar /
test_omf_records #31).
]==]
cmake_minimum_required(VERSION 3.10)

if(NOT DEFINED ASMIIGS)
    message(FATAL_ERROR "ASMIIGS must be defined")
endif()
if(NOT EXISTS "${ASMIIGS}")
    message(FATAL_ERROR "asmiigs binary not found: ${ASMIIGS}")
endif()

set(WORK "${CMAKE_CURRENT_BINARY_DIR}/_scope2")
file(MAKE_DIRECTORY "${WORK}")

set(FAILS 0)
macro(fail msg)
    message(WARNING "${msg}")
    math(EXPR FAILS "${FAILS}+1")
endmacro()

# ---------------------------------------------------------------------------
# A multi-PROC source: cont01 reused across PROCs + @-cheap-local per PROC.
# Two START segments so per-segment scoping is exercised.
# ---------------------------------------------------------------------------
set(SCOPE_SRC "${WORK}/scope.s")
file(WRITE "${SCOPE_SRC}"
"         case  on\n"
"Proc1    start\n"
"         rep   #$30\n"
"         ldx   #0\n"
"@loop    inx\n"
"         cpx   #4\n"
"         bne   @loop\n"
"cont01   nop\n"
"         bne   cont01\n"
"         rtl\n"
"         end\n"
"Proc2    start\n"
"         rep   #$30\n"
"         ldy   #0\n"
"@loop    iny\n"
"         cpy   #8\n"
"         bne   @loop\n"
"         nop\n"
"         nop\n"
"cont01   nop\n"
"         bne   cont01\n"
"         rtl\n"
"         end\n")

# ---------------------------------------------------------------------------
# (B) cont01 reused across PROCs does NOT collapse to one symbol. Drive a
#     listing and assert the two `bne cont01` sites tighten/resolve WITHIN their
#     own PROC: a same-PROC backward bne to a nop just above it must encode the
#     2-byte short form D0 FD (offset -3) — NOT a cross-PROC long/expanded form.
#     If cont01 collapsed to one global, Proc1's bne would target Proc2's cont01
#     (a forward, far target) and could not be the local D0 FD.
# ---------------------------------------------------------------------------
set(SCOPE_LST "${WORK}/scope.lst")
execute_process(COMMAND "${ASMIIGS}" "${SCOPE_SRC}" -o "${WORK}/scope2.omf" -l "${SCOPE_LST}"
                RESULT_VARIABLE RC_L OUTPUT_QUIET ERROR_QUIET)
if(NOT RC_L EQUAL 0 OR NOT EXISTS "${SCOPE_LST}")
    fail("[B] listing assemble failed (rc=${RC_L})")
else()
    file(READ "${SCOPE_LST}" LST)
    # Both PROCs have a `bne cont01` to a nop immediately preceding it (one byte),
    # so the resolved short branch is D0 FD (BNE, -3). Count the occurrences: a
    # correct per-PROC scope yields TWO local D0 FD backward branches.
    string(REGEX MATCHALL "D0 FD" HITS "${LST}")
    list(LENGTH HITS NHITS)
    if(NHITS GREATER_EQUAL 2)
        message(STATUS "[B] cont01 reused across PROCs resolves per-PROC (${NHITS} local D0 FD backward branches)")
    else()
        fail("[B] cont01 cross-PROC scoping broke: expected >=2 local D0 FD bne, got ${NHITS} (label collapsed?)")
    endif()
endif()

# ---------------------------------------------------------------------------
# (C) Synthetic 3rd-party GEQU object: a GEQU (exported global equate) defined in
#     one assembly assembles cleanly (the global, unscoped symbol path).
# ---------------------------------------------------------------------------
set(GEQU_DEF "${WORK}/geqdef.s")
file(WRITE "${GEQU_DEF}"
"VENDOR_CONST geq2 \$1234\n"
"GeqMod   start\n"
"         lda   #VENDOR_CONST\n"
"         rtl\n"
"         end\n")
set(GEQU_DEF_OBJ "${WORK}/geqdef.omf")
file(REMOVE "${GEQU_DEF_OBJ}")
execute_process(COMMAND "${ASMIIGS}" "${GEQU_DEF}" -o "${GEQU_DEF_OBJ}"
                RESULT_VARIABLE RC_GD OUTPUT_VARIABLE O_GD ERROR_VARIABLE E_GD)
if(NOT RC_GD EQUAL 0 OR NOT EXISTS "${GEQU_DEF_OBJ}")
    # GEQU keyword form may differ; accept a plain GEQU spelling as a fallback.
    file(WRITE "${GEQU_DEF}"
"VENDOR_CONST geqU \$1234\n"
"GeqMod   start\n"
"         lda   #VENDOR_CONST\n"
"         rtl\n"
"         end\n")
    execute_process(COMMAND "${ASMIIGS}" "${GEQU_DEF}" -o "${GEQU_DEF_OBJ}"
                    RESULT_VARIABLE RC_GD OUTPUT_QUIET ERROR_QUIET)
endif()
if(NOT RC_GD EQUAL 0 OR NOT EXISTS "${GEQU_DEF_OBJ}")
    fail("[C] GEQU-defining object failed to assemble (rc=${RC_GD})")
else()
    message(STATUS "[C] synthetic GEQU object assembles")
endif()

# ---------------------------------------------------------------------------
# (D) @-local parentage: a forward @-ref binds its own scope.
#     A forward @-ref that IS defined later in its OWN cheap-local scope must
#     RESOLVE TO THAT LOCAL definition — it must NEVER be promoted to a same-named
#     GLOBAL/enclosing symbol (the crash-oracle mis-resolution this fixes).
#
#     Construct: a GLOBAL `here` (a far EQU) AND a per-PROC forward @-local `@here`
#     defined a few bytes later in the same PROC. The intra-PROC `bra @here` must
#     resolve to the LOCAL `@here` (near, +2) — encoded as the 2-byte short branch
#     `80 02`, which is only possible if it binds LOCAL. Had the SF_FIXED policy
#     wrongly promoted @here to the far GLOBAL `here`, the branch could NOT be a
#     near 2-byte short. We assert BOTH @-refs encode their LOCAL short forms under
#     trampoline-ON: `80 02` (forward bra) AND `D0 FA` (backward bne).
# ---------------------------------------------------------------------------
set(TRAMP_SRC "${WORK}/tramp.s")
file(WRITE "${TRAMP_SRC}"
"here     equ   \$8000\n"        # a FAR same-named GLOBAL — the promotion trap
"PRig     start\n"
"         rep   #\$30\n"
"         lda   #0\n"
"         bra   @here\n"        # forward @-ref...
"         nop\n"
"         nop\n"
"@here    inc   a\n"            # ...DEFINED LATER IN ITS OWN SCOPE -> bind LOCAL
"         cmp   #4\n"
"         bne   @here\n"        # backward @-ref to the same local
"         rtl\n"
"         end\n")
set(TR_LST "${WORK}/tramp_on.lst")
file(REMOVE "${TR_LST}")
# trampoline ON: the forward @here is defined later IN ITS OWN SCOPE, so the cc65
# SF_FIXED policy binds it LOCAL (no-later-same-scope-def is FALSE here -> never
# promote, even though a far GLOBAL `here` exists). The @-relax then tightens the
# now-near forward ref to the 2-byte short form.
execute_process(COMMAND ${CMAKE_COMMAND} -E env
                        ASM_RELAX_BRANCHES=1
                        "${ASMIIGS}" "${TRAMP_SRC}" --relax-branches
                        -o "${WORK}/tramp_on.omf" -l "${TR_LST}"
                RESULT_VARIABLE RC_TRON OUTPUT_QUIET ERROR_QUIET)
if(NOT RC_TRON EQUAL 0 OR NOT EXISTS "${TR_LST}")
    fail("[D] trampoline-ON assemble failed (rc=${RC_TRON})")
else()
    file(READ "${TR_LST}" TLST)
    # Forward `bra @here` must be the LOCAL short branch 80 02 (BRA, +2). A promotion
    # to the far GLOBAL `here` ($8000) could never encode as a near 2-byte short.
    string(REGEX MATCHALL "80 02" FWD "${TLST}")
    list(LENGTH FWD NFWD)
    # Backward `bne @here` must be the LOCAL short D0 FA (BNE, -6 to @here).
    string(REGEX MATCHALL "D0 FA" BWD "${TLST}")
    list(LENGTH BWD NBWD)
    if(NFWD GREATER_EQUAL 1 AND NBWD GREATER_EQUAL 1)
        message(STATUS "[D] trampoline @-local: forward-ref-defined-later binds LOCAL (bra=80 02, bne=D0 FA) — NOT promoted to the far GLOBAL `here`")
    else()
        fail("[D] trampoline-ON mis-resolved @here (fwd 80 02 x${NFWD}, bwd D0 FA x${NBWD}) — a forward @-local defined later in its own scope was promoted to the GLOBAL instead of binding LOCAL")
    endif()
endif()

# ---------------------------------------------------------------------------
# (E) FORWARD-CONDITIONAL @-RELAX LAYOUT CONSISTENCY (the crash-oracle class,
#     standing regression for ASM-FIX-004).
#
#     A forward CONDITIONAL @-branch is reserved long on pass-1 (inverted Bcc
#     over BRL = 5 bytes) and TIGHTENED to a 2-byte short Bcc on pass-2 once the
#     target proves in range.  That -3 tighten shifts the branch's OWN forward
#     target (and all downstream same-segment labels) by 3.  The crash oracle
#     (PRO.FST / Finder boot) caught a class where the relax DECISION and the
#     pass-2 EMISSION disagreed about the settled target by exactly that 3 bytes
#     (the `[RLX] tgt=$43` vs `[P2BR] val=$40` skew).  The 200-frame load gate is
#     BLIND to it (the FST loads fine; the fault is a *runtime* control transfer),
#     so this asserts the INVARIANT directly at the byte level: a tightened
#     forward-conditional @-branch must emit the 2-byte short form whose
#     displacement lands EXACTLY on the settled target, AND a label placed right
#     after the tightened branch must hold the settled (post-tighten) value — no
#     pass-1/pass-2 phase skew.
#
#     Construct: `bcs @store` forward over a 3-byte `adc #imm` to `@store` (mirrors
#     the ProDOS.FST `dow_convert` neighborhood that seeded the crash).  With the
#     5-byte reservation the target sits +3 past where it settles; after the
#     tighten the short BCS must encode displacement +3 (skip the `adc`), i.e.
#     `B0 03`, landing on `@store`.  A phase-skewed emit would encode +6 (`B0 06`,
#     the stale 5-byte-layout displacement) and run past the target.
# ---------------------------------------------------------------------------
set(FCOND_SRC "${WORK}/fcond.s")
file(WRITE "${FCOND_SRC}"
"         case  on\n"
"FwdProc  start\n"
"         longa on\n"
"         lda   #0\n"
"         cmp   #\$40\n"
"         bcs   @store\n"      # forward conditional @-local (reserved 5, tightens to 2)
"         adc   #100\n"        # longa on -> 3 bytes (69 64 00); @store is +3 past the bcs
"@store   sta   \$02F9\n"      # the settled target; tightened BCS must land here (+3)
"         rtl\n"
"         end\n")
set(FC_LST "${WORK}/fcond_on.lst")
file(REMOVE "${FC_LST}")
execute_process(COMMAND ${CMAKE_COMMAND} -E env
                        ASM_RELAX_BRANCHES=1
                        "${ASMIIGS}" "${FCOND_SRC}" --relax-branches
                        -o "${WORK}/fcond_on.omf" -l "${FC_LST}"
                RESULT_VARIABLE RC_FC OUTPUT_QUIET ERROR_QUIET)
if(NOT RC_FC EQUAL 0 OR NOT EXISTS "${FC_LST}")
    fail("[E] forward-conditional @-relax assemble failed (rc=${RC_FC})")
else()
    file(READ "${FC_LST}" FCL)
    # Tightened short BCS must be B0 03 (lands on @store, skipping the 3-byte adc).
    string(REGEX MATCHALL "B0 03" FOK "${FCL}")
    list(LENGTH FOK NFOK)
    # The phase-skew failure mode emits B0 06 (stale 5-byte-layout displacement).
    string(REGEX MATCHALL "B0 06" FBAD "${FCL}")
    list(LENGTH FBAD NFBAD)
    if(NFOK GREATER_EQUAL 1 AND NFBAD EQUAL 0)
        message(STATUS "[E] forward-conditional @-relax layout-consistent: tightened BCS = B0 03 settles on @store (no pass-1/pass-2 +3 phase skew)")
    else()
        fail("[E] forward-conditional @-relax PHASE SKEW: expected settled BCS B0 03 (got B0 03 x${NFOK}, stale B0 06 x${NFBAD}) — relax decision and pass-2 emit disagree on the settled target")
    endif()
endif()

if(FAILS GREATER 0)
    message(FATAL_ERROR "scope2: ${FAILS} assertion(s) FAILED")
endif()
message(STATUS "scope2: ALL scope contracts hold (cont01 per-PROC, GEQU assembles, forward @-local binds local, forward-conditional @-relax layout-consistent)")
