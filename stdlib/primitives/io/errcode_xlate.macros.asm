;-----------------------------------------------------------
; errcode_xlate.macros.asm - library primitive: foreign device/error-code -> native normalization
; Part of the Rosetta Primitive Library (stdlib/primitives/)
;
; OWNED, RE-AUTHORED IP. Re-drawing of the GS/OS Device/Bank-0 dispatch foreign
; namespace normalization idiom, recognized during a MODE-S distillation
; of the GS/OS 6.0.1 Device Dispatcher + Bank-0 Dispatcher (gsos.os). NOT a
; byte-copy; the understood technique redrawn into our macro form.
;
; CANONICAL PRIMITIVE: prim.io.errcode_xlate
; TAGS: {level: structural, form: asm}
;
; ===== CANONICAL SPEC (LAYER 1 - language-neutral, ISA-neutral, durable) =====
;   ALGORITHM:  When a native OS dispatches to foreign firmware (SmartPort), the
;     foreign layer reports device TYPEs and ERROR codes in ITS namespace. The OS
;     normalizes both before they reach the caller:
;     (A) DEVICE-TYPE: a static translate table maps each foreign type byte to a
;       native device-ID; an index past the table extent falls through to a single
;       GENERIC native ID (a SATURATING default - never an out-of-range read).
;     (B) ERROR-code 'unfutz': translate the foreign errcode to the nearest correct
;       native errcode (e.g. 'bad unit' $11 -> 'no device' $28, NOT 'bad param');
;       AND band-shift soft/firmware errors ($2x -> $3x) clear of the real-driver
;       error range. On NO error, MASK the accumulator so stale high bits never
;       read as an error.
;   DATA MODEL:  a translate table (foreign-index -> native word) with a defined
;     extent + a documented generic default; the error map (foreign -> native) +
;     a band-shift constant; the no-error high-byte mask.
;   INVARIANTS:  SATURATING lookup (idx > extent -> generic default, never past
;     the table). Error translation is TOTAL + DIRECTIONAL (every foreign error ->
;     exactly one native; ambiguity resolved toward the more-specific native).
;     Soft/firmware errors band-shifted clear of real-driver errors. No-error path
;     masks the result register.
;   EVIDENCE:  sp_trans_id (SmartPort-type -> GS/OS device-ID, >$0F -> $0014
;     generic-floppy saturation); the bank-0 UNFUTZ ($11->$28 11/21/91, $2x->$3x
;     band shift 11/13/91, no-error A-mask 09/25/87 v0.03).
;   PROVENANCE: GS/OS 6.0.1 Device Dispatcher (sp_trans_id) + Bank-0 Dispatcher
;     (UNFUTZ) - Raymond B. Montagne (RBM, original), G. Branche (GAB, 1991
;     SmartPort-error fixes), GRT. (c) Apple 1987-1992. occ. 2. MODE-S.
;
; SIGNATURE: idx-vs-extent saturating table read (lda tbl,x / default on overflow)
;   + directional error switch ($11->$28) + $2x->$3x band shift + no-error A-mask.
;-----------------------------------------------------------

;-----------------------------------------------------------
; _XlateSat - saturating foreign->native table lookup
; INPUT:  A = foreign index (raw, 0-based)
; INPUT MACRO: &tbl = WORD table, &extent = entry count, &default = generic default
; OUTPUT: A = tbl[idx] if idx<extent, else &default
; CLOBBERS: A,X,P
;-----------------------------------------------------------
        MACRO
&lab    _XlateSat &tbl,&extent,&default
&lab    cmp #&extent            ; idx within table extent?
        bcc @inrange
        lda #&default           ; saturate to the documented generic default
        bra @done
@inrange asl a                  ; word index
        tax
        lda &tbl,x              ; native value
@done   anop
        MEND

;-----------------------------------------------------------
; _UnfutzErr - directional foreign->native error map + soft-error band shift
; INPUT:  A = foreign errcode; carry SET = an error is present
; OUTPUT: A = native GS/OS errcode (carry preserved); no-error path masks A hi byte
; CLOBBERS: A,P
;-----------------------------------------------------------
        MACRO
&lab    _UnfutzErr
&lab    bcs @iserr              ; real error present?
        and #$00FF              ; no error: mask stale high byte (RBM v0.03)
        bra @done
@iserr  cmp #$11                ; foreign 'bad unit number'?
        bne @band
        lda #$28                ; -> native 'no device connected' (GAB 11/21/91)
        sec
        bra @done
@band   cmp #$20                ; firmware soft-error band $2x?
        bcc @done
        cmp #$30
        bcs @done
        clc                     ; shift $2x -> $3x out of real-driver range (GAB 11/13/91)
        adc #$10
        sec
@done   anop
        MEND
