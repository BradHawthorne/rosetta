* R12 regression: DC with an integer item wider than 4 bytes (I5..I8) must be
* REJECTED with a diagnostic, not silently clamped to 4 bytes.  Pre-fix the type
* parser accepted I1..I8 and `emit_size = type_size>4 ? 4 : type_size` dropped
* the high bytes of an I8 item, shifting every following field with no error.
* Post-fix: hard error "DC integer width too large".
* Ledger ASM-224: I5..I8 now follow Asm65816 SDCI8 (decimal digits and a sign
* only, no expression); this `$` operand is refused as "DC I8: operand syntax".
        MACHINE 65816
        DC      I8'$1122334455667788'
        END
