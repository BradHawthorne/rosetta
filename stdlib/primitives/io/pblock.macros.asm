;-----------------------------------------------------------
; pblock.macros.asm - primitive: GS/OS class-1 parameter-block field access
; Part of the Rosetta Primitive Library (stdlib/primitives/)
;
; OWNED, RE-AUTHORED IP. A clean, parameterized re-drawing of a technique
; RECOGNIZED across the GS/OS 6.0.1 system source during a source-input
; distillation of the AppleShare FST. It is NOT a byte-copy of any source;
; it is the understood idiom redrawn into our macro form (the font-redraw posture).
;
; CANONICAL PRIMITIVE: prim.io.pblock_field
; TAGS: {level: kernel, form: asm}   (hot indexed-indirect field read/write -> asm kernel)
;
; ===== CANONICAL SPEC (LAYER 1 - language-neutral, ISA-neutral, durable) =====
;   ALGORITHM:  A GS/OS file-system call hands the FST a pointer to a CLASS-1
;     parameter block: a record whose fields are at fixed byte offsets from the
;     block base. The base pointer lives in a direct-page long pointer. A field
;     is reached by loading the field's record offset into the index register
;     and addressing the block INDIRECT-LONG-INDEXED (the pointer may name any
;     bank). The first record word of a class-1 block is `pcount` (the count of
;     parameters the caller actually supplied), which the FST decrements as it
;     consumes optional trailing parameters and tests for zero to stop early.
;   DATA MODEL:  pb_ptr = direct-page long pointer (3 bytes used: lo,hi,bank) to
;     the caller's parameter record. `record`/`ds` declares each field at its
;     byte offset; `p.field` is the symbolic offset. Reads/writes are 16-bit
;     (one word) or 32-bit (two words: low word then high word at +2).
;   INVARIANTS:  the FST NEVER assumes a field is present - it tests `pcount`
;     (supplied-parameter count) before touching an optional field, so an old
;     short call and a new long call share one code path. A returned value is
;     written back through the SAME indirect-long-indexed store (the block is
;     the caller's, in the caller's bank). Field offsets come from the record
;     declaration, never hard-coded magic numbers.
;   EVIDENCE:  recognized as the uniform field-access idiom across the AppleShare
;     FST calls (ChangePath/Create/GetInfo/JudgeName ...): each does
;     `ldy #p.field` / `lda [pb_ptr],y` then `dec pcount` / `beq done` to honor
;     the supplied-parameter count. Correctness argued from the
;     test-pcount-before-touch invariant (the GS/OS optional-parameter contract).
;   PROVENANCE: GS/OS 6.0.1 AppleShare FST - Mark Day (MSD), maint. David A.
;     Lyons (DAL); class-1 param-block field access idiom. Source-input
;     distillation.
;
; SIGNATURE (recognition fingerprint):
;   - direct-page LONG pointer to a caller-owned record (any bank)
;   - `ldy #p.field` (symbolic record offset) then `lda [pb_ptr],y` / `sta [pb_ptr],y`
;   - 32-bit field = low word at +0, high word at +2
;   - `pcount` first word; `dec pcount` / `beq` to stop at the supplied count
;-----------------------------------------------------------

;-----------------------------------------------------------
; _PBGetW - read a 16-bit field from a class-1 parameter block into A
;
; INPUT:
;   &pb    = DP address of the 16-bit/long block pointer (indirect-long base)
;   &off   = the field's record offset (e.g. p.flags) - immediate
; OUTPUT:
;   A = the field's word value
; CLOBBERS: A, Y, status. Assumes 16-bit A/index (LONGA/LONGI ON).
;-----------------------------------------------------------
        MACRO
&lab    _PBGetW &pb,&off
&lab    ldy #&off           ; Y = field's byte offset within the record
        lda [&pb],y         ; indirect-long-indexed: read the field word
        MEND

;-----------------------------------------------------------
; _PBPutW - write A into a 16-bit field of a class-1 parameter block
;
; INPUT:
;   &pb    = DP address of the block pointer
;   &off   = field record offset - immediate
;   A      = the word to store
; OUTPUT: the field is updated in the caller's record
; CLOBBERS: Y, status. 16-bit A/index.
;-----------------------------------------------------------
        MACRO
&lab    _PBPutW &pb,&off
&lab    ldy #&off
        sta [&pb],y         ; write the result back through the caller's pointer
        MEND

;-----------------------------------------------------------
; _PBGetL - read a 32-bit field (low word -> A, high word -> X)
;
; The class-1 long-field convention: low word at +off, high word at +off+2.
;
; INPUT:
;   &pb    = DP block pointer ; &off = field offset (immediate)
; OUTPUT:
;   A = low word, X = high word
; CLOBBERS: A, X, Y, status. 16-bit A/index.
;-----------------------------------------------------------
        MACRO
&lab    _PBGetL &pb,&off
&lab    ldy #&off
        lda [&pb],y         ; low word
        ldy #&off+2
        pha
        lda [&pb],y         ; high word
        tax
        pla
        MEND

;-----------------------------------------------------------
; _PBCount - the supplied-parameter test: decrement pcount, branch if none left
;
; The GS/OS optional-parameter contract: after consuming a parameter, decrement
; the supplied count and stop if the caller gave no more (so a short legacy call
; and a long modern call share one code path - the backward-compat seam).
;
; INPUT:
;   &pcount = DP address of the supplied-parameter count word
;   &done   = label to branch to when no parameters remain
; CLOBBERS: status (the count word is decremented in place).
;-----------------------------------------------------------
        MACRO
&lab    _PBCount &pcount,&done
&lab    dec &pcount         ; one fewer optional parameter to process
        beq &done           ; caller supplied no more -> stop (compat seam)
        MEND
