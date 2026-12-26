* Ledger LNK-02 regression.
*
* `seg_offset_in_output = assigned_addr - base_address` is unsigned, and the
* padding branch above it handles only a segment landing ABOVE the expected
* address.  A segment landing BELOW --base therefore wrapped: its data was
* appended at the current end while every offset derived from it became roughly
* 4 G.  Measured before the fix:
*
*     linkiigs o.omf -o o.out --base 0x2000
*       -> rc=0, and RELOC size=4 shift=0 off=$FFFFF003 val=$00000000
*
* The System Loader would patch four bytes at load+$FFFFF003.  There is no
* correct output for this input, so the link must refuse.
        LONGA ON
OSEG    START
        ORG   $1000
ofunc   LDA   #$01
        DC.L  ofunc
        END
