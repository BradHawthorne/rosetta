# prim.patch.fpt_overlay — CANONICAL SPEC (sparse SetTSPtr-merge FPT overlay: 0-slot delegates to the floor)

**CANONICAL PRIMITIVE:** `prim.patch.fpt_overlay`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Tool.Setup ROM-patch loader (GSToolbox/Patch). Owned-redrawn.
> The canonical SOURCE of the [[gsos-modification-posture]] P-tier (runtime-patch) + the named install
> `SetTSPtr-merge-FPT` / `carve-out-merged-FPT` (proven on the 7 IntMath owned surfaces).

## ALGORITHM (language-neutral)

The P-tier install mechanism: register a SPARSE replacement dispatch table for a toolset/manager so selected call numbers route to owned code while every unfilled slot (dc.L 0) delegates to the existing floor. The original GS/OS Tool.Setup installs these via _SetTSPtr in a data-driven PatchTable loop over {flag, toolset#, newFPT}. Own a leaf call without forking the manager, additive and reversible. Version-gated: on a ROM the patch does not target (ROM4+) it installs NOTHING, leaving the floor pristine. The installer self-unloads after install.

## DATA MODEL

a sparse per-toolset FPT: count word (End-Begin)/4 then dc.L handler-1 slots; slot=0 -> delegate to ROM/floor, slot!=0 -> own that call. PatchTable = {flag, toolset#, newFPT} rows.

## INVARIANTS

- sparse=delegate (a 0 slot -> the floor; only non-zero slots are owned; carve-out semantics).
- the table count word bounds dispatch.
- re-appliable / last-writer-wins (common patches are temporary and superseded by the TSx call).
- version-gated: an untargeted floor installs nothing.
- the installer is transient (self-unload via UnloadSegNum + PurgeAll/CompactMem).

## EVIDENCE

Patch3/install.asm (Install/PatchTable/_SetTSPtr loop), Setup/setup.asm (DoCommonPatches). Dated: 24-Sep-90 DAL 'replaced the series of SetTSPtr calls with a loop and a table'; 17-Sep-91 DAL the re-appliable/last-writer ordering; the dc.L 0 = 'use ROM routine' sparse semantic; the ROM gate (cmp #$0400 / bcc ItsOne / brl SkipPatch).

## PROVENANCE

GS/OS 6.0.1 GSToolbox/Patch — Dave Lyons (DAL, the table-driven SetTSPtr loop + the 6.0.1 patch set); Steven Glass (original ROM3 framework); Mensch (TS2->TS3 port); Jim Murphy (JCM, SANE entry). (c) Apple 1986-1992. occ. many. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the canonical install the usable-shape `SetTSPtr-merge-FPT` tag references.

---
