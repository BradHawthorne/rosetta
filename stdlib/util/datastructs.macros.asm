;-----------------------------------------------------------
; datastructs.macros.asm - Data Structure Macros
; Part of the Rosetta Standard Library
;
; Provides macros for common data structures useful in
; games and applications: linked lists, stacks, queues,
; and simple object pools.
;-----------------------------------------------------------

;-----------------------------------------------------------
; SINGLY LINKED LIST
;
; Each node has a 2-byte "next" pointer at offset 0.
; List head is a 2-byte pointer to first node (0=empty).
;-----------------------------------------------------------

LL_NEXT         equ 0           ; Offset to next pointer
LL_DATA         equ 2           ; Offset to node data

;-----------------------------------------------------------
; _ListInit - Initialize empty list
;
; INPUT:
;   &head = list head variable (2 bytes)
;-----------------------------------------------------------
        MACRO
&lab    _ListInit &head
&lab    stz &head
        MEND

;-----------------------------------------------------------
; _ListIsEmpty - Check if list is empty
;
; INPUT:
;   &head = list head variable
;
; OUTPUT:
;   Z = set if empty
;-----------------------------------------------------------
        MACRO
&lab    _ListIsEmpty &head
&lab    lda &head
        MEND

;-----------------------------------------------------------
; _ListPrepend - Add node to front of list
;
; INPUT:
;   &head = list head variable
;   A = address of new node
;-----------------------------------------------------------
        MACRO
&lab    _ListPrepend &head
&lab    sta @lp_new
        tax
        lda &head               ; Get current head
        sta LL_NEXT,x           ; New->next = head
        lda @lp_new
        sta &head               ; head = new
        bra @lp_done
@lp_new ds 2
@lp_done
        MEND

;-----------------------------------------------------------
; _ListRemoveFirst - Remove and return first node
;
; INPUT:
;   &head = list head variable
;
; OUTPUT:
;   A = address of removed node (0 if empty)
;   Z = set if list was empty
;-----------------------------------------------------------
        MACRO
&lab    _ListRemoveFirst &head
&lab    lda &head               ; Get head
        beq @lrf_done           ; Empty list
        tax
        pha                     ; Save node address
        lda LL_NEXT,x           ; Get next
        sta &head               ; head = next
        pla                     ; Return removed node
@lrf_done
        MEND

;-----------------------------------------------------------
; _ListAppend - Add node to end of list
;
; INPUT:
;   &head = list head variable
;   A = address of new node
;
; Note: O(n) traversal - use prepend if order doesn't matter
;-----------------------------------------------------------
        MACRO
&lab    _ListAppend &head
&lab    sta @la_new
        tax
        stz LL_NEXT,x           ; New->next = 0
        lda &head
        bne @la_find
        ; Empty list - new becomes head
        lda @la_new
        sta &head
        bra @la_done
@la_find
        ; Find last node
        tax
@la_lp  lda LL_NEXT,x
        beq @la_found
        tax
        bra @la_lp
@la_found
        ; X = last node, append new
        lda @la_new
        sta LL_NEXT,x
@la_done
        bra @la_exit
@la_new ds 2
@la_exit
        MEND

;-----------------------------------------------------------
; _ListCount - Count nodes in list
;
; INPUT:
;   &head = list head variable
;
; OUTPUT:
;   A = number of nodes
;-----------------------------------------------------------
        MACRO
&lab    _ListCount &head
&lab    lda #0
        sta @lc_cnt
        ldx &head
@lc_lp  cpx #0
        beq @lc_done
        inc @lc_cnt
        lda LL_NEXT,x
        tax
        bra @lc_lp
@lc_done
        lda @lc_cnt
        bra @lc_exit
@lc_cnt ds 2
@lc_exit
        MEND

;-----------------------------------------------------------
; STACK (LIFO)
;
; Stack structure:
;   +0: Stack pointer (index to next free slot)
;   +2: Maximum size
;   +4: Data array starts here (2 bytes per entry)
;-----------------------------------------------------------

STK_SP          equ 0           ; Stack pointer
STK_MAX         equ 2           ; Maximum entries
STK_DATA        equ 4           ; Data array

;-----------------------------------------------------------
; _StackInit - Initialize stack
;
; INPUT:
;   &stack = stack structure address
;   &max = maximum entries
;-----------------------------------------------------------
        MACRO
&lab    _StackInit &stack,&max
&lab    stz &stack+STK_SP
        lda #&max
        sta &stack+STK_MAX
        MEND

;-----------------------------------------------------------
; _StackPush - Push value onto stack
;
; INPUT:
;   &stack = stack structure
;   A = value to push
;
; OUTPUT:
;   C = set if stack overflow (value not pushed)
;-----------------------------------------------------------
        MACRO
&lab    _StackPush &stack
&lab    pha
        lda &stack+STK_SP
        cmp &stack+STK_MAX
        bcs @sp_over            ; Stack full
        asl a                   ; *2 for word offset
        tax
        pla
        sta &stack+STK_DATA,x
        inc &stack+STK_SP
        clc
        bra @sp_done
@sp_over
        pla                     ; Discard value
        sec                     ; Overflow flag
@sp_done
        MEND

;-----------------------------------------------------------
; _StackPop - Pop value from stack
;
; INPUT:
;   &stack = stack structure
;
; OUTPUT:
;   A = popped value
;   C = set if stack underflow (A undefined)
;-----------------------------------------------------------
        MACRO
&lab    _StackPop &stack
&lab    lda &stack+STK_SP
        beq @spo_under          ; Stack empty
        dec a
        sta &stack+STK_SP
        asl a                   ; *2 for word offset
        tax
        lda &stack+STK_DATA,x
        clc
        bra @spo_done
@spo_under
        sec                     ; Underflow flag
@spo_done
        MEND

;-----------------------------------------------------------
; _StackPeek - Read top value without removing
;
; INPUT:
;   &stack = stack structure
;
; OUTPUT:
;   A = top value
;   C = set if stack empty
;-----------------------------------------------------------
        MACRO
&lab    _StackPeek &stack
&lab    lda &stack+STK_SP
        beq @spk_empty
        dec a
        asl a
        tax
        lda &stack+STK_DATA,x
        clc
        bra @spk_done
@spk_empty
        sec
@spk_done
        MEND

;-----------------------------------------------------------
; _StackIsEmpty - Check if stack is empty
;
; INPUT:
;   &stack = stack structure
;
; OUTPUT:
;   Z = set if empty
;-----------------------------------------------------------
        MACRO
&lab    _StackIsEmpty &stack
&lab    lda &stack+STK_SP
        MEND

;-----------------------------------------------------------
; QUEUE (FIFO)
;
; Circular buffer implementation:
;   +0: Head index (read position)
;   +2: Tail index (write position)
;   +4: Count (items in queue)
;   +6: Maximum size
;   +8: Data array (2 bytes per entry)
;-----------------------------------------------------------

Q_HEAD          equ 0
Q_TAIL          equ 2
Q_COUNT         equ 4
Q_MAX           equ 6
Q_DATA          equ 8

;-----------------------------------------------------------
; _QueueInit - Initialize queue
;
; INPUT:
;   &queue = queue structure address
;   &max = maximum entries
;-----------------------------------------------------------
        MACRO
&lab    _QueueInit &queue,&max
&lab    stz &queue+Q_HEAD
        stz &queue+Q_TAIL
        stz &queue+Q_COUNT
        lda #&max
        sta &queue+Q_MAX
        MEND

;-----------------------------------------------------------
; _QueueEnqueue - Add item to queue
;
; INPUT:
;   &queue = queue structure
;   A = value to add
;
; OUTPUT:
;   C = set if queue full (value not added)
;-----------------------------------------------------------
        MACRO
&lab    _QueueEnqueue &queue
&lab    pha
        lda &queue+Q_COUNT
        cmp &queue+Q_MAX
        bcs @qe_full
        ; Store at tail
        lda &queue+Q_TAIL
        asl a
        tax
        pla
        sta &queue+Q_DATA,x
        ; Advance tail with wrap
        lda &queue+Q_TAIL
        inc a
        cmp &queue+Q_MAX
        bcc @qe_nowrap
        lda #0
@qe_nowrap
        sta &queue+Q_TAIL
        inc &queue+Q_COUNT
        clc
        bra @qe_done
@qe_full
        pla
        sec
@qe_done
        MEND

;-----------------------------------------------------------
; _QueueDequeue - Remove item from queue
;
; INPUT:
;   &queue = queue structure
;
; OUTPUT:
;   A = removed value
;   C = set if queue empty
;-----------------------------------------------------------
        MACRO
&lab    _QueueDequeue &queue
&lab    lda &queue+Q_COUNT
        beq @qd_empty
        ; Get from head
        lda &queue+Q_HEAD
        asl a
        tax
        lda &queue+Q_DATA,x
        pha
        ; Advance head with wrap
        lda &queue+Q_HEAD
        inc a
        cmp &queue+Q_MAX
        bcc @qd_nowrap
        lda #0
@qd_nowrap
        sta &queue+Q_HEAD
        dec &queue+Q_COUNT
        pla
        clc
        bra @qd_done
@qd_empty
        sec
@qd_done
        MEND

;-----------------------------------------------------------
; _QueueIsEmpty - Check if queue is empty
;
; OUTPUT:
;   Z = set if empty
;-----------------------------------------------------------
        MACRO
&lab    _QueueIsEmpty &queue
&lab    lda &queue+Q_COUNT
        MEND

;-----------------------------------------------------------
; OBJECT POOL
;
; Fixed-size memory pool for fast allocation/deallocation.
; Uses a free list for O(1) alloc/free.
;
; Pool structure:
;   +0: Free list head (index, $FFFF = empty)
;   +2: Object size (bytes)
;   +4: Pool size (max objects)
;   +6: Base address of pool data
;  +10: Allocated count
;-----------------------------------------------------------

POOL_FREE       equ 0
POOL_OBJSIZE    equ 2
POOL_MAXOBJ     equ 4
POOL_BASE       equ 6
POOL_ALLOC      equ 10
POOL_SIZE       equ 12

;-----------------------------------------------------------
; _PoolInit - Initialize object pool
;
; INPUT:
;   &pool = pool structure address
;   &base = base address of pool memory
;   &objsize = size of each object in bytes
;   &count = number of objects
;
; Note: Pool memory must be objsize * count bytes.
; Each object's first 2 bytes are used for free list when free.
;-----------------------------------------------------------
        MACRO
&lab    _PoolInit &pool,&base,&objsize,&count
&lab    lda #&objsize
        sta &pool+POOL_OBJSIZE
        lda #&count
        sta &pool+POOL_MAXOBJ
        lda #<&base
        sta &pool+POOL_BASE
        lda #>&base
        sta &pool+POOL_BASE+2
        stz &pool+POOL_ALLOC
        ; Build free list
        stz &pool+POOL_FREE     ; Start at index 0
        lda #<&base
        sta @pi_ptr
        lda #>&base
        sta @pi_ptr+2
        ldx #0
@pi_lp  inx
        cpx #&count
        bcs @pi_last
        ; Store next index
        txa
        sta (@pi_ptr)
        ; Advance to next object
        lda @pi_ptr
        clc
        adc #&objsize
        sta @pi_ptr
        bcc @pi_lp
        inc @pi_ptr+2
        bra @pi_lp
@pi_last
        ; Last object points to $FFFF (end)
        lda #$FFFF
        sta (@pi_ptr)
        bra @pi_done
@pi_ptr ds 4
@pi_done
        MEND

;-----------------------------------------------------------
; _PoolAlloc - Allocate object from pool
;
; INPUT:
;   &pool = pool structure
;
; OUTPUT:
;   X:A = pointer to allocated object (0 if pool empty)
;   Z = set if allocation failed
;-----------------------------------------------------------
        MACRO
&lab    _PoolAlloc &pool
&lab    lda &pool+POOL_FREE
        cmp #$FFFF
        beq @pa_empty
        ; Calculate object address
        ldx &pool+POOL_OBJSIZE
        stx @pa_size
        ldx #0
        stx @pa_off
@pa_mul cmp #0
        beq @pa_calc
        dec a
        pha
        lda @pa_off
        clc
        adc @pa_size
        sta @pa_off
        pla
        bra @pa_mul
@pa_calc
        lda &pool+POOL_BASE
        clc
        adc @pa_off
        sta @pa_ptr
        lda &pool+POOL_BASE+2
        adc #0
        sta @pa_ptr+2
        ; Update free list
        lda (@pa_ptr)
        sta &pool+POOL_FREE
        inc &pool+POOL_ALLOC
        ; Return pointer
        lda @pa_ptr
        ldx @pa_ptr+2
        bra @pa_done
@pa_empty
        lda #0
        tax
@pa_done
        bra @pa_exit
@pa_size ds 2
@pa_off ds 2
@pa_ptr ds 4
@pa_exit
        MEND

;-----------------------------------------------------------
; _PoolFree - Return object to pool
;
; INPUT:
;   &pool = pool structure
;   X:A = pointer to object
;-----------------------------------------------------------
        MACRO
&lab    _PoolFree &pool
&lab    sta @pf_ptr
        stx @pf_ptr+2
        ; Calculate index: (ptr - base) / objsize
        sec
        sbc &pool+POOL_BASE
        sta @pf_idx
        lda @pf_ptr+2
        sbc &pool+POOL_BASE+2
        ; Divide by objsize (simplified for small pools)
        ldx #0
@pf_div lda @pf_idx
        cmp &pool+POOL_OBJSIZE
        bcc @pf_gotidx
        sec
        sbc &pool+POOL_OBJSIZE
        sta @pf_idx
        inx
        bra @pf_div
@pf_gotidx
        ; X = index, link to free list
        lda &pool+POOL_FREE
        sta (@pf_ptr)           ; obj->next = free_head
        txa
        sta &pool+POOL_FREE     ; free_head = index
        dec &pool+POOL_ALLOC
        bra @pf_done
@pf_ptr ds 4
@pf_idx ds 2
@pf_done
        MEND

;-----------------------------------------------------------
; _PoolCount - Get number of allocated objects
;
; INPUT:
;   &pool = pool structure
;
; OUTPUT:
;   A = allocated count
;-----------------------------------------------------------
        MACRO
&lab    _PoolCount &pool
&lab    lda &pool+POOL_ALLOC
        MEND


