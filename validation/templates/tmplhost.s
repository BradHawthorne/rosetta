;-----------------------------------------------------------------------------
; tmplhost.s - host application for the template boot test (ROS-3)
;
; Booted as SYSTEM/START on a disk that also carries the three templates built
; with Rosetta: templates/nda as SYSTEM/DESK.ACCS/ROSNDA, templates/cda as
; SYSTEM/DESK.ACCS/ROSCDA and templates/tool as SYSTEM/TOOLS/TOOL060.  It starts
; the Desk Manager, adds the NDAs to its Apple menu, loads tool set 60 with
; LoadOneTool and calls its Version, Status and function 9, shows the results
; in its window and then opens the first NDA with OpenNDA(1).  The CDA is
; reached from the Control-Open-Apple-Escape menu.  Built from
; stdlib/examples/minimal_app.s; every toolbox call is a stdlib macro.
;-----------------------------------------------------------------------------

        INCLUDE 'stdlib/toolbox/toollocator.macros.asm'
        INCLUDE 'stdlib/toolbox/memory.macros.asm'
        INCLUDE 'stdlib/toolbox/misc.macros.asm'
        INCLUDE 'stdlib/toolbox/quickdraw.macros.asm'
        INCLUDE 'stdlib/toolbox/events.macros.asm'
        INCLUDE 'stdlib/toolbox/windows.macros.asm'
        INCLUDE 'stdlib/toolbox/menus.macros.asm'
        INCLUDE 'stdlib/toolbox/control.macros.asm'
        INCLUDE 'stdlib/toolbox/lineedit.macros.asm'
        INCLUDE 'stdlib/toolbox/dialog.macros.asm'
        INCLUDE 'stdlib/toolbox/scrap.macros.asm'
        INCLUDE 'stdlib/toolbox/desk.macros.asm'

tmMenuBar       equ     $11             ; TaskMaster: wInMenuBar (item chosen)
tmGoAway        equ     $16             ; TaskMaster: wInGoAway (close box)
tmSpecial       equ     $19             ; TaskMaster: wInSpecial (items 250-255)
itemQuit        equ     256
taskMask        equ     $11FF           ; incl. desk accessories and wInSpecial
userTool        equ     60              ; templates/tool as SYSTEM/TOOLS/TOOL060

;-----------------------------------------------------------------------------
Main    START
        USING   Data

        phk                             ; GS/OS does not set the data bank
        plb
        rep     #$30
        longa   on
        longi   on

        _TLStartUp
        _MMStartUp UserID               ; result pulled into UserID
        _MTStartUp
        _LoadTools #ToolTable
        bcc     ToolsOK
        brl     Fail
ToolsOK anop

        ; seven locked, page-aligned bank-0 pages: QD (3), EM, Menu, Ctl, LE
        _NewHandle #$0700,UserID,#$C005,#0,DPHandle
        bcc     DPOK
        brl     Fail
DPOK    anop
        lda     DPHandle                ; dereference through our direct page
        sta     <$00
        lda     DPHandle+2
        sta     <$02
        lda     [$00]
        sta     DPQD
        clc
        adc     #$0300
        sta     DPEM
        adc     #$0100
        sta     DPMenu
        adc     #$0100
        sta     DPCtl
        adc     #$0100
        sta     DPLE

        _QDStartUp DPQD,#0,#0,UserID
        bcc     QDOK
        brl     Fail
QDOK    anop
        _EMStartUp DPEM,#0,#0,#320,#0,#200,UserID
        _WindStartUp UserID
        _MenuStartUp UserID,DPMenu
        _CtlStartUp UserID,DPCtl
        _LEStartUp UserID,DPLE
        _DialogStartUp UserID
        _ScrapStartUp
        _DeskStartUp
        _RefreshDesktop #0
        _InitCursor

        ; File first, then Apple in front of it (insertAfter 0)
        _NewMenu #FileMenu,MenuH
        _InsertMenu MenuH,#0
        _NewMenu #AppleMenu,MenuH
        _InsertMenu MenuH,#0
        _FixAppleMenu #1                ; the NDAs go into menu 1
        _FixMenuBar MenuHt
        _DrawMenuBar

        ; the user tool set: LoadOneTool, then Version, Status and function 9
        _LoadOneTool #userTool,#0
        bcs     ToolBad
        pha
        ldx     #$0400+userTool       ; Version() -> word
        jsl     $E10000
        pla
        bcs     ToolBad
        cmp     #$0100
        bne     ToolBad
        pha
        ldx     #$0600+userTool       ; Status() -> word
        jsl     $E10000
        pla
        bcs     ToolBad
        cmp     #1
        bne     ToolBad
        pha
        ldx     #$0900+userTool       ; MyFunc() -> word
        jsl     $E10000
        pla
        bcs     ToolBad
        cmp     #$5253
        bne     ToolBad
        lda     #MsgToolOK
        sta     ToolMsg
        bra     ToolDone
ToolBad lda     #MsgToolBad
        sta     ToolMsg
ToolDone anop
        lda     #^MsgToolOK
        sta     ToolMsg+2

        _NewWindow #WinParams,WinPtr
        bcc     OpenDA
        brl     Fail
OpenDA  _OpenNDA #1,NDARef              ; the first NDA (templates/nda)
        bcc     EventLoop
        lda     #MsgNDABad
        sta     ToolMsg

;-----------------------------------------------------------------------------
EventLoop anop
        _TaskMaster #$FFFF,#TaskRec,TaskCode
        lda     TaskCode
        cmp     #tmMenuBar
        beq     DoMenu
        cmp     #tmSpecial
        beq     DoMenu
        cmp     #tmGoAway
        bne     EventLoop
        brl     Quit

DoMenu  anop
        _HiliteMenu #0,TaskData+2
        lda     TaskData                ; item ID
        cmp     #itemQuit
        beq     Quit
        bra     EventLoop

;-----------------------------------------------------------------------------
Quit    anop
        _CloseWindow WinPtr
        _DeskShutDown
        _ScrapShutDown
        _DialogShutDown
        _LEShutDown
        _CtlShutDown
        _MenuShutDown
        _WindShutDown
        _EMShutDown
        _QDShutDown
        _MTShutDown
        _DisposeAll UserID              ; our memory, including the direct page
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
        END

;-----------------------------------------------------------------------------
; DrawContent - the window's content procedure (TaskMaster calls it with the
; port set to the window).  No parameters.
;-----------------------------------------------------------------------------
DrawContent START
        USING   Data
        phb
        phk
        plb
        _MoveTo #16,#24
        _DrawString #MsgHello
        _MoveTo #16,#44
        _DrawString ToolMsg             ; the pointer stored at ToolMsg
        _MoveTo #16,#72
        _DrawString #MsgQuit
        plb
        rtl
        END

;-----------------------------------------------------------------------------
Data    DATA
        EXPORT  UserID,DPHandle,DPQD,DPEM,DPMenu,DPCtl,MenuH,MenuHt,WinPtr
        EXPORT  TaskCode,TaskRec,TaskData,QuitFinder,QuitParm,FinderPath
        EXPORT  ToolTable,AppleMenu,FileMenu,MsgHello,MsgBuilt,MsgQuit
        EXPORT  WinTitle,WinParams,DPLE,NDARef,ToolMsg,MsgToolOK,MsgToolBad
        EXPORT  MsgNDABad
UserID      ds      2
DPHandle    ds      4
DPQD        ds      2
DPEM        ds      2
DPMenu      ds      2
DPCtl       ds      2
DPLE        ds      2
NDARef      ds      2
ToolMsg     dc      i4'MsgToolBad'
MenuH       ds      4
MenuHt      ds      2
WinPtr      ds      4
TaskCode    ds      2

TaskRec     ds      16                  ; what, message, when, where, modifiers
TaskData    ds      4                   ; +16 wmTaskData
            dc      i4'taskMask'        ; +20 wmTaskMask

QuitFinder  dc      i2'2'               ; QuitGS pcount
            dc      i4'FinderPath'      ; pathname
            dc      i2'0'               ; flags
QuitParm    dc      i2'2'
            dc      i4'0'               ; pathname NULL: back to GS/OS
            dc      i2'0'
FinderPath  dc      i2'15'
            dc      c'*/SYSTEM/FINDER'

ToolTable   dc      i2'5'
            dc      i2'4,$0000'         ; QuickDraw II
            dc      i2'6,$0000'         ; Event Manager
            dc      i2'14,$0000'        ; Window Manager
            dc      i2'15,$0000'        ; Menu Manager
            dc      i2'16,$0000'        ; Control Manager

AppleMenu   dc      c'>>@\N1'
            dc      i1'$0D'
            dc      c'--About Rosetta...\N257'
            dc      i1'$0D'
            dc      c'.'
            dc      i1'$0D'

FileMenu    dc      c'>>  File  \N2'
            dc      i1'$0D'
            dc      c'--Quit\N256*Qq'
            dc      i1'$0D'
            dc      c'.'
            dc      i1'$0D'

MsgHello    str     'Rosetta template host'
MsgBuilt    str     ''
MsgToolOK   str     'Tool 60 (templates/tool): OK'
MsgToolBad  str     'Tool 60 (templates/tool): FAILED'
MsgNDABad   str     'OpenNDA(1) failed'
MsgQuit     str     'Quit: Cmd-Q or File > Quit'
WinTitle    str     'Rosetta Template Host'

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
            dc      i2'30,10,110,250'   ; position: top,left,bottom,right
            dc      i4'-1'              ; plane: in front
            dc      i4'0'               ; storage: allocate
        END
