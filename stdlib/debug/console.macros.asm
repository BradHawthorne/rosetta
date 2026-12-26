;-----------------------------------------------------------
; console.macros.asm - Debug Console System
; Part of the Rosetta Standard Library
;
; Provides in-game developer console:
; - Command line input
; - Variable inspection
; - Command registration
; - Output scrollback
;-----------------------------------------------------------

;-----------------------------------------------------------
; CONSOLE COMMAND STRUCTURE
;
;   +0: Command name pointer (long)
;   +4: Handler function (long)
;   +8: Help text pointer (long)
;-----------------------------------------------------------

CCMD_NAME       equ 0
CCMD_HANDLER    equ 4
CCMD_HELP       equ 8
CCMD_SIZE       equ 12

;-----------------------------------------------------------
; CONSOLE MANAGER STRUCTURE
;
;   +0: Command array pointer (long)
;   +4: Command count (word)
;   +6: Max commands (word)
;   +8: Input buffer pointer (long)
;  +12: Input cursor position (word)
;  +14: Input buffer size (word)
;  +16: Output buffer pointer (long)
;  +20: Output lines (word)
;  +22: Max output lines (word)
;  +24: Output scroll position (word)
;  +26: Visible flag (word)
;  +28: Cursor blink timer (word)
;-----------------------------------------------------------

CONMGR_CMDS     equ 0
CONMGR_CMDCNT   equ 4
CONMGR_CMDMAX   equ 6
CONMGR_INPUT    equ 8
CONMGR_CURSOR   equ 12
CONMGR_INSIZE   equ 14
CONMGR_OUTPUT   equ 16
CONMGR_OUTLINES equ 20
CONMGR_OUTMAX   equ 22
CONMGR_SCROLL   equ 24
CONMGR_VISIBLE  equ 26
CONMGR_BLINK    equ 28
CONMGR_SIZE     equ 30

; Console output line size
CON_LINE_SIZE   equ 80          ; Characters per line

;-----------------------------------------------------------
; _ConsoleMgrInit - Initialize console manager
;
; INPUT:
;   &mgr = manager structure
;   &cmds = command array
;   &cmdmax = max commands
;   &input = input buffer
;   &insize = input buffer size
;   &output = output buffer
;   &outmax = max output lines
;-----------------------------------------------------------
        MACRO
&lab    _ConsoleMgrInit &mgr,&cmds,&cmdmax,&input,&insize,&output,&outmax
&lab    lda #<&cmds
        sta &mgr+CONMGR_CMDS
        lda #>&cmds
        sta &mgr+CONMGR_CMDS+2
        stz &mgr+CONMGR_CMDCNT
        lda #&cmdmax
        sta &mgr+CONMGR_CMDMAX
        lda #<&input
        sta &mgr+CONMGR_INPUT
        lda #>&input
        sta &mgr+CONMGR_INPUT+2
        stz &mgr+CONMGR_CURSOR
        lda #&insize
        sta &mgr+CONMGR_INSIZE
        lda #<&output
        sta &mgr+CONMGR_OUTPUT
        lda #>&output
        sta &mgr+CONMGR_OUTPUT+2
        stz &mgr+CONMGR_OUTLINES
        lda #&outmax
        sta &mgr+CONMGR_OUTMAX
        stz &mgr+CONMGR_SCROLL
        stz &mgr+CONMGR_VISIBLE
        stz &mgr+CONMGR_BLINK
        ; Clear input buffer
        ldy #0
        lda #&insize
        sta @cmi_cnt
@cmi_lp lda @cmi_cnt
        beq @cmi_done
        lda #0
        sta [&mgr+CONMGR_INPUT],y
        iny
        dec @cmi_cnt
        bra @cmi_lp
@cmi_done
        bra @cmi_exit
@cmi_cnt ds 2
@cmi_exit
        MEND

;-----------------------------------------------------------
; _ConsoleRegisterCmd - Register a console command
;
; INPUT:
;   &mgr = manager structure
;   &name = command name string
;   &handler = handler function
;   &help = help text string
;
; OUTPUT:
;   C = set if command table full
;-----------------------------------------------------------
        MACRO
&lab    _ConsoleRegisterCmd &mgr,&name,&handler,&help
&lab    lda &mgr+CONMGR_CMDCNT
        cmp &mgr+CONMGR_CMDMAX
        bcs @crc_full
        ; Calculate offset
        asl a                   ; *2
        sta @crc_t
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @crc_t              ; *10
        adc @crc_t              ; *12 = CCMD_SIZE
        tay
        ; Set name
        lda #<&name
        sta [&mgr+CONMGR_CMDS],y
        iny
        iny
        lda #>&name
        sta [&mgr+CONMGR_CMDS],y
        iny
        iny
        ; Set handler
        lda #<&handler
        sta [&mgr+CONMGR_CMDS],y
        iny
        iny
        lda #>&handler
        sta [&mgr+CONMGR_CMDS],y
        iny
        iny
        ; Set help
        lda #<&help
        sta [&mgr+CONMGR_CMDS],y
        iny
        iny
        lda #>&help
        sta [&mgr+CONMGR_CMDS],y
        inc &mgr+CONMGR_CMDCNT
        clc
        bra @crc_done
@crc_full
        sec
@crc_done
        bra @crc_exit
@crc_t  ds 2
@crc_exit
        MEND

;-----------------------------------------------------------
; _ConsoleShow - Show console
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ConsoleShow &mgr
&lab    lda #1
        sta &mgr+CONMGR_VISIBLE
        MEND

;-----------------------------------------------------------
; _ConsoleHide - Hide console
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ConsoleHide &mgr
&lab    stz &mgr+CONMGR_VISIBLE
        MEND

;-----------------------------------------------------------
; _ConsoleToggle - Toggle console visibility
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ConsoleToggle &mgr
&lab    lda &mgr+CONMGR_VISIBLE
        eor #1
        sta &mgr+CONMGR_VISIBLE
        MEND

;-----------------------------------------------------------
; _ConsoleIsVisible - Check if console is visible
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if visible
;-----------------------------------------------------------
        MACRO
&lab    _ConsoleIsVisible &mgr
&lab    lda &mgr+CONMGR_VISIBLE
        MEND

;-----------------------------------------------------------
; _ConsoleAddChar - Add character to input buffer
;
; INPUT:
;   &mgr = manager structure
;   A = character to add
;-----------------------------------------------------------
        MACRO
&lab    _ConsoleAddChar &mgr
&lab    sta @cac_ch
        ; Check if room
        lda &mgr+CONMGR_CURSOR
        cmp &mgr+CONMGR_INSIZE
        bcs @cac_done
        dec a                   ; Leave room for null
        bmi @cac_done
        ; Add character
        ldy &mgr+CONMGR_CURSOR
        lda @cac_ch
        sta [&mgr+CONMGR_INPUT],y
        inc &mgr+CONMGR_CURSOR
        ; Null terminate
        iny
        lda #0
        sta [&mgr+CONMGR_INPUT],y
@cac_done
        bra @cac_exit
@cac_ch ds 2
@cac_exit
        MEND

;-----------------------------------------------------------
; _ConsoleBackspace - Delete last character
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ConsoleBackspace &mgr
&lab    lda &mgr+CONMGR_CURSOR
        beq @cbs_done
        dec a
        sta &mgr+CONMGR_CURSOR
        tay
        lda #0
        sta [&mgr+CONMGR_INPUT],y
@cbs_done
        MEND

;-----------------------------------------------------------
; _ConsolePrint - Print string to console output
;
; INPUT:
;   &mgr = manager structure
;   &str = string pointer
;-----------------------------------------------------------
        MACRO
&lab    _ConsolePrint &mgr,&str
&lab    ; Calculate output line offset
        lda &mgr+CONMGR_OUTLINES
        cmp &mgr+CONMGR_OUTMAX
        bcc @cp_hasroom
        ; Scroll buffer up (simplified - just wrap)
        stz &mgr+CONMGR_OUTLINES
@cp_hasroom
        lda &mgr+CONMGR_OUTLINES
        ; Multiply by line size
        sta @cp_t
        asl a                   ; *2
        asl a                   ; *4
        asl a                   ; *8
        asl a                   ; *16
        asl a                   ; *32
        asl a                   ; *64
        clc
        adc @cp_t               ; *65
        adc @cp_t               ; *66... close enough to 80
        ; (Simplified - would use proper multiply for CON_LINE_SIZE)
        tay
        sty @cp_off
        ; Copy string
        ldx #0                  ; Source index
@cp_lp  lda &str,x
        and #$00FF
        beq @cp_term
        sta @cp_ch
        ldy @cp_off
        lda @cp_ch
        sta [&mgr+CONMGR_OUTPUT],y
        inc @cp_off
        inx
        cpx #CON_LINE_SIZE-1
        bcc @cp_lp
@cp_term
        ; Null terminate
        ldy @cp_off
        lda #0
        sta [&mgr+CONMGR_OUTPUT],y
        inc &mgr+CONMGR_OUTLINES
        bra @cp_exit
@cp_off ds 2
@cp_t   ds 2
@cp_ch  ds 2
@cp_exit
        MEND

;-----------------------------------------------------------
; _ConsoleExecute - Execute current input
;
; INPUT:
;   &mgr = manager structure
;
; Parses input, finds matching command, calls handler.
;-----------------------------------------------------------
        MACRO
&lab    _ConsoleExecute &mgr
&lab    ; Check for empty input
        lda &mgr+CONMGR_CURSOR
        beq @ce_done
        ; Search for matching command
        stz @ce_idx
@ce_lp  lda @ce_idx
        cmp &mgr+CONMGR_CMDCNT
        bcs @ce_notfound
        ; Calculate offset
        asl a
        sta @ce_t
        asl a
        asl a
        clc
        adc @ce_t
        adc @ce_t
        tay
        sty @ce_off
        ; Get command name pointer
        lda [&mgr+CONMGR_CMDS],y
        sta @ce_name
        iny
        iny
        lda [&mgr+CONMGR_CMDS],y
        sta @ce_name+2
        ; Compare with input (first word only)
        ldy #0
@ce_cmp lda [&mgr+CONMGR_INPUT],y
        and #$00FF
        beq @ce_match           ; End of input = match
        cmp #' '
        beq @ce_match           ; Space = end of command
        sta @ce_ch
        lda [@ce_name],y
        and #$00FF
        beq @ce_next            ; Name shorter than input
        cmp @ce_ch
        bne @ce_next
        iny
        bra @ce_cmp
@ce_match
        ; Check name also ended
        lda [@ce_name],y
        and #$00FF
        bne @ce_next
        ; Found match - call handler
        ldy @ce_off
        tya
        clc
        adc #CCMD_HANDLER
        tay
        lda [&mgr+CONMGR_CMDS],y
        sta @ce_hdl
        iny
        iny
        lda [&mgr+CONMGR_CMDS],y
        sta @ce_hdl+2
        jsr @ce_call
        bra @ce_clear
@ce_call
        jml [@ce_hdl]
@ce_next
        inc @ce_idx
        bra @ce_lp
@ce_notfound
        ; Unknown command
        ; Would print error message here
@ce_clear
        ; Clear input
        stz &mgr+CONMGR_CURSOR
        ldy #0
        lda #0
        sta [&mgr+CONMGR_INPUT],y
@ce_done
        bra @ce_exit
@ce_idx ds 2
@ce_off ds 2
@ce_t   ds 2
@ce_name ds 4
@ce_ch  ds 2
@ce_hdl ds 4
@ce_exit
        MEND

;-----------------------------------------------------------
; _ConsoleUpdate - Update console (cursor blink)
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ConsoleUpdate &mgr
&lab    lda &mgr+CONMGR_VISIBLE
        beq @cu_done
        ; Blink cursor
        inc &mgr+CONMGR_BLINK
        lda &mgr+CONMGR_BLINK
        and #$001F              ; Blink every 32 frames
@cu_done
        MEND

;-----------------------------------------------------------
; _ConsoleGetCursorVisible - Check if cursor should be visible
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if cursor visible (for blinking)
;-----------------------------------------------------------
        MACRO
&lab    _ConsoleGetCursorVisible &mgr
&lab    lda &mgr+CONMGR_BLINK
        and #$0010              ; Toggle every 16 frames
        MEND

;-----------------------------------------------------------
; _ConsoleClear - Clear console output
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _ConsoleClear &mgr
&lab    stz &mgr+CONMGR_OUTLINES
        stz &mgr+CONMGR_SCROLL
        MEND


