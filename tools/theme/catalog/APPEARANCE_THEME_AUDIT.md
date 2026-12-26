# Apple Appearance (Mac OS 8.5–9) theme audit

> Audit of the OS 8.5–9 **Appearance Manager** theme family (the non-Kaleidoscope source track),
> from the reference corpus `appearance_themes/40_mac_os_8-9_themes.sit` (40 themes, extracted to
> `appearance_themes/_themes_work/`). Confirms the porting path into the PVSC `'pxm '` + role model
> (see [`../SCHEME_FORMAT.md`](../SCHEME_FORMAT.md)) and the chrome renderer's 9-slice compositor.
> (Reference corpus, **not redistributed** — credit each theme's author per the provenance model in
> [`../README.md`](../README.md). Tool code MIT © 2026 Brad Hawthorne <brad@aii.gs>.)

## Format (NOT the early `'thme'`/PICT format)
These themes are **pixmap-list themes**, not the Appearance 1.0 `'thme'`/brush-index format the
`extracted_text` SDK corpus documents. Resource make-up (e.g. *Dark Platinum*):

| Resource | Role | Notes |
|----------|------|-------|
| `tdat` (1) | **master manifest** | 4432 B; a table of `(type, id)` references listing every theme resource (`plut 0x182`, `plut 0x183`, …). |
| `pxm#` (152–195) | **named widget-art pixmaps** | each is a small QuickDraw-style pixmap; indexed depths index the theme `clut` (Dark Platinum's is a grey ramp), but the **depth varies per resource** ({1,2,4,8,16,32}, derived from the data size — not a trusted header word; see the decoder below). Header: `u16 version(=1), u16 ?, u32 ?, u16 height, u16 width, u16 rowBytes, u16 depth, …, u16 count` then pixels. **Each resource carries a NAME** = its widget role. |
| `layo` (32–60) | **layout / metrics** | per-widget geometry (s16 arrays) — our `[metrics]`. |
| `clut`/`plut` (24–99 / 384 B) | **palette** | the colours the `pxm#` pixels index (Dark Platinum's is a grey ramp). |
| `ppat` (5–122) | pixel patterns | desktop/fill patterns. |
| `icns` / `icl8` / `ics8` / `icl4` / `ics4` | **Mac icon families** | the theme's icon set — **planned** to port to IIgs icons; `iconconv.py` today converts an already-rasterized RGBA icon → IIgs `$CA`/Icon, but the Appearance icon-family → RGBA parser that would feed it is not yet wired (`pxmimport` currently only counts these). |
| `crsr`, `scen` | cursors, scenes | `scen` (Hi-Tech) = composited scene art. |

## Why this matters: roles map by NAME (no ID guessing)
Unlike Kaleidoscope (fixed cicn IDs → role via the SchemeFactory crosswalk), Appearance `pxm#`
resources are **named**, so the role is explicit. The vocabulary (152 names in Dark Platinum)
**confirms the tiling/9-slice compositor model** — frames are decomposed into named edge/corner/
fill pieces, exactly what the chrome renderer's 9-slice window/menu compositor draws:

- **Window/dialog frames (tile + cap):** `move modal tab center/left`, `move modal left/right`,
  `move modal bottom left/bottom/bottom right`; `modal alert top left/top/top right/left/right/
  bottom…`; `DocWinRacingStripes` (= the title-bar fill → our `titleRepeatingArea`); `menu bottom right`.
- **Grow boxes:** `GrowBoxDetachedLeft`, `Small[No]GrowBox{Left,Right}` → our `leftGrowBox`/`rightGrowBox`.
- **Scroll arrows:** `ScrollArrows{Single,None,Dbl}{Up,Down,Left,Right}`, `scroll track vert/horz`.
- **Slider thumbs (3-slice):** `H/VThumb{Left,Center,Stretch,Right}`, `SliderThumb{North,South,East,West,Horiz,Vert}`,
  `Slider Pole Vert/Horz`, `VSliderCaps`/`HSliderCaps`, `SliderFocus{Top,Bottom,Left,Right}`.
- **Progress bars:** `ProgressBar{Left,Right}End`, `Progress{Left,Right}Complete`, `ProgressBar{Top,Bottom}Stretch`.
- **Menus:** `MenuHierarchicalArrow`, `MenuScrolling{Up,Down}Arrow`.

The `Left/Center/Stretch/Right` + `*End`/`*Stretch` naming is literally the 3-slice/9-slice tiling
grammar — same as Kaleidoscope's STR#130 "Repeat From…" behaviours (Title Repeating Area, Repeat
From Left/Right/Top/Bottom; see `catalog/kaleidoscope_elements.txt`). The chrome renderer's
9-slice compositor (driven via the `chrome_render_scheme` FFI entry point) already composites exactly this.

## Porting path → PVSC
1. **`pxm#` → `'pxm '`:** decode 8bpp+`clut` → RGBA, map the NAME → role id (a name→role table,
   the Appearance analog of `KS_CICN_TO_ROLE`; the names above already align with our Window Parts +
   Tier-1/2 roles). Pixels are the genuine art, transcoded — not reinterpreted.
2. **`layo` → `[metrics]`** (geometry per widget).
3. **`clut`/`plut`** resolves the pixmap colours (and seeds the theme `[colors]`).
4. **`icns`/`ics8`/`icl8` → icon packs** — *planned, not yet implemented*: `iconconv.py` today converts an **already-rasterized RGBA** icon (e.g. a decoded `cicn`) → IIgs `$CA`/Icon; the Appearance icon-family → RGBA parser that would feed it is not yet wired.

## `pxmimport.py` — the front-end
`tools/theme/pxmimport.py` parses a theme fork and maps `pxm#` NAMES → roles via `NAME_TO_ROLE`
(exact match) plus a small keyword table (`*CloseBox*`→`closeBox`, `*Zoom*`→`zoomBox`,
`*Collapse*`→`collapseBox`, `*GrowBox*`→grow honouring Left/Right, `*RacingStripes*`→
`titleRepeatingArea`). Finer parts are further classified into Appearance groups (scroll
arrows/tracks/thumbs, slider thumbs/poles/caps/focus, progress, tabs, buttons, bevels, placards,
headers, window-frame edges, menu frames), and it reads `clut`+`layo`. **Across the 40-theme
reference corpus (recorded): 7,789 `pxm#`, ~5.4 k classified to roles or Appearance groups**; the
remainder are window-type previews and finer parts awaiting new role definitions. The importer no
longer stops at classification — `emit_theme` writes **every decoded piece**: role-mapped where a
rule matches, otherwise carried losslessly under a source-named `pxm###` key (the ORGANIZE
disposition — see [`../THEME_MAPPING_OVERLAY.md`](../THEME_MAPPING_OVERLAY.md)). Run:
`python pxmimport.py [*.rsrc]`.

## The `pxm#` pixel format — decoder `pxmdecode.py`
Header layout cross-checked against ResForge's `ImageEditor/Pxm.swift` (which handles the Mac OS X
version-3 little-endian/32-bit variant); the OS 8/9 themes are **version 1, BIG-endian**, and the
pixel **depth varies per resource** (derived from the data size, not the murky header words):

```
Header (24 B, big-endian):
  u16 version(=1)  u16 flags(bit0=shared click-mask)  u32 -
  u16 height       u16 width                          u16 - u16 -  u32 -
  u16 clutId       u16 count(frames; stacked, or a horizontal sprite-sheet — both occur)
1-bit click mask:  maskRowBytes=((width+15)//16)*2; maskSize=maskRowBytes*height (×count unless shared); bit1=opaque
Pixels:  count frames; Mac-aligned rowBytes = ((width*depth+15)//16)*2; depth ∈ {1,2,4,8,16,32} DERIVED:
   4 / 8  -> indexed into clut `clutId`   (the @20 header word is the clut resource id)
   16     -> RGB555 big-endian
   32     -> (x,R,G,B) bytes
```
**Verified: 7761 / 7789 pxm# (99 %) decode across all 40 themes** — depth mix: 16-bit 3938, 4-bit 1704,
8-bit 1638, 2-bit 332, 32-bit 145, 1-bit 4 (only 28 oddball pieces remain). Racing stripes, scroll
arrows (idle/pressed), grow boxes, slider thumbs, 2-bit focus rings all render correctly; colour
themes (Gizmo blue/green/orange, Aqua red) decode through their clut. `catalog/pxm_decoded_all.png`.

## End-to-end: `pxmimport --emit` → `.theme` → scheme
`python pxmimport.py --emit <theme.rsrc>` decodes the pieces to RGBA PNGs and writes a role-keyed
`.theme` (role assets by name; every other decoded piece carried under a `pxm###` key); `theme build`
packs it into a PVSC `.scheme`; the chrome renderer (via the `chrome_render_scheme` FFI entry point) draws it.
**In-tree proof** — two genuine Appearance imports are checked into `themes/`, each keeping the
original author in `[provenance]`: `aqua-appearance.theme` (52 role pieces + 487 carried losslessly
from `pxm#`) and `system-7-appearance.theme` (43 role + 435 carried). Gallery render:
`catalog/appearance_windows_gallery.png`.

**CLI:** `theme import --appearance-pxm <file.rsrc>` (one) and `theme import --all-appearance <dir>`
(batch — every `*.rsrc` in a directory). The title-fill crosswalk maps `Doc Win Top` /
`Util Win Title Bar` alongside `DocWinRacingStripes` → `titleRepeatingArea`.

**Remaining work — "Tier-2 art":** the finer Appearance groups (scroll arrows/tracks/thumbs, slider
thumbs/poles, progress ends/fills, tabs, bevels) already decode and are emitted (role-mapped or
carried), and the chrome renderer's Tier-2 defprocs (slider / progress / scrollbar / tabs / bevel)
exist and render from metrics. The open work is (a) expanding `catalog/roles.json` to name the
currently group-classified widgets and (b) feeding the decoded `pxm#` art into those defprocs — a
PNG→pixmap asset-handle bridge, not just a mapping. Plus the ~28 rarer `pxm#` layouts. The full
disposition ledger (what maps, what is carried, what is deferred) lives in
[`../THEME_MAPPING_OVERLAY.md`](../THEME_MAPPING_OVERLAY.md).

Sources: [Apple IIgs Toolbox Reference Vol 3 (rIcon $8001)](https://archive.org/details/apple_iigs_toolbox_reference_volume_3),
[IIgs Icon Mania!](https://www.whatisthe2gs.apple2.org.za/icon-mania/index.html); Appearance theme
reference corpus `appearance_themes/40_mac_os_8-9_themes.sit` (not redistributed).
