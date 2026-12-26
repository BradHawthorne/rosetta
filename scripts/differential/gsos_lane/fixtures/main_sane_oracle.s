; SIM-10 Apple SANE executable oracle (GS/OS SYSTEM/START S16).
; Operands live in bank $E1 scratch ($E11E40+) so FP816 long pointers are absolute
; and independent of ExpressLoad PBR. Results at $E11E00 for A2GSPU_ASSERT.

        KEEP    Sim10SANE
        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

FOADD           EQU     $0000
FODIV           EQU     $0006
FORTI           EQU     $0014
FOCLASS         EQU     $001C
FOSETENV        EQU     $0001
FOGETENV        EQU     $0003
FOTESTXCP       EQU     $001B
FFEXT           EQU     $0000

INVALID         EQU     $0001
DIVBYZERO       EQU     $0008

RD_NEAREST      EQU     $0000
RD_UPWARD       EQU     $4000
RD_DOWNWARD     EQU     $8000
RD_TOWARD0      EQU     $C000

; Bank $E1 operand slots (10 bytes each)
OP_ZERO         EQU     $1E40
OP_ONE          EQU     $1E4A
OP_15           EQU     $1E54
OP_INF          EQU     $1E5E
OP_QNAN         EQU     $1E68
OP_SNAN         EQU     $1E72
OP_DST          EQU     $1E7C
OP_SCR          EQU     $1E86

        SEGMENT 'Main',CODE

START   PROC
        PHK
        PLB
        REP     #$30
        LONGA     ON
        LONGI     ON

; Seed bank $E1 operands (long absolute stores)
        JSR     SeedOps

; SANEStartUp
        LDX     #$020A
        JSL     $E10000
        STA     >$E11E30

; SANEVersion
        LDX     #$040A
        JSL     $E10000
        STA     >$E11E02

; FOGETENV default
        PEA     FOGETENV
        LDX     #$090A
        JSL     $E10000
        TXA
        STA     >$E11E04

; CLASS zero / inf / qnan / snan
        PEA     $00E1
        PEA     OP_ZERO
        PEA     FOCLASS+FFEXT
        LDX     #$090A
        JSL     $E10000
        TXA
        AND     #$00FF
        STA     >$E11E06

        PEA     $00E1
        PEA     OP_INF
        PEA     FOCLASS+FFEXT
        LDX     #$090A
        JSL     $E10000
        TXA
        AND     #$00FF
        STA     >$E11E08

        PEA     $00E1
        PEA     OP_QNAN
        PEA     FOCLASS+FFEXT
        LDX     #$090A
        JSL     $E10000
        TXA
        AND     #$00FF
        STA     >$E11E0A

        PEA     $00E1
        PEA     OP_SNAN
        PEA     FOCLASS+FFEXT
        LDX     #$090A
        JSL     $E10000
        TXA
        AND     #$00FF
        STA     >$E11E0C

; --- 0/0 ---
        PEA     $0000
        PEA     FOSETENV
        LDX     #$090A
        JSL     $E10000

        JSR     CopyZeroToDst

        PEA     $00E1
        PEA     OP_ZERO
        PEA     $00E1
        PEA     OP_DST
        PEA     FODIV+FFEXT
        LDX     #$090A
        JSL     $E10000

        PEA     $00E1
        PEA     OP_DST
        PEA     FOCLASS+FFEXT
        LDX     #$090A
        JSL     $E10000
        TXA
        AND     #$00FF
        STA     >$E11E0E

        PEA     INVALID
        PEA     FOTESTXCP
        LDX     #$090A
        JSL     $E10000
        TXA
        STA     >$E11E10

        PEA     FOGETENV
        LDX     #$090A
        JSL     $E10000
        TXA
        STA     >$E11E12

; Save 0/0 result extended bytes (NaN payload) at E11E20
        LDA     >$E11E7C
        STA     >$E11E20
        LDA     >$E11E7E
        STA     >$E11E22
        LDA     >$E11E80
        STA     >$E11E24
        LDA     >$E11E82
        STA     >$E11E26
        LDA     >$E11E84
        STA     >$E11E28

; --- 1/0 ---
        PEA     $0000
        PEA     FOSETENV
        LDX     #$090A
        JSL     $E10000

        JSR     CopyOneToDst

        PEA     $00E1
        PEA     OP_ZERO
        PEA     $00E1
        PEA     OP_DST
        PEA     FODIV+FFEXT
        LDX     #$090A
        JSL     $E10000

        PEA     $00E1
        PEA     OP_DST
        PEA     FOCLASS+FFEXT
        LDX     #$090A
        JSL     $E10000
        TXA
        AND     #$00FF
        STA     >$E11E14

        PEA     DIVBYZERO
        PEA     FOTESTXCP
        LDX     #$090A
        JSL     $E10000
        TXA
        STA     >$E11E16

; --- FORTI(1.5) x4 rounding modes ---
        JSR     RoundProbe

; Magic
        SEP     #$20
        LONGA     OFF
        LDA     #'S'
        STA     >$E11E00
        LDA     #'1'
        STA     >$E11E01
        REP     #$20
        LONGA     ON

_spin   BRA     _spin
        ENDP

SeedOps PROC
        ; zero
        LDA     #$0000
        STA     >$E11E40
        STA     >$E11E42
        STA     >$E11E44
        STA     >$E11E46
        STA     >$E11E48
        ; one = 00 00 00 00 00 00 00 80 FF 3F
        STA     >$E11E4A
        STA     >$E11E4C
        STA     >$E11E4E
        LDA     #$8000
        STA     >$E11E50
        LDA     #$3FFF
        STA     >$E11E52
        ; 1.5 = ... C0 FF 3F
        LDA     #$0000
        STA     >$E11E54
        STA     >$E11E56
        STA     >$E11E58
        LDA     #$C000
        STA     >$E11E5A
        LDA     #$3FFF
        STA     >$E11E5C
        ; +Inf = ... 80 FF 7F
        LDA     #$0000
        STA     >$E11E5E
        STA     >$E11E60
        STA     >$E11E62
        LDA     #$8000
        STA     >$E11E64
        LDA     #$7FFF
        STA     >$E11E66
        ; QNaN = ... C0 FF 7F
        LDA     #$0000
        STA     >$E11E68
        STA     >$E11E6A
        STA     >$E11E6C
        LDA     #$C000
        STA     >$E11E6E
        LDA     #$7FFF
        STA     >$E11E70
        ; SNaN = ... A0 FF 7F
        LDA     #$0000
        STA     >$E11E72
        STA     >$E11E74
        STA     >$E11E76
        LDA     #$A000
        STA     >$E11E78
        LDA     #$7FFF
        STA     >$E11E7A
        RTS
        ENDP

CopyZeroToDst PROC
        LDA     >$E11E40
        STA     >$E11E7C
        LDA     >$E11E42
        STA     >$E11E7E
        LDA     >$E11E44
        STA     >$E11E80
        LDA     >$E11E46
        STA     >$E11E82
        LDA     >$E11E48
        STA     >$E11E84
        RTS
        ENDP

CopyOneToDst PROC
        LDA     >$E11E4A
        STA     >$E11E7C
        LDA     >$E11E4C
        STA     >$E11E7E
        LDA     >$E11E4E
        STA     >$E11E80
        LDA     >$E11E50
        STA     >$E11E82
        LDA     >$E11E52
        STA     >$E11E84
        RTS
        ENDP

Copy15ToScr PROC
        LDA     >$E11E54
        STA     >$E11E86
        LDA     >$E11E56
        STA     >$E11E88
        LDA     >$E11E58
        STA     >$E11E8A
        LDA     >$E11E5A
        STA     >$E11E8C
        LDA     >$E11E5C
        STA     >$E11E8E
        RTS
        ENDP

RoundProbe PROC
        PEA     RD_NEAREST
        PEA     FOSETENV
        LDX     #$090A
        JSL     $E10000
        JSR     Copy15ToScr
        PEA     $00E1
        PEA     OP_SCR
        PEA     FORTI+FFEXT
        LDX     #$090A
        JSL     $E10000
        LDA     >$E11E8E
        STA     >$E11E18

        PEA     RD_UPWARD
        PEA     FOSETENV
        LDX     #$090A
        JSL     $E10000
        JSR     Copy15ToScr
        PEA     $00E1
        PEA     OP_SCR
        PEA     FORTI+FFEXT
        LDX     #$090A
        JSL     $E10000
        LDA     >$E11E8E
        STA     >$E11E1A

        PEA     RD_DOWNWARD
        PEA     FOSETENV
        LDX     #$090A
        JSL     $E10000
        JSR     Copy15ToScr
        PEA     $00E1
        PEA     OP_SCR
        PEA     FORTI+FFEXT
        LDX     #$090A
        JSL     $E10000
        LDA     >$E11E8E
        STA     >$E11E1C

        PEA     RD_TOWARD0
        PEA     FOSETENV
        LDX     #$090A
        JSL     $E10000
        JSR     Copy15ToScr
        PEA     $00E1
        PEA     OP_SCR
        PEA     FORTI+FFEXT
        LDX     #$090A
        JSL     $E10000
        LDA     >$E11E8E
        STA     >$E11E1E
        RTS
        ENDP

        END


