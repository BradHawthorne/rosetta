; test_stack_indirect.s - Stack-relative and indirect addressing modes
; Exercises: stack-relative, indirect, indirect-long modes

StackTest    PROC
            clc
            xce
            rep  #$30
            LONGA ON
            LONGI ON

; Stack-relative addressing
            lda  1,s            ; LDA sr
            sta  3,s            ; STA sr
            adc  5,s            ; ADC sr
            sbc  7,s            ; SBC sr
            and  9,s            ; AND sr
            ora  11,s           ; ORA sr
            eor  13,s           ; EOR sr
            cmp  15,s           ; CMP sr

; Stack-relative indirect indexed
            lda  (1,s),y        ; LDA (sr),Y
            sta  (3,s),y        ; STA (sr),Y
            adc  (5,s),y        ; ADC (sr),Y
            cmp  (7,s),y        ; CMP (sr),Y

; Direct page indirect
            lda  ($10)          ; LDA (dp)
            sta  ($12)          ; STA (dp)
            adc  ($14)          ; ADC (dp)
            cmp  ($16)          ; CMP (dp)

; Direct page indirect long
            lda  [$20]          ; LDA [dp]
            sta  [$22]          ; STA [dp]
            adc  [$24]          ; ADC [dp]
            cmp  [$26]          ; CMP [dp]

; DP indirect indexed Y
            lda  ($30),y        ; LDA (dp),Y
            sta  ($32),y        ; STA (dp),Y
            adc  ($34),y        ; ADC (dp),Y
            cmp  ($36),y        ; CMP (dp),Y

; DP indirect long indexed Y
            lda  [$40],y        ; LDA [dp],Y
            sta  [$42],y        ; STA [dp],Y
            adc  [$44],y        ; ADC [dp],Y
            cmp  [$46],y        ; CMP [dp],Y

; DP indexed indirect X
            lda  ($50,x)        ; LDA (dp,X)
            sta  ($52,x)        ; STA (dp,X)
            adc  ($54,x)        ; ADC (dp,X)
            cmp  ($56,x)        ; CMP (dp,X)

            sec
            xce
            rtl
            ENDP

            END
