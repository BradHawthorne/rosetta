; Test mode switch warnings
        MACHINE 65816
        LONGA   ON
        LONGI   ON

; This should warn: M already clear (16-bit) due to LONGA ON
        rep #$20        ; redundant — M already 16-bit

; Set to 8-bit
        sep #$20        ; ok
        lda $C000       ; 8-bit load
        sep #$20        ; redundant — already 8-bit

; Immediately overridden
        rep #$20        ; set 16-bit
        sep #$20        ; immediately override

; Clean usage
        rep #$20        ; back to 16-bit
        lda #$1234      ; 16-bit load
        sep #$20        ; ok — needed for following 8-bit ops

        END
