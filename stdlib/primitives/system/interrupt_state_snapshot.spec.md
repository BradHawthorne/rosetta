# prim.system.interrupt_state_snapshot — CANONICAL SPEC (bounded version-tolerant system-variable snapshot)

**CANONICAL PRIMITIVE:** `prim.system.interrupt_state_snapshot`
**TAGS:** `{level: structural, form: asm}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Misc Toolset Get/SetInterruptState
> (InterruptState.asm, 24-Nov-88). Owned-redrawn. A bounded, forward-compatible save/restore of a
> contiguous window of the system interrupt variables in bank $E1: copy MIN(callerBytes, recordSize)
> bytes either direction, so an old caller with a small record still works against a newer (larger)
> system record. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The interrupt state is a contiguous block of system variables in bank $E1 (from irq_A to AVal — the
saved registers + IRQ scratch). The record size is `IntStateRecSize = AVal - irq_A` (a fixed assembly
constant, returned by GetIntStateRecSize so a caller can size its buffer at runtime).

GET(recPtr, bytesDesired): clamp the count `y = MIN(bytesDesired, IntStateRecSize)`, set DBR to $E1, and
copy `y` bytes from `irq_A` (absolute) to `[recPtr]` (the caller's record), high-to-low (`dey ... bpl`).
SET(recPtr, bytesDesired): the symmetric inverse — copy `MIN(bytesDesired, recSize)` bytes from the
caller's record back into the $E1 interrupt variables. Both run via a stack-relative DP frame
(phd/tsc/tcd) and exit through the toolbox EndCall.

The clamp is the load-bearing trait: a caller passes how many bytes IT understands; the routine never
copies past either the caller's buffer OR the system record, so a binary built against an OLD (smaller)
record layout still gets a valid prefix from a NEWER system — forward/backward compatible by construction.

## DATA MODEL

- the system record: bytes [irq_A .. AVal) in bank $E1 (saved A/X/Y/P + IRQ state scratch).
- IntStateRecSize: the assembly constant AVal-irq_A (the canonical record length).
- caller args: recPtr:LONG (their buffer), bytesDesired:WORD (how many they want / have).
- the copy is byte-wide, count = MIN(bytesDesired, IntStateRecSize), bank=$E1.

## INVARIANTS

- the count is CLAMPED to MIN(callerBytes, recordSize) on BOTH get and set — never overrun the caller's
  buffer nor the system record (the forward-compat guarantee).
- the routine fixes DBR to $E1 (the system bank) for the duration and restores it (pea $e1e1/plb/plb,
  then plb) — the source/dest bank is hardwired to where the IRQ variables live.
- GetIntStateRecSize returns the canonical size so a caller can allocate exactly the right buffer (the
  version-negotiation handshake: ask the size, then get/set that many).
- the copy is byte-granular high-to-low (a partial copy of any length is well-defined as a prefix).
- it is a pure data move (no interpretation of the bytes) — the meaning of the window is the system's;
  the primitive only bounds-and-copies.

## EVIDENCE

InterruptState.asm GetInterruptState: `ldy BytesDesired / cpy #IntStateRecSize / bcc @1 / ldy
#IntStateRecSize` (the clamp) then `@1: dey ... lda |irq_A,y / sta [StateRecPtr],y / dey / bpl Loop`
(the bounded high-to-low copy), `pea #$e1e1/plb/plb` (DBR=$E1). SetInterruptState is the byte-swapped
inverse (`lda [StateRecPtr],y / sta |irq_a,y`). GetIntStateRecSize: `lda #IntStateRecSize`. IntStateRec
Size equ AVal-irq_A is the file constant. Added 24-Nov-88 (the call-table dates).

## PROVENANCE

GS/OS 6.0.1 Misc Toolset InterruptState.asm — Apple (added 24-Nov-88; the toolset call table credits the
Misc Tools team, RBM/SEG/Mensch). (C) Apple 1988. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — `system/interrupt_state_snapshot.macros.asm`

asm: `_StateSnapGet &recPtr,&n` / `_StateSnapSet &recPtr,&n` — clamp n to the record size, set DBR to the
system bank, bounded byte copy. House MACRO; INPUT recPtr (dp-long) + n (word); CLOBBERS A,Y,DBR
(restored). The version-tolerant clamp is the parameter the macro enforces.

---
