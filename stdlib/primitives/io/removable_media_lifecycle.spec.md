# prim.io.removable_media_lifecycle — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.removable_media_lifecycle`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral, owned-redrawn).** The state machine for a REMOVABLE-MEDIA drive: motor-on with
first-access chuck-wait, ready-poll-with-timeout, disk-in/write-protect/disk-switched sensing, eject with a
reset-survivable mid-eject flag, and the priority-encoded status result. Key pieces:
- **motor + chuck-wait:** `U35MtrOn` turns the motor on and, on the FIRST access to a volume, imposes a 500ms
  "chuck-wait" (`VSchukwait`) so the media seats before I/O; subsequent accesses skip it.
- **ready/timeout:** `WaitRdyTO` polls the drive READY sense bit with a calibrated ~1s timeout (the
  `delayctr`-counted real-time loop), returning carry on timeout (→ Offline error).
- **disk-switched latch:** the drive has a hardware "ejected since last sense" latch; `EnblnChk`/`ClearDSW`
  read+clear it. A disk-switch is reported as a DSW error ONLY for Extended-SmartPort callers (ProDOS callers
  get a faked swapped/WP status instead — a protocol-dependent visibility rule).
- **eject:** `EjectLcl` sets a `mideject` flag BEFORE ejecting so a Ctrl-Reset mid-eject can be detected and
  the eject retried on the next reset (`InitCard` checks `mideject`).
- **priority status:** `EnblnSens`/`EnblnChk` sense {write-protect, offline, disk-switched} into `volsts` and
  return a priority-encoded result (offline > switched > online; WP as a flag) via the N/V/Z/C flags.

**DATA MODEL.** `volsts` (Swapped/Offline/WrProt/Single/Chukwait bits), `mideject` ($80=not-in-progress),
`VSchukwait`/`delayctr` (the chuck-wait + ready timeout), `priorsts` (status-history for off→online edge
detection), the `SensBit`/`StatBit` sense→status maps, `unittype`/`unitmode`/`voltype` (per-unit identity).

**INVARIANTS.**
- the FIRST motor-on to a volume MUST chuck-wait 500ms before I/O (media seating); a per-unit `VSchukwait` bit
  tracks "already done".
- the disk-switched latch is read-AND-CLEAR; its visibility to the caller depends on the protocol (Extended-SP
  sees DSW; ProDOS sees a faked WP/swap) — the same hardware event, two reported faces.
- the eject sets `mideject` BEFORE the physical eject so a reset interrupting the eject can resume it — eject is
  reset-survivable.
- status is priority-encoded (offline dominates switched dominates online) and returned in the processor flags,
  not just a byte — callers branch on N/V/Z/C.
- an off→online transition without a disk-switch (latch cleared behind the firmware's back) FORCES a remount
  (the `voltype==0` "unknown" path) — never trust an online drive whose type isn't known.

**EVIDENCE.** DrivSubrs.aii `U35MtrOn`/`WaitRdyTO`/`WaitReady`/`EnblnSens`/`EnblnChk`/`ClearDSW`/`EjectLcl`/
`ChkEject`/`MountVol`/`UnMountX` + the `SensBit`/`StatBit` tables; StatusControl.aii `DoEject`; the `mideject`
reset-survival in `InitCard`/`@60`.

## PROVENANCE
John O. Arkley (JOA, card firmware 1991) + Todd Rudin (checksum.c + self-test 1991); disk-codec layer inherits SmartPort/AD3.5 lineage (M.Askins, R.Montagne, G.A.); (C) Apple 1991. MODE-S owned-redrawn, no Apple code copied. occ. 1.
