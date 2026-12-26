# prim.io.disk_ii_rwts -- CANONICAL SPEC (the ProDOS-8 Disk II block driver: block->trk/sec + GCR)

**CANONICAL PRIMITIVE:** `prim.io.disk_ii_rwts`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> Distillation of GS/OS 6.0.1 ProDOS-8 (the Disk II block driver). Owned-redrawn.
> The Disk II driver turns a ProDOS 512-byte BLOCK request into two 256-byte sector reads/writes on a
> 5.25 floppy: it maps the block number to a (track, sector-pair) with the ProDOS interleave, drives the
> $C08x soft switches (motor on, drive select, phase-step seek), and encodes/decodes the 6-and-2 GCR
> nibble stream -- with the write/read/read-address loops kept ON A SINGLE PAGE (timing-critical).

## ALGORITHM (language-neutral, owned-redrawn)

1. BLOCKIO: `CLD` (also an ID value), reset stepper phases, turn write-enable off (Q7L). DOCHECK bounds
   the block number (out of range => $27 IBDERR). A pad of NOPs aligns the following tables to a page.
2. BLOCK->TRACK/SECTOR: the block# is shifted (`ASL`/`ROL IBTRK` x5) to split into a track and a
   sector-pair; an `ORA #$10` adjusts for the upper 4 blocks of a track; the result selects the two
   physical sectors (ProDOS interleave) read into BUF and BUF+$100.
3. REGRWTS per sector: set retry count + recalibrate-once; compute the slot from the unit byte; stop
   other drives (CHKPREV); start the motor (MONTIMEH delay) + select the drive (MOTORON,X / DRV0EN,X with
   the +1 INX for drive 2); seek to the track (phase stepping).
4. GCR: the 6-and-2 nibble encode (write) / decode (read) + the address-field find (read-adr), each a
   loop that MUST NOT cross a page boundary (the comment block warns: 'virtually the entire write
   routine must not cross page boundaries' -- critical branches noted).
5. Return IBSTAT (carry=error): IBDERR $27 (i/o), IBWPER $2B (write-protect), IBNODRV $28 (no drive).

## INVARIANTS

- The write/read/read-adr GCR loops are PAGE-BOUNDARY-CRITICAL (cycle timing) -- a pad-of-NOPs aligns the
  code + tables; moving the code requires re-checking alignment. channel: side-effect (timing).
- `CLD` at BLOCKIO doubles as an ID value the kernel keys off. channel: record-layout.
- Q6L/Q6H/Q7L/Q7H select read / sense-wprot / write / write-store; MOTORON/MOTOROFF/DRV0EN are the motor
  + drive-select soft switches; phase-off ($C080+phase*2) steps the head. channel: record-layout (the
  $C08x register map is the hardware contract).
- Commands 0..3 only (MAXCMD=4): status/read/write/format. channel: errcode-value.
- Only one recalibrate (seek-to-0) per call (SEEKCNT). channel: side-effect.
- Errors: $27 i/o, $2B write-protect, $28 no drive. channel: errcode-value.

## EVIDENCE

- The driver header (the page-boundary CAUTION block); BLOCKIO/TRKSEC (the block->trk/sec shift); DOCHECK
  bounds; REGRWTS (motor/drive/seek sequencing); the Q6/Q7/MOTOR/DRV soft-switch equates; the IBDERR/
  IBWPER/IBNODRV codes. Revised 11/8/82 by J.R.H.

## PROVENANCE

- **Source**: GS/OS 6.0.1 ProDOS-8 Disk II block driver
- **Mode**: owned-redrawn source-input distillation
- **Authors**: James R. Huston (JRH) -- the Disk II RWTS 1980-86 (rev 11/8/82); Monte Benaresh (MB) -- the AsmIIGS port 1989
- **occ.**: 1
- **Owned-redrawn**: re-authored macro form; no Apple bytes copied.
