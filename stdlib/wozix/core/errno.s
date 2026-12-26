; ============================================================================
; errno.s — Per-process error number
; ============================================================================
; errno lives at UDATA_BASE+4 ($FB04) in the process bank. The kernel
; writes it there on syscall failure. libc reads it after checking carry.
;
; The udata page ($FB00-$FB3F) is mapped read-only to user mode by the
; kernel — no syscall overhead to read errno, pid, or uid.
;
; Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>
; Licensed under the MIT License
; ============================================================================

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

ERRNO_ADDR  GEQU $FB04

; ============================================================================
; _errno_get — Return current errno value
; Output: A = errno
; ============================================================================
_errno_get START
        ENTRY
        LDA ERRNO_ADDR
        RTL
        ENDP

; ============================================================================
; _strerror — Return string for errno value
; Input: A = errno number
; Output: A = pointer to error message string
; ============================================================================
_strerror START
        ENTRY
        CMP #_num_msgs
        BCS _unknown
        ASL A                   ; × 2 for pointer table
        TAX
        LDA _msg_table,X
        RTL
_unknown
        LDA #_s_unknown
        RTL

_msg_table
        DW _s_ok               ; 0
        DW _s_eperm             ; 1
        DW _s_enoent            ; 2
        DW _s_esrch             ; 3
        DW _s_eintr             ; 4
        DW _s_eio               ; 5
        DW _s_enxio             ; 6
        DW _s_e2big             ; 7
        DW _s_enoexec           ; 8
        DW _s_ebadf             ; 9
        DW _s_echild            ; 10
        DW _s_eagain            ; 11
        DW _s_enomem            ; 12
        DW _s_eacces            ; 13
_num_msgs GEQU 14

_s_ok       DC C'Success',H'00'
_s_eperm    DC C'Operation not permitted',H'00'
_s_enoent   DC C'No such file or directory',H'00'
_s_esrch    DC C'No such process',H'00'
_s_eintr    DC C'Interrupted system call',H'00'
_s_eio      DC C'I/O error',H'00'
_s_enxio    DC C'No such device or address',H'00'
_s_e2big    DC C'Argument list too long',H'00'
_s_enoexec  DC C'Exec format error',H'00'
_s_ebadf    DC C'Bad file descriptor',H'00'
_s_echild   DC C'No child processes',H'00'
_s_eagain   DC C'Resource temporarily unavailable',H'00'
_s_enomem   DC C'Cannot allocate memory',H'00'
_s_eacces   DC C'Permission denied',H'00'
_s_unknown  DC C'Unknown error',H'00'

        ENDP

        END
