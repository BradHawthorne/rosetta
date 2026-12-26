;-----------------------------------------------------------
; bounded_table_lookup.macros.asm - primitive: range-normalized bounds-checked DATA-table index
; Part of the Rosetta Primitive Library (stdlib/primitives/)
;
; OWNED, RE-AUTHORED IP. The DATA-table twin of prim.io.call_dispatch (which is the
; CONTROL twin: jmp(tbl,x)). Recognized during a MODE-S distillation of the
; GS/OS 6.0.1 SCM + Device Dispatcher (gsos.os). NOT a byte-copy.
;
; CANONICAL PRIMITIVE: prim.system.bounded_table_lookup
; TAGS: {level: kernel, form: asm}
; SIBLING: prim.io.call_dispatch (io/calldispatch.macros.asm) - same normalize+
;   bounds-check prologue; this ends with a VALUE load, that with an indirect JUMP.
;
; ===== CANONICAL SPEC (LAYER 1 - language-neutral) =====
;   ALGORITHM:  Take a caller selector, NORMALIZE to a 0-based index (subtract a
;     base, e.g. prefix 10/11/12 -> 0/1/2), BOUNDS-CHECK against a count
;     (out-of-range -> a defined range error, carry set), then INDEX a parallel
;     data table by the validated index (scaled to element width) to load a value.
;     The shared, load-bearing part is the NORMALIZE-then-BOUNDS-CHECK prologue
;     that makes every subsequent indexed access provably in-range.
;   DATA MODEL:  selector, base offset, entry count, parallel WORD table. Success:
;     validated index + table value. Failure: range errcode.
;   INVARIANTS:  bounds-check ALWAYS precedes the indexed access (memory-safe by
;     construction). Normalization is explicit (dense from 0 regardless of the
;     caller's namespace). Out-of-range returns a DEFINED error, never reads
;     adjacent memory.
;   EVIDENCE:  SCM set_std_ref_num (sbc #10 / cmp #3 / bcs error / asl / tay /
;     lda std_ref_num,y) + get_std_ref_num + the device-dispatcher typed indexing.
;   PROVENANCE: GS/OS 6.0.1 SCM (Greg Branche, set_std_ref_num, 1991) + Device
;     Dispatcher (RBM/GAB). occ. many. MODE-S source-input distillation.
;
; SIGNATURE: sec/sbc #base ; cmp #count ; bcs error ; asl a ; tay ; lda tbl,y
;-----------------------------------------------------------

;-----------------------------------------------------------
; _BoundedLookup - normalize, bounds-check, scaled index, value load
; INPUT REG: A = selector
; INPUT MACRO: &base = selector base to subtract; &count = valid entry count;
;              &tbl = parallel WORD table; &errc = range errcode constant
; OUTPUT: A = value (carry CLEAR) | A = range errcode (carry SET)
; CLOBBERS: A,Y,P
;-----------------------------------------------------------
        MACRO
&lab    _BoundedLookup &base,&count,&tbl,&errc
&lab    sec
        sbc #&base              ; normalize to 0-based
        cmp #&count             ; in range [0,count)?
        bcc @ok
        lda #&errc              ; out of range -> defined error
        sec                     ; carry = error
        bra @done
@ok     asl a                   ; word index
        tay
        lda &tbl,y             ; the validated value
        clc                     ; carry clear = ok
@done   anop
        MEND
