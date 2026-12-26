* Ledger ASM-06 regression.
*
* On pass 2 INCBIN's bytes go out through codegen_emit(), which advances the PC
* itself; the directive then added the length AGAIN, so the two passes disagreed
* about every address after the INCBIN.
*
* Nastier than it looks: the emitted BYTES are correct, so the image is right
* and only the pointers into it are wrong.  Nothing downstream can detect it.
*
* `after` sits at $2000 + 1 (NOP) + 4 (blob) = $2005, and the DW must agree.
* The old assembler emitted $2009 here -- the four blob bytes counted twice.
        LONGA ON
prog    START
        ORG   $2000
        NOP
        INCBIN incbin_blob.bin
after   NOP
        DW    after
        END
