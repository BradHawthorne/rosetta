# romiigs Troubleshooting Guide

This guide covers common issues and solutions when using **romiigs**, the PySide6 GUI
for Apple IIGS ROM archaeology, editing, and validation. romiigs is one application in
the Rosetta toolchain.

## Entry points

romiigs is designed to be **run from source** (editable install or `python run.py`), not
as a self-contained wheel — the reference/documentation corpus that feeds the Docs tab and
the AI annotator lives at the Rosetta **repo root** under `docs/`, not inside the package.

| Surface | Invocation | Notes |
|---------|-----------|-------|
| GUI | `python run.py [rom_file]` or the `romiigs` console script | Optional positional ROM to open; `--debug`, `--no-log-file` flags |
| Unified CLI | `romiigs-cli <subcommand>` (or `python -m romiigs.cli …`) | Subcommands: `info`, `peek`, `slice`, `compare`, `signatures`, `deploy` |

There is **no** `python -m romiigs` top-level module entry and **no** `rosetta pkg` command;
use `python run.py` (GUI) or `romiigs-cli` (CLI).

## Table of Contents

1. [Installation & Launch Issues](#installation--launch-issues)
2. [ROM Loading Issues](#rom-loading-issues)
3. [Reference Corpus & Docs Tab Issues](#reference-corpus--docs-tab-issues)
4. [Disassembly & Region Issues](#disassembly--region-issues)
5. [AI Annotation Issues](#ai-annotation-issues)
6. [UI / Display Issues](#ui--display-issues)
7. [Export & Deploy Issues](#export--deploy-issues)
8. [Performance Issues](#performance-issues)

---

## Installation & Launch Issues

### Python Version Mismatch

**Symptom**: Installation fails or the application won't start.

**Error message**:
```
ERROR: This project requires Python >=3.10
```

**Solution**:
1. Check your Python version:
   ```bash
   python --version
   ```
2. Install Python 3.10 or later from https://python.org (3.10–3.12 are the tested targets).
3. Use `pyenv` or a virtual environment to isolate the interpreter.

### PySide6 Installation Fails

**Symptom**: The Qt/GUI dependency (`PySide6>=6.6.0`, plus `PySide6-Addons`) does not install.

**Error message**:
```
ERROR: Could not build wheels for PySide6
```

romiigs is installed **from source** as an editable package. From the Rosetta repo root:

**Windows**:
```bash
python -m pip install --upgrade pip wheel setuptools
pip install -e apps/romiigs[all]
```

**macOS** (system Qt/Python prerequisites):
```bash
brew install python@3.11 qt@6
pip install -e apps/romiigs[all]
```

**Linux (Ubuntu/Debian)** (Qt platform libraries):
```bash
sudo apt install python3-dev libxcb-cursor0 libxkbcommon-x11-0
pip install -e apps/romiigs[all]
```

### Optional Dependency Groups

romiigs declares three extras in `pyproject.toml`:

| Extra | Command | Provides |
|-------|---------|----------|
| `ai` | `pip install -e apps/romiigs[ai]` | `ollama>=0.4.0` for AI-assisted annotation |
| `dev` | `pip install -e apps/romiigs[dev]` | `pytest`, `pytest-qt`, `black`, `ruff` |
| `all` | `pip install -e apps/romiigs[all]` | `dev` + `ai` (everything for the test suite) |

> The 65816 disassembler in `core/disasm.py` is **pure Python** (its own opcode/addressing
> tables). There is deliberately no `capstone` dependency or `[disasm]` extra.

### Running the App

```bash
cd apps/romiigs
python run.py                 # launch the GUI
python run.py myrom.bin       # launch and open a ROM
python run.py --debug         # verbose console logging
```

---

## ROM Loading Issues

### "Invalid ROM file" Error

**Symptom**: A ROM file won't load.

**Possible causes**:
1. The file is not a raw Apple IIGS ROM dump (e.g. it's a disk image).
2. The file has an unexpected size.
3. The file is corrupted or truncated.

**Diagnostic steps**:
1. Check the file size:
   ```bash
   ls -la myrom.bin
   ```
   Recognized sizes: **128 KB** (ROM 00/01), **256 KB** (ROM 03/04, ROM5), **512 KB** and
   **1 MB** (ROM5 Extended / ROM5 Max, bank-switched).

2. Inspect the header quickly from the CLI:
   ```bash
   romiigs-cli info myrom.bin
   ```

**Solutions**:
- Ensure the ROM is a raw binary dump, not a disk image.
- Re-dump from hardware if the size is wrong.
- If the image is compressed, extract it first.

### ROM Type Not Detected ("Custom" / "Unknown")

**Symptom**: The ROM loads but is labeled `CUSTOM` or an unrecognized name.

**How romiigs classifies a ROM** (`core/rom_file.py::_detect_type`, in order):

```
                 ┌─────────────────────────────────────────────┐
 load bytes ───► │ 1. MD5 prefix (first 16 hex) in KNOWN_ROMS? │──► exact name + type
                 └───────────────────┬─────────────────────────┘
                                     │ no
                 ┌───────────────────▼─────────────────────────┐
                 │ 2. ROM5 packed signature present?           │──► ROM5 / Lite / Ext / Max
                 └───────────────────┬─────────────────────────┘     (by size)
                                     │ no
                 ┌───────────────────▼─────────────────────────┐
                 │ 3. size == 256 KB → MD5 of bank $FF:         │
                 │      c75b0c6934d7 → ROM 04 (serial-entry     │
                 │        opcode @ $30000: $5C JML = 1993       │
                 │        source; $4C JMP = Prototype 12/1991)  │
                 │      e39b6fb81cc9 → ROM 03                    │
                 │      else          → CUSTOM 256 KB            │
                 │    size == 128 KB → ROM 01                    │
                 │    else            → CUSTOM (size KB)         │
                 └─────────────────────────────────────────────┘
```

Detection therefore keys off the file's MD5, its size, and a bank-`$FF` fingerprint — **not**
a single "version byte." A `CUSTOM` label simply means the fingerprint isn't in the shipped
catalog (`resources/rom_definitions/*.json`); the ROM still loads and disassembles.

**This is normal for**: patched ROMs, homebrew images, ROM5 builds you generated, and
prototype dumps not yet in the catalog.

### Checksum Mismatch

**Symptom**: A warning that the ROM differs from known versions.

**Meaning**: romiigs computes an MD5 over the image and reports its **first 16 hex digits**
(per-bank fingerprints use the first 12). If that prefix isn't a known value, the ROM is
patched, a prototype, or a custom build.

**Diagnostic** — read romiigs's own checksum, then compare against a full MD5 if you want:
```bash
romiigs-cli info myrom.bin      # prints "Checksum: <first 16 hex of MD5>"
md5sum myrom.bin                # full 32-hex MD5 (first 16 should match)
```

A mismatch is only a *problem* if the ROM was supposed to be an unmodified original — in
that case suspect a bad dump or truncation.

---

## Reference Corpus & Docs Tab Issues

### Docs Tab Empty / AI Annotations Lack Context

**Symptom**: The **Documentation** tab (View → Show Documentation, `F1`) is blank, or AI
annotations come back with no toolbox/hardware context.

**Root cause (now fixed)**: romiigs loads its reference corpus — `docs/api/toolbox`,
`docs/api/gsos`, `docs/rom`, and `docs/hardware` — from the **Rosetta repo root**, not from
inside the package. The old resolver counted `Path(__file__).parents[N]` with a fixed N,
which is off-by-one for some callers and off-by-two for others because the package is
double-nested (`apps/romiigs/src/romiigs/`). That miscount made the entire corpus load empty.

**The fix** (`core/paths.py`): a **marker-based, CWD-independent** repo-root resolver.
`find_repo_root()` walks *upward* from the module's own location until it finds the directory
containing the `docs/api/toolbox` marker; `find_docs_base()` and `find_toolbox_docs()` build
on it:

```
  core/paths.py                     src/romiigs/core/paths.py   (start = __file__)
  find_repo_root(start) ──► walk UP ──► …/src ──► …/romiigs ──► …/apps ──► <repo root>
                                                                            │
                          the first ancestor containing  docs/api/toolbox ─┘
                                                                            │
  find_docs_base()      = <repo root>/docs                                  │
  find_toolbox_docs()   = <repo root>/docs/api/toolbox  ◄────────────────── marker
```

**What to check if the tab is still empty**:
1. Run romiigs from **within the Rosetta tree** so an ancestor directory contains
   `docs/api/toolbox` (the canonical launch is `cd apps/romiigs; python run.py`).
2. Confirm `docs/api/toolbox`, `docs/api/gsos`, `docs/rom`, and `docs/hardware` exist at the
   repo root. romiigs consumes **only `*.md`** files from these trees at runtime.
3. An installed wheel is intentionally **not** self-contained for the corpus — the docs are
   not relocated into the package. Prefer an editable install / `python run.py`.

---

## Disassembly & Region Issues

### Incorrect Disassembly (Wrong Opcodes)

**Symptom**: The disassembly shows unusual or impossible instructions.

**Possible causes**:
1. A data region is being disassembled as code.
2. The M/X processor flags are wrong for that stretch (operand-size mismatch).
3. A bank boundary isn't tracked.

**Solutions**:

**Mark the range as data** — in the **Disassembly** view, right-click the selection →
**Mark As…** and pick a data type; in the **Hex** view the same submenu is
**Mark Selection As…**. These context menus expose only a **subset** of the 19
`RegionType` values — **9** entries in the Disassembly view's *Mark As…* and **11** in the
Hex view's *Mark Selection As…* (the Hex menu additionally offers **Pointer Table** and
**Structure**). The complete enum, and how each type renders on export, is:

| Region type | Rendered as |
|-------------|-------------|
| `DATA_BYTE` | `DC.B $xx,$xx,…` |
| `DATA_WORD` | `DC.W $xxxx,…` |
| `DATA_LONG` | `DC.L $xxxxxx,…` (24-bit) |
| `DATA_DWORD` | `DC.B $xx,$xx,…` — no 32-bit `DC.L` emitter yet; falls back to raw bytes |
| `STRING_ASCII` / `STRING_PASCAL` / `STRING_C` / `STRING_HIGH` | `DC.S "text"` |
| `TABLE_JUMP` / `TABLE_DISPATCH` / `TABLE_DATA` | jump / dispatch / data tables |
| `POINTER` / `POINTER_TABLE` | `DC.L label1,label2,…` |
| `VECTOR`, `FILL`, `HEADER`, `STRUCTURE`, `CODE`, `UNKNOWN` | classified accordingly |

**Re-run auto-classification** after marking: **Tools → Detect Regions** (`Ctrl+R`) runs the
six heuristic detectors (Vector, Fill, String, Code, Table, Pointer) and reclassifies the
image; **Clear Classification** on a range resets it.

**Seed CODE regions and symbols from a listing** — **Tools → Load Listing File…** imports a
`.lst` file, marking listed ranges as code and importing labels.

### Data Displayed as Code

**Symptom**: Tables, strings, or binary data appear as nonsense instructions.

**Solution**: Right-click the range → **Mark As…** (Disassembly view) / **Mark Selection
As…** (Hex view) and choose the matching data type from the table above, or run
**Tools → Detect Regions** (`Ctrl+R`) to let the detectors classify it.

### Missing Labels / Symbols

**Symptom**: Branches and calls show numeric addresses instead of names.

**Solutions**:
1. **Load a listing file** — **Tools → Load Listing File…** imports symbols from a `.lst`.
2. **Load a saved region map** — **Tools → Load Region Map** (regions persist per ROM
   checksum; save with **Save Region Map**).
3. **Set a label manually** — right-click an address in the Disassembly view → **Set Label…**.
4. **Load a matching ROM definition** — shipped definitions in
   `resources/rom_definitions/*.json` are matched automatically on load and supply component
   names, entry points, and vectors for known ROMs.

### Branch Target Outside Bank

**Symptom**: A `JMP`/`JSR` appears to reference an address in a different 64 KB bank.

**Meaning**: 16-bit `JSR $xxxx` / `JMP $xxxx` can only reach within the current bank; long
`JSL $xxxxxx` / `JML $xxxxxx` reach any bank. If a *short* form seems to cross a bank, the
bytes are probably data misread as code — mark the region as data and re-disassemble.

---

## AI Annotation Issues

AI annotation is an **opt-in Ollama** integration (install the `ai` extra:
`pip install -e apps/romiigs[ai]`). Configure it via **Tools → AI Annotation → Configure
Ollama…**; the dialog's fields are **Host**, **Model**, and (for cloud) **API key**.

### "Connection Refused" (local Ollama)

**Symptom**: Annotation fails immediately against a local server.

**Error**: `Connection refused at http://localhost:11434` (the default Host).

**Solutions**:
1. Start the Ollama server:
   ```bash
   ollama serve
   ```
2. Verify it responds:
   ```bash
   curl http://localhost:11434/api/tags
   ```
3. Confirm the **Host** field matches your server (local `http://localhost:11434`, or the
   Ollama cloud endpoint for `:cloud` models).

### "Model Not Found"

**Symptom**: Ollama connects but can't run inference because the configured model is absent.

**Solution** — the model in the **Configure Ollama** dialog must be available on the server
(the field defaults to `gemini-3-flash-preview:cloud`):
- **Local model** — pull it, then set the same name in the dialog:
  ```bash
  ollama pull <your-local-model>
  ollama list
  ```
- **`:cloud` model** — ensure you are signed in to Ollama cloud and have supplied an API key
  in the dialog; cloud models run remotely and are not pulled locally.

### Out of Memory During Inference

**Symptom**: A local annotation run crashes with an out-of-memory error.

**Solutions**:
1. Use a smaller / quantized local model (e.g. a `q4_k_m` build) and set its name in the
   Configure dialog.
2. Annotate a **selection** or a single **component** instead of the full ROM.
3. Close other GPU-intensive applications, or switch to a `:cloud` model.

### Poor Annotation Quality

**Symptom**: Comments are generic or incorrect.

**Solutions**:
1. Ensure the **reference corpus loads** (see *Reference Corpus & Docs Tab Issues*) — the
   annotator injects toolbox/hardware context from `docs/`.
2. Classify data regions first (**Tools → Detect Regions**) so code chunks aren't polluted
   by tables/strings.
3. Load a listing file to supply symbols the model can reference.
4. Annotate at a useful granularity — **Annotate Component…** or **Annotate Selection…**
   (chunking respects `RTS`/`RTL`/`RTI` boundaries) gives the model coherent functions.
5. Use the accept/edit/reject review workflow to discard weak comments.

### Annotations Not Persisted

**Symptom**: AI annotations seem to disappear after a restart.

**Cause / behavior**: Annotations are stored **per ROM checksum** under
`~/.romiigs/ai_annotations/{md5_hex}.json` (session checkpoints under
`ai_annotations/checkpoints/`, per-bank cache under `ai_annotations/banks/`).

**Solution**: Reload them with **Tools → AI Annotation → Load Saved AI Annotations**, and
inspect the cache via **View Bank Cache Info…**. If they truly vanished, confirm you're
opening the *same* ROM image (a different checksum keys a different annotation file).

---

## UI / Display Issues

### Blank / Black Window

**Symptom**: The application opens but the content area is blank.

**Windows** (OpenGL/backend issues):
```bash
set QT_QUICK_BACKEND=software
python run.py
```

**Linux** (Wayland issues) — force the X11 platform plugin:
```bash
QT_QPA_PLATFORM=xcb python run.py
```

**macOS** (Retina scaling): check System Settings → Displays → Resolution.

### Fonts Too Small / Large

**Symptom**: Text is hard to read.

romiigs has no in-app font-size preference; scaling is controlled by Qt's high-DPI
environment variables:
```bash
export QT_SCALE_FACTOR=1.5     # or QT_SCALE_FACTOR=0.85 to shrink
python run.py
```
On Windows/macOS, the system display-scaling setting also applies (romiigs enables
high-DPI pass-through). Switch the color scheme with **View → Theme → Light/Dark** (or
**Toggle Theme**, `Ctrl+T`).

### View Not Updating After Navigation

**Symptom**: The Hex or Disassembly panel doesn't seem to follow your navigation.

**Solution**:
1. Jump explicitly with **View → Go to Address…** (`Ctrl+G`).
2. Switch panels: **Show Hex View** (`Ctrl+2`), **Show Disassembly View** (`Ctrl+3`) — the
   center tabs share the current address.
3. Toggle **Region Overlay** (`Ctrl+Shift+R`) if classification coloring looks stale after a
   **Detect Regions** run.

### Slow Scrolling in Large Views

**Symptom**: The Disassembly view lags while scrolling a large ROM.

**Solutions**:
1. The Hex view uses virtual scrolling and the Disassembly view renders on demand; narrowing
   with **Go to Address…** (`Ctrl+G`) is faster than dragging through the whole image.
2. Collapse side panels you aren't using: **Toggle Left/Center/Right Panel**
   (`Ctrl+[`, `Ctrl+]`, `Ctrl+\`).

---

## Export & Deploy Issues

### Exported Disassembly Looks Wrong

**Symptom**: `Export Disassembly…` (`Ctrl+E`) emits data as code (or vice versa).

**Cause**: Export renders whatever the current region classification says. Fix the
classification first (**Detect Regions** / **Mark As…**), then re-export the `.asm`.

### Patch (IPS/BPS) Export

**Symptom**: A ROM-difference patch is unexpectedly large, or you're unsure which format to
pick.

romiigs exports diffs from **Tools → Compare ROMs…** → **Export Patch…**, offering:
- **BPS** (recommended) — supports files >16 MB, CRC32 integrity, variable-length offsets.
- **IPS** (legacy) — classic format, 24-bit offsets (16 MB maximum); raises an error if an
  offset exceeds that limit.

Choose **BPS** for large or non-contiguous changes, and verify only the intended regions
differ before exporting.

### EPROM / OpenROM-GS Deploy Export

**Symptom**: You need per-chip flash binaries for a physical board, and your EPROM
programmer rejects the output.

romiigs does **not** emit Intel-HEX. It produces **raw per-chip flash binaries** for the
OpenROM-GS / EPROM path — from the GUI's deploy panel, or from the CLI:
```bash
romiigs-cli deploy myrom.bin      # split into per-chip flash images with deploy asserts
```
Gaps are filled with `$FF` (erased-EPROM value). If a programmer rejects a file, confirm the
chip size/organization matches the split and load the raw binary (not a hex record) into the
programmer.

### "Permission Denied" on Export

**Solutions**:
1. Choose a different output directory.
2. Make sure the target file isn't open in another application.
3. On Windows, check that OneDrive or antivirus isn't blocking the write.

---

## Performance Issues

### Slow ROM Loading

**Symptom**: A ROM takes a long time to open.

**Causes and solutions**:
1. **Full analysis on load** — region auto-detection runs the six detectors over the whole
   image; on a slow disk, move the ROM to a local SSD and exclude it from antivirus scanning.
2. **Disk I/O** — network/removable media is slow; copy locally first.

### High Memory Usage

**Symptom**: The application uses a lot of RAM.

**Solutions**:
1. Collapse unused panels (`Ctrl+[`, `Ctrl+]`, `Ctrl+\`).
2. Work on a component or selection rather than keeping every view populated.

### Slow AI Annotation

**Symptom**: Annotating a full ROM takes a long time.

**Expected magnitudes** (hardware-dependent, order-of-magnitude only):

| Scope | Local GPU | Ollama cloud |
|-------|-----------|--------------|
| Selection (a few functions) | tens of seconds | seconds |
| Component | a few minutes | under a minute |
| Full ROM | hours | tens of minutes |

**Solutions**:
1. Use a `:cloud` model for large jobs.
2. Annotate by component or selection instead of the whole image at once.
3. Use a more capable GPU for local inference.

---

## Getting Help

### Log Files

romiigs writes logs to a single per-user location on **all** platforms:
```
~/.romiigs/logs/romiigs.log
```
Run with `python run.py --debug` for verbose console + file logging. Include the relevant
log excerpt when reporting an issue.

### Reporting Bugs

Report issues on the Rosetta repository:
`https://github.com/BradHawthorne/rosetta` (Issues).

Include:
1. The romiigs / Rosetta version and how you launched it (`python run.py`, `romiigs-cli`, …).
2. Operating system and version.
3. Steps to reproduce.
4. The error message or a log excerpt.
5. The ROM type, if applicable (please describe it — do **not** attach copyrighted ROM files).

### Community Resources

- [Apple IIGS Wiki](https://wiki.apple2.org/index.php/Apple_IIGS)
- [comp.sys.apple2](https://groups.google.com/g/comp.sys.apple2)

---

## Quick Reference

### Keyboard Shortcuts (verified against `ui/main_window.py`)

| Shortcut | Action | Menu |
|----------|--------|------|
| `Ctrl+O` | Open ROM | File |
| `Ctrl+S` / `Ctrl+Shift+S` | Save / Save As | File |
| `Ctrl+E` | Export Disassembly | File |
| `Ctrl+G` | Go to Address | View |
| `Ctrl+T` | Toggle Theme | View |
| `Ctrl+1…9` | Memory Map / Hex / Disasm / Source / Info / Pipeline / Call Graph / Source Correlation / AI panels | View |
| `F1` | Show Documentation | View |
| `Ctrl+[` `Ctrl+]` `Ctrl+\` | Toggle Left / Center / Right panel | View |
| `Ctrl+Shift+R` | Toggle Region Overlay | View |
| `Ctrl+R` | Detect Regions | Tools |
| `Ctrl+Shift+A` | AI Annotate Selection | Tools → AI Annotation |
| `Ctrl+B` | Build | Build |
| `Ctrl+0` | Show ROM5 Packer Panel | ROM5 |

### On-Disk Locations

romiigs keeps all per-user state under a single `~/.romiigs/` tree on every platform:

| Item | Path |
|------|------|
| AI annotations | `~/.romiigs/ai_annotations/{md5_hex}.json` (+ `checkpoints/`, `banks/`) |
| AI feedback | `~/.romiigs/ai_feedback/` |
| Bookmarks | `~/.romiigs/bookmarks/` |
| OpenROM-GS output | `~/.romiigs/openrom-gs/` |
| Logs | `~/.romiigs/logs/romiigs.log` |

Shipped reference/definition data travels with the source tree, not the home directory:
ROM definitions in `apps/romiigs/resources/rom_definitions/*.json`, and the documentation
corpus at the **repo root** under `docs/` (`docs/api/toolbox`, `docs/api/gsos`, `docs/rom`,
`docs/hardware`).
