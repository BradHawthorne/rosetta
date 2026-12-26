# CIDAR PASS-2 gap-debt ledger

**Purpose.** The per-wave completeness-critics (`orchard-pass2-gaps-waveN.md`) produce findings, but a
gaps-log that is only ever *appended* decays into noise — nothing consumes it. This ledger is the
**standing, prioritized PASS-2 backlog** the critics feed and a PASS-2 pass *drains*. Every wave's critic
files its actionable items here; a PASS-2 wave picks the top items, re-distills/folds/fixes, and flips them
`DONE`. The ledger is the closed loop: **distill → critic → gap-debt → PASS-2 → distill**.

**Convention.** One row per actionable item. `type` ∈ {OVER-MINT (fold), MISSED (add), MIS-FOLD (re-route),
CORRECTNESS (wrong bytes — fix now-ish), DEPTH (regional under-walk), EDGE (cross-leg)}. `pri` ∈ {HIGH, MED,
LOW}. `status` ∈ {OPEN, IN-PASS-2, DONE}. CORRECTNESS items are factual errors in shipped specs and jump the
queue. When a PASS-2 pass closes an item, set status=DONE + the closing commit.

> Status note: the library is SPEC-ONLY (0 impls built). These are spec/coverage debts; the *ownership* debt
> (build conformant impl + morphiigs oracle-gate each spec) is a separate, not-yet-started program tracked in
> the coverage ledger's "owned_status" column (all `delegated` today).

| pri | type | wave | item | action | status |
|---|---|---|---|---|---|
| **HIGH** | CORRECTNESS | W9 | `serial_port_config_schema` (modem) inverts Echo/Buffering `$10/$11` — should be Echo=base+4, Buff=base+5 (byte-confirmed vs `GSFirmware/Serial/equates.aii` DEFECHO=4/DEFBUFF=5) | fix the byte map in the modem candidate + re-render | OPEN |
| **HIGH** | CORRECTNESS | W9 | `serial_port_bram_settings` (printer) labels popup cells 1-based — should be 0-based (default baud cell=13 → item 14 = 9600) | fix the printer candidate + re-render | OPEN |
| **HIGH** | OVER-MINT | W9 | modem≡printer **byte-identical twins** minted twice: `serial_port_config_schema`≡`serial_port_bram_settings` (one port-parameterized schema) + `reactive_cdev_rebuild`≡`cdev_live_reconfigure_poll` (identical `handle_run`) | consolidate each pair → ONE port-parameterized canonical; the RunCDEV pair CONSOLIDATED (reactive_cdev_rebuild occ.2; cdev_live_reconfigure_poll retired); the serial-schema pair is NOT a dup — parallel-but-disjoint foundation-freeze contracts w/ different cell maps ($0d-$17 vs $01-$0b) | PARTIAL-DONE 2026-07-06 |
| **HIGH** | OVER-MINT | W9 | `aug.ctlpanel.nda` `bram_commit_to_system` is a HARD DUP of W9 `cdev_bram_hw_reapply` (keyboard) — same `SetupFromBRAM`/`ToBRAMSetup $E10094` routine, which the keyboard spec PRE-RESERVED for "a future CtlPanelNDA distillation" | fold `bram_commit_to_system` → `cdev_bram_hw_reapply` occ.2; retire the `system/` dup | DONE 2026-07-06 |
| MED | OVER-MINT | W9 | **setting-bind family** scattered 5 ways for ONE mechanism (`indexed_popup_setting_bind` / `tabled_setting_control_bind` / `checkbox_bram_bind` mis-routed for radio / `bram_param_accessor` under-routed) | unify to ONE root with {affine, table, radio-whole-byte, bit-RMW} variants; rest = witnesses | OPEN |
| MED | OVER-MINT | W9 | **personality/control-set family** minted ×2 + mis-folded ×2 (`machine_variant_control_set`≡`personality_conditional_cdev`; printer/ramdisk mis-folded to `cdev_dynamic_rect`) | ONE "select-one-of-N control-template list by discriminator" root + variants | OPEN |
| MED | DEPTH | W9 | the 3 WATCH pieces (`netprinter`/`time`/`ctlpanel.nda`) under-walked the occ-bump/cross-edge layer | re-walk the occ-bump/cross-edge layer of the 3 large pieces | OPEN |
| LOW | MISSED | W9 | ~7 missed prims / 2nd-witnesses + 3 latent source bugs noted | add on the PASS-2 pass | OPEN |
| **HIGH** | MISSED/DEPTH | W8 | `gsos.p8` ProDOS **on-disk FS-engine family** (~3,100 lines of `MliSrc.aii` reduced to 2 shells): `prodos_file_storage_tree` / `volume_bitmap_alloc` / `prodos_directory_search` / `vcb_volume_mount` / `file_mark_eof_model` + `Ram.n` synth-volume | re-distill the FS-engine region; **`diskiigs`-authoritative** = top depth-relevant target | OPEN |
| MED | MIS-FOLD | W8 | `aug.mediactl` P2000 bit-bang annunciator-GPIO transport collapsed into the P4200 RS-232 occ-bump (category error) | un-fold; mint the bit-bang transport on its own merits | OPEN |
| MED | MISSED/DEPTH | W7 | `tb.printerdrivers` LW (QuickDraw→PostScript: prolog-dict / font-transcode / halftone / PicComment) + AppleTalk PAP-session under-walked (~8.6 KLOC/prim) | re-walk LW + AppleTalk on their own merits | OPEN |

| **HIGH** | DEPTH | W1/W2 | **the big GS Toolbox managers were walked SPARSELY (pre-census-gate)** — `tb.windmgr` (27 KLOC→2), `tb.controlmgr` (16→2), `tb.menumgr` (16→5), `tb.qdaux` (23→7), `tb.textedit` (28→8), `tb.patch` (11→3), `tb.tl` (10→3). The WDEF/CDEF/MDEF defproc-fold into `defproc_dispatch` is LEGIT dedup, but the **non-defproc management logic** (window-list/update-region/drag-grow-zoom; control-tracking/value/part-codes; menu-tracking/MenuKey; the TextEdit editing engine; the QDAux CopyBits/region/seedfill depth) is under-walked. These are the **most Orchard-critical** pieces (the HI chrome the ADR-0007 skinning rides on) | re-walk each manager's management layer with the per-region census gate; expect +50–150 prims | OPEN |
| **HIGH** | DEPTH | census-fix | **the KERNEL + FSTs were under-walked, HIDDEN by the EXT-undercount** (the `.src`/`.fst` blind spot; now exposed by the blocklist census): `gsos.os` (`SCM.src` 58 KLOC → 8 prims = **7.28 KLOC/prim** — THE rock-solid-base-critical re-walk) + `gsos.fst.hfs` (33 KLOC → 8 = 4.14) + the FST family (`gsos.fst.msdos` 2.6 watch). The kernel + FSTs ARE the owned base — per "no quicksand", they cannot ship thin. | re-walk `SCM.src` (kernel) + the FST family with the per-region census gate | OPEN |
| MED | DEPTH | audit | the 2.0–3.0 KLOC/prim WATCH band (`tb.resourcemgr` 2.9 / `fw.monitor` 2.8 / `gsos.fst.msdos` 2.6 / `tb.mm` 2.4 / `tb.fontmgr` 2.4 / `tb.scrap` 2.2) — mildly thin, below the gate but worth a confirming re-walk | spot-re-walk; confirm dense-by-dedup or add prims | OPEN |

**First PASS-2 candidates (when drained):** the 2 W9 CORRECTNESS fixes (cheap, factual) → the W9 over-mint
consolidation (5 clusters, ~11 prims → ~33 real) → the W8 `gsos.p8` FS-engine family (the highest
*ownership*-relevant target, since `diskiigs` half-implements it from no authoritative source).

**Methodology link.** The W9 over-mint cluster is the empirical case for [methodology v2](cidar-methodology-v2.md)
suggestion #2 (explicit per-candidate `disposition` + a cross-piece dedup step at reconcile): a disposition-driven
reconcile would have caught the modem≡printer byte-identical twins at fold time, before they shipped with a
correctness drift.
