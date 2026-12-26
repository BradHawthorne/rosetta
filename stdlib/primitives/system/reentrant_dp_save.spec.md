# prim.system.reentrant_dp_save — CANONICAL SPEC (full working-set save/restore across a re-entrant nested call)

**CANONICAL PRIMITIVE:** `prim.system.reentrant_dp_save`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 MS-DOS FST `save_the_world`/`restore_world`
> (Greg Branche; GBUF-preserve DAL/GAB 28-Feb-92). Owned-redrawn. The FST is NOT re-entrant (it keeps its
> whole working state on a fixed direct page + a shared I/O buffer), yet `mount_volume` must call back into
> GS/OS, which RE-ENTERS the FST (a path-resolve to find the missing volume). The fix: snapshot the ENTIRE
> working set before the re-entrant call and restore it after, guarded by a one-shot re-entry sentinel.
> Distinct from a toolcall entry frame (`prim.system.tool_callframe`). No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

**(1) SNAPSHOT (`save_the_world`).** Before calling the blocking/re-entrant service, copy BOTH direct-page
regions the FST uses — the GS/OS-provided DP (drvr_dev_num..+$4A, the device/driver scratch) and the FST's
own DP (fst_start..+$52, the pointers/temps) — into two static save areas (direct_page, my_direct). A SECOND
static pair (def_dir_page/def_my_direct) exists for the deferred-flush path (so two independent re-entrant
contexts can nest). Registers + processor status are pushed first; the save is a simple descending copy loop.

**(2) THE RE-ENTRY SENTINEL (`world_flag`).** save_the_world increments a `world_flag`; if it is ALREADY set
on entry, the code is being re-entered while a save is live — an unexpected double-nest — and it takes
`sys_death` (a fatal, because the single static save area would be clobbered). So the snapshot supports
exactly one outstanding re-entry, and the sentinel makes a deeper nest a loud failure rather than silent
corruption.

**(3) THE SIDE-BUFFER PRESERVE (chk_disk_protect, 28-Feb-92).** The shared general I/O buffer (GBUF) is ALSO
working state: chk_disk_protect, before its own mount_volume, copies 512 bytes of GBUF into a static
`chk_protect_gbuf` (via the system move_info) and restores it afterward — because the re-entrant mount reuses
GBUF for its own block reads. The principle generalizes: every piece of fixed-location working state (DP +
the shared buffer) must be saved across a re-entrant nested call.

**(4) RESTORE (`restore_world`).** The exact inverse copy, decrement world_flag, restore registers/status —
leaving the original call's context byte-identical, so it resumes as if the nested mount never happened.

## DATA MODEL

- save areas: direct_page[$4A] (GS/OS DP), my_direct[$52] (FST DP); a second def_* pair for deferred flush.
- chk_protect_gbuf[512] (the I/O-buffer snapshot).
- world_flag (the one-shot re-entry sentinel).

## INVARIANTS

- the ENTIRE working set is saved: BOTH direct pages AND (where used) the shared I/O buffer — missing any one
  leaves the post-mount context corrupt (the 28-Feb-92 GBUF fix proves the buffer is part of the set).
- exactly ONE outstanding re-entry is supported (single static save area); a second concurrent nest is a fatal
  via the world_flag sentinel, never silent overwrite.
- restore is the exact byte inverse, so the suspended call resumes context-identical (re-entrancy made
  transparent to the original frame).
- a separate save-area pair exists per independent re-entrant path (mount vs deferred-flush) so they don't
  alias.
- the snapshot brackets registers + P with push/pull, so even flags survive the nested call.

## EVIDENCE

MSDos.Subs.aii `save_the_world`: `lda world_flag / bne to_sys_death / inc world_flag`, the `ldx #$4A`
direct_page copy + `ldx #$52` my_direct copy; `restore_world` the inverse + `dec world_flag`. mount_volume
wraps find_volume/issue_mount between save_the_world and restore_world. chk_disk_protect (28-Feb-92 DAL/GAB):
the `move_info` of 512 bytes GBUF -> chk_protect_gbuf before mount_volume and back after. The deferred path
uses def_dir_page/def_my_direct.

## PROVENANCE

GS/OS 6.0.1 MS-DOS FST MSDos.Subs.aii (`save_the_world`/`restore_world`/`chk_disk_protect`) — Greg Branche
(GAB), David A. Lyons (DAL, 28-Feb-92 GBUF preserve). (C) Apple 1987-1992. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only/asm: a save/restore bracket over a named working-set (DP region(s) + side buffer) + a re-entry
sentinel. Reusable wherever a non-reentrant routine must invoke a service that re-enters it; the modern
analog is saving thread-local scratch across a callback that may recurse.

---
