# romiigs Troubleshooting Guide

This guide covers common issues and solutions when using **romiigs**, the Apple IIGS
ROM Explorer. romiigs is the GUI ROM-archaeology tool that ships as part of the
Project Rosetta toolchain; it is a PySide6 (Qt 6) desktop application, version
`2.0.0`, requiring **Python 3.10–3.12**.

Related guides in this directory:

- [`AI_SETUP_GUIDE.md`](AI_SETUP_GUIDE.md) — installing and configuring the Ollama-backed
  AI annotation feature (supported models, hardware requirements, config dialog).
- [`UI_DESIGN.md`](UI_DESIGN.md) — panel layout and view reference.
- [`PLUGIN_DEVELOPER_GUIDE.md`](PLUGIN_DEVELOPER_GUIDE.md) — extending romiigs (region
  detectors and the BPS/IPS patch-format utilities).

## Table of Contents

1. [Installation Issues](#installation-issues)
2. [Launching romiigs](#launching-romiigs)
3. [ROM Loading Issues](#rom-loading-issues)
4. [Disassembly & Region Issues](#disassembly--region-issues)
5. [AI Annotation Issues](#ai-annotation-issues)
6. [UI/Display Issues](#uidisplay-issues)
7. [Export & Patch Issues](#export--patch-issues)
8. [Performance Issues](#performance-issues)
9. [Getting Help](#getting-help)
10. [Quick Reference](#quick-reference)

---

## Installation Issues

romiigs is installed from the toolchain source tree (it is not published to PyPI). Run
these commands from the repository root, ideally inside a virtual environment.

### Python Version Mismatch

**Symptom**: Installation fails or the application won't start.

**Error message**:
```
ERROR: Package 'romiigs' requires a different Python: 3.9.x not in '>=3.10'
```

**Solution**:
1. Check your Python version:
   ```bash
   python --version
   ```
2. Install Python 3.10, 3.11, or 3.12 from https://python.org (these are the
   `requires-python` / classifier-tested versions).
3. Use `pyenv` or a virtual environment to isolate the interpreter.

### PySide6 Installation Fails

**Symptom**: The Qt/GUI dependency (`PySide6>=6.6.0`) doesn't build or install.

**Error message**:
```
ERROR: Could not build wheels for PySide6
```

**Solutions** — install the platform system libraries first, then the package:

**Windows**:
```bash
pip install --upgrade pip wheel setuptools
pip install -e apps/romiigs
```

**macOS**:
```bash
brew install python@3.11 qt@6
pip install -e apps/romiigs
```

**Linux (Ubuntu/Debian)**:
```bash
sudo apt install python3-dev libxcb-cursor0 libxkbcommon-x11-0
pip install -e apps/romiigs
```

### Missing Optional Features

**Symptom**: AI annotation isn't available.

**Cause**: romiigs declares optional dependency groups; the base install omits them.

**Solution**: Install the extras you need (from the repository root):
```bash
# Ollama client for AI annotation
pip install -e "apps/romiigs[ai]"

# Everything (dev tools + ai) — this is what CI/ctest uses
pip install -e "apps/romiigs[all]"
```

The declared extras are `dev` (pytest/black/ruff), `ai` (`ollama>=0.4.0`), and
`all` (= `dev,ai`). Disassembly needs no extra: the 65816 disassembler is
pure-Python and always available (there is no capstone dependency).

---

## Launching romiigs

The package installs several console entry points (defined in `pyproject.toml`):

| Command | Purpose |
|---------|---------|
| `romiigs [rom_file]` | Launch the GUI (optionally opening a ROM on startup) |
| `romiigs-gui` | Same GUI entry point (registered as a `gui-scripts` alias) |
| `romiigs-cli` | Headless command-line front end |
| `romiigs-signatures <bank_ff.bin>` | Verify known ROM signatures in a Bank `$FF` image |
| `romiigs-slice` / `romiigs-compare` | Slice a ROM into banks / diff two ROM images |

For a source checkout you can also run the launcher directly:
```bash
python apps/romiigs/run.py [rom_file]
```

**Startup flags** (from `romiigs.app`):
- `--debug` — enable DEBUG-level console logging.
- `--no-log-file` — disable file logging for this run.

> Note: there is no package `__main__`, so `python -m romiigs` will not work. Use the
> `romiigs` console script or `run.py`. The CLI is reachable as `python -m romiigs.cli`.

---

## ROM Loading Issues

### "Failed to load ROM" Error

**Symptom**: A ROM file won't load. romiigs shows an **Error** dialog reading
`Failed to load ROM:` followed by the underlying exception.

**Possible causes**:
1. File is not a raw Apple IIGS ROM dump (e.g. it's a disk image or archive).
2. File is truncated below one 64 KB bank.
3. File is corrupted.

**Diagnostic steps**:
1. Check the file size:
   ```bash
   ls -la myrom.bin
   ```
   Standard IIGS ROMs are **128 KB** (ROM 00/01) or **256 KB** (ROM 3). ROM5-packed
   images can be **128 KB** (ROM5 Lite), **256 KB**, **512 KB**, or **1 MB**.

2. Inspect the first bytes:
   ```bash
   xxd -l 16 myrom.bin
   ```

**Solutions**:
- Ensure the ROM is a **raw binary dump**, not a disk image or compressed archive.
- If it's compressed, extract it first.
- Re-dump from hardware if corruption is suspected.

### ROM Type Shows "Custom" / Not Recognized

**Symptom**: The ROM loads but is reported as a `Custom` ROM instead of a named type.

**How detection actually works** — romiigs does **not** read a single version byte.
`RomFile._detect_type()` runs this pipeline:

```
        Open ROM
           │
   ┌───────▼──────────────────────────────────────────────┐
   │ 1. MD5(entire ROM)[:16]  in KNOWN_ROMS table?         │──yes──► named ROM (00/01/03, …)
   └───────┬──────────────────────────────────────────────┘
           │ no
   ┌───────▼──────────────────────────────────────────────┐
   │ 2. ROM5 packed signature at offset 0?                 │──yes──► ROM5 / ROM5 Lite /
   │    (bytes "; ROM5 Tool Dispatcher")                   │         Extended / Max
   └───────┬──────────────────────────────────────────────┘         (by size below)
           │ no
   ┌───────▼──────────────────────────────────────────────┐
   │ 3. Size fallback:                                     │
   │      128 KB ─────────────► ROM 01                     │
   │      256 KB ─► MD5(bank $FF)[:12] known ─► ROM 3      │
   │               else ─────────────────────► Custom 256K │
   │      512 KB / 1 MB (ROM5 sizes) / other ─► Custom     │
   └───────────────────────────────────────────────────────┘
```

**A "Custom" result is expected when** the image is patched, a development build, or a
size romiigs has no known fingerprint for. It is **not** an error — every view still
works; the ROM is just not matched to a catalog entry.

**To confirm what you have**:
- GUI: **Tools → Validate Signatures…** checks the well-known Bank `$FF` firmware
  entry-point signatures (the serial-driver and SmartPort entries, the Diagnostics
  and Monitor entry points, etc.).
- CLI: `romiigs-signatures <bank_ff.bin>` runs the same signature checks headlessly.

> Do not share ROM images publicly. romiigs identifies ROMs by fingerprint only; it does
> not require you to distribute the ROM bytes.

---

## Disassembly & Region Issues

romiigs classifies each byte as code or one of several data flavours ("regions"). Wrong
classification is the usual cause of bad disassembly; you fix it by re-classifying the
region, not by editing bytes. The 65816 disassembler is built in (pure-Python), so no
extra install is needed for full decode fidelity.

### Incorrect Disassembly (Wrong Opcodes)

**Symptom**: Disassembly shows unusual or impossible instructions.

**Possible causes**:
1. A data region is being decoded as code.
2. Wrong 65816 register widths (M/X flag assumptions).
3. Bank boundary not accounted for.

**Solutions**:

**Re-classify the region** — right-click the selection in the **Disassembly** view
(**Mark As…** submenu) or the **Hex** view (**Mark Selection As…** submenu) and pick the
correct type. Available classifications:

| Menu entry | Region type | Rendered as |
|------------|-------------|-------------|
| Code | `CODE` | disassembled instructions |
| Data (Bytes) | `DATA_BYTE` | `DC.B $xx,$xx,…` |
| Data (Words) | `DATA_WORD` | `DC.W $xxxx,…` |
| Data (Long) | `DATA_LONG` | `DC.L $xxxxxxxx,…` |
| String (ASCII) | `STRING_ASCII` | `DC.B "text"` |
| String (C) | `STRING_C` | null-terminated string |
| Fill | `FILL` | run-length fill |
| Table (Jump) | `TABLE_JUMP` | jump/vector table |
| Table (Data) | `TABLE_DATA` | data table |
| Pointer Table | `POINTER_TABLE` | `DC.L label1,label2,…` (Hex view only) |
| Structure | `STRUCTURE` | struct layout (Hex view only) |

The same context menu offers **Set Label…** and **Clear Classification** (which reverts
the range to the auto-detected type).

**Re-run detection**: **Tools → Detect Regions** (`Ctrl+R`) re-runs the detector chain
(vector, fill, string, code, table, pointer detectors) over the ROM.

**Import a listing** (if you have one from an assembler build): **Tools → Load Listing
File…** aligns disassembly with a `.lst` and pulls in symbols/comments.

### Missing Labels / Symbols

**Symptom**: Branches and calls show numeric addresses instead of names.

**Solutions** (in order of quality):
1. **Tools → Load Listing File…** — richest source (labels + comments + widths).
2. **Tools → Load Region Map** — re-apply a saved classification/label set.
3. **Set Label…** from the right-click menu to name an address manually.
4. Run AI annotation (see below) to generate descriptive comments.

### Branch Target Outside Bank

**Symptom**: A warning that a jump/call crosses a 64 KB bank boundary.

**Meaning**: The instruction references an address in a different bank.

**Normal for**: `JSL` (long call) and `JML` (long jump), which carry a full 24-bit
address, and any code that switches banks.

**Suspicious for**: `JSR`/`JMP` and `BRA`/`BRL`, which are bank-local — a cross-bank
target usually means the region was misclassified. Confirm the opcode:
- `JSR $xxxx` — 16-bit, same bank.
- `JSL $xxxxxx` — 24-bit, any bank.

---

## AI Annotation Issues

AI annotation uses a local or cloud **Ollama** endpoint. See
[`AI_SETUP_GUIDE.md`](AI_SETUP_GUIDE.md) for full setup, supported models, and hardware
requirements. Configure the endpoint and model from **Tools → AI Annotation →
Configure Ollama…**.

### "Connection Refused" (Ollama)

**Symptom**: Annotation fails immediately.

**Error**: `Connection refused at http://localhost:11434`
(the default host from the Configure Ollama dialog).

**Solutions**:
1. Start the Ollama server:
   ```bash
   ollama serve
   ```
2. Confirm it's reachable:
   ```bash
   curl http://localhost:11434/api/tags
   ```
3. Ensure firewall/proxy rules allow the localhost connection, or point the host at
   your cloud endpoint in the Configure Ollama dialog.

### "Model Not Found"

**Symptom**: Ollama connects but can't run inference.

**Cause**: The configured model isn't available on the endpoint.

**Solution**: romiigs's shipped default model is `gemini-3-flash-preview:cloud` (set in
the Configure Ollama dialog / config). If the endpoint reports the model is missing,
pull it (for a local model) or verify the model name for your cloud endpoint:
```bash
ollama pull <model>      # e.g. a local model you intend to use
ollama list              # list what the endpoint already has
```
See [`AI_SETUP_GUIDE.md`](AI_SETUP_GUIDE.md) for the supported model list.

### Out of Memory During Inference

**Symptom**: Annotation starts, then crashes with an out-of-memory error.

**Solutions**:
1. Use a quantized local model (e.g. a `q4_k_m` build) or a cloud model instead of a
   large local one.
2. Annotate smaller selections rather than the whole ROM at once.
3. Close other GPU-intensive applications.

### Poor Annotation Quality

**Symptom**: Comments are generic, incorrect, or unhelpful.

**Solutions**:
1. **Detect regions first** (`Ctrl+R`) so data isn't fed to the model as code.
2. **Load a listing / region map** to supply real symbols as context.
3. **Annotate by component or function** (**Tools → AI Annotation → Annotate
   Component…**) so the model gets a coherent unit.
4. Annotate larger, self-contained ranges — more context yields better results.

### Annotations Not Persisted

**Symptom**: AI annotations seem to disappear.

**Cause**: They are stored per-ROM, keyed by the ROM's MD5, and reloaded on demand.

**Solution**:
- Annotations are written to:
  ```
  ~/.romiigs/ai_annotations/{md5_hex}.json
  ```
  (session checkpoints live under `~/.romiigs/ai_annotations/checkpoints/`).
- To bring them back into a session, use **Tools → AI Annotation → Load Saved AI
  Annotations**. If you open a *different* ROM, its store is keyed by that ROM's MD5, so
  the previous ROM's annotations won't appear.

---

## UI/Display Issues

romiigs uses a fixed monospace font (Consolas, falling back to Courier New) and enables
Qt high-DPI pass-through scaling. Most display problems are Qt platform-plugin issues
resolved with environment variables — there is no in-app font/preferences dialog.

### Blank / Black Window

**Symptom**: The application opens but the content area is blank.

**Solutions**:

**Windows** (OpenGL/driver issues) — force Qt's software rasteriser (romiigs is a
Qt Widgets app, so the Qt Quick `QT_QUICK_BACKEND` knob does not apply):
```bash
set QT_OPENGL=software
romiigs
```

**Linux** (Wayland issues):
```bash
QT_QPA_PLATFORM=xcb romiigs
```

**macOS** (Retina scaling): check **System Settings → Displays → Resolution**.

### Fonts / UI Too Small or Too Large

**Symptom**: Text is hard to read at your display scale.

**Solution**: romiigs honours Qt's high-DPI environment variables (it already sets
`PassThrough` rounding). Override the scale factor at launch:
```bash
# Linux/macOS
QT_SCALE_FACTOR=1.5 romiigs

# Windows
set QT_SCALE_FACTOR=1.5
romiigs
```
On Windows and macOS you can also adjust the OS-level display scaling.

### Hex / Disassembly View Looks Stale

**Symptom**: A view doesn't seem to reflect the current position or a re-classification.

**Solutions**:
1. Use **View → Go to Address…** (`Ctrl+G`) to force the views to the address you want.
2. After changing region classifications, re-run **Tools → Detect Regions** (`Ctrl+R`).
3. The Hex and Disassembly tabs are `Ctrl+2` / `Ctrl+3`; switching tabs re-syncs them.

### Slow Scrolling

**Symptom**: The disassembly view lags on very large ROMs.

**Solutions**:
1. Toggle off the region overlay (`Ctrl+Shift+R`) while scrolling.
2. Collapse unused panels (`Ctrl+[`, `Ctrl+]`, `Ctrl+\`).
3. Work within a component or a narrower address range rather than the whole ROM.

---

## Export & Patch Issues

### Exported Source Won't Reassemble

**Symptom**: **File → Export Disassembly** (`Ctrl+E`) output is rejected by your
assembler.

**Cause**: The wrong export format was selected. romiigs supports three source formats:

| Format | Target |
|--------|--------|
| `ASMIIGS` | AsmIIgs / MPW-style assembler (the default) |
| `CA65` | ca65/cc65 (`.s`) |
| `LISTING` | annotated listing (comments + addresses, not for reassembly) |

Pick `ASMIIGS` or `CA65` for a reassemblable file; `LISTING` is for reading only.

### IPS Patch Too Large

**Symptom**: An IPS export is unexpectedly large.

**Cause**: IPS uses 24-bit offsets (16 MB max) and has per-record overhead for
non-contiguous changes.

**Solutions**:
1. Use **BPS** instead — it carries variable-length offsets, CRC32 integrity, and
   supports files larger than 16 MB.
2. Ensure only the intended regions differ between source and target.

### "Export Error" — File Can't Be Written

**Symptom**: The exported file can't be written. romiigs shows an **Export Error**
dialog reading `Failed to export disassembly:` followed by the underlying OS reason
(a permissions problem appears as `[Errno 13] Permission denied`).

**Solutions**:
1. Choose a different output directory (one you own).
2. Ensure the target file isn't open in another application.
3. On Windows, check that OneDrive or antivirus isn't locking the path.

---

## Performance Issues

### Slow ROM Loading

**Symptom**: A ROM takes a long time to open.

**Causes and solutions**:
1. **Full region detection on a large image** — detection runs the full detector chain;
   let it finish, or load a saved region map instead of re-detecting.
2. **Disk I/O** — keep ROMs on a local SSD and exclude them from on-access antivirus
   scanning.

### High Memory Usage

**Symptom**: The application uses a lot of RAM on large ROMs.

**Solutions**:
1. Collapse unused panels.
2. Work on one component/bank at a time rather than the entire ROM.

### Slow AI Annotation

**Symptom**: Annotating a large range takes a long time.

**Notes**: Runtime is dominated by the model and endpoint. Local inference is far slower
than a cloud endpoint, and time scales with the number of instructions annotated.

**Solutions**:
1. Use a cloud endpoint for large jobs.
2. Annotate by component/function rather than the whole ROM in one pass.
3. Use a smaller/quantized local model if you must run locally.

---

## Getting Help

### Log Files

romiigs writes a log to **`~/.romiigs/logs/romiigs.log`** on all platforms (via
`core/logging_config.py`). Increase verbosity or disable file logging at launch:
```bash
romiigs --debug          # DEBUG-level console logging
romiigs --no-log-file    # do not write the log file this run
```
Include the relevant log excerpt when reporting an issue.

### Reporting Bugs

Report issues via the project's GitHub tracker
(`github.com/BradHawthorne/rosetta`). Include:
1. romiigs version (`2.0.0`; also shown by `pip show romiigs`).
2. Operating system and version.
3. Steps to reproduce.
4. The error message and a `~/.romiigs/logs/romiigs.log` excerpt.
5. The ROM **type** if relevant — **do not attach ROM image files**.

### Extensibility

There is **no runtime plugin system** in this release. Export formats (BPS/IPS) and
region detection are built directly into the core (`core/patch_formats.py`,
`core/detection_engine.py` + `core/detectors/`) and are invoked without a plugin layer.
An earlier stand-alone plugin loader/registry was **never wired into the GUI and has been
archived** — only its BPS/IPS logic was promoted into `core/patch_formats.py`. To extend
romiigs today, subclass `BaseDetector` (region analysis) or reuse the `BPSPatch` /
`IPSPatch` utilities; see [`PLUGIN_DEVELOPER_GUIDE.md`](PLUGIN_DEVELOPER_GUIDE.md).

### Community Resources

- [Apple IIGS Wiki](https://wiki.apple2.org/index.php/Apple_IIGS)
- [comp.sys.apple2](https://groups.google.com/g/comp.sys.apple2)

---

## Quick Reference

### Keyboard Shortcuts

Bindings are defined in `ui/main_window.py`.

| Shortcut | Action |
|----------|--------|
| `Ctrl+O` | Open ROM |
| `Ctrl+S` / `Ctrl+Shift+S` | Save ROM / Save As |
| `Ctrl+E` | Export Disassembly |
| `Ctrl+G` | Go to Address |
| `Ctrl+F` | Find (within the Hex / Disassembly view) |
| `Ctrl+R` | Detect Regions |
| `Ctrl+T` | Toggle Theme (light/dark) |
| `Ctrl+1` … `Ctrl+9` | Switch views (memory map, hex, disasm, source, info, pipeline, call graph, correlation, AI) |
| `F1` | Show Documentation panel |
| `Ctrl+B` | Build (Build menu) |
| `Ctrl+Shift+A` | AI-annotate selection |
| `Ctrl+Shift+R` | Toggle region overlay |
| `Ctrl+[` / `Ctrl+]` / `Ctrl+\` | Toggle left / center / right panel |

### File Locations

romiigs keeps window/UI state in Qt `QSettings` (organisation `RosettaToolchain`,
application `RomExplorer`) and all working data under `~/.romiigs/`.

| Item | Location |
|------|----------|
| UI / window state | `QSettings` — Windows registry `HKCU\Software\RosettaToolchain\RomExplorer`; Linux `~/.config/RosettaToolchain/RomExplorer.conf`; macOS `~/Library/Preferences/*RosettaToolchain*` |
| Logs | `~/.romiigs/logs/romiigs.log` (all platforms) |
| AI annotations | `~/.romiigs/ai_annotations/{md5_hex}.json` |
| Bookmarks | `~/.romiigs/bookmarks/{rom_checksum}.json` |
