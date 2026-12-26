;-----------------------------------------------------------
; sorted_index_bsearch.macros.asm - primitive: binary search w/ linear tail-cutoff
; Part of the Rosetta Primitive Library (stdlib/primitives/)
;
; OWNED, RE-AUTHORED IP. Re-drawing of the GS/OS Resource Manager findResRec sorted
; index search, recognized during a source-input distillation of the GS/OS 6.0.1
; Resource Manager. NOT a byte-copy.
;
; CANONICAL PRIMITIVE: prim.system.sorted_index_bsearch
; TAGS: {level: kernel, form: asm}
;
; ===== CANONICAL SPEC (LAYER 1 - language-neutral) =====
;   ALGORITHM:  Search a key-sorted array of equal-stride records for a compound
;     key. While remaining count >= LINEAR_CUTOFF: midpoint = floor(count/2),
;     element ptr = base + midpoint*recStride, compare the compound key, narrow
;     [lo,hi). Below the cutoff fall to a linear scan (cheaper than divide+multiply
;     for small N). On MISS return the slot where the key WOULD insert (next-higher
;     record) so one call serves lookup AND ordered-insert.
;   DATA MODEL:  base ptr to sorted records, used-count (long), compound key,
;     recStride, LINEAR_CUTOFF. Out: carry=found? ptr = record(hit) | insert-slot(miss).
;   INVARIANTS:  array stays sorted by the compound key (insert via the returned
;     slot). recStride constant. The linear tail returns the SAME insert-slot
;     semantics as the bisection. Midpoint via LSR/ROR halving (no DIV opcode).
;   EVIDENCE:  findResRec ('At some point a linear is faster', cmp #16/bcc doLinear),
;     timesResRecSize for the mid address, InsertIndexRef ordered-insert coupling
;     (27-Sep-88 byte-count fix).
;   PROVENANCE: GS/OS 6.0.1 Resource Manager findResRec - Dan Oliver. Owned-redrawn.
;
; SIGNATURE: lsr/ror count halving -> mid = base + half*stride -> key compare ->
;   narrow; <CUTOFF falls to linear; miss returns the lower-bound insert slot.
;-----------------------------------------------------------

;-----------------------------------------------------------
; _BSearchHalf - one bisection step: halve the span and form the midpoint index
; INPUT:  A = remaining count (records). OUTPUT: A = floor(count/2) (the half).
; CLOBBERS: A,P. (The caller multiplies by &stride to form the element address.)
;-----------------------------------------------------------
        MACRO
&lab    _BSearchHalf
&lab    lsr a                   ; floor(count/2); no DIV opcode (32b via ROR if widened)
        MEND

;-----------------------------------------------------------
; _BSearchCutoff - branch to a linear tail when the span is small
; INPUT:  A = remaining count. INPUT MACRO: &cutoff (e.g. 16), &linlbl
; OUTPUT: branches to &linlbl when count < &cutoff; else falls through (bisect).
; CLOBBERS: P
;-----------------------------------------------------------
        MACRO
&lab    _BSearchCutoff &cutoff,&linlbl
&lab    cmp #&cutoff            ; remaining span below the linear-faster threshold?
        bcc &linlbl            ; yes -> linear scan (cheaper than divide+multiply)
        MEND
