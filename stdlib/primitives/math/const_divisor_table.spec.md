# prim.math.const_divisor_table — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.math.const_divisor_table`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `math/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** Compute n DIV k and n MOD k for a FIXED small divisor k (here k=7) WITHOUT a general
shift-subtract divide, by table-driven bit-accumulation. n is decomposed by its set bits; each bit
position 2^m contributes a precomputed (DIV7[m], MOD7[m]) pair. Walk the bits high→low: a first-order
guess from the byte-count-DIV-256 lookup (`PDIV7TAB`/`PMOD7TAB` for 0/1/2 pages), then for each of the
five high bits of the low byte add `MOD7TAB[m]` to the running MOD and, whenever MOD ≥ k, subtract k
and carry +1 into the DIV (plus the table's `DIV7TAB[m]` contribution). The low three bits are folded in
a final pass. Result: quotient in `grp7ctr`, remainder in `oddbytes`, in O(bits) adds with no divide loop.
The INVERSE `Rcvcount` reconstructs n = 7·grp7ctr + oddbytes by a 3-shift ×7 (`ASL;ROL` ×3) + add.

**DATA MODEL.** input n = (bytecounth:bytecountl) ≤ 2 pages; `PDIV7TAB`/`PMOD7TAB` (per-page 0..2);
`DIV7TAB`/`MOD7TAB` (per-bit 2^0..2^5 of the low byte); outputs grp7ctr (DIV), oddbytes (MOD);
`AUXPTRINC` (the page-stride companion used by the checksum prepass).

**INVARIANTS.**
- the MOD running sum is normalized after each bit-add: if ≥ k, subtract k and carry +1 into DIV (the
  carry from the SBC is the DIV increment — the BLT/SBC #7 fold).
- the per-page and per-bit tables are precomputed for THIS k; changing k changes the tables, not the loop.
- the inverse (×k + r) must agree: Rcvcount's `7·grp7ctr + oddbytes` reconstructs the original length
  used by ReceivePack (the codec's group/odd split is exactly this DIV/MOD).

**EVIDENCE.** Divide7's tables encode k=7 exactly (DIV7TAB = floor(2^m/7), MOD7TAB = 2^m mod 7); the
correction `CMP #7 / BLT / SBC #7` is the modular fold; Rcvcount is the proven inverse used right after
ReceivePack. This is the constant-divisor specialization distinct from the general `prim.math.div_shiftsub`
(no shift-subtract; pure table accumulation) — a real new primitive, not a re-fork.

**PROVENANCE.** GS/OS 6.0.1 SmartPort `smartdrvr.aii` Divide7/Rcvcount (Michael Askins 1985). occ. 1.
MODE-S, owned-redrawn.

## LAYER-2 IMPL — `math/const_divisor_table.macros.asm` (asm; on demand)
`_DivModConst n, k` generating the (per-page, per-bit) tables for k and the normalized accumulate loop;
`_MulAddConst` for the inverse.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
