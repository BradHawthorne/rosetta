; Harness-only WDM console. Production rt.s does not emit WDM.
; A2GSPU_WDM_CONSOLE=file: captures WDM $FE (A.low). Registers are preserved.
;
; report1(unsigned int id, unsigned long v)
; report2(unsigned int id, unsigned long a, unsigned long b)
; Caller-clean. On entry the 3-byte JSL return sits at 1,S. C pushes
; the value, then the id, so the id word is at 4,S and the long is at
; 6,S (low) and 8,S (high).
; preport(id: integer; v: longint) is the Pascal push order: the id is
; pushed first, so v's low word is at 4,S, its high word at 6,S, and
; the id at 8,S. The caller still removes the 6 argument bytes.
; Names and hex digits are emitted here. A C formatter is not used:
; cciigs emitted a function-local static digit string as a zero word.

        LONGA ON
        LONGI ON

wdm_rep START
        EXPORT report1
        EXPORT report2
        EXPORT preport
        EXPORT wdm_sentinel
; Scratch is absolute-long in bank 0. DBR is the crt0 bank, and this
; segment is not required to be that bank, so a DBR-relative STA would
; miss. $E11E00 is the sentinel. These words sit above it.
report1 ENTRY
        REP #$30
        LONGA ON
        LONGI ON
        LDA 4,S
        STA >$E11E10
        LDA 6,S
        STA >$E11E12
        LDA 8,S
        STA >$E11E14
        JSR emit_name
        LDA #$0020
        JSR emit_a
        LDA >$E11E14
        JSR emit_hex4
        LDA >$E11E12
        JSR emit_hex4
        LDA #$000A
        JSR emit_a
        RTL

report2 ENTRY
        REP #$30
        LONGA ON
        LONGI ON
        LDA 4,S
        STA >$E11E10
        LDA 6,S
        STA >$E11E12
        LDA 8,S
        STA >$E11E14
        LDA 10,S
        STA >$E11E16
        LDA 12,S
        STA >$E11E18
        JSR emit_name
        LDA #$0020
        JSR emit_a
        LDA >$E11E14
        JSR emit_hex4
        LDA >$E11E12
        JSR emit_hex4
        LDA #$0020
        JSR emit_a
        LDA >$E11E18
        JSR emit_hex4
        LDA >$E11E16
        JSR emit_hex4
        LDA #$000A
        JSR emit_a
        RTL

preport ENTRY
        REP #$30
        LONGA ON
        LONGI ON
        LDA 8,S
        STA >$E11E10
        LDA 4,S
        STA >$E11E12
        LDA 6,S
        STA >$E11E14
        JSR emit_name
        LDA #$0020
        JSR emit_a
        LDA >$E11E14
        JSR emit_hex4
        LDA >$E11E12
        JSR emit_hex4
        LDA #$000A
        JSR emit_a
        RTL

wdm_sentinel ENTRY
        REP #$30
        LONGA ON
        LONGI ON
        LDA #$7E57
        STA >$E11E00
        RTL

emit_name
        PHB
        PHK
        PLB
        LDA >$E11E10
        ASL A
        TAX
        LDA names,X
        TAX
        PLB
        PHD
        SEP #$20
        LONGA OFF
        PHK
        PLA
        REP #$20
        LONGA ON
        AND #$00FF
        TAY
        TSC
        SEC
        SBC #4
        TCS
        TCD
        STX <1
        STY <3
        LDY #0
_nch    SEP #$20
        LONGA OFF
        LDA [<1],Y
        REP #$20
        LONGA ON
        AND #$00FF
        BEQ _ndone
        WDM #$FE
        INY
        BRA _nch
_ndone  TSC
        CLC
        ADC #4
        TCS
        PLD
        RTS

emit_hex4
        PHA
        XBA
        LSR A
        LSR A
        LSR A
        LSR A
        JSR emit_nib
        PLA
        PHA
        XBA
        AND #$000F
        JSR emit_nib
        PLA
        PHA
        LSR A
        LSR A
        LSR A
        LSR A
        JSR emit_nib
        PLA
        AND #$000F
        JSR emit_nib
        RTS

emit_nib
        AND #$000F
        CMP #$000A
        BCC _num
        ADC #$0006
_num    ADC #$0030
emit_a
        SEP #$20
        LONGA OFF
        WDM #$FE
        REP #$20
        LONGA ON
        RTS

names   DW n0,n1,n2,n3,n4,n5,n6,n7,n8,n9,n10,n11,n12,n13
        DW p0,p1,p2,p3,p4,p5
        DW t0,t1
n0      DC "float_const_store",I1'0'
n1      DC "cc03_float_mul",I1'0'
n2      DC "float_add",I1'0'
n3      DC "float_sub",I1'0'
n4      DC "float_div",I1'0'
n5      DC "cc03_float_locals_distinct",I1'0'
n6      DC "float_int_roundtrip",I1'0'
n7      DC "float_compare",I1'0'
n8      DC "loopx03_slot_clear_of_runtime",I1'0'
n9      DC "sane_elems_sin",I1'0'
n10     DC "sane_elems_cos",I1'0'
n11     DC "sane_elems_atan",I1'0'
n12     DC "sane_long_roundtrip",I1'0'
n13     DC "sane_double_store",I1'0'
p0      DC "pc_real_add",I1'0'
p1      DC "pc_real_mul",I1'0'
p2      DC "pc_real_div",I1'0'
p3      DC "pc_real_compare",I1'0'
p4      DC "pc01_real_overrun",I1'0'
p5      DC "sane_through_sim_stub",I1'0'
t0      DC "tb_multiply",I1'0'
t1      DC "tb_fixmul",I1'0'
        ENDP

        END
