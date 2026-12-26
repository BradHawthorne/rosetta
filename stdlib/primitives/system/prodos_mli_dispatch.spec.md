# prim.system.prodos_mli_dispatch -- CANONICAL SPEC (the class-0 ProDOS-8 MLI front door)

**CANONICAL PRIMITIVE:** `prim.system.prodos_mli_dispatch`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `system/`

> Source-input distillation of GS/OS 6.0.1 ProDOS-8 (MliSrc.aii, entrymli). Owned-redrawn.
> The CLASS-0 legacy system-call front door: the 8-bit-world counterpart of `syscall_dispatch`
> (class-1). An application calls `JSR $BF00` and the THREE bytes that follow the JSR are the inline
> call spec {call-number:byte, paramblock-pointer:word}. The MLI reads them from the return address,
> validates, dispatches to one of four managers, and returns via RTI so the processor status word
> (carry = error) is restored atomically.

## ALGORITHM (language-neutral, owned-redrawn)

1. ENTRY: `CLD` (decimal mode is fatal). Pull the caller's processor-status byte off the stack and
   stash it; preserve X/Y. Pull the caller RETURN ADDRESS off the stack -- that address points AT the
   inline call spec. Save it+1 as `par` (the spec base) and save it+4 as `cmdadr` (the resume address,
   PAST the 3 inline bytes). Re-push the saved status and `PLP` to re-enable interrupts; `CLD` again.
2. VALIDATE THE CALL NUMBER by a HASH-INTO-A-TABLE check: take the call-number byte; fold it
   (`A = (A>>4) + A) & $1F`) into a 5-bit index X; load `scnums[X]` and compare to the original call
   number -- a match proves it is a legal call (the hash table is a perfect-hash of the legal set; a
   miss is `badscnum` $01). This is cheaper + smaller than a range scan and rejects gaps in one step.
3. RE-POINT `par` at the caller's PARAMETER BLOCK (the inline pointer word).
4. PARAM-COUNT GATE: look up `pcntbl[X]` = the required parameter count for this call; if it is 0 the
   call is the clock (0 params -> straight to the clock read); else compare to the block's first byte
   (the caller-supplied count) and reject with `badscpcnt` $04 on mismatch. (The count gate is the
   class-0 analogue of the class-1 in_bytes contract -- it freezes each call's ABI width.)
5. MANAGER FAN-OUT by arithmetic on the call number (NOT a jump table): `ASL` the call number --
   the sign + carry now classify it into {interrupt-mgr (calls $40-$41), device-mgr (block r/w $80-$81),
   block-file-mgr (file calls $C0-$D3), special ($65 = QUIT via the spare vector), clock ($82)}. Each
   branch normalizes the command and `JSR`s its manager (intmgr / devmgr / bfmgr / jspare / datetime).
6. EXIT (`exitmli`): clear the re-entrancy bit; move the error code into Y; set carry iff error and the
   Z flag from the code; `SEI`; mark the MLI inactive; then REBUILD THE STACK FOR `RTI`: push
   `cmdadr` (resume addr) then the status byte, so a final `RTI`-equivalent (`jmp exit` with the
   language-card bank restored) returns to the caller PAST the inline spec with carry/zero set from the
   error code -- the status restore and the return are ONE atomic action.

## DATA MODEL

- INLINE CALL SPEC (3 bytes immediately after `JSR $BF00`): `DC.B call#` ; `DC.W paramblock`.
- `scnums[$20]` (the perfect-hash legal-call table) + `pcntbl[$20]` (the required-param-count per call).
- global page ($BF00): `cmdadr` (resume), `par` (working ptr), `serr` (error code), `mliactv` (re-entry
  flag), `savex`/`savey`, `bnkbyt1` (LC bank to restore).

## INVARIANTS

- The first instruction at the entry MUST be a `JMP ($4C)` (compatibility with the 'Double Exposure'
  program which keys off that opcode) -- DO NOT ALTER. (Source: 'NOTE: ... MUST be a JMP. DO NOT ALTER!!!')
- Decimal mode is fatal: `CLD` on entry AND after re-enabling interrupts (rev #46). channel: side-effect.
- The call number is validated by HASH-COMPARE against `scnums`, NOT by range -- a value that hashes to
  a slot whose stored number differs is rejected. The hash + per-slot stored-number is what makes the
  sparse legal set ($65, $80, $81, $C0..$D3, ...) one-step-checkable. channel: errcode-value ($01).
- Param count is gated per-call from `pcntbl` (errcode $04). A 0-count call is the clock special case.
- Return is via a rebuilt stack + status restore (carry=error) -- the caller resumes PAST the 3 inline
  bytes (`cmdadr = retaddr+4`, the +1 for the JSR-pushes-addr-1 bias and +3 for the inline spec).
- Interrupts are re-enabled DURING the call (PLP early) but disabled across the exit stack rebuild (SEI).
- The MLI is non-re-entrant: `mliactv` is set on entry, cleared on exit; an interrupt handler that wants
  the MLI must check it.

## EVIDENCE

- entrymli reads the return address off the stack and computes par/cmdadr exactly as above (the +4 bias).
- The scnums hash (`lsr a x4 ; clc ; adc (par),y ; and #$1f ; tax ; cmp scnums,x ; bne scnerr`) is in source.
- exitmli pushes cmdadr+status and `jmp exit` (the RTI-shaped return); the bnkbyt1 LC restore is there.
- Dated invariants harvested: rev #46 (the double-CLD + the `lsr mliactv` re-entry bit); the 2.0d8/Final
  BEQ-vs-BNE crash in srtdsk (device-list rearrange) -- confirms the call is on the hot boot path.

## PROVENANCE

- **Source**: GS/OS 6.0.1 ProDOS-8 MLI source (`MliSrc.aii`: entrymli/exitmli/godevmgr/gobfmgr/intmgr/scnums/pcntbl)
- **Mode**: source-input distillation -- no binary round-trip
- **Authors**: James R. Huston (JRH) -- original MLI dispatcher 1980-83; David A. Lyons (DAL) -- 2.0.x maintenance 1992-93; Greg Branche (GAB) -- loader/cleanup 1991
- **Owned-redrawn**: re-authored spec; no Apple code copied.
