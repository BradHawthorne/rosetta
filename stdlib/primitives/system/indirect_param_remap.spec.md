# prim.system.indirect_param_remap — CANONICAL SPEC (logical-ID -> physical-slot indirection table)

**CANONICAL PRIMITIVE:** `prim.system.indirect_param_remap`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Misc Toolset BParam access (Steven Glass,
> 10-Sep-88). Owned-redrawn. The idiom that lets a STABLE public parameter-ID survive a change in
> the underlying PHYSICAL storage layout: every access indexes a small remap table FIRST
> (logicalID -> physicalOffset), then touches the store. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A public API exposes a flat namespace of logical parameter IDs (0..255). The backing store (here the
128-byte battery RAM) has its OWN physical layout that may diverge from the public IDs (because the
physical layout is constrained by firmware/hardware or by historical compatibility). Every Read/Write
does: `physOffset = RemapTable[logicalID & $FF]` (a single byte-indexed load, masked to one byte), then
accesses `Store[physOffset]`. The remap table is mostly identity (entry i = i) with a SPARSE set of
intentional swaps where the public ID and the physical slot disagree — each swap is a documented
compatibility decision, not an accident.

The canonical example: public BParam $21 ("Slot 1") maps to physical $58, because the AppleTalk
reconfiguration moved slot-1's real storage but the published param-ID $21 had to keep working — the
remap absorbs the move so no caller changes. Double-click ($2E) and cursor-flash ($2F) are similarly
cross-wired. The table is the SINGLE point where a physical relayout is absorbed.

## DATA MODEL

- RemapTable: byte[256], entry = the physical offset for that logical ID (identity except the
  documented swaps); the index is masked to one byte (the table is exactly 256 wide).
- Store: the physical byte array (battery-RAM buffer, mirrored in RAM, written-back on change).
- access = `Store[ RemapTable[logicalID & $FF] & $FF ]`.

## INVARIANTS

- the public logical-ID namespace is FROZEN (additive-only): a new param appends a new logical ID with a
  new physical slot; an existing ID's physical mapping changes ONLY to absorb a hardware relayout, never
  to repurpose the ID's MEANING.
- the index is masked to one byte on BOTH the table lookup and the store access (the 14-Sep-88 fix:
  the table entry is one byte wide, so the result must be masked).
- every non-identity entry is a DOCUMENTED compatibility decision (slot-1->$58 for AppleTalk) — the table
  is the audit trail of physical-vs-logical divergence.
- a write goes through the remap then writes-back the whole store (the firmware can't error on write, so
  no error is returned — the access is fire-and-forget after the remap).

## EVIDENCE

misc.tools.asm WriteBParam/ReadBParam: `lda parmIndex / and #$00FF / tax / lda BParamIndexToTable,x /
and #$00FF / tax / ...BramBuffer,x`. The BParamIndexToTable is the 256-byte DC.B table — identity
except `$21->$58` (commented "Fake Slot 1" + the 17-Oct-88 AppleTalk note), `$2E->$3A` (Double Click),
`$2F->$2E` (Cursor Flash), and the layout/language/eject cross-wirings. The 10-Sep-88 SEG change-log
entry ("Index number is directed through table, rather than being actual memory location") is the
dated origin of the indirection. 14-Sep-88: "Table index is only one byte wide so I mask result."

## PROVENANCE

GS/OS 6.0.1 Misc Toolset misc.tools.asm BParamIndexToTable/Read/WriteBParam — Steven Glass (SEG), the
indirection added 10-Sep-88; Ray Montagne (RBM) the original direct access. (C) Apple 1985-1988.
occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a remap-then-access wrapper {logicalID -> physicalOffset -> store}. Reusable wherever a
published GS/OS param-ID must keep working over a relayout of the backing
store (the additive-never-subtractive guarantee made a data structure).
