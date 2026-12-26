; ============================================================================
; signal.s — Signal handling userland wrappers
; ============================================================================
; Provides signal() and sigaction() for C/Pascal programs.
; The kernel delivers signals via the trampoline at $0200 in the process bank.
;
; Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>
; Licensed under the MIT License
; ============================================================================

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

        IMPORT _sigaction       ; syscall wrapper from syscall.s

SIG_DFL     GEQU 0
SIG_IGN     GEQU 1
SIG_HANDLERS GEQU $0290         ; signal handler table in process bank

; ============================================================================
; _signal — Install a signal handler (simplified BSD interface)
; Input: A = signal number (1-31), X = handler address (or SIG_DFL/SIG_IGN)
; Output: A = previous handler address
; ============================================================================
_signal START
        ENTRY

        STA _signum
        STX _handler

; Read current handler from process-local handler table
        LDA _signum
        ASL A                   ; × 2 for word index
        TAY
        LDA SIG_HANDLERS,Y
        STA _old_handler

; Write new handler
        LDA _handler
        STA SIG_HANDLERS,Y

; Inform kernel via sigaction syscall
; A = signum, X = new handler, Y = 0 (flags)
        LDA _signum
        LDX _handler
        LDY #0
        JSL _sigaction

; Return old handler
        LDA _old_handler
        RTL

_signum     DS 2
_handler    DS 2
_old_handler DS 2
        ENDP

; ============================================================================
; _raise — Send signal to self
; Input: A = signal number
; ============================================================================
_raise  START
        ENTRY

        PHA
        IMPORT _getpid
        JSL _getpid             ; A = our pid
        TAX                     ; X = pid
        PLA                     ; A = signal number (wrong order — need pid in A)
        ; Fix: kill(getpid(), sig)
        ; kill expects A=pid, X=signum
        STA _sig
        TXA                     ; A = pid
        LDX _sig                ; X = signal
        IMPORT _kill
        JSL _kill
        RTL

_sig    DS 2
        ENDP

        END
