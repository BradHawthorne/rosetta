# PASS-1 WAVE-7 critic gaps — feed for PASS-2

**Date**: 2026-06-28 · **Branch**: `cidar-methodology` · **Author**: per-wave completeness critic (SKEPTICAL).
**Scope**: the 10 WAVE-7 pieces — `tb.printerdrivers`, `gsos.drv.unidisk35`, `gsos.drv.atrom`,
`gsos.fst.pascal`, `aug.adu`, `aug.cdev.monitor`, `aug.cdev.sound`, `aug.installer`,
`aug.videokeyboard`, `gsos.drv.etalk` — re-examined against the 68 entries the Reconcile (`13461e98`)
folded.
**Method**: re-walked the SOURCE (`<gsos-source>/IIGS.601.SRC`, CR→LF) with the
FIRMWARE/DRIVER = HARDWARE-BUS-CONTRACT lens (wave-4 rule), the HI-behavior lens for CDEVs/Finder,
and the prims-per-KLOC HARD census check (wave-6 escalation). Default-to-finding-gaps. READ-ONLY on
the shared library; this records what PASS-2 should re-distill. No INDEX/CURATION/include edit.

**Overall verdict**: the SMALL/MEDIUM pieces were walked WELL — `aug.videokeyboard` (9 prims / 7.4 KLOC,
and `synthetic_key_injection` = the ADR-0009 input PRODUCER is the standout, correctly the input-side
twin of the draw bridge), `gsos.drv.etalk` (the `card_call_gate` $Cn1E/MSLOT host↔slot-3 coprocessor
contract is exactly the A2Fusion-relevant lift), `aug.adu` (the APM/DDM WRITER twin KEEP-BOTH was the
right call), `aug.cdev.sound`/`aug.cdev.monitor` (the resident-vector-chain + the video-config HW-bus
contract were correctly lifted), and `gsos.drv.atrom` (resolved the wave-6 DEFERRED LAP/DDP gaps —
good cross-wave closure). The cross-piece folds (DOW→packed_datetime_codec, the 8 occ-bumps) were sound.

**BUT the prims-per-KLOC HARD gate (wave-6 escalation) was DEFEATED by a MISAPPLIED exemption on the
single largest piece in the wave — and it is the worst ratio yet measured, worse than `aug.finder`:**

- **`tb.printerdrivers` — ~85,781 lines of source across 13 driver build-units yielded ONLY 10 prims.**
  That is **~8.6 KLOC/prim** — the WORST ratio in the entire campaign (worse than `aug.finder`'s ~8.0).
  The Reconcile granted a **REPLICATED-ARCHITECTURE exemption** ("one imager × the IW family") — but
  that exemption is **only valid for the ImageWriter-architecture family** (`IW`/`NEW.IW`/`LQ`/`Epson`/
  `HP.DESKJET`/`TABASCO`/`IWEm`, which DO share the `entry`/`imager`/`printloop`/`metrics`/`dialog`/
  `spool` skeleton). It is **INVALID for two architecturally DISTINCT drivers that were folded into the
  same exemption and thereby UN-WALKED**:
  1. **`LW` (LaserWriter, ~11.8 KLOC `lw.asm` + `prepfile.asm` + `gs.dict`)** is a COMPLETE
     QuickDraw→**PostScript** translator — a different imaging model entirely (vector PS text, not a
     raster band). The Reconcile captured it as ONE spec-only stub `qd_to_postscript_emit`. That single
     stub collapses FOUR-PLUS distinct reusable engines (§A1–A4 below).
  2. **`AppleTalk` (~1.6 KLOC `appletalk.asm`)** is a **PAP (Printer Access Protocol) network-print
     session driver** — it was MERGE-FOLDED into `slot_firmware_card_output`→`Cn00-card`, which is
     **WRONG**: PAP is a network session over the AppleTalk stack, NOT a `$Cn00` card output. A whole
     spool-over-network session-lifecycle primitive was lost to a mis-fold (§A5).

  The "x4+x2 drivers sharing a technique set" framing in the Reconcile note is true for the IW family
  but FALSE as applied to LW + AppleTalk; the exemption should have covered ~6 drivers, leaving LW and
  AppleTalk to be walked on their own merits. The HARD gate must REJECT a per-FAMILY exemption that is
  silently extended across architecture boundaries.

Secondary: the IW color path + the TPrint record FAMILY were under-lifted (§A6); the installer's
2-bit action-matrix + nested-SuperScript container format are partly captured (§A7); two cross-piece
witness/occ-bump edges were missed (§A8).

---

## A. MISSED REUSABLE PRIMITIVES (PASS-2 should add)

### A1. `tb.printerdrivers/LW` PostScript prolog/dictionary download engine — HIGH-VALUE (io / imaging)
`LW/prepfile.asm` builds a **200-entry PostScript dictionary** (`/GSd 200 dict def`) and **downloads it
dynamically** to the printer as a procedure library before the job (the header notes the V-major change
from a static `gs.dict` text file to a dynamic-segment download). It defines the PS procedure namespace
the rest of the driver emits against (`/rf`, `/cf`, `/kwn`, `/spf`, `/tx`, `/vm`, …). This is a reusable
**imaging-prolog / device-procedure-library download** primitive: *stage a procedure dictionary on the
output device once, then emit compact calls into it* — the exact shape of a card command-list prolog
(stage a GPU "dictionary" of ops, then emit indices). MISSING (`qd_to_postscript_emit` is the per-op
emit, NOT the prolog/dict-download stage). PASS-2: add `device_proc_library_download` (or
`imaging_prolog_dict`), cross-edge to `peripheral_code_download_execute` (the SmartPort code-stage
sibling — both stage executable content on a downstream device before driving it) + the card
command-list prolog.

### A2. `tb.printerdrivers/LW` bitmap-font → PostScript-font downloader / re-encoder — HI / imaging
`LW/lw.asm` `MakeBMFont`/`BeginDict`/`DownLoadFile` + `prepfile.asm` `/rf` (`FontDirectory` known-test +
`definefont`), `/cf`, `/kwn`, the `AVec`/`Encoding` re-encode-vector build, and the `Times-Roman …
CharStrings/space` blank-glyph synth. This is a reusable **font-asset transcode + register-on-device +
re-encode** engine: take a local bitmap font, transcode it to the device's font format, register it in
the device's font directory under a mangled family name, and build a custom encoding vector. Directly an
Orchard "ship our font format → device/card glyph cache" ancestor and a sibling of `bitmap_scale_blit`/
`gs_font_record` (FontMgr). MISSING. PASS-2: add `font_transcode_download` (or `device_font_register`),
cross-edge to `gs_font_record`/`best_fit_rank` (FontMgr) + `font_transcode` (rfork mint).

### A3. `tb.printerdrivers/LW` halftone / spot-function / screen-frequency control — graphics
`prepfile.asm` `/spf` (the spotting function), `currentscreen`/`setscreen`, the `HalftoneType 1` dict
probe, and `currentscreen dup type /dicttype eq` branch select the device halftone screen at runtime.
This is the **device-side halftone-screen + spot-function control** primitive — the PostScript analog of
the IW-side `ordered_dither_screen` (which the Reconcile DID lift). The pair {`ordered_dither_screen`
(client-side ordered dither) ‖ `postscript_halftone_screen` (device-side screen/spot-function)} is the
"who owns the halftone" axis and both belong in the corpus. MISSING. PASS-2: add
`halftone_screen_control`, cross-edge to `ordered_dither_screen` (the sibling on the raster side).

### A4. `tb.printerdrivers/LW` PicComment encapsulated-PostScript passthrough — HI-behavior / extensibility
`lw.asm` handles the QuickDraw **PicComment** codes `PostScriptBegin`(190)/`PostScriptEnd`(191)/
`PostScriptHandle`(192)/`PostScriptFile`(193)/`PostScriptText`(194) — an application can inject RAW
PostScript into the print stream through the picture-comment side-channel, and the driver passes it
through verbatim (suppressing its own QD-derived emit between Begin/End). This is a reusable
**bottleneck side-channel / passthrough-escape** primitive: a render pipeline exposes a typed comment
channel through which a client injects device-native commands the pipeline emits verbatim. It is the
DIRECT ancestor of an Orchard "app emits raw card command-list through a QD PicComment" escape hatch —
the exact ADR-0007-adjacent extensibility seam (a look-through, not a look-only). MISSING (and notably
distinct from `qd_bottleproc_capture`, which CAPTURES QD calls — this one PASSES a native escape
THROUGH the bottleneck). PASS-2: add `piccomment_native_passthrough`, cross-edge to
`qd_bottleproc_capture` (the capture-side twin) + the card command-list escape.

### A5. `tb.printerdrivers/AppleTalk` PAP print-session lifecycle — MIS-FOLDED (network session, NOT Cn00-card)
`AppleTalk/appletalk.asm` is the **PAP (Printer Access Protocol)** print driver: `DevOpen`→`PAPOpen`
(with the **2-second open-arbitration** — PAP waits 2s for competing opens and accepts the
longest-waiting), `DevRead`/`DevAsyncRead`→`PAPRead` (with EOF-flag return + the async-vs-sync read-code
write-into-the-correct-param-block bug history), `DevWrite`→async `PAPWrite` (with a **write-timeout
timer** because a printer in an error state — out of paper/jam — never completes the write),
`DevStatus`→`PAPStatus`, `DevClose` (with the close-during-open-window guard), the session-refnum
capture, and the flow-quantum=1 convention. This is a reusable **spooled-session-over-network
lifecycle** primitive: open-with-arbitration, async-read/write with timeout, status-poll, guarded close
over a connection-oriented transport. It was MERGE-FOLDED into `slot_firmware_card_output`→`Cn00-card`,
which is a **category error** (PAP is an AppleTalk session, not a card $Cn00 output). PASS-2: UN-FOLD —
add `pap_print_session` (or generalize to `spooled_network_session`), cross-edge to `windowed_transaction`/
ATP (the transport below), `async_callback_vector` (gsos.drv.atalk), and `driver_dispatch_seam`
(PrintMgr, the DevOpen/Read/Write/Status/Close driver face above). Also re-examine whether the
`slot_firmware_card_output` occ-bump it was folded into still holds without this witness.

### A6. `tb.printerdrivers/IW` TPrint record FAMILY + the color path — under-lifted (system / HI)
`IW/hld.asm` defines the FULL **TPrint record family**: `TPrJob` (20B), `TPrStl` (18B, feed values),
`TprXInfo` (24B), `TPrStatus` (28B), the `prInfo` subrecord (14B), `iDev`/`wDev` device codes,
`bjDocLoop` values, `ColorCapable`(=2) spec bit, the `f5` color/bw flag — and `lld.asm` carries the
**color path**: `o_FGColor`/`o_BGColor`, `SetColorTable`/`Pointer to color palette values`, ribbon-color
select. The Reconcile lifted `print_record_metrics_model` (the metrics) but the **TPrint subrecord
family layout** (the canonical Apple print-record ABI the whole PrintMgr/driver contract is frozen
against) and the **color-print palette path** are under-lifted. The TPrint family is a frozen-ABI
contract (ADR-0009 contract-freeze relevance) — an owned PrintMgr must serve all four subrecords
byte-identically. PASS-2: deepen `print_record_metrics_model` to the full subrecord-family layout (or
add `tprint_record_family`) + add `printer_color_palette_path` (cross-edge to `rgb_to_kcmy_separation`,
the color-separation sibling already lifted).

### A7. `aug.installer` 2-bit action-matrix + nested-SuperScript container — partly captured (system)
`Install.asm` documents the **SuperScript** compiled format: a series of file-action records each with a
**2-bit action flag** crossed with date-comparison ({INSTALL: delete-and-copy | delete-only} ×
{REMOVE: delete | ignore}, gated by "delete if file's creation date/time …"), plus a **nested-script
container** (`ScriptParentLevel`, LengthWord + full DestinationPathname, the "invisible Standard Update
script" that is loaded + PATCHED before execution). `conditional_deploy_policy` + `install_script_compiler`
+ `deploy_filespec_record` cover most of this, but the **2-bit INSTALL×REMOVE action-decision matrix**
(a reusable deploy-action decision table) and the **parent-level nested-script container format** (a
self-describing deploy-manifest tree) are distinct enough to name. LOWER priority (the piece's ratio is
acceptable at ~2.3 KLOC/prim). PASS-2: consider `deploy_action_matrix` (2-bit install/remove × date) +
note the nested-container format as a `deploy_filespec_record` depth-extension witness.

### A8. Missed cross-piece witnesses / occ-bumps
- **`device_proc_library_download` (A1) ↔ `peripheral_code_download_execute` (gsos.drv.unidisk35, THIS
  wave)** — both stage executable content on a downstream device before driving it (PS dict download ‖
  SmartPort code download/execute). Author the edge; possibly the SAME root "stage-then-drive-downstream"
  primitive across the print and disk legs.
- **`gsos.fst.pascal` `pascal_text_dle_codec` ↔ the printer RLE/escape family** — the Pascal DLE
  text-codec is an escape-byte run-codec; confirm in PASS-2 whether it is the same shape as
  `rle_escape_packetizer` (printerdrivers) / `packbytes_rle` (MiscTools) — a possible 3-way escape-codec
  occ-bump rather than three leaves.

---

## B. MISSED / UNDER-STATED LOAD-BEARING INVARIANTS

- **prolog-staged-once invariant** (A1): the PostScript procedure dictionary is downloaded ONCE per job
  before any page emit; every subsequent page emits compact calls INTO that staged dict — a page emitted
  before the prolog download is undefined. The stage/emit ordering is load-bearing (and is exactly the
  card command-list prolog discipline). Uncaptured.
- **font-registered-under-mangled-name invariant** (A2): a downloaded bitmap font is registered in the
  device FontDirectory under a MANGLED family name (to avoid colliding with resident fonts) and emits
  must reference the mangled name; the re-encode vector must be built before first use. Uncaptured.
- **PicComment-suppresses-QD-emit invariant** (A4): between `PostScriptBegin`(190) and
  `PostScriptEnd`(191) the driver must SUPPRESS its own QuickDraw-derived emit and pass the app's raw PS
  verbatim — the escape channel OVERRIDES the normal bottleneck path. The look-THROUGH discipline.
  Uncaptured (and notably the inverse of the look-ONLY draw-bridge invariant).
- **PAP-open-arbitration-2s invariant** (A5): a PAP printer open waits 2 seconds for competing opens and
  accepts the LONGEST-WAITING requester; a close issued inside that window must be guarded (the 2–3s
  delay-before-close). Connection arbitration is dialogue-timed, not first-come. Uncaptured.
- **async-write-needs-timeout invariant** (A5): an async PAPWrite to a printer in an error state (out of
  paper/jam) NEVER completes — the driver MUST arm a write-timeout timer or it hangs. Output to a
  fallible downstream device requires a watchdog. Uncaptured (and a general rule for card-offload writes).
- **TPrint-subrecord-ABI-frozen invariant** (A6): the TPrJob/TPrStl/TprXInfo/TPrStatus subrecord byte
  layouts are the frozen print-record ABI; an owned PrintMgr/driver must produce/consume all four
  byte-identically (contract-freeze). Under-stated (only the metrics subrecord was lifted).

## C. DEPTH GAPS (SPECs shallower than the deeper-than-manuals bar)

- **`tb.printerdrivers` as a piece — the dominant gap.** ~85.8 KLOC / 10 prims (~8.6 KLOC/prim) is the
  WORST ratio in the campaign. The piece is walked at IW-FAMILY-OUTLINE depth: the shared ImageWriter
  raster skeleton (dither/separation/RLE/white-skip/band-loop/bottleproc) is well lifted, but the TWO
  architecturally distinct drivers folded under the same exemption — **LW (the entire QuickDraw→PostScript
  translator: prolog-dict download A1, font transcode A2, halftone control A3, PicComment passthrough A4)
  and AppleTalk (the PAP network-print session A5)** — are NOT lifted as primitives. A reader could not
  reconstruct how the IIgs drives a LaserWriter or spools to a network printer from the 10 specs. The
  HARD census gate fired (~8.6 KLOC/prim on the wave's largest piece) and the Reconcile shipped it `done`
  on a MISAPPLIED replicated-architecture exemption. PASS-2 MUST re-walk `LW` + `AppleTalk` on their own
  merits (the IW-family exemption legitimately covers the OTHER ~6 drivers), expecting ≥5 additional prims.
- **`aug.installer`** — acceptable ratio (~2.3 KLOC/prim) but the 2-bit action-matrix + nested-script
  container (A7) are deferred to prose; a reader could not reconstruct the exact INSTALL×REMOVE×date
  decision from the 11 specs.

## D. CROSS-SUBSYSTEM / CROSS-LEG EDGES still open

- **`device_proc_library_download` (A1) ↔ `peripheral_code_download_execute` (unidisk35) ↔ card
  command-list prolog** — the "stage executable/procedure content on a downstream device, then emit
  compact calls" root across the print + disk + card legs. Author; candidate single root.
- **`pap_print_session` (A5) ↔ `windowed_transaction`/ATP ↔ `async_callback_vector` (gsos.drv.atalk) ↔
  `driver_dispatch_seam` (PrintMgr)** — complete the print-over-AppleTalk layering and UN-DO the
  `Cn00-card` mis-fold.
- **`halftone_screen_control` (A3) ↔ `ordered_dither_screen` (IW raster)** — the "who owns the halftone"
  device-side ‖ client-side pair.
- **`piccomment_native_passthrough` (A4) ↔ `qd_bottleproc_capture` ↔ the card command-list escape** —
  the look-THROUGH escape vs the look-ONLY capture; both ride the QD bottleneck. A key ADR-0007-adjacent
  extensibility seam.
- **`font_transcode_download` (A2) ↔ `gs_font_record`/`best_fit_rank` (FontMgr) ↔ `font_transcode`
  (rfork mint)** — ship-our-font → device/card glyph register.
- **escape-codec 3-way occ-bump** (A8): `pascal_text_dle_codec` ‖ `rle_escape_packetizer` ‖
  `packbytes_rle` — confirm a single escape-run-codec root vs three leaves.

## E. PROCESS NOTE for PASS-2 (the HARD census gate must reject MISAPPLIED exemptions)
WAVE-6 escalated the prims-per-KLOC ratio to a HARD Reconcile gate WITH a replicated-architecture
exemption. WAVE-7 exposes the exemption's failure mode: it was granted PER-PIECE ("printerdrivers is
replicated") rather than PER-FAMILY, so it silently absorbed `LW` (PostScript — a DIFFERENT architecture)
and `AppleTalk` (PAP session — a DIFFERENT subsystem) along with the genuinely-replicated IW family, and
shipped the wave's largest piece at the WORST ratio in the campaign. The rule must tighten:
**a replicated-architecture exemption applies ONLY to the build-units that demonstrably SHARE the
skeleton (same file set / same imager), and MUST be justified build-unit-by-build-unit; build-units in
the same piece that do NOT share the skeleton (LW, AppleTalk) are walked on their own merits and counted
against the gate.** Had the gate been applied per-build-unit, the LW PostScript stratum (prolog/font/
halftone/PicComment) and the PAP session would have been caught at Reconcile, not in this critic pass.
Also re-confirmed (wave-4/5/6 rule): the network-print driver (`AppleTalk`) must be walked with the
TRANSPORT/session lens — folding it into `Cn00-card` is the same wrong-lens error as walking firmware
with a software lens. The SMALL/MEDIUM WAVE-7 pieces (videokeyboard/etalk/adu/monitor/sound/atrom/
unidisk35/pascal) did NOT exhibit the gap — their self-check ran; the WAVE-7 gap is concentrated in
`tb.printerdrivers` (dominant — LW + AppleTalk + the color/TPrint depth) + the A7/A8 minor items.
