# prim.io.smartport_device_enum -- CANONICAL SPEC (SmartPort >2-device over-enumeration + slot mirroring)

**CANONICAL PRIMITIVE:** `prim.io.smartport_device_enum`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S distillation of GS/OS 6.0.1 ProDOS-8 (MliSrc.aii, new_mount). Owned-redrawn.
> The legacy ProDOS device model addresses at most 2 drives per slot. A SmartPort interface (SCSI,
> RAM cards) can host many more. This routine walks each slot's SmartPort firmware, asks it how many
> devices it really has, and MIRRORS the hidden block devices into otherwise-empty slots of the
> 14-entry device table so legacy software can reach them (via smartport_call_thunk).

## ALGORITHM (language-neutral, owned-redrawn)

1. Walk slots downward ($C7 -> $C0) via a `$Cn00`-pointer (indrcn). For each, `cmp_smartport` checks the
   firmware ID bytes: is it a disk controller (cmpid) AND a SmartPort (offset $07 of the $Cn00 ROM == 0)?
2. Build the SmartPort entry vector = ($Cn00 ROM byte at offset $FF) + 3 (the standard SmartPort entry
   is the disk-II entry + 3).
3. STATUS call to unit 0 of the SmartPort itself -> numdevices (the TRUE attached count). If < 3, only the
   two legacy-visible devices exist -> skip. (Dated: a STATUS to device #2 of a SCSI SmartPort is made
   FIRST so 'Cocoon' can build its internal table + report a true count, else it always returns 4.)
4. For each unit from 3 (or 5 if slot 5 + a slot-2 disk controller present, to avoid the 3/4-already-
   mapped-into-slot-2 overlap) up to numdevices+1: STATUS the individual unit; if it is a block device
   (numdevices high bit), MOUNT it.
5. MOUNT: scan a MountDirection priority table for an empty device-table slot (vector == gnodev). The
   chosen spare slot must NOT itself already host a SmartPort interface (else mirroring confuses
   'Print Shop GS') -- re-run cmp_smartport on the candidate slot. On a free hole:
   - write-enable the LC RAM, store this unit's {SmartPort unit number, entry vector} into the parallel
     translation tables (sp_unitnums/sp_vector_lo/hi at the slot index), write-protect RAM again;
   - append the device id to DevLst (with the drive-2 +8 fold) and set devadr01[slot] = remap_sp.

## INVARIANTS

- Slots are walked HIGH->LOW so the boot slot's devices keep priority in the last-in-first-served DevLst.
- A device is only mirrored into a slot that is BOTH empty (gnodev) AND not itself a SmartPort interface.
  channel: side-effect (device-table contents).
- The LC must be write-enabled around the translation-table store (the tables live in LC RAM). (Dated
  2.0d6: 'ensure the Language card is write-enabled prior to storing'.) channel: side-effect.
- The translation tables are grown by 1 (slot-0 pad) to keep the unit->index math simple. (Dated 2.0d7.)
- On the 2nd FindBlockDevLp iteration the device number, not the translator high byte, must be in A (dated
  2.0d7 fix) -- the enumeration is index-fragile.
- A SmartPort hosting >3 mirrors requires the device-2-status-prime (Cocoon/SCSI) before the unit-0 count.

## EVIDENCE

- new_mount source: FindSmartLp slot walk, cmp_smartport ID check, the unit-0 STATUS count, the
  FindBlockDevLp loop, Mount/found_hole spare-slot scan with the re-check, DnMounting table store +
  devadr01 := remap_sp. The MountDirection table + the drive-2 +8 fold.
- Dated invariants (2.0d6 LC-write-enable, 2.0d7 slot-0 pad + the A-register bug, 2.0d9 don't-mirror-into-
  SmartPort-slot, the Cocoon device-2 prime) all harvested.

## PROVENANCE

- **Source**: GS/OS 6.0.1 -- `GS.OS/P8/MliSrc.aii` (new_mount/cmp_smartport/Mount/MountDirection)
- **Mode**: CIDAR MODE-S source-input
- **Authors**: David A. Lyons (DAL) -- the >2-device support 1991-92; James R. Huston (JRH) -- the device-table model
- **Leg / piece**: GS/OS forge leg · `gsos.p8`
- **occ.**: 1
- **Owned-redrawn**: re-authored; no Apple code copied.
