# prim.system.app_compat_blocklist -- CANONICAL SPEC (calling-application fingerprint + self-disable compatibility guard)

**CANONICAL PRIMITIVE:** `prim.system.app_compat_blocklist`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of CloseView GS (David A. Lyons, 4-Feb-92). Owned-redrawn.
> A resident tool that hooks the toolbox must become TRANSPARENT for applications it is known to break. Fingerprint
> the CALLING application from the hook site -- find the caller's memory block (FindHandle on the return address),
> read its size, and compute the call-site OFFSET within the block -- and match {blockSize, callOffset} against a
> small block-list; on a hit, DISABLE the tool's intrusion (and optionally alert the user) instead of breaking the
> host. Plus an install-time user bypass (hold a key during boot to skip installing entirely).

## ALGORITHM (language-neutral, owned-redrawn)

1. INSTALL-TIME BYPASS: at the permanent-init entry, read the modifier-key register; if the bypass key (option) is
   held, skip the whole install (rtl) -- a user escape hatch for a tool that hooks deeply.
2. RUNTIME CALLER FINGERPRINT: at a key hook (here QDStartUp), take the caller's return address; FindHandle it to
   the caller's code block; GetHandleSize the block; compute callOffset = retAddr - *blockHandle (the call site's
   offset within its own block). The {blockSize, callOffset} pair fingerprints the specific app build.
3. MATCH against a block-list of known-incompatible {blockSize, callOffset} pairs; on a hit return 'incompatible'.
4. ON INCOMPATIBLE: do NOT allocate the tool's resources / do NOT intrude; set a noScreen/disabled flag so every
   other hook becomes a transparent pass-through; queue a one-shot user alert (deferred until the Menu/Font
   managers are confirmed present).

## DATA MODEL

- badAppTable: an array of {blockSize:word, callOffset:word} fingerprints.
- The caller's return address (from the hook's stack frame) -> its block handle -> block size + call offset.
- a disabled/noScreen flag gating every other hook.

## INVARIANTS

- I1: an incompatible match makes EVERY hook transparent (the tool is inert, never partially active). (oracle: state)
- I2: the fingerprint is {blockSize, callOffset} -- robust to load address, specific to the build. (oracle: output)
- I3: the user alert is DEFERRED until its dependencies (Menu/Font mgr) are present (no crash during early boot).
   (oracle: side-effect)
- I4: the install-time key bypass skips install entirely (clean no-op). (oracle: revert-residue)

## EVIDENCE

CheckAppCompatibility (FindHandle on the caller, GetHandleSize, callOffset = retAddr - block base, the badAppTable
{$8000,$0118} AWGS-1.1v2 fingerprint). StartInit (the KEYMODREG option-key install bypass). MyQDStartUp (the
noScreen disable + the MySystemTask deferred alert with MenuStatus/FMStatus guards). owned-redrawn, MODE-S.

## PROVENANCE

GS/OS 6.0.1 CloseView GS Patches.aii (David A. Lyons, 4-Feb-92; the install bypass DJB 1989). (C) Apple 1989-1992.
occ. 1. MODE-S; owned-redrawn.
