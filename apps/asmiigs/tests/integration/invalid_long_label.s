* Ledger ASM-03 regression.
*
* Label and symbol-name buffers are 64 bytes and used to TRUNCATE rather than
* diagnose, so two distinct labels sharing a 63-character prefix became one
* symbol.  Measured: `JMP <long>_two` emitted a jump to the *first* label,
* silently, with exit 0.
*
* 63 characters is legal and must still assemble; 64 must be refused.  This
* fixture is 64 and 68 characters sharing a 63-character prefix.
        LONGA ON
prog    START
LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLA ANOP
        LDA   #$1111
LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLB_two ANOP
        LDA   #$2222
        JMP   LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLB_two
        END
