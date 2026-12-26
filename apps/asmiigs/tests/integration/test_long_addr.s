; test_long_addr.s - Long addressing and bank-crossing patterns
; Exercises: absolute long, JSL/JML, bank handling

LongAddr     PROC
            clc
            xce
            rep  #$30
            LONGA ON
            LONGI ON

; Absolute long addressing
            lda  >$010000       ; LDA long (bank 1)
            sta  >$020000       ; STA long (bank 2)
            adc  >$E10000       ; ADC long (toolbox)
            cmp  >$E00000       ; CMP long (I/O space)

; Absolute long indexed X
            lda  >$010000,x     ; LDA long,X
            sta  >$020000,x     ; STA long,X
            adc  >$030000,x     ; ADC long,X

; JSL/JML patterns
            jsl  FarSub         ; JSL to local segment
            jml  NextCode       ; JML to local label

NextCode    nop

; PER - Push effective relative
            per  DataTable      ; Push address of DataTable

; PEA - Push effective absolute
            pea  $1234          ; Push immediate
            pea  $ABCD          ; Push immediate

; PEI - Push effective indirect
            pei  ($10)          ; Push indirect

; Bank register operations
            phk                 ; Push program bank
            phb                 ; Push data bank
            pla
            pha
            plb                 ; Pull data bank

            sec
            xce
            rtl

FarSub      pha
            lda  #$0000
            pla
            rtl

DataTable   DW   $1111, $2222, $3333, $4444

            ENDP

            END
