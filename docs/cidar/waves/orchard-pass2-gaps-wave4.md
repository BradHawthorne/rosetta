# PASS-1 WAVE-4 critic gaps — feed for PASS-2

**Date**: 2026-06-27 · **Branch**: `cidar-methodology` · **Author**: per-wave completeness critic (SKEPTICAL).
**Scope**: the 10 distinct WAVE-4 pieces — `fw.monitor`, `fw.smartport`, `aug.ctlpanel.core`,
`aug.ctlpanel.intfs`, `gsos.drv.appledisk35`, `gsos.drv.console`, `gsos.drv.scsi`, `tb.sound`,
`tb.animation`, `tb.sane`.
**Method**: re-walked the SOURCE (`<gsos-source>/IIGS.601.SRC`, CR→LF) against the
distilled INDEX rows + spec files. Default-to-finding-gaps. This is a GAPS LOG (read-only on the shared
library; no INDEX/CURATION/include edit) — it records what PASS-2 should re-distill.

**Overall verdict**: WAVE-4 quality was HIGH and notably DEEPER than wave 3 for the toolset interiors —
`tb.sane` (19 prims, the transcendental/financial/RNG fan-out captured), `tb.sound` (the DOC oscillator
IRQ-drain + GLU register-port FOUNDING family), `tb.animation` (compiled-sprite codegen + the
stage-clip-IS-collision insight), and `gsos.drv.console` (the byte-state-machine + the MouseText/inverse
remap) are deep and overlay-complete. The self-check clearly ran on the toolsets.

The real gaps cluster in **`fw.monitor`** — a 19-file/~330KB piece distilled to only 7 prims + 3 merges,
walked with the *debugger-ancestor lens* (mini-asm / memdump / handshake) that MISSED the entire
**slot/bus/speed arbitration stratum** — which is, ironically, the single highest-value firmware
cluster for the A2Fusion card (the card lives in slot 3 and claims the $C8xx expansion ROM). This is the
WAVE-4 analog of the WAVE-3 *FST-interior lens gap*: the right lens for `fw.monitor` is the
hardware-bus-contract lens, not the debugger lens. Secondary gaps in `gsos.drv.console` (text-viewport
scroll) and `gsos.drv.scsi` (auto-REQUEST-SENSE error recovery).

---

## A. MISSED REUSABLE PRIMITIVES (PASS-2 should add)

### A1. `fw.monitor` slot/bus arbitration cluster — the HIGHEST-VALUE gap (A2Fusion-critical)
`fw.monitor` yielded 7 prims (mini_assembler/oplen/hw_register_handshake/dual_checksum/memdump/
line_input/literal_entry) + grounded 5 debugger prims, but the 19 `.aii` files contain a slot/bus/speed
arbitration family that is **entirely uncaptured** and is the most card-relevant firmware in the leg:

- **`slot_arbiter_grant`** — `SLOT.ARBITER.aii` `SLOTARBITER`/`CHECKSLOT`/`SLOT3REQ` (lines ~84-160):
  validate a requested slot, strip the external bit, handle slot 3 as a special case, read `SLTROMSEL`,
  build the slot-config word (`EOR #$00FF`), grant-or-deny (C=0/C=1). This is the internal-vs-external
  slot ROM **claim/grant** — DISTINCT from the captured `slot_scan_enum` (that reads SLTROMSEL bits to
  ENUMERATE candidates; this ARBITRATES/grants a specific slot). The A2Fusion bus contract (the card
  claiming slot 3) is exactly this shape. MISSING.
- **`system_speed_control`** — `SLOT.ARBITER.aii` "Set System Speed" (lines ~20-36): set the CPU speed
  (00=1.0MHz / 01=2.6MHz / 10=>2.6MHz / 11=no-change) in preparation for a **speed-dependent device
  driver**, returning the PRIOR speed so the caller restores it (a save/set/restore bracket around a
  timing-sensitive driver call). Directly relevant to the card's snoop timing (the speed-dependent-driver
  bracket is precisely the discipline the live-bus path needs). MISSING — not a memdump/handshake variant.
- **`slot3_expansion_rom_claim`** — `SLOT3.C8.CF.aii` (41KB, "$C800 Video Firmware"): the slot-3
  $C800-$CFFF expansion-ROM space switch-in — copy the $F8 ROM into the language card on ID-byte
  mismatch, set up the screenholes, claim the $C8xx window. This is the slot-3 firmware-claim path the
  A2Fusion card is the modern occupant of. A reusable "claim the shared $C8xx expansion-ROM window for a
  slot, with the $CFFF release convention" idiom. MISSING (the captured `slot_scan_enum`/`firmware_hook_patch`
  do not cover the $C8xx claim/release).
- **`bram_clock_serial_codec` + `bram_default_restore`** — `BRAM.INTR071.aii` (45KB)
  `INITCLOCK`/`WRITESTD`/`WRITE1BYTE`/`CPDEFTBL`: the battery-RAM/clock-chip SERIAL protocol (bit-banged
  byte send to the clock chip) + the **default-parameter-table restore with checksum** (CPDEFTBL → BRAMBUFFER
  → BATTERYRAM, validate/repair on bad checksum). `hw_register_handshake` already FOLDS "the clock-chip
  XTNDBRAM command path" (good), but the CPDEFTBL default-restore-on-corruption is a distinct
  data-recovery idiom and the `aug.ctlpanel.core` `bram_param_accessor` is the *accessor*, not the
  firmware writer/default-restore. PASS-2: capture or explicitly fold-with-rationale (occ-bump candidate
  to `bram_param_accessor` + `hw_register_handshake`, but the default-restore is new).

> The fw.monitor 7-prim count is the WAVE-4 census red flag: the largest firmware piece (19 files) got
> fewer prims than `tb.sound` (12 files → 7) or `gsos.drv.appledisk35` (2 files → 15). The lens, not the
> source, was thin. PASS-2 re-walks `fw.monitor` with the bus-contract lens.

### A2. `gsos.drv.console` text-viewport scroll
`Console.aii` `scroll_up`/`scroll_down`/`cmp_bnds`/`scroll_base`/`scroll_copy`/`clr_line` (lines
~3846-3940): scroll a BOUNDED text viewport by line-copy (top↔bottom direction-parameterized) and clear
the vacated line, updating `origin_v`. This is the text-mode analog of the captured (QD)
`scroll_via_blit` / `scroll_runcode` — a distinct **bounded-region text scroll** primitive. The
`console_state_machine` spec NAMES the $16/$17 scroll handlers but does not lift the
bounded-window-line-copy-and-clear engine as its own prim. Plus the **`cons_wrap` auto-margin-wrap→scroll**
flow-control (cursor past the right margin wraps, past the bottom margin triggers scroll_up) — the
terminal flow invariant. MERGE-candidate with the QD scroll family, but the text-cell flavor is distinct.

### A3. `gsos.drv.scsi` auto-REQUEST-SENSE error recovery + read-ahead cache
`SCSI Filter read` imports `auto_sense_data`/`sense_data`/`r_get_cache`/`r_all_in_cache`:
- **`scsi_auto_request_sense`** — on a CHECK-CONDITION status, auto-issue a REQUEST SENSE and stash the
  sense bytes (`auto_sense_data`) so the caller gets the error detail without a second round-trip. The
  canonical SCSI error-recovery idiom; NONE of the 9 distilled SCSI prims
  (private_directpage_swap/cmd_translation_table/capability_bitmap_gate/logical_physical_block_xlate/
  partition_map_build/deferred_result_latch/sector_size_adapter/canned_command_issuer/return_addr_self_locate)
  cover the sense/retry path. MISSING.
- **`scsi_read_ahead_cache`** — `r_get_cache`/`r_all_in_cache`/`cache_blks` (the "are they all in the
  cache?" read-coalescing, with the 512/532-byte block-size gate). DISTINCT flavor from the captured
  AppleDisk3.5 `block_cache_coherent_io` (that is a coherent write-back I/O cache; this is a read-ahead
  hit-test). MERGE-candidate (occ-bump `block_cache_coherent_io`) but the read-ahead-hit-test variant is
  worth a witness.

### A4. `fw.smartport` Liron/external packet framing (provenance + possible fold)
`smartdrvr.aii` (59KB) is the external-SmartPort (Liron) path: synchronous FM byte send/receive over the
IWM data register with a **rolling-EOR checksum + MSB-pop** framing (lines ~322-523), `SEEKZERO`
recalibration, BSY/REQ wait-or-timeout. The 16 SmartPort prims capture `gcr_7and1_codec` +
`req_bsy_handshake` (the internal/3.5 path). PASS-2: confirm whether the FM-byte-packet-with-rolling-checksum
framing of the EXTERNAL path is folded into `gcr_7and1_codec`/`req_bsy_handshake` (occ-bump) or is a
distinct `fm_packet_checksum_frame` idiom. Likely a witness/occ-bump, not net-new — but flag it so the
external-SmartPort path is not silently assumed identical to the internal one.

---

## B. MISSED / UNDER-STATED LOAD-BEARING INVARIANTS

- **slot-3-is-special invariant** (A1): every slot-arbitration path branches slot 3 out first
  (`CMP #$03 / BEQ SLOT3REQ`) because slot 3 shares the $C8xx window with the internal video/80-col
  firmware — load-bearing for ANY card in slot 3 (the A2Fusion seat). Uncaptured because the arbiter prim
  is missing.
- **speed-dependent-driver bracket invariant** (A1): a timing-sensitive driver MUST be called inside a
  set-speed/restore-prior-speed bracket (the firmware returns the prior speed precisely so it can be
  restored). The live-bus snoop discipline mirrors this. Uncaptured.
- **$CFFF-releases-the-expansion-window invariant** (A1): the $C8xx claim is released by a read of $CFFF;
  any two cards sharing $C8xx rely on this. The card's bus contract depends on it. Uncaptured.
- **BRAM-checksum-then-default-restore invariant** (A1): a bad battery-RAM checksum triggers a restore
  from CPDEFTBL (never a silent corrupt-config boot). A data-integrity invariant; only partially present
  via the hw_register_handshake fold.
- **auto-sense-before-return invariant** (A3): a CHECK-CONDITION must be followed by REQUEST SENSE before
  the driver returns, or the error detail is lost on the next command. Uncaptured.
- **wrap-then-scroll margin invariant** (A2): the console scrolls only when the cursor advances PAST the
  bottom margin AND wrap is enabled — the order (wrap test → scroll) is load-bearing. Implicit only.

---

## C. DEPTH GAPS (SPECs shallower than the deeper-than-manuals bar)

- **`fw.monitor` as a piece** — the SPEC SET is shallower than a firmware-reference understanding of the
  IIgs ROM: it documents the interactive monitor (asm/disasm/dump/deposit) well but is SILENT on the
  bus/slot/speed/expansion-ROM firmware that is the monitor file-set's other half. A reader could not
  reconstruct the slot-3 claim or the speed bracket from the specs. This is a *lens* gap (per E), not a
  throughput gap — same shape as WAVE-3's FST interiors.
- **`console_state_machine`** — strong on the parser state machine + the +$20-bias clip, but defers the
  scroll engine (A2) and the auto-wrap flow-control to prose ("$16/$17 scroll") instead of a lifted
  bounded-scroll prim; a reader could not regenerate the scroll-and-clear from the spec.
- **SCSI specs** — the 9 prims describe the command-shape/translation/block-xlate/partition surface well
  but the WRITE/ERROR path (sense/retry/read-ahead, A3) is absent, so they are shallower than an
  SCSI-driver-level understanding (mirrors the WRITE-path gap the WAVE-3 critic found in HFS).

---

## D. CROSS-SUBSYSTEM / CROSS-LEG EDGES still open

- **`slot_arbiter_grant` / `slot3_expansion_rom_claim` / `system_speed_control` (A1) ↔ the A2Fusion
  bus-contract docs + `fw.ad35driver`/`fw.serial`/`fw.diagnostics` (pending)** — these firmware files
  re-exhibit slot-select + the $C8xx window; author the edge now so the slot/speed/expansion family is
  the shared provider and is not re-forked when the rest of GSFirmware is walked. HIGHEST-value open edge.
- **`bram_clock_serial_codec` / `bram_default_restore` (A1) ↔ `aug.ctlpanel.core` `bram_param_accessor`
  ↔ `aug.cdev.time`/`aug.cdev.general` (pending)** — the firmware writer, the OS accessor, and the CDEV
  UI for battery-RAM/clock params are three faces of one family; converge in PASS-2.
- **`scsi_auto_request_sense` (A3) ↔ `gsos.drv.appledisk525`/`unidisk35` (pending)** — the sense/retry
  recovery recurs across block drivers; the SCSI instance should be the provider.
- **`scsi_read_ahead_cache` (A3) ↔ `block_cache_coherent_io` (appledisk35)** — read-ahead vs write-back
  cache flavors; fold as occurrence/witness or split into a cache family in PASS-2.
- **console `text_viewport_scroll` (A2) ↔ the QD `scroll_via_blit`/`scroll_runcode` (tb.qd, done)** —
  the text-cell scroll is the same "copy a band, clear the vacated line" shape as the graphics scroll;
  fold as a cross-domain witness (graphics↔io) or keep as the text flavor.
- **`fw.smartport` external FM-packet framing (A4) ↔ `gcr_7and1_codec`/`req_bsy_handshake`** — confirm
  internal-vs-external SmartPort path identity; occ-bump or split.

---

## E. PROCESS NOTE for PASS-2 (the LENS rule, restated)
The WAVE-3 critic flagged a *lens* gap on the FST interiors (contract-surface lens missed the kernel
decomposition). WAVE-4 confirms the rule generalizes and names its WAVE-4 instance: **`fw.monitor` was
walked with the debugger-ancestor lens and missed the bus-contract stratum.** The piece-recon step (§1
RECON) should pick the lens from the piece's ROLE, not from its most-obvious file: a firmware piece's
PRIMARY value is its hardware/bus contract, even when its largest files are an interactive monitor. The
census red-flag (7 prims from 19 files vs 15 from 2) is the cheap detector — PASS-2 should add a
prims-per-file sanity check to the completeness critic so an under-walked large piece surfaces at
Reconcile, not at the next critic. The toolset pieces (sane/sound/animation/console) did NOT exhibit this —
their self-check clearly ran; the gap is specifically the firmware/driver floor walked with a non-hardware
lens.
