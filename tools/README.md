# Rosetta Developer & Archaeology Tools

Auxiliary Python and editor tooling that rides alongside the compiled Rosetta
toolchain (`apps/`: `asmiigs`, `linkiigs`, `cciigs`, `reziigs`, `deasmiigs`, …).
Four groups:

| group | entry points | purpose |
|---|---|---|
| **Codegen & verification** | `gen_tbox.py`, `verify_sigdb.py` | generate C toolbox headers from, and integrity-check, the signature database |
| **Editor integration** | `vscode-rosetta/` | VS Code language support for Rosetta / MPW 65816 assembly |
| **Theme tooling** | `theme/` | author & preview GS/OS Appearance-Manager color schemes |
| **Title archaeology** | `u3_*.py`, `mh_tools.py`, `cidar_annotate.py` | per-title game-data viewers/editors + the CIDAR annotation batch editor |

The archaeology and codegen scripts require **Python 3.10+** with **no external
dependencies**. The theme tool needs **Pillow** for any command that rasterizes —
`build`, `contact`, and `inspect` (all go through the renderer) as well as the
`preview` GUI; only the non-rendering theme commands (`validate`, `list`,
`manifest`, `resource`) run without it. Tkinter (for the `preview` GUI) ships with
CPython. The archaeology tools operate on ProDOS files whose names carry the usual
`FILE#TTAAAA` type/aux suffix.

---

## Codegen & verification

### gen_tbox.py — data-driven toolbox prototypes

Generates `apps/cciigs/include/iigs/tbox.h` from the signature database
`data/sigdb.tsv`: one C prototype per toolbox call, typed by its ABI kind, so the
proto set is **data-driven** rather than hand-maintained. The output is
byte-deterministic (sorted by call number, de-duplicated by name) so a regenerate
diff is reviewable, and it is **additive** — a complete fall-back proto set that
sits alongside the curated per-toolset headers (`quickdraw.h`, `control.h`, …). The
ABI kind of each call (`VOID` / `W2` / `BOOL2` / `L4` / `PTR4` / `REC4`) selects the
pushed width, which is all the front end needs to lower a call to the toolglue frame
(`LDX #callnum` / `JSL $E10000`).

```
data/sigdb.tsv            1,331 rows  (1,275 TOOL + 56 GS/OS class-1; 38 toolsets)
      |
      v   gen_tbox.py     de-dup by name, sort by call number
apps/cciigs/include/iigs/tbox.h        1,275 prototypes  (GENERATED — DO NOT EDIT)
```

```bash
python tools/gen_tbox.py                        # defaults: data/sigdb.tsv -> apps/cciigs/include/iigs/tbox.h
python tools/gen_tbox.py data/sigdb.tsv out.h   # explicit source and target
```

### verify_sigdb.py — signature-DB integrity check

Read-only. Re-parses `data/sigdb.tsv` (no compile), reports counts, spot-checks a
handful of known call numbers, and runs the `GetNewID` authority proof. Exits
non-zero on any mismatch, so it doubles as a CI guard for the DB.

```bash
python tools/verify_sigdb.py
```

- **Counts (current tree):** 1,275 toolbox functions · 56 GS/OS class-1 calls · 38 distinct toolsets.
- **Toolbox spot-checks:** `NewWindow $090E`, `TaskMaster $1D0E`, `MMStartUp $0202`,
  `NewHandle $0902`, `DrawString $A504`, `NewControl $0910`, `PaintRect $5404`.
- **GS/OS spot-checks:** class-1 `CreateGS $2001`, `OpenGS $2010` (dispatcher `$E100A8`).
- **GetNewID authority proof:** authoritative `GetNewID $2003` ≠ the earlier
  mis-numbered `$1C03` bug, and ≠ `GetTick $2503` — the exact confusion that the
  fixed number resolves.

---

## VS Code extension (`vscode-rosetta/`)

Language support for Rosetta / MPW-ORCA-M-compatible **65816 assembly** (language id
`mpw-asm`):

- **Syntax highlighting** — TextMate grammar covering the 65816 mnemonics, the
  `ext32` (extended 32-bit ISA) extensions, and Rosetta-specific directives.
- **LSP integration** — an `vscode-languageclient` that launches `lspiigs` for
  diagnostics and code intelligence.
- **File extensions** — `.s`, `.asm`, `.i`, `.macros`.

Install by copying the folder into your VS Code extensions directory, running
`npm install`, and ensuring `lspiigs` is on `PATH` (or set `rosetta.lsp.serverPath`).
See [`vscode-rosetta/README.md`](vscode-rosetta/README.md) for the full setup.

---

## Theme tooling (`theme/`)

Author and preview **GS/OS Appearance-Manager color schemes**. A theme is
declarative `.theme` source (TOML, keyed to a widget-role catalog); `theme.py build`
compiles it to a compact `.scheme` bundle (plus a JSON diagnostic form), which
`reziigs` can wrap as a **`rCustomScheme` (`$C0DE`) resource** for storage in a GS/OS
resource fork. Six example themes ship under `theme/themes/` — `_base` plus
`platinum`, `flat-sys7`, `charcoal`, `aqua-appearance`, and `system-7-appearance` —
demonstrating `.theme` inheritance (thin child overrides on a shared base).

- **`theme.py`** — CLI: `validate` (coverage vs the widget catalog) · `build` ·
  `preview` · `import` · `list` · `manifest` · `resource` · `inspect` · `contact`.
- **`theme_preview.py`** — Tkinter GUI previewer with a live color / metric / font
  editor (A/B compare, diff overlay, snapshot-vs-current).
- **Importers** read classic Mac OS resource-fork color schemes and Appearance
  `pxm#` themes; provenance (`origin` / `author` / `source`) is carried through as
  **credit, not a license claim** — only Rosetta's own code is licensed.

See [`theme/README.md`](theme/README.md) and
[`theme/SCHEME_FORMAT.md`](theme/SCHEME_FORMAT.md) for the full CLI, the `.theme`
format, and the `.scheme` container spec.

---

## Title archaeology

Per-title tools for viewing and editing game data recovered from Apple II disk
images. Each operates directly on the ProDOS-fork-suffixed file.

### Ultima III: Exodus

#### `u3_roster.py` — character roster editor

View and edit the 20-slot character roster (`ROST` file, 64-byte records with
BCD-encoded fields).

```bash
python tools/u3_roster.py view   GAME/ROST#069500
python tools/u3_roster.py view   GAME/ROST#069500 --slot 0
python tools/u3_roster.py edit   GAME/ROST#069500 --slot 0 --str 99 --gold 9999
python tools/u3_roster.py create GAME/ROST#069500 --slot 0 --name "HERO" --race H --class F
python tools/u3_roster.py party  GAME/SOSA#061000 GAME/PRTY#0600e0
```

#### `u3_bestiary.py` — monster bestiary viewer/editor

Read `MON*` files (256 bytes each; columnar format, 16 monsters × 16 attributes per
encounter type).

```bash
python tools/u3_bestiary.py view GAME/
python tools/u3_bestiary.py view GAME/ --file MONA
python tools/u3_bestiary.py dump GAME/MONA#064f00
python tools/u3_bestiary.py edit GAME/MONA#064f00 --monster 0 --hp 50 --attack 30
```

#### `u3_map.py` — map viewer

Renders `MAP*` files as text-art maps. Supports the overworld (64×64, 4096 bytes) and
dungeons (16×16 per level, 2048 bytes = 8 levels).

```bash
python tools/u3_map.py view     GAME/MAPA#061000
python tools/u3_map.py view     GAME/MAPA#061000 --crop 10,10,30,30
python tools/u3_map.py view     GAME/MAPM#061000        # dungeon (8 levels)
python tools/u3_map.py overview GAME/ --preview          # all 20 maps + overworld preview
python tools/u3_map.py legend                            # tile-type reference
```

### Mystery House (On-Line Systems, 1980)

#### `mh_tools.py` — game-data tools

View and edit Mystery House game data: the condition/action rule tables (the puzzle
engine), message strings, room data, and the graphics-block directory.

```bash
# Condition/action rules that drive the game engine (global + room-specific tables)
python tools/mh_tools.py rules ADVENTURE#060800

# Game messages (room descriptions, items, dialog, death messages); $8D-delimited
python tools/mh_tools.py messages MESSAGES#040000

# Edit a message in-place (pads shorter text, warns on overflow)
python tools/mh_tools.py messages MESSAGES#040000 --edit 5 --text "NEW ROOM DESC" -o modified.bin

# Room table hex dump and action-dispatch table
python tools/mh_tools.py rooms ADVENTURE#060800

# The 100-entry graphics-block directory
python tools/mh_tools.py graphics "BLOCK DIRECTORY#064000"
```

### Cross-title

#### `cidar_annotate.py` — annotation batch editor

Batch operations on `deasmiigs` `.dproj` annotation files: statistics, bulk rename,
merge, export, and validation.

```bash
# Stats for a single file
python tools/cidar_annotate.py stats path/to/file.dproj

# Coverage report across a directory (recursive)
python tools/cidar_annotate.py stats archaeology/games/ --recursive

# Bulk rename annotations (with dry-run preview)
python tools/cidar_annotate.py rename file.dproj --find "sub_" --replace "fn_" --dry-run
python tools/cidar_annotate.py rename file.dproj --regex --find "routine_(\w+)" --replace "proc_\1"

# Merge multiple annotation files (later files override on address conflict)
python tools/cidar_annotate.py merge output.dproj input1.dproj input2.dproj

# Export to CSV or text
python tools/cidar_annotate.py export file.dproj --format csv -o annotations.csv

# Validate consistency (duplicate addresses/names, invalid addresses, empty names)
python tools/cidar_annotate.py validate file.dproj
```
