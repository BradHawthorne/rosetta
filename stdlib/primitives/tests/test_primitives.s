;-----------------------------------------------------------
; test_primitives.s - assembly + double-expansion test for the
; primitive library. The syntax/expansion oracle for owned macros:
; it must ASSEMBLE clean (asmiigs), and every primitive must expand at
; least twice (proving macro-scoped local labels are collision-free).
;
;   asmiigs tests/test_primitives.s -I <stdlib-root> -o test_primitives.omf
;
; PASS = asmiigs exits 0. (Behavioral execution tests run under an emulator
; are out of scope for this harness;
; correctness of each idiom is argued in its doc + the recovery evidence.)
;-----------------------------------------------------------

        MACHINE 65816
        LONGA   ON
        LONGI   ON

        INCLUDE 'primitives/primitives.macros.asm'

src     equ $20             ; DP 16-bit source pointer
dst     equ $22             ; DP 16-bit destination pointer
mcand   equ $30
mplr    equ $32
prod    equ $34
tmp     equ $38
pb_ptr  equ $40             ; DP long pointer to a class-1 parameter block
pcount  equ $44             ; supplied-parameter count word

; a class-1 parameter-block record shape (offsets for the pblock test)
p       record 0
p_flags ds.w 1
p_dirid ds.l 1
        endr

        ORG $2000

test_blockmove
        _BlockMovePages src,dst,$04
        _BlockMoveBytes src,dst,$10
        _BlockMovePagesDown src,dst,$02
        ; second expansion proves local-label uniqueness
        _BlockMovePages src,dst,$01
        ; separate ABI: native 65816 hardware block move (MVN/MVP)
        _BlockMoveNative $00,$E1
        _BlockMoveNative $00,$E1
        _BlockMoveNativeDown $01,$E1

test_mul
        _Mul16x16 mcand,mplr,prod,tmp
        _Mul16x16 mcand,mplr,prod,tmp
        _Mul8x8 mcand,mplr,prod,tmp

; ---- io kernels: prim.io.pblock_field, prim.io.call_dispatch ----
test_pblock
        _PBGetW pb_ptr,p.p_flags        ; read a word field
        _PBPutW pb_ptr,p.p_flags        ; write it back
        _PBGetL pb_ptr,p.p_dirid        ; read a long field (A=lo, X=hi)
        _PBCount pcount,pb_done          ; supplied-parameter seam
        ; second expansion proves local-label uniqueness (the _PBGetL @-label)
        _PBGetL pb_ptr,p.p_dirid
        _PBCount pcount,pb_done
pb_done

        rts

test_dispatch
        ; _CallDispatch jumps (does not return); placed past the rts so the
        ; assembler still expands + checks it without executing in the test.
        _CallDispatch disp_tbl,disp_max,disp_err
        ; second expansion proves macro re-use is clean
        _CallDispatch disp_tbl,disp_max,disp_err
disp_err
        rts
disp_tbl
        dc.w test_pblock        ; call #1
        dc.w test_dispatch      ; call #2
disp_end
disp_max equ disp_end-disp_tbl

; ---- pass-1 wave-1 asm kernels (GS/OS leg) ----
lock_count        equ $50
mm_lock_all_os    equ $E12000     ; stub vector for the assemble test
mm_unlock_all_os  equ $E12004
IncBusyFlg        equ $E10064
DecBusyFlg        equ $E10068
xl_tbl            equ disp_tbl
val               equ $60         ; DP 32-bit value pair for the reloc shift/store
dstp              equ $64         ; DP long patch target
pbase             equ $68         ; DP word page base
ploc              equ $6A         ; DP long running patch location
tref              equ $6E         ; DP long table ref

test_errcode_xlate
        lda #3
        _XlateSat xl_tbl,$04,$14
        sec
        lda #$11
        _UnfutzErr
        rts

test_memlock
        _ForceLock 1
        _ForceUnlock 1
        _ForceLock 0            ; the elision path (build flag 0)
        _ForceUnlock 0
        rts

test_bounded_lookup
        lda #11
        _BoundedLookup 10,3,xl_tbl,$0211
        lda #12
        _BoundedLookup 10,3,xl_tbl,$0211
        rts

test_bsearch
        lda #40
        _BSearchHalf
        _BSearchCutoff 16,bs_lin
        lda #20
        _BSearchHalf
        _BSearchCutoff 16,bs_lin
bs_lin  rts

test_tool_callframe
        _ToolEnter $0100
        ldy #0
        _ToolExitN 8
test_tool_callframe2
        _ToolEnter $0100
        ldy #5
        _ToolErrExitN 4

test_tool_dispatch
        lda #2
        _ToolLevelIndex tref,td_bad
        lda #3
        _ToolLevelIndex tref,td_bad
td_bad  rts

test_reloc
        lda #$00F0
        _RelocShift val          ; the -16 bank-extract special
        lda #4
        _RelocShift val          ; positive (logical left)
        lda #$FFFC               ; -4 (arithmetic right)
        _RelocShift val
        _RelocStoreBytes val,dstp,2
        _RelocStoreBytes val,dstp,3
        rts

test_super
        lda #$80
        _SuperPatchLoc pbase,ploc
        lda #$05
        _SuperTypeBytes $02
        lda #$25
        _SuperTypeBytes $02
        rts

; ---- two-layer note ----
; This harness exercises the {form: asm} kernels. SPEC-PRIMARY entries (e.g.
; prim.hi.defproc_dispatch, {level: hi-behavior, form: spec-only}) carry NO asm
; artifact yet — their LAYER-1 canonical SPEC lives at hi/<name>.spec.md and the
; cciigs-C / pciigs-Pascal / asm impl is filled ON DEMAND (then a case is added
; here for any asm form). See INDEX.md + docs/ADR-0001-primitive-form.md.
