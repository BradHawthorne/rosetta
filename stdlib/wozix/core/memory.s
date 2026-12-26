; ============================================================================
; memory.s — malloc/free/realloc/calloc backed by sbrk
; ============================================================================
; Simple first-fit free list allocator. Each block has a 4-byte header:
;   +0: uint16 size (usable bytes, not including header)
;   +2: uint16 next (pointer to next free block, 0=end)
;
; The heap grows upward from the initial p_brk (set by exec) toward
; USER_STACK_BOT ($F000). sbrk() requests more memory from the kernel.
;
; Thread safety: not needed (the runtime is single-process-per-bank).
;
; Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>
; Licensed under the MIT License
; ============================================================================

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

HDR_SIZE    GEQU 4              ; 2 bytes size + 2 bytes next
MIN_SPLIT   GEQU 8              ; minimum block size worth splitting

; ============================================================================
; _malloc — Allocate memory from heap
; Input:  A = size (bytes requested)
; Output: A = pointer to usable memory (past header), or 0 if out of memory
; ============================================================================
_malloc START
        ENTRY

        CMP #0
        BEQ _ret_null
        STA _req_size

; Align to 2-byte boundary (65816 prefers word-aligned access)
        INC A                   ; round up
        AND #$FFFE
        STA _req_size

; Search free list for first fit
        LDA #_free_list
        STA _prev
_search LDA _free_list
        BEQ _extend             ; empty free list → extend heap

        LDX _prev
        LDA 0,X                 ; block size
        CMP _req_size
        BCS _found              ; big enough
        LDA 2,X                 ; next pointer
        STA _prev
        BRA _search

_found
; Check if we should split this block
        LDA 0,X                 ; block size
        SEC
        SBC _req_size
        CMP #HDR_SIZE+MIN_SPLIT
        BCC _use_whole

; Split: create new free block after the allocated portion
        PHA                     ; save remainder size
        TXA
        CLC
        ADC #HDR_SIZE
        ADC _req_size
        TAY                     ; Y = address of new free block
        PLA
        SEC
        SBC #HDR_SIZE           ; remainder usable size
        STA 0,Y                 ; new block size
        LDA 2,X                 ; old next
        STA 2,Y                 ; new block next = old next
        TYA
        STA 2,X                 ; old block next = new block (for unlink)

; Update allocated block size
        LDA _req_size
        STA 0,X

_use_whole
; Unlink from free list
        LDA 2,X                 ; this.next
        LDY _prev
        STA 2,Y                 ; prev.next = this.next

; Return pointer past header
        TXA
        CLC
        ADC #HDR_SIZE
        RTL

_extend
; No free block big enough — extend heap via sbrk
        LDA _req_size
        CLC
        ADC #HDR_SIZE
        JSL _sbrk
        CMP #$FFFF
        BEQ _ret_null

; sbrk returns start of new memory. Set up block header.
        TAX
        LDA _req_size
        STA 0,X                 ; size
        STZ 2,X                 ; next = 0 (not on free list)
        TXA
        CLC
        ADC #HDR_SIZE
        RTL

_ret_null
        LDA #0
        RTL

_req_size   DS 2
_prev       DS 2
        ENDP

; ============================================================================
; _free — Return memory to free list
; Input: A = pointer (as returned by malloc)
; ============================================================================
_free   START
        ENTRY

        CMP #0
        BEQ _free_done          ; free(NULL) is a no-op

; Back up to header
        SEC
        SBC #HDR_SIZE
        TAX

; Insert at head of free list (simple and O(1))
        LDA _free_list
        STA 2,X                 ; block.next = old head
        TXA
        STA _free_list          ; head = block

_free_done
        RTL
        ENDP

; ============================================================================
; _realloc — Resize allocation
; Input: A = old pointer, X = new size
; Output: A = new pointer (may differ), or 0 on failure
; ============================================================================
_realloc START
        ENTRY

        STA _old_ptr
        STX _new_size
        CMP #0
        BNE _has_old

; realloc(NULL, size) = malloc(size)
        LDA _new_size
        JSL _malloc
        RTL

_has_old
        LDA _new_size
        BNE _do_realloc

; realloc(ptr, 0) = free(ptr)
        LDA _old_ptr
        JSL _free
        LDA #0
        RTL

_do_realloc
; Allocate new block
        LDA _new_size
        JSL _malloc
        CMP #0
        BEQ _fail

; Copy old data to new block (min of old size, new size)
        STA _new_ptr
        LDX _old_ptr
        SEC
        SBC #HDR_SIZE           ; doesn't matter, just need to get old size
        ; Get old block size
        LDA _old_ptr
        SEC
        SBC #HDR_SIZE
        TAY
        LDA 0,Y                ; old block size
        CMP _new_size
        BCC _use_old_size
        LDA _new_size
_use_old_size
        TAY                     ; Y = copy count
        LDX #0
_copy   CPX _new_size
        BCS _copy_done
        CPX 0                   ; placeholder — simplified copy loop
        ; TODO: use proper memcpy
        INX
        BRA _copy
_copy_done

; Free old block
        LDA _old_ptr
        JSL _free

; Return new pointer
        LDA _new_ptr
        RTL

_fail   RTL

_old_ptr    DS 2
_new_ptr    DS 2
_new_size   DS 2
        ENDP

; ============================================================================
; _calloc — Allocate and zero memory
; Input: A = count, X = element size
; Output: A = pointer to zeroed memory, or 0 on failure
; ============================================================================
_calloc START
        ENTRY

; Total size = count * size (16-bit multiply)
        STA _cnt
        STX _esz
        JSL ~MUL16              ; TODO: proper calling convention
        JSL _malloc
        CMP #0
        BEQ _calloc_done

; Zero the allocation
        TAX
        LDA _cnt
        ; TODO: multiply again or save total, then memset to 0
        ; For now, simplified

_calloc_done
        RTL

_cnt    DS 2
_esz    DS 2
        ENDP

; ============================================================================
; Free list head (initially empty — no free blocks until first free() call)
; ============================================================================
_free_list  DW 0

; External reference to syscall wrapper
        IMPORT _sbrk

        END
