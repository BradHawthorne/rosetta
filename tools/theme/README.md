# Rosetta Theme Tool

Author, preview, and package **GS/OS Appearance-Manager themes** ("schemes"). A theme is a
declarative `.theme` source (TOML) that compiles to a portable **PVSC `.scheme` container** — a
resource-fork analog that a GS/OS Appearance-Manager renderer loads and applies. The tool ships:

- a **CLI** (`validate` · `build` · `preview` · `import` · `list` · `manifest` · `inspect` ·
  `contact` · `resource`);
- a **GUI previewer + editor** (Tkinter) with live color/metric/font editing and A/B compare;
- the `.theme` **loader** (TOML + inheritance + provenance);
- the **PVSC `.scheme`** pack/read library (`scheme_format.py`, the single source of truth for the
  byte layout — see [`SCHEME_FORMAT.md`](SCHEME_FORMAT.md));
- **importers** for classic Mac-OS appearance art (`pxm#` Appearance themes; resource-fork schemes).

**Code** MIT (c) 2026 Brad Hawthorne <brad@aii.gs>. *We license only our own code; themes and media carry no
license from us — only a source credit in `[provenance]`. See [Provenance](#provenance--ownership).*

## Quick start (GUI)
```
python theme_preview.py          # Python 3.11+, Pillow; Tkinter ships with Python
```
Left = theme gallery · center = live specimen (the widget zoo) · right = **editor** (colors +
metrics + fonts — change one and it writes the override into the selected `.theme` and re-renders)
· toolbar = scene / state / depth / **Compare** · hot-reload on `.theme` edit. Set **Compare** to a
second theme to render A | B side by side in the (scrollable) preview; tick **Diff** to add a third
panel where changed pixels glow magenta over the dimmed layout. **Snapshot** captures the current
theme as a baseline, then Compare=`(snapshot)` + Diff shows exactly what your subsequent edits
changed.

## Pipeline
```
 .theme (TOML)                        catalog/roles.json  (195 widget roles)
   [colors] [metrics] [fonts]                   |
   [assets] -> PNG art  -----------------------+
        |
        |  theme build
        v
   build/<id>.scheme.json    host / diagnostic JSON bundle
   build/<id>.scheme.bin     PVSC v2 container: 'parm' + 'pxm ' + 'idnm'
   build/<id>.preview.png    rendered specimen
        |
        +--> theme preview / theme contact ....... GUI / contact-sheet render
        +--> theme inspect ....................... dump the map + params, extract 'pxm ' to PNG
        +--> theme resource -> reziigs .r -> diskiigs add-forked -> GS/OS ProDOS volume
        +--> a GS/OS Appearance-Manager renderer loads the container and applies the scheme
```

## Files
| file | role |
|---|---|
| `theme.py`         | CLI — `validate` / `build` / `preview` / `import` / `list` / `manifest` / `inspect` / `contact` / `resource` |
| `theme_preview.py` | Tkinter previewer + editor (colors/metrics/fonts, A/B compare, diff, snapshot) |
| `theme_format.py`  | `.theme` loader — TOML + inheritance + provenance + `set_theme_color` writer |
| `specimen.py`      | the widget specimen (`SCENES` + `TIER1`/`TIER2` coverage catalog) |
| `renderer.py`      | `PlaceholderRenderer` (schematic; runs now) + `SchemeRenderer` (FFI to a host chrome renderer, when present) |
| `scheme_format.py` | **PVSC v2 `.scheme` container** — pack/read (resource map + `parm`/`pxm `); byte-layout source of truth |
| `pxmimport.py` / `pxmdecode.py` | Mac OS 8.5–9 **Appearance** `pxm#` theme importer / widget-art decoder → roles |
| `ksimport.py`      | classic-Mac resource-fork reader → `.theme` (color tables + provenance + `PICT`/`cicn`/`ppat` art) |
| `pictdecode.py`    | vendored QuickDraw decoder — `PICT` (packType 1/2/3/4, 512-B header), `cicn`, `ppat` |
| `iconconv.py` / `icon_preview.py` | Mac color-icon (`cicn`) → RGBA converter + IIgs-icon viewer |
| `test_pictdecode_cicn.py` | synthetic regression tests for color-icon masks, color tables and pixel depths |
| `test_theme_deploy.py` | deterministic rail: PVSC bundle → reziigs resource → `diskiigs add-forked` → extract, round-trip |
| `SCHEME_FORMAT.md` | the locked `.scheme` container spec + widget-role vocabulary (the porting/audit target) |
| `THEME_MAPPING_OVERLAY.md` | the lossless source→PVSC mapping ledger (which source pieces map to which roles) |
| `catalog/`         | `roles.json` (195-role widget vocabulary) + audit notes + reference specimens |
| `themes/`          | `_base` + `platinum` + `flat-sys7` + `charcoal` + `aqua-appearance` + `system-7-appearance` |

> The `SchemeRenderer` FFI path expects a host build of the chrome renderer (a shared library
> named `libchrome`) beside `renderer.py`. That rendering engine is **provided out of this tree**;
> `*.dll` and `build/` are git-ignored. When the library is absent — the default state of a fresh
> checkout — the previewer runs the schematic `PlaceholderRenderer` (see [The renderer](#the-renderer)).

## The `.theme` format
TOML, keyed to the widget catalog (`specimen.SCENES` / `TIER1`+`TIER2`). A theme may `inherit` a
base; the child is deep-merged over the resolved base, so flat-System-7 / Charcoal / Platinum /
imported themes are thin overrides on a shared spine.
```toml
[theme]
name = "Apple Platinum"
id = "platinum"
inherits = "_base"               # optional

[provenance]                     # credit, not a claim — we never license theme/media
origin  = "derived"              # original | derived | imported
author  = "Brad Hawthorne"       # who wrote THIS .theme file (attribution)
source  = "Apple Platinum Appearance (reference)"   # the original look's source — credit it
license = ""                     # always empty for themes/media; only our CODE is licensed

[colors.brush]                   # ThemeBrush-style (window/dialog/list backgrounds, …)
documentWindowBackground = "#CCCCCC"
titleBarActive           = "#BBBBBB"
mercury                  = "#9999CC"

[colors.text]                    # ThemeTextColor-style
windowTitleActive = "#000000"

[colors.state]                   # per-surface [normal, pressed, disabled] triads
buttonFill  = ["#EEEEEE", "#777777", "#EEEEEE"]
buttonFrame = ["#000000", "#000000", "#888888"]
buttonText  = ["#000000", "#FFFFFF", "#AAAAAA"]

[fonts]
title = "Charcoal-12"
label = "Geneva-9"
value = "Monaco-9"

[metrics]                        # baked Platinum values; the renderer consumes these live
titleBarHeight   = 19
scrollBarWidth   = 16
pushButtonHeight = 20
defaultRingPen   = 3
focusRectOutset  = 3
tabHeightLarge   = 21

[assets]                         # bitmap art rasterized by the importers (PICT/cicn/ppat/pxm#)
# closeBox = { src = "myscheme_assets/cicn_-8222.png", slice = [3,3,3,3] }
```
`theme build` compiles this to `<id>.scheme.json` (host/diagnostic) **and** `<id>.scheme.bin` (the
compact PVSC v2 container a renderer loads), plus a `<id>.preview.png`.

## The `.scheme` container (PVSC v2)
A `.scheme.bin` is a little-endian **resource-fork analog**: a 16-byte header, a type+id resource
map, and data blobs faulted in by `(type, id)`. Resources: `'parm'` (colors[20] u32 + metrics[15]
s16 + fontHandle[3] u16), `'pxm '` (per-role bitmap widget art, RGBA8888 + 9-slice insets), and an
optional `'idnm'` (diagnostic id string). Size is data-driven (roughly a couple hundred bytes for a
color/metric-only scheme; larger with bitmap art) — not a fixed record. The full container layout
and the widget-role vocabulary are specified in [`SCHEME_FORMAT.md`](SCHEME_FORMAT.md); the
source→container mapping ledger is [`THEME_MAPPING_OVERLAY.md`](THEME_MAPPING_OVERLAY.md).

## The renderer
Two backends, selected automatically by `renderer.best_available()`:

- **`PlaceholderRenderer`** — a schematic, theme-colored stand-in with no native dependency. It
  demonstrates the data pipeline (theme → pixels) and is clearly stamped **PLACEHOLDER**. It is
  **not** WYSIWYG and never claims to be. This is what runs on a fresh checkout.
- **`SchemeRenderer`** — the real path: a ctypes FFI to a host build of the chrome renderer
  (`libchrome`). When that library is present beside `renderer.py`, the preview is pixel-identical
  to the target renderer; otherwise the tool falls back to the placeholder with a note. The engine
  itself is maintained out of this tree.

The FFI contract `SchemeRenderer` expects (see `renderer.py`):
```c
/* editor path: loose colors[] + metrics[] + font handles[] */
int chrome_render(const uint32_t *colors, int n_colors,
                  const int32_t  *metrics, int n_metrics,
                  const uint16_t *fonts,  int n_fonts,
                  const char *scene, int state, int depth, uint8_t *out_rgba, int w, int h);
/* scheme path: a packed PVSC bundle, applied then rendered with its real art */
int chrome_render_scheme(const uint8_t *bin, int len,
                         const char *scene, int state, int depth, uint8_t *out_rgba, int w, int h);
```
Colors follow `SchemeRenderer._colors()` order; metrics follow `METRIC_KEYS`.

## Importing classic Mac appearance art
Two source families map onto the PVSC role vocabulary (nothing is silently dropped — see
`THEME_MAPPING_OVERLAY.md`):

- **Appearance `pxm#` themes** (Mac OS 8.5–9) — `theme import --appearance-pxm FILE.rsrc` (single) or
  `--all-appearance DIR` (batch). `pxmimport`/`pxmdecode` decode the `pxm#` widget-art pixmaps and
  bind them to roles.
- **Resource-fork schemes** — `theme import --kaleidoscope FILE`. `ksimport` reads color tables,
  carries the original author through into `[provenance]`, and rasterizes `PICT`/`cicn`/`ppat` art
  to PNG sidecars (`--no-rasterize` to skip).
- **Scaffold from a named reference** — `theme import --appearance NAME` writes a provenance-tagged
  `.theme` inheriting Platinum, to hand-tune.

## Provenance / ownership
**The only thing we license is our own code** — the tool (this directory) and Rosetta are
**MIT (c) 2026 Brad Hawthorne <brad@aii.gs>**. **Themes, schemes, and all media carry no license from us**: the
`[provenance]` block records `origin`/`author`/`source` as **credit, not a claim** (leave `license`
empty). The importers **carry the original author through and never strip it**. This is a
non-commercial software-archaeology project — a love letter to GS/OS and the Apple II community,
made for free (the same stance as the A2D project).

## CLI (`theme.py`)
```
python theme.py list                     # available themes (id, name, provenance origin)
python theme.py validate themes/x.theme  # coverage check vs the required-key set
python theme.py build    themes/x.theme  # -> build/x.scheme.json + x.scheme.bin + x.preview.png
python theme.py preview  [themes/x.theme]# launch the GUI previewer
python theme.py import   --appearance NAME       # scaffold a provenance-tagged .theme
python theme.py import   --appearance-pxm F.rsrc # import a Mac OS 8.5-9 Appearance pxm# theme
python theme.py import   --all-appearance DIR    # batch-import every *.rsrc in DIR
python theme.py import   --kaleidoscope F        # import a classic-Mac resource-fork scheme
python theme.py inspect  x.scheme.bin    # human-readable: resource map + decoded params + extract pixmaps
python theme.py manifest                 # host-half catalog: handle -> .scheme.bin (build/manifest.json)
python theme.py contact                  # render every theme x scene to one labeled grid PNG
python theme.py resource x.scheme.bin    # wrap the PVSC bundle as reziigs source ($C0DE) for GS/OS deploy
```

## Status
**Working today (proven in this tree):**
- `.theme` authoring — TOML loader with inheritance + provenance; GUI color/metric/font editing that
  writes overrides back into the `.theme` with hot-reload; A/B compare, diff overlay, snapshot-diff.
- `theme build` → PVSC v2 `.scheme.bin` (+ diagnostic JSON + preview PNG); `validate` coverage check;
  `list`; `contact` sheet; `inspect` (map + params + pixmap extraction); `manifest`.
- Importers — Appearance `pxm#` (`--appearance-pxm` / `--all-appearance`), resource-fork schemes
  (`--kaleidoscope`, with `PICT`/`cicn`/`ppat` rasterization and author carry-through), and a
  named-reference scaffold (`--appearance`).
- On-target deploy rail — `theme resource` wraps a PVSC bundle as a reziigs `$C0DE` resource source;
  `test_theme_deploy.py` round-trips it through `reziigs` → `diskiigs add-forked` → extract.
- Schematic preview (`PlaceholderRenderer`) so the theme→pixels pipeline is demonstrable with no
  native dependency.

**Planned / provided out of tree:**
- **Pixel-identical WYSIWYG preview** — activates automatically once a host build of the chrome
  renderer (`libchrome`) is dropped beside `renderer.py`. The engine is maintained outside this tree.
- **Fully lossless import** — expanding `roles.json` toward the complete HI vocabulary and carrying
  every non-role source piece through the container; the mapping ledger and remaining loss items are
  tracked in `THEME_MAPPING_OVERLAY.md`.
- **The GS/OS-side scheme loader** — the on-target producer that applies a resident scheme; it is
  GS/OS/65816 work outside this tool.
