# prim.loader.rwts_boot_read — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.loader.rwts_boot_read`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `loader/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** Read the first sectors of a Disk II (5.25") floppy in 6-and-2 GCR and load track 0 into
memory to bootstrap. Three stages: (1) RECALIBRATE — step the head to track 0 via the stepper phases
(`SEEKZERO`: pulse phase magnets 0..3 in sequence, waiting between, until the head is at the stop).
(2) BUILD the 6-and-2 DENIBBLIZE table at runtime (`MAKTBL`: walk all byte values, keep those that match
the "valid disk byte" pattern — no two adjacent zero bits, MSB set — and assign them ascending 6-bit
codes into `DNIBL`). (3) READ — find the address field (`D5 AA 96`), verify volume/track/sector +
checksum, then the data field (`D5 AA AD`), de-nibble 342 bytes into the 256-byte sector via the table,
checksum-verify, advance, and loop until $800 worth is read, then `JMP $0801`. The address-field and
data-field read loops are CYCLE-SACRED ("must reside at $C65E … volcanos will erupt") — the bit-cell
timing of the read is hand-tuned and position-locked.

**DATA MODEL.** the IWM data-latch reads (`$C08C,x`, MSB=ready); `DNIBL` denibble table at $356;
`NBUF1` secondary buffer at $300; the mark triples D5/AA/96 (addr) and D5/AA/AD (data); the 6-and-2
342→256 unpack (56 secondary nibbles XOR-merged into the primary).

**INVARIANTS.**
- the address-field and data-field read loops are timing-critical and POSITION-LOCKED ($C65E) — moving
  them breaks the bit-cell timing (the "sacred code" invariant).
- the denibble table is BUILT at runtime by the valid-disk-byte pattern test (not a static table) — the
  pattern is "MSB set and no two consecutive zero bits".
- a boot disk is validated by ($800)==1 and ($801)≠0 before transferring control to $0801.
- recalibrate steps the phases with inter-step waits; the head must reach the track-0 stop before reading.

**EVIDENCE.** C6XXcode's RDADR/RDHD/RDSECT/RDATA are the classic Apple RWTS read; the DCB.B alignment
padding and the "$C65E sacred" comment lock the position; C6extnsn's MAKTBL builds DNIBL by the
TBLLOOP pattern test; the boot validation ($800/$801) is in BootCode. Dated: 16-Mar-85 MSA "Boot block
must be $800=$01, $801<>$00".

**PROVENANCE.** GS/OS 6.0.1 SmartPort `C6XXcode.aii`/`C6extnsn.aii` D2RECAL/MAKTBL/RDADR/RDATA
(Michael Askins 1985). occ. 1. MODE-S, owned-redrawn. (The denibble-table BUILDER folds in here as the
table-gen sub-technique, not a separate entry.)

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
