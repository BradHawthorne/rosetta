;-----------------------------------------------------------------------------
; firmware_min.s - Minimal Apple IIgs bank-$FF firmware image (64KB)
;
; The PRIMARY, lowest-risk plain-ROM deliverable: a flat 64KB bank-$FF image the
; IIgs CPU executes directly.  A tiny cold-start stub lives at $FA00 and the 16
; native+emulation CPU vectors sit at $FFE0-$FFFF.  romiigs builds this with:
;
;   asmiigs  -o firmware_min.obj firmware_min.s
;   linkiigs --rom --rom-size 0x10000 --rom-fill 0xFF -f binary \
;            -o firmware_min.bin firmware_min.obj
;
; --rom + --rom-size 0x10000 makes linkiigs emit a flat 0x10000-byte buffer
; (output base 0, fill $FF), copying each ORG'd segment to offset == its
; assigned address.  The result is a ready-to-place bank-$FF image: splice it at
; ROM offset 0x30000 (256K) or 0x10000 (128K) and the reset vector lands at the
; bank's $FFFC.
;
; ASSEMBLER NOTES (verified against the real asmiigs.exe, 2026-06-21):
;   * `dc i2` takes ONE value per line.  A comma list ('dc i2'$a,$b'') silently
;     keeps only the first value -- every vector is therefore its own line.
;   * Build-time -D overrides must be 0xNNNN or decimal; a `$`-prefixed value
;     parses as 0.  The default targets below use in-source `equ $FA00` style so
;     the template assembles stand-alone (no -D required) for the build gate.
;
; OVERRIDABLE TARGETS (-D, all 0xNNNN/decimal):
;   RESET_TARGET   emulation RESET vector ($FFFC)         default $FA00
;   IRQ_TARGET     IRQ/BRK/COP/ABORT handler              default $FA06
;   NMI_TARGET     NMI handler                            default $FA07
;-----------------------------------------------------------------------------

        MACHINE 65816
        LONGA   ON
        LONGI   ON

; --- Overridable vector targets ----------------------------------------------
;   Each guard skips its in-source default when the symbol was pre-defined with
;   -D (0xNNNN/decimal), so a firmware build can retarget the vectors at the
;   real handler addresses without editing this template.
        AIF     DEF(RESET_TARGET),have_reset
RESET_TARGET equ $FA00
have_reset ANOP
        AIF     DEF(IRQ_TARGET),have_irq
IRQ_TARGET equ $FA06
have_irq ANOP
        AIF     DEF(NMI_TARGET),have_nmi
NMI_TARGET equ $FA07
have_nmi ANOP

; --- Cold-start stub ---------------------------------------------------------
;   A real future-OS firmware replaces this with its bring-up; the stub exists
;   so the default image is self-consistent (valid reset target, halts cleanly).
        PROC    BankFF
        ORG     $FA00
ColdStart ENTRY                 ; $FA00 -- power-on / RESET lands here
        sei                     ;   mask IRQs
        clc
        xce                     ;   to native; ROM bring-up continues from here
        jmp ColdStart           ;   stub: spin (replace with real bring-up)
IRQBRK  ENTRY                   ; $FA06 -- IRQ/BRK/COP/ABORT
        rti
NMI     ENTRY                   ; $FA07 -- NMI
        rti
        ENDP

; --- CPU vectors: native $FFE0-$FFEF, emulation $FFF0-$FFFF ------------------
;   One `dc i2` per word (see assembler note above).
        PROC    Vectors
        ORG     $FFE0
        dc i2'$0000'            ; $FFE0  (reserved)
        dc i2'$0000'            ; $FFE2  (reserved)
        dc i2'IRQ_TARGET'       ; $FFE4  native COP
        dc i2'IRQ_TARGET'       ; $FFE6  native BRK
        dc i2'IRQ_TARGET'       ; $FFE8  native ABORT
        dc i2'NMI_TARGET'       ; $FFEA  native NMI
        dc i2'$0000'            ; $FFEC  (reserved)
        dc i2'IRQ_TARGET'       ; $FFEE  native IRQ
        dc i2'$0000'            ; $FFF0  (reserved)
        dc i2'$0000'            ; $FFF2  (reserved)
        dc i2'IRQ_TARGET'       ; $FFF4  emulation COP
        dc i2'$0000'            ; $FFF6  (reserved)
        dc i2'IRQ_TARGET'       ; $FFF8  emulation ABORT
        dc i2'NMI_TARGET'       ; $FFFA  emulation NMI
        dc i2'RESET_TARGET'     ; $FFFC  emulation RESET  <- CPU power-on entry
        dc i2'IRQ_TARGET'       ; $FFFE  emulation IRQ/BRK
        ENDP
        END
