# prim.io.slot_internal_external_select -- CANONICAL SPEC (per-slot internal-vs-external ROM arbitration via the slot-ROM-select register)

**CANONICAL PRIMITIVE:** prim.io.slot_internal_external_select
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 MIDI Tool Set slot check (midi.device.aii; SltROMSel = $E1C02D). Owned-redrawn. The contract by which a driver verifies that a given slot is set to the internal-ROM or external-card configuration it requires. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The IIgs has a slot-ROM-select register (SltROMSel, $E1C02D): bit S is 0 if slot S uses the INTERNAL (built-in) ROM/firmware, 1 if it uses the EXTERNAL (card) ROM. Bits 0 and 3 are forced (cannot be set -- the slotmask for those slots is %00000000). To arbitrate a slot:
1. From the device record, read the requested internal(0)/external(1) flag; LSR it so CARRY = (external requested).
2. Read the requested slot number, index a per-slot MASK table (slotmasks[slot] = the single bit for that slot, or 0 for slots 0/3 that can't be set externally).
3. AND the live SltROMSel by that mask in 8-bit mode (this isolates the slot's current internal/external bit), setting Z = (slot is internal).
4. Decide: if external was requested (carry set) and the slot bit is set -> OK (external). If internal was requested (carry clear) and the slot bit is 0 (Z set) -> OK (internal). Any mismatch -> miDevSlotBusy / slot-not-available.

## DATA MODEL

- SltROMSel ($E1C02D): the 8-bit slot-select register (bit per slot, 0=internal, 1=external).
- slotmasks[8]: the per-slot single-bit mask; slots 0 and 3 = %00000000 (unsettable external).
- the request: slot# + an internal(0)/external(1) flag from the device record.

## INVARIANTS

- the AND-with-slotmask is done in 8-bit accumulator mode (the register is byte-wide) and within a data-bank-set-to-current bracket.
- slots 0 and 3 have a ZERO mask -> an external request for them can never match (always internal) -- a built-in invariant, not a runtime check.
- the carry (from the LSR of the request flag) and the Z (from the AND) together encode the 4-way match/mismatch; both flags are load-bearing and must be preserved across the AND.
- a mismatch returns miDevSlotBusy WITHOUT loading the driver -- arbitration precedes commitment.

## EVIDENCE

slotok in installdriver: lda [s_driverrec],y gets int/ext, lsr a (carry=external), lda [s_driverrec] gets slot, tax, then sep #$20 / lda SltROMSel / and slotmasks,x / rep #$20, then bcs slotextern / beq slotok / else sloterr (miDevSlotBusy). The slotmasks DC.B table has %00000000 for slots 0 and 3 with the comment 'can't set bit 0' / 'can't set bit 3'. Don Marsh's 11-Aug-88 note removed a +2 dpage reference here (a load-path detail), confirming the slot-check stack discipline was tuned.

## PROVENANCE

GS/OS 6.0.1 MIDI Tool Set midi.device.aii -- Don Marsh (DM 1987-88). occ.1. MODE-S; no Apple code copied. $C02D SltROMSel + the per-slot select semantics are IIgs hardware facts. Cross-ref prim.io.firmware_native_bridge (slot-space sibling, occ-bump).

## IMPL (LAYER 2) -- ON DEMAND

asm: a slot_select_ok(slot, want_external)->bool macro that masks SltROMSel by a per-slot table and matches against the request. Any peripheral card claiming a slot's $Cn00 space must honor this same arbitration as the semantics it obeys.
