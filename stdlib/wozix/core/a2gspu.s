; ============================================================================
; a2gspu.s — A2GSPU card detection and coprocessor command dispatch
; ============================================================================
; Runtime helpers for offloading computation to the RP2350 card.
; All functions check hw_caps first and fall back to software if no card.
;
; Usage pattern:
;   JSR _gpu_detect         ; call once at startup (crt0 does this)
;   JSR _gpu_mul32          ; transparent: uses card if present, software if not
;
; Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>
; Licensed under GPL-3.0
; ============================================================================

        MACHINE 65816
        LONGA   ON
        LONGI   ON
        CASE    ON

; ── Card I/O addresses (slot 3 = $C0B0) ───────────────────────────
GPU_CMD         GEQU $C0B0
GPU_DATA_LO     GEQU $C0B1
GPU_DATA_HI     GEQU $C0B2
GPU_STATUS      GEQU $C0B3
GPU_SLOT_ID     GEQU $C0BF
GPU_PARAM       GEQU $C800     ; 256-byte parameter block
GPU_RESP        GEQU $C900     ; response data buffer

GPU_ID_BYTE     GEQU $A2       ; expected signature at SLOT_ID
GPU_BUSY        GEQU $01       ; status register busy bit

; ── Hardware capability flags ──────────────────────────────────────
HW_A2GSPU       GEQU $0001
HW_A2GSPU_USB   GEQU $0002
HW_A2GSPU_TLS   GEQU $0004
HW_A2GSPU_ETH   GEQU $0008

; ── Coprocessor commands ───────────────────────────────────────────
CMD_MUL32       GEQU $26
CMD_DIV32       GEQU $27
CMD_FP_OP       GEQU $28
CMD_MEMOP       GEQU $29
CMD_TEXTOP      GEQU $2A
CMD_COMPRESS    GEQU $2B
CMD_DNS         GEQU $2C
CMD_RNG         GEQU $24
CMD_SHA256      GEQU $25

; ============================================================================
; _gpu_detect — Probe for A2GSPU card, set hw_caps
; Called once from CRT startup. Sets _gpu_present and _hw_caps.
; ============================================================================
_gpu_detect START
        ENTRY

        STZ _hw_caps
        STZ _gpu_present

; Check slot 3 ID register
        SEP #$20
        LDA >GPU_SLOT_ID
        CMP #GPU_ID_BYTE
        REP #$20
        BNE _no_card

        LDA #HW_A2GSPU
        STA _hw_caps
        LDA #1
        STA _gpu_present
        RTL

_no_card
        RTL
        ENDP

; ============================================================================
; _gpu_cmd — Send a command with 16-bit data to the card
; Input: A = command byte, X = data16
; Waits for card not busy before sending.
; ============================================================================
_gpu_cmd START
        ENTRY

        PHA                     ; save command
        SEP #$20
_wait   LDA >GPU_STATUS
        BIT #GPU_BUSY
        BNE _wait
        REP #$20

; Write data low/high, then command (DATA_HI triggers execution)
        TXA
        SEP #$20
        STA >GPU_DATA_LO
        XBA
        STA >GPU_DATA_HI
        PLA                     ; restore command
        STA >GPU_CMD
        REP #$20
        RTL
        ENDP

; ============================================================================
; _gpu_param_write — Write bytes to card parameter block ($C800)
; Input: X = source pointer (in the caller's data bank), Y = byte count
;
; Restored for v3 (2026-12-15).  The v1/v2 body read the source with
; LDA (_src),Y, where _src was a DS word in this segment, not a direct-page
; pointer, so the read went through whatever direct-page word had that low
; byte; it also indexed with Y starting at the count, and PHK/PLB moved the
; data bank off the caller's.  v3's asmiigs rejects the (dp),Y form.  The
; pointer and count now live on the stack and the byte is read with
; (1,S),Y, which uses the caller's data bank.
; ============================================================================
_gpu_param_write START
        ENTRY

        PHY                     ; count          -> 3,S
        PHX                     ; source pointer -> 1,S
        LDY #0
_loop   TYA
        CMP 3,S
        BCS _done
        SEP #$20
        LDA (1,S),Y             ; byte from the source
        TYX
        STA >GPU_PARAM,X
        REP #$20
        INY
        BRA _loop
_done   PLX
        PLY
        RTL
        ENDP

; ============================================================================
; _gpu_mul32 — 32-bit multiply with card offload
; Input: param block bytes 0-3 = operand A, bytes 4-7 = operand B
; Output: param block bytes 0-7 = 64-bit result
; Falls back to software if no card.
; ============================================================================
_gpu_mul32 START
        ENTRY

        LDA _gpu_present
        BEQ _soft_mul32

; Card path
        LDA #CMD_MUL32
        LDX #0
        JSL _gpu_cmd
; Result is in response buffer
        RTL

; Software fallback — call rt.s ~MUL32
_soft_mul32
        ; TODO: call software multiply from rt.s
        RTL
        ENDP

; ============================================================================
; _gpu_fp_op — Single-precision float operation via card FPU
; Input: A = FP subcommand ($00=ADD..$11=F2I)
;        param block bytes 0-3 = operand A (IEEE 754 float)
;        param block bytes 4-7 = operand B (if binary op)
; Output: param block bytes 0-3 = result (IEEE 754 float)
; ============================================================================
_gpu_fp_op START
        ENTRY

        PHA                     ; save subcommand
        LDA _gpu_present
        BEQ _fp_nosup

; Write subcommand as data, FP_OP as command
        PLA
        TAX                     ; X = subcommand
        LDA #CMD_FP_OP
        JSL _gpu_cmd
        CLC                     ; success
        RTL

_fp_nosup
        PLA
        SEC                     ; no card — caller must handle
        RTL
        ENDP

; ============================================================================
; _gpu_sha256 — SHA-256 hash via card hardware
; Input: param block = data to hash (up to 256 bytes)
;        A = data length
; Output: response buffer bytes 0-31 = 32-byte SHA-256 digest
; ============================================================================
_gpu_sha256 START
        ENTRY

        LDA _gpu_present
        BEQ _sha_nosup

        TAX
        LDA #CMD_SHA256
        JSL _gpu_cmd
        CLC
        RTL

_sha_nosup
        SEC
        RTL
        ENDP

; ============================================================================
; _gpu_random — Hardware random bytes via card TRNG
; Input: A = byte count (max 256)
; Output: response buffer bytes 0..N-1 = random data
; ============================================================================
_gpu_random START
        ENTRY

        LDA _gpu_present
        BEQ _rng_nosup

        TAX
        LDA #CMD_RNG
        JSL _gpu_cmd
        CLC
        RTL

_rng_nosup
        SEC
        RTL
        ENDP

; ============================================================================
; Global state
; ============================================================================
; v1/v2 put these two words after the last ENDP, outside any segment, so no
; segment defined them and every reference above was an unresolved external.
; They now live in their own data segment and are exported (string.s and
; float.s import _gpu_present).
_gpu_state DATA
        EXPORT _hw_caps
        EXPORT _gpu_present
_hw_caps        DS 2            ; hardware capability bitmask
_gpu_present    DS 2            ; nonzero if A2GSPU detected
        ENDP

        END
