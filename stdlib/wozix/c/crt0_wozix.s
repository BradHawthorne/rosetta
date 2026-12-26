; ============================================================================
; crt0_wozix.s — C Runtime Startup
; ============================================================================
; Entry point for C programs on the POSIX runtime. Called by the kernel after exec()
; sets up the process bank with code+data loaded and argv/envp on the stack.
;
; Stack layout on entry (set by kern/exec.s @build_stack):
;   SP → [argc(2)] [argv[0](4)] [argv[1](4)] ... [NULL(4)] [envp[0](4)] ... [NULL(4)]
;   Each pointer is 4 bytes (lo word + hi word) matching cciigs sizeof(char*)=4.
;   argc is a 2-byte int.
;
; This startup:
;   1. Extracts argc, argv, envp pointers from the stack
;   2. Calls main(argc, argv) using cciigs stack calling convention
;   3. Calls _exit() with main's return value
;
; Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>
; Licensed under the MIT License
; ============================================================================

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

; ── External symbols ───────────────────────────────────────────────
        IMPORT main             ; int main(int argc, char **argv)

; ============================================================================
; _start — process entry point (OMF ENTRY field points here)
; ============================================================================
_start  START
        ENTRY

; ── Extract argc from stack ────────────────────────────────────────
; The kernel pushed: argc(2), argv[0..n](4 each), NULL(4), envp[0..m](4 each), NULL(4)
; argc is the first word at SP+1.
        PLA
        STA _argc

; ── argv = current SP+1 (points to first 4-byte argv entry) ───────
        TSC
        INC A                   ; SP+1 = &argv[0]
        STA _argv

; ── Find envp: skip argc entries (4 bytes each) + NULL(4) ─────────
; envp starts right after the argv NULL terminator.
; Each argv entry is 4 bytes; scan for lo word = 0.
        LDX _argv
_find_envp
        LDA $0000,X             ; read lo word of argv[i]
        BEQ _found_null
        INX
        INX
        INX
        INX                     ; skip 4 bytes per entry
        BRA _find_envp
_found_null
        TXA
        CLC
        ADC #4                  ; skip past the 4-byte NULL terminator
        STA _envp

; ── Call main(argc, argv) via cciigs stack convention ─────────────
; cciigs expects right-to-left push: argv(4 bytes) then argc(2 bytes)
; Stack after JSL: ret(3) argc(2) argv_lo(2) argv_hi(2) = 6 arg bytes
        PEA $0000               ; argv hi word (always 0, same bank)
        LDA _argv
        PHA                     ; argv lo word
        LDA _argc
        PHA                     ; argc
        JSL main
; Clean up 6 arg bytes
        TSC
        CLC
        ADC #6
        TCS

; ── Exit with main's return value ────────────────────────────────
; A = return value from main
        PHA                     ; push status for _exit
        BRK
        DB  3                   ; SYS_EXIT
; _exit never returns, but just in case:
        STP

_argc   DS 2
_argv   DS 2
_envp   DS 2

; ── Global environ pointer (accessed by getenv/setenv in libc) ───
_environ ENTRY
        DS 2

        ENDP

        END
