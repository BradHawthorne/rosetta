* Test PHASE/DEPHASE directive
* Rosetta enhancement - code runs at different address than stored

        ORG $2000           ; Code stored at $2000

* Code that will be relocated to $0300 at runtime
relocate
        PHASE $0300         ; Assemble as if at $0300

relocated_start
        LDA #$42            ; Load value
        STA $0400           ; Store to absolute address
loop    LDX #$05            ; Loop counter
        DEX
        BNE loop            ; Branch should use $0300 address space
        JMP relocated_start ; Jump should target $0300, not $2000

        DEPHASE             ; End phase block

* Code at normal address again
back_to_normal
        RTS                 ; Return - at $2013 ish

        END
