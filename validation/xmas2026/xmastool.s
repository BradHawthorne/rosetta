;-----------------------------------------------------------------------------
; xmastool.s - Rosetta Christmas 2026: TOOL061 ($BA), the demo's runtime tool
;
; Installed as */SYSTEM/TOOLS/TOOL061 and loaded with LoadOneTool(61).  One
; tool set serves both the S16 application and the Telemetry NDA:
;   9  XmTelemetry()      -> long  pointer to the live telemetry block
;   10 XmMusic(on)                 start/stop "Carol of the Bells" on the DOC
;   11 XmSpeed()          -> word  CPU speed, MHz * 100 (calibrated loop)
;   12 XmDemoInit()                enter the Act 4 320-mode scene
;   13 XmDemoFrame()      -> word  render one frame; render time in 0.1 ms
;   14 XmDemoExit()                restore SCBs and palettes
; StartUp installs a 60 Hz heartbeat task (tick counter + DOC sequencer);
; ShutDown removes it.  Functions are entered in 16-bit native mode with two
; return addresses on the stack (parameters / results from 7,S), set their own
; data bank, and never touch the caller's direct page.
;
; Act 4 is a bare-metal kernel: 320-mode SHR with per-scanline SCBs (16
; palettes x 12 sky colours = a 168-colour animated aurora gradient), SCB
; fill mode (a rotating 3D star and the tree are drawn as span edges only --
; the video hardware fills the spans), three-layer parallax snow, an MVN
; scroller and a VBL-counter frame timer.
;-----------------------------------------------------------------------------

        INCLUDE 'stdlib/toolbox/misc.macros.asm'
        INCLUDE 'stdlib/toolbox/sound.macros.asm'
        INCLUDE 'stdlib/toolbox/intmath.macros.asm'

        INCLUDE 'xmasequ.s'
NFLAKE  equ     96
SKYEND  equ     168
SNOWEND equ     156                     ; flakes stop at the snowfield

Tool    START
        dc      i4'(FPTEnd-FPT)/4+1'
FPT     dc      i4'TBoot-1'             ; 1 BootInit
        dc      i4'TStartUp-1'          ; 2 StartUp
        dc      i4'TShutDown-1'         ; 3 ShutDown
        dc      i4'TVersion-1'          ; 4 Version
        dc      i4'TBoot-1'             ; 5 Reset
        dc      i4'TStatus-1'           ; 6 Status
        dc      i4'TRsv-1'              ; 7 reserved
        dc      i4'TRsv-1'              ; 8 reserved
        dc      i4'XmTelemetry-1'       ; 9
        dc      i4'XmMusic-1'           ; 10
        dc      i4'XmSpeed-1'           ; 11
        dc      i4'XmDemoInit-1'        ; 12
        dc      i4'XmDemoFrame-1'       ; 13
        dc      i4'XmDemoExit-1'        ; 14
FPTEnd  anop

;-----------------------------------------------------------------------------
TBoot   anop
        lda     #0
        clc
        rtl

TRsv    anop
        lda     #$0002                  ; function not implemented
        sec
        rtl

TVersion anop                           ; -> word at 7,S
        lda     #$0100
        sta     7,s
        lda     #0
        clc
        rtl

TStatus anop
        phb
        phk
        plb
        lda     Active
        sta     8,s
        plb
        lda     #0
        clc
        rtl

TStartUp anop
        phb
        phk
        plb
        lda     Active
        bne     su9
        lda     #1
        sta     HBCount
        _SetHeartBeat #HBTask
        lda     #1
        sta     Active
su9     inc     TCalls
        plb
        lda     #0
        clc
        rtl

TShutDown anop
        phb
        phk
        plb
        lda     Active
        beq     sd9
        jsr     MusicOff
        _DelHeartBeat #HBTask
        stz     Active
sd9     plb
        lda     #0
        clc
        rtl

;-----------------------------------------------------------------------------
; Heartbeat task: every tick.  Entered by JSL from the interrupt handler.
HBTask  dc      i4'0'                   ; link
HBCount dc      i2'1'                   ; ticks until the next call
        dc      i2'$A55A'               ; signature
        php
        rep     #$30
        longa   on
        longi   on
        phb
        phk
        plb
        lda     #1
        sta     HBCount
        inc     TTicks
        bne     hb1
        inc     TTicks+2
hb1     lda     TMusic
        beq     hb9
        jsr     Sequencer
hb9     jsr     SparkRec
        plb
        plp
        rtl

; SparkRec: the app's sparkline history, recorded here at 60 Hz because the
; app's own loop runs at a few Hz while it draws: per 2-tick slot, the peak
; of the bell voice and of the six-voice DOC sum / 4
SparkRec anop
        lda     TTicks
        lsr     a
        bcs     hs1                     ; odd tick: same slot
        lda     TSparkI                 ; even tick: next slot
        inc     a
        and     #$7F
        sta     TSparkI
        tax
        sep     #$20
        longa   off
        stz     TSpark,x
        stz     TSparkD,x
        rep     #$20
        longa   on
        bra     hs2
hs1     ldx     TSparkI
hs2     lda     TLevels
        and     #$00FF
        sep     #$20
        longa   off
        cmp     TSpark,x
        bcc     hs3
        sta     TSpark,x
hs3     rep     #$20
        longa   on
        stz     HsSum
        ldy     #0
hs4     lda     TLevels,y
        and     #$00FF
        clc
        adc     HsSum
        sta     HsSum
        iny
        iny
        cpy     #12
        bcc     hs4
        lda     HsSum
        lsr     a
        lsr     a
        cmp     #256
        bcc     hs5
        lda     #255
hs5     sep     #$20
        longa   off
        cmp     TSparkD,x
        bcc     hs6
        sta     TSparkD,x
hs6     rep     #$20
        longa   on
        rts

;-----------------------------------------------------------------------------
XmTelemetry anop                        ; -> long at 8,S (after PHB)
        phb
        phk
        plb
        inc     TCalls
        lda     #TSig
        sta     8,s
        lda     #^TSig
        sta     10,s
        plb
        lda     #0
        clc
        rtl

;-----------------------------------------------------------------------------
XmSpeed anop                            ; -> word: MHz * 100
        phb
        phk
        plb
        inc     TCalls
        lda     TTicks
sp1     cmp     TTicks                  ; align to a tick edge
        beq     sp1
        lda     TTicks
        sta     SpStart
        ldx     #0
sp2     inx                             ; 2 cycles
        beq     sp8                     ; 2 (not taken): no heartbeat
        lda     TTicks                  ; 5
        cmp     SpStart                 ; 5
        beq     sp2                     ; 3  = 17 cycles per pass
        ; MHz*100 = passes * 17 * 60 / 10000 = passes * 102 / 1000
        stx     SpCount
        _Multiply SpCount,#102,SpProd
        _LongDivide SpProd,#1000,SpDiv  ; quotient, remainder
        lda     SpDiv
        sta     TMHz
        bra     sp9
sp8     stz     TMHz
sp9     lda     TMHz
        sta     8,s
        plb
        lda     #0
        clc
        rtl

;-----------------------------------------------------------------------------
; XmMusic(on): word parameter at 8,S (after PHB); removes it.
XmMusic anop
        phb
        phk
        plb
        inc     TCalls
        lda     8,s
        beq     mu0
        jsr     MusicOn
        bra     mu1
mu0     jsr     MusicOff
mu1     plb
        lda     5,s                     ; drop the 2-byte parameter
        sta     7,s
        lda     3,s
        sta     5,s
        lda     1,s
        sta     3,s
        pla
        lda     #0
        clc
        rtl

MusicOn anop
        lda     TMusic
        beq     mo0
        rts
mo0     _WriteRamBlock #Waves,#$8000,#1280
        ldx     #10
mo1     lda     VStartTab,x
        sta     VPos,x
        stz     VDur,x
        stz     VLevel,x
        stz     VOn,x
        stz     TLevels,x
        sep     #$20
        longa   off
        lda     VOsc,x                  ; frequency 0, volume 0
        sta     DocReg
        lda     #0
        jsr     DocW
        lda     VOsc,x
        ora     #$20
        sta     DocReg
        lda     #0
        jsr     DocW
        lda     VOsc,x
        ora     #$40
        sta     DocReg
        lda     #0
        jsr     DocW
        lda     VOsc,x                  ; wavetable page
        ora     #$80
        sta     DocReg
        lda     VPage,x
        jsr     DocW
        lda     VOsc,x                  ; 256-byte table, resolution 0
        ora     #$C0
        sta     DocReg
        lda     #0
        jsr     DocW
        lda     VOsc,x                  ; control: run, free mode, channel 0
        ora     #$A0
        sta     DocReg
        lda     #0
        jsr     DocW
        rep     #$20
        longa   on
        dex
        dex
        bpl     mo1
        stz     TBar
        lda     #1
        sta     TMusic                  ; the heartbeat takes over
        rts

MusicOff anop
        lda     TMusic
        bne     mf0
        rts
mf0     stz     TMusic
        ldx     #10
mf1     stz     TLevels,x
        stz     VLevel,x
        sep     #$20
        longa   off
        lda     VOsc,x
        ora     #$40
        sta     DocReg
        lda     #0
        jsr     DocW
        lda     VOsc,x
        ora     #$A0
        sta     DocReg
        lda     #1                      ; halt
        jsr     DocW
        rep     #$20
        longa   on
        dex
        dex
        bpl     mf1
        rts

; DocW: write A (8-bit) to DOC register DocReg.  m=1.
        longa   off
DocW    pha
dw1     lda     >$C03C
        bmi     dw1                     ; GLU busy
        and     #$0F                    ; keep volume; registers; no auto-inc
        sta     >$C03C
        lda     DocReg
        sta     >$C03E
        pla
        sta     >$C03D
        rts
        longa   on

;-----------------------------------------------------------------------------
; Sequencer: 6 voices, called every tick by the heartbeat.  m=0 x=0.
Sequencer anop
        ldx     #10
sq1     lda     VDur,x
        beq     sq2
        dec     a
        sta     VDur,x
        bne     sq3
sq2     jsr     NextEvent
sq3     jsr     Envelope
        dex
        dex
        bpl     sq1
        lda     VPos                    ; song position: bar of the lead
        sec
        sbc     VStartTab
        lsr     a
        lsr     a
        lsr     a
        sta     TBar
        rts

NextEvent anop
ne0     ldy     VPos,x
        lda     SongLead,y
        and     #$00FF
        cmp     #$00FF
        bne     ne1
        lda     VStartTab,x
        sta     VPos,x
        bra     ne0
ne1     sta     VNote,x
        lda     SongLead+1,y
        and     #$00FF
        sta     VDur,x
        iny
        iny
        tya
        sta     VPos,x
        lda     VNote,x
        bne     ne2
        stz     VOn,x
        rts
ne2     asl     a
        tay
        lda     FreqTab,y
        sta     DocFC
        sep     #$20
        longa   off
        lda     VOsc,x
        sta     DocReg
        lda     DocFC
        jsr     DocW
        lda     VOsc,x
        ora     #$20
        sta     DocReg
        lda     DocFC+1
        jsr     DocW
        rep     #$20
        longa   on
        lda     #1
        sta     VOn,x
        lda     VType,x
        cmp     #1                      ; pads ramp up; others strike
        beq     ne3
        lda     VPeak,x
        sta     VLevel,x
ne3     rts

Envelope anop
        lda     VType,x
        cmp     #1
        beq     evPad
        lda     VLevel,x                ; decay: L -= (L >> shift) + 1
        beq     evSet
        sta     EnvTmp
        ldy     VShift,x
ev1     lsr     a
        dey
        bne     ev1
        inc     a
        sta     EnvTmp2
        lda     EnvTmp
        sec
        sbc     EnvTmp2
        bcs     evSet
        lda     #0
        bra     evSet
evPad   lda     VOn,x
        beq     evRel
        lda     VLevel,x
        clc
        adc     #5
        cmp     VPeak,x
        bcc     evSet
        lda     VPeak,x
        bra     evSet
evRel   lda     VLevel,x
        sec
        sbc     #3
        bcs     evSet
        lda     #0
evSet   sta     VLevel,x
        sta     TLevels,x
        sep     #$20
        longa   off
        lda     VOsc,x
        ora     #$40
        sta     DocReg
        lda     VLevel,x
        jsr     DocW
        rep     #$20
        longa   on
        rts

;=============================================================================
; Act 4: the 320-mode demoscene kernel
;=============================================================================
XmDemoInit anop
        phb
        phk
        plb
        inc     TCalls
        ldx     #766                    ; save SCBs + palettes ($E19D00-$E19FFF)
di1     lda     >$E19D00,x
        sta     SaveBuf,x
        dex
        dex
        bpl     di1
        phk                             ; patch the scroller's MVN source bank
        sep     #$20
        longa   off
        pla
        sta     MvnOp+2
        rep     #$20
        longa   on
        jsr     WaitVBL                 ; black out first: every palette 0,
        lda     #0                      ; then SCBs and pixels change unseen
        ldx     #510
di3     sta     >$E19E00,x
        dex
        dex
        bpl     di3
        sep     #$20                    ; SCBs
        longa   off
        ldx     #0
di6     lda     SCBTab,x
        sta     >$E19D00,x
        inx
        cpx     #200
        bcc     di6
        rep     #$20
        longa   on
        lda     #0                      ; clear the pixels
        ldx     #31998
di2     sta     >$E12000,x
        dex
        dex
        bpl     di2
        jsr     DrawScene
        jsr     WaitVBL                 ; the scene is drawn: light it up
        jsr     SetConst
        jsr     DoPalettes
        plb
        lda     #0
        clc
        rtl

; SetConst: the palette entries DoPalettes leaves alone
SetConst anop
        ldx     #0                      ; constant palette entries 13/15
di4     txa
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        tay
        lda     TreeCol,y               ; tree shade / trunk per band
        sta     >$E19E00+26,x
        lda     #$0FFF                  ; snow white
        sta     >$E19E00+30,x
        txa
        clc
        adc     #32
        tax
        cpx     #14*32
        bcc     di4
        ldx     #32                     ; fill-mode palettes 1-13: colour 0 is
dia     lda     #$0F0F                  ; never shown on the IIgs (a 0 pixel
        sta     >$E19E00,x              ; repeats its left neighbour), so a
        txa                             ; magenta there marks the fill pixels
        clc                             ; for capture tools that render SHR
        adc     #32                     ; memory without fill mode
        tax
        cpx     #14*32
        bcc     dia
        ldx     #30                     ; palette 14: scroller rainbow
di5     lda     Rainbow,x
        sta     >$E19E00+14*32,x
        dex
        dex
        bpl     di5
        lda     #$0F22                  ; palette 15: status line
        sta     >$E19E00+15*32+2
        lda     #$02C2
        sta     >$E19E00+15*32+4
        lda     #$0888
        sta     >$E19E00+15*32+6
        lda     #$0FC1
        sta     >$E19E00+15*32+28
        lda     #$0FFF
        sta     >$E19E00+15*32+30
        rts

; DrawScene: line starts, tree, title, scroller strip, snow
DrawScene anop
        ldy     #0                      ; y = line
di7     tya
        asl     a
        tax
        lda     LineOff,x
        tax
        sep     #$20
        longa   off
        cpy     #16
        bcs     di8
        lda     CiTab,y                 ; title band: solid sky colour
        sta     Tmp
        asl     a
        asl     a
        asl     a
        asl     a
        ora     Tmp
        jsr     FillLine
        bra     di10
di8     cpy     #SKYEND
        bcs     di9
        lda     CiTab,y                 ; fill-mode sky: one nonzero pixel
        asl     a
        asl     a
        asl     a
        asl     a
        sta     >$E12000,x
        bra     di10
di9     cpy     #172
        bcs     di10
        lda     #$EE                    ; gold rule
        jsr     FillLine
di10    rep     #$20
        longa   on
        iny
        cpy     #200
        bcc     di7
        ; the tree: raster once, spans kept for the snow
        lda     #$FFFF
        ldx     #398
di11    sta     SpanL1,x
        sta     SpanL2,x
        dex
        dex
        bpl     di11
        ldx     #0
di12    lda     TreePts,x
        sta     VX,x
        lda     TreePts+2,x
        sta     VY,x
        inx
        inx
        inx
        inx
        cpx     #TreeN*4
        bcc     di12
        lda     #TreeN
        sta     PolyN
        jsr     PolyPack
        lda     #13
        sta     PolyColor
        stz     TrackDirty
        jsr     RasterPoly
        jsr     Ornaments
        stz     SnowDN
        ; title and the scroller strip
        lda     #4
        sta     TxtY
        lda     #36
        sta     TxtX
        lda     #15
        sta     TxtFg
        lda     #$FF
        sta     TxtBg
        lda     #TitleStr
        sta     TxtPtr
        jsr     DrawText
        jsr     BuildStrip
        ; snow
        ldx     #0
di13    jsr     SnowRX
        sta     SnowX,x
        jsr     Rand
        and     #$7F00
        clc
        adc     #$1000
        sta     SnowY,x
        txa
        lsr     a
        and     #3
        asl     a
        tay
        lda     LayerSpd,y
        sta     SnowS,x
        inx
        inx
        cpx     #NFLAKE*2
        bcc     di13
        stz     DirtyN
        stz     DFrame
        stz     ScrollPos
        stz     TDemoFrames
        rts

; SnowRX -> A: a flake's byte column, 1..159 (byte 0 holds the line's colour)
SnowRX  anop
        jsr     Rand
        and     #$007F
        sta     Tmp
        jsr     Rand
        and     #$001F
        sec
        adc     Tmp
        rts

; WaitVBL: wait for the start of vertical blank (bounded if the counter
; never moves)
WaitVBL anop
        ldx     #0
wv1     jsr     ReadLine
        cmp     #64
        bcs     wv2
        dex
        bne     wv1
wv2     ldx     #0
wv3     jsr     ReadLine
        cmp     #64
        bcc     wv4
        dex
        bne     wv3
wv4     rts

        longa   off
FillLine anop                           ; A = byte, X = line offset; m=1
        phx
        phy
        ldy     #160
fl1     sta     >$E12000,x
        inx
        dey
        bne     fl1
        ply
        plx
        rts
        longa   on

LayerSpd dc     i2'96,176,288,176'

;-----------------------------------------------------------------------------
XmDemoExit anop
        phb
        phk
        plb
        inc     TCalls
        jsr     WaitVBL                 ; black, then SCBs, then blank
        lda     #0                      ; pixels, and only then the
        ldx     #510                    ; desktop's palettes come back:
dx0     sta     >$E19E00,x              ; no frame shows 320-mode bytes
        dex                             ; through 640-mode SCBs
        dex
        bpl     dx0
        ldx     #254
dx1     lda     SaveBuf,x
        sta     >$E19D00,x
        dex
        dex
        bpl     dx1
        lda     #0
        ldx     #31998
dx2     sta     >$E12000,x
        dex
        dex
        bpl     dx2
        jsr     WaitVBL
        ldx     #510
dx3     lda     SaveBuf+256,x
        sta     >$E19E00,x
        dex
        dex
        bpl     dx3
        plb
        lda     #0
        clc
        rtl

;-----------------------------------------------------------------------------
XmDemoFrame anop                        ; -> word at 8,S: render time, 0.1 ms
        phb
        phk
        plb
        inc     TCalls
        lda     TTicks                  ; wait for the next VBL tick
        sta     FrT0
df0     lda     TTicks
        cmp     FrT0
        bne     df1
        lda     TMusic                  ; (a dead heartbeat must not hang)
        ora     Active
        bne     df0
df1     lda     TTicks
        sta     FrT0
        jsr     ReadLine
        sta     FrL0
        inc     DFrame
        inc     TDemoFrames
        jsr     DoPalettes
        jsr     EraseDirty
        jsr     DoStar
        jsr     DoSnow
        jsr     DoScroll
        lda     DFrame
        and     #7
        bne     df2
        jsr     DoStatus
df2     jsr     ReadLine                ; lines = dL + 262 * dTicks
        sec
        sbc     FrL0
        sta     FrLines
        lda     TTicks
        sec
        sbc     FrT0
        beq     df4
        tax
df3     lda     FrLines
        clc
        adc     #262
        sta     FrLines
        dex
        bne     df3
df4     _Multiply FrLines,#163,FrProd  ; 0.1 ms = lines * 0.6356
        lda     FrProd+1
        sta     TFrameT
        sta     8,s
        plb
        lda     #0
        clc
        rtl

; ReadLine -> A: scan lines since the start of VBL (0..261)
ReadLine anop
        sep     #$20
        longa   off
        lda     >$C02E
        xba
        lda     >$C02F
        rep     #$20
        longa   on
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        and     #$01FF                  ; $0FA..$1FF
        sec
        sbc     #$1C8                   ; VBL starts at line 200 ($1C8)
        bcs     rl1
        clc
        adc     #262
rl1     rts

;-----------------------------------------------------------------------------
DoPalettes anop
        lda     DFrame
        asl     a
        and     #$FF
        sta     PhA                     ; y*5 + 2t
        lda     DFrame
        asl     a
        adc     DFrame
        eor     #$FFFF
        clc
        adc     #64+1
        and     #$FF
        sta     PhB                     ; y*3 + 64 - 3t
        ldy     #0
dp1     ldx     PhA
        lda     Sin4,x
        and     #$FF
        sta     Tmp
        ldx     PhB
        lda     Sin4,x
        and     #$FF
        clc
        adc     Tmp                     ; 0..30
        asl     a
        asl     a
        asl     a
        asl     a
        sta     Tmp
        lda     AurEnv,y
        and     #$FF
        ora     Tmp
        tax
        lda     MulQ,x                  ; quarter steps 0..60
        and     #$FF
        sta     Tmp
        tya
        and     #3
        tax
        lda     Dith4,x                 ; + ordered dither, then /4
        and     #$FF
        clc
        adc     Tmp
        lsr     a
        lsr     a
        sta     AurG                    ; aurora intensity 0..15
        tya
        asl     a
        tax
        lda     SkyBase,x
        and     #$00F0                  ; green += g
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        clc
        adc     AurG
        cmp     #16
        bcc     dp2
        lda     #15
dp2     asl     a
        asl     a
        asl     a
        asl     a
        sta     ColG
        lda     AurG                    ; blue += g/2
        lsr     a
        sta     Tmp
        lda     SkyBase,x
        and     #$000F
        clc
        adc     Tmp
        cmp     #16
        bcc     dp3
        lda     #15
dp3     sta     ColB
        lda     AurG                    ; red += g/4 (violet fringe)
        lsr     a
        lsr     a
        xba
        clc
        adc     SkyBase,x
        and     #$0F00
        ora     ColG
        ora     ColB
        sta     Tmp
        lda     PalOff,x
        tax
        lda     Tmp
        sta     >$E19E00,x
        lda     PhA
        clc
        adc     #5
        and     #$FF
        sta     PhA
        lda     PhB
        clc
        adc     #3
        and     #$FF
        sta     PhB
        iny
        cpy     #SKYEND
        bcs     dp4
        brl     dp1
dp4     lda     StarCos                 ; colour 14: star gold / ornaments
        bpl     dp5
        eor     #$FFFF
        inc     a
dp5     lsr     a
        lsr     a
        lsr     a
        cmp     #16
        bcc     dp6
        lda     #15
dp6     asl     a
        tax
        lda     GoldTab,x
        ldx     #0
dp7     sta     >$E19E00+28,x           ; palettes 0..6: the star's lines
        pha
        txa
        clc
        adc     #32
        tax
        pla
        cpx     #7*32
        bcc     dp7
        lda     DFrame
        lsr     a
        lsr     a
        lsr     a
        sta     Tmp
        ldx     #7*32                   ; palettes 7..13: ornaments twinkle
        ldy     #7
dp8     tya
        clc
        adc     Tmp
        and     #7
        asl     a
        phx
        tax
        lda     OrnCyc,x
        plx
        sta     >$E19E00+28,x
        txa
        clc
        adc     #32
        tax
        iny
        cpx     #14*32
        bcc     dp8
        lda     DFrame                  ; scroller rainbow rotates
        lsr     a
        lsr     a
        and     #7
        asl     a
        tay
        ldx     #2
dp9     lda     Rainbow+2,y
        sta     >$E19E00+14*32,x
        iny
        iny
        cpy     #16
        bcc     dp10
        ldy     #0
dp10    inx
        inx
        cpx     #18
        bcc     dp9
        rts

;-----------------------------------------------------------------------------
EraseDirty anop
        ldy     DirtyN
        beq     ed9
        sep     #$20
        longa   off
ed1     dey
        dey
        ldx     Dirty,y
        lda     #0
        sta     >$E12000,x
        cpy     #0
        bne     ed1
        rep     #$20
        longa   on
ed9     stz     DirtyN
        rts

;-----------------------------------------------------------------------------
DoStar  anop
        lda     #$FFFF                  ; forget last frame's star spans
        ldx     #(16*2)
ds0     sta     SpanL1,x
        sta     SpanL2,x
        inx
        inx
        cpx     #(76*2)                 ; (the tree starts at line 76)
        bcc     ds0
        lda     DFrame                  ; spin (Y axis)
        asl     a
        clc
        adc     #64
        and     #$FF
        tax
        lda     Sin8,x
        jsr     Sext
        sta     StarCos
        stz     SinB                    ; upright: a symmetric Y-axis spin,
        lda     #127                    ; never more than 4 crossings a line
        sta     CosB
        ldx     #0                      ; 10 vertices
        ldy     #0
ds1     phx
        phy
        lda     StarPts,y
        jsr     Sext
        sta     Px
        lda     StarPts+1,y
        jsr     Sext
        sta     Py
        lda     Px                      ; x1 = (px*cb - py*sb) >> 7
        ldx     CosB
        jsr     SMul
        sta     Tmp
        lda     Py
        ldx     SinB
        jsr     SMul
        sta     Tmp2
        lda     Tmp
        sec
        sbc     Tmp2
        jsr     Asr7
        sta     X1
        lda     Px                      ; y1 = (px*sb + py*cb) >> 7
        ldx     SinB
        jsr     SMul
        sta     Tmp
        lda     Py
        ldx     CosB
        jsr     SMul
        clc
        adc     Tmp
        jsr     Asr7
        clc
        adc     #46
        sta     Tmp2
        lda     X1                      ; x2 = (x1*ca) >> 7
        ldx     StarCos
        jsr     SMul
        jsr     Asr7
        clc
        adc     #160
        ply
        plx
        sta     VX,x
        lda     Tmp2
        sta     VY,x
        inx
        inx
        iny
        iny
        cpx     #20
        bcc     ds1
        lda     #10
        sta     PolyN
        lda     #14
        sta     PolyColor
        lda     #1
        sta     TrackDirty
        jmp     RasterPoly

; Sext: sign-extend the low byte of A
Sext    and     #$00FF
        cmp     #$0080
        bcc     sx1
        ora     #$FF00
sx1     rts

; Asr7: arithmetic shift right 7
Asr7    ldy     #7
as1     cmp     #$8000
        ror     a
        dey
        bne     as1
        rts

; SMul: A * X (signed, |a|,|x| < 256) -> A
SMul    sta     MulA
        stx     MulB
        stz     MulNeg
        lda     MulA
        bpl     sm1
        eor     #$FFFF
        inc     a
        sta     MulA
        inc     MulNeg
sm1     lda     MulB
        bpl     sm2
        eor     #$FFFF
        inc     a
        sta     MulB
        lda     MulNeg
        eor     #1
        sta     MulNeg
sm2     lda     #0
        ldx     #8
sm3     lsr     MulB
        bcc     sm4
        clc
        adc     MulA
sm4     asl     MulA
        dex
        bne     sm3
        ldx     MulNeg
        beq     sm5
        eor     #$FFFF
        inc     a
sm5     rts

; PolyPack: nothing to do (VX/VY hold word pairs at 4-byte stride for the
; tree); repack them to the 2-byte stride RasterPoly reads.
PolyPack anop
        ldx     #0
        ldy     #0
pp1     lda     VX,y
        sta     VX,x
        lda     VY,y
        sta     VY,x
        iny
        iny
        iny
        iny
        inx
        inx
        cpx     #TreeN*2
        bcc     pp1
        rts

;-----------------------------------------------------------------------------
; RasterPoly: VX/VY[0..PolyN-1] (words) -> span edges on the screen in colour
; PolyColor; sets the Span tables; logs dirty bytes if TrackDirty.
RasterPoly anop
        lda     #199
        sta     YMin
        stz     YMax
        stz     EdgeK
rp1     lda     EdgeK                   ; edge k -> k+1
        asl     a
        tax
        lda     VX,x
        sta     Ex0
        lda     VY,x
        sta     Ey0
        lda     EdgeK
        inc     a
        cmp     PolyN
        bcc     rp2
        lda     #0
rp2     asl     a
        tax
        lda     VX,x
        sta     Ex1
        lda     VY,x
        sta     Ey1
        cmp     Ey0
        bne     rp3
        brl     rp9                     ; horizontal: no crossings
rp3     bcs     rp4                     ; y1 > y0
        lda     Ex0                     ; swap so that y0 < y1
        ldx     Ex1
        sta     Ex1
        stx     Ex0
        lda     Ey0
        ldx     Ey1
        sta     Ey1
        stx     Ey0
rp4     lda     Ey0
        cmp     YMin
        bcs     rp5
        sta     YMin
rp5     lda     Ey1
        cmp     YMax
        bcc     rp6
        sta     YMax
rp6     lda     Ey1                     ; slope = |dx| * 256 / dy
        sec
        sbc     Ey0
        sta     DivB
        stz     SlNeg
        lda     Ex1
        sec
        sbc     Ex0
        bpl     rp7
        eor     #$FFFF
        inc     a
        inc     SlNeg
rp7     xba                             ; * 256 (|dx| < 256)
        and     #$FF00
        sta     DivA
        jsr     Div16
        ldx     SlNeg
        beq     rp8
        eor     #$FFFF
        inc     a
rp8     sta     Slope
        lda     Ex0
        xba
        and     #$FF00
        ora     #$0080
        sta     EX
        ldy     Ey0
rpl     tya                             ; add a crossing at line y
        asl     a
        tax
        lda     CrossN,x
        cmp     #4
        bcs     rpn
        inc     a
        sta     CrossN,x
        dec     a
        asl     a
        sta     Tmp
        tya
        asl     a
        asl     a
        asl     a
        clc
        adc     Tmp
        tax
        lda     EX
        xba
        and     #$00FF
        sta     Cross,x
rpn     lda     EX
        clc
        adc     Slope
        sta     EX
        iny
        cpy     Ey1
        bcc     rpl
rp9     inc     EdgeK
        lda     EdgeK
        cmp     PolyN
        bcs     rpE
        brl     rp1
rpE     ldy     YMin                    ; emit the spans
rpe1    jsr     EmitLine
        iny
        cpy     YMax
        bcc     rpe1
        beq     rpe1
        rts

; EmitLine: line Y; sorts its crossings, writes the edges, sets the spans
EmitLine anop
        tya
        asl     a
        tax
        lda     CrossN,x
        stz     CrossN,x
        sta     NCross
        cmp     #2
        bcs     el1
        rts
el1     tya                             ; base of the crossing list
        asl     a
        asl     a
        asl     a
        sta     CBase
        jsr     SortCross
        ldx     CBase
        lda     Cross,x
        sta     SL
        lda     Cross+2,x
        sta     SR
        tya
        asl     a
        tax
        lda     SL
        sta     SpanL1,x
        lda     SR
        sta     SpanR1,x
        jsr     EmitSpan
        lda     NCross
        cmp     #4
        bcc     el9
        ldx     CBase
        lda     Cross+4,x
        sta     SL
        lda     Cross+6,x
        sta     SR
        tya
        asl     a
        tax
        lda     SL
        sta     SpanL2,x
        lda     SR
        sta     SpanR2,x
        jsr     EmitSpan
el9     rts

SortCross anop                          ; bubble sort NCross words at CBase
        lda     NCross
        dec     a
        sta     SortI
so1     ldx     CBase
        lda     SortI
        sta     SortJ
so2     lda     Cross,x
        cmp     Cross+2,x
        bcc     so3
        beq     so3
        pha
        lda     Cross+2,x
        sta     Cross,x
        pla
        sta     Cross+2,x
so3     inx
        inx
        dec     SortJ
        bne     so2
        dec     SortI
        bne     so1
        rts

; EmitSpan: span [SL,SR) on line Y: colour PolyColor at SL, sky at SR
EmitSpan anop
        lda     SL
        cmp     SR
        bcc     es1
        rts
es1     lda     PolyColor
        sta     PixV
        lda     SL
        jsr     PutNib
        lda     CiTab,y
        and     #$FF
        sta     PixV
        lda     SR
        jmp     PutNib

; PutNib: set nibble PixV at pixel A of line Y (fill-mode edge); the other
; nibble of the byte is kept
PutNib  anop
        lsr     a
        sta     Tmp
        lda     PixV
        ldx     #$F0
        bcs     pn1                     ; odd pixel: low nibble
        asl     a
        asl     a
        asl     a
        asl     a
        ldx     #$0F
pn1     sta     Tmp2
        stx     PnMask
        tya
        asl     a
        tax
        lda     LineOff,x
        clc
        adc     Tmp
        tax
        sep     #$20
        longa   off
        lda     >$E12000,x
        and     PnMask
        ora     Tmp2
        sta     >$E12000,x
        rep     #$20
        longa   on
        lda     TrackDirty
        beq     pn9
        txa
        ldx     DirtyN
        cpx     #DirtyMax
        bcs     pn9
        sta     Dirty,x
        inx
        inx
        stx     DirtyN
pn9     rts

; Div16: DivA / DivB -> A (unsigned)
Div16   anop
        lda     #0
        ldx     #16
dv1     asl     DivA
        rol     a
        cmp     DivB
        bcc     dv2
        sbc     DivB
        inc     DivA
dv2     dex
        bne     dv1
        lda     DivA
        rts

; Ornaments: frost on each tier's last line (its span starts white), then
; the baubles and garland bytes gen_xmasdata.py placed inside the spans
Ornaments anop
        ldx     #0
or0     lda     FrostY,x
        beq     or1a
        phx
        tay
        asl     a
        tax
        lda     #15
        sta     PixV
        lda     SpanL1,x
        jsr     PutNib
        plx
        inx
        inx
        bra     or0
or1a    ldx     #0
or1     lda     OrnTab,x
        cmp     #$FFFF
        beq     or9
        sta     Tmp
        lda     OrnTab+2,x
        phx
        ldx     Tmp
        sep     #$20
        longa   off
        sta     >$E12000,x
        rep     #$20
        longa   on
        plx
        inx
        inx
        inx
        inx
        bra     or1
or9     rts

;-----------------------------------------------------------------------------
; DoSnow: last frame's flakes stay up until now (so every frame shows the
; snow), are erased where the byte is still the flake, then redrawn
DoSnow  anop
        ldy     SnowDN
        beq     sn0
        sep     #$20
        longa   off
se1     dey
        dey
        ldx     SnowDA,y
        lda     >$E12000,x
        cmp     SnowDV,y
        bne     se2
        lda     #0
        sta     >$E12000,x
se2     cpy     #0
        bne     se1
        rep     #$20
        longa   on
sn0     stz     SnowDN
        ldx     #0
sn1     lda     SnowY,x
        clc
        adc     SnowS,x
        cmp     #SNOWEND*256-256
        bcc     sn2
        jsr     SnowRX
        sta     SnowX,x
        lda     #16*256
sn2     sta     SnowY,x
        xba
        and     #$FF
        tay
        phx
        lda     SnowX,x
        sta     FlX
        lda     SnowS,x
        cmp     #250                    ; near layer: two lines tall
        php
        jsr     Flake
        plp
        bcc     sn3
        iny
        jsr     Flake
sn3     plx
        inx
        inx
        cpx     #NFLAKE*2
        bcc     sn1
        rts

; Flake: byte FlX of line Y = white pixel then the line's sky colour,
; unless it would cut a fill span
Flake   anop
        cpy     #16
        bcc     fk9
        cpy     #SNOWEND
        bcs     fk9
        lda     FlX                     ; pixels px0 = 2*FlX and px0+1
        asl     a
        sta     Tmp
        inc     a
        sta     Tmp2
        tya
        asl     a
        tax
        lda     SpanL1,x                ; overlap: L <= px0+1 and px0 <= R
        cmp     #$FFFF
        beq     fk2
        cmp     Tmp2
        beq     fk0
        bcs     fk1
fk0     lda     SpanR1,x
        cmp     Tmp
        bcs     fk9
fk1     lda     SpanL2,x
        cmp     #$FFFF
        beq     fk2
        cmp     Tmp2
        beq     fk1a
        bcs     fk2
fk1a    lda     SpanR2,x
        cmp     Tmp
        bcs     fk9
fk2     lda     LineOff,x
        clc
        adc     FlX
        tax
        lda     CiTab,y
        and     #$000F
        ora     #$00F0
        sta     Tmp
        sep     #$20
        longa   off
        sta     >$E12000,x
        rep     #$20
        longa   on
        txa
        ldx     SnowDN
        cpx     #NFLAKE*4
        bcs     fk9
        sta     SnowDA,x
        lda     Tmp
        sta     SnowDV,x
        inx
        inx
        stx     SnowDN
fk9     rts

Rand    anop                            ; 16-bit Galois LFSR -> A
        lda     Seed
        lsr     a
        bcc     rn1
        eor     #$B400
rn1     sta     Seed
        rts

;-----------------------------------------------------------------------------
; DoScroll: 8 rows x 160 bytes from the prebuilt strip, by MVN
DoScroll anop
        lda     ScrollPos
        inc     a
        cmp     #MsgLen*4
        bcc     dsc1
        lda     #0
dsc1    sta     ScrollPos
        stz     RowI
dsc2    lda     RowI
        asl     a
        tax
        lda     StripRow,x
        clc
        adc     ScrollPos
        clc
        adc     #Strip
        tax                             ; source
        lda     RowI
        clc
        adc     #176
        asl     a
        tay
        lda     LineOff,y
        clc
        adc     #$2000
        tay                             ; destination in bank $E1
        lda     #159
        phb
MvnOp   dc      h'54E100'               ; MVN: dest $E1, source (patched)
        plb
        inc     RowI
        lda     RowI
        cmp     #8
        bcc     dsc2
        rts

StripRow dc     i2'0*StripW,1*StripW,2*StripW,3*StripW'
        dc      i2'4*StripW,5*StripW,6*StripW,7*StripW'
StripW  equ     MsgLen*4+160

; BuildStrip: the message in 8 rainbow rows (colours 1-8 of palette 14)
BuildStrip anop
        stz     RowI
bs1     lda     RowI
        inc     a
        sta     TxtFg
        stz     TxtBg
        jsr     MakePairs
        lda     RowI
        asl     a
        tax
        lda     StripRow,x
        sta     BsOut
        stz     BsChar
bs2     ldx     BsChar
        lda     Msg,x
        jsr     GlyphRow
        ldx     BsOut
        jsr     Expand4
        lda     BsOut
        clc
        adc     #4
        sta     BsOut
        inc     BsChar
        lda     BsChar
        cmp     #MsgLen
        bcc     bs2
        lda     RowI                    ; wrap: copy the first 160 bytes
        asl     a
        tax
        lda     StripRow,x
        tax
        ldy     #80
bs3     lda     Strip,x
        sta     Strip+MsgLen*4,x
        inx
        inx
        dey
        bne     bs3
        inc     RowI
        lda     RowI
        cmp     #8
        bcc     bs1
        rts

; GlyphRow: A = character (low byte); row RowI -> GlyphBits (byte)
GlyphRow anop
        and     #$7F
        cmp     #$60
        bcc     gr1
        sec
        sbc     #$20                    ; lower case -> upper
gr1     sec
        sbc     #$20
        bcs     gr2
        lda     #0
gr2     asl     a
        asl     a
        asl     a
        clc
        adc     RowI
        tax
        lda     Font8,x
        and     #$FF
        sta     GlyphBits
        rts

; MakePairs: Pair[0..3] = bytes for 2-bit groups with TxtFg / TxtBg
MakePairs anop
        lda     TxtBg
        asl     a
        asl     a
        asl     a
        asl     a
        sta     Tmp
        lda     TxtFg
        asl     a
        asl     a
        asl     a
        asl     a
        sta     Tmp2
        lda     TxtBg
        ora     Tmp
        sta     Pair                    ; 00
        lda     TxtFg
        ora     Tmp
        sta     Pair+2                  ; 01: bg fg
        lda     TxtBg
        ora     Tmp2
        sta     Pair+4                  ; 10: fg bg
        lda     TxtFg
        ora     Tmp2
        sta     Pair+6                  ; 11
        rts

; Expand4: GlyphBits -> 4 bytes at Strip+X (or screen when ToScreen)
Expand4 anop
        lda     GlyphBits
        sta     Tmp
        ldy     #4
xp1     lda     Tmp
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        and     #6                      ; bits 7-6 -> pair index * 2
        phx
        tax
        lda     Pair,x
        plx
        sep     #$20
        longa   off
        bit     ToScreen
        bmi     xp2
        sta     Strip,x
        bra     xp3
xp2     sta     >$E12000,x
xp3     rep     #$20
        longa   on
        inx
        asl     Tmp
        asl     Tmp
        dey
        bne     xp1
        rts

; DrawText: pstring TxtPtr at line TxtY, byte column TxtX, TxtFg; TxtBg $FF
; = each line's sky colour
DrawText anop
        lda     #$0080                  ; (tested with BIT in 8-bit mode)
        sta     ToScreen
        stz     RowI
dt1     lda     TxtBg
        sta     DtBg
        cmp     #$FF
        bne     dt2
        lda     TxtY
        clc
        adc     RowI
        tay
        lda     CiTab,y
        and     #$FF
        sta     TxtBg
dt2     jsr     MakePairs
        lda     DtBg
        sta     TxtBg
        lda     TxtY
        clc
        adc     RowI
        asl     a
        tax
        lda     LineOff,x
        clc
        adc     TxtX
        sta     BsOut
        ldx     TxtPtr
        lda     |0,x
        and     #$FF
        sta     DtLen
        lda     #1
        sta     BsChar
dt3     lda     BsChar
        cmp     DtLen
        beq     dt4
        bcs     dt5
dt4     clc
        adc     TxtPtr
        tax
        lda     |0,x
        jsr     GlyphRow
        ldx     BsOut
        jsr     Expand4
        lda     BsOut
        clc
        adc     #4
        sta     BsOut
        inc     BsChar
        bra     dt3
dt5     inc     RowI
        lda     RowI
        cmp     #8
        bcc     dt1
        stz     ToScreen
        rts

; DoStatus: the status line
DoStatus anop
        _UDivide TFrameT,#10,StDiv      ; tenths of a ms -> "mmm.t"
        _Int2Dec StDiv,#StFt+1,#3,#0
        lda     StDiv+2                 ; remainder: the tenths digit
        clc
        adc     #'0'
        sep     #$20
        longa   off
        sta     StFt+5
        lda     #'.'
        sta     StFt+4
        rep     #$20
        longa   on
        lda     #190
        sta     TxtY
        lda     #2
        sta     TxtX
        lda     #15
        sta     TxtFg
        stz     TxtBg
        lda     #StatusStr
        sta     TxtPtr
        jsr     DrawText
        lda     #190
        sta     TxtY
        lda     #106                    ; 2 + 26 * 4
        sta     TxtX
        lda     #14
        sta     TxtFg
        lda     #StFt
        sta     TxtPtr
        jmp     DrawText

;-----------------------------------------------------------------------------
; Data
Active   dc     i2'0'
Seed     dc     i2'$ACE1'
SpStart  ds     2
SpCount  ds     2
SpProd   ds     4
SpDiv    ds     8

; Telemetry block (XmTelemetry returns its address)
TSig     dc     c'XM'                   ; +0
TTicks   dc     i4'0'                   ; +2  heartbeat ticks
TMusic   dc     i2'0'                   ; +6  music running
TLevels  ds     12                      ; +8  six DOC voice levels 0..255
TBar     dc     i2'0'                   ; +20 song bar
TDemoFrames dc  i2'0'                   ; +22 Act 4 frames rendered
TFrameT  dc     i2'0'                   ; +24 last Act 4 render time, 0.1 ms
TCalls   dc     i4'0'                   ; +26 tool calls
TMHz     dc     i2'0'                   ; +30 measured MHz * 100
TQdFps   dc     i2'0'                   ; +32 Act 3 QuickDraw fps * 10 (app)
TBmFps   dc     i2'0'                   ; +34 Act 3 bare-metal fps * 10 (app)
TSpeedup dc     i2'0'                   ; +36 speedup * 10 (app)
TAct     dc     i2'0'                   ; +38 current act (app)
TRom     dc     i2'0'                   ; +40 ROM version (app)
TSelf    dc     i2'0'                   ; +42 self-test result (app)
TSparkI  dc     i2'0'                   ; +44 history: slot being written
TSpark   ds     128                     ; +46 bell peak per 2 ticks (ring)
TSparkD  ds     128                     ; +174 DOC sum / 4 per 2 ticks (ring)
HsSum    ds     2
         ds     18

; Sequencer
VStartTab dc    i2'0,SongPad1-SongLead,SongPad2-SongLead,SongBass-SongLead'
        dc      i2'SongSlei-SongLead,SongBel2-SongLead'
VOsc    dc      i2'20,21,22,23,24,25'   ; DOC oscillators
VPage   dc      i2'$81,$82,$82,$83,$84,$81' ; bell pad pad bass noise bell
VType   dc      i2'0,1,1,0,0,0'         ; 0 strike + decay, 1 pad
VShift  dc      i2'4,4,4,5,2,4'
VPeak   dc      i2'200,70,60,170,110,150'
VPos    ds      12
VDur    ds      12
VLevel  ds      12
VOn     ds      12
VNote   ds      12
DocReg  ds      2
DocFC   ds      2
EnvTmp  ds      2
EnvTmp2 ds      2

; Act 4 state
FrT0    ds      2
FrL0    ds      2
FrLines ds      2
FrProd  ds      4
DFrame  ds      2
PhA     ds      2
PhB     ds      2
AurG    ds      2
ColG    ds      2
ColB    ds      2
Tmp     ds      2
Tmp2    ds      2
StarCos ds      2
SinB    ds      2
CosB    ds      2
Px      ds      2
Py      ds      2
X1      ds      2
MulA    ds      2
MulB    ds      2
MulNeg  ds      2
PolyN   ds      2
PolyColor ds    2
TrackDirty ds   2
YMin    ds      2
YMax    ds      2
EdgeK   ds      2
Ex0     ds      2
Ey0     ds      2
Ex1     ds      2
Ey1     ds      2
EX      ds      2
Slope   ds      2
SlNeg   ds      2
DivA    ds      2
DivB    ds      2
NCross  ds      2
CBase   ds      2
SortI   ds      2
SortJ   ds      2
SL      ds      2
SR      ds      2
PixV    ds      2
PnMask  ds      2
FlX     ds      2
ScrollPos ds    2
RowI    ds      2
BsOut   ds      2
BsChar  ds      2
GlyphBits ds    2
Pair    ds      8
ToScreen dc     i2'0'
TxtX    ds      2
TxtY    ds      2
TxtFg   ds      2
TxtBg   ds      2
DtBg    ds      2
DtLen   ds      2
TxtPtr  ds      2
TitleStr str    'ROSETTA * CHRISTMAS 2026'
StatusStr str   'TOOL061 FILL-MODE KERNEL:       MS'
StFt    str     '000.0'
StDiv   ds      4
DirtyMax equ    1200
DirtyN  ds      2
Dirty   ds      DirtyMax
VX      ds      64
VY      ds      64
CrossN  ds      400
Cross   ds      1600
SpanL1  ds      400
SpanR1  ds      400
SpanL2  ds      400
SpanR2  ds      400
SnowX   ds      NFLAKE*2
SnowY   ds      NFLAKE*2
SnowS   ds      NFLAKE*2
SnowDN  ds      2
SnowDA  ds      NFLAKE*4
SnowDV  ds      NFLAKE*4
SaveBuf ds      768
Strip   ds      StripW*8

        INCLUDE 'xmasdata.s'
        END
