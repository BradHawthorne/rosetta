# romiigs UI coherency audit

*Original audit: a 4-auditor layout + feature-coherency pass (shell / editors / analysis widgets /
ops panels) over the PySide6 GUI. Re-verified against the live tree; findings below carry a current
status. This audit fed the Phase-3 coherency pass (task #72: robust + coherent explorer/editor).*

## Verdict (current)

The original audit found a genuinely well-architected shell and a clean set of *live* panels,
undermined by a thick layer of **orphaned / dead / half-wired UI** that inflated the apparent feature
set, wasted compute on the hot ROM-load path, and created capability-vs-UI mismatches. **The Phase-3
coherency pass acted on most of that**: the orphan/dead layer was pruned, the two biggest half-features
(hex/disasm search, Call Graph edges) were wired, and the ops panels were either surfaced or their
stubs removed. What remains open is a smaller, well-scoped set — chiefly the disasm toolbox-doc path,
one still-orphaned ops panel, and the flat 13-tab right column.

The GUI is **31 UI modules** (excluding package `__init__.py`) under `src/romiigs/ui/`:
`main_window.py`, `themes.py`, and the `comparison/ editor/ memory_map/ toolchain/ widgets/` subpackages.

## Status at a glance

| # | Finding | Sev (orig) | Status |
|---|---------|-----------|--------|
| 1 | Orphaned analysis widgets fed on every ROM load | HIGH | **Resolved** — files pruned; `region_legend` repurposed as a shared `REGION_COLORS` module |
| 2 | Fully dead chart code (`mini_charts.py`, `ComponentCoverageWidget`) | HIGH | **Resolved** — deleted |
| 3 | Call Graph draws no edges | HIGH | **Resolved** — now fed real JSR/JSL/JMP/JML edges via `core.xref.XRefBuilder` |
| 4 | Hex + disasm search half-wired | HIGH | **Resolved** — `HexSearchBar` + `DisasmSearchBar` instantiated and connected |
| 5 | Disasm toolbox-docs dead | HIGH | **Open** — `set_toolbox_documentation()` still never called by the shell |
| 6 | Two orphan ops panels | HIGH | **Partial** — `OpenRomPanel` surfaced as the *Export* tab; `SourceBrowserPanel` still not instantiated |
| 7 | Broken pipeline wiring (`pending_review_count`) | HIGH | **Resolved** — property added on `annotation_panel` |
| 8 | Splitter geometry disagreement | MED | **Resolved** — `setSizes` now matches the stored panel widths |
| 9 | Theme drift (shell + hardcoded colors) | MED | **Mostly resolved** — shell drives `ThemeManager` app-wide; one residual hardcode |
| 10 | `ui/color_scheme.py` dead module / duplicate `RegionType` | MED | **Resolved** — deleted; single `RegionType` in `core/region_map.py` |
| 11 | Right column = many cramped West tabs | MED | **Open** — now **13** flat West tabs; still not grouped by pipeline stage |
| 12 | Themed-but-absent docking UI | MED | **Open** — `QDockWidget`/`QToolBar` still imported + styled, never used |
| 13 | ValidationPanel partial capability | MED | **Open** — Selection/Component scopes still "Not Implemented"; `progress_updated` declared but never emitted or connected |
| 14 | Status-bar labels invisible (LOW) | LOW | **Resolved** — replaced by the live `StatusChipsWidget` |
| 15 | `ThemeMode.SYSTEM` menu-unreachable / no OS follow | LOW | **Open** — still returns `LIGHT_THEME` |

## Current shell layout (verified in `main_window.py`)

Three `QSplitter` columns, each a West-tabbed `QTabWidget` with a leading `◀` minimize tab. Initial
`main_splitter.setSizes([125, 525, 550])`, matching the stored `_left/_center/_right_panel_width`
(125 / 525 / 550) used on collapse+restore — the earlier geometry disagreement is gone.

```
 LEFT  (125px)        CENTER (525px)         RIGHT (550px)
 ┌───────────┐        ┌───────────┐          ┌──────────────┐
 │ ◀         │        │ ◀         │          │ ◀            │
 │ ROM   tree│        │ Hex       │          │ Progress     │  pipeline_widget
 │ Entry     │        │ Disasm    │          │ Source       │  source_correlation
 │ Funcs     │        │ Source    │          │ Docs         │  doc_viewer
 │ Deps      │        └───────────┘          │ Structure    │
 │ Calls     │        source/hex/disasm      │ AI           │  annotation_panel
 │ Info dash │        editors + search bars  │ Validate     │
 └───────────┘                               │ Patch        │
  6 panels             3 editors             │ Constraints  │
                                             │ Variants     │
                                             │ Build        │
                                             │ Pack         │
                                             │ Layout       │
                                             │ Export       │  openrom_panel
                                             └──────────────┘
                                              13 panels (flat)
```

Note: two tabs are both labelled **"Source"** — the center `source_editor` and the right
`source_correlation` — a minor terminology collision worth disambiguating.

## What the Phase-3 pass fixed (resolved, verified)

- **Orphan/dead layer pruned.** `rom_overview`, `infographic_dashboard`, `annotation_stats`, and
  `mini_charts.py` (with its `CompactDashboard` demo data and `ComponentCoverageWidget`) are gone.
  `region_legend.py` survives but is now a **shared color source** (`REGION_COLORS`) consumed by
  `editor/hex_view.py` and `memory_map/map_widget.py`, not an unplaced widget. The old
  `ui/color_scheme.py` dead module and its second, conflicting `RegionType` enum were deleted, leaving
  the single `RegionType` in `core/region_map.py`.
- **Call Graph fed real edges.** `_update_visualization_widgets()` no longer drives unplaced
  infographics; it builds the live *Calls* tab from `core.xref.XRefBuilder`, walking `CALL`/`JUMP`
  cross-references and bank-extending 16-bit absolute targets to the program bank, so each `CallNode`
  carries real `calls_to`/`called_by` lists and the graph draws arrows. (The in-widget
  `CallGraphWidget.build_from_disassembly()` branch-target approximation still exists but is now
  **unused dead code** — a candidate for deletion.)
- **Search wired.** `HexSearchBar` and `DisasmSearchBar` are instantiated in the shell and connected
  to their views' `search_requested` signals (`Ctrl+F` opens/focuses the correct bar).
- **Pipeline flatline fixed.** `annotation_panel` exposes a real `pending_review_count` property
  (backed by `_pending_annotations`), so `_update_pipeline_progress()`'s AI-pending count no longer
  reads a missing attribute.
- **Ops panels.** `OpenRomPanel` (OpenROM-GS / EPROM export) is surfaced as the right-column
  **Export** tab. `SourceBrowserPanel`'s dead "Build This File" / "Build Modified" per-file stubs were
  removed (it now exposes a single `_build_all` action) — though the panel itself is still not placed
  (see Open, below).
- **Status chips.** The old computed-but-never-added status-bar labels were replaced by a live
  `StatusChipsWidget` in the status bar: clickable unclassified / AI-pending / errors / undocumented
  chips wired to navigation handlers and refreshed by `_update_status_chips()`.
- **Theme discipline.** The shell drives `ThemeManager.instance().set_theme()` / `toggle_theme()`
  app-wide on **Ctrl+T** (global stylesheet), and `bank_layout_editor` was de-hardcoded. The color
  work that remains in `packer_panel.py` and `diff_view.py` is deliberate, live *semantic* coding
  rather than drift: `packer_panel.py` owns the tier badge colors (`TierTreeItem.TIER_COLORS` —
  green/blue/orange/gray, painted as row foregrounds), the legend indicator swatches
  (`_create_legend_item`), and the matching tier tree-root foregrounds in `_update_tree()`, while
  already falling back to `ThemeManager` roles for unmapped tiers and for its status label;
  `diff_view.py` owns the component-hash color palette (`DiffRegionsTable._get_component_color`, an
  8-color hash-keyed set), with its match-percentage label fully theme-driven (`theme.success` /
  `warning` / `diff_modified` / `error`, re-applied on `theme_changed`). The lone genuinely trivial
  residual is `annotation_panel`'s `color: gray` helper label.
- **BuildPanel self-sufficient.** An **"Open Project…"** button loads a `rosetta.toml` directly, so
  the Build tab no longer depends solely on the Build menu.

## What remains open

**HIGH**
- **Disasm toolbox-docs still dead.** `DisasmViewWidget.set_toolbox_documentation()` is defined but
  never called by the shell, so `_toolbox_docs` stays empty and the toolbox function-signature
  tooltip/label path never activates. `_apply_annotations()` now *does* offset-match entry points via
  `_get_toolbox_entry_at()` (an improvement), but `_get_toolbox_function_info()` still returns the
  **first** function in a component's address range with no offset match. → wire
  `set_toolbox_documentation()` from ROM load, then finish the offset lookup.

**MEDIUM**
- **`SourceBrowserPanel` orphan.** Exported from `ui/toolchain/__init__.py` but never instantiated in
  `main_window`, so the incremental-build browser is unreachable. → place it (its own tab or the Build
  panel) or drop the export.
- **Right column = 13 flat West tabs.** The recommended regrouping by pipeline stage (`QToolBox` /
  sub-tabs, full labels + icons) was not done; discoverability on small screens still degrades, and the
  count grew (12 → 13). Also resolve the duplicate **"Source"** tab label.
- **Themed-but-absent docking UI.** `main_window` still imports `QDockWidget` / `QToolBar` and
  `themes.py` still ships their stylesheets, but the app instantiates no dock and no toolbar. → add a
  real toolbar or drop the unused imports/styles.
- **ValidationPanel partial capability.** The scope combo's *Selection* / *Component* options still
  raise a "Not Implemented" dialog, and the `progress_updated(int, int)` signal is declared on
  `ValidationWorker` but never emitted (its `run()` reports no progress) nor connected. → gate the
  scopes behind real range plumbing; the worker must emit `progress_updated` from `run()` before the
  signal is useful, then connect it to the progress bar.

**LOW**
- **Hex view non-responsive.** `_bytes_per_line` is hardcoded to 16 with no resize-driven reflow or
  horizontal scroll.
- **`ThemeMode.SYSTEM`** still returns `LIGHT_THEME` (no platform detection) and is menu-unreachable.
- Memory-map auto-scale still leans on `fitInView` with `IgnoreAspectRatio`; verify marker legibility
  at narrow bank widths when this area is next touched.

## Strengths (retained)

The shell idiom is consistent — three `QSplitter` columns, all West-tabbed, a `◀` minimize tab per
column, paired collapse shortcuts, and `QSettings` persistence with bounds-checked tab indices. Signal
wiring for placed panels is thorough; hex↔disasm cursor sync is re-entrancy-guarded; region
classification is identical and coherent across hex/disasm. Long work runs off-thread (QThread/Popen)
with GC-safe references. `ThemeManager` is the right architecture (singleton, role-based `ThemeColors`,
`ThemeAwareMixin`, `theme_changed`), and most panels subscribe and restyle. The About dialog
regenerates its shortcut list live from `QAction`s. The graph widgets (call / dependency) and the form
panels (validation / constraints / patch / variant / packer) are clean and well-wired, and
`pipeline_widget` remains a single, actionable progress model.

## Remaining Phase-3 work order

1. **Finish the disasm toolbox-docs path** (HIGH): call `set_toolbox_documentation()` on ROM load and
   complete the offset lookup in `_get_toolbox_function_info()`.
2. **Wire-or-remove the last half-features** (MEDIUM): place or drop `SourceBrowserPanel`; make
   `ValidationWorker` emit `progress_updated` from `run()` and connect it (or drop the unused signal),
   and gate ValidationPanel's Selection/Component scopes; decide the toolbar vs. drop the
   `QDockWidget`/`QToolBar` imports and styles.
3. **Layout polish** (MEDIUM/LOW): regroup the 13-tab right column by pipeline stage, disambiguate the
   duplicate "Source" tab, make the hex view responsive, and either implement `ThemeMode.SYSTEM` OS
   detection or remove the mode.
4. **Delete the last dead branch** (LOW): remove the now-unused
   `CallGraphWidget.build_from_disassembly()` approximation.
