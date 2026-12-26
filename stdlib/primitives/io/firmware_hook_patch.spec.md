# prim.io.firmware_hook_patch — CANONICAL SPEC (install a RAM trampoline into a ROM firmware hook + call-into-ROM-return-to-RAM)

**CANONICAL PRIMITIVE:** `prim.io.firmware_hook_patch`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (set_hook / merge_patch /
> new_merge_it). Owned-redrawn. Redirects a published ROM-firmware vector to a RAM patch, and crafts the stack so
> a RAM patch can call BACK into the ROM routine and have control return to the patch. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The ROM SmartPort/3.5 firmware exposes numbered HOOKS (a SetHook control call, ref# $00 main entry / $02 read
data / $04 seek / ...). The driver overrides a hook with its own RAM routine to insert behavior (here: a 2:1-
interleave-capable data merge on old ROMs, and an external-access detector on the main vector):

1. **install:** build a SetHook control parameter list ({hook_ref, hook_addr:long}) and issue it via the bank-0
   core — the firmware now JSRs the RAM routine at the hooked point. Installation is GUARDED by ROM version
   (the merge patch is only installed on roms < $0002; newer roms handle interleave natively) and by
   internal/external slot (external Mustang has its own path).
2. **call-into-ROM-return-to-RAM (the trampoline):** merge_patch wants to RUN the original ROM read_data and get
   control back. It (a) discards the firmware's own return frame, (b) PUSHES a 24-bit return address to its own
   RAM continuation (new_merge_it), (c) PUSHES a 16-bit return to an RTL instruction known to live in bank $FF,
   then (d) JMPs to the ROM read_data. read_data RTSes to the bank-$FF RTL, which RTLs to new_merge_it — so the
   RAM patch post-processes the ROM's result and then JMPs back to the ROM's normal continuation. The bank-$FF
   RTL is borrowed as a "thunk" to bridge the 16-bit-RTS / 24-bit-RTL mismatch.
3. **uninstall:** on shutdown / before a control call, a ResetHook (ref $06) list restores the original vector
   (control even restores the read_data hook longword by hand before passing the call through).

## DATA MODEL

sethook_list / resethook_list (the SetHook/ResetHook control templates with {ref, addr}), the known bank-$FF RTL
address (rtl_addr=$C59C), the hook addresses (rd_hook=$E10F77, vector_hook=$E10FA7), rom_version (the install
guard).

## INVARIANTS

- the override is INSTALLED via the firmware's own published SetHook ABI (not a blind patch), and UNINSTALLED
  symmetrically (ResetHook) — additive and reversible.
- installation is GUARDED by ROM version + slot type — a patch is applied only where it is needed/correct.
- the call-into-ROM trampoline borrows a known ROM RTL to bridge the RTS(16-bit)/RTL(24-bit) return mismatch, so
  a RAM routine can wrap a ROM routine and regain control.
- the patch must be removed before a control call that re-enters the firmware (control restores the hook by hand
  first), or the firmware would use the patch incorrectly (the 07-Mar-88 fix).
- on shutdown the hooks are fully reset so the driver is restartable from memory.

## EVIDENCE

set_hook/merge_patch/new_merge_it in AD3.5.main; the hook reset in control/shutdn (AD3.5.cmds); sethook_list/
resethook_list in AD3.5.data. Dated: 07-Mar-88 rt/fb (store original hooks before format or system uses patch
incorrectly), 09-Jan-88 RBM (access detect returns via RTL), 21-Dec-88 RBM (10-speed-rom: don't install the
merge patch).

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver hook patching — rt/fb (original), RBM (the trampoline + version guards), JOA.
(C) Apple 1988-1991. occ. 1 in this piece; sibling of prim.patch.tail_forward / vector_intercept (the toolbox
patch family), specialized to firmware hooks. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

asm: a `_set_fw_hook ref, addr` install macro + a `_call_rom_return_here rom_entry, ram_cont, bridge_rtl` stack-
crafting trampoline; the install-via-published-ABI + version/slot guard + RTL-bridge wrapper is the reusable
firmware-patch discipline. Broadly relevant: any agent that snoops or serves the same firmware hooks reuses this
discipline.
