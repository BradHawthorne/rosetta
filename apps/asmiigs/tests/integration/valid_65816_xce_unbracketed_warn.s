; ASM-FIX-002 positive-case: unbracketed SEC;XCE after native-mode tracking
; remains a genuine user-confusion pattern — the warning must still fire.
; Partner to valid_65816_xce_php_bracket.s which asserts the suppression.
        MACHINE 65816
        LONGA   ON
        LONGI   ON

        CLC
        XCE             ; enter native (no warn — CLC case)
        NOP

        SEC
        XCE             ; unbracketed exit — SHOULD warn (no PHP wrap)
        NOP

        END
