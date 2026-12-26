;-----------------------------------------------------------------------------
; xmasnda.s - Rosetta Christmas 2026: the Rosetta Telemetry NDA ($B8)
;
; Installed as */SYSTEM/DESK.ACCS/XMAS.TELEMETRY.  Open it from the Apple menu
; (or Cmd-T) in the demo or in the Finder: a small system window with live
; telemetry read from TOOL061's telemetry block -- ROM version, free memory,
; heartbeat ticks, tool calls, the demo's act and benchmark results and the six
; Ensoniq DOC voice levels.  The window has a content defproc (TaskMaster hands
; a system window's update to it; without one the update stays pending and
; starves every window behind it -- ROS-3), and the run action (every 15
; ticks) redraws it.  If no application has started TOOL061, the NDA starts it
; and shuts it down again when it closes.
;-----------------------------------------------------------------------------

        INCLUDE 'stdlib/toolbox/quickdraw.macros.asm'
        INCLUDE 'stdlib/toolbox/windows.macros.asm'
        INCLUDE 'stdlib/toolbox/toollocator.macros.asm'
        INCLUDE 'stdlib/toolbox/memory.macros.asm'
        INCLUDE 'stdlib/toolbox/misc.macros.asm'
        INCLUDE 'stdlib/toolbox/intmath.macros.asm'
        INCLUDE 'xmastool.macros.asm'

eventAction     equ     1
runAction       equ     2
updateEvt       equ     6

NDA     START
        dc      i4'Open'
        dc      i4'Close'
        dc      i4'Action'
        dc      i4'Init'
        dc      i2'15'                  ; period: run action every 15 ticks
        dc      i2'$FFFF'               ; event mask
        dc      c'  Rosetta Telemetry\H***Tt'
        dc      i1'0'

;-----------------------------------------------------------------------------
Open    anop                            ; stack: 1-3 RTL, 4-7 result (window)
        phb
        phk
        plb
        lda     WinPtr
        ora     WinPtr+2
        bne     OpenRet
        jsr     ToolUp
        _NewWindow #WinParams,WinPtr
        _SetSysWindow WinPtr
OpenRet lda     WinPtr
        sta     5,s
        lda     WinPtr+2
        sta     7,s
        plb
        rtl

; ToolUp: load TOOL061 and make sure it is started; find its telemetry
ToolUp  anop
        stz     ToolOK
        _LoadOneTool #61,#$0100
        bcs     tu9
        _XmStatus Tmp
        lda     Tmp
        bne     tu1
        _XmStartUp
        lda     #1
        sta     WeStarted
tu1     _XmTelemetry TelPtr
        lda     TelPtr                  ; patch the telemetry reader
        sta     TelLda+1
        sep     #$20
        longa   off
        lda     TelPtr+2
        sta     TelLda+3
        rep     #$20
        longa   on
        lda     #1
        sta     ToolOK
tu9     _FWEntry #0,#0,#0,#$FE1F,FWRes  ; ID routine: Y = ROM version
        lda     FWRes
        and     #$00FF
        sta     RomVer
        rts

;-----------------------------------------------------------------------------
Close   anop
        phb
        phk
        plb
        lda     WinPtr
        ora     WinPtr+2
        beq     CloseRet
        _CloseWindow WinPtr
        stz     WinPtr
        stz     WinPtr+2
        lda     WeStarted
        beq     CloseRet
        _XmShutDown
        stz     WeStarted
CloseRet plb
        rtl

;-----------------------------------------------------------------------------
Action  anop
        phb
        cmp     #runAction
        bne     ac1
        phk
        plb
        lda     WinPtr
        ora     WinPtr+2
        beq     ActDone
        stz     Full                    ; periodic: no erase, no flicker
        jsr     Draw
        bra     ActDone
ac1     cmp     #eventAction
        bne     ActDone
        tya                             ; DBR := the event record's bank
        xba
        pha
        plb
        plb
        lda     |0,x                    ; event.what
        phk
        plb
        cmp     #updateEvt
        bne     ActDone
        _BeginUpdate WinPtr
        lda     #1
        sta     Full
        jsr     Draw
        _EndUpdate WinPtr
ActDone plb
        lda     #0
        rtl

Init    anop
        rtl

DrawProc anop                           ; content defproc (JSL; port = window)
        phb
        phk
        plb
        lda     #1
        sta     Full
        jsr     Draw
        plb
        rtl

;-----------------------------------------------------------------------------
; Tel: A = offset -> A = telemetry word (self-modified long load)
Tel     tax
TelLda  lda     >$000000,x
        rts

Draw    anop
        _GetPort OldPort
        _SetPort WinPtr
        _SetBackColor #0
        lda     Full                    ; erase only on an update: the text
        beq     dr0                     ; draws its own background (copy mode)
        _SetSolidPenPat #0
        _PaintRect #AllRect
dr0     anop
        _SetForeColor #2
        _MoveTo #6,#10
        _DrawString #MsgHead
        lda     ToolOK
        bne     dr1
        _SetForeColor #1
        _MoveTo #6,#24
        _DrawString #MsgNoTool
        brl     dr9
dr1     _SetForeColor #3
        _MoveTo #6,#22
        _DrawString #MsgRom
        lda     RomVer
        ldx     #2
        jsr     Num
        _DrawString #MsgFree
        _FreeMem Tmp4
        lda     Tmp4+1                  ; bytes / 1024 (bits 10-23)
        lsr     a
        lsr     a
        ldx     #5
        jsr     Num
        _DrawString #MsgK
        _MoveTo #6,#32
        _DrawString #MsgTicks
        lda     #2
        jsr     Tel
        ldx     #5
        jsr     Num
        _DrawString #MsgCalls
        lda     #26
        jsr     Tel
        ldx     #5
        jsr     Num
        _MoveTo #6,#42
        _DrawString #MsgAct
        lda     #38
        jsr     Tel
        ldx     #1
        jsr     Num
        _DrawString #MsgMhz
        lda     #30
        jsr     Tel
        sta     Tmp
        _UDivide Tmp,#100,DivR
        lda     DivR
        ldx     #2
        jsr     Num
        _DrawString #MsgDot
        lda     DivR+2
        jsr     Num2Z
        _MoveTo #6,#52
        _DrawString #MsgBench
        lda     #36
        jsr     Tel
        sta     Tmp
        _UDivide Tmp,#10,DivR
        lda     DivR
        ldx     #4
        jsr     Num
        _DrawString #MsgDot
        lda     DivR+2
        ldx     #1
        jsr     Num
        _DrawString #MsgX
        ; six DOC voice meters
        _SetForeColor #2
        _MoveTo #6,#64
        _DrawString #MsgDoc
        stz     Voice
dm1     lda     Voice
        asl     a
        clc
        adc     #8
        jsr     Tel
        and     #$00FF
        lsr     a
        lsr     a
        lsr     a                       ; 0..31
        sta     Tmp
        lda     Voice                   ; left = 56 + 26*v
        asl     a
        sta     Tmp2
        asl     a
        asl     a
        clc
        adc     Tmp2
        asl     a
        clc
        adc     Tmp2
        sta     Tmp2                    ; 26v
        lda     Voice
        asl     a
        asl     a
        clc
        adc     Tmp2
        clc
        adc     #56
        sta     BarRect+2               ; left
        clc
        adc     #20
        sta     BarRect+6               ; right
        lda     #88
        sta     BarRect+4               ; bottom
        sec
        sbc     Tmp
        sta     BarRect                 ; top
        lda     #56                     ; clear above the bar
        sta     BarTop
        lda     BarRect+2
        sta     BarTop+2
        lda     BarRect+6
        sta     BarTop+6
        lda     BarRect
        sta     BarTop+4
        _SetSolidPenPat #0
        _PaintRect #BarTop
        _SetSolidPenPat #2
        _PaintRect #BarRect
        lda     Tmp                     ; red cap only on a bar of 2+ px (a
        cmp     #2                      ; silent voice draws nothing below
        bcc     dm2                     ; the baseline)
        lda     BarRect
        clc
        adc     #2
        sta     BarRect+4
        _SetSolidPenPat #1
        _PaintRect #BarRect
dm2     inc     Voice
        lda     Voice
        cmp     #6
        bcc     dm1
dr9     _SetPort OldPort
        rts

; Num: A = value, X = width; draws it right-aligned at the pen
Num     sta     Tmp3
        stx     NumBuf
        _Int2Dec Tmp3,#NumBuf+1,NumBuf,#0
        _DrawString #NumBuf
        rts

; Num2Z: two digits with a leading zero
Num2Z   sta     Tmp3
        _Int2Dec Tmp3,#NumBuf+1,#2,#0
        lda     #2
        sep     #$20
        longa   off
        sta     NumBuf
        lda     NumBuf+1
        cmp     #' '
        bne     nz1
        lda     #'0'
        sta     NumBuf+1
nz1     rep     #$20
        longa   on
        _DrawString #NumBuf
        rts

;-----------------------------------------------------------------------------
WinPtr      dc      i4'0'
OldPort     ds      4
ToolOK      dc      i2'0'
WeStarted   dc      i2'0'
TelPtr      ds      4
RomVer      ds      2
FWRes       ds      8
Tmp         ds      2
Tmp2        ds      2
Tmp3        ds      2
Tmp4        ds      4
DivR        ds      4
Voice       ds      2
NumBuf      ds      8
AllRect     dc      i2'0,0,92,228'
Full    dc      i2'1'
BarTop  ds      8
BarRect     ds      8
MsgHead     str     'TOOL061 live telemetry'
MsgNoTool   str     'TOOL061 not found'
MsgRom      str     'ROM '
MsgFree     str     '   free '
MsgK        str     'K'
MsgTicks    str     'ticks '
MsgCalls    str     '  calls '
MsgAct      str     'act '
MsgMhz      str     '   cpu '
MsgDot      str     '.'
MsgBench    str     'metal/QD speedup '
MsgX        str     'x'
MsgDoc      str     'DOC'
WinTitle    str     'Rosetta Telemetry'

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
            dc      i4'DrawProc'        ; content defproc
            dc      i2'60,398,152,626'  ; position: top,left,bottom,right
;                                         lower right, clear of the Finder
;                                         window, the dashboard header, the
;                                         Trash and the Act 2 buttons
            dc      i4'-1'              ; plane: in front
            dc      i4'0'               ; storage: allocate
        END
