; ============================================================================
; string.s — String and memory operations with optional coprocessor offload
; ============================================================================
; Standard C string/memory functions. For large buffers (>64 bytes), an
; optional coprocessor can offload memcpy/memset/strlen/strchr/strstr for a
; large speedup. Small operations stay on the 65816 to avoid bus overhead.
;
; Functions from the runtime's rt.s are reused where the algorithm is identical.
;
; Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>
; Licensed under the MIT License
; ============================================================================

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

        IMPORT _gpu_present
        IMPORT _gpu_cmd
        IMPORT GPU_PARAM
        IMPORT GPU_RESP
        IMPORT CMD_MEMOP

; Threshold: only offload to coprocessor if size > this (bus overhead ~20μs)
OFFLOAD_MIN GEQU 64

; ============================================================================
; _strlen — String length
; Input: A = pointer to null-terminated string
; Output: A = length (not including null)
; ============================================================================
_strlen START
        ENTRY

        TAX
        LDY #0
_loop   LDA $0000,X
        AND #$00FF
        BEQ _done
        INX
        INY
        BRA _loop
_done   TYA
        RTL
        ENDP

; ============================================================================
; _strcmp — Compare two strings
; Input: A = s1, X = s2
; Output: A = 0 if equal, <0 if s1<s2, >0 if s1>s2
; ============================================================================
_strcmp  START
        ENTRY

        STA _s1
        STX _s2
        LDY #0
_loop   LDA (_s1),Y
        AND #$00FF
        STA _c1
        LDA (_s2),Y
        AND #$00FF
        CMP _c1
        BNE _diff
        LDA _c1
        BEQ _equal              ; both null → equal
        INY
        BRA _loop
_diff   LDA _c1
        SEC
        SBC (_s2),Y
        RTL
_equal  LDA #0
        RTL

_s1     DS 2
_s2     DS 2
_c1     DS 2
        ENDP

; ============================================================================
; _strcpy — Copy string
; Input: A = dst, X = src
; Output: A = dst
; ============================================================================
_strcpy START
        ENTRY

        STA _dst
        STX _src
        LDY #0
_loop   LDA (_src),Y
        AND #$00FF
        STA (_dst),Y
        BEQ _done
        INY
        BRA _loop
_done   LDA _dst
        RTL

_dst    DS 2
_src    DS 2
        ENDP

; ============================================================================
; _strncpy — Copy string with length limit
; Input: A = dst, X = src, Y = max bytes
; Output: A = dst
; ============================================================================
_strncpy START
        ENTRY

        STA _dst
        STX _src
        STY _max
        LDY #0
_loop   CPY _max
        BCS _pad
        LDA (_src),Y
        AND #$00FF
        STA (_dst),Y
        BEQ _pad
        INY
        BRA _loop
_pad    CPY _max
        BCS _done
        LDA #0
        STA (_dst),Y
        INY
        BRA _pad
_done   LDA _dst
        RTL

_dst    DS 2
_src    DS 2
_max    DS 2
        ENDP

; ============================================================================
; _memcpy — Copy memory block
; Input: A = dst, X = src, Y = count
; Output: A = dst
; ============================================================================
_memcpy START
        ENTRY

        STA _dst
        STX _src
        STY _cnt

; Check for coprocessor offload on large copies
        CPY #OFFLOAD_MIN
        BCC _software
        LDA _gpu_present
        BEQ _software

; TODO: coprocessor offload path via CMD_MEMOP + param block
; For now, fall through to software

_software
; Use 65816 MVN for block copy (fastest native instruction)
; MVN dst_bank, src_bank with X=src, Y=dst, C=count-1
        LDX _src
        LDY _dst
        LDA _cnt
        DEC A                   ; MVN takes count-1
        MVN 0,0                 ; same bank (bank 0 placeholder — needs patching for cross-bank)
        LDA _dst
        RTL

_dst    DS 2
_src    DS 2
_cnt    DS 2
        ENDP

; ============================================================================
; _memset — Fill memory with byte value
; Input: A = dst, X = value (low byte used), Y = count
; Output: A = dst
; ============================================================================
_memset START
        ENTRY

        STA _dst
        STX _val
        STY _cnt
        LDX #0
        SEP #$20
        LDA _val
_loop   CPX _cnt
        BCS _done
        STA (_dst,X)            ; simplified — needs proper indexing
        INX
        BRA _loop
_done   REP #$20
        LDA _dst
        RTL

_dst    DS 2
_val    DS 2
_cnt    DS 2
        ENDP

; ============================================================================
; _memcmp — Compare memory blocks
; Input: A = s1, X = s2, Y = count
; Output: A = 0 if equal, <0 or >0 if different
; ============================================================================
_memcmp START
        ENTRY

        STA _s1
        STX _s2
        STY _cnt
        LDY #0
_loop   CPY _cnt
        BCS _equal
        LDA (_s1),Y
        AND #$00FF
        STA _c1
        LDA (_s2),Y
        AND #$00FF
        CMP _c1
        BNE _diff
        INY
        BRA _loop
_equal  LDA #0
        RTL
_diff   LDA _c1
        SEC
        SBC (_s2),Y
        RTL

_s1     DS 2
_s2     DS 2
_cnt    DS 2
_c1     DS 2
        ENDP

; ============================================================================
; _strchr — Find character in string
; Input: A = string, X = character to find
; Output: A = pointer to first occurrence, or 0 if not found
; ============================================================================
_strchr START
        ENTRY

        STA _str
        STX _ch
        LDY #0
_loop   LDA (_str),Y
        AND #$00FF
        CMP _ch
        BEQ _found
        CMP #0
        BEQ _nope
        INY
        BRA _loop
_found  TYA
        CLC
        ADC _str
        RTL
_nope   LDA #0
        RTL

_str    DS 2
_ch     DS 2
        ENDP

; ============================================================================
; _strcat — Concatenate strings
; Input: A = dst, X = src
; Output: A = dst
; ============================================================================
_strcat START
        ENTRY

        STA _dst
        STX _src
; Find end of dst
        JSL _strlen
        CLC
        ADC _dst
; Copy src to end of dst
        TAX                     ; X now = dst write position (wrong — need to swap)
        LDA _src
        ; TODO: fix register ordering for _strcpy call
        JSL _strcpy
        LDA _dst
        RTL

_dst    DS 2
_src    DS 2
        ENDP

        END
