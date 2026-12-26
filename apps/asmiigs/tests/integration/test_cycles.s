; Test cycle counting in listing
        MACHINE 65816
        LONGA   ON
        LONGI   ON

test    PROC
        ENTRY

@loop   lda #1                  ; 3 cycles (16-bit imm)
        sta $030000,x           ; 5 cycles (abs long,X)
        inx                     ; 2 cycles
        cpx #16                 ; 3 cycles (16-bit imm)
        bne @loop               ; 2 cycles (+1 taken)

        sep #$20                ; 3 cycles
        lda $C000               ; 4 cycles (abs)
        rep #$20                ; 3 cycles

        nop                     ; 2 cycles
        rts                     ; 6 cycles

        ENDP

        END
