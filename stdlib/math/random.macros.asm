;-----------------------------------------------------------
; random.macros.asm - Random Number Generation Macros
; Part of the Rosetta Standard Library
;
; Provides pseudo-random number generators for games.
; Implements Linear Congruential Generator (LCG) and
; XORshift algorithms.
;-----------------------------------------------------------

;-----------------------------------------------------------
; RANDOM STATE VARIABLES
;-----------------------------------------------------------

RandSeed        ds 4            ; 32-bit random seed
RandState       ds 4            ; XORshift state

;-----------------------------------------------------------
; INITIALIZATION
;-----------------------------------------------------------

;-----------------------------------------------------------
; _RandSeed - Set random seed
;
; INPUT:
;   X:A = 32-bit seed value (high:low)
;
; Note: Use a different seed each time for different
; sequences. Good sources: tick count, user input timing
;-----------------------------------------------------------
        MACRO
&lab    _RandSeed
&lab    sta RandSeed
        stx RandSeed+2
        sta RandState
        stx RandState+2
        ; Ensure state is non-zero for XORshift
        ora RandState+2
        bne @rsdone
        lda #1
        sta RandState
@rsdone
        MEND

;-----------------------------------------------------------
; _RandSeedFromTick - Seed from system tick count
;
; Uses Misc Tools GetTick for entropy.
; Call this once at program start.
;-----------------------------------------------------------
        MACRO
&lab    _RandSeedFromTick
&lab    pha                     ; Space for result
        pha
        ldx #$2503              ; GetTick
        jsl $E10000
        pla                     ; Low word
        plx                     ; High word
        _RandSeed
        MEND

;-----------------------------------------------------------
; LINEAR CONGRUENTIAL GENERATOR (LCG)
;
; Fast but lower quality. Good for non-critical uses.
; Formula: seed = (seed * 1103515245 + 12345) & 0xFFFFFFFF
;-----------------------------------------------------------

;-----------------------------------------------------------
; _Rand16LCG - Generate 16-bit random number (LCG)
;
; OUTPUT:
;   A = pseudo-random 16-bit value
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _Rand16LCG
&lab    ; Simplified LCG using 16-bit math
        ; seed = seed * 25173 + 13849
        lda RandSeed
        ; Multiply by 25173 (simplified: use shifts and adds)
        asl a
        asl a
        asl a                   ; *8
        clc
        adc RandSeed
        asl a                   ; *18
        clc
        adc RandSeed            ; *19
        asl a
        asl a
        asl a                   ; *152
        clc
        adc RandSeed            ; *153 (approximation)
        clc
        adc #13849              ; Add constant
        sta RandSeed
        MEND

;-----------------------------------------------------------
; XORSHIFT GENERATOR
;
; Better quality than LCG, still very fast.
; Uses 32-bit state for longer period.
;-----------------------------------------------------------

;-----------------------------------------------------------
; _Rand16XOR - Generate 16-bit random number (XORshift)
;
; OUTPUT:
;   A = pseudo-random 16-bit value
;
; CLOBBERS: A, X
;
; Algorithm: XORshift32
;   x ^= x << 13
;   x ^= x >> 17
;   x ^= x << 5
;-----------------------------------------------------------
        MACRO
&lab    _Rand16XOR
&lab    ; Load state
        lda RandState
        ldx RandState+2

        ; x ^= x << 13 (shift left 13, XOR)
        ; Shift left by 13 = shift left by 16 then right by 3
        ; Simplified: shift left by 8, then left by 5
        pha
        phx
        ; Shift left 13 (into X:A high bits)
        txa
        asl a
        asl a
        asl a
        asl a
        asl a                   ; Shifted left 5
        sta @xtemp
        pla                     ; Original high
        plx                     ; Original low (now in X)
        eor @xtemp              ; XOR with shifted value
        sta RandState+2
        txa
        sta RandState

        ; x ^= x >> 17 (simplified: just use high byte shifted)
        lda RandState+2
        lsr a
        eor RandState
        sta RandState

        ; x ^= x << 5
        lda RandState
        asl a
        asl a
        asl a
        asl a
        asl a
        eor RandState
        sta RandState

        ; Return result
        lda RandState
        bra @xdone
@xtemp  ds 2
@xdone
        MEND

;-----------------------------------------------------------
; CONVENIENCE MACROS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _Rand8 - Generate 8-bit random number
;
; OUTPUT:
;   A = random 0-255 (low byte only valid)
;-----------------------------------------------------------
        MACRO
&lab    _Rand8
&lab    _Rand16XOR
        and #$FF
        MEND

;-----------------------------------------------------------
; _RandRange - Generate random number in range
;
; INPUT:
;   &min = minimum value (inclusive)
;   &max = maximum value (inclusive)
;
; OUTPUT:
;   A = random value in [min, max]
;
; Note: For best results, range should be power of 2.
; This uses modulo which can have slight bias.
;-----------------------------------------------------------
        MACRO
&lab    _RandRange &min,&max
&lab    _Rand16XOR
        ; Calculate range size
        pha
        lda #&max-&min+1
        sta @rr_range
        pla
        ; Modulo (simplified: AND for power-of-2 ranges)
        ; For general case, need division
        ; This is approximate for non-power-of-2
@rr_mod sec
        sbc @rr_range
        bcs @rr_mod
        clc
        adc @rr_range           ; Restore to 0..range-1
        clc
        adc #&min               ; Add minimum
        bra @rr_done
@rr_range ds 2
@rr_done
        MEND

;-----------------------------------------------------------
; _RandBit - Generate random bit (0 or 1)
;
; OUTPUT:
;   A = 0 or 1
;   Z flag = random
;-----------------------------------------------------------
        MACRO
&lab    _RandBit
&lab    _Rand16XOR
        and #1
        MEND

;-----------------------------------------------------------
; _RandBool - Random boolean with probability
;
; INPUT:
;   &prob = probability of true (0-255, where 128=50%)
;
; OUTPUT:
;   A = 0 (false) or non-zero (true)
;   C = set if true
;-----------------------------------------------------------
        MACRO
&lab    _RandBool &prob
&lab    _Rand8
        cmp #&prob              ; C set if rand >= prob
        lda #0
        adc #0                  ; A = 0 if rand < prob (true), 1 if >= (false)
        eor #1                  ; Invert: A = 1 if true
        MEND

;-----------------------------------------------------------
; _RandSign - Random sign (+1 or -1)
;
; OUTPUT:
;   A = 1 or -1 ($FFFF)
;-----------------------------------------------------------
        MACRO
&lab    _RandSign
&lab    _RandBit
        beq @rs_neg
        lda #1
        bra @rs_done
@rs_neg lda #$FFFF
@rs_done
        MEND

;-----------------------------------------------------------
; _Shuffle - Shuffle value with randomness
;
; Adds or subtracts random amount from value.
;
; INPUT:
;   A = base value
;   &variance = maximum +/- change
;
; OUTPUT:
;   A = shuffled value
;-----------------------------------------------------------
        MACRO
&lab    _Shuffle &variance
&lab    pha                     ; Save base
        _RandRange 0,&variance*2
        sec
        sbc #&variance          ; Convert to -variance..+variance
        sta @sh_delta
        pla
        clc
        adc @sh_delta
        bra @sh_done
@sh_delta ds 2
@sh_done
        MEND

;-----------------------------------------------------------
; _RandPick2 - Randomly pick one of two values
;
; INPUT:
;   &val1 = first value
;   &val2 = second value
;
; OUTPUT:
;   A = val1 or val2 (50% each)
;-----------------------------------------------------------
        MACRO
&lab    _RandPick2 &val1,&val2
&lab    _RandBit
        beq @rp_v2
        lda #&val1
        bra @rp_done
@rp_v2  lda #&val2
@rp_done
        MEND

;-----------------------------------------------------------
; _RandPick4 - Randomly pick one of four values
;
; INPUT:
;   &v1, &v2, &v3, &v4 = four values
;
; OUTPUT:
;   A = one of the four values (25% each)
;-----------------------------------------------------------
        MACRO
&lab    _RandPick4 &v1,&v2,&v3,&v4
&lab    _Rand16XOR
        and #3                  ; 0-3
        beq @rp4_1
        cmp #1
        beq @rp4_2
        cmp #2
        beq @rp4_3
        lda #&v4
        bra @rp4_done
@rp4_1  lda #&v1
        bra @rp4_done
@rp4_2  lda #&v2
        bra @rp4_done
@rp4_3  lda #&v3
@rp4_done
        MEND


