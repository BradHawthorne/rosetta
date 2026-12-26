# prim.io.iwm_serial_link — CANONICAL SPEC (IWM soft-switch bit-serial drive-control link)

**CANONICAL PRIMITIVE:** `prim.io.iwm_serial_link`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (the IWM ReadBit/WriteBit/SDCLINES
> primitives). Owned-redrawn. The lowest layer of a floppy driver: every higher routine (seek/recal/read)
> sits on this. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The Integrated Woz Machine (IWM) and the Sony-drive interface are controlled NOT by writing data registers but
by *touching* a bank of memory-mapped soft switches at `IWM = ph0off+$60` (slot-relative). The 16 switches are
paired CLR/SET lines: CA0/CA1/CA2 (the three drive-control "phase" address lines), LSTRB (latch strobe),
ENABLE1/2 (drive select), L6/L7 (the IWM read-data / mode / status select). A switch is asserted by a
zero-side-effect *read* of its address (the code uses `cmp >ADDR` to touch a switch WITHOUT disturbing the A
register — the canonical "tag the IWM control with a long CMP" idiom).

A **command byte** in A (`X X X X CA1 CA0 SEL CA2`) is *serialized onto the four control lines* by `SDCLINES`:
shift each control bit out of A into carry, and assert either the CLR or the SET switch for that line per the
bit. SEL additionally sets/clears bit 7 of the DISKREG ($E0C031) head-select latch. The bit pattern selects
WHICH drive-status line or WHICH control action the next operation addresses (e.g. `STEP0ADR`/`READYADR`/
`TK0ADR`/`EJCTADR` are encodings of this 4-bit address).

- **READ_BIT(addr):** set up the phase lines via SDCLINES, then `cmp >L6SET` (enter status-sense mode) and
  `lda >L7CLR` (read the IWM status register); rotate the high bit into carry. Carry = the sensed line (1=high).
  Leaves the IWM in status-sense mode (so a caller can poll repeatedly).
- **WRITE_BIT(addr):** SDCLINES, then PULSELSTB = `cmp >LSTRBSET` (raise LSTRB) / `cmp >LSTRBCLR` (lower it ~2us
  later — deliberately twice the spec minimum). The drive latches the addressed control action on the strobe.
- **IWM_sense / mode set:** the status register's bit 5 is the drive-timer-running flag; bit-banging the L6/L7
  switches reads it.

## DATA MODEL

The IWM register file as 16 paired soft switches at a slot-relative base; DISKREG (head-select + EN35) and
SLTROMSEL/CYAREG as the surrounding video/slot/speed context. No RAM state — the link is purely the switch bank.

## INVARIANTS

- a soft switch is asserted by a *bus access* to its address, not by a stored value; the access ITSELF is the
  command. `cmp >ADDR` (long) is used wherever the A register must be preserved across the touch.
- CA0/CA1 must be set BEFORE changing HDSEL (1->0) — ordering is load-bearing (SDCLINES does CA0CLR/CA1SET
  first, then CA2, then SEL/HDSEL).
- LSTRB pulse width >= 2us (the code asserts twice the spec to be safe).
- READ_BIT leaves the IWM in status-sense mode so polling loops re-read without re-issuing the address.
- the link is timing-sensitive but NOT cycle-locked here (the cycle-locked path is gcr_decode_6and2).

## EVIDENCE

read_bit/writebit/SDCLINES/IWM_sense/PULSELSTB in AD3.5.drivsubs; the IWM equates (CA0CLR..L7SET) in ad3.5.src.
The `cmp >switch` non-destructive-touch idiom recurs ~20x. Dated: ported from the generated driver core
02-Dec-88 RBM ("ported device specific hardware access routines from the generated driver core").

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver IWM control — GA/RBM (initial 03-Mar-88), JOA (4.x rework). (C) Apple 1988-1991.
occ. 1 in this piece. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

asm: an `_iwm_touch &switch` macro family (the non-destructive long-CMP touch) + `_iwm_read_bit`/`_iwm_write_bit`
parameterized by the 4-bit drive-control address; an emulator need never reproduce the IWM's analog signalling,
but the SWITCH MODEL is the contract any floppy-emulation surface must honor.
