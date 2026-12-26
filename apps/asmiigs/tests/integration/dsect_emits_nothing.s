* Ledger ASM-04 regression.
*
* A DSECT is a TEMPLATE: it assigns offsets to field labels and must emit no
* bytes.  codegen_emit() gated correctly on in_dsect, so DC/DB/DW were fine --
* but every RESERVATION and FILL directive (DS, DCB, FILL, ALIGN, and the DS
* width variants) called omf_segment_append_byte() directly and bypassed the
* gate.  DS is the directive one actually uses inside a DSECT, so a template
* emitted real bytes; DEND then restored the PC, leaving the symbol table and
* the file offsets disagreeing for everything after it -- silently.
*
* This fixture asserts BOTH halves of the acceptance: zero bytes emitted, and
* the field offsets still correct (f2=$04, f3=$06, f4=$10).
        LONGA ON
prog    START
        NOP
        DSECT 0
f1      DS    4
f2      DS    2
f3      DCB   3,$AA
        ALIGN 16
f4      DS    1
        DEND
        LDA   f2
        LDA   f3
        LDA   f4
        RTL
        END
