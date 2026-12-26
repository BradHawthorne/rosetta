; ============================================================================
; syscall.s — System call wrappers
; ============================================================================
; Thin wrappers around BRK dispatch. Each syscall follows the runtime ABI:
;   Entry: A=arg0, X=arg1, Y=arg2 (additional args via sc_arg* kernel DP)
;   Exit:  carry clear=success A=result; carry set=error A=errno
;
; These are called from libc functions (C calling convention → register
; marshaling → BRK). Assembly programs can call these directly.
;
; Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>
; Licensed under the MIT License
; ============================================================================

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

; ── Syscall numbers (MUST match kern/include/syscall.equ) ──────────
SYS_FORK        GEQU 0
SYS_EXEC        GEQU 2
SYS_EXIT        GEQU 3
SYS_WAIT        GEQU 4
SYS_WAITPID     GEQU 5
SYS_GETPID      GEQU 6
SYS_GETPPID     GEQU 7
SYS_KILL        GEQU 8
SYS_SIGACTION   GEQU 10
SYS_SLEEP       GEQU 15
SYS_GETUID      GEQU 18
SYS_SETUID      GEQU 19
SYS_OPEN        GEQU 28
SYS_CLOSE       GEQU 29
SYS_READ        GEQU 30
SYS_WRITE       GEQU 31
SYS_LSEEK       GEQU 32
SYS_STAT        GEQU 33
SYS_FSTAT       GEQU 34
SYS_LSTAT       GEQU 35
SYS_DUP2        GEQU 37
SYS_PIPE        GEQU 38
SYS_IOCTL       GEQU 40
SYS_MKDIR       GEQU 41
SYS_UNLINK      GEQU 44
SYS_CHDIR       GEQU 46
SYS_GETCWD      GEQU 48
SYS_SYMLINK     GEQU 54
SYS_READLINK    GEQU 55
SYS_SBRK        GEQU 61
SYS_BRK         GEQU 62
SYS_SOCKET      GEQU 67
SYS_BIND        GEQU 68
SYS_LISTEN      GEQU 69
SYS_ACCEPT      GEQU 70
SYS_CONNECT     GEQU 71
SYS_SEND        GEQU 72
SYS_RECV        GEQU 73
SYS_SELECT      GEQU 76
SYS_SETSID      GEQU 83

; ── Per-process errno location ─────────────────────────────────────
; errno lives in the udata page at $FB00, readable from user mode.
; Offset 4 within udata (after pid and uid fields).
ERRNO_ADDR      GEQU $FB04

; ============================================================================
; Macro: SYSCALL name, number
; Generates a simple wrapper: BRK #N, set errno on error, return.
; ============================================================================
        MACRO
&lab    SYSCALL &num
&lab    START
        BRK
        DB  &num
        BCS _err
        RTL
_err    STA >ERRNO_ADDR
        LDA #$FFFF
        RTL
        ENDP
        MEND

; ============================================================================
; Process management
; ============================================================================
_fork       SYSCALL SYS_FORK
_exit       START
            BRK
            DB  SYS_EXIT
            ; exit never returns
            ENDP
_exec       SYSCALL SYS_EXEC
_wait       SYSCALL SYS_WAIT
_waitpid    SYSCALL SYS_WAITPID
_getpid     SYSCALL SYS_GETPID
_getppid    SYSCALL SYS_GETPPID
_kill       SYSCALL SYS_KILL
_sleep      SYSCALL SYS_SLEEP
_setsid     SYSCALL SYS_SETSID

; ============================================================================
; File I/O
; ============================================================================
_open       SYSCALL SYS_OPEN
_close      SYSCALL SYS_CLOSE
_read       SYSCALL SYS_READ
_write      SYSCALL SYS_WRITE
_lseek      SYSCALL SYS_LSEEK
_stat       SYSCALL SYS_STAT
_fstat      SYSCALL SYS_FSTAT
_mkdir      SYSCALL SYS_MKDIR
_dup2       SYSCALL SYS_DUP2
_pipe       SYSCALL SYS_PIPE
_unlink     SYSCALL SYS_UNLINK
_symlink    SYSCALL SYS_SYMLINK
_readlink   SYSCALL SYS_READLINK
_lstat      SYSCALL SYS_LSTAT
_ioctl      SYSCALL SYS_IOCTL
_chdir      SYSCALL SYS_CHDIR
_getcwd     SYSCALL SYS_GETCWD

; ============================================================================
; Memory
; ============================================================================
_brk        SYSCALL SYS_BRK

; sbrk(increment) — convenience wrapper around brk()
; Returns previous break on success, -1 on error.
_sbrk       START
            STA _inc
            LDA #0              ; brk(0) → get current break
            BRK
            DB  SYS_BRK
            BCS _sbrk_err
            STA _old            ; save current break
            CLC
            ADC _inc            ; new break = old + increment
            BRK
            DB  SYS_BRK         ; brk(new_break)
            BCS _sbrk_err
            LDA _old            ; return old break (start of new allocation)
            RTL
_sbrk_err   STA >ERRNO_ADDR
            LDA #$FFFF
            RTL
_inc        DS  2
_old        DS  2
            ENDP

; ============================================================================
; Credentials
; ============================================================================
_getuid     SYSCALL SYS_GETUID
_setuid     SYSCALL SYS_SETUID

; ============================================================================
; Signals
; ============================================================================
_sigaction  SYSCALL SYS_SIGACTION

; ============================================================================
; Network
; ============================================================================
_socket     SYSCALL SYS_SOCKET
_bind       SYSCALL SYS_BIND
_listen     SYSCALL SYS_LISTEN
_accept     SYSCALL SYS_ACCEPT
_connect    SYSCALL SYS_CONNECT
_send       SYSCALL SYS_SEND
_recv       SYSCALL SYS_RECV
_select     SYSCALL SYS_SELECT

        END
