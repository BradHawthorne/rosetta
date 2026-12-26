# prim.system.inline_bank_carry_bump — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.inline_bank_carry_bump`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 TextEdit). No Apple code copied.
> ROLE: The inline bank-carry bump — a 65816 linear-pointer-walk idiom. A bank-relative (DBR) blit/fill loop advances a 16-bit index by a stride each iteration via `adc`; the carry-out of that 16-bit add is a FREE signal that the pointer just rolled past $FFFF into the next 64K bank. Instead of pre-computing how many iterations fit before the boundary and splitting the loop (pre-chunking), the loop stays flat: the common no-wrap path costs only a not-taken `bcs`, and on the rare carry it branches to a cold handler that increments the data-bank register in place via `phb / pla / inc a / pha / plb`, re-clears carry, and rejoins. Contrast: when the walk is addressed absolute-LONG (the bank byte baked into self-modifying operands) the same carry instead triggers a full operand re-patch loop (ResetPPToPortBank) — the expensive alternative the DBR-relative form exists to avoid.

## ALGORITHM
The per-iteration walk advances a 16-bit index (X for the destination offset, Y for the source offset) by a per-line stride: `txa / adc dstWidth / tax` and `tya / adc srcWidth / tay`. The 65816 sets carry-out of this 16-bit add exactly when the index rolls past $FFFF — i.e. when the effective address just entered the next 64K bank. A single `bcs <wrapHandler>` on the cold path catches it; the no-wrap path falls straight through with no compare.

Bank-bump handler (register form — `srcWrap` / `bumpBank`): `phb` pushes the current data-bank byte; `pla` pulls it into A (in 16-bit-accumulator mode `pla` also drags one stale byte from above the bank, which is harmless — see INVARIANTS); `inc a` increments the bank; `pha / plb` writes the new value back into the DBR; `clc` restores the loop's carry-clear invariant; then a branch rejoins the loop. Cost ≈ one short register dance, taken once per 64K crossed.

Because the wrap handler was reached with carry SET, and the loop chains its `adc`s across the dst-advance and the src-advance WITHOUT an intervening `clc`, the handler must `clc` before rejoining so the next `adc stride` is not off-by-one. The bump itself uses `inc a` (carry-agnostic), not `adc #1`, so it neither honors nor consumes the incoming set-carry.

Two sibling strategies bound the design and prove the inline bump is a deliberate opt-in:
- absolute-LONG target (bank baked into each SMC operand, `>$EEBBBB,x`): a carry does `inc dstPtr+2` then `jsl ResetPPToPortBank`, which walks the generated code writing the new bank byte into every long operand — O(width), not O(1).
- guaranteed-sub-64K buffer: the carry-detect is dropped entirely and not-crossing-a-bank becomes a caller contract (in-source NOTE: "the pixel map must not cross a bank").

## DATA MODEL
- 16-bit index register: in the generated blit loop, X = destination offset and Y = source offset, each walked by its own per-line stride (`dstWidth` / `srcWidth`); in the buffer-clear loop (`SetupAndClearBuffer`) only X (the destination offset) is walked — by a constant `#32` stride — while Y is the 32-byte-block counter (`DataBufferSize >> 5`, decremented `dey / bne loop`), not a source offset.
- data-bank register (DBR): the high byte of the effective address for absolute (`|addr,x/y`) reads/writes; it is the object the register-form idiom bumps.
- carry flag: doubles as (a) the wrap signal — carry-out of the 16-bit `adc stride`; and (b) a loop-chain invariant that every wrap handler must re-clear before returning.
- (long-form sibling) `dstPtr+2` + the SMC operands themselves: the bank state re-patched by `ResetPPToPortBank` in place of a register.

## INVARIANTS
- CARRY-OUT OF THE 16-BIT ADD IS THE WRAP SIGNAL: the walk needs no explicit boundary compare — advancing the 16-bit index by its stride sets carry precisely when it rolls past $FFFF, so `bcs` alone detects the bank crossing and the no-wrap path is a single not-taken branch. [channel: internal]
- REGISTER-FORM BUMP IS O(1) VS RE-PATCH O(width): a DBR-relative walk (`|addr,x/y`) bumps the bank with the 5-instruction `phb / pla / inc a / pha / plb` dance; an absolute-long walk (`>addr,x`) must instead re-patch every baked-in operand via `ResetPPToPortBank`. The DBR-relative addressing is chosen specifically to make bank-crossing cheap. [channel: internal]
- WRAP HANDLER RESTORES CARRY-CLEAR: the loop chains `adc`s across successive index advances with no intervening `clc`, so each wrap handler ends with `clc` before rejoining, keeping the next `adc stride` exact; the bank increment uses `inc a` (carry-agnostic) so it does not disturb the running add-chain. [channel: internal]
- 16-BIT PULL IS SAFE BECAUSE BANK+1 NEVER CARRIES HIGH: with a 16-bit accumulator, `pla` after `phb` reads the bank byte plus one stale byte above it; `inc a` is safe because a valid bank byte never increments past $FF into that high byte, and `pha` then restores the stack byte-for-byte (net-zero stack effect). [channel: side-effect]
- SUB-BANK SIBLING FORBIDS CROSSING: the same engine's guaranteed-sub-64K variant omits the carry-detect entirely and makes not-crossing-a-bank a caller contract (source NOTE), confirming the inline bump is a deliberate opt-in for walks that MAY cross a bank. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
- `fastdraw.aii` `SetupAndClearBuffer` (PROCNAME Export) buffer-clear loop `loop`: writes 16 words (`sta |30,x` … `sta |0,x`), then `txa / adc #32 / tax / bcs bumpBank`; `bumpBank  phb / pla / inc a / pha / plb / clc / bra nextBlock`, carrying the in-source comment "the high byte will never be changed so it is safe to pull and push it."
- generated `StartOfCode`…`EndOfCode` (first block): source read is DBR-relative (`patch1 lda |$BBBB,y`, `singleStart lda |0,y`) while the dest is absolute-long (`patch2/patch3 eor >$EEBBBB,x`, `patch4 sta >$EEBBBB,x`). After `txa / adc dstWidth / tax / bcs dstWrap` and `doSrc tya / adc srcWidth / tay / bcs srcWrap`: `srcWrap  phb / pla / inc a / pha / plb / clc / bra patch5` (register form — source lives in the DBR) versus `dstWrap  inc dstPtr+2 / jsl ResetPPToPortBank / bra doSrc` (re-patch form — dest bank lives in the long operands).
- `ResetPPToPortBank` (the bank-operand re-patch loop): derefs the code handle, `@loop sta |10,y / iny×7 / dex / bne @loop` writes `dstPtr+2` (the new bank byte) into every 7-byte column's bank slot, plus five fixed copies (`|9`,`|13`,`|20`,`|26`,`|30`); comment mandates the routine "MUST return carry clear."
- second generated `StartOfCode` block: all-DBR-relative (`patch* … |$BBBB,x`) with NO wrap handler and the caller contract `;NOTE: the pixel map must not cross a bank !!!` — the sub-64K sibling that forbids crossing rather than bumping.
- (All labels source-line-verified in `GSToolbox\TextEdit\fastdraw.aii`; the file is CR-terminated, so labels — not drifting line numbers — are authoritative.)

## PROVENANCE
GS/OS 6.0.1 TextEdit (`GSToolbox\TextEdit\fastdraw.aii`). Apple 1988-89 (Dave Good, final release 30 May 89 — per the file header). occ. 1 (NEW; the DBR-relative inline bank-carry bump — recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07; the sparse first pass captured the fastdraw SMC blit generator but not this per-word bank-walk idiom, which appears twice in the file at `srcWrap` and `bumpBank`, contrasted against the absolute-long re-patch sibling `ResetPPToPortBank` and the forbid-crossing sub-64K variant). Cross-refs: `stack_built_smc_exec` / the fastdraw self-modifying blit generator (the same engine that builds the patched `StartOfCode` block), `directional_blockmove_matrix` (the kernel's bank-crossing MVN/MVP mover — the block-scale analogue of this per-word bank walk).
