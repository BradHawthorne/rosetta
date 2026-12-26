# Theme Mapping Overlay — lossless Appearance/Kaleidoscope → PVSC for the widget-role HI spec

*The theme-tool analog of the platform overlay doc. Same discipline: define the **target** (the PVSC
container + the role catalog = the widget-role HI spec), map **both sources** onto it (Appearance pxm#
by name, Kaleidoscope cicn/ppat/PICT/color-tables by id), and prove **every source element is
dispositioned — nothing silently dropped.** These ported themes are what the renderer draws.
Backing: a 50-finding code review + a 4-dimension format audit. This doc tracks status against the
**live** pipeline (`pxmimport.py`, `ksimport.py`, `theme.py`, `scheme_format.py`) — the ORGANIZE
carrier the audit called for is now implemented, so several original "losses" are marked RESOLVED below.*

---

## 0. Thesis — the catalog IS the widget-role HI spec

The role catalog (`catalog/roles.json`, currently **195 roles in 13 groups**) is **the full unified
Appearance/Kaleidoscope widget vocabulary** (`scheme_format.py`: *"GS/OS renders a subset today; the
rest are carried for future GS/OS 7 apps — no pieces dropped"*). So the **mapping target is the full HI
spec, not what the OS renders today** — carry the whole toolbox; render a subset now; the rest is for
future apps. A piece that "doesn't map today" almost always maps to a **named HI role** that a future
app will draw. That reframes the audit's "losses": most are **rung-1 MAP** problems (extend the import
crosswalk so a source piece binds to an already-named role), not orphans — and until the crosswalk
covers a piece, the ORGANIZE carrier holds it losslessly (§5).

**Governing disposition ladder:** "if we can't make sense of an element *now* (full context),
future-us can't either."
1. **MAP** → any piece with a clear HI role. Target = the **full HI spec**, so this absorbs the
   "group/unmapped" pieces as the crosswalk grows to cover them.
2. **ORGANIZE** → recognizable-but-roleless art → carried in PVSC under a raw/typed passthrough keyed by
   source `(type,id)`, name preserved — **never packed into a wrong role, never dropped.** *(implemented)*
3. **VALUE-REVIEW** → genuinely context-less pieces, reviewed individually.
4. **DISCARD** → only the reviewed-as-valueless (empty/1px/duplicate/decode-artifact). The rare tail.

---

## 1. The target (the "floor")

- **Container — PVSC v2 (sound, keep):** `MAGIC 'PVSC'` + type+id resource map + blobs. The reader
  **skips unknown 4CCs gracefully** → new resource types are additive and back-compatible (container
  version stays 2). ~65k role ids (u16), reserved header bytes, `u8 fmt` with room for more depths.
  **The container is optimum and future-proof; the remaining gaps are in the pipeline + writer, not the
  format shape.** *(Note: `scheme_format.VERSION = 2` is the CONTAINER format version, unrelated to the
  Rosetta tree's internal "v3" migration name.)*
- **Roles — the HI spec (expanded):** the catalog now names **195 roles in 13 groups** (Windows, Menus,
  Buttons, Tabs/Headers/Placards, Slider Tracks & Progress Bars, Colors & Patterns, plus the
  fine-grained Window/Scrollbar/Progress/Slider/Tab **Parts**, Default Ring, and Controls groups). The
  fine-grained "parts" groups the audit asked for (§7-A) are already present; the remaining MAP work is
  crosswalk coverage, not catalog size.

## 2. The two source overlays (current coverage)

| Source | Keyed by | Role-maps today | Everything else decodable |
|---|---|---|---|
| **Appearance (pxm#)** | name → role (`pxmimport.NAME_TO_ROLE` **76** + `FRAME_ROLES` 5) | largest-area candidate wins each mapped role (`emit_theme`) | **carried** losslessly as `pxm{rid}[f{fi}]` assets |
| **Kaleidoscope (cicn)** | fixed cicn id → role (`scheme_format.KS_CICN_TO_ROLE`, **128/195**) | cicn role-mapped | PICT/ppat + unmapped cicn **carried** as raw `{typ}{rid}` assets |

Both importers now emit a role-keyed `[assets]` block **plus** a raw-keyed block for everything else
decodable; `theme build` (`_build_pixmaps`) packs the raw keys into the scheme at a reserved high-id
band (`0xF000+`) rather than dropping them (§5). So no decodable piece is lost between decode and
`.scheme.bin`.

## 3. The loss ledger — original audit findings vs current pipeline status

Status legend: **RESOLVED** = fixed in the live pipeline · **PARTIAL** = carried/handled but not yet
fully modeled · **OPEN** = still a real gap.

| # | Original finding | Where | Status | Notes (verified against live code) |
|---|------|-------|-----|-----|
| L1 | pxm# group/unmapped pieces never reached a `.theme` (`emit_theme` emitted only role pieces) | `pxmimport.emit_theme` | **RESOLVED** | `emit_theme` now carries **every** non-winning frame of every piece as `pxm{rid}[f{fi}]` (ORGANIZE rung 2) — group/unmapped/collision-loser/un-chosen frames all preserved. |
| L2 | orphans dropped at build (`_build_pixmaps` skipped non-role keys) | `theme.py` + `scheme_format.pack_scheme` | **RESOLVED** | `_build_pixmaps` assigns unmatched keys a reserved id (`0xF000+`) and packs them; `pack_scheme` keys `'pxm '` by that id. Nothing dropped; unknown ids round-trip harmlessly. |
| L3 | multi-frame states collapse to the chosen frames (Checkbox/Radio/Disclosure → 2, Popup → 1); `'pxm '` has no frame axis | `pxmimport.FRAME_ROLES` + `pack_pxm` | **PARTIAL** | Chosen frames still bind to a single role, but the **other frames are now carried** (not dropped). Remaining MAP work: name per-state roles + a frame axis so the un-chosen frames bind instead of ride in the carrier. |
| L4 | colors/metrics/fonts discarded (theme inherited Platinum) | `pxmimport.emit_theme` | **PARTIAL** | Colors: `_sample_palette` now samples brush/text colors from decoded role art → `[colors.*]` (no longer pure-Platinum inherit). Still OPEN: parse `layo` → `[metrics]` and full `dctb/actb` part-color semantics; fonts. |
| L5 | 9-slice geometry lost (insets always 0; `frme` unread) | `pxmimport.emit_theme` + `frme` | **PARTIAL** | The format carries per-pxm insets and `_build_pixmaps` honors an asset `slice=[…]`; but `emit_theme` emits bare `role=PNG` (insets 0) and never parses `frme` to infer insets. Authoring can set slices; auto-inference is OPEN. |
| L6 | non-`wctb` color tables dropped (`cctb/actb/dctb`/clut read then discarded) | `ksimport` + no PVSC color-table type | **OPEN** | No `'clut'`/`'cltb'` resource type exists in `scheme_format` yet; only sampled brushes survive. |
| L7 | ppat not preserved as a pattern; PICT never role-maps | `ksimport` + `pictdecode` | **PARTIAL** | ppat/PICT are decoded, rasterized, and **carried** as bitmap `'pxm '` (not dropped), but `KS_CICN_TO_ROLE` maps cicn only — PICT/ppat stay unmapped, and ppat is a bitmap not a native pattern. |
| L8 | provenance not carried into `.scheme.bin` (only `.json`) — violates the never-strip-credit rule | `theme.py cmd_build` | **OPEN** | `cmd_build` writes `[provenance]` into `<id>.scheme.json` but `pack_scheme` emits only `parm`/`pxm `/`idnm` — no `'prov'` resource in the `.bin`. |
| L9 | consumer pxm cap could truncate carried art | the reader's pxm cap | **OPEN (downstream)** | No cap is defined in this tree's writer (`scheme_format`); the constraint lives in the on-target reader. Raise it ≥256 or make it dynamic with overflow reporting when that reader is next revised. |
| L10 | alpha lost | `pack_parm` + `pictdecode` | **PARTIAL** | `'pxm '` art is full **RGBA8888** (alpha preserved: `_build_pixmaps` uses `convert("RGBA")`). Still OPEN: `pack_parm` masks `'parm'` colors to 24-bit (`& 0xFFFFFF`); PICT `cmpCount-4` alpha planes. |
| L11 | header metadata (clutId/depth/flags) + several source resources (`ppat/scen/tdat/tinf/plut/ictb`) unread | `pxmdecode`/`pxmimport` | **OPEN** | Low priority: inventory-only. ORGANIZE via a future `src ` blob if any prove load-bearing. |

*The code-review mapping **errors** (rung-1 fixes, not losses): collision resolution is now
**largest-candidate-wins (quality, not resource order)** in `emit_theme` — RESOLVED. Still to confirm on
the current crosswalk: grow-box left/right, `MenuHierarchicalArrow`, "Menu Bar background",
progress Top/Bottom semantics. See §6.*

## 4. PVSC format evolution (additive, container version stays 2, back-compatible)

The container already ignores unknown types, so every addition below is **safe for the existing reader
binary** (it skips what it doesn't know).

- **DONE — orphan/raw carrier** (L1/L2): implemented via the *"`'pxm '` in a reserved id band
  `≥0xF000`"* route — `_build_pixmaps` packs unmatched keys there instead of skipping; `read_scheme`
  round-trips them (unknown role id → `#<id>`). No separate `'xpxm'` type was needed.
- **DONE — full RGBA art** (part of L10): `'pxm '` fmt 0 = RGBA8888; alpha is preserved end-to-end.
- **PLANNED — frame axis on `'pxm '`** (L3): the live `pack_pxm` header is 10 bytes
  (`<HHBBBBBB` = w, h, fmt, 4×inset, pad) with **exactly one free byte — the pad at offset 9** — so the
  `u8 nframes` + `u8 frameKind` (0=state-set, 1=animation, 2=directional) pair does **not** fit inside
  the existing header. Grow it **append-only**: emit the two-byte frame descriptor *after* offset 9,
  present only when the offset-9 flags byte (see below) sets its `hasFrames` bit; frame 0 stays first.
  Unlike a new resource *type* (an old reader skips it as an unknown 4CC), extending a `'pxm '` header is
  **not** transparent — writer and on-target reader must change together and gate on that flag.
- **PLANNED — length-driven / wider `'parm'`** (L4/L10): grow colors/metrics/fonts counts (prefix or
  derive from length) and **stop masking `'parm'` color to 24-bit** (carry full ARGB; alpha=0 ⇒ opaque
  for back-compat).
- **PLANNED — `'prov'` provenance resource** (L8): origin/author/source/license/note from
  `[provenance]`, so the credit travels inside `.scheme.bin`, not just the `.json`.
- **PLANNED — `'clut'/'cltb'` color-table resource** (L6): pack every parsed color table verbatim
  (id=source res id; entries `u16 index + u32 RGB`).
- **PLANNED — offset-9 owner = `u8 pxmFlags`** (reconciles the reserved-byte budget): the *single* free
  `pack_pxm` byte at **offset 9** gets **one owner** — a flags byte holding the per-pxm tile/9-slice bits
  (tiling authorable per-pixmap, not hardcoded by role id) **and** the `hasFrames` bit that gates the
  appended frame descriptor above. One free byte, one owner; every field beyond it grows append-only.
- **RESERVE (cheap, leave empty):** `'pat '`/`'ppat'` (native color patterns), a 256-entry palette type
  for the "Colors & Patterns" group, a feature-flags `u16` in the reserved header word.
- **DEFER (not loss-bearing):** `u8 scale` for @2x/retina-class art; compressed `fmt` codes (spec
  `0=RGBA8888`, reserve `1=RGB565, 2=indexed, 3+=compressed`).

## 5. Lossless pipeline + the gate

The disposition flow, as implemented today:

```
 source piece (pxm# / cicn / PICT / ppat)
        │  decode → RGBA frame(s)
        ▼
   role-mapped?  ── yes ─▶ largest-area candidate ─▶ [assets] role key ─▶ 'pxm ' id = role id
        │ no                                                                     │
        ▼                                                                        │
   ORGANIZE: raw key  pxm{rid}[f{fi}] / {typ}{rid}  ──▶ [assets] raw key ──▶ 'pxm ' id = 0xF000+ n
        │                                                                        │
        └──────────────────────────── theme build (pack_scheme) ────────────────┘
                                             ▼
                                     <id>.scheme.bin (PVSC v2)
```

- **`emit_theme` emits EVERY decoded piece** — role pieces by role, everything else via the raw carrier
  (mirrors `ksimport`'s `{typ}{rid}` fallback). **Never `continue` on an unresolved key** — carry it.
  *(implemented)*
- **`_build_pixmaps` refuses to silently drop** — any key that resolves to neither a role nor a carrier
  band is impossible: unknown role names fall through to `0xF000+`. *(implemented)*
- **Still OPEN — parse `layo` → `[metrics]`, full color tables → `[colors]`, `frme` → 9-slice insets**
  so those axes are modeled, not just sampled.
- **PLANNED gate — `theme verify-lossless <fork>`** (not yet a `theme.py` subcommand): assert every
  source resource `(type,id)` is represented in the produced `.scheme.bin` (as role pxm, carrier pxm,
  clut, or `src ` blob). This is the machine-checkable "nothing dropped" proof.

## 6. The preview (so we can SEE the mapping) — status from the code review

The review found three causes that made the preview show only Platinum; the render path is now wired in
code (the chrome renderer itself is a separate, out-of-tree host build):
1. **WIRED, not yet functional in-tree** — the FFI *call site* is in place:
   `renderer.SchemeRenderer.render` prefers the SCHEME path and calls `chrome_render` /
   `chrome_render_scheme` (with the loose colors/metrics path as fallback). **But no host chrome library
   (`libchrome.dll`/`.so`/`.dylib`) ships in this tree** — it is provided out-of-tree — so
   `SchemeRenderer.__init__` raises "host library not found" and `best_available()` falls back to the
   schematic `PlaceholderRenderer`. Schemes therefore render WYSIWYG only once a `libchrome` host build
   is dropped beside `renderer.py`; on a fresh checkout the preview is the honestly-stamped theme-colored
   schematic, not the real chrome.
2. **RESOLVED** — the renderer dispatches scenes straight off `specimen.SCENES`, so art scenes are
   reachable.
3. **RESOLVED (colors)** — `emit_theme` samples a palette (L4) so imported themes are not pure Platinum.

Remaining preview/mapping items to confirm against the current crosswalk: the role-mapping **errors**
(grow-box left/right, menu-bar background, `MenuHierarchicalArrow`, progress-strip semantics), the
`iconconv` supplied-palette crash, and the decode gaps (depth-collision on narrow tiles,
depth-8-no-clut→magenta, 16-bit `rowBytes` stride, packType-4 `rowBytes<8`, packed `ppat`).

## 7. Mitigation plan (ordered) — with status

- **A — Catalog to the full HI spec:** **largely DONE.** `roles.json` grew from the SchemeFactory base
  to **195** and added the fine-grained parts groups (south/east/west tabs, popup arrows by size, modal/
  utility frames, bevel faces, tick marks, async arrows, slider caps, control states). Remaining: extend
  the import crosswalks (`NAME_TO_ROLE`, `KS_CICN_TO_ROLE`) so more source pieces *bind* to these roles.
- **B — Lossless pipeline + carrier:** **core DONE** (orphan carrier in both importers + `_build_pixmaps`;
  full-RGBA art; quality-based collisions). Remaining: length-driven `parm`, `prov`, `clut`, frame axis,
  tile flags (§4 PLANNED), and the `verify-lossless` gate (§5).
- **C — Fix the mapping errors + decode gaps (§6):** collision-by-quality DONE; the specific mapping
  errors + decode gaps remain to be confirmed/fixed on the current crosswalk.
- **D — Model the discarded axes** (metrics/full color tables/insets, §5) + a value-review pass on
  whatever *still* has no HI role after A (the true rung-3/4 tail — expected tiny: empty/duplicate/
  artifact pieces).

**Outcome:** every decodable source element is already dispositioned today — mapped to an HI role, or
carried losslessly in the `0xF000+` band — so **nothing decodable drops between decode and
`.scheme.bin`.** The open work is *modeling* the still-flat axes (metrics, color tables, insets, native
patterns, provenance-in-`.bin`) and growing the crosswalks so carried pieces bind to their named roles;
the `verify-lossless` gate will then prove the invariant mechanically.
