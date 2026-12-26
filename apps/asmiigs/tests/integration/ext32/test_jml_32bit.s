; Test EXT32 JML with 32-bit indirect long addressing
        MACHINE EXT32
        LONGA ON
        LONGI ON

start   JML [$1234]         ; 24-bit indirect long (before 32-bit mode)

        WDM #$32            ; Enable 32-bit mode

        JML [$12345678]     ; 32-bit indirect long

        WDM #$00            ; Disable 32-bit mode

        JML [$5678]         ; Back to 24-bit indirect long
        END
