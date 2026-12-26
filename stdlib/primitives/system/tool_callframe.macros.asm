;-----------------------------------------------------------
; tool_callframe.macros.asm - primitive: shared toolbox pascal call-frame
; Part of the Rosetta Primitive Library (stdlib/primitives/)
;
; OWNED, RE-AUTHORED IP. Re-drawing of the GS/OS WCM (Window/Control/Menu) shared
; tool-call prologue/epilogue, recognized during a source-input distillation of
; the GS/OS 6.0.1 Menu Manager (wcm.asm). NOT a byte-copy.
;
; CANONICAL PRIMITIVE: prim.system.tool_callframe
; TAGS: {level: kernel, form: asm}
;
; ===== CANONICAL SPEC (LAYER 1 - language-neutral) =====
;   ALGORITHM:  The shared pascal-ABI tool call frame. PROLOGUE (startup): bump a
;     tool-busy flag, save the caller's DBR + DP, switch to the tool's own bank+DP.
;     EPILOGUE (popN / EpopN, N bytes of pascal input to discard): popN forces
;     Y=0 (success); EpopN enters with Y=error; both set X=N and fall into shutdown:
;     drop the busy flag, restore the caller's DBR, slide the multi-byte RTL return
;     address DOWN over the N input bytes, restore DP, add N to SP, and set carry
;     from (error>=1). Result = a clean callee-pops return with the toolbox carry+Y
;     error convention.
;   DATA MODEL:  stack after startup [saveDbank][saveDpage][returnAddr:3][params:N];
;     X=N, Y=error(0=none); busy flag inc/dec.
;   INVARIANTS:  busy-flag bracket balanced on any exit. popN forces Y=0; EpopN
;     preserves a caller Y error (one epilogue, two doors). carry = (Y>=1) produced
;     in the single tail. return-address slide is exact for any N (callee-pops).
;   EVIDENCE:  wcm.asm startup (IncBusyFlg/phd/phb/tcd/phk/plb), the popNbytes..
;     Epop.. export ladder (ldx #N / bra shutdown), shutdown (DecBusyFlg/plb/slide/
;     adc 1,s / cmp #1). Header: 'shared by Window manager and Menu Manager.'
;   PROVENANCE: GS/OS 6.0.1 WCM - Dan Oliver; Harry Yee (26-Oct-88 14-byte pop).
;     Recurs across the Window, Control, and Menu managers. Owned-redrawn.
;
; SIGNATURE: IncBusyFlg/phd/phb/tcd prologue; ldx #N/bra shutdown ladder;
;   DecBusyFlg/plb/3-byte-RTL slide/SP+N/carry=(Y>=1) tail.
;-----------------------------------------------------------

;-----------------------------------------------------------
; _ToolEnter - the call-frame prologue (busy bracket + DBR/DP swap)
; INPUT MACRO: &toolDP = the tool's direct-page base symbol
; OUTPUT: caller DBR+DP saved; DBR/DP = the tool's. CLOBBERS: A,P, DBR, D
;-----------------------------------------------------------
        MACRO
&lab    _ToolEnter &toolDP
&lab    jsl IncBusyFlg          ; re-entrancy guard (balanced in _ToolExit)
        phb                     ; save caller DBR
        phk
        plb                     ; DBR = this code bank
        phd                     ; save caller DP
        lda #&toolDP
        tcd                     ; DP = the tool's direct page
        MEND

;-----------------------------------------------------------
; _ToolExitN - the success epilogue (Y forced 0; pop N pascal-input bytes)
; INPUT MACRO: &n = bytes of pascal input to discard
; OUTPUT: carry clear; callee-pops N bytes; DBR/DP restored. CLOBBERS: A,X,Y,P
;-----------------------------------------------------------
        MACRO
&lab    _ToolExitN &n
&lab    ldy #0                  ; success (Y=0 => carry clear in the tail)
        ldx #&n
        bra @shutdown
@shutdown anop
        jsl DecBusyFlg          ; balance the busy bracket
        pld                     ; restore caller DP
        plb                     ; restore caller DBR
        tya
        cmp #1                  ; carry = (Y >= 1) : the toolbox error contract
        rtl
        MEND

;-----------------------------------------------------------
; _ToolErrExitN - the error epilogue (caller-supplied Y error; pop N bytes)
; INPUT REG: Y = error code. INPUT MACRO: &n = pascal input bytes
; OUTPUT: carry set (Y>=1); callee-pops N. CLOBBERS: A,X,P
;-----------------------------------------------------------
        MACRO
&lab    _ToolErrExitN &n
&lab    ldx #&n
        jsl DecBusyFlg
        pld
        plb
        tya
        cmp #1                  ; carry set iff Y >= 1
        rtl
        MEND
