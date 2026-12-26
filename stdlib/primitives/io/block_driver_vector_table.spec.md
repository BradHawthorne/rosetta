# prim.io.block_driver_vector_table -- CANONICAL SPEC (the ProDOS-8 device-driver vector table + dispatch)

**CANONICAL PRIMITIVE:** `prim.io.block_driver_vector_table`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S distillation of GS/OS 6.0.1 ProDOS-8 (MliSrc.aii, devadr01/devmgr/dmgr). Owned-redrawn.
> ProDOS 8 names block devices by a UNIT byte (drive bit + 3 slot bits) and dispatches each block
> read/write through a flat 16-entry vector table (8 slots x 2 drives) on the global page. Empty slots
> hold a `gnodev` sentinel (returns no-device $28). An access-ordered active list (DevLst) records which
> units are online for ON_LINE/boot.

## ALGORITHM (language-neutral, owned-redrawn)

1. The device manager (devmgr) copies the 5-byte device call {cmd, unit, buf-ptr, block#} from the
   caller's param block into fixed zero-page locations (dhpcmd..bloknmh) with interrupts off (drivers
   read params from zp).
2. Validate the user buffer against the page-protect bitmap (vldbuf, cand 4).
3. dmgr: take the UNIT byte, mask the misc lower nibble, shift the high nibble to a 0..15 index (slot +
   drive*8), load devadr01[index] (the driver entry word) into goadr, and `JMP (goadr)`.
4. The driver runs the command (its own block read/write/status/format) and returns carry=error.
5. An empty slot's vector is `gnodev`, which returns no-device $28 -- so an unconfigured unit fails cleanly.

## DATA MODEL

- UNIT byte: `DSSS....` (bit7 = drive 2, bits6-4 = slot). Index = (unit>>4) into a 16-word table where the
  first 8 entries are slot1..7 drive1 (slot0 reserved) and the next 8 are drive2.
- devadr01[16] (driver vectors, gnodev default), DevLst[14] (active units, last-in-first-served),
  devnum (most-recent), devcnt (count-1).

## INVARIANTS

- The driver receives its params in ZERO PAGE (dhpcmd/unitnum/dbufp/bloknm), interrupts off. A driver IS
  a `JMP (vector)` target honoring carry=error. channel: output.
- An unconfigured slot returns $28 (no device) via the gnodev sentinel. channel: errcode-value.
- DevLst is access-ordered (last accessed first) so the boot device + recent devices win ON_LINE scans.
  channel: side-effect.
- The unit-byte format is a public contract; a unit of 0 is dangerous (ON_LINE returns far more data than
  expected) -- a documented hazard (the 2.0.2d4 considered-and-removed UNIT!=0 guard). channel: record-layout.
- The driver-side instances: the Disk II RWTS (cand 10), the /RAM driver (Ram.n: a 4-command
  read/write/status/format block driver in aux LC), and the SmartPort thunk (cand 2). Each is one
  devadr01 vector.

## EVIDENCE

- devadr01 table (16 gnodev defaults); devmgr param-copy + vldbuf; dmgr unit->index->`jmp (goadr)`; the
  DevLst/devnum/devcnt declarations; the 2.0.2d4 UNIT=0 hazard note; the Ram.n driver header (the 4-call
  read/write contract DONEWRT/MAINWRT/NOERR); XrwTot.n BLOCKIO.

## PROVENANCE

- **Source**: GS/OS 6.0.1 -- `GS.OS/P8/MliSrc.aii` (devadr01/devmgr/dmgr/devlst) + `P8.Drivers/Ram.n`
- **Mode**: CIDAR MODE-S source-input
- **Authors**: James R. Huston (JRH) -- original device model; David A. Lyons (DAL) -- maintenance
- **Leg / piece**: GS/OS forge leg · `gsos.p8`
- **occ.**: 2 (the table model + the /RAM driver-side instance)
- **Owned-redrawn**: re-authored; no Apple code copied.
