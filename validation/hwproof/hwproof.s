;-----------------------------------------------------------------------------
; hwproof.s - "Hello from Rosetta" desktop application (hardware-proof recipe)
;
; Built only with Rosetta tools:  asmiigs -> linkiigs -t S16.
; Shows a menu bar (Apple, File) and a window titled "Rosetta Hardware Proof"
; whose content procedure draws "Hello from Rosetta".  File > Quit, Cmd-Q or
; the close box quits to the Finder (or, with no Finder, back to GS/OS).
;
; Every toolbox call is made directly (ldx #call / jsl $E10000) with its
; parameters pushed in the Toolbox Reference's order, first parameter first.
; The stdlib/toolbox call macros are not used: several push the wrong thing
; (RELEASE_3.0.md, known issue 12).
;
;   asmiigs hwproof.s -o hwproof.omf
;   linkiigs hwproof.omf -o HWPROOF -t S16 -at '$DB03'
;-----------------------------------------------------------------------------

tmMenuBar       equ     $11             ; TaskMaster: wInMenuBar (item chosen)
tmGoAway        equ     $16             ; TaskMaster: wInGoAway (close box)
tmSpecial       equ     $19             ; TaskMaster: wInSpecial (items 250-255)
itemQuit        equ     256
itemAbout       equ     257
taskMask        equ     $01CF           ; menu keys, updates, find window, menu
                                        ; select, drag, content, close box; no
                                        ; desk accessories (no Desk Manager)

;-----------------------------------------------------------------------------
Main    START
        USING   Data

        phk                             ; GS/OS does not set the data bank:
        plb                             ; use the program bank for absolute data
        rep     #$30
        longa   on
        longi   on
        tdc
        sta     LaunchDP                ; the direct page GS/OS gave us

        ldx     #$0201                  ; TLStartUp
        jsl     $E10000
        pha                             ; MMStartUp() -> userID
        ldx     #$0202
        jsl     $E10000
        pla
        sta     UserID
        ldx     #$0203                  ; MTStartUp
        jsl     $E10000

        pea     ^ToolTable              ; LoadTools(toolTablePtr)
        pea     ToolTable
        ldx     #$0E01
        jsl     $E10000
        bcc     ToolsOK
        brl     Fail
ToolsOK anop

        ; NewHandle(blockSize, userID, attributes, locationPtr) -> handle:
        ; six pages of bank-0 direct page for QD (3), EM (1), Menu (1), Ctl (1).
        pha
        pha
        pea     $0000                   ; blockSize (long) = $600
        pea     $0600
        lda     UserID
        pha                             ; userID
        pea     $C005                   ; locked, fixed, page-aligned, fixed bank
        pea     $0000                   ; locationPtr = $00/0000: bank 0
        pea     $0000
        ldx     #$0902
        jsl     $E10000
        pla
        sta     DPHandle
        pla
        sta     DPHandle+2
        bcc     DPOK
        brl     Fail
DPOK    anop
        lda     DPHandle                ; dereference through our direct page
        sta     <$00
        lda     DPHandle+2
        sta     <$02
        lda     [$00]
        sta     DPAddr

        ; QDStartUp(dPageAddr, masterSCB, maxWidth, userID)
        lda     DPAddr
        pha
        pea     $0000                   ; masterSCB: 320 mode
        pea     $0000                   ; maxWidth: default
        lda     UserID
        pha
        ldx     #$0204
        jsl     $E10000
        bcc     QDOK
        brl     Fail
QDOK    anop

        ; EMStartUp(dPageAddr, queueSize, xMinClamp, xMaxClamp, yMinClamp,
        ;           yMaxClamp, userID)
        lda     DPAddr
        clc
        adc     #$0300
        pha
        pea     $0000                   ; queueSize: default
        pea     $0000
        pea     $0140                   ; 320
        pea     $0000
        pea     $00C8                   ; 200
        lda     UserID
        pha
        ldx     #$0206
        jsl     $E10000

        lda     UserID                  ; WindStartUp(userID)
        pha
        ldx     #$020E
        jsl     $E10000

        lda     UserID                  ; MenuStartUp(userID, dPageAddr)
        pha
        lda     DPAddr
        clc
        adc     #$0400
        pha
        ldx     #$020F
        jsl     $E10000

        lda     UserID                  ; CtlStartUp(userID, dPageAddr)
        pha
        lda     DPAddr
        clc
        adc     #$0500
        pha
        ldx     #$0210
        jsl     $E10000

        pea     $0000                   ; RefreshDesktop(NULL): draw the desktop
        pea     $0000
        ldx     #$390E
        jsl     $E10000
        ldx     #$CA04                  ; InitCursor
        jsl     $E10000

        ; Menus: NewMenu(menuStringPtr) -> menuHandle, left on the stack for
        ; InsertMenu(menuHandle, insertAfter).  File first, then Apple at the
        ; left (insertAfter 0 puts a menu in front).
        pha
        pha
        pea     ^FileMenu
        pea     FileMenu
        ldx     #$2D0F
        jsl     $E10000
        pea     $0000
        ldx     #$0D0F
        jsl     $E10000
        pha
        pha
        pea     ^AppleMenu
        pea     AppleMenu
        ldx     #$2D0F
        jsl     $E10000
        pea     $0000
        ldx     #$0D0F
        jsl     $E10000
        pha                             ; FixMenuBar() -> height
        ldx     #$130F
        jsl     $E10000
        pla
        ldx     #$2A0F                  ; DrawMenuBar
        jsl     $E10000

        pha                             ; NewWindow(paramListPtr) -> windowPtr
        pha
        pea     ^WinParams
        pea     WinParams
        ldx     #$090E
        jsl     $E10000
        pla
        sta     WinPtr
        pla
        sta     WinPtr+2
        bcc     EventLoop
        brl     Fail

;-----------------------------------------------------------------------------
EventLoop anop
        pha                             ; TaskMaster(eventMask, taskRecPtr) -> code
        pea     $FFFF
        pea     ^TaskRec
        pea     TaskRec
        ldx     #$1D0E
        jsl     $E10000
        pla
        cmp     #tmMenuBar
        beq     DoMenu
        cmp     #tmSpecial
        beq     DoMenu
        cmp     #tmGoAway
        bne     EventLoop
        brl     Quit

DoMenu  anop
        pea     $0000                   ; HiliteMenu(hiliteFlag = FALSE, menuNum)
        lda     TaskData+2
        pha
        ldx     #$2C0F
        jsl     $E10000
        lda     TaskData                ; item ID
        cmp     #itemQuit
        beq     Quit
        bra     EventLoop

;-----------------------------------------------------------------------------
Quit    anop
        lda     WinPtr+2                ; CloseWindow(windowPtr)
        pha
        lda     WinPtr
        pha
        ldx     #$0B0E
        jsl     $E10000
        ldx     #$0310                  ; CtlShutDown
        jsl     $E10000
        ldx     #$030F                  ; MenuShutDown
        jsl     $E10000
        ldx     #$030E                  ; WindShutDown
        jsl     $E10000
        ldx     #$0306                  ; EMShutDown
        jsl     $E10000
        ldx     #$0304                  ; QDShutDown
        jsl     $E10000
        ldx     #$0303                  ; MTShutDown
        jsl     $E10000
        lda     UserID                  ; DisposeAll(userID): our memory, incl. DP
        pha
        ldx     #$1102
        jsl     $E10000
        lda     UserID                  ; MMShutDown(userID)
        pha
        ldx     #$0302
        jsl     $E10000
        ldx     #$0301                  ; TLShutDown
        jsl     $E10000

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
; DrawContent - the window's content procedure.  TaskMaster calls it with the
; port set to the window, between BeginUpdate and EndUpdate.  No parameters.
;-----------------------------------------------------------------------------
DrawContent START
        USING   Data
        phb
        phk
        plb
        pea     16                      ; MoveTo(h, v)
        pea     24
        ldx     #$3A04
        jsl     $E10000
        pea     ^MsgHello               ; DrawString(strPtr)
        pea     MsgHello
        ldx     #$A504
        jsl     $E10000
        pea     16
        pea     44
        ldx     #$3A04
        jsl     $E10000
        pea     ^MsgBuilt
        pea     MsgBuilt
        ldx     #$A504
        jsl     $E10000
        pea     16
        pea     72
        ldx     #$3A04
        jsl     $E10000
        pea     ^MsgQuit
        pea     MsgQuit
        ldx     #$A504
        jsl     $E10000
        plb
        rtl
        END

;-----------------------------------------------------------------------------
Data    DATA
        EXPORT  UserID,LaunchDP,DPHandle,DPAddr,WinPtr,TaskRec,TaskData
        EXPORT  QuitFinder,QuitParm,FinderPath,ToolTable,AppleMenu,FileMenu
        EXPORT  MsgHello,MsgBuilt,MsgQuit,WinTitle,WinParams
UserID      ds      2
LaunchDP    ds      2
DPHandle    ds      4
DPAddr      ds      2
WinPtr      ds      4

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

ToolTable   dc      i2'4'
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

MsgHello    str     'Hello from Rosetta'
MsgBuilt    str     'Built with asmiigs and linkiigs'
MsgQuit     str     'Quit: Cmd-Q or File > Quit'
WinTitle    str     'Rosetta Hardware Proof'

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
            dc      i2'40,40,150,280'   ; position: top,left,bottom,right
            dc      i4'-1'              ; plane: in front
            dc      i4'0'               ; storage: allocate
        END
