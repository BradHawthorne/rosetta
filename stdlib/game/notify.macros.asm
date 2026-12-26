;-----------------------------------------------------------
; notify.macros.asm - Notification and Popup System
; Part of the Rosetta Standard Library
;
; Provides on-screen notifications:
; - Toast messages
; - Achievement popups
; - Warning/error displays
; - Queued notifications
;-----------------------------------------------------------

;-----------------------------------------------------------
; NOTIFICATION STRUCTURE
;
;   +0: Text ID (word)
;   +2: Icon ID (word, $FFFF=none)
;   +4: Duration (word, frames)
;   +6: Type (word)
;   +8: Color (word)
;  +10: Flags (word)
;-----------------------------------------------------------

NOTIF_TEXT      equ 0
NOTIF_ICON      equ 2
NOTIF_DURATION  equ 4
NOTIF_TYPE      equ 6
NOTIF_COLOR     equ 8
NOTIF_FLAGS     equ 10
NOTIF_SIZE      equ 12

; Notification types
NTYPE_INFO      equ 0           ; Information
NTYPE_SUCCESS   equ 1           ; Success/achievement
NTYPE_WARNING   equ 2           ; Warning
NTYPE_ERROR     equ 3           ; Error
NTYPE_PICKUP    equ 4           ; Item pickup
NTYPE_QUEST     equ 5           ; Quest update
NTYPE_CUSTOM    equ 6           ; Custom

; Notification flags
NOTIFF_ACTIVE   equ $0001
NOTIFF_FADEIN   equ $0002       ; Currently fading in
NOTIFF_FADEOUT  equ $0004       ; Currently fading out
NOTIFF_SOUND    equ $0008       ; Play sound on show

; Default durations
NOTIF_SHORT     equ 90          ; 1.5 seconds
NOTIF_MEDIUM    equ 180         ; 3 seconds
NOTIF_LONG      equ 300         ; 5 seconds

;-----------------------------------------------------------
; NOTIFICATION MANAGER STRUCTURE
;
;   +0: Queue array pointer (long)
;   +4: Queue size (word)
;   +6: Queue head (word)
;   +8: Queue tail (word)
;  +10: Current notification (NOTIF_SIZE bytes inline)
;  +22: Current timer (word)
;  +24: Fade timer (word)
;  +26: Fade speed (word)
;  +28: Y position (word)
;  +30: Target Y (word)
;  +32: Show callback (long)
;  +36: Hide callback (long)
;-----------------------------------------------------------

NMGR_QUEUE      equ 0
NMGR_QSIZE      equ 4
NMGR_HEAD       equ 6
NMGR_TAIL       equ 8
NMGR_CURRENT    equ 10          ; Inline notification
NMGR_TIMER      equ 22
NMGR_FADE       equ 24
NMGR_FADESPEED  equ 26
NMGR_YPOS       equ 28
NMGR_TARGETY    equ 30
NMGR_SHOWCB     equ 32
NMGR_HIDECB     equ 36
NMGR_SIZE       equ 40

;-----------------------------------------------------------
; _NotifyMgrInit - Initialize notification manager
;
; INPUT:
;   &mgr = manager structure
;   &queue = notification queue buffer
;   &size = queue size
;-----------------------------------------------------------
        MACRO
&lab    _NotifyMgrInit &mgr,&queue,&size
&lab    lda #<&queue
        sta &mgr+NMGR_QUEUE
        lda #>&queue
        sta &mgr+NMGR_QUEUE+2
        lda #&size
        sta &mgr+NMGR_QSIZE
        stz &mgr+NMGR_HEAD
        stz &mgr+NMGR_TAIL
        stz &mgr+NMGR_CURRENT+NOTIF_FLAGS
        stz &mgr+NMGR_TIMER
        stz &mgr+NMGR_FADE
        lda #8                  ; Default fade speed
        sta &mgr+NMGR_FADESPEED
        lda #$FFFF              ; Off screen
        sta &mgr+NMGR_YPOS
        sta &mgr+NMGR_TARGETY
        stz &mgr+NMGR_SHOWCB
        stz &mgr+NMGR_SHOWCB+2
        stz &mgr+NMGR_HIDECB
        stz &mgr+NMGR_HIDECB+2
        MEND

;-----------------------------------------------------------
; _NotifySetCallbacks - Set show/hide callbacks
;
; INPUT:
;   &mgr = manager structure
;   &showcb = show callback (A=type, X=text ID)
;   &hidecb = hide callback
;-----------------------------------------------------------
        MACRO
&lab    _NotifySetCallbacks &mgr,&showcb,&hidecb
&lab    lda #<&showcb
        sta &mgr+NMGR_SHOWCB
        lda #>&showcb
        sta &mgr+NMGR_SHOWCB+2
        lda #<&hidecb
        sta &mgr+NMGR_HIDECB
        lda #>&hidecb
        sta &mgr+NMGR_HIDECB+2
        MEND

;-----------------------------------------------------------
; _NotifyShow - Queue a notification
;
; INPUT:
;   &mgr = manager structure
;   A = text ID
;   X = type (NTYPE_*)
;   Y = duration (frames, or use NOTIF_SHORT/MEDIUM/LONG)
;
; OUTPUT:
;   C = set if queue full
;-----------------------------------------------------------
        MACRO
&lab    _NotifyShow &mgr
&lab    sta @ns_text
        stx @ns_type
        sty @ns_dur
        ; Check queue space
        lda &mgr+NMGR_TAIL
        inc a
        cmp &mgr+NMGR_QSIZE
        bcc @ns_nowrap
        lda #0
@ns_nowrap
        cmp &mgr+NMGR_HEAD
        beq @ns_full
        ; Calculate queue offset
        lda &mgr+NMGR_TAIL
        asl a                   ; *2
        sta @ns_t
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @ns_t               ; *10
        adc @ns_t               ; *12 = NOTIF_SIZE
        tay
        ; Store notification
        lda @ns_text
        sta [&mgr+NMGR_QUEUE],y
        iny
        iny
        lda #$FFFF              ; No icon
        sta [&mgr+NMGR_QUEUE],y
        iny
        iny
        lda @ns_dur
        sta [&mgr+NMGR_QUEUE],y
        iny
        iny
        lda @ns_type
        sta [&mgr+NMGR_QUEUE],y
        iny
        iny
        ; Set color based on type
        lda @ns_type
        cmp #NTYPE_SUCCESS
        beq @ns_green
        cmp #NTYPE_WARNING
        beq @ns_yellow
        cmp #NTYPE_ERROR
        beq @ns_red
        lda #$0F                ; White (info)
        bra @ns_setcol
@ns_green
        lda #$0C                ; Green
        bra @ns_setcol
@ns_yellow
        lda #$0E                ; Yellow
        bra @ns_setcol
@ns_red
        lda #$01                ; Red
@ns_setcol
        sta [&mgr+NMGR_QUEUE],y
        iny
        iny
        lda #NOTIFF_SOUND
        sta [&mgr+NMGR_QUEUE],y
        ; Advance tail
        lda &mgr+NMGR_TAIL
        inc a
        cmp &mgr+NMGR_QSIZE
        bcc @ns_nowrap2
        lda #0
@ns_nowrap2
        sta &mgr+NMGR_TAIL
        clc
        bra @ns_done
@ns_full
        sec
@ns_done
        bra @ns_exit
@ns_text ds 2
@ns_type ds 2
@ns_dur ds 2
@ns_t   ds 2
@ns_exit
        MEND

;-----------------------------------------------------------
; _NotifyUpdate - Update notification display
;
; INPUT:
;   &mgr = manager structure
;
; Call once per frame. Shows queued notifications.
;-----------------------------------------------------------
        MACRO
&lab    _NotifyUpdate &mgr
&lab    ; Check if currently showing
        lda &mgr+NMGR_CURRENT+NOTIF_FLAGS
        and #NOTIFF_ACTIVE
        bne @nu_active
        ; Try to dequeue next
        lda &mgr+NMGR_HEAD
        cmp &mgr+NMGR_TAIL
        beq @nu_done            ; Queue empty
        ; Dequeue
        asl a
        sta @nu_t
        asl a
        asl a
        clc
        adc @nu_t
        adc @nu_t
        tay
        ; Copy to current
        lda [&mgr+NMGR_QUEUE],y
        sta &mgr+NMGR_CURRENT+NOTIF_TEXT
        iny
        iny
        lda [&mgr+NMGR_QUEUE],y
        sta &mgr+NMGR_CURRENT+NOTIF_ICON
        iny
        iny
        lda [&mgr+NMGR_QUEUE],y
        sta &mgr+NMGR_CURRENT+NOTIF_DURATION
        sta &mgr+NMGR_TIMER
        iny
        iny
        lda [&mgr+NMGR_QUEUE],y
        sta &mgr+NMGR_CURRENT+NOTIF_TYPE
        iny
        iny
        lda [&mgr+NMGR_QUEUE],y
        sta &mgr+NMGR_CURRENT+NOTIF_COLOR
        iny
        iny
        lda [&mgr+NMGR_QUEUE],y
        ora #NOTIFF_ACTIVE+NOTIFF_FADEIN
        sta &mgr+NMGR_CURRENT+NOTIF_FLAGS
        ; Advance head
        lda &mgr+NMGR_HEAD
        inc a
        cmp &mgr+NMGR_QSIZE
        bcc @nu_nowrap
        lda #0
@nu_nowrap
        sta &mgr+NMGR_HEAD
        ; Start fade in
        lda #0
        sta &mgr+NMGR_FADE
        ; Call show callback
        lda &mgr+NMGR_SHOWCB+2
        ora &mgr+NMGR_SHOWCB
        beq @nu_done
        ldx &mgr+NMGR_CURRENT+NOTIF_TEXT
        lda &mgr+NMGR_CURRENT+NOTIF_TYPE
        jsr @nu_scall
        bra @nu_done
@nu_scall
        jml [&mgr+NMGR_SHOWCB]
@nu_active
        ; Update fade
        lda &mgr+NMGR_CURRENT+NOTIF_FLAGS
        and #NOTIFF_FADEIN
        beq @nu_chkout
        ; Fading in
        lda &mgr+NMGR_FADE
        clc
        adc &mgr+NMGR_FADESPEED
        cmp #256
        bcc @nu_fadein
        lda #256
        ; Fade in complete
        sta &mgr+NMGR_FADE
        lda &mgr+NMGR_CURRENT+NOTIF_FLAGS
        and #$FFFF-NOTIFF_FADEIN
        sta &mgr+NMGR_CURRENT+NOTIF_FLAGS
        bra @nu_timer
@nu_fadein
        sta &mgr+NMGR_FADE
        bra @nu_done
@nu_chkout
        lda &mgr+NMGR_CURRENT+NOTIF_FLAGS
        and #NOTIFF_FADEOUT
        beq @nu_timer
        ; Fading out
        lda &mgr+NMGR_FADE
        sec
        sbc &mgr+NMGR_FADESPEED
        bcs @nu_fadeout
        ; Fade out complete
        lda #0
        sta &mgr+NMGR_FADE
        lda &mgr+NMGR_CURRENT+NOTIF_FLAGS
        and #$FFFF-NOTIFF_ACTIVE-NOTIFF_FADEOUT
        sta &mgr+NMGR_CURRENT+NOTIF_FLAGS
        ; Call hide callback
        lda &mgr+NMGR_HIDECB+2
        ora &mgr+NMGR_HIDECB
        beq @nu_done
        jsr @nu_hcall
        bra @nu_done
@nu_hcall
        jml [&mgr+NMGR_HIDECB]
@nu_fadeout
        sta &mgr+NMGR_FADE
        bra @nu_done
@nu_timer
        ; Update timer
        lda &mgr+NMGR_TIMER
        beq @nu_done
        dec a
        sta &mgr+NMGR_TIMER
        bne @nu_done
        ; Timer expired - start fade out
        lda &mgr+NMGR_CURRENT+NOTIF_FLAGS
        ora #NOTIFF_FADEOUT
        sta &mgr+NMGR_CURRENT+NOTIF_FLAGS
@nu_done
        bra @nu_exit
@nu_t   ds 2
@nu_exit
        MEND

;-----------------------------------------------------------
; _NotifyIsShowing - Check if notification is showing
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   Z = clear if showing
;-----------------------------------------------------------
        MACRO
&lab    _NotifyIsShowing &mgr
&lab    lda &mgr+NMGR_CURRENT+NOTIF_FLAGS
        and #NOTIFF_ACTIVE
        MEND

;-----------------------------------------------------------
; _NotifyGetCurrent - Get current notification info
;
; INPUT:
;   &mgr = manager structure
;
; OUTPUT:
;   A = text ID ($FFFF if none)
;   X = type
;   Y = fade (0-255)
;-----------------------------------------------------------
        MACRO
&lab    _NotifyGetCurrent &mgr
&lab    lda &mgr+NMGR_CURRENT+NOTIF_FLAGS
        and #NOTIFF_ACTIVE
        beq @ngc_none
        ldy &mgr+NMGR_FADE
        ldx &mgr+NMGR_CURRENT+NOTIF_TYPE
        lda &mgr+NMGR_CURRENT+NOTIF_TEXT
        bra @ngc_done
@ngc_none
        lda #$FFFF
        ldx #0
        ldy #0
@ngc_done
        MEND

;-----------------------------------------------------------
; _NotifyDismiss - Dismiss current notification early
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _NotifyDismiss &mgr
&lab    lda &mgr+NMGR_CURRENT+NOTIF_FLAGS
        and #NOTIFF_ACTIVE
        beq @nd_done
        ; Start fade out immediately
        lda &mgr+NMGR_CURRENT+NOTIF_FLAGS
        ora #NOTIFF_FADEOUT
        and #$FFFF-NOTIFF_FADEIN
        sta &mgr+NMGR_CURRENT+NOTIF_FLAGS
        stz &mgr+NMGR_TIMER
@nd_done
        MEND

;-----------------------------------------------------------
; _NotifyClearQueue - Clear all queued notifications
;
; INPUT:
;   &mgr = manager structure
;-----------------------------------------------------------
        MACRO
&lab    _NotifyClearQueue &mgr
&lab    lda &mgr+NMGR_HEAD
        sta &mgr+NMGR_TAIL      ; Empty queue
        MEND

;-----------------------------------------------------------
; _NotifyShowImmediate - Show notification immediately
;
; INPUT:
;   &mgr = manager structure
;   A = text ID
;   X = type
;   Y = duration
;
; Skips queue and shows immediately (dismisses current).
;-----------------------------------------------------------
        MACRO
&lab    _NotifyShowImmediate &mgr
&lab    sta @nsi_text
        stx @nsi_type
        sty @nsi_dur
        ; Dismiss current
        _NotifyDismiss &mgr
        ; Clear active so update will pick up queue
        lda &mgr+NMGR_CURRENT+NOTIF_FLAGS
        and #$FFFF-NOTIFF_ACTIVE
        sta &mgr+NMGR_CURRENT+NOTIF_FLAGS
        ; Queue it
        ldy @nsi_dur
        ldx @nsi_type
        lda @nsi_text
        _NotifyShow &mgr
        bra @nsi_exit
@nsi_text ds 2
@nsi_type ds 2
@nsi_dur ds 2
@nsi_exit
        MEND


