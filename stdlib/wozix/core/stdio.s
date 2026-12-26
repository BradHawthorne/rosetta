; ============================================================================
; stdio.s — Buffered FILE I/O and printf engine
; ============================================================================
; Implements the core of C stdio and Pascal file I/O. Uses 512-byte buffers
; per FILE stream to minimize syscall overhead (critical at 2.8MHz).
;
; Buffering modes:
;   _IOFBF (0) — fully buffered (files): flush on buffer full or fclose
;   _IOLBF (1) — line buffered (stdout): flush on '\n' or buffer full
;   _IONBF (2) — unbuffered (stderr): write immediately
;
; Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>
; Licensed under the MIT License
; ============================================================================

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

        IMPORT _open
        IMPORT _close
        IMPORT _read
        IMPORT _write
        IMPORT _lseek
        IMPORT _malloc
        IMPORT _free
        IMPORT _strlen
        IMPORT _fmt_putchar
        IMPORT _fmt_puts
        IMPORT _fmt_uint16
        IMPORT _fmt_int16
        IMPORT _fmt_uint32
        IMPORT _fmt_hex16
        IMPORT _fmt_char
        IMPORT _fmt_cb
        IMPORT _fmt_ctx
        IMPORT _fmt_count
        IMPORT _fmt_val32

; ── FILE structure offsets ─────────────────────────────────────────
; Must match stdio.h FILE struct layout
F_FD        GEQU 0              ; int fd
F_FLAGS     GEQU 2              ; int flags
F_BUF       GEQU 4              ; char *buf
F_BUFSZ     GEQU 6              ; int buf_size
F_BUFPOS    GEQU 8              ; int buf_pos
F_BUFLEN    GEQU 10             ; int buf_len
F_BUFMODE   GEQU 12             ; int buf_mode
F_SIZE      GEQU 14             ; total FILE struct size

; FILE flags
FF_READ     GEQU $0001
FF_WRITE    GEQU $0002
FF_EOF      GEQU $0004
FF_ERR      GEQU $0008
FF_MYBUF    GEQU $0010          ; we allocated the buffer (free on close)

; Buffer sizes
BUFSIZ      GEQU 512
_IOFBF      GEQU 0
_IOLBF      GEQU 1
_IONBF      GEQU 2

; ============================================================================
; _stdio_init — Initialize stdin, stdout, stderr
; Called by crt0/prt0 at startup.
; ============================================================================
_stdio_init START
        ENTRY

; stdin: fd=0, read, line-buffered
        LDA #0
        STA _stdin+F_FD
        LDA #FF_READ
        STA _stdin+F_FLAGS
        LDA #_stdin_buf
        STA _stdin+F_BUF
        LDA #BUFSIZ
        STA _stdin+F_BUFSZ
        STZ _stdin+F_BUFPOS
        STZ _stdin+F_BUFLEN
        LDA #_IOLBF
        STA _stdin+F_BUFMODE

; stdout: fd=1, write, line-buffered
        LDA #1
        STA _stdout+F_FD
        LDA #FF_WRITE
        STA _stdout+F_FLAGS
        LDA #_stdout_buf
        STA _stdout+F_BUF
        LDA #BUFSIZ
        STA _stdout+F_BUFSZ
        STZ _stdout+F_BUFPOS
        STZ _stdout+F_BUFLEN
        LDA #_IOLBF
        STA _stdout+F_BUFMODE

; stderr: fd=2, write, unbuffered
        LDA #2
        STA _stderr+F_FD
        LDA #FF_WRITE
        STA _stderr+F_FLAGS
        LDA #_stderr_buf
        STA _stderr+F_BUF
        LDA #1                  ; tiny buffer for unbuffered mode
        STA _stderr+F_BUFSZ
        STZ _stderr+F_BUFPOS
        STZ _stderr+F_BUFLEN
        LDA #_IONBF
        STA _stderr+F_BUFMODE

; Store pointers
        LDA #_stdin
        STA _stdin_ptr
        LDA #_stdout
        STA _stdout_ptr
        LDA #_stderr
        STA _stderr_ptr

        RTL
        ENDP

; ============================================================================
; _fputc — Write one character to FILE
; Input: A = character, X = FILE pointer
; ============================================================================
_fputc  START
        ENTRY

        STA _ch
        STX _fp

; Check unbuffered
        LDA F_BUFMODE,X
        CMP #_IONBF
        BEQ _unbuf

; Buffered: store char in buffer
        LDY F_BUFPOS,X
        LDA F_BUF,X
        STA _bptr
        LDA _ch
        SEP #$20
        STA (_bptr),Y
        REP #$20
        INY
        TYA
        STA F_BUFPOS,X

; Check if buffer full
        CMP F_BUFSZ,X
        BCS _flush_it

; Check line-buffered: flush on '\n'
        LDA F_BUFMODE,X
        CMP #_IOLBF
        BNE _done
        LDA _ch
        AND #$00FF
        CMP #$0A                ; '\n'
        BEQ _flush_it

_done   LDA _ch
        AND #$00FF
        RTL

_unbuf
; Write directly via syscall
        LDA F_FD,X
        ; A = fd
        LDX #_ch               ; X = buffer (address of our char)
        LDY #1                  ; Y = count
        JSL _write
        LDA _ch
        AND #$00FF
        RTL

_flush_it
        LDX _fp
        JSL _fflush_internal
        LDA _ch
        AND #$00FF
        RTL

_ch     DS 2
_fp     DS 2
_bptr   DS 2
        ENDP

; ============================================================================
; _fflush — Flush FILE write buffer
; Input: A = FILE pointer
; ============================================================================
_fflush START
        ENTRY
        TAX
        JSL _fflush_internal
        RTL
        ENDP

_fflush_internal START
        ENTRY

; X = FILE pointer
        LDA F_BUFPOS,X
        BEQ _nothing            ; nothing to flush

        STA _cnt
        LDA F_FD,X
        STA _fd
        LDA F_BUF,X
        STA _buf

; Write buffer contents
        LDA _fd
        LDX _buf
        LDY _cnt
        JSL _write

; Reset buffer position
        LDX _fp2
        STZ F_BUFPOS,X

_nothing
        RTL

_fd     DS 2
_buf    DS 2
_cnt    DS 2
_fp2    DS 2
        ENDP

; ============================================================================
; _fgetc — Read one character from FILE
; Input: A = FILE pointer
; Output: A = character, or -1 (EOF)
; ============================================================================
_fgetc  START
        ENTRY

        TAX
        STX _fp

; Check if buffer has data
        LDA F_BUFPOS,X
        CMP F_BUFLEN,X
        BCC _from_buf

; Buffer empty — refill from fd
        LDA F_FD,X
        STA _fd
        LDA F_BUF,X
        STA _buf
        LDA F_BUFSZ,X
        STA _cnt

        LDA _fd
        LDX _buf
        LDY _cnt
        JSL _read
        CMP #0
        BEQ _eof
        BCC _eof                ; error

; Store bytes read
        LDX _fp
        STA F_BUFLEN,X
        STZ F_BUFPOS,X

_from_buf
        LDY F_BUFPOS,X
        LDA F_BUF,X
        STA _bptr
        LDA (_bptr),Y
        AND #$00FF
        INY
        TYA
        LDX _fp
        STA F_BUFPOS,X
        LDA (_bptr)             ; reload char (Y changed)
        ; TODO: fix — need to reload from correct position
        AND #$00FF
        RTL

_eof    LDX _fp
        LDA F_FLAGS,X
        ORA #FF_EOF
        STA F_FLAGS,X
        LDA #$FFFF              ; EOF
        RTL

_fp     DS 2
_fd     DS 2
_buf    DS 2
_cnt    DS 2
_bptr   DS 2
        ENDP

; ============================================================================
; _printf — Formatted output to stdout
; Uses fmt.s formatting engine with _fputc as the callback.
; Input: format string pointer on stack, varargs after it
; ============================================================================
; NOTE: Full printf with varargs requires stack walking. This is a simplified
; version — the real implementation will be in C via cciigs for complexity
; management, calling the assembly formatters in fmt.s.
;
; For the initial bootstrap, a minimal _puts_stdout suffices:

_puts_stdout START
        ENTRY
; Input: A = string pointer
; Output: string written to stdout
        STA _sp
        LDY #0
_loop   LDA (_sp),Y
        AND #$00FF
        BEQ _done
        PHA
        LDX #_stdout
        PLA
        JSL _fputc
        INY
        BRA _loop
_done
; Flush stdout
        LDA #_stdout
        JSL _fflush
        RTL

_sp     DS 2
        ENDP

; ============================================================================
; Standard FILE structs and buffers
; ============================================================================
_stdin      DS F_SIZE
_stdout     DS F_SIZE
_stderr     DS F_SIZE

_stdin_buf  DS BUFSIZ
_stdout_buf DS BUFSIZ
_stderr_buf DS 4                ; stderr is unbuffered, minimal buffer

; Pointers (C code references these: extern FILE *stdin, *stdout, *stderr)
_stdin_ptr  ENTRY
            DS 2
_stdout_ptr ENTRY
            DS 2
_stderr_ptr ENTRY
            DS 2

        END
