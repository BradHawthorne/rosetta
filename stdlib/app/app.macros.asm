;-----------------------------------------------------------
; app.macros.asm - Application Helper Macros
; Part of the Rosetta Standard Library
;
; Common patterns for Apple IIgs desktop applications.
; Provides startup, shutdown, and event loop helpers.
;-----------------------------------------------------------

;-----------------------------------------------------------
; Standard tool table for desktop applications
;
; This is a typical startup tool table. You can modify
; the version numbers based on your requirements.
;-----------------------------------------------------------

;-----------------------------------------------------------
; _AppToolTable - Define standard tool startup table
;
; Usage: _AppToolTable
;        (generates tool table data structure)
;-----------------------------------------------------------
        MACRO
&lab    _AppToolTable
&lab
ToolTable       ANOP
        dc i2'17'               ; Count of tools
        ; Tool#  MinVer
        dc i2'$01,$0300'        ; Tool Locator
        dc i2'$02,$0300'        ; Memory Manager
        dc i2'$03,$0300'        ; Misc Tools
        dc i2'$04,$0300'        ; QuickDraw II
        dc i2'$05,$0300'        ; Desk Manager
        dc i2'$06,$0300'        ; Event Manager
        dc i2'$07,$0300'        ; Scheduler
        dc i2'$0B,$0300'        ; Integer Math
        dc i2'$0C,$0300'        ; Text Tools
        dc i2'$0E,$0300'        ; Window Manager
        dc i2'$0F,$0300'        ; Menu Manager
        dc i2'$10,$0300'        ; Control Manager
        dc i2'$14,$0300'        ; LineEdit
        dc i2'$15,$0300'        ; Dialog Manager
        dc i2'$16,$0300'        ; Scrap Manager
        dc i2'$18,$0300'        ; Standard File
        dc i2'$1B,$0300'        ; Font Manager
        MEND

;-----------------------------------------------------------
; _MinimalToolTable - Minimal tool table for simple apps
;-----------------------------------------------------------
        MACRO
&lab    _MinimalToolTable
&lab
MinToolTable    ANOP
        dc i2'8'                ; Count of tools
        dc i2'$01,$0300'        ; Tool Locator
        dc i2'$02,$0300'        ; Memory Manager
        dc i2'$03,$0300'        ; Misc Tools
        dc i2'$04,$0300'        ; QuickDraw II
        dc i2'$06,$0300'        ; Event Manager
        dc i2'$0E,$0300'        ; Window Manager
        dc i2'$0F,$0300'        ; Menu Manager
        dc i2'$10,$0300'        ; Control Manager
        MEND

;-----------------------------------------------------------
; _AppInit - Standard application initialization
;
; INPUT:
;   &userid = application user ID
;   &dpspace = direct page space (2 pages minimum)
;
; This macro:
;   1. Calls TLStartUp
;   2. Gets a new user ID
;   3. Calls MMStartUp
;   4. Loads standard tools
;
; Note: You should call _QDStartUp separately after this.
;-----------------------------------------------------------
        MACRO
&lab    _AppInit &userid,&dpspace
&lab    ldx #$0201              ; TLStartUp
        jsl $E10000
        ; Get new user ID
        pha
        pea $1000               ; Application type
        ldx #$1C03              ; GetNewID
        jsl $E10000
        pla
        sta &userid
        ; MMStartUp
        pha
        ldx #$0202              ; MMStartUp
        jsl $E10000
        pla
        ; Load tools
        pea ^ToolTable
        pea ToolTable
        ldx #$0E01              ; LoadTools
        jsl $E10000
        MEND

;-----------------------------------------------------------
; _AppQuit - Standard application shutdown
;
; INPUT:
;   &userid = application user ID
;
; This macro:
;   1. Shuts down tools in reverse order
;   2. Calls MMShutDown
;   3. Deletes the user ID
;   4. Calls TLShutDown
;-----------------------------------------------------------
        MACRO
&lab    _AppQuit &userid
&lab    ; Shut down tools (reverse order matters)
        ldx #$0316              ; ScrapShutDown
        jsl $E10000
        ldx #$0315              ; DialogShutDown
        jsl $E10000
        ldx #$0310              ; ControlShutDown
        jsl $E10000
        ldx #$030F              ; MenuShutDown
        jsl $E10000
        ldx #$030E              ; WindowShutDown
        jsl $E10000
        ldx #$0306              ; EMShutDown
        jsl $E10000
        ldx #$0304              ; QDShutDown
        jsl $E10000
        ldx #$0303              ; MTShutDown
        jsl $E10000
        ldx #$0302              ; MMShutDown
        jsl $E10000
        ; Delete user ID
        pea &userid
        ldx #$1D03              ; DeleteID
        jsl $E10000
        ; TLShutDown
        ldx #$0301              ; TLShutDown
        jsl $E10000
        MEND

;-----------------------------------------------------------
; _QDSetup - QuickDraw startup sequence
;
; INPUT:
;   &dpspace = direct page address (2 pages needed)
;   &scrmode = screen mode ($80 = 320 mode, $00 = 640 mode)
;   &dpwidth = direct page width (usually 2)
;   &userid = user ID
;
; Starts QuickDraw with standard parameters.
;-----------------------------------------------------------
        MACRO
&lab    _QDSetup &dpspace,&scrmode,&dpwidth,&userid
&lab    pea ^&dpspace
        pea &dpspace
        pea &scrmode            ; Screen mode
        pea &dpwidth            ; Direct page width
        pea &userid             ; User ID
        ldx #$0204              ; QDStartUp
        jsl $E10000
        MEND

;-----------------------------------------------------------
; _EMSetup - Event Manager startup
;
; INPUT:
;   &evtqueue = event queue size (0 for default)
;   &evtrec = event record address
;   &userid = user ID
;   &dpspace = direct page space
;-----------------------------------------------------------
        MACRO
&lab    _EMSetup &evtqueue,&evtrec,&userid,&dpspace
&lab    pea &evtqueue           ; Queue size
        pea &evtrec             ; Event record
        pea 0                   ; Queue handle (0=allocate)
        pea &userid             ; User ID
        pea ^&dpspace
        pea &dpspace
        ldx #$0206              ; EMStartUp
        jsl $E10000
        MEND

;-----------------------------------------------------------
; _WMSetup - Window Manager startup
;
; INPUT:
;   &userid = user ID
;-----------------------------------------------------------
        MACRO
&lab    _WMSetup &userid
&lab    pea &userid
        ldx #$020E              ; WindStartUp
        jsl $E10000
        MEND

;-----------------------------------------------------------
; _MenuSetup - Menu Manager startup
;
; INPUT:
;   &userid = user ID
;-----------------------------------------------------------
        MACRO
&lab    _MenuSetup &userid
&lab    pea &userid
        ldx #$020F              ; MenuStartUp
        jsl $E10000
        MEND

;-----------------------------------------------------------
; _CtlSetup - Control Manager startup
;
; INPUT:
;   &userid = user ID
;   &dpspace = direct page space
;-----------------------------------------------------------
        MACRO
&lab    _CtlSetup &userid,&dpspace
&lab    pea ^&dpspace
        pea &dpspace
        pea &userid
        ldx #$0210              ; CtlStartUp
        jsl $E10000
        MEND

;-----------------------------------------------------------
; EVENT LOOP HELPERS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _GetNextEvent - Get next event from queue
;
; INPUT:
;   &mask = event mask
;   &rec = pointer to event record
;
; OUTPUT:
;   A = true if event retrieved
;-----------------------------------------------------------
        MACRO
&lab    _GetNextEvent &mask,&rec
&lab    pha
        pea ^&rec
        pea &rec
        pea &mask
        ldx #$0A06
        jsl $E10000
        MEND

;-----------------------------------------------------------
; _WaitNextEvent - Wait for next event
;
; INPUT:
;   &mask = event mask
;   &rec = pointer to event record
;   &sleep = sleep ticks
;   &cursor = cursor region (or 0)
;
; OUTPUT:
;   A = true if event retrieved
;-----------------------------------------------------------
        MACRO
&lab    _WaitNextEvent &mask,&rec,&sleep,&cursor
&lab    pha
        pea ^&cursor
        pea &cursor
        pea ^&sleep
        pea &sleep
        pea ^&rec
        pea &rec
        pea &mask
        ldx #$1706
        jsl $E10000
        MEND

;-----------------------------------------------------------
; Event Mask Constants
;-----------------------------------------------------------

mDownMask       equ $0002       ; Mouse down event
mUpMask         equ $0004       ; Mouse up event
keyDownMask     equ $0008       ; Key down event
keyUpMask       equ $0010       ; Key up event
autoKeyMask     equ $0020       ; Auto-key event
updateMask      equ $0040       ; Update event
diskMask        equ $0080       ; Disk inserted event
activMask       equ $0100       ; Activate event
highMask        equ $0200       ; High-level events
osMask          equ $8000       ; OS events

everyEvent      equ $FFFF       ; All events

;-----------------------------------------------------------
; Event Types
;-----------------------------------------------------------

nullEvt         equ $0000       ; Null event
mouseDownEvt    equ $0001       ; Mouse button down
mouseUpEvt      equ $0002       ; Mouse button up
keyDownEvt      equ $0003       ; Key pressed
keyUpEvt        equ $0004       ; Key released
autoKeyEvt      equ $0005       ; Auto-repeat key
updateEvt       equ $0006       ; Window needs update
diskEvt         equ $0007       ; Disk inserted
activateEvt     equ $0008       ; Window activate/deactivate
osEvt           equ $000F       ; MultiFinder event

;-----------------------------------------------------------
; _TaskMaster - Call TaskMaster for event handling
;
; INPUT:
;   &mask = event mask
;   &rec = pointer to task record
;
; OUTPUT:
;   A = task code
;-----------------------------------------------------------
        MACRO
&lab    _TaskMaster &mask,&rec
&lab    pha
        pea ^&rec
        pea &rec
        pea &mask
        ldx #$1D06
        jsl $E10000
        MEND

;-----------------------------------------------------------
; TaskMaster Codes
;-----------------------------------------------------------

wNoHit          equ $0000       ; No hit
wInDesk         equ $0001       ; In desktop
wInMenuBar      equ $0002       ; In menu bar
wClickCalled    equ $0003       ; Click in window called
wInContent      equ $0004       ; In content region
wInDrag         equ $0005       ; In drag region
wInGrow         equ $0006       ; In grow region
wInGoAway       equ $0007       ; In close box
wInZoom         equ $0008       ; In zoom box
wInInfo         equ $0009       ; In info bar
wInSpecial      equ $000A       ; Special region
wInDeskItem     equ $000B       ; Desk item
wInFrame        equ $000C       ; In frame
wInactMenu      equ $000D       ; Inactive menu hit
wClosedNDA      equ $000E       ; NDA closed
wCalledSysEdit  equ $000F       ; SysEdit called
wTrackZoom      equ $0010       ; Track zoom
wHitFrame       equ $0011       ; Hit frame
wInControl      equ $0012       ; In control
wInControlMenu  equ $0013       ; In control menu

keyDownTask     equ $0100       ; Key down task
updateTask      equ $0200       ; Update task
activateTask    equ $0400       ; Activate task


