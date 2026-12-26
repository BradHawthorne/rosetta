; Test 65GS832 32-bit mode for disassembly
        MACHINE 65GS832
        LONGA ON
        LONGI ON

start   LDA #$1234          ; 16-bit immediate
        LDX #$5678
        
        WDM #$32            ; Enable 32-bit mode
        
        LDA #$12345678      ; 32-bit immediate
        LDX #$AABBCCDD
        LDY #$11223344
        
        WDM #$00            ; Disable 32-bit mode
        
        LDA #$ABCD          ; Back to 16-bit
        RTS
        END
