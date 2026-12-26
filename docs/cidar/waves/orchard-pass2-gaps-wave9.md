# PASS-1 WAVE-9 critic gaps — feed for PASS-2

**Date**: 2026-06-29 · **Branch**: `cidar-methodology` · **Author**: per-wave completeness critic (SKEPTICAL).
**Scope**: the 10 WAVE-9 Control-Panel pieces — `aug.cdev.folderpriv`, `aug.cdev.keyboard`,
`aug.cdev.midi`, `aug.cdev.modem`, `aug.cdev.netprinter`, `aug.cdev.printer`, `aug.cdev.ramdisk`,
`aug.cdev.slots`, `aug.cdev.time`, `aug.ctlpanel.nda` — re-examined against the **44 entries** the
Reconcile (`c0111724`) folded.
**Method**: re-walked the SOURCE (`<gsos-source>/IIGS.601.SRC/A.U.G/CtlPanel`, CR→LF) with
the per-piece lens (HW-BUS/BRAM-contract for the device CDEVs; HI-behavior for the panels; the host/provider
lens for the NDA) PLUS the prims-per-KLOC HARD census gate, the per-REGION density check (the wave-8
lesson), AND — new this wave — an explicit **OVER-MINT check** (the Reconcile kept **7 of 10 MERGEABLE**
distiller-flagged candidates as NEW). Line counts re-measured by CR→LF, not self-report. READ-ONLY on the
shared library — this records what PASS-2 should re-distill/fold. No INDEX/CURATION/include edit.

**Overall verdict**: **NO census GATE fired** (worst single ratio is `aug.ctlpanel.nda` at 1.19 KLOC/prim;
wave average a very healthy **0.61 KLOC/prim** — 26.98 KLOC / 44 prims). As wave-8 warned, that clean gate
is exactly the tell: **the wave-9 failure mode is the INVERSE of wave-8's under-walk — it is OVER-MINTING.**
These CDEVs are occ-bump-heavy near-twins, the density is far below any starvation floor everywhere, and the
over-mint check fired hard: **~11 of the 44 kept-NEW prims are thin family slices or cross-piece duplicates
that should fold or consolidate.** The gap is concentrated in **five cross-piece over-mint clusters** plus a
**regional under-walk in the occ-bump/cross-edge layer** of the three large pieces (the only WATCH pieces).
Lead findings, ranked:

- **THE DOMINANT FINDING — the modem↔printer twin was minted TWICE, and the duplication produced a real
  CORRECTNESS DRIFT.** `aug.cdev.modem` and `aug.cdev.printer` are near-byte-identical twins (same author
  M.V. Stein, slot-2 vs slot-1; they differ only in {routing cell `$22`/`$21`, BRAM cell range
  `$0d-$17`/`$01-$0b`, default baud, device-name table order}). The wave walked them in parallel and the
  Reconcile failed to dedup: `serial_port_config_schema` (modem) ≡ `serial_port_bram_settings` (printer) —
  ONE port-parameterized schema minted as two `io/` canonicals; and `reactive_cdev_rebuild` (modem) ≡
  `cdev_live_reconfigure_poll` (printer) — **byte-identical `handle_run` source** minted as two `hi/`
  canonicals. Worse, the two unlinked schema specs DISAGREE on the cell encoding and **each carries an error
  the other got right**: the printer spec labels every popup cell 1-based while the modem (correctly) labels
  them 0-based (source-confirmed: default baud cell=13 → `ina` → item 14 = 9600); the modem spec INVERTS
  Echo/Buffering `$10/$11` while the printer (correctly) has Echo=base+4, Buff=base+5 (byte-confirmed against
  `GSFirmware/Serial/equates.aii`: `DEFECHO=4, DEFBUFF=5, DefPort2=DefPort1+12`). A FOUNDATION-FREEZE,
  system-wide contract with a within-wave self-contradiction — exactly the drift a single unified entry
  prevents. The wave-9 note's "clean census, no cross-piece same-technique-different-name collision" claim is
  FALSE for this pair.

- **THE SHARPEST SINGLE INSTANCE — `aug.ctlpanel.nda` minted a HARD DUPLICATE the library had explicitly
  pre-reserved as an occ-bump (the per-region WATCH result).** `prim.system.bram_commit_to_system` distills
  the exact host routine `SetupFromBRAM` (`and #updateSSfromBRAM / sec / jsl ToBRAMSetup $E10094`) that
  wave-9's own `prim.io.cdev_bram_hw_reapply` (keyboard) ALREADY owns — and `cdev_bram_hw_reapply.spec.md`
  literally says "the host-side ToBRAMSetup-dispatch may be re-owned by a future CtlPanelNDA distillation."
  This walk IS that distillation; it should have FULFILLED the deferral as occ.2, not re-minted a parallel
  prim in a different domain (`system/` vs `io/`). The NDA's own merge analysis even missed the same-routine
  sibling. Density on the NDA is healthy (1.19 KLOC/prim, the 8044-line body genuinely walked), so this is
  the wave-9 signal precisely: the per-REGION pass catches over-mint and missed provider primitives that the
  piece-average gate cannot.

- **THE BINDER FAMILY + THE PERSONALITY FAMILY were each scattered across 4-5 CDEVs under inconsistent
  names/routes.** (a) The control↔BRAM SETTING BIND was routed five different ways for one mechanism:
  Monitor→`indexed_popup_setting_bind` (affine), Keyboard→a NEW `tabled_setting_control_bind` (table),
  modem→`indexed_popup_setting_bind` (mis-routed; should be the table variant), printer→`bram_param_accessor`
  only (under-routed), time→`checkbox_bram_bind` (mis-routed; radio is a whole-byte enum write, not bit-RMW).
  (b) The "select-one-of-N control-template LISTS by a discriminator" mechanism was minted twice
  (slots→`machine_variant_control_set` ≡ modem→`personality_conditional_cdev`) and mis-folded twice more
  (printer ccc → `control_template`+`cdev_dynamic_rect`; ramdisk killresize → `cdev_dynamic_rect`). Both
  families want ONE root with discriminator/address-mode variants and the rest recorded as witnesses.

**Walked WELL (credit due)**: **`aug.cdev.ramdisk` and `aug.cdev.time` shipped ZERO over-mint** — the
correct posture, and notable because they were the two most temptingly-foldable pieces (ramdisk's spinner vs
`autorepeat_spin_track`; time's six sub-behaviors). `ramdisk_size_contract` is a model firmware-lens
distillation (the resize-needs-reboot contract, the `((TotalMem>>10)-256)>>5` max-from-installed-memory bound,
the `$FF`-sentinel heal, the ROM3-arm-via-`$54`+`$E115FF` split — all byte-verified against `cms`/`grs`).
`time`'s `segmented_datetime_control` is a faithful custom-CDEF (msgs 0..19, the double-draw swallow,
target==keyboard-focus, the GrafPort/PenState bracket) and its 5 sub-behaviors are verified-distinct
(`autorepeat_spin_track` is a CUSTOM `WaitMouseUp`/`GetTick` loop, NOT the action-proc `scrollbar_value_spinner`;
the year-2000-NOT-leap quirk is recorded). `folderpriv`'s headline `afp_folder_privilege_model` is byte-exact
(`masterValues[] {0,$07000000,$07070700,$07040400,$07030300}` matches `FolderPriv.c:102-108`; the
content-dependent pCount 3/4/5 matches the three sites). `slots`' `slot_config_settings_map` and
`serial_port_type_coupling` are HIGH-value, card-relevant, and correctly KEEP-BOTH'd against the runtime
SltROMSel readers with the BRC#51944 leave-firmware-alone rule. `netprinter`'s heavy occ-bump discipline
against the wave-8 Namer is verified-correct (`netprinter.h`/`sul.aii` md5-identical to Namer; the NBP/PAP
machinery genuinely shared) and `network_printer_binding`/`pap_bulk_download_keepalive`/`postscript_device_query`
are source-faithful. The keyboard `cdev_bram_hw_reapply` delegation contract is verified accurate against the
host source (ToBRAMSetup `$E10094`, SEC), not hand-waved.

**Where the gap is CONCENTRATED**: (1) the five cross-piece OVER-MINT clusters (§A — the wave's dominant
defect); (2) a recurring **occ-bump/family ROUTING failure** — binds mis-routed away from their precise
canonical, control-set selection scattered, the NDA's pre-reserved occ-bump ignored; (3) **dangling family
metadata** — `folderpriv` minted 6 standalone rows whose overlays still cite three umbrella files
(`setting_control_bind`, `cdev_settings_file`, `gsos_global_scope_bracket`) that were **never created on
disk**, leaving phantom "merge target" pointers; (4) **UNMATERIALIZED folds** — `midi`'s
`driver_folder_class_enumerate→plugin_capability_probe` and `ramdisk`'s `cdev_live_memory_gauge→
periodic_device_status_display` were declared only in staging JSON, the canonical specs never touched, so
load-bearing evidence/invariants are orphaned; (5) a **regional under-walk in the occ-bump layer** of the
three large pieces (`netprinter` fsp/gsd/gcp reconcile; `time` time.aii; `ctlpanel.nda` boot parade); and
(6) **a provenance mis-stamp** (`folderpriv` all 6 rows say "Day/Lyons" vs the source-true Greg
Branche/Darryl Lovato).

---

## Census table

| piece | source KLOC | new prims | KLOC/prim | verdict |
|---|---:|---:|---:|---|
| `aug.cdev.folderpriv` | 1.313 | 6 | 0.219 | OK — over-dense; 2 over-segmented + dangling family metadata + provenance mis-stamp + latent NULL-deref |
| `aug.cdev.keyboard` | 0.91 | 4 | 0.23 | OK — over-mint trim (binder STRONG + capability-range SOFT); net real yield ~2 |
| `aug.cdev.midi` | 1.77 | 3 | 0.59 | OK — 1 over-mint (`prefs_file`) + 1 UNMATERIALIZED category-error fold |
| `aug.cdev.modem` | 1.21 | 3 | 0.40 | OK — **3 cross-piece dups of the printer twin** + the `$10/$11` Echo/Buffering inversion |
| `aug.cdev.netprinter` | 4.77 | 6 | 0.79 | **WATCH** — regional under-walk (the Namer-absent fsp/gsd/gcp reconcile dismissed) |
| `aug.cdev.printer` | 1.15 | 3 | 0.38 | OK — **all 3 cross-piece dups of the modem twin** + the 0-based cell drift |
| `aug.cdev.ramdisk` | 1.387 | 2 | 0.69 | OK — **zero over-mint**; 2 mis-routed folds + 1 UNMATERIALIZED gauge fold |
| `aug.cdev.slots` | 0.921 | 4 | 0.23 | OK — 2 `hi/` over-mints (`machine_variant_control_set` STRONG, `dependent_setting_corrector` MODERATE) |
| `aug.cdev.time` | 5.189 | 6 | 0.86 | **WATCH** — **zero over-mint**; regional under-walk in the occ-bump/cross-edge layer |
| `aug.ctlpanel.nda` | 8.36 | 7 | 1.19 | **WATCH** — 1 HARD dup over-mint + 1 missed provider prim (boot parade) + 2 missed occ-bumps |
| **WAVE-9 total** | **26.98** | **44** | **0.61 avg** | **no gate fired; gap is OVER-MINT (≈11 prims) + regional under-walk, not density** |

---

## A. OVER-MINTED PRIMITIVES (PASS-2 should FOLD)

The wave-9-specific section. The over-mint check found substantial fat. It clusters into FIVE cross-piece
families plus a handful of per-piece thin slices. Net: of 44 kept-NEW, ~11 should fold/consolidate, leaving
a real yield of ~33.

### Cluster 1 — the serial-port BRAM config schema (modem ≡ printer) — HARD cross-piece dup

`prim.io.serial_port_config_schema` (modem, slot-2) and `prim.io.serial_port_bram_settings` (printer, slot-1)
are ONE port-parameterized schema minted as two `io/` canonicals. Both describe the identical 12-byte serial
default block (`DEFTYPE..DEFXONHS`), identical enum semantics (parity/baud/line/data-stop), identical +1/-1
popup & 0/1 checkbox encoding, identical `updateSSfromBRAM` activation; the ONLY differences are the `+$0c`
port offset and the default values. The printer candidate's OWN merge-hint predicted printer=occ.1,
modem=occ.2 of one family; Reconcile minted both occ.1 NEW. **Corrective**: collapse to ONE
`serial_port_default_block_schema` with `{port1 base $00 / port2 base $0c}` instances under a single freeze
contract; the unification also FORCES resolution of the two divergent errors below (which is why it matters
beyond bookkeeping). **Cross-edges**: each other; `config_to_register_remap` (the firmware activator);
`port_personality_swap` (the `$21`/`$22` arbitration); `slot_config_settings_map` (the Slots CDEV OWNS/writes
the `$22`/`$21` cell these only READ).

> **Two correctness defects the duplication created** (each spec is wrong where its twin is right; a unified
> entry single-sources the truth): **(1)** the printer spec labels every popup cell domain 1-based, but the
> cells are 0-based (`POPUP_CELL_IS_0_BASED`, §C) — a downstream FOUNDATION-FREEZE reader is off-by-one;
> **(2)** the modem spec inverts Echo/Buffering as "Echo @`$11`, Buffering @`$10`", but byte-confirmed against
> `equates.aii` it is ECHO=base+4 (`$10`), BUFF=base+5 (`$11`) — the printer twin got this right. Also: the
> modem's "$22 IS THE SAME CELL the firmware reads" invariant is FALSE (firmware reads `DefPort[0]=$0c` with a
> `>=2` test; the CDEV reads `$22` with `==2`); `$22` is a foreign slot-config cell the CDEV only READS.

### Cluster 2 — the live-reconfigure poll (modem ≡ printer) — HARD cross-piece dup

`prim.hi.reactive_cdev_rebuild` (modem) and `prim.hi.cdev_live_reconfigure_poll` (printer) have
**byte-identical `handle_run` source** (modem additionally carries a `goto .no_he`-disabled `handle_event`
twin, otherwise the same routine): the `$FFFF`/`bmi` sentinel first-run guard, `KillControls`, `SizeWindow
$1C0E`, and self-dispatch of its own Rect/Create/Init on a watched-cell change. The printer's merge-hint
explicitly said to fold a 2nd `wantRun` instance if found — the modem IS that instance. **Corrective**: ONE
canonical (watched-cell + rebuild-steps parameterized); the other is an occ-bump 2nd witness. (Note:
`reactive_cdev_rebuild`/`personality_conditional_cdev` ARE genuinely two distinct prims — a poll-driven
rebuild CONTROLLER vs a layout-selection view-BUILDER it consumes; that split is correct. The defect is each
duplicates a printer-twin.)

### Cluster 3 — the control↔BRAM SETTING-BIND family (5 CDEVs, 5 routes) — STRONG over-mint + 3 mis-routes

`prim.io.tabled_setting_control_bind` (Keyboard) is simultaneously (a) flagged a STRONG over-mint by its own
critic — its only distinction vs `indexed_popup_setting_bind` is "explicit byte TABLE vs affine id+BASE," an
implementation trivium, and it is the 3rd binder witness — AND (b) the *correct* precise canonical that the
modem and printer binds were mis-routed AWAY from. The resolution is the same in both readings: **stand up
the overdue `setting_control_bind` family root** (the umbrella named in three pieces but never built) with an
`{address-mode: affine | table | bitfield | radio-enum}` parameter + a read-time-`$FF`-default flag, and
attach all witnesses:
- Monitor = `indexed_popup_setting_bind` (affine id+BASE).
- Keyboard/modem/printer = the TABLE variant (explicit control-id→cell table, non-contiguous cells, popup
  +1/-1 + checkbox 0/1, absent-control NIL-skip). modem was mis-routed to `indexed_popup_setting_bind`
  (affine); printer was under-routed to `bram_param_accessor` only — both should be table witnesses.
- SetStart/checkbox = `checkbox_bram_bind` (single-bit RMW).
- time = the RADIO/whole-byte-enum variant (value = `ctlID - familyBaseID`, NON-RMW whole-byte write) — it
  was mis-routed to `checkbox_bram_bind`, whose defining invariant ("RMW preserves other bits") is the exact
  opposite of a whole-byte write.

**Cross-edges**: all of the above to the family root; `folderpriv`'s `privilege_popup_bitfield_codec` should
cross-edge here as the 4th flavor (ladder↔multi-byte-bitfield with hierarchy clamp) — but it is CORRECTLY
KEPT-DISTINCT (its bit-spread-across-world/group/owner + the `>3⇒Everyone` clamp is genuinely distinct codec
mechanics, NOT a simple bind).

### Cluster 4 — the personality / machine-variant control-SET family (slots ≡ modem, +2 mis-folds) — STRONG over-mint

`prim.hi.machine_variant_control_set` (slots) ≡ `prim.hi.personality_conditional_cdev` (modem): same
"read a discriminator → pick one of several parallel control-template LISTS → instantiate via a single
`NewControl2(window,3,listPtr)`" mechanism. The only difference is the discriminator source (the slots ROM
probe is already the `machine_capability_gate` occ-bump; modem reads a persisted `$22` cell). Everything
genuinely-unique in the slots spec is `control_template` material, NOT a new behavioral prim: the
DIM-VIA-TEMPLATE-FLAG (`$FF40` vs `$0040`) is a moreFlags field; the EMBEDDED-MENU binary-ID encoding
(`>>`/`==`/`\H`/`\I`/`.`) is a menu-string format that recurs in EVERY CtlPanel CDEV. The slots merge was
also MIS-ROUTED to `cdev_dynamic_rect` (a rect-resize Slots never performs — static `DataRect {0,0,122,200}`,
no `wantRect`). **Corrective**: fold into `personality_conditional_cdev` parameterized
`{discriminator: persisted-cell | machine-probe | null-list-tail}`; lift the template dim-flag + menu-string
encoding as occ-bumps on `control_template`. **Two more witnesses were mis-folded into the same family
elsewhere** (see §B/`mis-folds`): printer's ccc (read `$21` → `printerlist` vs `printeralist`) → scattered
into `control_template`+`cdev_dynamic_rect`; ramdisk's killresize (null the trailing `ram9` list slot on
ROM1) → `cdev_dynamic_rect` — its true home is this family's NEW "null-the-template-list-TAIL" variant.

### Cluster 5 — the BRAM-commit/reapply routine (NDA ≡ keyboard) — HARD dup, pre-reserved occ-bump ignored

`prim.system.bram_commit_to_system` (NDA) distills the SAME `SetupFromBRAM`/`ToBRAMSetup $E10094` host
routine that `prim.io.cdev_bram_hw_reapply` (keyboard) owns, which EXPLICITLY deferred host-side ownership
to "a future CtlPanelNDA distillation." **Corrective**: FOLD into `cdev_bram_hw_reapply` (occ.2, the host
PROVIDER witness + the `CDevCloseProc` on-close trigger + whole-config framing); **delete
`system/bram_commit_to_system.spec.md`** (also resolves the `io/` vs `system/` taxonomy split for one
routine). Note the keyboard prim is itself UNDER-credited as occ.1: `Modem.r` AND `Printer.r` both declare
`updateSSfromBRAM`, so it is a ≥3-CDEV contract (Keyboard+Modem+Printer; `midi.r` is the negative control),
and the NDA is the PROVIDER half.

### Per-piece thin slices

- **`midi` — `prim.io.prefs_file_default_materialize`** (the candidate's own merge-hint, med-high, said
  fold). A thin slice of the prefs-file-image family kept standalone with zero sibling cross-edges; the only
  NEW thing MIDI contributes is two axes `{layout: fixed} × {on-missing: materialize-defaults}`. **Fold** into
  a `prefs_file_image` canonical with `config_file_rw_resize` (SetStart) + `variable_record_prefs_editor`
  (logon), parameterized `{layout: fixed | variable-record | variable-array} × {on-missing: error | empty |
  materialize-defaults}`.
- **`keyboard` — `prim.hi.capability_gated_setting_range`** (SOFT/WATCH). Defensible under the per-surface
  leaf precedent (it is NOT `cdev_dynamic_rect` — a popup VALUE-RANGE swap, not a panel RECT), but thin: the
  probe is already `firmware_id_probe` (closeview, ROM1/ROM3 via `_FWEntry $FE1F`) + `machine_capability_gate`,
  and the net-new is ONE act — swap a popup template's `menuRef` before `NewControl2`. **Recommend fold** into
  a `capability_driven_hi` family `{rect-size | menu-range | control-set}` alongside `cdev_dynamic_rect`.
- **`slots` — `prim.hi.dependent_setting_corrector`** (MODERATE). By the project's own compose-vs-distill
  rule, `CheckPopupItems` is a Slots-specific COMPOSITION of owned atoms: `mutual_exclusion_menu_gate` (the
  dim-to-keep-legal core, the named merge target) + an `exclusive_latch_group`-style force-set-peer + persist
  + the boot-item gate + the `$E102C0` shadow poke. The one new axis ("correct-and-persist a control the user
  did NOT click") was never compared against `exclusive_latch_group`, which ALREADY owns force-set-a-peer +
  persist. **Fold** into the `mutual_exclusion_menu_gate` family `{prevent-by-dim | correct-and-persist} ×
  {2-way | N-way}` with a cross-edge to `exclusive_latch_group`.
- **`ctlpanel.nda` — `prim.hi.plugin_about_card`** (SOFT, the candidate's own lowest-confidence prim). The
  modal-card lifecycle (NewWindow 320/640, OK button, DoModalWindow-until-1000) is generic Dialog/Window-Mgr
  glue already implicit in `cdev_host_contract`'s AboutCDEV path + `alertwindow_template`. The only distinct
  nucleus is the delegate-else-`rControlList(2)` host composition + the `FlagsRec` metadata render with the
  `$FFFF` load-fail sentinel. **KEEP but narrow** to that composite (drop the generic modal-loop bytes) + add
  cross-edges to `cdev_host_contract(AboutCDEV)` and `shared_service_refcount(GetExtraTools)`.
- **`netprinter` — `prim.hi.text_field_input_filter`** (borderline, the distiller's own self-flagged
  downgrade candidate). Its charset-REJECT (`{':','/'}`) + editing-key ALLOWLIST (`{$7F,$18,$09,$08,$15}`)
  duplicates the matching half of the existing `key_class_table`/`terminator_list_match` match-set idiom.
  **KEEP** (the event-veto-by-nulling + the `LEGetTextLen` length-clamp-with-exemption is a distinct CDEV-level
  mechanism the toolbox key-class lacks) **but it MUST carry the cross-edge** to `key_class_table` +
  `terminator_list_match`, otherwise it reads as a re-mint of the match-set family.
- **`folderpriv` — `prim.io.afp_settings_file_lifecycle` + `prim.system.sysprefs_suppress_bracket`** (both
  distiller-flagged MERGEABLE, kept NEW). These are over-SEGMENTED rather than hard duplicates (the library
  convention is fine-grained standalone settings-file/bracket prims), so a hard delete is NOT required — BUT
  both carry DANGLING metadata: their overlays still claim membership in `cdev_settings_file` /
  `gsos_global_scope_bracket` umbrellas that were never created, with phantom "merge target" artifact
  pointers and unexecuted "fold into the family" instructions. **Corrective**: either BUILD the two named
  umbrellas (filing `config_file_rw_resize` + this as the create-or-destroy fixed-record variant; and
  `db_save_restore_bracket` + `prefix_save_restore` + this as the three scope-bracket variants), OR keep
  standalone but ADD the real cross-edges and STRIP the phantom-file metadata. `c_heap_over_handle` is
  CORRECTLY minted UNIQUE (a genuine `cciigs` C-runtime `NewHandle($8000 locked)`/`DisposeHandle(FindHandle())`
  idiom) — do NOT count it as over-mint.

> **Distiller over-mint discipline that was CORRECT (do not fold)**: `ramdisk` (both prims distinct —
> `ramdisk_size_contract` + `scrollbar_value_spinner`, the latter correctly resisting folds into
> `autorepeat_spin_track` AND `setting_control_bind`); `time` (all 6 distinct; `autorepeat_spin_track` ≠
> `scrollbar_value_spinner`, `calendar_field_arithmetic` correctly KEPT-SEPARATE from `epoch_calendar_codec`);
> `folderpriv`'s `privilege_popup_bitfield_codec` and `c_heap_over_handle`; `slots`' two headline `io/` prims;
> `midi`'s `midi_device_routing_config` (correctly kept the Printer/Modem↔SCC mapping as a FLAGGED INFERENCE,
> not fabricated as a register prim) + `listmgr_dynamic_member_build` (fills a real List2 builder gap).

---

## B. MISSED REUSABLE PRIMITIVES (PASS-2 should add)

### `aug.cdev.netprinter`
- **`prim.io.discovered_list_selection_reconcile`** (a.k.a. `persisted_selection_rehydrate`) — the OPEN-time
  mirror of the headline `network_printer_binding` (which is the COMMIT/write side). On CDEV open, read the
  persisted `{printer-type, netname, zone, appletalk-flag}` from `Printer.Setup`, and as live NBP discovery
  repopulates the lists, re-establish the prior selection by MULTI-FIELD match (name AND zone AND device-type
  AND appletalk-flag), marking `memselected`/`pindex`/`pmatch` and unloading drivers on the match. SOURCE:
  `netprinter.aii` `fsp` (1564-1664), `gsd` (1823-1835), `gcp` (1772-1777), `gsz` (1862-1944). **VERIFIED
  Namer-ABSENT** (no `fsp`/`gsd`/`gcp` in `namer.aii`) — so it is NOT Namer-shared machinery; it was wrongly
  dismissed as "ORIGINAL composed control flow, correctly NOT distilled." Composed-but-reusable-and-library-
  absent = a primitive. **Cross-edges**: `network_printer_binding` (the write twin — together = the
  SELECT-and-BIND contract); `channel_binding_reconcile` (the existing reconcile precedent);
  `indexed_popup_setting_bind`; `live_rescan_diff_rebuild` (the reconcile runs inside each rescan).
- **`prim.io.appletalk_completion_return_vector`** (alternatively a load-bearing INVARIANT on
  `async_poll_completion_retry`) — an AppleTalk async completion routine must JML back to the dispatcher
  re-entry address GetInfo reports in `CompRtnRet`, NOT RTL/RTS. SOURCE: `netprinter.aii` `ccc` (383-389)
  self-modifies the JML target in `acr` from `GInfoParams+GetInfo.CompRtnRet`; `acr` (772-774) tail is
  `compret jml 0`. CONTRAST `namer.aii` `acr` = plain `rtl` with no patch — so the `async_poll_completion_retry`
  occ-bump's "the Namer's ladder VERBATIM" claim is FALSE and erased this ABI detail. **Cross-edges**:
  `async_poll_completion_retry`; `async_call_completion_ladder`.

### `aug.cdev.midi`
- **`prim.hi.cdev_create_failure_fallback_panel`** (MEDIUM; recurs across resource-allocating CDEVs). On a
  Create-time `_GetNewID`/`_NewHandle` failure, latch `CreateError=1` and `NewControl2` a SINGLE static-text
  panel (`MErrorList`) instead of the real control list; CloseCDEV then gates on `CreateError` and skips the
  commit. SOURCE: `midi.aii` CreateCDEV (726/735/780-782/787), CloseCDEV (584-586). **Cross-edges**:
  `coupled_settings_panel`; `cdev_host_contract`. (Note: this is the same defensive idiom-shape as SetStart's
  degraded-fallback panel from wave-8 A13 — cross-link.)

### `aug.ctlpanel.nda`
- **`prim.hi.boot_extension_icon_parade`** (HIGH for Orchard visual fidelity) — the host-side BootCDEV
  machinery: the parade of startup-extension icons across the boot screen + the X-out over any that fail (THE
  recognizable IIgs/Mac startup behavior). `cdev_host_contract` names only the BootCDEV MESSAGE; the PROVIDER
  mechanism is entirely unharvested. SOURCE: `CtlPanel.aii` `DoWantBoot` (~800-836), `@BootThisCDev`
  (~852-958: `_ShowBootInfo` draws the CDEV's rIcon, OpenResourceFile RO, LoadResource rCDevCode, call
  BootCDEV with `data1=bootResultBuffer`, `lsr bootResultBuffer / bcc @noXout / jsr drawXicon`), `drawXicon`
  (~1010-1058: load the Sys.Resources 'X' rIcon `$07FF0058`, **set bit31 of the icon pointer = overwrite-in-
  place**, `_ShowBootInfo`), `@couldNotLoadCode` (drawXicon + `_SysBeep2 $000c`). 30-Mar-91 DAL. **Cross-edges**:
  `cdev_host_contract` (the BootCDEV message + bit0 X-out contract it only names); `code_resource_bind`;
  `plugin_registry_cache`.

### `aug.cdev.time`
- **`prim.hi.dependent_control_gate`** (witnessed TWICE in this one piece → a real pattern) — a master
  control drives a side-effect (DIM, or RE-INIT+REDRAW) on a DEPENDENT control group. SOURCE: `time.aii` `urc`
  (auto-DST checkbox → `HiliteControl` on the standard+daylight radio PAIR + `DrawOneCtl`) AND `udf`
  (date/hour-format radio change → `CallCtlDefProc init=3` on `dctl`/`tctl` + `EraseRect` + `DrawOneCtl`,
  re-skinning the live preview). Distinct from `mutual_exclusion_menu_gate` (peer A≠B) and
  `exclusive_latch_group` (one-of-N). The library has NO master→dependent dim/reformat coupling entry. Could
  alternatively be a `coupled_settings_panel` occ-bump. **Cross-edges**: `coupled_settings_panel`;
  `setting_control_bind`; `cdev_client_contract`.

### `aug.cdev.ramdisk`
- **`prim.hi.plugin_about_card` 2nd-witness** — RamDisk is the concrete 2nd witness of `plugin_about_card`'s
  PLUG-IN-DELEGATE branch (the host's DoAboutBox sends AboutCDEV to a `wantAbout` CDEV that builds its OWN
  help-text control), AND its `RamAbout` text is the source of two `ramdisk_size_contract` invariants. The
  candidate buried this as "about(ham)" inside the generic `cdev_host_contract` occ-bump. SOURCE: `RamDisk.aii`
  `ham`; `RamDiskData.aii` `RamAbout`; `RAMDisk.r` `wantAbout`. (The same `wantAbout`/ham delegate path is a
  missed `plugin_about_card` 2nd-witness in `slots` too — `Slots.r` sets `wantAbout`, AboutCDEV builds
  `@SlotsAbout`.) **Cross-edges**: `plugin_about_card`; `cdev_host_contract`; `ramdisk_size_contract`.
- **`prim.math.radix_format` 2nd-witness** (low-value, uncredited) — the `Int2Dec #5`-unsigned-into-5-char +
  literal 'K' suffix + `>>10` KB-reduce + right-justified statText display recurs 5× (drs, dcs, get_mem_state
  ×3). `radix_format` already exists; occ-bump it (recognition-skip at minimum), don't silently absorb it into
  `size_contract`+`memory_gauge`.

### `aug.cdev.slots`
- **`prim.hi.menu_newline_template_string`** (more likely an occ-bump on `control_template`) — the inline
  `NewMenu`-format string (`>> title \H` + `dc.W menuID`, `== item \IH`/`\H` + `dc.W itemID`, `$0D`
  separators, `.` terminator) recurs in EVERY CtlPanel CDEV (Monitor/Modem/Printer/Keyboard/Slots); it is the
  static counterpart to what `popup_embedded_menu_edit` edits at runtime. It was lodged INSIDE
  `machine_variant_control_set` as a single invariant (bloating that prim + scattering the encoding).
  **Belongs** as one occ-bump on `control_template` (or `popup_cdef_bridge`), not as a slot-specific
  invariant. (This is the wave-9 analog of wave-8 A14 `menu_item_template_string` — PASS-2 should unify the
  CtlPanel menu-string format into one home.)

---

## C. MISSED / UNDER-STATED LOAD-BEARING INVARIANTS

**`aug.cdev.modem` + `aug.cdev.printer` (the twin-schema correctness contract):**
- **POPUP_CELL_IS_0_BASED** — the stored popup BRAM cell holds `(menu-item-value − 1)`; the +1 is applied
  ONLY on display (`scv ina`) and removed on store (`hhm dey`); booleans store 0/1. Source-verified (default
  parity cell=2→item 3 None; baud cell=13→item 14 9600). CORRECTS the printer spec's 1-based labels.
  *Channel: record-layout (value encoding).*
- **ECHO_BUFFERING_CELL_ASSIGNMENT** — ECHO = port-block-base+4 (modem `$10`, printer `$04`=DEFECHO),
  BUFFERING = base+5 (modem `$11`, printer `$05`=DEFBUFF). The modem spec's "Echo @`$11`, Buffering @`$10`"
  is INVERTED. *Channel: record-layout / output.*
- **PERSONALITY_CELL_IS_FOREIGN_AND_TEST_DIVERGES** — the CDEV's `$22`/`$21` and the firmware's `DefPort`
  are NOT the same cell; the firmware reads `DefPort2[DEFTYPE]=$0c` with a `>=2` test (both AppleTalk and the
  cross-routed device flag AppleShare), the CDEV reads `$22` with `==2`. `$22`/`$21` is a slot-config cell the
  CDEV only READS; DEFTYPE/`$0c` is never touched by the CDEV. *Channel: input constant + output.*
- **ROUTING_ORDINAL_MEANING_IS_PORT_SPECIFIC** — slot-1/`$21` = {0=Printer,1=Your Card,2=AppleTalk,3=Modem};
  slot-2/`$22` = {0=Modem,1=Your Card,2=AppleTalk,3=Printer}. Only ordinal 2=AppleTalk (the reduced-subset
  trigger) is shared. A unified family entry MUST parameterize the name table per port. *Channel:
  record-layout.*
- **ABSENT_CONTROL_TOLERANT_BIND / ID_STABILITY_ACROSS_LAYOUTS** — the icc/hhm bind loops iterate the FULL
  cell table even in the reduced AppleTalk layout; `scv`/`scvE` call `GetCtlHandleFromID` and SKIP cleanly
  (return) when it returns NIL (control absent from the current personality layout). This is load-bearing —
  without it InitCDEV crashes in AppleTalk mode — and the reduced set REUSES the full set's control IDs so a
  SINGLE bind table serves both layouts. *Channel: side-effect (skip-if-absent) + record-layout (id↔cell
  stable across layouts).*

**`aug.cdev.netprinter` (AppleTalk transport contract):**
- **ATALK_COMPLETION_RETURNS_VIA_GETINFO_VECTOR** — see §B; the completion routine must JML to GetInfo's
  `CompRtnRet`, not RTL. *Channel: ABI (`$E11014` completion re-entry).*
- **PAP/NBP_TRANSPORT_ERROR_CODE_CONTRACT** — freeze the vocabulary: PAP `papBusy=$08ff`,
  NBP-too-many-active `$0408` (one-NBP-lookup-per-machine), hpe classification `$808`=server-not-responding /
  `$805`=name-not-found / `$807`=network-error. WITH a documented LATENT BUG: `hpe`'s `cmp #$805 / bne hpe1 /
  cmp #$807 / bne hpe1` leaves A==`$805` at the second compare, so `cmp #$807` never matches → `emess13` ("the
  selected printer could not be found") is UNREACHABLE and `$805`/`$807` fall through to the generic path.
  Byte-identical in `namer.aii` `hpe` (shared wave-8/wave-9) — warrants a bugfix-encoded disposition.
  *Channel: errcode-value.*
- **NO_BRIDGE_SINGLE_ZONE_AND_ASTERISK_STORAGE** — when `GetInfo.ABridge==0`, skip GetZoneList, use only
  GetMyZone, AND store the printer's zone as the asterisk wildcard `'*'` (= current zone) rather than a
  literal name. SOURCE: `gzl` (`lda bridge / beq gzl6`), `udf` (`lda bridge / bne udf1a / lda #asterisk`).
  Shared with Namer; captured nowhere. *Channel: input-gate + record-layout.*

**`aug.cdev.midi` (defensive lifecycle):**
- **CREATE_FAILURE_LATCH_GATES_CLOSE** — on Create-time resource failure latch `CreateError=1` + build the
  error panel; CloseCDEV MUST check it and SKIP the commit (no FindSelected, no WriteData) else it runs
  against a member list never built (`Mem1RecH` 1-byte placeholder, `List1Count=0`). *Channel: control-flow.*
- **COMMIT_GUARDED_BY_DRIVER_SELECTION** — CloseCDEV writes MIDI.SETUP ONLY when FindSelected returns a
  non-zero member; a port/slot radio change made without selecting a driver is DISCARDED (`jsr FindSelected /
  bne @FoundOne / jmp Exit`). The routing spec's "Close commits the setting" omits this. *Channel:
  side-effect.*
- **DEFERRED_WHOLE_IMAGE_COMMIT** — HitCDEV mutates ONLY in-memory `intext`/`slot` globals; the whole
  `{intext,slot,drvr}` image is written once at Close (`WriteData`, reached only from CloseCDEV:644). This is
  the OPPOSITE of `coupled_settings_panel`'s per-hit-persist/stateless model and must be stated as the MIDI
  variant. *Channel: side-effect / record-layout.*
- **PER_OWNER_ID_HANDLE_LIFETIME** — every per-instance handle (`Mem1RecH` $8018; per-member name handles
  $C018) is owned by `MyID` (`_GetNewID #$5000`) and reclaimed EN MASSE by `_DisposeAll(MyID)+_DeleteID(MyID)`
  at Close, NEVER individually; a reimplementer who frees them individually double-frees. (Makes MIDI a
  consumer of `typed_id_allocator`.) *Channel: side-effect.*

**`aug.cdev.folderpriv` (path-dependent record validity):**
- **OWNER_NAME_POINTER_VALIDITY_IS_PATH_DEPENDENT (latent NULL-deref)** — `privParms.ownerName.out` is a live
  ResultBuf ONLY on the `fstActive getDefPrivileges` path; on the file-read path it is forced NULL, so the
  Owner-Name checkbox MUST be derived from the `setOwnerName` flag alone there. Reading
  `ownerName.out->bufString.length` on the file-read path NULL-derefs when a saved file carries `setOwnerName`
  while AppleShare is inactive. `afp_folder_privilege_model`'s "OWNER=<Any User>" invariant must add this
  precondition. *Channel: output + record-layout.*
- **fstActive_IS_A_MACHINE→INIT/CLOSE_CARRIED_FLAG** — the module-global `fstActive` is written ONLY at the
  Machine message and consumed at Init (getDefPrivileges-vs-file-read branch) and Close (gates the FSTSpecific
  replay); the host MUST deliver Machine before Init/Close or the CDEV branches on a stale FALSE. *Channel:
  ordering.*
- **DELIBERATE_UNDERSIZE_PROBE_TOLERATES_buffTooSmall** — the Init `getDefPrivileges` probe sets
  `namebuf.buflen=4` ON PURPOSE (only wants the fixed access head) and accepts `_toolErr==buffTooSmall ($4F)`
  as success; a stricter check wrongly rejects a valid read. A recurring GS/OS result-buffer idiom captured
  only as an errcode footnote. *Channel: errcode-value + record-layout.*

**`aug.cdev.keyboard` (firmware-reapply ABI):**
- **TOBRAMSETUP_ENTERED_8BIT_AND_SEC** — the host re-apply enters `ToBRAMSetup $E10094` with BOTH carry set
  AND 8-bit registers (`php / sep #$30 / sec / jsl ToBRAMSetup / plp`). `cdev_bram_hw_reapply` captures SEC but
  NOT the `sep #$30` entry width — a load-bearing firmware-call ABI. *Channel: input convention / ABI.*
- **DEFAULT_EQUALS_MENU_INTRINSIC_DEFAULT** — the read-time `$FF`-uninitialized substitutions (delay/accel/
  speed → control values 3/3/7) MUST stay EQUAL to each popup menu's intrinsic `\I` default-marker item; if
  they drift, an uninitialized panel shows a value while a different item is highlighted. *Channel: output /
  consistency.*
- **CHECKBOX_TOLERANT_READ_CANONICAL_WRITE** — a stored checkbox cell may hold any nonzero legacy value; the
  read normalizes any nonzero to 1, but a hit writes back the CANONICAL 0/1 (legacy garbage self-heals on
  first hit). The specs capture the read-normalize but not the write-canonicalization. *Channel: output /
  record-layout.*

**`aug.cdev.slots` (dated MUST-NEVER + machine scoping):**
- **OrigGS_CheckPopupItems_MUST_NOT_auto-write_the_serial_port-type_cells** — on ROM-01 the OrigGS write-back
  cases were REMOVED by Monte Benaresh 10/21-24/91 to fix the BRC#51944 class (re-introducing them clobbers
  AppleTalk-as-printer / Remote-Print-Manager setups). MUST-NEVER, dated. `serial_port_type_coupling`'s
  LEAVE-FIRMWARE-ALONE covers the HitCDEV external branch but not the CheckPopupItems removal. *Channel:
  side-effect.*
- **Boot-AppleTalk_gating_is_TenSpeed/ROM3-ONLY** — the startup-popup gating runs ONLY inside the TenSpeed
  branch; OrigGS has no AppleTalk startup item by construction. `dependent_setting_corrector` presents boot-
  gating as a general step without this machine-scoping. *Channel: control-flow.*
- **SltROMSel_carries_only_the_internal/external_BIT** — only the int/ext choice maps to `SltROMSel`
  (`$E1C02D`, 1 bit/slot); the richer enum values in `$21-$28` (slot7 AppleTalk/YourCard, boot device, serial
  port type) are consumed by OTHER firmware, NOT SltROMSel. `slot_config_settings_map`'s "the firmware reads
  `$21-$28` and applies them to SltROMSel" OVERSTATES it (the A2Fusion slot-3 case only uses the int/ext bit
  of `$23`). *Channel: cross-layer record-layout.*

**`aug.cdev.time` (CDEF result + lifecycle):**
- **HANDLEEVENT_RESULT_CONTRACT** — `handleEvent(13)` MUST return `$FFFFFFFF` (in `dp.result`) when it
  CONSUMES the key and `$00000000` when it PASSES — TaskMaster relies on the result word to stop vs continue
  propagation. Not stated as an invariant. *Channel: output (result word).*
- **PERMANENT_FRAME (14-Jan-91 dated fix)** — the control frame is ALWAYS drawn; `hide_frame` is dead code.
  Mentioned only in provenance; a re-impl that conditionally hides the frame on inactive regresses it.
  *Channel: output.*
- **WRITE-BACK_ON_CLOSE** — the CDEV edits a WORKING COPY (the control's `dateRec`) and commits to the RTC via
  `WriteTimeHex` only on close (`ctc→utd`) and specific hits; the live clock is read in on init/run. *Channel:
  side-effect (RTC write timing).*
- **RADIO_BIND_WHOLE-BYTE_ENUM_WRITE + LIVE-REFORMAT_COUPLING** — the radio-family bind OVERWRITES the whole
  BRAM byte (NOT bit-RMW) with `(selectedID − familyBaseID)`, and a format change RE-INITS + EraseRect +
  DrawOneCtl the dependent date/time controls (`udf`). Both dropped by the fold into `checkbox_bram_bind`
  (whose core invariant is the opposite: "RMW PRESERVES OTHER BITS"). *Channel: side-effect.*

**`aug.ctlpanel.nda` (boot + list):**
- **BOOT_X-OUT = OVERWRITE-IN-PLACE + DUAL-TRIGGER** — the X-out draws the 'X' rIcon (`$07FF0058`) over the
  prior boot icon by SETTING BIT 31 of the icon pointer passed to `_ShowBootInfo` (overwrite-in-place); it
  fires on EITHER `bootResultBuffer` bit0 set (self-disable) OR a code-load failure (which also rings
  `_SysBeep2 $000c`). *Channel: output / HW-bus (boot screen).*
- **ACTION_BUTTONS_GATED_BY_SELECTION_COUNT (the two-probe rule)** — `SetButtonStates` enables Open+Help iff
  ≥1 list member is selected, and enables Help ONLY if EXACTLY ONE is (two `_NextMember2` probes); double-click
  activates Open with a HiliteOpen 2→0 blink. No captured prim states this selection→control-enable coupling.
  *Channel: output (control hilite state).*
- **EMPTY-LIST_GUARD (16-Mar-93 SS)** — `FixUpListControl` must guard `CDevListCount==0` and not build/sort an
  empty member array. `icon_label_list_cell` captures the OOM→dimmed path but not this dated zero-population
  guard. *Channel: record-layout / guard path.*

**`aug.cdev.ramdisk` (two-phase commit + memory accounting):**
- **TRACK-LIVE-THEN-COMMIT-ON-HITCDEV** — the scroll-bar action procs update only the live var + control +
  display during tracking; BRAM persistence (`$36/$37`, `$81`) happens ONLY on the HitCDEV message (mouse-up).
  The per-track `grsE` was DELIBERATELY commented out, so an interrupted/aborted drag never writes BRAM.
  Neither `scrollbar_value_spinner` nor `ramdisk_size_contract` states this. *Channel: side-effect / ordering.*
- **MEMORY-IN-USE_EXCLUDES_PURGEABLE** — memory-in-use = `TotalMem − RealFreeMem` (RealFreeMem treats
  purgeable as in-use); the 1/24/91 Benaresh fix relabeled it "Available memory." Captured ONLY in the
  orphaned `cdev_live_memory_gauge` candidate; NOT materialized in the merge target. *Channel: output.*
- **GetTick-DELTA_SELF-THROTTLE (~181 ticks)** — a memory-stats refresh runs only when
  `(GetTick_low − last_redraw) >= 181`. A reusable rate-limit idiom orphaned with the un-materialized
  memory-gauge fold. *Channel: output / cadence.*

---

## D. DEPTH GAPS

**Lead — the three WATCH pieces (regional under-walk in the occ-bump/cross-edge layer; density is green):**

- **`aug.ctlpanel.nda` (the per-region result the brief asks to feature).** Piece-average is healthy (1.19
  KLOC/prim) and the 8044-line `CtlPanel.aii` is genuinely walked — the 12-message host dispatch is
  DELIBERATELY occ-bumped onto a deep `cdev_host_contract` canonical (8 dated-fix invariants, CheckMachine
  veto, MakeCDevControls flicker-free build, Push/PopGlobalStuff re-entrancy), a legitimate provider
  2nd-witness, not an abdication. But the per-REGION pass surfaced the OPPOSITE of under-walk: a HARD duplicate
  over-mint (`bram_commit_to_system` ≡ keyboard `cdev_bram_hw_reapply`, §A cluster 5), ONE genuinely-missed
  provider primitive (the boot-extension icon parade / bit31 X-out, §B), and TWO missed occ-bumps — the
  `$A55A`-signed Run-Queue periodic task (`InstallRunTask`/`myRunTask`, `_AddToRunQ`, task record
  {link,period 60,signature `$A55A`}) → `periodic_tick_service`, and `ErrorWindowA` + the save/force-arrow/
  restore modal-cursor bracket → `centered_modal_alert`. Net: 7 NEW → 6 (drop the dup) + 1 (add the parade).
  Deferred-but-noted sub-idioms: WhooshOpen/CalcZoomRect (the zoom-from-list-cell open/close animation),
  MakeVersionNumber/CheckMinQDVersion (the host's OWN version control), GrabSystemColorTable. The
  `CtlPanel.NDA` intf header (~174 lines) was only SAMPLED, not fully read.
- **`aug.cdev.netprinter`.** Density healthy (0.79 KLOC/prim) and the Namer occ-bumps are verified-shared, but
  the MANDATED per-region check on the ~3.5 KLOC body the distiller declared "occ-bump territory" FIRES on a
  ~150-line sub-region (`fsp`/`gsd`/`gcp` = the persisted-selection RECONCILE) that is Namer-ABSENT and was
  wrongly dismissed as "original composed control flow, correctly NOT distilled" → the missed
  `discovered_list_selection_reconcile` (§B). Two more under-walks: the `acr` "verbatim Namer ladder" claim
  erased the GetInfo-`CompRtnRet`→JML completion-return ABI (§B/§C); and the network-transport ERROR-CODE
  contract (`$805`/`$807`/`$808`/`$0408`/`$08ff`) was never assembled (scattered across separate occ-bumps),
  with the latent `hpe` dead-branch bug uncaught (§C). `printer_config_persist` captures only the WRITE-side
  of the ImageWriterLQ dual-name and omits the symmetric READ-side normalization in `ccc` (406-414).
- **`aug.cdev.time`.** Density excellent (0.86 KLOC/prim) and the custom-control region (`time.date.ctl`+
  `td.ctl.tables`, 3154 ln) is richly walked, but the `time.aii` CDEV-proper region (1579 ln) yields only
  ~0.5 kept-NEW prim — mostly CORRECT (the clock/DST/BRAM stratum is already-owned occ-bump territory) yet it
  HIDES the wave's real under-walk in the OCC-BUMP layer: THREE missed occ-bumps (`rtc` run-message poll →
  `periodic_device_status_display`, the same target ramdisk's gauge folds into this wave; the auto-DST
  belief-bit +/-1h step → `dst_clock_autoadjust` — NOTE this is NOT one of time's minted prims, its provenance
  is the SIBLING `cbp.aii`/`CtlPanel.aii`; the CDEV-CLIENT contract → `cdev_client_contract`/
  `coupled_settings_panel`, where the candidate occ-bumped only `cdev_HOST_contract`) + the unhomed
  `dependent_control_gate` prim. The CDEF PACKAGING contract (entry-point-must-be-physically-first per the
  `-lseg` makefile order) and the shipped build config (`-define seconds=1 -define table3=1` → the live binary
  is the 7-field + YYYY/MM/DD variant, not dormant) are load-bearing but uncaptured.

**Per-piece depth gaps (OK pieces):**

- **`aug.cdev.slots`** — UNRESOLVED HW-bus gap: the "AppleTalk active" flag is poked at `$E102E1` =
  `$E102C0+$21`, the SAME offset as slot-1's routing cell `$21`. If `$E102C0` is a canonical 1:1 BRAM image,
  writing `char(0/1)` there clobbers slot-1's routing. A direct HW write (no Misc Tool accessor) — the
  semantics are load-bearing and should be CLOSED against the Misc Tool BRAM-shadow layout before any impl, not
  left hedged. The `\H`/`\I` menu-string flag semantics are also hedged (every menu's first real item carries
  `\IH`, the rest `\H` — suggesting `\I` marks a default item — unconfirmed against the Menu Mgr reference).
- **`aug.cdev.folderpriv`** — `appleShareFSID` numeric value left UNRESOLVED (honest residual): the symbol on
  which the entire `afp_folder_privilege_model` ABI hangs (`FSTSpecific(appleShareFSID,...)`); the conformance
  oracle / morphiigs differential gate will need the resolved constant (the well-known GS/OS AppleShare FST ID
  is `$000D`). The three detail popups (folders/files/changes) SHARE the same 5 localized `rPString` IDs
  (verified at lines 321/394/467) — a "localized permission ladder menu" note would aid the Mac-chrome reskin.
- **`aug.cdev.printer` + `aug.cdev.modem`** — family unification was SKIPPED: each spec asserts the other block
  is "parallel-but-disjoint" without having walked the twin; with both feedstocks in hand they are clearly ONE
  port-parameterized schema. The popup cell-VALUE→physical-meaning encoding was read off the menu strings and
  NOT cross-checked against `config_to_register_remap` (the firmware that materializes the cells into SCC
  WR3/WR4/WR5) — the un-validated result is the visible 0-based/1-based contradiction between the twins; a
  firmware cross-check would have forced one truth. The id7/id8 title-pointer transposition is benign ONLY
  because the bind follows the ID, not the title (latent invariant: control-id, bound cell, displayed title
  must stay co-aligned).
- **`aug.cdev.midi`** — the radio MUTUAL-EXCLUSION mechanism is under-credited: the routing spec attributes
  one-of-N exclusion to "the manual peer-clear," but all 9 radios are family 1 (the Control Mgr radio CDEF
  auto-deselects), the PRIMARY mechanism; the hand-written `scv #0` exists ONLY in the port-hit branch
  (line 464), is absent from the slot-hit branch (473), and uses the STALE saved slot value — one-directional/
  defensive. A reimplementer following the spec (manual peer-clear, no family) gets broken port-radio
  deselection. The AppleShare discriminator is dual-constant (`$1E` DInfoGS device-id for the network-boot
  test in `inb`; `$0D` AShareFST id for GetUserPath in `gnp`).
- **`aug.cdev.ramdisk`** — UNMATERIALIZED FOLD: `periodic_device_status_display.spec.md` was never bumped
  (still occ.1, zero RamDisk evidence) so `cdev_live_memory_gauge` + its 3 dated invariants live ONLY in the
  staging `candidates.json`, at risk at staging cleanup; the fold is also WRONG-GRANULARITY (the gauge is
  whole-control DrawOneCtl + GetTick throttle + no error path, vs the target's per-char dirty-diff + device-
  error fallback — the candidate's own merge-hint proposed a NEW `live_status_poll` family root with both as
  co-members, which Reconcile instead subordinated). A RESOLUTION-AWARE LAYOUT micro-idiom (`GetMasterSCB`
  bit7 → 320 vs 640) recurs in SetStart, RamDisk, and `plugin_about_card` with no canonical home.

---

## E. CROSS-SUBSYSTEM / CROSS-LEG EDGES still open

**Intra-library family consolidation / dedup (the wave-9 headline — must happen in PASS-2):**
- **`serial_port_config_schema` (modem) ↔ `serial_port_bram_settings` (printer)** — unify into one
  port-parameterized schema (§A cluster 1); unification single-sources the 0-based/1-based + Echo/Buffering
  truths.
- **`reactive_cdev_rebuild` (modem) ↔ `cdev_live_reconfigure_poll` (printer)** — byte-identical `handle_run`;
  one canonical, the other an occ-bump (§A cluster 2).
- **the SETTING-BIND family** — `tabled_setting_control_bind` (Keyboard) ↔ `indexed_popup_setting_bind`
  (Monitor) ↔ `checkbox_bram_bind` (SetStart/General) ↔ the modem/printer table binds ↔ time's radio bind:
  stand up the `setting_control_bind` family root with `{affine | table | bitfield | radio-enum}` (§A cluster
  3). `folderpriv`'s `privilege_popup_bitfield_codec` cross-edges as the distinct 4th flavor.
- **`machine_variant_control_set` (slots) ↔ `personality_conditional_cdev` (modem) ↔ printer ccc ↔ ramdisk
  killresize** — one select-a-control-list family with `{discriminator: persisted-cell | machine-probe |
  null-list-tail}` (§A cluster 4). KEEP `cdev_dynamic_rect` as a loose sibling (rect-resize), NOT the fold
  target — Slots/Printer/RamDisk do not all resize.
- **`bram_commit_to_system` (NDA) ↔ `cdev_bram_hw_reapply` (keyboard)** — FOLD (occ.2), delete the
  `system/` spec; the keyboard prim is a ≥3-CDEV contract (Keyboard+Modem+Printer declare `updateSSfromBRAM`),
  and the NDA `SetupFromBRAM`/`ToBRAMSetup $E10094` is its PROVIDER half (§A cluster 5).
- **the per-HW-CDEV BRAM settings-map family** — `kbd_setting_bram_map` is the 6th sibling alongside
  `serial_port_bram_settings`/`serial_port_config_schema`/`slot_config_settings_map`/`video_config_settings_map`/
  `midi_device_routing_config`, with ZERO cross-edges between them; link the family.
- **the prefs-file-image family** — `prefs_file_default_materialize` (midi) ↔ `config_file_rw_resize`
  (SetStart) ↔ `variable_record_prefs_editor` (logon) ↔ `afp_settings_file_lifecycle` (folderpriv): one family
  `{layout} × {on-missing}`, currently uncoupled standalone rows + phantom umbrella metadata.
- **the gsos-global scope-bracket family** — `sysprefs_suppress_bracket` (folderpriv) ↔ `db_save_restore_bracket`
  ↔ `prefix_save_restore`: the three real members of the unbuilt `gsos_global_scope_bracket` umbrella.
- **the CtlPanel menu-string format** — `menu_newline_template_string` (slots) ↔ `control_template` /
  `popup_embedded_menu_edit` / `popup_cdef_bridge`: one occ-bump home for the `>>`/`==`/`\H`/`\I`/`.` encoding
  that recurs in every CtlPanel CDEV (the wave-9 analog of wave-8 A14).
- **the `plugin_about_card` delegate path** — RamDisk and Slots are both un-credited `wantAbout` 2nd-witnesses
  (buried in `cdev_host_contract` occ-bumps).
- **`midi` `driver_folder_class_enumerate` ↔ `plugin_discovery_cache` / `plugin_capability_probe`** — the
  fold was CLAIMED but never WRITTEN into any canonical → ZERO linkage today; re-target to `plugin_discovery_cache`
  (the no-active-poll enumerate-and-collect sibling, since MIDI's Scan4Drivers is a STATIC filetype `$BB` +
  auxtype `$300` gate with no code load/probe — NOT the active load+call+self-veto of `plugin_capability_probe`)
  and MATERIALIZE the occ-bump with the `$BB`/`$300` class predicate, the `$004F` skip-name-too-big, the
  runtime List-Mgr sink, the configured-driver pre-select.

**Cross-leg to the A2Fusion card / firmware:**
- **`serial_port_*_schema` ↔ `config_to_register_remap` / `port_personality_swap`** — the firmware activator
  (`updateSSfromBRAM` re-reads these cells into the live SCC WR3/WR4/WR5); the modem spec carries this edge,
  the printer only in prose. The `$21`/`$22` routing cell is the slot analog of the `DefPort>=2 ⇒ AppleShare`
  arbitration. Card-relevant for any A2Fusion SCC emulation wiring from these FOUNDATION-FREEZE contracts —
  which is why the Echo/Buffering inversion must be corrected first.
- **`slot_config_settings_map` SltROMSel int/ext bit ↔ `slot_internal_external_select` / the A2Fusion slot-3
  case** — only the int/ext bit of cell `$23` is consumed by SltROMSel; the rest of `$21-$28` goes to other
  firmware (AppleTalk stack, boot scanner, serial FW). The overstated "firmware applies `$21-$28` to SltROMSel"
  could mislead a card-routing implementer.
- **`time` `segmented_datetime_control` / `dependent_control_gate` ↔ `pv_chrome` Control-Manager model + the
  card scanout** — a custom CDEF whose draw path and master→dependent reformat coupling are exactly what an
  Orchard themed date/time control instantiates.
- **`folderpriv` `appleShareFSID = $000D` ↔ the morphiigs differential oracle** — the conformance gate needs
  the resolved constant, not the symbol.

**Cross-leg to `diskiigs` / GS/OS:**
- **`ramdisk_size_contract` ↔ `borrowed_geometry_global`** — the declared producer↔consumer coupling is
  ASYMMETRIC and prose-only, and MIS-NAMED: the INDEX phrase "ties to gsos.p8 Ram.n" points at a non-existent
  library entry; the REAL consumer is `gsos.drv.ram5` (`borrowed_geometry_global`, `CurDiskSize $E11642`). The
  reciprocal "re-read the size global at startup to trap a resized disk on a ROM1" (8-Mar-93 SS) is the exact
  driver-side reflection of the CDEV's resize-needs-reboot contract. Also flag the `$E115FF` (CDEV arming
  byte) vs `$E11642` (driver running-size) distinction, and that ramdisk is the COUNTEREXAMPLE to
  `bram_commit_to_system`'s "takes effect IMMEDIATELY" claim (size is deferred-to-boot).

**Orchard chrome / fidelity:**
- **`ctlpanel.nda` `boot_extension_icon_parade` ↔ the Orchard boot screen** — the startup-extension icon
  parade + bit31 X-out is THE recognizable IIgs/Mac startup behavior Orchard must reproduce faithfully.
- **`midi`/`folderpriv` `cdev_create_failure_fallback_panel` / degraded panel ↔ wave-8 SetStart
  `cdev_degraded_fallback_panel`** — the cross-wave defensive "build an out-of-order panel instead of broken
  controls" idiom; unify.

---

## F. PROCESS NOTE for PASS-2

WAVE-8 exposed REGIONAL under-walk + category-error mis-folds under a clean piece-average gate. WAVE-9
exposes the INVERSE failure that the same clean gate is equally blind to: **OVER-MINTING.** These CDEVs are
occ-bump-heavy near-twins, density is far below any floor, and the Reconcile minted ~11 thin/duplicate prims —
including TWO byte-identical cross-piece pairs (modem≡printer ×2), a HARD same-routine duplicate the library
had EXPLICITLY pre-reserved as an occ-bump (NDA `bram_commit_to_system`), and four binds + four control-set
selections that each chose a different name/route for one mechanism. The rule must tighten on five fronts:

1. **An OVER-MINT GATE: a MERGEABLE candidate kept NEW must justify distinctness vs its NAMED family.** The
   distiller self-flagged 10 candidates MERGEABLE; Reconcile kept 7 NEW with NO recorded justification, and
   ≥6 of those 7 are genuine over-mints. PASS-2 must require any kept-NEW-despite-MERGEABLE row to carry an
   explicit "distinct because…" note that names the family root and the SPECIFIC behavioral axis that is new
   — and that note must survive a one-line skeptic check (the slots `machine_variant_control_set` "unique"
   content was all `control_template` facts; the keyboard `tabled_setting_control_bind` "unique" content was
   an affine-vs-table implementation trivium). When the same merge-hint recurs across sibling pieces (printer
   AND modem both predicted the schema family; keyboard's tabled-bind is the modem/printer mis-route target),
   that is a HARD signal to consolidate NOW, not defer to a PASS-2 note.

2. **A CROSS-PIECE TWIN check before minting in a multi-piece wave.** When two pieces share an author and a
   shell (modem/printer = M.V. Stein twins; keyboard/modem/printer/slots all CtlPanel device CDEVs), diff the
   candidate routines before minting. Byte-identical source (`handle_run`) or a pure port-offset parameter
   (`+$0c`) is a duplicate, not a new prim. The wave-9 note's "no cross-piece same-technique-different-name
   collision" self-claim was FALSE and should be treated, like wave-8's "exhaustive" claim, as a flag to
   re-check, not a pass.

3. **MATERIALIZE every fold; never leave a fold in staging only.** `midi`'s
   `driver_folder_class_enumerate→plugin_capability_probe` and `ramdisk`'s `cdev_live_memory_gauge→
   periodic_device_status_display` were declared in `candidates.json` but the canonical specs were NEVER
   touched (still occ.1, zero new evidence) — so the 2nd-witness evidence and ~5 load-bearing invariants are
   orphaned and will be lost at staging cleanup. A fold is not done until the target spec's occ count is
   bumped AND the new evidence/invariants are written into it. (And re-check the fold's SEMANTICS: the midi
   fold is a category error — static type/aux gate vs active load+call+self-veto; the ramdisk fold is
   wrong-granularity — opposite damage models.)

4. **STRIP phantom family metadata; build umbrellas you reference, or don't reference them.** `folderpriv`
   minted 6 standalone rows whose overlays cite three umbrella files (`setting_control_bind`,
   `cdev_settings_file`, `gsos_global_scope_bracket`) that do NOT exist on disk, leaving dangling "merge
   target" pointers and unexecuted "fold into the family" instructions. A Reconcile that names a family must
   either CREATE it or DECLINE-and-cross-edge — never leave a pointer to a phantom file. Verify provenance
   stamps against the source author fields, not a sibling piece (the 6 `folderpriv` rows say "Day/Lyons"; the
   source says Greg Branche / Darryl Lovato — Lyons authored the Monitor/Sound CDEVs, cross-contaminated in).

5. **Keep the per-REGION density check (it caught the NDA dup + missed provider prim + the netprinter/time
   occ-bump-layer under-walks) AND verify occ-bump TARGETS by exact domain.name.** The same wave-8 routing
   discipline applies inverted: binds were mis-routed to the WEAKER generic canonical when a more-precise one
   existed in the SAME wave (modem/printer → `indexed_popup_setting_bind` affine, when Keyboard's
   `tabled_setting_control_bind` was the table-exact target; time's radio → `checkbox_bram_bind` bit-RMW, when
   the affine `indexed_popup_setting_bind` is its true twin). Before bumping, confirm the candidate's mechanism
   matches the target's DEFINING invariant (whole-byte enum write ≠ "RMW preserves other bits"; select-a-
   control-list ≠ rect-resize), and reject a generic-when-specific-exists bump.

Net for PASS-2: the 44 kept-NEW should resolve to ≈33 real prims after the five consolidations + the per-piece
thin-slice folds, with ~10 new/corrected cross-edges, ~7 missed prims/2nd-witnesses added (boot parade,
discovered-list reconcile, dependent_control_gate, cdev_create_failure_fallback_panel, the radix_format/
plugin_about_card/menu-string occ-bumps), ~20 load-bearing invariants promoted, two within-wave correctness
errors fixed (printer 0-based, modem Echo/Buffering), one provenance batch re-stamped, and three latent bugs
recorded (folderpriv ownerName NULL-deref, netprinter `hpe` dead branch, slots `$E102C0+$21` collision).
