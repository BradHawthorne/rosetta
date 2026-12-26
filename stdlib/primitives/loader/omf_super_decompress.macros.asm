;-----------------------------------------------------------
; omf_super_decompress.macros.asm - primitive: OMF SUPER record page-grouped expander
; Part of the Rosetta Primitive Library (stdlib/primitives/)
;
; OWNED, RE-AUTHORED IP. Re-drawing of the GS/OS System Loader Do_SUPER patch-list
; expander, recognized during a MODE-S distillation of the GS/OS 6.0.1
; System Loader Relocation.a (gsos.loader). NOT a byte-copy.
;
; CANONICAL PRIMITIVE: prim.loader.omf_super_decompress
; TAGS: {level: kernel, form: asm}
; USES: prim.loader.omf_reloc_patch (the shared store/shift core).
;
; ===== CANONICAL SPEC (LAYER 1 - language-neutral) =====
;   ALGORITHM:  Decompress + apply an OMF SUPER ($F7) relocation record - the
;     densest reloc encoding, where most patch references share a high page so only
;     a 1-byte offset is stored per patch. Read length + a type byte. Walk PAGES:
;     for each page a count of patches, then per-patch one offset byte; form the
;     absolute patch location PatchLoc = (pageBase<<8) + offset, accumulating
;     pageBase as empty pages are skipped (a zero count advances the page). The
;     TYPE byte classifies the patch family: low range => RELOC of 2 or 3 bytes
;     (intra-segment); the INTERSEG range (type - INTERSEG_base, 1..36) => an
;     inter-segment patch (the high range patches the HIGH word only). Each formed
;     patch then runs the SAME store/shift core as the ordinary RELOC/INTERSEG path.
;   DATA MODEL:  SUPER buffer {Length(L), Type(b), page-list payload}; running
;     PatchLoc(L). In: SUPER stream + load address + segment registry. Out: every
;     encoded patch applied; reuses omf_reloc_patch's store core.
;   INVARIANTS:  PatchLoc is RUNNING (page base accumulates; a zero count still
;     advances the page index). The TYPE byte is the sole selector of {RELOC2 |
;     RELOC3 | INTERSEG 1..36 | INTERSEG-high-word}; out-of-range type = Illegal
;     $110A. SUPER is a pure ENCODING optimization - it must produce a patched
;     image byte-identical to the expanded RELOC/INTERSEG dictionary (loss-free).
;     It delegates the actual patch to the common relocation core.
;   EVIDENCE:  Relocation.a Do_SUPER (Length/Type/PatchLoc + the page-list loop +
;     the type->INTERSEG/RELOC2/3 classification + the high-word case) -> Common_Reloc.
;   PROVENANCE: GS/OS 6.0.1 System Loader Relocation.a Do_SUPER - Greg Branche.
;     (c) Apple 1986-1992. occ. 1. MODE-S.
;
; SIGNATURE: length+type ; per-page count byte then per-patch offset byte ; running
;   PatchLoc = page-base + offset ; type selects RELOC2/3 vs INTERSEG1..36/high-word.
;-----------------------------------------------------------

;-----------------------------------------------------------
; _SuperPatchLoc - form the running absolute patch location for one offset
; INPUT REG:  A = the per-patch offset byte (0..255)
; INPUT MACRO: &pageBase = DP word holding the accumulated page base (high byte)
; OUTPUT: A:hidden -> the DP long &patchLoc set to (pageBase<<8)+offset
; INPUT MACRO: &patchLoc = DP long target
; CLOBBERS: A,P
;-----------------------------------------------------------
        MACRO
&lab    _SuperPatchLoc &pageBase,&patchLoc
&lab    and #$00FF              ; the low offset byte
        ora &pageBase          ; OR in the accumulated page base (high byte<<8)
        sta &patchLoc          ; running absolute patch location (low long word)
        stz &patchLoc+2
        MEND

;-----------------------------------------------------------
; _SuperTypeBytes - classify the SUPER TYPE byte into a patch byte-count
; INPUT REG:  A = the SUPER type byte
; INPUT MACRO: &interBase = the INTERSEG-range base constant
; OUTPUT: A = patch byte-count (2 or 3 for RELOC; 4 for INTERSEG long ref);
;         carry SET if the type is an INTERSEG family (else clear = RELOC)
; CLOBBERS: A,P
;-----------------------------------------------------------
        MACRO
&lab    _SuperTypeBytes &interBase
&lab    cmp #&interBase        ; below the INTERSEG base => a RELOC family type
        bcs @inter
        cmp #1                  ; RELOC2 (type 0) vs RELOC3 (type 1)
        lda #2
        bcc @done               ; type 0 -> 2 bytes
        lda #3                  ; type 1 -> 3 bytes
        bra @done
@inter  lda #4                  ; INTERSEG => 4-byte long reference
        sec                     ; carry set = INTERSEG family
        bra @end
@done   clc                     ; carry clear = RELOC family
@end    anop
        MEND
