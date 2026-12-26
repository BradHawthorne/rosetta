# prim.io.bfm_call_preprocess -- CANONICAL SPEC (the ProDOS-8 BFM call preprocess-flag dispatch)

**CANONICAL PRIMITIVE:** `prim.io.bfm_call_preprocess`
**TAGS:** `{level: structural, form: asm}`  **DOMAIN:** `io/`

> Distillation of GS/OS 6.0.1 ProDOS-8 (bfmgr). Owned-redrawn.
> The Block File Manager (the file-call half of the MLI: open/read/write/close/create/...) declares each
> call's required PREPROCESSING as bit flags packed into its dispatch byte: bit7 = parse the pathname
> first, bit6 = resolve the refnum to its FCB/VCB, bit5 = stamp the current time. The dispatcher reads
> the flags, runs the matching preprocess steps, then indirect-jumps to the command body.

## ALGORITHM (language-neutral, owned-redrawn)

1. Index `disptch[call]` -> a packed byte: `ASL` exposes bit7 (pathname) into carry while leaving the
   command-address index in the low bits; mask off the flag bits ($3F) to get the cmdtable index.
2. Load the command body address from `cmdtable[index*2]` into the indirect-jump vector.
3. Set the backup-bit flag ('file modified' = $20).
4. PREPROCESS in order: if bit7 -> setpath (parse + validate the pathname); if bit6 (re-test via
   `ASL cmdtemp`) -> findfcb (resolve the refnum to FCB+VCB pointers); if bit5 -> datetime (stamp).
   Each preprocess can fail (bad name, bad refnum) -> jump to syserr.
5. EXECUTE: `JSR (cmdtable vector)`; carry=error -> syserr, else good return.

## DATA MODEL

- disptch[]: one packed byte per BFM call (high 3 bits = {pathname, refnum, time}; low bits = cmdtable
  index). cmdtable[]: the command-body address per call.
- The pathname parser (setpath/synpath): validates length (1..64), full-vs-prefix-relative ('/' lead),
  upshifts lower->upper, rejects illegal first-char-must-be-alpha + bad syntax (badpath $40). (This is the
  class-0 ANCESTOR of pathname_parse -- no DirID/session, just prefix + local-name validation.)

## INVARIANTS

- The preprocess requirements are DATA (the packed dispatch byte), not code branches per call -- adding a
  call is a table edit. channel: record-layout.
- Preprocess order is fixed: pathname -> refnum -> time, each gated by its bit. channel: control-flow.
- Pathname validation: length 1..64 (badpath if 0 or >64); a lone '/' set-prefix is a NULL prefix
  (allowed without error, 2.0d7 -- to keep BASIC.System happy); a single '/' as a whole pathname is a
  syntax error (2.0d5 fix). channel: errcode-value ($40).
- The cmdtable indirect jump IS a call_dispatch instance (occ-bump). channel: control-flow.

## EVIDENCE

- bfmgr source (the disptch ASL flag extraction, the $3F mask, the cmdtable vector load, the
  setpath/findfcb/datetime preprocess sequence, the JSR(vector) execute); setpath/synpath (the length +
  prefix + upshift validation); the 2.0d5/2.0d7 dated pathname fixes.

## PROVENANCE

- **Source**: GS/OS 6.0.1 ProDOS-8 Block File Manager (bfmgr/disptch/cmdtable/setpath)
- **Mode**: owned-redrawn source-input distillation
- **Authors**: James R. Huston (JRH) -- original BFM; David A. Lyons (DAL) -- the pathname-syntax fixes 1991-92
- **occ.**: 1
- **Owned-redrawn**: re-authored; no Apple code copied.
