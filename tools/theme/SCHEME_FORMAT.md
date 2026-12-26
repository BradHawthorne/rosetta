# `.scheme` — the PVSC container format (v2)

> **Locked spec — PVSC v2.** Ported themes/schemes ship as a **resource-fork analog**: one
> file = a small **resource map** over **data blobs**, each addressed by **type + id**, and the
> runtime **faults entries in by handle on demand** (the 1980s/90s Apple Resource-Manager
> model). The source art — classic-Mac scheme resource forks (`cicn`/`PICT`/`ppat`) and the
> Appearance Manager `'thme'` — is already in this shape, so porting = **preserve the (type,id)
> addressing, transcode only the pixels** + add role + 9-slice.
>
> This is the **audit / porting target**: every scheme's resources map onto the resources + role
> vocabulary below. `scheme_format.py` is the single source of truth for the byte layout; the
> on-target reader mirrors it.

## Container (little-endian throughout)

```
Header (16 B)
  0   char[4]  magic     "PVSC"
  4   u16      version   2
  6   u16      flags     0
  8   u32      mapOffset byte offset to the resource map
  12  u16      mapCount  number of map entries
  14  u16      reserved  0

Resource map  @mapOffset,  mapCount × 16 B
  0   char[4]  type      e.g. 'parm','pxm ','idnm'
  4   u16      id        role id (for 'pxm ') / resource id
  6   u16      flags
  8   u32      offset    data offset from file start
  12  u32      length    data byte length

Data blobs (any order; referenced by the map)
```

The old v1 `.scheme.bin` (a fixed 133-B `PVSC`/colors/metrics/fonts/id layout — *not* a resource
map) is **deprecated / superseded** by this container; `scheme_format.read_scheme` parses **only
PVSC v2** (v1 is not read — its colors/metrics/fonts now live in the `'parm'` resource). Unknown
4CC types are skipped gracefully, so new resource types are additive and back-compatible (the
version stays `2`).

## Resource types

### `'parm'` (id 0) — the parametric block (colors/metrics/fonts)
```
  u32 colors[20]    0x00RRGGBB, canonical set-colors order
  s16 metrics[15]   canonical metrics order
  u16 fontHandle[3] title/label/value (0 = default)
```

### `'pxm '` (id = widget role) — a bitmap widget-art pixmap
```
  u16 w, u16 h
  u8  fmt           0 = RGBA8888 (default; lossless + alpha for masks). 1=RGB565, 2=indexed (reserved/future)
  u8  il, it, ir, ib   9-slice corner insets (0 = no slice)
  u8  reserved
  <pixels>          fmt 0: w*h*4 bytes RGBA, row-major, top-left origin
```
The runtime registers each `'pxm '` by its `id` (role) and draws it through the 9-slice
compositor. The original pixels are transcoded to the target colour depth at load; geometry is
preserved; only the 9-slice insets + role are added.

### `'idnm'` (id 0) — diagnostic id/name string (Pascal-style: u8 len + Mac-Roman bytes), optional

## Widget-role vocabulary (`'pxm '` id = role id)
The unified Appearance widget map — **195 roles** in `catalog/roles.json`
(`{id, slug, name, group, ks_cicn}`) across **13 groups**: Windows, Menus, Buttons,
Tabs/Headers/Placards, Slider Tracks & Progress Bars, Colors & Patterns, plus the fine-grained
part groups **Window Parts, Scrollbar Parts, Progress Parts, Slider Parts, Tab Parts, Default
Ring**, and **Controls**. The base widget vocabulary is adopted from the classic
Appearance/scheme slots (`STR#128`/`NUM#128` — these theme the Appearance Manager, so the slots
== the Appearance widget set); the catalog has since been expanded to name every fine-grained
part a future app might draw. **GS/OS renders the subset its widgets use today; the rest are
carried for future GS/OS apps — no pieces dropped.**

`scheme_format` exposes `ROLES` (slug→id), `ROLE_NAMES` / `ROLE_TITLE` / `ROLE_GROUP`, and
`KS_CICN_TO_ROLE` (a classic-Mac `cicn` id → role crosswalk — **128 of the 195 roles** carry a
`ks_cicn`) so the resource-fork importer (`ksimport`) maps each imported art piece to its role
automatically.

## Authoring (`.theme [assets]`)
Roles are authored by name; `theme build` resolves name→id and PNG→`'pxm '`:
```toml
[assets]
closeBox           = { src = "myscheme_assets/cicn_-14315.png", slice = [3,3,3,3] }
scrollArrowUp      = { src = "myscheme_assets/scrollArrowUp.png" }
titleRepeatingArea = { src = "myscheme_assets/cicn_-14334.png", slice = [0,2,0,2] }
```
A bare `role = "file.png"` (current form) still works (no slice = `[0,0,0,0]`).

## Pipeline
`.theme` (TOML + PNG refs) → **`theme build`** → `<id>.scheme.bin` (the PVSC v2 binary:
`'parm'` + `'pxm '`…), emitted alongside `<id>.scheme.json` (diagnostic bundle) and
`<id>.preview.png`. At load the reader faults resources by `(type,id)`, applies `'parm'`, and
binds each `'pxm '` to its widget role.

```
.theme (TOML + PNG)                                    ← authoring
   │  theme build
   ▼
<id>.scheme.bin   (+ <id>.scheme.json diag, <id>.preview.png)
   │  PVSC v2:  'parm' + 'pxm '…
   │  theme resource → reziigs → diskiigs add-forked   ← deploy ($C0DE rCustomScheme)
   ▼
GS/OS LoadResource ─► reader faults (type,id) ─► apply 'parm' + bind 'pxm ' to roles
```

To deploy on stock GS/OS, wrap the bundle as a GS/OS resource (type **`$C0DE`**, `rCustomScheme`)
with **`theme resource`** → **`reziigs`** → **`diskiigs add-forked`**; GS/OS then `LoadResource`s
and applies it. Inspect any bundle with **`theme inspect <file.scheme.bin>`** — it prints the
resource map + decoded params and extracts every `'pxm '` to PNG.
