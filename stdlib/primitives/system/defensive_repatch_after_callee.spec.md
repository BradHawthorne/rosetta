# prim.system.defensive_repatch_after_callee — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.defensive_repatch_after_callee`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G/EasyAccess). No Apple code copied.

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** When a known-buggy routine reached through a patchable vector CLOBBERS a
piece of hardware/global state that you depend on, splice the vector with a wrapper that: (1) calls the REAL
routine first (through the saved original vector), (2) saves the processor flags, (3) RE-ASSERTS the state
the callee just clobbered, (4) restores flags, and returns. The wrapper does not try to PREVENT the bad
behavior (it cannot patch the ROM routine) — it lets it happen and then UNDOES the damage, idempotently.
The wrapper handles its own register-width (the callee may enter/leave in either width; the wrapper forces
16-bit for its fix-up, then restores the saved flags so the caller sees the callee's documented width).

**DATA MODEL.** A saved original vector (long, captured at install via `GetVector`). The wrapper installed
via `SetVector`. The clobbered state = whatever the callee resets (here: ADB keyboard autopoll, re-disabled
by re-issuing `setModes` bit-0).

**INVARIANTS.**
- CALL-REAL-THEN-FIX: the original is invoked first (via the saved vector), THEN the corrective action runs
  — so the wrapper is transparent to callers (same result) but leaves the desired side-state intact.
- PRESERVE FLAGS/WIDTH ACROSS THE FIX: `php` before the fix-up, `rep #$30` to force a known width for the
  16-bit corrective work, `plp` to restore the callee's carry/M/X so the caller sees the documented result.
- The fix is IDEMPOTENT (re-asserting an already-correct state is a no-op) — safe even if the callee did not
  actually clobber it this time.
- This is a SUPERIOR alternative to forking the ROM routine: it is additive (save-orig/wrap-forward) and
  reversible (restore the saved vector) — the transparent-first approach.

**EVIDENCE.** `_Patch`: `jsl BRSVec (the saved real ToSetBRAM); php; rep #$30; ldx #1; ldy #setModes;
lda #%00000001; jsr SendADBInfo (re-disable autopoll); plp; rtl`. Install: `_GetVector BRAMSetupVec → save
to BRSVec; _SetVector BRAMSetupVec → _Patch`. The comment block documents WHY (ToSetBRAM issues an ADB
abort $01 that re-enables autopoll, undoing the keyboard patch).

**PROVENANCE.** GS/OS 6.0.1 Easy Access `EasyAccess.aii` `_Patch`/`PatchKeyboard` (vector setup) — Don J.
Brady, Apple 1989-1990. occ. 1.  improvement: `bugfix-encoded` (works around the ToSetBRAM autopoll-reenable
bug).

> NOTE: this is a SIBLING of `patch_vector_intercept` (save-orig/install) but distinct in PURPOSE —
> patch_vector_intercept REPLACES behavior; this one DELEGATES then REPAIRS a callee side-effect.

---

## PROVENANCE
EasyAccess - Brady/JLM-Mensch/DAL (Apple 1989-91). MODE-S owned-redrawn. occ. 1.
