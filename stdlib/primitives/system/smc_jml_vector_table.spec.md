# prim.system.smc_jml_vector_table — CANONICAL SPEC (self-modifying JML-splice vector table)

**CANONICAL PRIMITIVE:** `prim.system.smc_jml_vector_table`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Misc Toolset Set/GetVector + the heartbeat/
> keyboard JMP installs. Owned-redrawn. The IIgs vector-table idiom where a dispatch slot is not a
> data pointer but an EXECUTABLE `JML abslong` instruction patched IN PLACE — set = splice the $5C
> opcode + 24-bit target into the slot; get = read the target back out, skipping the opcode byte. No
> byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A fixed array of 4-byte slots, each holding one 65816 `JML` (long jump) instruction: `[ $5C, addr_lo,
addr_mid, addr_hi ]`. The slot is REACHED by execution (a `jmp Dispatch1,x` style entry runs the slot's
JML), so the slot must always be a valid instruction, never a half-written pointer.

SET(refNum, target): index = refNum*4; with IRQ disabled (the slot may be live), write the 4 bytes as
TWO aligned stores that keep the slot momentarily consistent: store `(target_lo & $FF00) | $005C` into
slot+0 (the opcode byte $5C in the low byte, target bits 0-7 in the high byte of the same word), then
store `target bits 8-23` into slot+2. So the opcode and the low address byte are written in ONE 16-bit
store, and the rest in a second — the slot is never observed with a stale opcode.

GET(refNum): index = refNum*4; read slot+1 (skip the $5C opcode) as the low word of the address and
slot+3 (masked to a byte) as the bank — reconstructing the 24-bit target. IRQ-disabled because the
slot is shared with the firmware that may dispatch through it.

The SAME splice appears for installing an IRQ handler (SetHeart writes `JML Irq_Heart` into Irq_VBL;
EnblKbd writes `JML KeyTask` into the keyboard task header) — the opcode-in-low-byte / addr-in-rest
splice is the reusable kernel.

## DATA MODEL

- slot: 4 bytes = { $5C (JML opcode), addr[0..7], addr[8..15], addr[16..23] }.
- the table base + a fixed stride 4; refNum is the slot index; no bounds check in the shipping path
  (the 23-Feb-89 Mensch change REMOVED the bounds check — callers are trusted).
- the splice writes: word@slot+0 = `(addrLo<<8)|$5C`; word@slot+2 = addr[8..23].

## INVARIANTS

- the slot is EXECUTABLE at all times — the write order ($5C+lo together, then mid/hi) means a
  concurrent dispatch never runs a torn instruction; IRQ-disabled makes it atomic regardless.
- GET skips the opcode byte (reads slot+1/+3), so SET and GET are exact inverses on the 24-bit address.
- the access is IRQ-bracketed (the 26-Jul-88 SEG fix: disable interrupts during vector access — a torn
  vector is a crash).
- bounds-checking was intentionally removed (23-Feb-89 Mensch) — the public contract trusts refNum;
  an owned re-impl that ADDS a bounds check is additive-safe but changes timing, so keep it optional.
- this is distinct from a pointer table: the slot is reached by EXECUTION, so it must hold a real JML,
  not a bare address (that is why the $5C is spliced, not just the address stored).

## EVIDENCE

misc.tools.asm SetVector: `lda NewAdr-1+1,s / and #$FF00 / ora #$005C / sta Dispatch1,x` then `lda
NewAdr+1+1,s / sta Dispatch1+2,x` — the opcode+lo splice then mid/hi. GetVector reads `Dispatch1+1,x`
(skip opcode) and `Dispatch1+3,x and #$00FF`. SetHeart's `ora #$005C ... sta Irq_VBL` and EnblKbd's
`ora #$005C ... sta KeyTaskJmp` are the same splice for IRQ installs. The 26-Jul-88 (IRQ-bracket) and
23-Feb-89 (bounds removed) change-log entries attach.

## PROVENANCE

GS/OS 6.0.1 Misc Toolset misc.tools.asm Set/GetVector + SetHeart/EnblKbd — Ray Montagne (RBM, original),
Steven Glass (SEG, IRQ-bracket 26-Jul-88), Mensch (bounds removed 23-Feb-89). (C) Apple 1985-1989.
occ. 1 (the splice recurs 3x in-file). MODE-S; no Apple code copied.

## IMPL (LAYER 2) — `system/smc_jml_vector_table.macros.asm`

asm: `_SmcVectorSet &tbl,&idx,&target` (splice $5C+addr, IRQ-bracketed) + `_SmcVectorGet &tbl,&idx`
(read addr skipping opcode). House MACRO form; INPUT idx in A or immediate, target as a long; CLOBBERS
A,X; assumes 16-bit m. The asm kernel is the deliverable (hot, executable-slot splice — not a C idiom).

---
