;-----------------------------------------------------------
; tool_dispatch.macros.asm - primitive: two-level toolbox dispatch core
; Part of the Rosetta Primitive Library (stdlib/primitives/)
;
; OWNED, RE-AUTHORED IP. Re-drawing of the GS/OS Tool Locator $E10000 two-level
; dispatcher, recognized during a source-input distillation of the GS/OS 6.0.1
; Tool Locator (tl.asm). NOT a byte-copy.
;
; CANONICAL PRIMITIVE: prim.system.tool_dispatch
; TAGS: {level: kernel, form: asm}
; RELATED: prim.io.call_dispatch (single-level bounded jmp); this is the TWO-LEVEL
;   TPT->FPT dispatcher with WAP injection - the contract owned surfaces (IntMath)
;   install against via SetTSPtr.
;
; ===== CANONICAL SPEC (LAYER 1 - language-neutral) =====
;   ALGORITHM:  A TWO-LEVEL indirect call. The caller loads X = FuncNum*256 +
;     ToolSetNum and JSLs the fixed dispatch vector. The dispatcher (1) forces full
;     native mode (REP #$30); (2) LEVEL 1 - index the Tool Pointer Table by
;     ToolSetNum (mask, reject 0 = BadTSNum, bounds-check vs the table count, *4)
;     to fetch the tool's Function Pointer Table pointer AND its Work-Area Pointer
;     (WAP) from the parallel WAP table; (3) LEVEL 2 - index the FPT by FuncNum
;     (mask, reject 0 = BadFuncNum, bounds-check, *4) to fetch the function address
;     (stored as addr-1, RTL bias); (4) deliver the WAP in A(lo)/Y(hi), leave the
;     call# in X, and RTL straight INTO the function. Bad TS/Func -> carry set, A=err.
;   DATA MODEL:  X-in = FuncNum:TSNum. TPT/FPT = {count : DC.L, then DC.L slots};
;     FPT slots = (func-1). WAP table = parallel work-area longs keyed by TSNum.
;     Two table sets (System / User) selected by entry point.
;   INVARIANTS:  TSNum/FuncNum bounds-checked BEFORE any deref (BadTSNum/BadFuncNum).
;     Entries stored as addr-1 (RTL increments the pulled PC). REP #$30 mandatory.
;     WAP delivered A/Y by ABI. The fabricated frame keeps param depth invariant
;     across the entry points. bus_direction = RESULT-RETURNING (pure reg/stack).
;   EVIDENCE:  tl.asm TheDispatcher/TheU_Dispatcher; the $E10000 RealDispatch
;     JumpTable copied to RAM by SpecialInit; the IntMath owned surfaces dispatch
;     THROUGH this routine (the contract their re-impls satisfy).
;   PROVENANCE: GS/OS 6.0.1 Tool Locator tl.asm - Steven Glass (original); Andy
;     Stadler (09-Jul-88 stack-frame cycle optimization). Owned-redrawn.
;
; SIGNATURE: rep #$30 ; TSNum mask/0-reject/bound/*4 -> FPT+WAP ; FuncNum mask/
;   0-reject/bound/*4 -> (func-1) ; WAP->A/Y ; rtl into func-1.
;-----------------------------------------------------------

;-----------------------------------------------------------
; _ToolLevelIndex - one dispatch level: mask, reject-0, bounds-check, scale *4
; INPUT REG:  A = raw selector (FuncNum or ToolSetNum, in the low byte)
; INPUT MACRO: &tblRef = DP long ptr to {count:DC.L, entries:DC.L...}; &badlbl
; OUTPUT: Y = (index*4) ready to read [&tblRef],y ; or branches to &badlbl
; CLOBBERS: A,Y,P
;-----------------------------------------------------------
        MACRO
&lab    _ToolLevelIndex &tblRef,&badlbl
&lab    and #$00FF              ; isolate the selector byte
        beq &badlbl            ; 0 is illegal (BadTSNum / BadFuncNum)
        cmp [&tblRef]          ; vs the table's leading count
        bcs &badlbl            ; out of range -> bad
        asl a
        asl a                   ; *4 (long entries)
        tay
        MEND
