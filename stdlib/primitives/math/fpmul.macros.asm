;-----------------------------------------------------------
; fpmul.macros.asm - primitive: shift-and-add multiply
; Part of the Rosetta Primitive Library (stdlib/primitives/)
;
; OWNED, RE-AUTHORED IP. A clean re-drawing of the shift-and-add multiply
; idiom RECOGNIZED in the abandoned-software corpus during recovery
; (e.g. the `fp_multiply` routine surfaced in the ABM/Muse-1980 recovery,
; and the same fingerprint across countless 6502 BASIC/game runtimes that
; predate hardware multiply). NOT a byte-copy; the understood algorithm
; redrawn into our owned macro form.
;
; CANONICAL PRIMITIVE: prim.math.mul_shiftadd
; TAGS: {level: kernel, form: asm}   (hot/low-level math -> asm kernel)
;
; ===== CANONICAL SPEC (LAYER 1 — language-neutral, ISA-neutral, durable) =====
; The canonical SPEC is the UNDERSTANDING; this asm macro is the LAYER-2
; best-fit impl hand-authored from it (kernel level -> asm).
;
;   ALGORITHM:  Binary long multiplication (Russian-peasant). product = 0;
;     for each bit of the multiplier (LSB first): if the bit is set, add the
;     current multiplicand into product; then shift the multiplicand left by
;     one (x2) and the multiplier right by one. After W rounds (W = operand
;     width in bits) product = multiplicand * multiplier.
;   DATA MODEL:  mcand (unsigned), mplr (unsigned, consumed by shifting),
;     prod (2*W-bit accumulator, cleared by the routine), tmp (the shifting
;     multiplicand register, widened to 2*W bits).
;   INVARIANTS:  product holds the exact partial sum after k rounds; no MUL
;     opcode required; result fits in 2*W bits (no overflow for unsigned
;     W-bit operands).
;   EVIDENCE:  recognized as THE 8-bit-era software multiply (the only way on
;     a CPU with no MUL) in the ABM recovery `fp_multiply`, and the same
;     fingerprint recurs across 6502 BASIC/game FP runtimes.
;   PROVENANCE: ABM (Muse 1980) `fp_multiply` @ $1585 (occ. 1).
;
; SIGNATURE (recognition fingerprint):
;   - no MUL opcode (6502/65C02 have none)
;   - LSR/ROR of the multiplier, BCC skip-add, ADC of the multiplicand
;   - ASL/ROL of a shifting multiplicand (or a shifting partial product)
;   - bit-count loop (8 or 16 iterations)
; This is THE software-multiply primitive of the 8-bit era; the building
; block under fixed-point math, coordinate scaling, and BASIC's FP mult.
;-----------------------------------------------------------

;-----------------------------------------------------------
; _Mul16x16 - unsigned 16x16 -> 32-bit shift-and-add multiply
;
; Russian-peasant / binary long multiplication: for each of 16 bits of the
; multiplier, conditionally add the (left-shifted) multiplicand into the
; running 32-bit product. 65816 native, 16-bit A.
;
; INPUT:
;   &mcand = DP address of 16-bit multiplicand (preserved-shifted in temp)
;   &mplr  = DP address of 16-bit multiplier
;   &prod  = DP address of a 32-bit (4-byte) product accumulator (cleared)
;   &tmp   = DP address of a 16-bit scratch (holds the shifting multiplicand
;            high word; the macro builds the 32-bit shift from &mcand:&tmp)
;
; OUTPUT:
;   &prod (4 bytes) = &mcand * &mplr.
;
; CLOBBERS: A, X, status. 16-bit A (LONGA ON). DP locations as documented.
;-----------------------------------------------------------
        MACRO
&lab    _Mul16x16 &mcand,&mplr,&prod,&tmp
&lab    lda #$0000
        sta &prod           ; product = 0 (low word)
        sta &prod+2         ; product high word
        sta &tmp            ; shifting-multiplicand high word = 0
        ldx #$0010          ; 16 multiplier bits
@bit
        lsr &mplr           ; shift the next multiplier bit into carry
        bcc @noadd          ; bit clear -> no partial add this round
        clc
        lda &prod           ; product.lo += shifted multiplicand
        adc &mcand
        sta &prod
        lda &prod+2         ; product.hi += shifted multiplicand high
        adc &tmp
        sta &prod+2
@noadd
        asl &mcand          ; shift multiplicand left (x2) into the 32-bit
        rol &tmp            ;   accumulator high word (carry chains)
        dex
        bne @bit
        MEND

;-----------------------------------------------------------
; _Mul8x8 - unsigned 8x8 -> 16-bit shift-and-add multiply
;
; The compact 8-bit form: 8 rounds, A holds the running 16-bit product.
; 65C02/65816 8-bit-A friendly building block.
;
; INPUT:
;   &mcand = DP address of an 8-bit multiplicand
;   &mplr  = DP address of an 8-bit multiplier (consumed by shifting)
;   &prod  = DP address of a 16-bit product (cleared by the macro)
;   &tmp   = DP address of a 16-bit scratch (the shifting multiplicand)
;
; OUTPUT:
;   &prod (2 bytes) = &mcand * &mplr (0..65025).
;
; CLOBBERS: A, X, status. 8-bit A.
;-----------------------------------------------------------
        MACRO
&lab    _Mul8x8 &mcand,&mplr,&prod,&tmp
&lab    lda #$00
        sta &prod
        sta &prod+1
        sta &tmp+1          ; shifting multiplicand high = 0
        lda &mcand
        sta &tmp            ; tmp = multiplicand (16-bit shift register)
        ldx #$08            ; 8 multiplier bits
@bit
        lsr &mplr           ; next bit -> carry
        bcc @noadd
        clc
        lda &prod
        adc &tmp
        sta &prod
        lda &prod+1
        adc &tmp+1
        sta &prod+1
@noadd
        asl &tmp            ; shift multiplicand left
        rol &tmp+1
        dex
        bne @bit
        MEND
