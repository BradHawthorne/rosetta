;-----------------------------------------------------------------------------
; xmastool.macros.asm - call macros for TOOL061 (validation/xmas2026)
;
; Tool 61 ($3D) is installed as */SYSTEM/TOOLS/TOOL061 and dispatched through
; $E10000 like a system tool; see xmastool.s for the functions.
;-----------------------------------------------------------------------------
        MACRO
&lab    _XmStartUp
&lab    ldx     #$023D
        jsl     $E10000
        MEND

        MACRO
&lab    _XmShutDown
&lab    ldx     #$033D
        jsl     $E10000
        MEND

        MACRO
&lab    _XmStatus &dst
&lab    pha
        ldx     #$063D
        jsl     $E10000
        pla
        sta     &dst
        MEND

        MACRO
&lab    _XmVersion &dst
&lab    pha
        ldx     #$043D
        jsl     $E10000
        pla
        sta     &dst
        MEND

        MACRO
&lab    _XmTelemetry &dst
&lab    pha
        pha
        ldx     #$093D
        jsl     $E10000
        pla
        sta     &dst
        pla
        sta     &dst+2
        MEND

        MACRO
&lab    _XmMusic &on
&lab    pea     &on
        ldx     #$0A3D
        jsl     $E10000
        MEND

        MACRO
&lab    _XmSpeed &dst
&lab    pha
        ldx     #$0B3D
        jsl     $E10000
        pla
        sta     &dst
        MEND

        MACRO
&lab    _XmDemoInit
&lab    ldx     #$0C3D
        jsl     $E10000
        MEND

        MACRO
&lab    _XmDemoFrame &dst
&lab    pha
        ldx     #$0D3D
        jsl     $E10000
        pla
        sta     &dst
        MEND

        MACRO
&lab    _XmDemoExit
&lab    ldx     #$0E3D
        jsl     $E10000
        MEND
