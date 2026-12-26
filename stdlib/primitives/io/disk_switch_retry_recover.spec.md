# prim.io.disk_switch_retry_recover -- CANONICAL SPEC (removable-media disk-switch recovery around a device call)

**CANONICAL PRIMITIVE:** `prim.io.disk_switch_retry_recover`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 High Sierra FST (`device_dispatch`, Bryan Atsatt /
> Cary Farrier / Mark Day). Owned-redrawn. On removable media the disk can be swapped mid-operation. This
> wrapper around the device dispatcher catches the **disk-switched** / **offline** errors and, when it is
> safe, recovers: it snapshots ALL volatile FST direct-page state, re-finds the volume (which may have moved
> to a different drive), restores the state, and retries the original call transparently.

---

## ALGORITHM (language-neutral, owned-redrawn)

Wrap every device call (`re_try`) and classify the result:

**(1) Success** -> return.

**(2) Disk-switched while identifying a disk.** If we are merely *finding out which disk is present*
(an id-in-progress flag is set), a disk-switch is benign: just **retry in place** (the device now reports the
new disk; that is exactly what we wanted to learn). This is the safe, simple retry.

**(3) Disk-switched / offline mid-real-operation** (id flag clear) AND we have a current volume record:
attempt a **stateful recovery**:
  (a) **Snapshot** all volatile state the recovery will clobber -- the driver direct-page area, the FST
      direct-page area, and the "miscellaneous" save region (gstrings, volume name, current/start device,
      logical block size) -- into dedicated save buffers (three backward word-copy loops, sized by length
      equates that MUST track the field layout).
  (b) **Re-find the volume** (`find_our_volume`) -- locate where this volume now lives (possibly a different
      drive after the swap), saving its status + error.
  (c) **Restore** the snapshotted state (three mirror loops).
  (d) If the re-find **succeeded**, **retry the original call** (now targeting the relocated volume); if it
      **failed**, return its error.

**(4) Offline while identifying** (id flag set) -> a hard error (you cannot recover what you were only
probing for).

The principle: a removable-media error is *recoverable when the operation can be retransacted against the
relocated volume*, but NOT when you are still discovering the topology. The save/restore brackets make the
recovery **transparent** -- the caller's in-progress operation resumes as if the disk never moved.

## DATA MODEL

- the id-in-progress flag (am I merely identifying a disk?).
- the current volume record pointer (do I even have a volume to recover?).
- three save regions: driver-DP save, FST-DP save, misc save -- each sized by a length equate that must equal
  the live region's length (a layout-coupling invariant).
- the recoverable error set: disk-switched, offline.

## INVARIANTS

- **Retry-while-identifying is unconditional** (a disk-switch during id is the answer, not a failure) -- but
  **offline-while-identifying is fatal** (nothing to find).
- **Stateful recovery only with a current volume** -- no volume record => nothing to relocate => return the
  error.
- **Snapshot/restore must cover EXACTLY the state `find_our_volume` clobbers** -- the misc-save length equate
  carries the explicit warning "if this section changes length, the equate MUST be changed"; a stale length
  silently corrupts recovery.
- **Retry only on a clean re-find** -- if relocation failed, do not retry (you would hit the wrong media); the
  source comment: "the retry might access the wrong media when we really need to find where it is."
- **Transparent to the caller** -- the original call is re-issued; the caller never sees the disk moved.

## EVIDENCE

`device_dispatch`: `re_try jsl dev_dispatcher`; on `drvr_disk_sw` with `id_disk_flag` set -> `bra re_try`
(retry in place); else (`check_flag`) if `my_vcr` nonzero -> `save_state`. `save_state`: three backward
copy loops (drvr_dp_len -> storage_drvr, fst_dp_len -> storage_fst, misc_len -> storage_misc), `find_our_volume`,
three restore loops, then `bcs exit` (re-find failed) / `jmp re_try` (re-find ok). `drvr_off_line` handled:
fatal if id_disk_flag set. The Cheryl/Cary/Mark change-log comment is the load-bearing rationale; the
misc_len "MUST be changed" note is the layout-coupling invariant. Distinct from a generic retry loop -- this
is *removable-media topology recovery with full state save/restore*.

## PROVENANCE

GS/OS 6.0.1 High Sierra FST (`device_dispatch`/`save_state`/`find_our_volume`) -- Bryan Atsatt; the
disk-switch retry logic by Mark Day (MSD) + Cary Farrier (CAF), credited to Cheryl. (C) Apple 1987-1992.
occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only: a `with_disk_switch_recovery(call)` wrapper = classify(error) -> {retry-in-place if identifying |
snapshot+relocate+restore+retry if mid-op with a volume | fail}.
