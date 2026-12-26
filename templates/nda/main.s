;-----------------------------------------------------------------------------
; New Desk Accessory Template ($B8 NDA) -- install in */SYSTEM/DESK.ACCS
;
; The file's first segment starts with the NDA header (Toolbox Reference,
; Desk Manager; docs/api/toolbox/DESK_MANAGER.md):
;   +$00 open routine     +$04 close routine   +$08 action routine
;   +$0C init routine     +$10 period (word)   +$12 event mask (word)
;   +$14 menu line: "  Name\H**", then a zero byte
; Each routine is called with JSL and returns with RTL, in native 16-bit mode,
; with the host application's data bank and direct page -- so each one sets
; its own data bank and never touches the direct page.
;   open    a long result slot is on the stack above the return address: put
;           the NDA's window pointer there (and make it a system window).
;           Give the window a content defproc: a TaskMaster host hands a
;           system window's update to it, not to the action routine, and a
;           window without one keeps its update pending forever -- which
;           also starves every window behind it (seen in GSSquared, ROS-3).
;   close   close the window.
;   action  A = action code, X/Y = low/high of the parameter (for eventAction,
;           a pointer to the event record).
;   init    A = 0 at shutdown, nonzero at startup.
; Toolbox calls use the generated stdlib/toolbox macros
; (_Call a1,...,aN[,dest]; "#expr" = constant/address, else the stored value).
;
; Build:  ./build.sh   (linkiigs main.omf -o nda.out -t NDA)
;-----------------------------------------------------------------------------

        INCLUDE 'stdlib/toolbox/quickdraw.macros.asm'
        INCLUDE 'stdlib/toolbox/windows.macros.asm'

eventAction     equ     1
updateEvt       equ     6

NDA     START
        dc      i4'Open'
        dc      i4'Close'
        dc      i4'Action'
        dc      i4'Init'
        dc      i2'0'                   ; period: no run actions
        dc      i2'$FFFF'               ; event mask: all events
        dc      c'  Rosetta NDA\H**'
        dc      i1'0'

;-----------------------------------------------------------------------------
Open    anop                            ; stack: 1-3 RTL, 4-7 result (window)
        phb
        phk
        plb                             ; now 1 DBR, 2-4 RTL, 5-8 result
        lda     WinPtr
        ora     WinPtr+2
        bne     OpenRet
        _NewWindow #WinParams,WinPtr
        _SetSysWindow WinPtr            ; route its events to this NDA
OpenRet lda     WinPtr
        sta     5,s
        lda     WinPtr+2
        sta     7,s
        plb
        rtl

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
CloseRet plb
        rtl

;-----------------------------------------------------------------------------
Action  anop                            ; updates for hosts that call SystemEvent
        phb
        cmp     #eventAction
        bne     ActDone
        tya                             ; DBR := the event record's bank
        xba                             ; (Y's low byte): push it last, pull
        pha                             ; the zero byte first, then the bank
        plb
        plb
        lda     |0,x                    ; event.what
        phk
        plb
        cmp     #updateEvt
        bne     ActDone
        _BeginUpdate WinPtr
        jsr     Draw
        _EndUpdate WinPtr
ActDone plb
        lda     #0
        rtl

;-----------------------------------------------------------------------------
Init    anop                            ; nothing to set up or tear down
        rtl

;-----------------------------------------------------------------------------
DrawProc anop                           ; content defproc (JSL; port = window)
        phb
        phk
        plb
        jsr     Draw
        plb
        rtl

;-----------------------------------------------------------------------------
Draw    anop                            ; draw the window's content
        _GetPort OldPort
        _SetPort WinPtr
        _MoveTo #12,#20
        _DrawString #MsgHello
        _MoveTo #12,#36
        _DrawString #MsgHow
        _SetPort OldPort
        rts

;-----------------------------------------------------------------------------
WinPtr      dc      i4'0'
OldPort     ds      4
MsgHello    str     'Hello from a Rosetta NDA'
MsgHow      str     'templates/nda/main.s'
WinTitle    str     'Rosetta NDA'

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
            dc      i4'DrawProc'        ; content defproc: TaskMaster's updates
            dc      i2'120,100,175,300' ; position: top,left,bottom,right
            dc      i4'-1'              ; plane: in front
            dc      i4'0'               ; storage: allocate
        END
