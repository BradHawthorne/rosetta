;-----------------------------------------------------------------------------
; xmas.s - Rosetta Christmas 2026: the showcase application ($B3 S16)
;
; A GS/OS desktop application built only with Rosetta v3 (asmiigs, linkiigs,
; reziigs, diskiigs, the generated stdlib/toolbox and stdlib/gsos macros).
; It runs as SYSTEM/START (and /XMAS2026) with the Finder kept on the disk, so
; Quit returns to the Finder.  The storyboard (ROS-4):
;   Act 2  Telemetry Dashboard: 640-mode QuickDraw II + Toolbox, menus from the
;          resource fork (reziigs), ROM / GS/OS / clock / measured CPU speed,
;          Memory Manager map, GS/OS volumes, live Ensoniq DOC voice meters and
;          sparklines, Control Manager buttons, a self-test.
;   Act 3  QuickDraw II vs bare-metal 65816: the same snowfall drawn by
;          PaintRect (left) and by a stack-fed unrolled store loop into the
;          shadowed bank-$01 screen (right), measured live.
;   Act 4  320-mode demoscene finale, rendered by TOOL061 (xmastool.s).
;   Audio  "Carol of the Bells" on the Ensoniq 5503, sequenced by TOOL061.
; With no input, Autoplay runs the storyboard -- Act 2 (with the Telemetry
; NDA floating over it), Act 3, Act 4, Act 2 -- and then quits to the Finder.
; Any key, click or menu choice stops Autoplay; Mode > Autoplay restarts it.
;-----------------------------------------------------------------------------

        INCLUDE 'stdlib/toolbox/toollocator.macros.asm'
        INCLUDE 'stdlib/toolbox/memory.macros.asm'
        INCLUDE 'stdlib/toolbox/misc.macros.asm'
        INCLUDE 'stdlib/toolbox/quickdraw.macros.asm'
        INCLUDE 'stdlib/toolbox/events.macros.asm'
        INCLUDE 'stdlib/toolbox/windows.macros.asm'
        INCLUDE 'stdlib/toolbox/menus.macros.asm'
        INCLUDE 'stdlib/toolbox/control.macros.asm'
        INCLUDE 'stdlib/toolbox/desk.macros.asm'
        INCLUDE 'stdlib/toolbox/lineedit.macros.asm'
        INCLUDE 'stdlib/toolbox/dialog.macros.asm'
        INCLUDE 'stdlib/toolbox/scrap.macros.asm'
        INCLUDE 'stdlib/toolbox/sound.macros.asm'
        INCLUDE 'stdlib/toolbox/intmath.macros.asm'
        INCLUDE 'stdlib/toolbox/resource.macros.asm'
        INCLUDE 'stdlib/toolbox/loader.macros.asm'
        INCLUDE 'stdlib/gsos/system.macros.asm'
        INCLUDE 'stdlib/gsos/devices.macros.asm'
        INCLUDE 'stdlib/gsos/volumes.macros.asm'
        INCLUDE 'xmastool.macros.asm'

; direct page (the application's own, from GS/OS)
DPtr    equ     $00                     ; long scratch pointer
TelP    equ     $04                     ; long: TOOL061 telemetry block
TSP     equ     $08                     ; long: string for TextAt
T0      equ     $0C
T1      equ     $0E
T2      equ     $10
T3      equ     $12
T4      equ     $14
T5      equ     $16
T6      equ     $18
T7      equ     $1A

tmMenuBar       equ     $11
tmGoAway        equ     $16
tmSpecial       equ     $19
tmControl       equ     $21
keyDownEvt      equ     3
mouseDownEvt    equ     1

itemQuit        equ     256
itemAbout       equ     257
itemSelfTest    equ     260
itemAct2        equ     302
itemAct3        equ     303
itemAct4        equ     304
itemAuto        equ     305
itemMusic       equ     401

; Autoplay timeline, ticks after start
apNDA           equ     300
apAct3          equ     660
apAct4          equ     1380
apAct4End       equ     2220            ; then straight back to the Finder

FIELDTOP        equ     28              ; Act 3 snow fields: content y
FIELDH          equ     100
QDLEFT          equ     4
BMLEFT          equ     320
NFL             equ     48              ; flakes per side
NORN            equ     8               ; ornaments per side

Main    START
        phk                             ; GS/OS does not set the data bank
        plb
        rep     #$30
        longa   on
        longi   on
        tdc
        sta     MyDP
        phk                             ; string pointers live in this bank
        phk
        pla
        and     #$00FF
        sta     TSP+2
        sta     DPtr+2
        sta     MyBank

        _TLStartUp
        _MMStartUp UserID
        _MTStartUp
        _LoadTools #ToolTable
        bcc     st1
        brl     Fail
st1     _NewHandle #$0800,UserID,#$C005,#0,DPHandle  ; 8 bank-0 pages
        bcc     st2
        brl     Fail
st2     lda     DPHandle
        sta     <DPtr
        lda     DPHandle+2
        sta     <DPtr+2
        lda     [DPtr]
        sta     DPBase
        clc
        adc     #$0300
        sta     DPEM
        adc     #$0100
        sta     DPMenu
        adc     #$0100
        sta     DPCtl
        adc     #$0100
        sta     DPLE
        adc     #$0100
        sta     DPSnd
        lda     MyBank
        sta     DPtr+2

        _QDStartUp DPBase,#$80,#160,UserID  ; 640 mode
        bcc     st3
        brl     Fail
st3     _EMStartUp DPEM,#0,#0,#640,#0,#200,UserID
        _WindStartUp UserID
        _ResourceStartUp UserID
        _LGetPathname2 UserID,#1,PathPtr    ; our own file
        _OpenResourceFile #1,#0,PathPtr,ResFile
        _MenuStartUp UserID,DPMenu
        _CtlStartUp UserID,DPCtl
        _LEStartUp UserID,DPLE
        _DialogStartUp UserID
        _ScrapStartUp
        _DeskStartUp
        _SoundStartUp DPSnd
        _GetColorTable #0,#SavedCT
        _SetColorTable #0,#XmasCT       ; black, red, green, white
        _RefreshDesktop #0
        _InitCursor

        ; menus from the resource fork (rMenuBar 1), else from strings
        _NewMenuBar2 #2,#1,#0,MenuBarH
        bcs     st4
        _SetSysBar MenuBarH
        _SetMenuBar #0
        lda     #1
        sta     MenusRsrc
        bra     st5
st4     jsr     StringMenus
st5     _FixAppleMenu #1
        _FixMenuBar T0
        _DrawMenuBar

        ; TOOL061: load, start, find the telemetry block
        _LoadOneTool #61,#$0100
        bcc     st6
        brl     Fail
st6     _XmStartUp
        _XmTelemetry TelP
        jsr     ShadowSetup
        jsr     CollectInfo
        _XmMusic #1
        lda     #1
        sta     MusicOn
        _XmSpeed Speed
        jsr     SelfTest

        _NewWindow #WinParams,WinPtr
        bcc     st7
        brl     Fail
st7     jsr     MakeButtons
        jsr     GetTicks
        sta     StartTick
        lda     #1
        sta     Auto
        lda     #2
        jsr     SetAct

;-----------------------------------------------------------------------------
EventLoop anop
        _TaskMaster #$FFFF,#TaskRec,TaskCode
        lda     TaskRec                 ; user input stops Autoplay
        cmp     #mouseDownEvt
        beq     el0
        cmp     #keyDownEvt
        bne     el1
        lda     Act
        cmp     #2
        bne     elk
        jsr     LiveBegin
        jsr     DrawSelf
        jsr     LiveEnd
elk     jsr     KeyCmd
el0     stz     Auto
el1     lda     TaskCode
        cmp     #tmMenuBar
        beq     DoMenu
        cmp     #tmSpecial
        beq     DoMenu
        cmp     #tmControl
        bne     el2
        brl     DoControl
el2     cmp     #tmGoAway
        bne     el3
        brl     Quit
el3     jsr     Idle
        lda     QuitNow
        beq     EventLoop
        brl     Quit

DoMenu  anop
        stz     Auto
        lda     TaskData
        sta     T0
        _HiliteMenu #0,TaskData+2
        lda     T0
        jsr     MenuCmd
        lda     QuitNow
        beq     EventLoop
        brl     Quit

DoControl anop
        stz     Auto
        lda     TaskData2
        cmp     BtnShoot
        bne     dc1
        lda     #3
        jsr     SetAct
        brl     EventLoop
dc1     cmp     BtnDemo
        bne     dc2
        lda     #4
        jsr     SetAct
        brl     EventLoop
dc2     cmp     BtnTest
        bne     dc3
        lda     #itemSelfTest
        jsr     MenuCmd
dc3     brl     EventLoop

; MenuCmd: A = item ID
MenuCmd anop
        cmp     #itemQuit
        bne     mc1
        lda     #1
        sta     QuitNow
        rts
mc1     cmp     #itemAct2
        bne     mc2
        lda     #2
        jmp     SetAct
mc2     cmp     #itemAct3
        bne     mc3
        lda     #3
        jmp     SetAct
mc3     cmp     #itemAct4
        bne     mc4
        lda     #4
        jmp     SetAct
mc4     cmp     #itemAuto
        bne     mc5
        jsr     GetTicks
        sta     StartTick
        stz     NDAOpen
        lda     #1
        sta     Auto
        lda     #2
        jmp     SetAct
mc5     cmp     #itemMusic
        bne     mc7
        lda     MusicOn
        beq     mc6
        _XmMusic #0
        stz     MusicOn
        rts
mc6     _XmMusic #1
        lda     #1
        sta     MusicOn
        rts
mc7     cmp     #itemSelfTest
        bne     mc8
        jsr     SelfTest
        jmp     InvalAll
mc8     cmp     #itemAbout
        bne     mc9
        _AlertWindow #2,#0,#1,T0        ; rAlertString 1 from the resource fork
mc9     rts

; KeyCmd: plain keys 2/3/4 pick an act (menu keys come as tmMenuBar)
KeyCmd  anop
        lda     TaskRec+2
        and     #$00FF
        cmp     #'2'
        bcc     kc9
        cmp     #'5'
        bcs     kc9
        sec
        sbc     #'0'
        jmp     SetAct
kc9     rts

;-----------------------------------------------------------------------------
; Idle: Autoplay and the live work of the current act
Idle    anop
        lda     Auto
        beq     id5
        jsr     GetTicks
        sec
        sbc     StartTick
        sta     T0
        lda     Act
        cmp     #2
        bne     id2
        lda     T0
        cmp     #apNDA
        bcc     id5
        lda     NDAOpen
        bne     id0
        lda     #1
        sta     NDAOpen
        bra     id5                     ; Autoplay leaves the NDA closed: open
                                        ; over the dashboard it covered the
                                        ; DOC meters and sparkline, and the
                                        ; buttons came back inactive
                                        ; (dithered).  The NDA is Act 1's, in
                                        ; the Finder (Open-Apple-T).
id0     lda     T0
        cmp     #apAct3
        bcc     id5
        lda     #3
        jsr     SetAct
        bra     id5
id2     cmp     #3
        bne     id5
        lda     T0
        cmp     #apAct4
        bcc     id5
        lda     #4
        jsr     SetAct
        lda     QuitNow                 ; Autoplay ended in Act 4: no more
        beq     id5                     ; drawing, the Finder is next
        rts
id5     lda     Act
        cmp     #3
        bne     id6
        jmp     ShootTick
id6     jmp     DashTick

GetTicks anop                           ; A = TOOL061 heartbeat ticks (low)
        ldy     #2
        lda     [TelP],y
        rts

;-----------------------------------------------------------------------------
; SetAct: A = 2, 3 or 4
SetAct  anop
        cmp     #4
        bne     sa1
        jsr     RunAct4
        lda     #2
sa1     sta     Act
        ldy     #38
        sta     [TelP],y
        cmp     #3
        bne     sa2
        jsr     ShootReset
sa2     jmp     InvalAll

InvalAll anop
        _GetPort SavePort
        _SetPort WinPtr
        _InvalRect #ContentRect
        _SetPort SavePort
        rts

;-----------------------------------------------------------------------------
; RunAct4: the 320-mode finale, modal; any key or click returns
RunAct4 anop
        lda     #4
        ldy     #38
        sta     [TelP],y
        _HideCursor
        _XmDemoInit
        _FlushEvents #$FFFF,#0,T0
ra1     _XmDemoFrame T0
        _GetNextEvent #$000A,#EvRec,T1  ; mouseDown | keyDown
        lda     T1
        beq     ra2
        stz     Auto
        bra     ra3
ra2     lda     Auto
        beq     ra1
        jsr     GetTicks
        sec
        sbc     StartTick
        cmp     #apAct4End
        bcc     ra1
        lda     #1                      ; Autoplay: Act 4 ends the show; quit
        sta     QuitNow                 ; from the blanked screen (no desktop
        _XmDemoExit                     ; redraw flashing up first)
        jsr     BlankPalettes           ; stay black through the toolbox
        _ShowCursor                     ; shutdown's switch back to text
        rts
ra3     _XmDemoExit
        _RefreshDesktop #0
        _DrawMenuBar
        _ShowCursor
        rts

; BlankPalettes: all 16 SHR palettes black (640-mode desktop colours stay
; saved in the tool; nothing is drawn after this before QuitGS)
BlankPalettes anop
        lda     #0
        ldx     #510
bp1     sta     >$E19E00,x
        dex
        dex
        bpl     bp1
        rts

;-----------------------------------------------------------------------------
; Live drawing helpers
LiveBegin anop
        _GetPort SavePort
        _SetPort WinPtr
        _SetBackColor #0
        rts
LiveEnd anop
        _SetPort SavePort
        rts

; TextAt: A = pstring (this bank), X = h, Y = v
TextAt  sta     TSP
        stx     T0
        sty     T1
        _MoveTo T0,T1
        _DrawString TSP
        rts

; Str: draw pstring A at the pen
Str     sta     TSP
        _DrawString TSP
        rts

; NumAt: A = value, X = width: right-aligned at the pen
NumAt   sta     T2
        stx     NumBuf
        _Int2Dec T2,#NumBuf+1,NumBuf,#0
        _DrawString #NumBuf
        rts

; Num2Z: A = 0..99 as two digits
Num2Z   sta     T2
        _Int2Dec T2,#NumBuf+1,#2,#0
        sep     #$20
        longa   off
        lda     #2                      ; the length BYTE: a word store here
        sta     NumBuf                  ; zeroed the first digit
        lda     NumBuf+1
        cmp     #' '
        bne     nz1
        lda     #'0'
        sta     NumBuf+1
nz1     rep     #$20
        longa   on
        _DrawString #NumBuf
        rts

; Fix1: A = value*10, X = width of the integer part
Fix1    sta     T3
        stx     T4
        _UDivide T3,#10,DivR
        lda     DivR
        ldx     T4
        jsr     NumAt
        lda     #DotS
        jsr     Str
        lda     DivR+2
        ldx     #1
        jmp     NumAt

; Fix2: A = value*100, X = width of the integer part
Fix2    sta     T3
        stx     T4
        _UDivide T3,#100,DivR
        lda     DivR
        ldx     T4
        jsr     NumAt
        lda     #DotS
        jsr     Str
        lda     DivR+2
        jmp     Num2Z

; Dec2Z: A = value, X = width, Y = destination (this bank): zero-padded
Dec2Z   sta     T2
        stx     T3
        sty     DPtr
        _Int2Dec T2,DPtr,T3,#0
        ldy     #0
        sep     #$20
        longa   off
dz1     lda     (DPtr),y
        cmp     #' '
        bne     dz2
        lda     #'0'
        sta     (DPtr),y
dz2     iny
        cpy     T3
        bcc     dz1
        rep     #$20
        longa   on
        rts

; DrawList: X = table of (h, v, colour, string) words, h = $FFFF ends it
DrawList stx    T5
dl1     ldy     #0
        lda     (T5),y
        cmp     #$FFFF
        beq     dl9
        ldy     #4
        lda     (T5),y
        sta     T6
        _SetForeColor T6
        ldy     #0
        lda     (T5),y
        tax
        ldy     #2
        lda     (T5),y
        pha
        ldy     #6
        lda     (T5),y
        ply
        jsr     TextAt
        lda     T5
        clc
        adc     #8
        sta     T5
        bra     dl1
dl9     rts

; Paint: rect RectBuf with pen colour A
Paint   sta     T6
        _SetSolidPenPat T6
        _PaintRect #RectBuf
        rts

SetRect sta     RectBuf                 ; A top, X left, Y bottom, T7 right
        stx     RectBuf+2
        sty     RectBuf+4
        lda     T7
        sta     RectBuf+6
        rts

;-----------------------------------------------------------------------------
; Content defproc: JSL from the Window Manager, port = our window.  Runs on
; the Window Manager's direct page, so switch to ours.
DrawContent anop
        phb
        phk
        plb
        phd
        lda     MyDP
        tcd
        _SetBackColor #0
        lda     Act
        cmp     #3
        bne     dcA
        jsr     DrawShoot
        bra     dcB
dcA     jsr     DrawDash
dcB     _DrawControls WinPtr
        pld
        plb
        rtl

;-----------------------------------------------------------------------------
; Act 2: the Telemetry Dashboard
DrawDash anop
        lda     #0
        jsr     PaintAll
        _SetSolidPenPat #2
        _MoveTo #8,#15
        _LineTo #618,#15
        _MoveTo #320,#20
        _LineTo #320,#142
        ldx     #DashList
        jsr     DrawList
        jsr     DrawValues
        jsr     DrawMeters
        jsr     DrawMemBar
        jsr     DrawSpark
        jsr     DrawSelf
        rts

PaintAll sta    T6                      ; A = colour: the whole content
        _SetSolidPenPat T6
        _PaintRect #ContentRect
        rts

DrawValues anop
        _SetForeColor #2
        _MoveTo #112,#40
        lda     RomVer
        ldx     #1
        jsr     NumAt
        lda     #RomTail
        jsr     Str
        lda     #GSVerStr
        ldx     #112
        ldy     #50
        jsr     TextAt
        jsr     ReadClock
        lda     #ClockStr
        ldx     #112
        ldy     #60
        jsr     TextAt
        _MoveTo #112,#70
        lda     Speed
        ldx     #1                      ; no leading blank below 10 MHz
        cmp     #1000
        bcc     dv0
        ldx     #2
dv0     jsr     Fix2
        lda     #MhzTail
        jsr     Str
        _MoveTo #112,#80
        lda     #ToolHead
        jsr     Str
        ldy     #26
        lda     [TelP],y
        ldx     #6
        jsr     NumAt
        lda     MenusRsrc
        beq     dv1
        lda     #MenuRsrcS
        bra     dv2
dv1     lda     #MenuStrS
dv2     ldx     #112
        ldy     #90
        jsr     TextAt
        lda     #VolList
        ldx     #112
        ldy     #100
        jsr     TextAt
        _SetForeColor #1
        _MoveTo #566,#28
        lda     #BarS
        jsr     Str
        ldy     #20
        lda     [TelP],y
        ldx     #3
        jsr     NumAt
        rts

DrawMeters anop
        stz     T7+2
        ldx     #0
        stx     MetI
dm1     lda     MetI
        asl     a
        clc
        adc     #8
        tay
        lda     [TelP],y
        and     #$00FF
        sta     T3
        asl     a
        clc
        adc     T3
        lsr     a
        lsr     a
        lsr     a
        lsr     a                       ; 0..47
        sta     MetH
        lda     MetI                    ; left = 334 + 48*i
        asl     a
        asl     a
        asl     a
        asl     a
        sta     T3
        asl     a
        clc
        adc     T3
        clc
        adc     #334
        sta     MetL
        clc
        adc     #34
        sta     T7
        lda     #40                     ; clear the column
        ldx     MetL
        ldy     #88
        jsr     SetRect
        lda     #0
        jsr     Paint
        lda     MetH
        beq     dm2
        lda     #88
        sec
        sbc     MetH
        ldx     MetL
        ldy     #88
        jsr     SetRect
        lda     #2
        jsr     Paint
        lda     RectBuf                 ; red cap
        clc
        adc     #2
        sta     RectBuf+4
        lda     #1
        jsr     Paint
dm2     inc     MetI
        lda     MetI
        cmp     #6
        bcc     dm1
        rts

DrawMemBar anop
        lda     #118                    ; free (green) then used (red)
        ldx     #8
        ldy     #128
        pha
        lda     #308
        sta     T7
        pla
        jsr     SetRect
        lda     #2
        jsr     Paint
        _Multiply UsedK,#300,LongR       ; used px = used * 300 / total
        _LongDivide LongR,TotKL,DivL
        lda     DivL
        clc
        adc     #8
        sta     T7
        lda     #118
        ldx     #8
        ldy     #128
        jsr     SetRect
        lda     #1
        jsr     Paint
        _Multiply MaxK,#300,LongR       ; largest free block: white frame
        _LongDivide LongR,TotKL,DivL
        lda     #308
        sta     T7
        sec
        sbc     DivL
        tax
        lda     #117
        ldy     #129
        jsr     SetRect
        _SetSolidPenPat #3
        _FrameRect #RectBuf
        _SetForeColor #3
        _MoveTo #8,#139
        lda     #TotS
        jsr     Str
        lda     TotK
        ldx     #5
        jsr     NumAt
        lda     #KFreeS
        jsr     Str
        lda     FreeK
        ldx     #5
        jsr     NumAt
        lda     #KMaxS
        jsr     Str
        lda     MaxK
        ldx     #5
        jsr     NumAt
        lda     #KS
        jmp     Str

; SparkFill: the 74 newest slots of TOOL061's 60 Hz history rings (+44
; slot index, +46 bell peaks, +174 DOC sums), oldest first: the trace always
; spans the panel and moves at the heartbeat's pace, however slowly we draw
SparkFill anop
        ldy     #44
        lda     [TelP],y
        sec
        sbc     #73
        and     #$007F
        sta     T3
        ldx     #0
sf1     lda     T3
        clc
        adc     #46
        tay
        lda     [TelP],y
        and     #$00FF
        sta     SparkB,x
        tya
        clc
        adc     #128
        tay
        lda     [TelP],y
        and     #$00FF
        sta     SparkA,x
        lda     T3
        inc     a
        and     #$007F
        sta     T3
        inx
        inx
        cpx     #74*2
        bcc     sf1
        rts

DrawSpark anop
        jsr     SparkFill
        lda     #118
        ldx     #330
        ldy     #143
        pha
        lda     #627
        sta     T7
        pla
        jsr     SetRect
        lda     #0
        jsr     Paint
        _SetSolidPenPat #2
        ldx     #SparkA
        jsr     SparkLine
        _SetSolidPenPat #1
        ldx     #SparkB
        jmp     SparkLine

SparkLine stx   T5                      ; 74 samples, 4 px apart
        lda     #330
        sta     T6
        ldy     #0
        lda     (T5),y
        jsr     SparkY
        _MoveTo T6,T4
        ldy     #2
sl1     sty     T7
        lda     T6
        clc
        adc     #4
        sta     T6
        lda     (T5),y
        jsr     SparkY
        _LineTo T6,T4
        ldy     T7
        iny
        iny
        cpy     #74*2
        bcc     sl1
        rts

SparkY  sta     T4                      ; T4 = 142 - v*23/256
        asl     a
        asl     a
        asl     a
        asl     a
        sec
        sbc     T4
        clc
        adc     T4
        clc
        adc     T4
        clc
        adc     T4
        clc
        adc     T4
        clc
        adc     T4
        clc
        adc     T4
        clc
        adc     T4
        xba
        and     #$00FF
        eor     #$FFFF
        sec
        adc     #142
        sta     T4
        rts

DrawSelf anop
        lda     SelfPass
        cmp     #7
        bne     ds1
        _SetForeColor #2
        lda     #PassS
        bra     ds2
ds1     _SetForeColor #1
        lda     #FailS
ds2     ldx     #8
        ldy     #157
        jsr     TextAt
        lda     SelfPass
        ldx     #1
        jsr     NumAt
        lda     #Of7S
        jmp     Str

DashTick anop
        lda     Act
        cmp     #2
        beq     dk0
        rts
dk0     jsr     GetTicks
        sta     T6
        _FrontWindow T0                 ; draw only when we are in front:
        lda     T0                      ; a desk accessory over the
        cmp     WinPtr                  ; dashboard must not be painted over
        bne     dkx
        lda     T0+2
        cmp     WinPtr+2
        beq     dk0d
dkx     rts
dk0d    lda     T6
        sec
        sbc     LastLive
        cmp     #4
        bcs     dk1
        rts
dk1     lda     T6
        sta     LastLive
        jsr     LiveBegin
        jsr     DrawMeters
        inc     DashCnt
        lda     DashCnt
        and     #1
        bne     dk2
        jsr     DrawSpark
dk2     lda     DashCnt
        and     #7
        bne     dk3
        jsr     MemInfo
        jsr     DrawValues
        jsr     DrawMemBar
dk3     lda     DashCnt
        and     #127
        bne     dk4
        _XmSpeed Speed
dk4     jmp     LiveEnd

;-----------------------------------------------------------------------------
; Act 3: QuickDraw II vs bare-metal 65816
DrawShoot anop
        lda     #0
        jsr     PaintAll
        ldx     #ShootList
        jsr     DrawList
        _SetSolidPenPat #2
        lda     #FIELDTOP-1
        ldx     #QDLEFT-1
        ldy     #FIELDTOP+FIELDH+1
        pha
        lda     #QDLEFT+305
        sta     T7
        pla
        jsr     SetRect
        _FrameRect #RectBuf
        lda     #FIELDTOP-1
        ldx     #BMLEFT-1
        ldy     #FIELDTOP+FIELDH+1
        pha
        lda     #BMLEFT+305
        sta     T7
        pla
        jsr     SetRect
        _FrameRect #RectBuf
        lda     ScrBank
        and     #$00FF
        cmp     #$01
        beq     dsh1
        lda     #BankE1S
        bra     dsh2
dsh1    lda     #Bank01S
dsh2    ldx     #QDLEFT
        ldy     #151
        jsr     TextAt
        lda     #1
        sta     ShootReady
        jmp     DrawResults

DrawResults anop
        _SetForeColor #3
        _MoveTo #QDLEFT,#140
        lda     QdFps
        ldx     #4
        jsr     Fix1
        lda     #FpsS
        jsr     Str
        lda     QdMs
        ldx     #4
        jsr     Fix2
        lda     #MsS
        jsr     Str
        _MoveTo #BMLEFT,#140
        lda     BmFps
        ldx     #5
        jsr     Fix1
        lda     #FpsS
        jsr     Str
        lda     BmMs
        ldx     #4
        jsr     Fix2
        lda     #MsS
        jsr     Str
        _SetForeColor #1
        _MoveTo #QDLEFT,#163
        lda     #SpeedS
        jsr     Str
        lda     Speedup
        ldx     #4
        jsr     Fix1
        lda     #XS
        jmp     Str

ShootReset anop
        stz     ShootReady
        ldx     #0
sr1     jsr     Rand
        and     #$003F
        cmp     #74
        bcc     sr2
        sbc     #10
sr2     asl     a
        asl     a
        sta     FlX,x                   ; 0..292, 4-pixel steps
        lsr     a
        lsr     a
        sta     FlB,x                   ; byte column
        jsr     Rand
        and     #$003F
        clc
        adc     #16
        sta     QdY,x
        sta     BmY,x
        txa
        lsr     a
        and     #3
        inc     a
        sta     FlS,x                   ; 1..4 lines a step
        inx
        inx
        cpx     #NFL*2
        bcc     sr1
        ; the bare-metal field's screen rows (global coordinates)
        lda     #FIELDTOP
        sta     GPt
        lda     #BMLEFT
        sta     GPt+2
        _GetPort SavePort
        _SetPort WinPtr
        _LocalToGlobal #GPt
        _SetPort SavePort
        lda     GPt+2                   ; byte column of the field
        clc
        adc     #3
        lsr     a
        lsr     a
        sta     T3
        lda     GPt                     ; first row
        sta     T4
        ldx     #0
sr3     lda     T4
        asl     a
        tay
        lda     LineTab,y
        clc
        adc     T3
        sta     BmRow,x
        inc     T4
        inx
        inx
        cpx     #FIELDH*2
        bcc     sr3
        ldx     #0                      ; old addresses: inside the field
sr4     lda     BmRow
        sta     BmA,x
        inx
        inx
        cpx     #NFL*2
        bcc     sr4
        stz     ShootPhase
        rts

ShootTick anop
        _FrontWindow T0                 ; only when we are in front
        lda     T0
        cmp     WinPtr
        bne     sk0
        lda     T0+2
        cmp     WinPtr+2
        beq     sk1
sk0     rts
sk1     lda     ShootReady              ; not before the update has drawn the
        beq     sk0                     ; fields: the blitter ignores windows
        jsr     LiveBegin
        jsr     GetTicks
        sta     RoundT0
        stz     RoundN
        lda     ShootPhase
        bne     sk3
sk2     jsr     QdStep                  ; QuickDraw for 30 ticks
        inc     RoundN
        jsr     Poll
        bcs     skx
        jsr     GetTicks
        sec
        sbc     RoundT0
        cmp     #30
        bcc     sk2
        lda     RoundN
        sta     NQ
        lda     #1
        sta     ShootPhase
        jmp     LiveEnd
sk3     jsr     BmStep                  ; bare metal for 30 ticks
        inc     RoundN
        jsr     Poll
        bcs     skx
        jsr     GetTicks
        sec
        sbc     RoundT0
        cmp     #30
        bcc     sk3
        lda     RoundN
        sta     NB
        stz     ShootPhase
        ; fps*10 = 20n; ms*100 = 50000/n; speedup*10 = 10 nb / nq
        lda     NQ
        asl     a
        asl     a
        sta     T3
        asl     a
        asl     a
        clc
        adc     T3
        sta     QdFps
        lda     NB
        asl     a
        asl     a
        sta     T3
        asl     a
        asl     a
        clc
        adc     T3
        sta     BmFps
        _UDivide #50000,NQ,DivR
        lda     DivR
        sta     QdMs
        _UDivide #50000,NB,DivR
        lda     DivR
        sta     BmMs
        _Multiply NB,#10,LongR
        lda     NQ
        sta     NQL
        _LongDivide LongR,NQL,DivL
        lda     DivL
        sta     Speedup
        ldy     #32
        lda     QdFps
        sta     [TelP],y
        ldy     #34
        lda     BmFps
        sta     [TelP],y
        ldy     #36
        lda     Speedup
        sta     [TelP],y
        jsr     DrawResults
        jmp     LiveEnd

skx     jmp     LiveEnd                 ; a key or click: drop the round

; Poll: once per tick, ask the Event Manager for a pending key or click --
; the Event Manager polls the keyboard when asked, and reads Open-Apple then,
; so a round that never asked for 30 ticks turned Open-Apple-Q into a plain
; Q.  The same once-a-tick cost lands in both rounds.  C set = pending.
Poll    anop
        jsr     GetTicks
        cmp     PollTick
        beq     po9
        sta     PollTick
        _EventAvail #$002A,#PollEv,T5   ; mouseDown | keyDown | autoKey
        lda     T5
        beq     po9
        sec
        rts
po9     clc
        rts

; QdStep: erase, move, draw every flake and the ornaments with QuickDraw II
QdStep  anop
        _SetSolidPenPat #0
        jsr     QdRects
        ldx     #0
qs1     lda     QdY,x
        clc
        adc     FlS,x
        cmp     #FIELDH-2
        bcc     qs2
        lda     #0
qs2     sta     QdY,x
        inx
        inx
        cpx     #NFL*2
        bcc     qs1
        _SetSolidPenPat #3
        jsr     QdRects
        inc     OrnFrame
        stz     T7+2
qs3     lda     T7+2                    ; ornaments: 8x4, colour cycling
        clc
        adc     OrnFrame
        and     #3
        asl     a
        tax
        lda     OrnCol,x
        sta     T6
        _SetSolidPenPat T6
        ldx     T7+2
        lda     OrnY,x
        clc
        adc     #FIELDTOP
        sta     RectBuf
        clc
        adc     #4
        sta     RectBuf+4
        lda     OrnX,x
        clc
        adc     #QDLEFT
        sta     RectBuf+2
        clc
        adc     #8
        sta     RectBuf+6
        _PaintRect #RectBuf
        lda     T7+2
        inc     a
        inc     a
        sta     T7+2
        cmp     #NORN*2
        bcc     qs3
        rts

QdRects anop
        stz     T7
qr1     ldx     T7
        lda     QdY,x
        clc
        adc     #FIELDTOP
        sta     RectBuf
        inc     a
        inc     a
        sta     RectBuf+4
        lda     FlX,x
        clc
        adc     #QDLEFT
        sta     RectBuf+2
        clc
        adc     #8
        sta     RectBuf+6
        _PaintRect #RectBuf
        lda     T7
        inc     a
        inc     a
        sta     T7
        cmp     #NFL*2
        bcc     qr1
        rts

; BmStep: the same frame, bare metal.  New and old flake addresses and the
; ornaments go onto the stack; then, with the data bank on the screen bank,
; a stack-fed loop erases, draws and paints them: no clipping, no ports,
; fixed 160-byte stride, 16-bit stores (8 pixels each).
BmStep  anop
        phb
        ldx     #0
bm1     lda     BmY,x                   ; move, push the new address
        clc
        adc     FlS,x
        cmp     #FIELDH-2
        bcc     bm2
        lda     #0
bm2     sta     BmY,x
        asl     a
        tay
        lda     BmRow,y
        clc
        adc     FlB,x
        sta     BmN,x
        pha
        inx
        inx
        cpx     #NFL*2
        bcc     bm1
        ldx     #0
bm3     lda     BmA,x                   ; push the old address
        pha
        lda     BmN,x
        sta     BmA,x
        inx
        inx
        cpx     #NFL*2
        bcc     bm3
        inc     OrnFrame
        ldx     #0
bm4     txa                             ; push pattern, then address
        clc
        adc     OrnFrame
        and     #3
        asl     a
        tay
        lda     OrnPat,y
        pha
        lda     OrnY,x
        asl     a
        tay
        lda     OrnX,x
        lsr     a
        lsr     a
        clc
        adc     BmRow,y
        pha
        inx
        inx
        cpx     #NORN*2
        bcc     bm4
        sep     #$20
        longa   off
        lda     ScrBank
        pha
        plb
        rep     #$20
        longa   on
        ldy     #NORN
bm5     plx
        pla
        sta     |0,x
        sta     |160,x
        sta     |320,x
        sta     |480,x
        dey
        bne     bm5
        ldy     #NFL
bm6     plx
        stz     |0,x
        stz     |160,x
        dey
        bne     bm6
        lda     #$FFFF
        ldy     #NFL
bm7     plx
        sta     |0,x
        sta     |160,x
        dey
        bne     bm7
        plb
        rts

Rand    lda     Seed                    ; 16-bit Galois LFSR
        lsr     a
        bcc     rn1
        eor     #$B400
rn1     sta     Seed
        rts

;-----------------------------------------------------------------------------
; SelfTest: seven checks; SelfPass = how many passed
SelfTest anop
        stz     SelfPass
        _XmStatus T0                    ; 1 TOOL061 active
        lda     T0
        cmp     #1
        bne     tt1
        inc     SelfPass
tt1     lda     [TelP]                  ; 2 telemetry signature 'XM'
        cmp     #$4D58
        bne     tt2
        inc     SelfPass
tt2     ldy     #2                      ; 3 the heartbeat ticks
        lda     [TelP],y
        sta     T0
        ldx     #0
tt3     lda     [TelP],y
        cmp     T0
        bne     tt4
        dex
        bne     tt3
        bra     tt5
tt4     inc     SelfPass
tt5     lda     MenusRsrc               ; 4 menus from the resource fork
        beq     tt6
        inc     SelfPass
tt6     php                             ; 5 DOC RAM holds the wavetables
        sei
        _ReadRamBlock #DocBuf,#$8000,#256
        plp
        lda     DocBuf
        and     #$00FF
        cmp     #128
        bne     tt7
        lda     DocBuf+64
        and     #$00FF
        cmp     #238
        bne     tt7
        inc     SelfPass
tt7     _Int2Dec #2026,#NumBuf+1,#4,#0  ; 6 Integer Math formats 2026
        lda     NumBuf+1
        cmp     #$3032
        bne     tt8
        lda     NumBuf+3
        cmp     #$3632
        bne     tt8
        inc     SelfPass
tt8     lda     RomVer                  ; 7 the ROM answered the ID routine
        cmp     #4
        bcs     tt9
        cmp     #2
        beq     tt9
        inc     SelfPass
tt9     lda     SelfPass
        ldy     #42
        sta     [TelP],y
        rts

;-----------------------------------------------------------------------------
CollectInfo anop
        _GetROMVersion                  ; stdlib/gsos: FWEntry -> ID routine
        sta     RomVer
        ldy     #40
        sta     [TelP],y
        _GSGetVersion                   ; GS/OS version word: major in
        sta     GSVer                   ; bits 8-14, minor in bits 0-7
        xba
        and     #$007F
        clc
        adc     #'0'
        sep     #$20
        longa   off
        sta     GSVerStr+8
        rep     #$20
        longa   on
        lda     GSVer
        and     #$00FF
        sta     T0
        _UDivide T0,#10,DivR
        lda     DivR
        clc
        adc     #'0'
        sep     #$20
        longa   off
        sta     GSVerStr+10
        lda     DivR+2
        clc
        adc     #'0'
        sta     GSVerStr+11
        rep     #$20
        longa   on
        lda     GSVer                   ; and the raw word, in hex
        ldx     #3
gv1     pha
        and     #$000F
        tay
        sep     #$20
        longa   off
        lda     HexDig,y
        sta     GSVerStr+16,x
        rep     #$20
        longa   on
        pla
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        dex
        bpl     gv1
        jsr     Volumes
        jsr     MemInfo
        rts

; Volumes: DInfo each device; Volume on each; the names into VolList
Volumes anop
        lda     #1
        sta     DevNum
        sep     #$20
        longa   off
        stz     VolList
        rep     #$20
        longa   on
vo1     lda     #36
        sta     DevBuf
        _GSDInfo DInfoPB
        bcs     vo8
        lda     #36
        sta     VolBuf
        _GSGetVolume VolPB
        bcs     vo7
        lda     VolBuf+2                ; append "name  "
        cmp     #16
        bcc     vo2
        lda     #15
vo2     sta     T0
        lda     VolList
        and     #$00FF
        clc
        adc     T0
        cmp     #26                     ; what fits left of the divider
        bcs     vo8
        ldx     #0
        sep     #$20
        longa   off
vo3     lda     VolBuf+4,x
        phx
        pha
        lda     VolList
        inc     a
        sta     VolList
        rep     #$20
        longa   on
        and     #$00FF
        tax
        sep     #$20
        longa   off
        pla
        sta     VolList,x
        plx
        inx
        cpx     T0
        bcc     vo3
        lda     VolList
        inc     a
        inc     a
        sta     VolList
        rep     #$20
        longa   on
        and     #$00FF
        tax
        lda     #$2020
        sta     VolList-1,x
vo7     inc     DevNum
        lda     DevNum
        cmp     #14
        bcc     vo1
vo8     rts

MemInfo anop
        _TotalMem LongR
        jsr     ToK
        sta     TotK
        sta     TotKL
        stz     TotKL+2
        _FreeMem LongR
        jsr     ToK
        sta     FreeK
        lda     TotK
        sec
        sbc     FreeK
        sta     UsedK
        _MaxBlock LongR
        jsr     ToK
        sta     MaxK
        rts

ToK     lda     LongR+1                 ; bytes / 1024 (to 64 MB)
        lsr     a
        lsr     a
        sta     T0
        lda     LongR+3
        and     #$00FF
        xba
        asl     a
        asl     a
        asl     a
        asl     a
        asl     a
        asl     a
        ora     T0
        rts

ReadClock anop
        _ReadTimeHex TimeRec
        lda     TimeRec+3               ; year since 1900
        and     #$00FF
        clc
        adc     #1900
        ldx     #4
        ldy     #ClockStr+1
        jsr     Dec2Z
        lda     TimeRec+5               ; month 0-11
        and     #$00FF
        inc     a
        ldx     #2
        ldy     #ClockStr+6
        jsr     Dec2Z
        lda     TimeRec+4               ; day 0-30
        and     #$00FF
        inc     a
        ldx     #2
        ldy     #ClockStr+9
        jsr     Dec2Z
        lda     TimeRec+2
        and     #$00FF
        ldx     #2
        ldy     #ClockStr+12
        jsr     Dec2Z
        lda     TimeRec+1
        and     #$00FF
        ldx     #2
        ldy     #ClockStr+15
        jsr     Dec2Z
        lda     TimeRec
        and     #$00FF
        ldx     #2
        ldy     #ClockStr+18
        jmp     Dec2Z

;-----------------------------------------------------------------------------
; ShadowSetup: own $01/2000-9FFF and turn on SHR shadowing, or fall back to
; writing bank $E1 directly
ShadowSetup anop
        _NewHandle #$8000,UserID,#$C002,#$012000,ShadowH
        bcs     sh9
        sep     #$20
        longa   off
        lda     >$E0C035
        sta     SavedShadow
        and     #$F7                    ; bit 3 clear: SHR shadowing on
        sta     >$E0C035
        lda     #$01
        sta     ScrBank
        rep     #$20
        longa   on
        lda     #1
        sta     ShadowOwned
        rts
sh9     sep     #$20
        longa   off
        lda     #$E1
        sta     ScrBank
        rep     #$20
        longa   on
        rts

MakeButtons anop
        _NewControl WinPtr,#BtnR1,#BtnT1,#0,#0,#0,#0,#0,#1,#0,BtnShoot
        _NewControl WinPtr,#BtnR2,#BtnT2,#0,#0,#0,#0,#0,#2,#0,BtnDemo
        _NewControl WinPtr,#BtnR3,#BtnT3,#0,#0,#0,#0,#0,#3,#0,BtnTest
        rts

StringMenus anop                        ; fallback: menus from strings
        _NewMenu #SAudio,T0
        _InsertMenu T0,#0
        _NewMenu #SMode,T0
        _InsertMenu T0,#0
        _NewMenu #SFile,T0
        _InsertMenu T0,#0
        _NewMenu #SApple,T0
        _InsertMenu T0,#0
        stz     MenusRsrc
        rts

;-----------------------------------------------------------------------------
Quit    anop
        lda     #1                      ; the NDA reports Act 1: the Finder
        ldy     #38
        sta     [TelP],y
        lda     MusicOn
        beq     qu1
        _XmMusic #0
qu1     _XmShutDown
        _SoundShutDown
        lda     ShadowOwned
        beq     qu2
        sep     #$20
        longa   off
        lda     SavedShadow
        sta     >$E0C035
        rep     #$20
        longa   on
qu2     _SetColorTable #0,#SavedCT
        _CloseWindow WinPtr
        _DeskShutDown
        _ScrapShutDown
        _DialogShutDown
        _LEShutDown
        _CtlShutDown
        _MenuShutDown
        _ResourceShutDown
        _WindShutDown
        _EMShutDown
        _QDShutDown
        _MTShutDown
        _DisposeAll UserID
        _MMShutDown UserID
        _TLShutDown
        jsl     $E100A8                 ; QuitGS: run the Finder ...
        dc      i2'$2029'
        dc      i4'QuitFinder'
        jsl     $E100A8                 ; ... or, with no Finder, back to GS/OS
        dc      i2'$2029'
        dc      i4'QuitParm'
        rtl

Fail    anop
        brk     $FF
        rtl

;=============================================================================
; Data
MyDP        ds      2
MyBank      ds      2
UserID      ds      2
DPHandle    ds      4
DPBase      ds      2
DPEM        ds      2
DPMenu      ds      2
DPCtl       ds      2
DPLE        ds      2
DPSnd       ds      2
PathPtr     ds      4
ResFile     ds      2
MenuBarH    ds      4
MenusRsrc   dc      i2'0'
WinPtr      ds      4
SavePort    ds      4
TaskCode    ds      2
TaskRec     ds      16                  ; what, message, when, where, modifiers
TaskData    ds      4                   ; +16
            dc      i4'$0001FFFF'       ; +20 mask: all + content controls
            ds      6                   ; +24 last click tick, +28 click count
TaskData2   ds      4                   ; +30
            ds      12                  ; +34 data3, +38 data4, +42 last pt
EvRec       ds      16
Act         dc      i2'2'
Auto        dc      i2'0'
NDAOpen     dc      i2'0'
NDARef      dc      i2'0'
QuitNow     dc      i2'0'
StartTick   ds      2
MusicOn     dc      i2'0'
Speed       dc      i2'0'
SelfPass    dc      i2'0'
RomVer      dc      i2'0'
GSVer       ds      2
FWRes       ds      8
TimeRec     ds      8
DivR        ds      4
DivL        ds      8
LongR       ds      4
NQL         ds      4
TotK        ds      2
TotKL       ds      4
FreeK       ds      2
UsedK       ds      2
MaxK        ds      2
LastLive    ds      2
DashCnt     ds      2
MetI        ds      2
MetH        ds      2
MetL        ds      2
Seed        dc      i2'$1D2C'
ShadowH     ds      4
ShadowOwned dc      i2'0'
SavedShadow ds      2
ScrBank     dc      i2'$E1'
BtnShoot    ds      4
BtnDemo     ds      4
BtnTest     ds      4
DocBuf      ds      256
NumBuf      ds      12
RectBuf     ds      8
GPt         ds      4
SparkA      ds      74*2
SparkB      ds      74*2
; Act 3
ShootPhase  ds      2
ShootReady  dc      i2'0'
PollTick    ds      2
PollEv      ds      16
RoundT0     ds      2
RoundN      ds      2
NQ          dc      i2'1'
NB          dc      i2'1'
QdFps       dc      i2'0'
BmFps       dc      i2'0'
QdMs        dc      i2'0'
BmMs        dc      i2'0'
Speedup     dc      i2'0'
OrnFrame    ds      2
FlX         ds      NFL*2
FlB         ds      NFL*2
FlS         ds      NFL*2
QdY         ds      NFL*2
BmY         ds      NFL*2
BmA         ds      NFL*2
BmN         ds      NFL*2
BmRow       ds      FIELDH*2
OrnX        dc      i2'24,64,112,148,184,224,256,284'
OrnY        dc      i2'12,60,30,84,18,70,40,88'
OrnCol      dc      i2'1,2,3,2'
OrnPat      dc      i2'$5555,$AAAA,$FFFF,$AAAA'

; GS/OS parameter blocks
DevNum      equ     DInfoPB+2
DInfoPB     dc      i2'2'
            dc      i2'1'
            dc      i4'DevBuf'
VolPB       dc      i2'2'
            dc      i4'DevBuf+2'
            dc      i4'VolBuf'
DevBuf      ds      40
VolBuf      ds      40

QuitFinder  dc      i2'2'
            dc      i4'FinderPath'
            dc      i2'0'
QuitParm    dc      i2'2'
            dc      i4'0'
            dc      i2'0'
FinderPath  dc      i2'15'
            dc      c'*/SYSTEM/FINDER'

ToolTable   dc      i2'11'
            dc      i2'4,$0000'         ; QuickDraw II
            dc      i2'6,$0000'         ; Event Manager
            dc      i2'14,$0000'        ; Window Manager
            dc      i2'15,$0000'        ; Menu Manager
            dc      i2'16,$0000'        ; Control Manager
            dc      i2'20,$0000'        ; LineEdit
            dc      i2'21,$0000'        ; Dialog Manager
            dc      i2'22,$0000'        ; Scrap Manager
            dc      i2'5,$0000'         ; Desk Manager
            dc      i2'8,$0000'         ; Sound Tools
            dc      i2'11,$0000'        ; Integer Math

XmasCT      dc      i2'$0000,$0D22,$02B2,$0FFF'  ; 640 mode: four pure colours
            dc      i2'$0000,$0D22,$02B2,$0FFF'
            dc      i2'$0000,$0D22,$02B2,$0FFF'
            dc      i2'$0000,$0D22,$02B2,$0FFF'
SavedCT     ds      32

ContentRect dc      i2'0,0,170,628'
LineTab     anop                        ; $2000 + y*160
            dc      i2'$2000,$20A0,$2140,$21E0,$2280,$2320,$23C0,$2460'
            dc      i2'$2500,$25A0,$2640,$26E0,$2780,$2820,$28C0,$2960'
            dc      i2'$2A00,$2AA0,$2B40,$2BE0,$2C80,$2D20,$2DC0,$2E60'
            dc      i2'$2F00,$2FA0,$3040,$30E0,$3180,$3220,$32C0,$3360'
            dc      i2'$3400,$34A0,$3540,$35E0,$3680,$3720,$37C0,$3860'
            dc      i2'$3900,$39A0,$3A40,$3AE0,$3B80,$3C20,$3CC0,$3D60'
            dc      i2'$3E00,$3EA0,$3F40,$3FE0,$4080,$4120,$41C0,$4260'
            dc      i2'$4300,$43A0,$4440,$44E0,$4580,$4620,$46C0,$4760'
            dc      i2'$4800,$48A0,$4940,$49E0,$4A80,$4B20,$4BC0,$4C60'
            dc      i2'$4D00,$4DA0,$4E40,$4EE0,$4F80,$5020,$50C0,$5160'
            dc      i2'$5200,$52A0,$5340,$53E0,$5480,$5520,$55C0,$5660'
            dc      i2'$5700,$57A0,$5840,$58E0,$5980,$5A20,$5AC0,$5B60'
            dc      i2'$5C00,$5CA0,$5D40,$5DE0,$5E80,$5F20,$5FC0,$6060'
            dc      i2'$6100,$61A0,$6240,$62E0,$6380,$6420,$64C0,$6560'
            dc      i2'$6600,$66A0,$6740,$67E0,$6880,$6920,$69C0,$6A60'
            dc      i2'$6B00,$6BA0,$6C40,$6CE0,$6D80,$6E20,$6EC0,$6F60'
            dc      i2'$7000,$70A0,$7140,$71E0,$7280,$7320,$73C0,$7460'
            dc      i2'$7500,$75A0,$7640,$76E0,$7780,$7820,$78C0,$7960'
            dc      i2'$7A00,$7AA0,$7B40,$7BE0,$7C80,$7D20,$7DC0,$7E60'
            dc      i2'$7F00,$7FA0,$8040,$80E0,$8180,$8220,$82C0,$8360'
            dc      i2'$8400,$84A0,$8540,$85E0,$8680,$8720,$87C0,$8860'
            dc      i2'$8900,$89A0,$8A40,$8AE0,$8B80,$8C20,$8CC0,$8D60'
            dc      i2'$8E00,$8EA0,$8F40,$8FE0,$9080,$9120,$91C0,$9260'
            dc      i2'$9300,$93A0,$9440,$94E0,$9580,$9620,$96C0,$9760'
            dc      i2'$9800,$98A0,$9940,$99E0,$9A80,$9B20,$9BC0,$9C60'

; Act 2 static text: h, v, colour, string
DashList    dc      i2'8,11,1,TitleS'
            dc      i2'8,28,1,SysS'
            dc      i2'334,28,1,DocS'
            dc      i2'8,40,3,L1S'
            dc      i2'8,50,3,L2S'
            dc      i2'8,60,3,L3S'
            dc      i2'8,70,3,L4S'
            dc      i2'8,80,3,L5S'
            dc      i2'8,90,3,L6S'
            dc      i2'8,100,3,L7S'
            dc      i2'334,98,3,VoiceS'
            dc      i2'8,112,1,MemS'
            dc      i2'334,112,1,SparkS'
            dc      i2'8,168,3,FootS'
            dc      i2'$FFFF'
ShootList   dc      i2'8,10,1,ShootTS'
            dc      i2'QDLEFT,22,3,QdSubS'
            dc      i2'BMLEFT,22,3,BmSubS'
            dc      i2'$FFFF'

TitleS      dc      i1'TitleE-TitleS-1'
            dc      c'Rosetta v3.0.0 '
            dc      i1'$A5'
            dc      c' Christmas 2026          Apple IIgs Telemetry Dashboard'
TitleE      anop
SysS        str     'SYSTEM'
DocS        str     'ENSONIQ DOC: Carol of the Bells'
L1S         str     'ROM version'
L2S         str     'GS/OS'
L3S         str     'Clock'
L4S         str     'CPU speed'
L5S         str     'User tool'
L6S         str     'Menus'
L7S         str     'Volumes'
VoiceS      str     ' Bell     Pad      Pad     Bass   Sleigh   Hark'
MemS        str     'MEMORY MANAGER  used / free'
SparkS      str     'LIVE  green: DOC output   red: bell voice'
FootS       str     '100% Rosetta v3: asmiigs + linkiigs + reziigs + diskiigs   S16 + NDA + TOOL061'
RomTail     str     '  (ID routine $FE1F)'
GSVerStr    str     'GS/OS v0.00  ($0000)'
HexDig      dc      c'0123456789ABCDEF'
ClockStr    str     '2026-12-16 00:00:00'
MhzTail     str     ' MHz (timed vs VBL)'
ToolHead    str     'TOOL061 v1.00  calls'
MenuRsrcS   str     'resource fork (reziigs)'
MenuStrS    str     'strings (no rsrc fork) '
BarS        str     'bar '
TotS        str     'Total '
KFreeS      str     'K   Free '
KMaxS       str     'K   MaxBlock '
KS          str     'K'
PassS       str     'SELF-TEST  PASS  '
FailS       str     'SELF-TEST  FAIL  '
Of7S        str     '/7'
VolList     ds      48
ShootTS     str     'QuickDraw II  vs  bare-metal 65816  -  live snowfall benchmark'
QdSubS      str     'QuickDraw II: PaintRect per flake'
BmSubS      str     'Bare metal: stack-fed 16-bit stores'
Bank01S     str     'target: bank $01, shadowed to $E1 by hardware'
BankE1S     str     'target: bank $E1 directly (no $01 shadow)'
FpsS        str     ' fps  '
MsS         str     ' ms/frame'
SpeedS      str     'SPEEDUP  '
XS          str     'x  bare metal over QuickDraw II'
DotS        str     '.'
BtnT1       str     'Shootout'
BtnT2       str     'Demoscene'
BtnT3       str     'Test'
BtnR1       dc      i2'146,384,160,464'
BtnR2       dc      i2'146,472,160,566'     ; Demoscene: 94 px, room to breathe
BtnR3       dc      i2'146,574,160,624'

SApple      dc      c'>>@\N1'
            dc      i1'$0D'
            dc      c'--About Rosetta Christmas 2026...\N257'
            dc      i1'$0D'
            dc      c'.'
            dc      i1'$0D'
SFile       dc      c'>>  File  \N2'
            dc      i1'$0D'
            dc      c'--Self-Test\N260*Ss'
            dc      i1'$0D'
            dc      c'--Quit\N256*Qq'
            dc      i1'$0D'
            dc      c'.'
            dc      i1'$0D'
SMode       dc      c'>>  Mode  \N3'
            dc      i1'$0D'
            dc      c'--Act 2: Telemetry Dashboard\N302*22'
            dc      i1'$0D'
            dc      c'--Act 3: QuickDraw vs Bare Metal\N303*33'
            dc      i1'$0D'
            dc      c'--Act 4: Demoscene (320 mode)\N304*44'
            dc      i1'$0D'
            dc      c'--Autoplay\N305'
            dc      i1'$0D'
            dc      c'.'
            dc      i1'$0D'
SAudio      dc      c'>>  Audio  \N4'
            dc      i1'$0D'
            dc      c'--Music On/Off\N401*Mm'
            dc      i1'$0D'
            dc      c'.'
            dc      i1'$0D'

WinTitle    dc      i1'WinTE-WinTitle-1'
            dc      c' Rosetta v3.0.0 '
            dc      i1'$A5'
            dc      c' Christmas 2026 '
WinTE       anop
WinParams   dc      i2'78'              ; paramLength
            dc      i2'$C0A0'           ; fTitle|fClose|fMove|fVis
            dc      i4'WinTitle'
            dc      i4'0'               ; refCon
            dc      i2'0,0,0,0'         ; zoom rect
            dc      i4'0'               ; colour table: default
            dc      i2'0,0'             ; origin y,x
            dc      i2'0,0'             ; data height, width
            dc      i2'0,0'             ; max height, width
            dc      i2'0,0'             ; scroll amounts
            dc      i2'0,0'             ; page amounts
            dc      i4'0'               ; info refCon
            dc      i2'0'               ; info height
            dc      i4'0'               ; frame defproc: standard
            dc      i4'0'               ; info defproc
            dc      i4'DrawContent'     ; content defproc
            dc      i2'26,6,196,634'    ; position: top,left,bottom,right
            dc      i4'-1'              ; plane: in front
            dc      i4'0'               ; storage: allocate
        END
