# prim.hi.restore_defaults_button — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.restore_defaults_button`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: A single 'restore standard settings' control that, when hit, BULK-WRITES a parallel default-value vector over every setting cell bound by the panel, then re-initializes all controls from the freshly-defaulted cells -- the factory-reset button.

## ALGORITHM
A dedicated control with a distinguished ID (here 30) is recognized at the TOP of the Hit handler, before the per-control bind path, so it is never mistaken for a bound control. On hit: iterate the panel's setting-bind table (bat) in lockstep with a PARALLEL default vector (default[i] is the factory value for the cell bat[i], in the SAME order and length as the bind table); for each entry, write default[i] DIRECTLY to its BRAM cell via the BRAM accessor -- defaults are stored in on-disk encoding (popup defaults are written WITHOUT the UI +1, booleans as 0/1). After the WHOLE vector is written, re-run the InitCDEV handler once to reload every control's displayed value from the now-defaulted cells. One button => all settings revert + the panel visibly refreshes in a single consistent step.

## DATA MODEL
distinguished button control ID (30); the bind table bat[0..batL2-1] (control -> BRAM cell); a parallel default[0..batL2-1] vector in on-disk encoding, EQUAL length + same order as bat. Written via _WriteBparam (-> bram_param_accessor); refresh via the CDEV's InitCDEV handler.

## INVARIANTS
- DEFAULTS ARE STORED-ENCODING: the default vector holds on-disk values (popup defaults are NOT pre-incremented); the +1 happens only when InitCDEV reloads them for display. [channel: record-layout (default vector encoding == cell encoding)]
- ALL-OR-NOTHING BULK WRITE THEN A SINGLE RE-INIT: every bound cell is written before any control is refreshed, so the panel reflects a consistent fully-defaulted state (no half-applied UI). [channel: ordering]
- THE RESET ID IS MATCHED FIRST: the distinguished button ID is recognized before the bound-control dispatch, so it never round-trips through the value<->BRAM bind path. [channel: side-effect]
- THE DEFAULT VECTOR IS PARALLEL TO THE BIND TABLE: same index space, so adding a bound cell requires adding its default in the same slot (the two tables are co-maintained). [channel: record-layout (table parallelism)]

## IMPROVEMENT
none

## EVIDENCE
printer.aii hhm: ldx data2 / cpx #30 / beq hhm3 (recognize the button BEFORE the bind path); hhm3/hhm4 loop ldx #0..batl2: lda default,x -> value; lda bat,x -> cell; jsr wbp (write); then sets data1=window ptr and jmp icc (re-init all controls). PrinterData.aii nbut: ID 30, simpleButtonControl, title 'Standard Settings' (the about text calls it 'normal settings'). default dc.b {2,13,0,6,0,1,0,0,1,1,0}.

## PROVENANCE
Michael V. Stein 04/01/90. occ. 1 (NEW; the bulk-default-restore button; composes the setting_control_bind family).
