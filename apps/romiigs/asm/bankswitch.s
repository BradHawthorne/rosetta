;-----------------------------------------------------------------------------
; bankswitch.s - ROM5 extended-bank select trampoline (512KB / 1MB), 65816
;
; Assembled to raw bytes by romiigs RomPacker (BuildRunner, format="binary"),
; asserted <= BANK_SWITCH_SIZE (256) and 0xEA-padded.  EXTENDED/MAX only;
; lowest priority (standard FC-FF ROMs never include this region).
;
; Bank-switch contract (corrects the old stub, which WRONGLY *read* $C0B0):
;   $C0B0  WRITE-ONLY bank-select register
;            bits 4..2 = extended-bank set, bits 1..0 = standard bank (FC..FF)
;   $C0B1  WRITE-ONLY 1MB write-enable (MAX only)
;   The CPLD/GAL decodes A17-A19 from the latched bank in hardware; software
;   only writes the register here.  No read-modify-write -- the register is
;   write-only, so we form the full byte in A and store it.
;
; ABI:
;   SelectBank : enter 8-bit A = desired bank byte (bits4-2 ext set, bits1-0
;                std bank); writes it to $C0B0.  A/flags preserved across.
;   Enable1MB  : MAX only; arms $C0B1 so the upper 512KB is reachable.
;
; NOTE: functional validation needs hardware/emulation with the matching CPLD
; decode (boot-gate, DEFERRED).  Structural gate: assembles clean, size<=256.
;-----------------------------------------------------------------------------

        MACHINE 65816
        LONGA   OFF
        LONGI   OFF

BANK_SELECT     equ $C0B0           ; write-only bank-select register
BANK_WREN_1M    equ $C0B1           ; write-only 1MB write-enable (MAX only)

        PROC    BankSwitch

Start   ENTRY

; --- SelectBank(A = bank byte) ----------------------------------------------
SelectBank ENTRY
        php                         ; save caller flags / M,X widths
        sep  #$20                   ; 8-bit A for the register write
        sta  >BANK_SELECT           ; latch the bank (long addr: $C0B0 lives in
        plp                         ;   bank 0; force bank-0 access via the long
        rtl                         ;   store so DBR is irrelevant)

; --- Enable1MB() : arm the 1MB write-enable (MAX personality) ----------------
Enable1MB ENTRY
        php
        sep  #$20
        lda  #$01                   ; any non-zero arms WREN per spec
        sta  >BANK_WREN_1M
        plp
        rtl

        ENDP
        END
