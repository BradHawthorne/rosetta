; ASM-FIX-002 regression test: the Apple slot-firmware PHP/SEC/XCE/PLP
; idiom returns a native-mode routine to emulation for its caller. The
; LONGA/LONGI-vs-XCE warning must NOT fire because the PLP restores any
; mode state and no mode-sensitive instructions execute in the bracket.
; Pattern lifted verbatim from GSFirmware/Serial/port1.aii RSTSTATE1.
        MACHINE 65816
        LONGA   ON
        LONGI   ON

        CLC
        XCE             ; enter native (no warn)
        NOP             ; pretend work

        PHP             ; save flags
        SEC
        XCE             ; return to emulation — bracketed, must NOT warn
        PLP
        RTS

        END
