# prim.io.toolbox_fpt_permanent_patch -- CANONICAL SPEC (application-side permanent toolbox-FPT patch installer)

**CANONICAL PRIMITIVE:** `prim.io.toolbox_fpt_permanent_patch`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of CloseView GS (Don J. Brady 1989-91; David A. Lyons 1991-92). Owned-redrawn.
> A third-party tool installs PERMANENT toolbox patches: for each toolset to hook, copy the live Function-Pointer
> Table to a fresh RAM handle, override the chosen function slots with its own routines (SAVING each original via
> GetFuncPtr so the patch can re-call it), publish the new table via SetTSPtr, and call SetDefaultTPT so the
> patches survive subsequent application launches. Distinct from the in-OS Tool.Setup overlay -- this is the
> tool-installs-itself-into-the-live-toolbox case.

## ALGORITHM (language-neutral, owned-redrawn)

1. PER FUNCTION to override: GetFuncPtr(toolset, func#) returns the CURRENT (ROM or prior-patch) entry minus 1;
   store entry+1 into the tool's saved-vector slot (a $5C-jml long-vector cell) so the patch wrapper can jsl the
   real routine. This snapshots the floor BEFORE overriding (chain-safe: a later install still re-calls us).
2. PER TOOLSET: GetTSPtr(toolset) -> the live FPT; size = count*4; NewHandle a same-size RAM table, ZERO it, copy
   nothing yet then write each new function pointer (the patch routine address-1) at func#*4, set the table's
   function-count word, and ALWAYS override BootInit (func 1) with a no-op rtl (so a re-boot of the toolset does
   not undo us). SetTSPtr publishes the new table.
3. PERMANENCE: after all toolsets are patched, _SetDefaultTPT makes the current TPT the default -> the patches are
   re-applied on each app launch (not just the current one).
4. NON-FPT vectors (interrupt handlers, ROM bottlenecks) are patched by their own mechanisms (GetVector/SetVector
   and a direct $5C-jml splice -- see qd_bottleproc_capture); this entry covers the FPT path.

## DATA MODEL

- The FPT: a count word + count function-pointer longs (func#*4 + 4 base offset; func 1 = BootInit).
- A saved-vector cell per patched function: a `$5C` (jml long) opcode byte + a 3-byte target, holding the original
   entry so the wrapper can jsl through it.
- toolset#, func# (the high byte of the toolcall word encodes func, low byte the toolset).

## INVARIANTS

- I1: the original entry is saved (GetFuncPtr+1) BEFORE the override, so the wrapper can re-call the floor.
   (oracle: side-effect/revert-residue)
- I2: the new FPT is a same-size RAM copy; unfilled slots inherit (must be copied or the toolset breaks). (oracle: record-layout)
- I3: BootInit is ALWAYS overridden to a no-op rtl so a toolset re-boot does not strip the patch. (oracle: side-effect)
- I4: SetDefaultTPT makes the patch survive app launches; without it the patch is per-launch only. (oracle: state)
- I5: GetFuncPtr returns entry-1 and entries are stored as addr-1 (the dispatcher's RTL +1 bias). (oracle: output)
- I6: an already-patched check (compare the live vector to our routine) makes install idempotent. (oracle: revert-residue)

## EVIDENCE

InstallPatches (the per-function GetFunctionAddr loop saving originals, then GetToolSetAddr/SetFunctionAddr/
SetToolSetAddr per toolset, then SetDefaultTPT). GetToolSetAddr (GetTSPtr -> NewHandle same-size -> zero -> set
count). SetToolSetAddr (the always-BootInit override + SetTSPtr). GetFunctionAddr (GetFuncPtr + the +1 bias).
The addr-1 stores throughout. owned-redrawn, MODE-S.

## PROVENANCE

GS/OS 6.0.1 CloseView GS Patches.aii (Don J. Brady 1989-91; David A. Lyons 1991-92). (C) Apple 1989-1992. occ. 1
(cross-refs prim.patch.fpt_overlay + prim.system.dispatch_table_install + prim.system.tool_callframe). MODE-S;
owned-redrawn.
