;-----------------------------------------------------------
; msgbus.macros.asm - Message Bus System
; Part of the Rosetta Standard Library
;
; Provides event-driven communication:
; - Publish/subscribe pattern
; - Message queuing
; - Typed messages
; - Multiple subscribers per topic
;-----------------------------------------------------------

;-----------------------------------------------------------
; MESSAGE STRUCTURE
;
;   +0: Topic (word)
;   +2: Sender (word, entity/system ID)
;   +4: Data1 (word)
;   +6: Data2 (word)
;   +8: Flags (word)
;-----------------------------------------------------------

MSG_TOPIC       equ 0
MSG_SENDER      equ 2
MSG_DATA1       equ 4
MSG_DATA2       equ 6
MSG_FLAGS       equ 8
MSG_SIZE        equ 10

; Message flags
MSGF_PENDING    equ $0001
MSGF_IMMEDIATE  equ $0002       ; Process immediately
MSGF_BROADCAST  equ $0004       ; Send to all subscribers

;-----------------------------------------------------------
; Common topic IDs
;-----------------------------------------------------------

TOPIC_DAMAGE    equ 1
TOPIC_DEATH     equ 2
TOPIC_SPAWN     equ 3
TOPIC_PICKUP    equ 4
TOPIC_TRIGGER   equ 5
TOPIC_SCORE     equ 6
TOPIC_LEVEL     equ 7
TOPIC_PAUSE     equ 8
TOPIC_RESUME    equ 9
TOPIC_GAMEOVER  equ 10
TOPIC_CUSTOM    equ 100         ; User topics start here

;-----------------------------------------------------------
; SUBSCRIPTION STRUCTURE
;
;   +0: Topic (word)
;   +2: Callback (long)
;   +6: Flags (word)
;-----------------------------------------------------------

SUB_TOPIC       equ 0
SUB_CALLBACK    equ 2
SUB_FLAGS       equ 6
SUB_SIZE        equ 8

SUBF_ACTIVE     equ $0001
SUBF_ONCE       equ $0002       ; Unsubscribe after first call

;-----------------------------------------------------------
; MESSAGE BUS STRUCTURE
;
;   +0: Message queue (long)
;   +4: Queue size (word)
;   +6: Queue head (word)
;   +8: Queue tail (word)
;  +10: Subscriptions (long)
;  +14: Max subs (word)
;  +16: Sub count (word)
;  +18: Flags (word)
;-----------------------------------------------------------

MBUS_QUEUE      equ 0
MBUS_QSIZE      equ 4
MBUS_HEAD       equ 6
MBUS_TAIL       equ 8
MBUS_SUBS       equ 10
MBUS_MAXSUBS    equ 14
MBUS_SUBCOUNT   equ 16
MBUS_FLAGS      equ 18
MBUS_SIZE       equ 20

MBUSF_ACTIVE    equ $0001

;-----------------------------------------------------------
; _MsgBusInit - Initialize message bus
;
; INPUT:
;   &bus = bus structure
;   &queue = message queue array
;   &qsize = queue size
;   &subs = subscription array
;   &maxsubs = max subscriptions
;-----------------------------------------------------------
        MACRO
&lab    _MsgBusInit &bus,&queue,&qsize,&subs,&maxsubs
&lab    lda #<&queue
        sta &bus+MBUS_QUEUE
        lda #>&queue
        sta &bus+MBUS_QUEUE+2
        lda #&qsize
        sta &bus+MBUS_QSIZE
        stz &bus+MBUS_HEAD
        stz &bus+MBUS_TAIL
        lda #<&subs
        sta &bus+MBUS_SUBS
        lda #>&subs
        sta &bus+MBUS_SUBS+2
        lda #&maxsubs
        sta &bus+MBUS_MAXSUBS
        stz &bus+MBUS_SUBCOUNT
        lda #MBUSF_ACTIVE
        sta &bus+MBUS_FLAGS
        ; Clear subscriptions
        lda #&maxsubs
        sta @mbi_cnt
        ldy #0
@mbi_loop
        lda #0
        sta [&bus+MBUS_SUBS],y
        tya
        clc
        adc #SUB_SIZE
        tay
        dec @mbi_cnt
        bne @mbi_loop
        bra @mbi_exit
@mbi_cnt ds 2
@mbi_exit
        MEND

;-----------------------------------------------------------
; _MsgBusSubscribe - Subscribe to a topic
;
; INPUT:
;   &bus = bus structure
;   A = topic
;   &callback = callback (A=topic, X=data1, Y=data2)
;
; OUTPUT:
;   A = subscription index ($FFFF if full)
;-----------------------------------------------------------
        MACRO
&lab    _MsgBusSubscribe &bus,&callback
&lab    sta @mbs_topic
        ; Find free slot
        lda &bus+MBUS_MAXSUBS
        sta @mbs_cnt
        ldy #SUB_FLAGS
        stz @mbs_idx
@mbs_find
        lda [&bus+MBUS_SUBS],y
        and #SUBF_ACTIVE
        beq @mbs_found
        tya
        clc
        adc #SUB_SIZE
        tay
        inc @mbs_idx
        dec @mbs_cnt
        bne @mbs_find
        lda #$FFFF
        bra @mbs_done
@mbs_found
        ; Calculate offset
        lda @mbs_idx
        asl a
        asl a
        asl a
        tay
        ; Set subscription
        lda @mbs_topic
        sta [&bus+MBUS_SUBS],y
        iny
        iny
        lda #<&callback
        sta [&bus+MBUS_SUBS],y
        iny
        iny
        lda #>&callback
        sta [&bus+MBUS_SUBS],y
        iny
        iny
        lda #SUBF_ACTIVE
        sta [&bus+MBUS_SUBS],y
        inc &bus+MBUS_SUBCOUNT
        lda @mbs_idx
@mbs_done
        bra @mbs_exit
@mbs_topic ds 2
@mbs_cnt ds 2
@mbs_idx ds 2
@mbs_exit
        MEND

;-----------------------------------------------------------
; _MsgBusUnsubscribe - Unsubscribe
;
; INPUT:
;   &bus = bus structure
;   A = subscription index
;-----------------------------------------------------------
        MACRO
&lab    _MsgBusUnsubscribe &bus
&lab    asl a
        asl a
        asl a
        clc
        adc #SUB_FLAGS
        tay
        lda [&bus+MBUS_SUBS],y
        and #$FFFF-SUBF_ACTIVE
        sta [&bus+MBUS_SUBS],y
        dec &bus+MBUS_SUBCOUNT
        MEND

;-----------------------------------------------------------
; _MsgBusPublish - Publish a message
;
; INPUT:
;   &bus = bus structure
;   A = topic
;   X = data1
;   Y = data2
;-----------------------------------------------------------
        MACRO
&lab    _MsgBusPublish &bus
&lab    sta @mbp_topic
        stx @mbp_d1
        sty @mbp_d2
        ; Add to queue
        lda &bus+MBUS_TAIL
        sta @mbp_idx
        asl a
        sta @mbp_off
        asl a
        asl a
        clc
        adc @mbp_off            ; *10
        tay
        lda @mbp_topic
        sta [&bus+MBUS_QUEUE],y
        iny
        iny
        lda #0                  ; Sender
        sta [&bus+MBUS_QUEUE],y
        iny
        iny
        lda @mbp_d1
        sta [&bus+MBUS_QUEUE],y
        iny
        iny
        lda @mbp_d2
        sta [&bus+MBUS_QUEUE],y
        iny
        iny
        lda #MSGF_PENDING
        sta [&bus+MBUS_QUEUE],y
        ; Advance tail
        lda &bus+MBUS_TAIL
        inc a
        cmp &bus+MBUS_QSIZE
        bcc @mbp_settail
        lda #0
@mbp_settail
        sta &bus+MBUS_TAIL
        bra @mbp_exit
@mbp_topic ds 2
@mbp_d1 ds 2
@mbp_d2 ds 2
@mbp_idx ds 2
@mbp_off ds 2
@mbp_exit
        MEND

;-----------------------------------------------------------
; _MsgBusDispatch - Dispatch pending messages
;
; INPUT:
;   &bus = bus structure
;
; Call once per frame.
;-----------------------------------------------------------
        MACRO
&lab    _MsgBusDispatch &bus
&lab    ; Process all pending messages
@mbd_loop
        lda &bus+MBUS_HEAD
        cmp &bus+MBUS_TAIL
        beq @mbd_done
        ; Get message
        asl a
        sta @mbd_off
        asl a
        asl a
        clc
        adc @mbd_off
        tay
        lda [&bus+MBUS_QUEUE],y
        sta @mbd_topic
        iny
        iny
        iny
        iny
        lda [&bus+MBUS_QUEUE],y
        sta @mbd_d1
        iny
        iny
        lda [&bus+MBUS_QUEUE],y
        sta @mbd_d2
        ; Find subscribers
        lda &bus+MBUS_SUBCOUNT
        beq @mbd_advance
        lda &bus+MBUS_MAXSUBS
        sta @mbd_cnt
        ldy #0
@mbd_findloop
        sty @mbd_suboff
        ; Check active
        tya
        clc
        adc #SUB_FLAGS
        tay
        lda [&bus+MBUS_SUBS],y
        and #SUBF_ACTIVE
        beq @mbd_nextsub
        ; Check topic match
        ldy @mbd_suboff
        lda [&bus+MBUS_SUBS],y
        cmp @mbd_topic
        bne @mbd_nextsub
        ; Get callback
        iny
        iny
        lda [&bus+MBUS_SUBS],y
        sta @mbd_cblo
        iny
        iny
        lda [&bus+MBUS_SUBS],y
        sta @mbd_cbhi
        ; Call subscriber
        ldy @mbd_d2
        ldx @mbd_d1
        lda @mbd_topic
        jsr @mbd_call
        ; Check one-shot
        ldy @mbd_suboff
        tya
        clc
        adc #SUB_FLAGS
        tay
        lda [&bus+MBUS_SUBS],y
        and #SUBF_ONCE
        beq @mbd_nextsub
        ; Remove one-shot
        lda [&bus+MBUS_SUBS],y
        and #$FFFF-SUBF_ACTIVE
        sta [&bus+MBUS_SUBS],y
        dec &bus+MBUS_SUBCOUNT
@mbd_nextsub
        ldy @mbd_suboff
        tya
        clc
        adc #SUB_SIZE
        tay
        dec @mbd_cnt
        bne @mbd_findloop
@mbd_advance
        ; Advance head
        lda &bus+MBUS_HEAD
        inc a
        cmp &bus+MBUS_QSIZE
        bcc @mbd_sethead
        lda #0
@mbd_sethead
        sta &bus+MBUS_HEAD
        bra @mbd_loop
@mbd_done
        bra @mbd_exit
@mbd_call
        jml [@mbd_cblo]
@mbd_exit
        bra @mbd_end
@mbd_off ds 2
@mbd_topic ds 2
@mbd_d1 ds 2
@mbd_d2 ds 2
@mbd_cnt ds 2
@mbd_suboff ds 2
@mbd_cblo ds 2
@mbd_cbhi ds 2
@mbd_end
        MEND

;-----------------------------------------------------------
; _MsgBusPublishImmediate - Publish and dispatch immediately
;
; INPUT:
;   &bus = bus structure
;   A = topic
;   X = data1
;   Y = data2
;-----------------------------------------------------------
        MACRO
&lab    _MsgBusPublishImmediate &bus
&lab    _MsgBusPublish &bus
        _MsgBusDispatch &bus
        MEND

;-----------------------------------------------------------
; _MsgBusClear - Clear all messages
;
; INPUT:
;   &bus = bus structure
;-----------------------------------------------------------
        MACRO
&lab    _MsgBusClear &bus
&lab    stz &bus+MBUS_HEAD
        stz &bus+MBUS_TAIL
        MEND

;-----------------------------------------------------------
; _MsgBusHasPending - Check if messages pending
;
; INPUT:
;   &bus = bus structure
;
; OUTPUT:
;   C = set if pending
;-----------------------------------------------------------
        MACRO
&lab    _MsgBusHasPending &bus
&lab    lda &bus+MBUS_HEAD
        cmp &bus+MBUS_TAIL
        beq @mbhp_no
        sec
        bra @mbhp_done
@mbhp_no clc
@mbhp_done
        MEND




