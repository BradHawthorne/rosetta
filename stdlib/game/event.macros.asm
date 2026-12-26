;-----------------------------------------------------------
; event.macros.asm - Event/Message System
; Part of the Rosetta Standard Library
;
; Provides inter-object communication:
; - Event queue for deferred processing
; - Simple message dispatch
; - Event types and data
;-----------------------------------------------------------

;-----------------------------------------------------------
; EVENT STRUCTURE
;
;   +0: Event type (word)
;   +2: Sender ID (word)
;   +4: Target ID (word, $FFFF = broadcast)
;   +6: Data 1 (word)
;   +8: Data 2 (word)
;-----------------------------------------------------------

EVT_TYPE        equ 0
EVT_SENDER      equ 2
EVT_TARGET      equ 4
EVT_DATA1       equ 6
EVT_DATA2       equ 8
EVT_SIZE        equ 10

; Common event types
EVTTYPE_NONE    equ 0
EVTTYPE_DAMAGE  equ 1
EVTTYPE_HEAL    equ 2
EVTTYPE_PICKUP  equ 3
EVTTYPE_TRIGGER equ 4
EVTTYPE_DEATH   equ 5
EVTTYPE_SPAWN   equ 6
EVTTYPE_CUSTOM  equ 100         ; User-defined start here

;-----------------------------------------------------------
; EVENT QUEUE STRUCTURE
;
;   +0: Queue data pointer (long)
;   +2: Queue capacity (word)
;   +6: Head index (word)
;   +8: Tail index (word)
;  +10: Count (word)
;  +12: Flags (word)
;-----------------------------------------------------------

EVTQ_DATA       equ 0
EVTQ_CAPACITY   equ 4
EVTQ_HEAD       equ 6
EVTQ_TAIL       equ 8
EVTQ_COUNT      equ 10
EVTQ_FLAGS      equ 12
EVTQ_SIZE       equ 14

;-----------------------------------------------------------
; _EventQueueInit - Initialize event queue
;
; INPUT:
;   &queue = queue structure
;   &data = data array pointer
;   &capacity = max events
;-----------------------------------------------------------
        MACRO
&lab    _EventQueueInit &queue,&data,&capacity
&lab    lda #<&data
        sta &queue+EVTQ_DATA
        lda #>&data
        sta &queue+EVTQ_DATA+2
        lda #&capacity
        sta &queue+EVTQ_CAPACITY
        stz &queue+EVTQ_HEAD
        stz &queue+EVTQ_TAIL
        stz &queue+EVTQ_COUNT
        stz &queue+EVTQ_FLAGS
        MEND

;-----------------------------------------------------------
; _EventPost - Post event to queue
;
; INPUT:
;   &queue = queue structure
;   &type = event type
;   &sender = sender ID
;   &target = target ID ($FFFF = broadcast)
;   &data1 = event data 1
;   &data2 = event data 2
;
; OUTPUT:
;   C = set if queue full
;-----------------------------------------------------------
        MACRO
&lab    _EventPost &queue,&type,&sender,&target,&data1,&data2
&lab    ; Check if full
        lda &queue+EVTQ_COUNT
        cmp &queue+EVTQ_CAPACITY
        bcs @ep_full
        ; Calculate tail offset: tail * EVT_SIZE
        lda &queue+EVTQ_TAIL
        asl a                   ; *2
        sta @ep_t
        asl a                   ; *4
        asl a                   ; *8
        clc
        adc @ep_t               ; *10 = EVT_SIZE
        tay
        ; Store event
        lda #&type
        sta [&queue+EVTQ_DATA],y
        iny
        iny
        lda #&sender
        sta [&queue+EVTQ_DATA],y
        iny
        iny
        lda #&target
        sta [&queue+EVTQ_DATA],y
        iny
        iny
        lda #&data1
        sta [&queue+EVTQ_DATA],y
        iny
        iny
        lda #&data2
        sta [&queue+EVTQ_DATA],y
        ; Advance tail
        lda &queue+EVTQ_TAIL
        inc a
        cmp &queue+EVTQ_CAPACITY
        bcc @ep_ok
        lda #0                  ; Wrap
@ep_ok  sta &queue+EVTQ_TAIL
        ; Increment count
        inc &queue+EVTQ_COUNT
        clc
        bra @ep_done
@ep_full
        sec
@ep_done
        bra @ep_exit
@ep_t   ds 2
@ep_exit
        MEND

;-----------------------------------------------------------
; _EventPop - Pop event from queue
;
; INPUT:
;   &queue = queue structure
;   &event = event structure to fill
;
; OUTPUT:
;   C = set if queue empty
;-----------------------------------------------------------
        MACRO
&lab    _EventPop &queue,&event
&lab    ; Check if empty
        lda &queue+EVTQ_COUNT
        beq @epo_empty
        ; Calculate head offset
        lda &queue+EVTQ_HEAD
        asl a
        sta @epo_t
        asl a
        asl a
        clc
        adc @epo_t
        tay
        ; Copy event
        lda [&queue+EVTQ_DATA],y
        sta &event+EVT_TYPE
        iny
        iny
        lda [&queue+EVTQ_DATA],y
        sta &event+EVT_SENDER
        iny
        iny
        lda [&queue+EVTQ_DATA],y
        sta &event+EVT_TARGET
        iny
        iny
        lda [&queue+EVTQ_DATA],y
        sta &event+EVT_DATA1
        iny
        iny
        lda [&queue+EVTQ_DATA],y
        sta &event+EVT_DATA2
        ; Advance head
        lda &queue+EVTQ_HEAD
        inc a
        cmp &queue+EVTQ_CAPACITY
        bcc @epo_ok
        lda #0
@epo_ok sta &queue+EVTQ_HEAD
        ; Decrement count
        dec &queue+EVTQ_COUNT
        clc
        bra @epo_done
@epo_empty
        sec
@epo_done
        bra @epo_exit
@epo_t  ds 2
@epo_exit
        MEND

;-----------------------------------------------------------
; _EventPeek - Peek at next event without removing
;
; INPUT:
;   &queue = queue structure
;   &event = event structure to fill
;
; OUTPUT:
;   C = set if queue empty
;-----------------------------------------------------------
        MACRO
&lab    _EventPeek &queue,&event
&lab    lda &queue+EVTQ_COUNT
        beq @epk_empty
        ; Calculate head offset
        lda &queue+EVTQ_HEAD
        asl a
        sta @epk_t
        asl a
        asl a
        clc
        adc @epk_t
        tay
        ; Copy event
        lda [&queue+EVTQ_DATA],y
        sta &event+EVT_TYPE
        iny
        iny
        lda [&queue+EVTQ_DATA],y
        sta &event+EVT_SENDER
        iny
        iny
        lda [&queue+EVTQ_DATA],y
        sta &event+EVT_TARGET
        iny
        iny
        lda [&queue+EVTQ_DATA],y
        sta &event+EVT_DATA1
        iny
        iny
        lda [&queue+EVTQ_DATA],y
        sta &event+EVT_DATA2
        clc
        bra @epk_done
@epk_empty
        sec
@epk_done
        bra @epk_exit
@epk_t  ds 2
@epk_exit
        MEND

;-----------------------------------------------------------
; _EventClear - Clear all events from queue
;
; INPUT:
;   &queue = queue structure
;-----------------------------------------------------------
        MACRO
&lab    _EventClear &queue
&lab    stz &queue+EVTQ_HEAD
        stz &queue+EVTQ_TAIL
        stz &queue+EVTQ_COUNT
        MEND

;-----------------------------------------------------------
; _EventIsEmpty - Check if queue is empty
;
; INPUT:
;   &queue = queue structure
;
; OUTPUT:
;   Z = clear if empty
;-----------------------------------------------------------
        MACRO
&lab    _EventIsEmpty &queue
&lab    lda &queue+EVTQ_COUNT
        beq @eie_yes
        lda #0
        bra @eie_done
@eie_yes
        lda #1
@eie_done
        MEND

;-----------------------------------------------------------
; _EventGetCount - Get number of events in queue
;
; INPUT:
;   &queue = queue structure
;
; OUTPUT:
;   A = event count
;-----------------------------------------------------------
        MACRO
&lab    _EventGetCount &queue
&lab    lda &queue+EVTQ_COUNT
        MEND

;-----------------------------------------------------------
; _EventProcess - Process all events in queue
;
; INPUT:
;   &queue = queue structure
;   &handler = event handler callback
;
; Handler receives pointer to event in &event temp location.
;-----------------------------------------------------------
        MACRO
&lab    _EventProcess &queue,&handler
&lab    @epr_lp
        _EventIsEmpty &queue
        bne @epr_done
        _EventPop &queue,@epr_evt
        bcs @epr_done
        ; Call handler
        jsr &handler
        bra @epr_lp
@epr_done
        bra @epr_exit
@epr_evt ds EVT_SIZE
@epr_exit
        MEND

;-----------------------------------------------------------
; _EventSendDamage - Helper to send damage event
;
; INPUT:
;   &queue = queue structure
;   &sender = attacker ID
;   &target = target ID
;   &damage = damage amount
;-----------------------------------------------------------
        MACRO
&lab    _EventSendDamage &queue,&sender,&target,&damage
&lab    _EventPost &queue,EVTTYPE_DAMAGE,&sender,&target,&damage,0
        MEND

;-----------------------------------------------------------
; _EventSendDeath - Helper to send death event
;
; INPUT:
;   &queue = queue structure
;   &entityid = entity that died
;-----------------------------------------------------------
        MACRO
&lab    _EventSendDeath &queue,&entityid
&lab    _EventPost &queue,EVTTYPE_DEATH,&entityid,$FFFF,0,0
        MEND


