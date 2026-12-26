;-----------------------------------------------------------
; prioqueue.macros.asm - Priority Queue Implementation
; Part of the Rosetta Standard Library
;
; Provides min-heap based priority queue:
; - O(log n) insert and extract
; - Useful for A* pathfinding
; - Configurable priority and data fields
;-----------------------------------------------------------

;-----------------------------------------------------------
; PRIORITY QUEUE ENTRY STRUCTURE
;
;   +0: Priority (word, lower = higher priority)
;   +2: Data (word, arbitrary user data)
;-----------------------------------------------------------

PQENT_PRIO      equ 0
PQENT_DATA      equ 2
PQENT_SIZE      equ 4

;-----------------------------------------------------------
; PRIORITY QUEUE STRUCTURE
;
;   +0: Entry array pointer (long)
;   +4: Count (word, current entries)
;   +6: Capacity (word, max entries)
;-----------------------------------------------------------

PQ_DATA         equ 0
PQ_COUNT        equ 4
PQ_CAPACITY     equ 6
PQ_SIZE         equ 8

;-----------------------------------------------------------
; _PrioQueueInit - Initialize priority queue
;
; INPUT:
;   &pq = queue structure
;   &data = entry array
;   &capacity = max entries
;-----------------------------------------------------------
        MACRO
&lab    _PrioQueueInit &pq,&data,&capacity
&lab    lda #<&data
        sta &pq+PQ_DATA
        lda #>&data
        sta &pq+PQ_DATA+2
        stz &pq+PQ_COUNT
        lda #&capacity
        sta &pq+PQ_CAPACITY
        MEND

;-----------------------------------------------------------
; _PrioQueueClear - Clear the queue
;
; INPUT:
;   &pq = queue structure
;-----------------------------------------------------------
        MACRO
&lab    _PrioQueueClear &pq
&lab    stz &pq+PQ_COUNT
        MEND

;-----------------------------------------------------------
; _PrioQueueInsert - Insert item with priority
;
; INPUT:
;   &pq = queue structure
;   A = priority
;   X = data
;
; OUTPUT:
;   C = set if queue full
;-----------------------------------------------------------
        MACRO
&lab    _PrioQueueInsert &pq
&lab    sta @pqi_prio
        stx @pqi_data
        ; Check capacity
        lda &pq+PQ_COUNT
        cmp &pq+PQ_CAPACITY
        bcs @pqi_full
        ; Add at end
        sta @pqi_idx
        asl a
        asl a                   ; *4 = PQENT_SIZE
        tay
        lda @pqi_prio
        sta [&pq+PQ_DATA],y
        iny
        iny
        lda @pqi_data
        sta [&pq+PQ_DATA],y
        inc &pq+PQ_COUNT
        ; Bubble up (heapify)
        lda @pqi_idx
@pqi_up beq @pqi_done           ; At root
        sta @pqi_idx
        ; Parent = (idx - 1) / 2
        dec a
        lsr a
        sta @pqi_parent
        ; Compare with parent
        asl a
        asl a
        tay
        lda [&pq+PQ_DATA],y     ; Parent priority
        sta @pqi_pprio
        lda @pqi_idx
        asl a
        asl a
        tay
        lda [&pq+PQ_DATA],y     ; Current priority
        cmp @pqi_pprio
        bcs @pqi_done           ; Current >= parent, done
        ; Swap with parent
        ; Get current entry
        lda [&pq+PQ_DATA],y
        sta @pqi_tp
        iny
        iny
        lda [&pq+PQ_DATA],y
        sta @pqi_td
        ; Get parent entry
        lda @pqi_parent
        asl a
        asl a
        tay
        sty @pqi_poff
        lda [&pq+PQ_DATA],y
        sta @pqi_pprio
        iny
        iny
        lda [&pq+PQ_DATA],y
        sta @pqi_pdata
        ; Store current at parent position
        ldy @pqi_poff
        lda @pqi_tp
        sta [&pq+PQ_DATA],y
        iny
        iny
        lda @pqi_td
        sta [&pq+PQ_DATA],y
        ; Store parent at current position
        lda @pqi_idx
        asl a
        asl a
        tay
        lda @pqi_pprio
        sta [&pq+PQ_DATA],y
        iny
        iny
        lda @pqi_pdata
        sta [&pq+PQ_DATA],y
        ; Continue up
        lda @pqi_parent
        bra @pqi_up
@pqi_done
        clc
        bra @pqi_exit
@pqi_full
        sec
@pqi_exit
        bra @pqi_end
@pqi_prio ds 2
@pqi_data ds 2
@pqi_idx ds 2
@pqi_parent ds 2
@pqi_pprio ds 2
@pqi_pdata ds 2
@pqi_poff ds 2
@pqi_tp ds 2
@pqi_td ds 2
@pqi_end
        MEND

;-----------------------------------------------------------
; _PrioQueueExtract - Extract minimum priority item
;
; INPUT:
;   &pq = queue structure
;
; OUTPUT:
;   A = priority ($FFFF if empty)
;   X = data
;   C = set if queue was empty
;-----------------------------------------------------------
        MACRO
&lab    _PrioQueueExtract &pq
&lab    lda &pq+PQ_COUNT
        beq @pqe_empty
        ; Get root (minimum)
        ldy #0
        lda [&pq+PQ_DATA],y
        sta @pqe_prio
        iny
        iny
        lda [&pq+PQ_DATA],y
        sta @pqe_data
        ; Move last to root
        dec &pq+PQ_COUNT
        lda &pq+PQ_COUNT
        beq @pqe_ret            ; Was only 1 element
        asl a
        asl a
        tay
        lda [&pq+PQ_DATA],y     ; Last priority
        sta @pqe_lp
        iny
        iny
        lda [&pq+PQ_DATA],y     ; Last data
        sta @pqe_ld
        ; Store at root
        ldy #0
        lda @pqe_lp
        sta [&pq+PQ_DATA],y
        iny
        iny
        lda @pqe_ld
        sta [&pq+PQ_DATA],y
        ; Bubble down (heapify)
        stz @pqe_idx
@pqe_down
        lda @pqe_idx
        ; Left child = 2*idx + 1
        asl a
        inc a
        sta @pqe_left
        cmp &pq+PQ_COUNT
        bcs @pqe_ret            ; No left child, done
        ; Right child = 2*idx + 2
        inc a
        sta @pqe_right
        ; Find smallest child
        lda @pqe_left
        sta @pqe_small
        asl a
        asl a
        tay
        lda [&pq+PQ_DATA],y     ; Left priority
        sta @pqe_sp
        ; Check right child
        lda @pqe_right
        cmp &pq+PQ_COUNT
        bcs @pqe_cmp            ; No right child
        asl a
        asl a
        tay
        lda [&pq+PQ_DATA],y     ; Right priority
        cmp @pqe_sp
        bcs @pqe_cmp            ; Left is smaller
        sta @pqe_sp
        lda @pqe_right
        sta @pqe_small
@pqe_cmp
        ; Compare current with smallest child
        lda @pqe_idx
        asl a
        asl a
        tay
        lda [&pq+PQ_DATA],y     ; Current priority
        cmp @pqe_sp
        bcc @pqe_ret            ; Current < smallest child, done
        beq @pqe_ret
        ; Swap with smallest child
        sta @pqe_cp
        iny
        iny
        lda [&pq+PQ_DATA],y
        sta @pqe_cd
        ; Get smallest child entry
        lda @pqe_small
        asl a
        asl a
        tay
        sty @pqe_soff
        lda [&pq+PQ_DATA],y
        sta @pqe_sp
        iny
        iny
        lda [&pq+PQ_DATA],y
        sta @pqe_sd
        ; Store current at child position
        ldy @pqe_soff
        lda @pqe_cp
        sta [&pq+PQ_DATA],y
        iny
        iny
        lda @pqe_cd
        sta [&pq+PQ_DATA],y
        ; Store child at current position
        lda @pqe_idx
        asl a
        asl a
        tay
        lda @pqe_sp
        sta [&pq+PQ_DATA],y
        iny
        iny
        lda @pqe_sd
        sta [&pq+PQ_DATA],y
        ; Continue down
        lda @pqe_small
        sta @pqe_idx
        bra @pqe_down
@pqe_ret
        ldx @pqe_data
        lda @pqe_prio
        clc
        bra @pqe_done
@pqe_empty
        lda #$FFFF
        ldx #$FFFF
        sec
@pqe_done
        bra @pqe_exit
@pqe_prio ds 2
@pqe_data ds 2
@pqe_lp ds 2
@pqe_ld ds 2
@pqe_idx ds 2
@pqe_left ds 2
@pqe_right ds 2
@pqe_small ds 2
@pqe_sp ds 2
@pqe_sd ds 2
@pqe_soff ds 2
@pqe_cp ds 2
@pqe_cd ds 2
@pqe_exit
        MEND

;-----------------------------------------------------------
; _PrioQueuePeek - Look at minimum without removing
;
; INPUT:
;   &pq = queue structure
;
; OUTPUT:
;   A = priority ($FFFF if empty)
;   X = data
;-----------------------------------------------------------
        MACRO
&lab    _PrioQueuePeek &pq
&lab    lda &pq+PQ_COUNT
        beq @pqp_empty
        ldy #0
        lda [&pq+PQ_DATA],y
        sta @pqp_p
        iny
        iny
        lda [&pq+PQ_DATA],y
        tax
        lda @pqp_p
        bra @pqp_done
@pqp_empty
        lda #$FFFF
        tax
@pqp_done
        bra @pqp_exit
@pqp_p  ds 2
@pqp_exit
        MEND

;-----------------------------------------------------------
; _PrioQueueIsEmpty - Check if queue is empty
;
; INPUT:
;   &pq = queue structure
;
; OUTPUT:
;   Z = set if empty
;-----------------------------------------------------------
        MACRO
&lab    _PrioQueueIsEmpty &pq
&lab    lda &pq+PQ_COUNT
        MEND

;-----------------------------------------------------------
; _PrioQueueCount - Get number of items
;
; INPUT:
;   &pq = queue structure
;
; OUTPUT:
;   A = count
;-----------------------------------------------------------
        MACRO
&lab    _PrioQueueCount &pq
&lab    lda &pq+PQ_COUNT
        MEND

;-----------------------------------------------------------
; _PrioQueueIsFull - Check if queue is full
;
; INPUT:
;   &pq = queue structure
;
; OUTPUT:
;   Z = clear if full
;-----------------------------------------------------------
        MACRO
&lab    _PrioQueueIsFull &pq
&lab    lda &pq+PQ_COUNT
        cmp &pq+PQ_CAPACITY
        MEND


