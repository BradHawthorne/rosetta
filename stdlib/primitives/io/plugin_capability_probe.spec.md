# prim.io.plugin_capability_probe — CANONICAL SPEC (the self-selecting plugin keep/drop filter)

**CANONICAL PRIMITIVE:** `prim.io.plugin_capability_probe`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Control Panel CDEV manager per-entry keep/drop test
> (CtlPanelIntfs/CDEVMgr.pii, Michael V. Stein 05/10/90). Owned-redrawn. The technique by which a discovery
> host decides whether a candidate plugin belongs in the active set — combining STATIC gates (file type,
> target machine, version) with an ACTIVE poll (load the plugin's code, call it with a probe message, keep it
> only if it answers affirmatively). The HI-plugin twin of `prim.io.device_probe` (the device keep/drop).

## ALGORITHM (language-neutral, owned-redrawn)

For each candidate produced by the discovery walk, run a layered keep/drop gauntlet — cheapest gates first,
the active poll last:
1. **Type gate.** The directory entry must have the plugin file type AND the high auxType bit clear (a
   reserved/disabled marker) — wrong type or disabled-bit set => DROP immediately.
2. **Resource gate.** OpenResFile the candidate; LoadRes its metadata resources (icon, flags). A missing
   required resource => DROP (decrement count, close the file).
3. **Machine/version gate.** Compare the running machine ROM id against the plugin's minimum machine field
   (`runMachine < flags.machine` => DROP — wrong machine) and the plugin's version field. A static, cheap
   reject before any code runs.
4. **Active capability poll (conditional).** Only if the plugin advertises it wants the probe (a response
   bit, here `wantMachine`): log in to the code-resource converter, LoadRes the CODE resource, lock it, and
   CALL it with the probe message (machineCDEV); keep the plugin iff the call returns a non-zero verdict
   (the plugin self-vetoes by returning 0). Release/zombie the code resource and log out of the converter
   whether kept or dropped.
5. **Commit/rollback.** On KEEP, fill the manifest record from the loaded resources (path, flags, icon) and
   advance the kept count. On any DROP, decrement the count and close the candidate's resource file. Every
   path closes the resource file and releases loaded resources (no leak on drop).

## DATA MODEL

- candidate = a directory entry {fileType, auxType, name}; its resource fork holds {icon, flags-manifest,
  code}. flags-manifest carries the response BITMASK (which messages the plugin answers) + machine + version.
- probe verdict = the value the plugin's CODE returns when called with the probe message (0 = self-veto,
  non-0 = keep). The host treats the plugin as a black box answering a yes/no.
- the keep/drop result mutates the running kept-count + (on keep) appends a manifest record.

## INVARIANTS

- Gates run CHEAPEST-FIRST: type/aux bit -> resource presence -> machine/version (static) -> active code poll
  (only if the plugin opted in). The expensive load+call is never reached for a statically-rejectable plugin.
- The plugin SELF-SELECTS: a plugin that returns 0 from the probe message removes itself (the host honors the
  plugin's own verdict — e.g. a CDEV that decides it does not apply to this machine).
- The high auxType bit is a DISABLED marker — a present-but-disabled plugin is dropped without loading.
- Every drop path RELEASES every resource it loaded and CLOSES the resource file (the icon/flags/code are
  released; no handle or open-file leak on rejection).
- The probe code is run ZOMBIE/released after the call (loaded only to ask, not to keep resident).

## EVIDENCE

The per-entry body: `(p.fileFiltyp = CDEV_FileType) and (BitAnd(p.fileAuxType,$8000)=0)` type+disabled gate;
`LoadRes(rIcon)`/`LoadRes(FLAG_ResType)` with `dec(header.count); goto 1` drop-on-missing; `YTemp < FlagH^^.machine`
machine gate; `BitAnd(flagH^^.CDEVFlags, wantmachine)` opt-in then `ResConverter(...,login)` + `LoadRes(CDEV_ResType)`
+ `Disp(machineCDEV,0,0,currCDEVCode)` active poll keeping iff `scr <> 0`; `ReleaseRes(3,...)` zombie + `CloseResFile`
on every path. The `wantMachine..CanBeUnActive` response bitmask + the 16-message CDEV vocabulary in NewControls.h.

## PROVENANCE

GS/OS 6.0.1 Control Panel CDEV Manager — Michael V. Stein, 05/10/90 (CDEVMgr.pii). (C) Apple 1990. occ. 1.
CROSS-SUBSYSTEM sibling of prim.io.device_probe (AppleShare FST, MSD/DAL). MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only; composes prim.io.code_resource_converter (the CODE load) + the defproc_dispatch message-send.

---
