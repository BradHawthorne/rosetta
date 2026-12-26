; ============================================================================
; environ.s — Environment variable support
; ============================================================================
; getenv/setenv/unsetenv backed by the environ array in user memory.
; The environ pointer is set by crt0 at startup from the envp passed by exec.
;
; Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>
; Licensed under the MIT License
; ============================================================================

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

        IMPORT _environ         ; char **environ (set by crt0)
        IMPORT _strlen          ; from string.s
        IMPORT _malloc          ; from memory.s
        IMPORT _free            ; from memory.s

; ============================================================================
; _getenv — Find environment variable by name
; Input: A = pointer to name string (null-terminated)
; Output: A = pointer to value (past '='), or 0 if not found
; ============================================================================
_getenv START
        ENTRY

        STA _name

; Get name length for comparison
        JSL _strlen
        STA _namelen

; Walk environ array
        LDA _environ
        STA _ep
_scan   LDX _ep
        LDA $0000,X             ; envp[i]
        BEQ _not_found          ; NULL = end of array
        STA _entry

; Compare name against entry up to '='
        LDY #0
_cmp    CPY _namelen
        BCS _check_eq           ; matched all name chars
        LDA (_entry),Y
        AND #$00FF
        BEQ _next               ; entry shorter than name
        CMP #'='
        BEQ _next               ; entry has '=' before name ends
        PHA
        LDA (_name),Y
        AND #$00FF
        STA _c1
        PLA
        AND #$00FF
        CMP _c1
        BNE _next
        INY
        BRA _cmp

_check_eq
; Name matched. Next char in entry must be '='
        LDA (_entry),Y
        AND #$00FF
        CMP #'='
        BNE _next

; Found! Return pointer past '='
        TYA
        INC A                   ; skip '='
        CLC
        ADC _entry
        RTL

_next   LDA _ep
        CLC
        ADC #2
        STA _ep
        BRA _scan

_not_found
        LDA #0
        RTL

_name       DS 2
_namelen    DS 2
_ep         DS 2
_entry      DS 2
_c1         DS 2
        ENDP

; ============================================================================
; _setenv — Set environment variable
; Input: A = name pointer, X = value pointer, Y = overwrite flag
; Output: A = 0 success, -1 error
; ============================================================================
_setenv START
        ENTRY

; TODO: implement
; 1. Check if name already exists via _getenv
; 2. If exists and !overwrite, return 0
; 3. If exists and overwrite, replace value
; 4. If not exists, grow environ array, add "name=value" entry
; Needs malloc for new strings and array growth.

        LDA #0
        RTL
        ENDP

; ============================================================================
; _unsetenv — Remove environment variable
; Input: A = name pointer
; Output: A = 0 success, -1 error
; ============================================================================
_unsetenv START
        ENTRY

; TODO: implement
; 1. Find entry via getenv logic
; 2. Shift remaining entries down
; 3. Free old string if we allocated it

        LDA #0
        RTL
        ENDP

        END
