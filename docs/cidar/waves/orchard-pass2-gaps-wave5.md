# PASS-1 WAVE-5 critic gaps — feed for PASS-2

**Date**: 2026-06-28 · **Branch**: `cidar-methodology` · **Author**: per-wave completeness critic (SKEPTICAL).
**Scope**: the 10 WAVE-5 pieces — `fw.ad35driver`, `fw.serial`, `gsos.supervisory`, `tb.midi`,
`tb.midisynth`, `tb.notesynth`, `gsos.drv.appledisk525`, `gsos.drv.slinky`, `gsos.drv.ram5`,
`gsos.fst.highsierra` — re-examined against the 71 entries the Reconcile (`d59206e3`) folded.
**Method**: re-walked the SOURCE (`<gsos-source>/IIGS.601.SRC`, CR→LF) with the
FIRMWARE/DRIVER = HARDWARE-BUS-CONTRACT lens (wave-4 rule). Default-to-finding-gaps. READ-ONLY on the
shared library; this records what PASS-2 should re-distill. No INDEX/CURATION/include edit.

**Overall verdict**: WAVE-5 was GENUINELY DEEPER than the census suggests for the SMALL pieces — `fw.serial`
(the `cn00_pascal_firmware_rom` spec is excellent: the $Cn00 Pascal-1.1 signature+offset table, the magic
frozen offsets, the $C8/MSlot expansion-ROM bracket, the Y=$N0 INY-cascade, the parameterized-template
insight — a model firmware-contract entry), `gsos.drv.slinky`/`gsos.drv.ram5` (the `linear_addr_window` +
`windowed_block_store` PSRAM-window family), and the audio pieces (the cross-piece dedup fired correctly).

**The gaps cluster in the TWO LARGEST pieces, both UNDER-WALKED on the prims/file metric:**
- **`gsos.supervisory`** — the SCSI Manager alone is ~470KB of source (`SCSIM.Mgmnt` 119KB +
  `SCSIM.Misc` 103KB + `SCSI.Manager.src` 235KB) and the whole piece (SCC + SCSI) yielded only 6 prims.
  That is the WAVE-5 census red flag (6 prims from the single largest driver in the leg). The SCSI manager
  was walked with a generic-SCSI lens (phase sequencer + arbitration) and MISSED its dual-hardware-
  controller architecture, its pseudo-DMA blind-transfer engine with bank-crossing math, and its resident
  bus-SNOOPER hook — all three the most A2Fusion-relevant idioms in the piece.
- **`gsos.fst.highsierra`** — 11413 lines distilled to ~7 prims; the CD-ROM **XA/XAR extended-attribute**
  layer is under-lifted (mirrors the wave-3/4 FST-interior + write-path lens gap).

Secondary: a missed cross-piece WITNESS edge (`fw.ad35driver` re-exhibits the SmartPort `cmd_shape_table`
PARMCTAB pattern — an occ-bump the Reconcile's ~30 occ-bumps list did NOT include), and an under-lifted
SmartPort device-side SUB-CODE/extended-call decode in the AD35 firmware.

---

## A. MISSED REUSABLE PRIMITIVES (PASS-2 should add)

### A1. `gsos.supervisory` SCSI pseudo-DMA blind-transfer with BANK-CROSSING split — HIGH-VALUE (A2Fusion-relevant)
`SCSIM.Mgmnt` (lines ~2386-3022) implements a **pseudo-DMA (PDMA) blind block transfer** engine that is
NOT the captured `autoincr_dma_window` (that is provenanced to the **Sound Tool Set** DOC-RAM auto-increment
window — a different device + a different flavor). The SCSI PDMA engine:
- enables pseudo-DMA receive/send mode in the chip (`sta >idmarecv,x` / `sta >dmasndreg,x`, the
  `#pseudo_dma` mode bit), then blind-transfers a host buffer without a REQ/ACK per byte;
- carries a real **host-RAM DMA descriptor** set (`DMA_dma_addr`/`DMA_dma_cnt`/`DMA_dma_bank`/
  `DMA_direction`) and, critically, **detects a 64K bank boundary crossing** (`DMA_do_bank_chk`): it adds
  count to addr, compares, and on wrap does a **two's-complement split** (`sbc DMA_dma_cnt ;Convert to two's
  compliment`) to transfer the within-bank prefix, bump the bank, and continue — the classic 16-bit-DMA
  bank-boundary problem.
This bank-boundary-split DMA contract is exactly the abus/PSRAM stratum the A2Fusion card reasons about.
MISSING (no `scsi_pseudo_dma` / `bank_crossing_dma_split` prim; `autoincr_dma_window` is the wrong device
and does not carry the bank-cross split). PASS-2: add `bank_crossing_dma_split` (or `pseudo_dma_blind_xfer`)
provenanced to the SCSI manager, cross-edged to `autoincr_dma_window` as the no-bank-cross sibling.

### A2. `gsos.supervisory` DUAL-CONTROLLER variant dispatch (NCR-5380 `oscsi_*` vs Cocoon `cocoon_*`)
`SCSIM.Mgmnt` carries TWO complete, parallel SCSI hardware drivers selected by a vector table:
`oscsi_irq_hand/phases/setup/arbitrate/select/data_out/.../msg_in` (the NCR-5380 + "sandwich chip" path)
AND `cocoon_irq_hand/phases/setup/.../write` (the Apple "Cocoon" DMA-SCSI ASIC path), with `cocoon_tbl` /
`cocoon_tbl2` as the per-variant address tables. The captured `scsi_phase_sequencer` walked ONLY the
`oscsi_*` (5380) path with real depth (the DMA-toggle phase-mismatch quirk, wait_for_phase) but is SILENT
on the **one-manager-two-hardware-backends** abstraction — a reusable "runtime-select a controller-variant
vector table at hwd_check time, then dispatch every phase through it" idiom. This is precisely the shape a
card needs to support more than one host SCSI configuration, and the GS/OS-guts ancestor of any
hardware-abstraction-layer dispatch. MISSING (`controller_variant_dispatch` / `hwd_variant_vector_table`).
NOTE: `oscsi_hwd_check`/`cocoon_hwd_check` are the probe that picks the table — author the prim around that.

### A3. `gsos.supervisory` resident bus-SNOOPER hook (`snooper_ptr`) — A2Fusion-relevant
`SCSIM.Misc` (lines ~30,184-185) imports and installs `snooper_ptr` — a manager-resident pointer to an
external "snooper" CDA the SCSI manager calls into (the high word cleared, the zero-page address stashed).
A **driver-resident bus-snoop/trace hook** installed into a live supervisory driver is the direct GS/OS-guts
ancestor of the A2Fusion read-only bus-snoop model AND of `journal_tap`/`trace_history_log` (system-side).
Uncaptured. PASS-2: capture `resident_snoop_hook` (a driver exposes a pluggable observer pointer that every
transaction calls), cross-edged to `journal_tap` + the A2Fusion snoop docs. The bus analyzer literally
already lived in the GS/OS SCSI driver — a strong continuity datapoint.

### A4. `gsos.supervisory` calibrated `millisec_delay` busy-wait (speed-independent timing)
`SCSIM.Misc` `millisec_delay` + `adjtout` (timeout adjustment): a busy-wait calibrated to wall-clock
milliseconds that must hold across the IIgs fast/slow speed states (it pairs with `speed_throttle_bracket`).
A reusable **speed-independent calibrated delay / timeout-scaling** idiom for any timing-sensitive bus driver
(the snoop-timing analog). The captured `speed_throttle_bracket` SETS the speed; the calibrated delay that
must remain correct UNDER a speed change is distinct and uncaptured. MERGE-candidate (occ-bump
`speed_throttle_bracket`) OR a witness `calibrated_busy_wait` — flag for PASS-2.

### A5. `fw.ad35driver` SmartPort device-side SUB-CODE dispatch + standard-vs-extended decode
`mainline.aii`: beyond the per-command `FNTABLE`+`PARMCTAB` front door (see B/C below), the Status handler
(`STATUS`/`STATOKAY`, lines ~588+) does a **nested status SUB-CODE dispatch** (`sctable`, a second jump
table indexed by `CMDSCode` with an `nscodes` range gate) and a **standard-vs-extended call decode**
(`BIT ext_flag` / bit-6 → 2-byte vs 4-byte volume size, the `INY` skip of the extended param). The
SmartPort device-call ABI's "extended (24-bit) vs standard (16-bit) parameter list" decode is a distinct
reusable firmware-contract idiom (every SmartPort device receiver must implement it) and is the receiver
counterpart to the caller-side marshal. The captured AD35 prims are all the SWIM/ISM MFM media layer; the
**SmartPort command-RECEIVER protocol** (sub-code table + ext/std decode + status-word assembly) is
under-lifted. MISSING as its own prim (`smartport_extended_call_decode` / `nested_subcode_dispatch`).

### A6. `gsos.fst.highsierra` CD-ROM XA / XAR extended-attribute layer
`HS.FST.src` (11413 lines) handles the **Extended Attribute Record (XAR)** layer (`dir_xar_len`,
`pt_xar_len`, `check_xa`, the `xa_string = 'CD-XA001'` label match at `vol_xa_label_1`=1024, the `xa_bit`
state flag, `xa_offset`=14 system-use offset, "Apple Extensions on CD-ROM XA discs", "skip associated file
entries before its companion"). The distilled HS prims (`format_offset_dispatch_table`, `iso_path_table_search`,
`interleaved_extent_block_calc`, `volume_descriptor_scan`, `sysuse_ext_decode`, `disk_switch_retry_recover`,
`read_only_fst_gate`) cover the ISO/HSF format-offset + path-table + read-only-gate well, BUT the **XA/XAR
extended-attribute parse + the associated-file-skip + the XA-label probe** is a distinct CD-ROM-mode layer
(`sysuse_ext_decode` is the SUSP/System-Use field decode, NOT the XAR/XA-Mode-2 attribute record). MISSING
or under-folded. PASS-2: capture `xa_attribute_record` (or occ-bump `sysuse_ext_decode` WITH a rationale that
the XAR layer is distinct from the System-Use SUSP layer). 11413 lines → 7 prims is the FST census red flag.

### A7. `fw.serial` SCC baud-rate time-constant computation (BRG divisor)
`serialdrvr.aii` (3560 lines) programs the SCC baud-rate generator: the command parser maps a BAUD command
to a **time-constant / divisor** loaded into the SCC BRG (WR12/WR13), plus the WR4 parity/stop-bit fold
(`EOR >WR4,x`) and WR3 bits-per-char. The captured `config_to_register_remap` covers field→register mapping
GENERICALLY and `scc_shadow_reg_init` covers the WR-register shadow set, but the **baud→time-constant
arithmetic** (clock / (2 × baud × prescale) − 2, table-or-computed) is a distinct, reusable UART idiom worth
a witness — any served/snooped SCC must reproduce it. MERGE-candidate (occ-bump `config_to_register_remap`)
but flag the BRG-divisor computation specifically. Also the **special-condition error decode** (RR1
parity/framing/overrun → status, lines ~810-867) — likely folded into `scc_irq_change_demux`, confirm in PASS-2.

---

## B. MISSED / UNDER-STATED LOAD-BEARING INVARIANTS

- **DMA-bank-boundary-split invariant** (A1): a 16-bit DMA address + count that crosses a 64K bank MUST be
  split into a within-bank prefix transfer + a bank-bump + a remainder transfer (`DMA_do_bank_chk` two's-
  complement math); a blind transfer that ignores the boundary corrupts the adjacent bank. Load-bearing for
  ANY card-side DMA over the IIgs 24-bit address space. Uncaptured.
- **controller-variant-selected-once invariant** (A2): the SCSI hardware variant (5380 vs Cocoon) is probed
  ONCE at hwd_check and every subsequent phase dispatches through the chosen vector table — the manager never
  re-tests per call. The HW-abstraction discipline. Uncaptured.
- **snooper-called-per-transaction invariant** (A3): when a `snooper_ptr` is installed, EVERY transaction
  calls the observer (the trace is complete, not sampled) — the same completeness property the A2Fusion
  read-only snoop relies on (taps see 100%). Uncaptured.
- **calibrated-delay-survives-speed-change invariant** (A4): a millisecond busy-wait must remain correct
  across a fast/slow toggle — it pairs with the speed bracket, it does not assume a fixed clock. Implicit only.
- **extended-vs-standard-call decode invariant** (A5): a SmartPort device receiver MUST branch on the
  extended bit BEFORE reading the parameter list (24-bit ext vs 16-bit std pointers) or it mis-reads every
  buffer pointer. Load-bearing for the card's SmartPort/floppy-emulation receiver. Under-stated.
- **PARMCTAB-arity-validated-before-dispatch invariant** (C below): the per-command parm count is checked
  against the caller's supplied count BEFORE vectoring (PCountErr) — captured for SmartPort `cmd_shape_table`
  but the AD35 instance (a SECOND independent occurrence of the same contract) was not recorded as a witness.
- **XA-label-gates-XAR-parse invariant** (A6): the 'CD-XA001' label at offset 1024 must match before the
  driver trusts the XAR length fields / Mode-2 layout — a mis-detected XA disc reads attribute bytes as data.
  Uncaptured.

---

## C. DEPTH GAPS (SPECs shallower than the deeper-than-manuals bar)

- **`gsos.supervisory` as a piece** — the 6-prim SPEC SET is shallower than a SCSI-driver-level understanding
  of the single largest driver in the leg: it documents the SCSI phase/arbitration/SIB/auto-sense well but is
  SILENT on (1) the pseudo-DMA blind-transfer + bank-cross engine (A1), (2) the dual 5380/Cocoon controller
  abstraction (A2), and (3) the resident snooper hook (A3). A reader could not reconstruct the host-DMA path
  or the two-controller dispatch from the specs. This is a *lens* gap (generic-SCSI lens missed the
  manager's hardware-abstraction + DMA + snoop strata) — the WAVE-5 analog of WAVE-4's `fw.monitor` and
  WAVE-3's FST-interior lens gaps. The census detector fired (6 prims / ~470KB) and was not heeded.
- **`gsos.fst.highsierra`** — strong on the HSF/ISO format-offset dispatch + path-table + read-only gate but
  defers the XA/XAR Mode-2 extended-attribute layer (A6) to prose; a reader could not regenerate the XA-disc
  detection + attribute-record parse from the specs. Shallower than a CD-ROM-FST-level understanding (the
  WAVE-3/4 FST-interior pattern recurs).
- **`fw.ad35driver` SmartPort receiver** — the media (SWIM/ISM/MFM) layer is deep; the SmartPort command
  RECEIVER protocol (the sub-code table + ext/std decode + the device-status-word assembly, A5) is lifted
  only as `format_option_registry`/`sense_priority_encode` fragments, not as the receiver-ABI contract a
  card's floppy-emulation must present end-to-end.

---

## D. CROSS-SUBSYSTEM / CROSS-LEG EDGES still open

- **`cmd_shape_table` (SmartPort `C5XXcode.aii`, wave 4) ↔ `fw.ad35driver` `mainline.aii` PARMCTAB+FNTABLE
  (THIS wave)** — a MISSED cross-piece WITNESS. The AD35 firmware re-exhibits the identical per-command
  param-count + data-direction descriptor table validated-before-dispatch pattern (`PARMCTAB %S0000PPP`,
  compared to `CMDPCount`, `PCountErr`). The Reconcile's ~30 occ-bumps did NOT include `cmd_shape_table` even
  though fw.ad35driver is a clean second occurrence. PASS-2: occ-bump `cmd_shape_table` with the AD35 witness
  (strengthens the "SmartPort device-call ABI is THE shared dispatch contract" claim).
- **`bank_crossing_dma_split` (A1) ↔ `autoincr_dma_window` (Sound, wave 4) ↔ A2Fusion abus/PSRAM docs** —
  author the edge so the SCSI host-DMA-with-bank-split is the canonical bank-boundary provider and the sound
  auto-increment window is the no-bank-cross sibling; both feed the card's DMA reasoning. HIGH-value open edge.
- **`controller_variant_dispatch` (A2) ↔ `driver_module`/`call_dispatch`/`transport_dispatch`** — the
  one-manager-many-hardware-backends vector-table abstraction is a generalization of the captured dispatch
  prims; converge in PASS-2 (likely a new prim that builds-on `call_dispatch`, not a fold).
- **`resident_snoop_hook` (A3) ↔ `journal_tap`/`trace_history_log` (system) ↔ A2Fusion snoop** — the
  driver-resident observer pointer is the io/ hardware face of the system/ trace family; cross-edge them.
- **`smartport_extended_call_decode` (A5) ↔ `fw.smartport` (wave 4) `sp_param_list_marshal`/`bus_enumerate_
  assign`** — the receiver-side ext/std decode is the counterpart to the wave-4 caller-side SmartPort marshal;
  confirm whether it folds into `sp_param_list_marshal` (caller) or is a distinct receiver prim. The
  SmartPort firmware (`fw.smartport`, `fw.ad35driver`) and the loadable block drivers all re-exhibit it.
- **`xa_attribute_record` (A6) ↔ `sysuse_ext_decode` (SUSP) ↔ `gsos.fst.appleshare`/`gsos.fst.pascal`
  (pending)** — clarify the XAR(Mode-2)-vs-SUSP(System-Use) layering; the CD-ROM extended-attribute family
  recurs; pick the canonical home in PASS-2.
- **SCC baud `config_to_register_remap` (A7) ↔ the BRG-divisor computation** — occ-bump-or-split decision
  deferred; the served/snooped-SCC contract needs the time-constant arithmetic explicit.

---

## E. PROCESS NOTE for PASS-2 (the census detector should GATE, restated)
WAVE-4's critic recommended adding a prims-per-file sanity check to the completeness critic so an
under-walked large piece surfaces AT Reconcile. WAVE-5 is the proof it is still needed: `gsos.supervisory`
yielded 6 prims from the single largest driver in the leg (~470KB SCSI manager) and the Reconcile shipped it
`done` without the census flag firing — exactly the `fw.monitor` shape (7 prims / 19 files) one wave earlier.
PASS-2 SHOULD promote the prims-per-KLOC ratio to a HARD Reconcile gate (a large piece below the ratio
floor blocks `done` until a re-walk justifies the low count), not just a soft census note. The lens rule
also re-confirms: a SUPERVISORY DRIVER's primary value is its HARDWARE-ABSTRACTION + DMA + bus-observer
strata (A1-A3), even when its largest files read like a generic SCSI state machine — walk it with the
hardware-bus-contract lens, not the protocol-state-machine lens. The SMALL pieces (slinky/ram5/serial/audio)
did NOT exhibit this — their self-check clearly ran; the gap is specifically the two LARGE pieces
(SCSI manager, HighSierra FST) walked at insufficient depth.
