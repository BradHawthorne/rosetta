# prim.io.internal_external_slot_decode -- CANONICAL SPEC (GS internal/external slot ownership classify + path fork)

**CANONICAL PRIMITIVE:** `prim.io.internal_external_slot_decode`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk5.25 driver (startup slot classification +
> status write-protect-sense path fork). Owned-redrawn. On the IIgs a slot can be served by motherboard
> ('internal') firmware/hardware or by a physical card ('external'); the driver classifies the slot via the
> Slot-ROM-Select register and forks its hardware-access sequence accordingly. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The IIgs `sltromsel` register ($E1C02D) holds one bit per slot: set = the slot is mapped to its EXTERNAL card
ROM, clear = the INTERNAL motherboard emulation owns it. The Disk-II hardware behaves subtly differently in the
two cases, so the driver must know which it is.

1. **classify (startup):** load `sltromsel`; shift it right (slot+1) times in 16-bit M so the target slot's
   ownership bit falls into the carry. carry set => EXTERNAL: OR the DIB slot field with $0008 (the
   internal/external flag bit). carry clear => internal, leave the DIB slot field as the bare 0-7 number.
   (2-Apr-93 JCM: the bare slot number is written back FIRST and the int/ext bit set only after scanning, so a
   P8 round-trip does not strand the bit.)
2. **path fork (write-protect sense, status call):** test the DIB slot field's bit-3 (the int/ext flag):
   - EXTERNAL (real Disk][ controller): motor-on; pulse Q6H then Q7L to latch the write-protect status into the
     shift register; read it (bit 7 = WP); motor-off. A short, direct sequence.
   - INTERNAL (motherboard IWM emulation): a longer dance is required -- read the live status first, and only if
     the motor is OFF, momentarily disable the 1-second motor-off timer (write $04 to Q6H side), turn the motor
     on, sense WP, turn the motor off, spin-wait for the motor to actually stop, then restore the timer. The
     internal IWM needs the motor genuinely spinning to give a valid WP read.
3. **commit:** the sensed WP bit is folded into the device status word (bit 2).

## DATA MODEL

`sltromsel` ($E1C02D), the per-slot ownership bit, the DIB slot field (low 3 bits = slot, bit 3 = int/ext
flag), the slot*16 softswitch base, the motor-off-timer control ($04 to Q6H), the WP status bit.

## INVARIANTS

- slot ownership is DATA in sltromsel, one bit per slot; the driver reads it, never assumes.
- the int/ext flag is stored as DIB-slot bit 3, ADDITIVE over the bare 0-7 slot number (so the slot number
  survives masking with $07).
- the int/ext bit must be (re)derived after any P8/GS mode round-trip -- a stale bit strands a card-attached
  drive (the 2-Apr-93 JCM fix: clear it on each scan, re-set after).
- the WP-sense HARDWARE PATH forks on int/ext: external is direct; internal must momentarily defeat the
  motor-off timer and spin the motor to get a valid sense (the internal IWM emulation requires real rotation).
- the whole sequence runs in 8-bit M against the slot*16-indexed IWM softswitches.

## EVIDENCE

check_int_ext loop (`lsr a / dey / bpl`) on `>sltromsel` then `ora #$0008` into the DIB slot field at
AppleDisk5.25.src ~1546-1558. The WP-sense fork at status @store_wp: `bit #%00001000 / bne @external`, the
internal branch's motor-timer dance (`lda #%00000100 / sta >q6h,x` ... `@wait` motor-stop spin), the external
branch's direct `motoron / q6h / q7l / motoroff` at ~2266-2301. The JCM 2-Apr-93 'clear int/ext as we scan'
note in the revision history.

## PROVENANCE

GS/OS 6.0.1 AppleDisk5.25 driver startup/status -- Ray Montagne (RBM, original int/ext + WP paths), Jean-Charles
Mourey (JCM, the P8-round-trip slot-clear fix 2-Apr-93). (C) Apple 1987-1993. occ. 1 in this piece. MODE-S; no
Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

asm: a `_slot_int_ext` classifier (sltromsel shift -> flag) + a `_wp_sense` routine that forks its softswitch
sequence on the flag. The classify is generic IIgs slot-ownership; the WP fork is the Disk][ instance.


---
