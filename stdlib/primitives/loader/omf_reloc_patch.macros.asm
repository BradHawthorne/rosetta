;-----------------------------------------------------------
; omf_reloc_patch.macros.asm - primitive: OMF relocation-dictionary patch engine
; Part of the Rosetta Primitive Library (stdlib/primitives/)
;
; OWNED, RE-AUTHORED IP. Re-drawing of the GS/OS System Loader relocation core,
; recognized during a MODE-S distillation of the GS/OS 6.0.1 System Loader
; Relocation.a (gsos.loader). NOT a byte-copy.
;
; CANONICAL PRIMITIVE: prim.loader.omf_reloc_patch
; TAGS: {level: kernel, form: asm}
;
; ===== CANONICAL SPEC (LAYER 1 - language-neutral) =====
;   ALGORITHM:  Apply an OMF relocation dictionary to a just-loaded segment image.
;     Loop over records by leading opcode. RELOC/cRELOC: read patch byte-count
;     (1-4), a SIGNED shift, the patch offset, the reference offset; value =
;     (segmentLoadAddress + referenceOffset); SHIFT it (positive = logical left
;     over a 4-byte accumulator; negative = arithmetic right; -16 = bank extract);
;     STORE the low `bytes` bytes at segmentLoadAddress + patchOffset (2-byte =
;     word-store fast path). INTERSEG/cINTERSEG: same but the reference is into
;     another segment, resolved through the segment registry. DS = zero-fill n.
;     LCONST = copy a literal block. END terminates.
;   DATA MODEL:  per-record {opcode, Bytes, Shift, patchOffset, refOffset[,fileNum,
;     segNum]}; CAddress = segment load address (relocation base); a 32-bit value
;     accumulator. In: image + reloc stream + load address. Out: image patched in
;     place; carry set on an illegal/over-length record.
;   INVARIANTS:  the shift is SIGNED (+ = left, - = arith right, -16 = special
;     bank-extract, NOT a 16-step loop). Exactly `Bytes` (1..4) low bytes stored,
;     never more. Patches RELATIVE to CAddress (position independence). An
;     unrecognized opcode is Illegal $110A (strict validation).
;   EVIDENCE:  Relocation.a Do_RELOC/Do_cRELOC/Do_INTERSEG/Do_cINTERSEG/Do_DS/
;     Do_LCONST + Common_Reloc (the shift+store core); opcodes from Loader.Equates.
;   PROVENANCE: GS/OS 6.0.1 System Loader Relocation.a - Greg Branche. (c) Apple
;     1986-1992. occ. 1. MODE-S source-input distillation.
;
; SIGNATURE: per-record opcode walk; value = refAddr + base; signed shift (-16
;   bank-extract special); store-exactly-Bytes; relative-to-load-addr.
;-----------------------------------------------------------

;-----------------------------------------------------------
; _RelocShift - apply the OMF signed shift to a 32-bit value
; INPUT REG:  A = shift count (signed byte, sign-extended). The 32-bit value is in
;             the &val.. / &val+2 word pair (a DP long).
; INPUT MACRO: &val = DP symbol of the value low word
; OUTPUT: the value pair shifted in place. CLOBBERS: A,X,P
; (-16 / $F0 = the bank-extract special case: high word -> low, zero high.)
;-----------------------------------------------------------
        MACRO
&lab    _RelocShift &val
&lab    cmp #$00F0              ; the -16 bank-extract special case?
        bne @signed
        lda &val+2             ; high word -> low word, zero the high
        sta &val
        stz &val+2
        bra @done
@signed bpl @left              ; positive shift => logical left
        eor #$FFFF             ; magnitude of a negative (arithmetic right) count
        ina
        tax
@rloop  lsr &val+2             ; arithmetic right over the 32-bit pair
        ror &val
        dex
        bne @rloop
        bra @done
@left   tax
        beq @done
@lloop  asl &val               ; logical left over the 32-bit pair
        rol &val+2
        dex
        bne @lloop
@done   anop
        MEND

;-----------------------------------------------------------
; _RelocStoreBytes - store exactly N low bytes of the value at the patch target
; INPUT MACRO: &val = DP value low word; &dst = DP long ptr to the patch target;
;              &bytes = 1..4 (the patch byte count)
; OUTPUT: N bytes written; adjacent bytes untouched. CLOBBERS: A,Y,P
;-----------------------------------------------------------
        MACRO
&lab    _RelocStoreBytes &val,&dst,&bytes
&lab    anop
        aif &bytes=2,.word      ; 2-byte case = the word-store fast path
        ldy #0
@b      lda &val,y             ; byte-wise store of exactly &bytes bytes
        sta [&dst],y
        iny
        cpy #&bytes
        bcc @b
        bra @end
.word   lda &val
        sta [&dst]             ; word store fast path
@end    anop
        MEND
