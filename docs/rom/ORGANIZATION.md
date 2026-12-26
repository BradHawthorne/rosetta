# ROM Reference Organization

## Two Views, One Truth

The documentation has two organizational views that serve different purposes:

```
┌─────────────────────────────────────────────────────────────────┐
│  SUBSYSTEM-ORIENTED (owned reference)                            │
│  Organized by subsystem for deep annotation + AI context        │
│  For: Deep annotation, historical research, code tracing        │
│                                                                 │
│  docs/api/toolbox/*.md       ←── Toolbox function reference     │
│  docs/api/gsos/**/*.md       ←── Owned GS/OS documentation      │
│  docs/rom/bank_ff/**/*.md    ←── Firmware (Serial, SmartPort…)  │
└─────────────────────────────────────────────────────────────────┘
                              │
                              │ linked from
                              ▼
┌─────────────────────────────────────────────────────────────────┐
│  BANK-ORIENTED (docs/rom/)                                      │
│  Organized by ROM bank for romiigs consumption                  │
│  For: ROM explorer, address lookup, region context              │
│                                                                 │
│  bank_fc/memory_manager/     ←── Address maps, function tables │
│  bank_fe/quickdraw/          ←── Entry points, equates         │
│  bank_ff/serial/             ←── Firmware component docs       │
└─────────────────────────────────────────────────────────────────┘
```

> **Layout note (post-#81):** The source-mirrored tree
> (`docs/source/annotated/…`) and the separate `docs/annotated/` tree were
> excluded from this repo and are **not** present. Owned GS/OS documentation
> now lives under `docs/api/gsos/`, and firmware documentation lives under
> `docs/rom/bank_ff/`. `ai_docs_loader.py` reflects this: it reads
> `docs/source/annotated/GS.OS/` **only if it exists**, otherwise it falls back
> to the owned `docs/api/gsos/` tree.

## Why Two Views?

| View | Purpose | Consumer |
|------|---------|----------|
| **Subsystem-oriented** | Complete annotation (how / why / history) | Researchers, historians |
| **Bank-oriented** | Quick lookup by ROM address | romiigs UI, ROM hackers |

## Bank-Oriented Content

Each `docs/rom/bank_XX/component/` contains summary/reference views, e.g.:

```
docs/rom/bank_fc/memory_manager/
├── OVERVIEW.md          # Summary + diagrams
├── FUNCTION_MAP.md      # Address → function table
└── EQUATES.md           # Constants
```

**Key:** Bank-oriented docs are **summary/reference** views. romiigs consumes
only the `*.md` files in these trees at runtime.

## Source Module → ROM Bank Mapping

The original Apple source module layout maps onto ROM address ranges as follows.
This is a conceptual/address reference; it does not imply a `docs/annotated/`
tree exists on disk.

| Source Module | Bank | ROM Address Range |
|-----------------|------|-------------------|
| GSToolbox/MM | $FC | $FC0000-$FC1FFF |
| GSToolbox/SANE | $FC | $FC2000-$FC4FFF |
| GSToolbox/LineEdit | $FC | $FC5000-$FC5FFF |
| GSToolbox/DialogMgr | $FC | $FC6000-$FC7FFF |
| GSToolbox/Scrap | $FC | $FC8000-$FC87FF |
| GSToolbox/FontMgr | $FC | $FC8800-$FCA7FF |
| GSToolbox/Sound | $FC | $FCA800-$FCBFFF |
| GSToolbox/ADB | $FC | $FCC000-$FCCFFF |
| GSToolbox/Scheduler | $FC | $FCD000-$FCD7FF |
| GSToolbox/ListMgr | $FC | $FCF000-$FCFEFF |
| GSToolbox/WindMgr | $FD | $FD0000-$FD3FFF |
| GSToolbox/MenuMgr | $FD | $FD4000-$FD5FFF |
| GSToolbox/ControlMgr | $FD | $FD6000-$FD8FFF |
| GSToolbox/NoteSynth | $FD | $FD9000-$FDAFFF |
| GSToolbox/NoteSeq | $FD | $FDB000-$FDBFFF |
| GSToolbox/TL | $FE | $FE0000-$FE0FFF |
| GSToolbox/QD | $FE | $FE1000-$FE7FFF |
| GSToolbox/desk | $FE | $FE8000-$FE8FFF |
| GSToolbox/EVENTS | $FE | $FE9000-$FE9FFF |
| GSToolbox/INTMATH | $FE | $FEA000-$FEAFFF |
| GSToolbox/TEXT.TOOLS | $FE | $FEB000-$FEBFFF |
| GSFirmware/Serial | $FF | $FF0000-$FF1C05 |
| GSFirmware/ATALK | $FF | $FF1C06-$FF1C08 |
| GSFirmware/AD3.5Driver | $FF | $FF3400-$FF55FF |
| GSFirmware/SmartPort | $FF | $FF5600-$FF63FF |
| GSFirmware/Diagnostics | $FF | $FF6400-$FF75FF |
| GSFirmware/Monitor | $FF | $FF7600-$FFBFFF |
| GSFirmware/Applesoft | $FF | $FFD000-$FFFFFF |

## romiigs Integration

### DocsLoader Sources

`romiigs/core/ai_docs_loader.py` (`DocsLoader._load_extended_docs`) reads these
paths, all resolved relative to the docs root (`docs/`). It never touches a
`docs/annotated/` tree:

```python
# Toolbox component docs (DocsLoader.load_all, top-level *.md)
docs/api/toolbox/*.md

# Firmware docs (rglob)
docs/rom/bank_ff/**/*.md

# GS/OS docs: prefer the source-annotated tree if present, else the owned tree
docs/source/annotated/GS.OS/**/*.md   # absent post-#81
docs/api/gsos/**/*.md                 # owned fallback (active source)

# Reference docs (top-level docs/rom + full docs/reference tree)
docs/rom/*.md
docs/reference/**/*.md

# Hardware docs (I/O registers, undocumented features)
docs/hardware/**/*.md

# ROM knowledge base (per-component, concatenated)
docs/rom/bank_*/<component>/**/*.md
```

### AI Annotation Context

When annotating an address in Bank $FC:
1. Load the bank-oriented summary + knowledge base from `docs/rom/bank_fc/`
2. Load the toolbox API doc from `docs/api/toolbox/{TOOL}.md`
3. For GS/OS-adjacent code, pull owned context from `docs/api/gsos/`

For Bank $FF firmware addresses, context comes from `docs/rom/bank_ff/` via the
firmware-range lookup.

## Maintaining Consistency

When updating documentation:
1. Update the owned subsystem doc (`docs/api/toolbox/`, `docs/api/gsos/`, or
   `docs/rom/bank_ff/`)
2. Regenerate or update the bank-oriented summaries under `docs/rom/bank_XX/`
3. Ensure cross-references are valid

```bash
# Validate function/address tables against the ROM
python apps/romiigs/scripts/validate_functions.py
```

## Bank Folder ↔ Component-Set Alignment

The `docs/rom/bank_XX/<component>/` folders are the authoritative bank-oriented
tree. Their canonical membership per bank is fixed by two agreeing sources:
the "Source Module → ROM Bank Mapping" table above, and the `bank_components`
map in `romiigs/core/ai_docs_loader.py` (`DocsLoader.get_knowledge_base_context`).
The bank definition JSONs (`apps/romiigs/resources/rom_definitions/*_bank_XX.json`)
carry the same component sets; ROM 03 and ROM 04 agree exactly, so alignment is
**unambiguous**.

| Bank | Canonical components (folders) | Status |
|------|--------------------------------|--------|
| `$FC` | memory_manager, sane, lineedit, dialog_manager, scrap_manager, font_manager, sound_manager, adb_manager, scheduler, list_manager | Aligned (10/10) |
| `$FD` | window_manager, menu_manager, control_manager, note_synth, note_seq | **Over-populated** — 30 folders present, 5 canonical |
| `$FE` | tool_locator, misc_tools, quickdraw, desk_manager, event_manager, integer_math, text_tools, common_routines, queue, memory_manager (ROM01) | Aligned |
| `$FF` | (under `bank_ff/components/`) monitor, applesoft, smartport, serial, diagnostics, ad3.5driver, atalk, video_firmware, mouse_firmware, cpu_vectors, appletalk_stub | Aligned |

### `$FD` misfiled folders (25) — duplicates, canonical copy exists elsewhere

Each of the following `bank_fd/` folders is **not** a Bank $FD component. Every
one has an existing canonical copy at the listed path, so these are redundant
misfilings (a historical dump of the full toolbox into `bank_fd/`). The AI docs
loader already compensates by searching all banks by component name
(`ai_docs_loader.py` lines 405-412), so this is an organizational, not a
functional, defect — but it does cause the same component text to load twice
(once mis-attributed to `$FD`).

Belongs in `bank_fc/`: `adb_manager`, `dialog_manager`, `font_manager`,
`lineedit`, `list_manager`, `sane`, `scheduler`, `scrap_manager`, `sound_manager`.
Belongs in `bank_fe/`: `desk_manager`, `event_manager`, `integer_math`,
`misc_tools`, `quickdraw`, `text_tools`.
Belongs in `api/toolbox/source/` (RAM-based / not a ROM firmware bank):
`ace` (ACE), `animation` (Animation), `media_control` (MediaCtlTool),
`midi_synth` (MIDISynth), `midi_tools` (Midi), `print_manager` (PrintMgr),
`qdaux` (QDAux), `resource_manager` (ResourceMgr), `standard_file` (StdFile),
`textedit` (TextEdit).

> **Deferred (destructive):** Removing the 25 misfiled `bank_fd/` folders is the
> alignment action, but it is left as a gated follow-up rather than performed
> here — this `docs/` tree is not under version control, and the canonical
> copies must be confirmed to fully supersede each duplicate first. No component
> doc_ref currently points *only* at a `bank_fd/` orphan (each also resolves to
> its canonical copy), so the mis-population does not break `doc_ref` resolution.

### LineEdit folder consolidation

`bank_fc/lineedit/` is the single consolidated LineEdit folder (the former
separate `line_edit` folder was merged in; colliding filenames were kept under
`*_TECHREF.md` suffixes, and the merged technical reference is `LINE_EDIT.md`
alongside the ROM summary `LINEEDIT.md`). No separate `line_edit` folder
remains. The residual `LINEEDIT.md` + `LINE_EDIT.md` (and `EQUATES.md` +
`EQUATES_TECHREF.md`, `FUNCTION_MAP.md` + `FUNCTION_MAP_TECHREF.md`) pairs hold
distinct (ROM-summary vs. technical-reference) content and are retained; a
content-level dedup is a separate follow-up.
