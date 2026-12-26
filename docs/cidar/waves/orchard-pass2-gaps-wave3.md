# PASS-1 WAVE-3 critic gaps — feed for PASS-2

**Date**: 2026-06-27 · **Branch**: `cidar-methodology` · **Author**: per-wave completeness critic (SKEPTICAL).
**Scope**: the 10 WAVE-3 pieces — `gsos.fst.msdos`, `gsos.fst.hfs`, `gsos.fst.dos33`, `tbm.teach`,
`tb.desk`, `tb.printmgr`, `tb.misctools`, `tb.sysresources`, `debugger`, `tb.listmgr`.
**Method**: re-walked the SOURCE (`<gsos-source>/IIGS.601.SRC`) against the distilled
INDEX rows + spec files. Default-to-finding-gaps. This is a GAPS LOG (read-only on the shared library;
no INDEX/CURATION/include edit) — it records what PASS-2 should re-distill.

Overall verdict: WAVE-3 quality was HIGH for the HI/manager seams (`da_event_router`,
`list_member_draw`, `callnum_name_table`, `record_template_dsl`, `multi_entry_marshal` are deep and
overlay-complete). The real gaps cluster in the **FST interiors** (the largest files got the fewest
prims relative to idiom density) and the **custom-CDEF rasterizers** in `Sys.Resources`.

---

## A. MISSED REUSABLE PRIMITIVES (PASS-2 should add)

### A1. HFS B*Tree interior — `btree_engine` was UNDER-DECOMPOSED (highest-value gap)
`hfs.fst.btree` (315 KB) yielded `btree_engine` + `btree_node_offsets` + a node-search merge, but the
file decomposes into ~50 named `bt_*/ct_*/et_*` procs that contain at least FIVE distinct reusable
techniques folded away:
- **`btree_node_split` / sibling-rebalance** — `bt_split_lt`, `bt_rot_rec_lt`, `bt_mov_rec_lt/rt`,
  `bt_mov_off_lt/rt`, `bt_get_lt_sib`/`bt_get_rt_sib` (lines ~9316-9964): the insert-overflow split +
  left/right sibling record-rotation/redistribution that keeps a B*tree balanced. This is the *write*
  half of the B-tree and is entirely separate from the (captured) read/search half. A canonical
  `prim.io.btree_node_split` (or a SPLIT mode on `btree_engine`) is missing.
- **`btree_mapnode_alloc`** — `bt_alloc_node`/`bt_free_node`/`bt_get_map`/`bt_rel_map`/`bt_ext_bt_file`
  (the map-node free-bitmap that allocates *tree nodes*). This is DISTINCT from the captured
  `alloc_bitmap_firstfit` (that is the *volume* allocation bitmap); the map-node allocator lives inside
  the tree file and grows it (`bt_ext_bt_file`). The two were likely conflated.
- **`catalog_thread_record`** — `ct_loc_fil_dir`, `ct_get_dir_kid`, `ct_create_key`, the parent/kid
  thread records + dirID keying. The HFS catalog's directory-thread model (a record points to its
  parent dir + name) is a reusable FS data-model idiom not captured.
- **`extent_overflow_tree`** — the `et_*` family (`et_extend_file`/`et_trunc_file`/`et_log_2_phys`/
  `et_search_rec`) is a SECOND instance of the same B*tree engine used as the extents-overflow file.
  "One engine, two tree instances (catalog + extents)" is the reusable structural insight; the
  captured `extents_log2phys` only took the lookup, not the engine-reuse pattern.
- **`relstring_diacritical_compare`** — the `strcmp`/`ct_compare_key`/`et_compare_key` with the
  6/14/90 + the 13833-line diacritical case-fold+map note (case-insensitive, maps diacriticals). A
  Mac-Roman collation/RelString primitive — relevant to Orchard filename ordering. Not captured
  (`intl_upcase_xlate` from ListMgr is a DIFFERENT, simpler table).

### A2. Sys.Resources custom-CDEF RASTERIZERS — a whole family folded into one data-side prim
`sysresources` captured the data-side (`system_resource_set`, `typed_resource_ref`,
`custom_cdef_template_init`, `color_nibble_smear`, `indicator_fill_control`...). But the `.aii`
defproc bodies (`thermodial.aii`, `FrameControl.aii`, `IconButton.aii`) are real CDEF rasterizers with
reusable draw techniques NOT captured as kernels:
- **`indicator_scale_fill`** (thermodial `SetUp`/`CalcPixels`/`DrawIndicator`/`EraseIndicator`):
  `pixels = (SValue*Length)/100` via `_Multiply`+`_UDivide`, then grow/erase the indicator by filling
  only the DELTA rect (DoNewValue compares new-vs-prev value, fills or erases the difference — a
  minimal-repaint trick). The captured `indicator_fill_control` may be the StdFile thermometer, not
  this scaled-value+delta-erase rasterizer; confirm and merge or add.
- **`pen_geometry_320_640`** (FrameControl `InitControl` + `_GetMasterSCB and #$0080`; thermodial
  `pattern320`/`pattern640`): the SCB-mode-driven pen width/inset doubling and the pattern word-double
  (`xba` shift) for 320-vs-640. A reusable "resolution-aware geometry" kernel that recurs across every
  CDEF; not captured.
- **`pattern_color_smear_build`** (thermodial: nibble→word smear into a 32-byte QD pattern; the
  `patternMask $0FFC` dotted-vs-solid select): builds an 8x8 fill pattern from a color-table nibble.
  Related to but more specific than the captured `color_nibble_smear`.
- **`extended_ctl_default_messages`** (both CDEFs: the `Operation` dispatch table where messages
  13-19 [ctlHandleEvent/ChangeTarget/ChangeBounds/WindChangeSize/HandleTab/NotifyMultiPart/
  WinStateChange] all point at one `Default` no-op returning 0/1): the "extended-control additive
  message block delegates to a single default" idiom — a concrete instance of the ADR-0007 additive
  message-set; worth a spec as the un-handled-message-default pattern.

### A3. PrintMgr AppleTalk CHOOSER — NBP zone/printer browser (provenance-flagged)
`prchooser.asm` (37 KB) BEGINS with **"This source file is no longer being used."** — the WAVE-3
distillation should have recorded this DEAD-FILE provenance flag (a curation honesty marker; the 5
printmgr prims should note none came from prchooser, or it should be a `skipped(dead)` sub-unit). It
nonetheless contains a reusable **`nbp_chooser_browser`** idiom (zone list + printer list + radio
selection + `ATChooserFilter`/modal). PASS-2: either flag-dead or distill the NBP-browse pattern (it
recurs in the AppleShare/Network CDEVs — a cross-piece merge candidate).

### A4. MSDos date/time DOW codec
`MSDos.Subs` `get_time`/`DOW_Convert` (read clock via MiscTool, then a day-of-week computation). The
captured `packed_datetime_codec` is the FAT 16-bit packed date; the DOW derivation is a separate small
calendrical kernel (sibling to MiscTools `epoch_calendar_codec` — a MERGE candidate, not a new prim).

---

## B. MISSED / UNDER-STATED LOAD-BEARING INVARIANTS

- **B*tree balance invariant** (A1): "after insert/delete a node is split/merged so fill stays within
  [min,max]; sibling rotation precedes split" — the correctness invariant of the whole HFS write path,
  currently uncaptured because the split/rebalance prim is missing.
- **map-node-grows-the-tree-file invariant**: `bt_ext_bt_file` must allocate the new node in BOTH the
  map bitmap AND the volume bitmap (the 7/27/90 fix in the header) — a two-bitmap-coherence invariant.
- **`record_template_dsl` REPEAT-COUNT field syntax** (depth gap, see C): the spec documents
  `<field> <TYPE>` but MISSES the array/repeat dimension (`ctlRect WORD 4`, `ctlReserved BYTE 16`) seen
  in the live Controls template — the invariant "a field carries an optional element count" is absent.
- **diacritical-fold collation invariant**: HFS compares case-insensitively AND maps diacriticals into
  their base order (13833-line note) — load-bearing for Orchard filename sort parity; uncaptured.
- **320/640 geometry invariant**: every CDEF doubles pen width / halves width by `_GetMasterSCB & $80`
  — a cross-cutting rendering invariant the seam mass (ADR-0007) must preserve; only implicitly present.

---

## C. DEPTH GAPS (SPECs shallower than the deeper-than-manuals bar)

- **`record_template_dsl.spec.md`** — strong, but its grammar OMITS the repeat-count token (`BYTE 16`/
  `WORD 4`) and the Master-Index-lists-sub-templates-by-name-only-when-they-are-records nuance. A reader
  could not regenerate the Controls template from the spec. PASS-2: extend the DATA MODEL grammar.
- **HFS specs** — `btree_engine`/`extents_log2phys` describe the READ path well but are silent on the
  WRITE path (split/alloc/balance), so they are shallower than IM:Files-level understanding of HFS.
- **`indicator_fill_control`** — confirm it documents the delta-erase (grow vs shrink fills only the
  difference) and the `(value*100)/max` scale; if it is the StdFile thermometer it is a different,
  shallower indicator and the thermodial one is simply MISSING (A2).

---

## D. CROSS-SUBSYSTEM / CROSS-LEG EDGES still open

- **`btree_node_split` ↔ the AppleShare/HighSierra/Pascal FSTs** — when `gsos.fst.highsierra` +
  `gsos.fst.pascal` (still pending) are walked, the B*tree write-path prim (A1) should be the shared
  provider; author the edge now so it is not re-forked.
- **`nbp_chooser_browser` (A3) ↔ `aug.cdev.appleshare`/`aug.cdev.network`/`aug.cdev.printer`** — the
  NBP zone/device browse recurs in the pending Control-Panel CDEVs; PASS-2 merge candidate.
- **`epoch_calendar_codec` (MiscTools) ↔ MSDos `DOW_Convert` ↔ `packed_datetime_codec`** — three
  date/time idioms across two pieces; converge into one calendrical family in PASS-2.
- **`disasm_65816_table` (debugger) ↔ `fw.monitor` INSDS** — already noted in the ledger §5 as a
  PASS-2 merge; restated here as still-open.
- **`extended_ctl_default_messages` (A2) ↔ `defproc_dispatch` additive message-set** — the Sys.Resources
  CDEFs are a second witness of the ADR-0007 additive-13→20 message block; fold as occurrence/witness.

---

## E. PROCESS NOTE for PASS-2
The yield-per-piece was NOT uniform: the FST interiors (msdos/hfs/dos33) got 7-8 prims each despite
being the largest, densest files in the wave, while the smaller HI pieces got deeper coverage. The
EXHAUSTIVE bar was met for managers but UNDER-met for the FST kernels — PASS-2 should re-walk the three
FSTs (and especially `hfs.fst.btree`) with the kernel-decomposition lens, not the contract-surface lens
that served the managers. This is a *lens* gap, not a throughput gap.
