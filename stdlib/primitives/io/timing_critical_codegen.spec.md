# prim.io.timing_critical_codegen — CANONICAL SPEC (page-crossing-critical code layout for cycle-exact inner loops)

**CANONICAL PRIMITIVE:** `prim.io.timing_critical_codegen`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (the bank-1 Direct_Read TEMPORG layout
> + DS.B padding + the table-ordering warnings). Owned-redrawn. A real-time decoder whose CORRECTNESS depends on
> WHERE its code and tables land in memory — the assembler is steered with absolute origins + pad bytes so the
> cycle-sensitive page crossings fall in the right place. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The GCR direct-read inner loop (gcr_decode_6and2) is cycle-counted: the work between two disk-byte reads must fit
one bit-cell. On the 65816, an instruction that CROSSES a page boundary costs an extra cycle, and indexed loads
from the nibble tables (ASHIFT/BSHIFT/CSHIFT/DNIBTAB) are position-sensitive. So the routine is laid out with
DELIBERATE memory placement, not left to the assembler:

1. **TEMPORG / absolute origin:** the bank-1 segment is assembled at a fixed origin (`temporg $01bc00`,
   bank1_org), and copied there at startup (copy_to_bank1). The code RUNS at a known address so the table
   alignments are determined.
2. **page-end-aligned tables:** DNIBTAB is `EQU *-$96` and placed so the valid codes ($96..$FF) span exactly to a
   page end — `LDA DNIBTAB,X` then never crosses a page within the valid range.
3. **DS.B pad bytes:** explicit `DS.B $18` / `DS.B 15` pads are inserted "to put pgcross in right place" — they
   shift the inner loop so its hot instructions and the @PG1LOOP/@DRCHK page transition land where the cycle
   budget allows. The source WARNS that changing the routine's length requires re-tuning the pads.
4. **strict table order:** the comment mandates ASHIFT, BSHIFT, DENIBTBL, READ, CSHIFTBL in THAT order "otherwise
   the positions of the nyble tables will be wrong."

## DATA MODEL

The bank-1 segment origin (bank1_org=$01BC00), the DS.B pad sizes, the page-end-aligned DNIBTAB, the mandated
table order, bank1_lgth (the segment length copied at startup).

## INVARIANTS

- the routine's CORRECTNESS depends on memory layout (page crossings + table alignment), not just on its logic —
  layout is a first-class part of the spec.
- the segment is assembled at a fixed origin and copied there; running anywhere else breaks the table math.
- DNIBTAB is page-aligned so indexed loads don't pay the page-cross penalty in the hot loop.
- pad bytes are LOAD-BEARING; changing the code length invalidates them (an explicit re-tune warning).
- the table emission ORDER is fixed (a codegen-ordering contract).

## EVIDENCE

read1to1 PROC temporg $01bc00 + the DS.B pads + the "WARNING: order is critical" + "WARNING: DS.B may need to
change if length changes" + DNIBTAB EQU *-$96 in AD3.5.directRD; copy_to_bank1 / bank1_lgth in AD3.5.main/
AD3.5.data. "Derived from TenSpeed Sources Feb 2 1989."

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver bank-1 direct-read layout — JOA (27-Feb-89). (C) Apple 1989. occ. 1 in this
piece. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

asm: a layout DISCIPLINE (fixed-origin segment + page-aligned tables + explicit pads + mandated emission order)
rather than a callable; the technique is "layout is part of the contract for a cycle-exact loop." Relevant to any
real-time decoder with a hard per-iteration cycle budget. A modern instance: aligning a hot inner loop's lookup
tables so a page/cache boundary falls outside the timing-critical window.
