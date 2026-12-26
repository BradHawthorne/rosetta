# GS/OS Enhancement & Owned-Reference Guide

This guide maps GS/OS functional areas to the **owned reference material that ships in
this repository**, so contributors can locate the authoritative description of each
subsystem before proposing an enhancement. It is a navigation and orientation document,
not an implementation. All targets below are verified to exist in the public tree.

**Scope:** Everything referenced here is public, GS/OS-compatible reference documentation
re-authored from measured facts (call numbers, offsets, ROM addresses, request codes). It
runs against stock GS/OS on real Apple IIgs hardware and carries no dependency on any
external Apple source distribution.

**Source of truth for current state:**
- [STATUS.md](STATUS.md) — canonical current-state snapshot (tools, validation).
- internal/AUDIT_REMEDIATION.md — active gap / remediation ledger.
- [README.md](README.md) — documentation-tree navigation and quality notes.

> Currency note: this document was reframed during the v3 public-prep pass. Earlier drafts
> pointed at an external Mac OS source-study tree that is **not part of this repository**;
> those references have been removed. Enhancement work is grounded in the owned GS/OS,
> Toolbox, and ROM reference below.

---

## Owned reference layout

```
docs/
├── api/
│   ├── toolbox/          # Toolbox tool reference — 30+ managers, INDEX.md is the entry point
│   │   ├── INDEX.md          # tool-number map + dependency/startup graphs
│   │   ├── WINDOW_MANAGER.md
│   │   ├── MENU_MANAGER.md
│   │   ├── QUICKDRAW.md
│   │   └── ...
│   └── gsos/             # GS/OS system-call reference
│       ├── GS.OS.md          # GS/OS overview / dispatch
│       ├── OS/               # OS-level managers
│       ├── FSTs/             # File System Translators (ProDOS, HFS, AppleShare, ...)
│       ├── Drivers/          # device drivers
│       └── Loader/           # System Loader / ExpressLoad
│
├── reference/            # Data references: GS Memory Map, Request Codes, Resource Types, ...
│
└── rom/                  # ROM address maps, tool numbering, boot sequence
    ├── TOOL_NUMBERING.md
    ├── ROM_MEMORY_MAP.md
    ├── BOOT_SEQUENCE.md
    └── bank_fc | bank_fd | bank_fe | bank_ff
```

Coverage is uneven and is tracked in [STATUS.md](STATUS.md) and
internal/AUDIT_REMEDIATION.md: the Toolbox reference is
comprehensive (every tool in the index is marked complete), while the GS/OS system-call
and hardware references are described as work-in-progress in [README.md](README.md).

---

## Functional area → owned reference

| GS/OS functional area | Tool # | Owned reference in this repo |
|-----------------------|--------|------------------------------|
| Window management | `$0E` (14) | [api/toolbox/WINDOW_MANAGER.md](api/toolbox/WINDOW_MANAGER.md) |
| Menu management | `$0F` (15) | [api/toolbox/MENU_MANAGER.md](api/toolbox/MENU_MANAGER.md) |
| Control management | `$10` (16) | [api/toolbox/CONTROL_MANAGER.md](api/toolbox/CONTROL_MANAGER.md) |
| Dialog management | `$15` (21) | [api/toolbox/DIALOG_MANAGER.md](api/toolbox/DIALOG_MANAGER.md) |
| QuickDraw II graphics | `$04` (4) | [api/toolbox/QUICKDRAW.md](api/toolbox/QUICKDRAW.md), [api/toolbox/QDAUX.md](api/toolbox/QDAUX.md) |
| Event management | `$06` (6) | [api/toolbox/EVENT_MANAGER.md](api/toolbox/EVENT_MANAGER.md) |
| Memory management | `$02` (2) | [api/toolbox/MEMORY_MANAGER.md](api/toolbox/MEMORY_MANAGER.md) |
| Resource management | `$1E` (30) | [api/toolbox/RESOURCE_MANAGER.md](api/toolbox/RESOURCE_MANAGER.md) |
| Font management | `$1B` (27) | [api/toolbox/FONT_MANAGER.md](api/toolbox/FONT_MANAGER.md) |
| Text editing | `$22` (34) | [api/toolbox/TEXTEDIT.md](api/toolbox/TEXTEDIT.md), [api/toolbox/LINEEDIT.md](api/toolbox/LINEEDIT.md) |
| List handling | `$1C` (28) | [api/toolbox/LIST_MANAGER.md](api/toolbox/LIST_MANAGER.md) |
| Clipboard / scrap | `$16` (22) | [api/toolbox/SCRAP_MANAGER.md](api/toolbox/SCRAP_MANAGER.md) |
| Cooperative scheduling | `$07` (7) | [api/toolbox/SCHEDULER.md](api/toolbox/SCHEDULER.md) |
| Sound | `$08` (8) | [api/toolbox/SOUND_MANAGER.md](api/toolbox/SOUND_MANAGER.md) |
| File open/save UI | `$17` (23) | [api/toolbox/STANDARD_FILE.md](api/toolbox/STANDARD_FILE.md) |
| Floating-point (SANE) | `$0A` (10) | [api/toolbox/SANE.md](api/toolbox/SANE.md) |
| File systems (FSTs) | — | api/gsos/FSTs/FSTs.md |
| GS/OS system calls | `$30` (48) | api/gsos/GS.OS.md |

Tool numbers are sourced from [api/toolbox/INDEX.md](api/toolbox/INDEX.md) and
[rom/TOOL_NUMBERING.md](rom/TOOL_NUMBERING.md). See the INDEX for the full 30+-tool table,
the inter-tool dependency graph, and the canonical startup order.

---

## Toolbox dependency backbone

Enhancements to any UI-facing area must respect the toolbox dependency chain — a change to
a lower manager can ripple upward. The authoritative graph lives in
[api/toolbox/INDEX.md](api/toolbox/INDEX.md); the backbone is:

```
Tool Locator ($01)          required for every toolbox call
   └── Memory Manager ($02)  required by all other tools
        ├── QuickDraw II ($04)      ── Font Manager ($1B), Integer Math
        ├── Event Manager ($06)     ── ADB Manager ($09)
        ├── Window Manager ($0E)
        │      ├── Control Manager ($10)
        │      └── Menu Manager ($0F)
        ├── Dialog Manager ($15)    ── LineEdit ($14), Scrap Manager ($16)
        ├── Resource Manager ($1E)
        └── TextEdit ($22)          ── Font Manager ($1B)
```

---

## GS/OS capability areas & enhancement directions

The table below records GS/OS's native capability in each area and a candidate enhancement
direction. These directions are **conceptual and unimplemented** — they describe where a
future change might apply, not shipped work. Track any that becomes real in
internal/AUDIT_REMEDIATION.md.

| Area | GS/OS native capability | Candidate direction (planned, not shipped) |
|------|-------------------------|---------------------------------------------|
| Multitasking | Cooperative Scheduler; desk accessories | Broader cooperative task model |
| Window layering | Overlapping windows, basic stacking | Explicit layer / floating-window model |
| Color graphics | QuickDraw II (Super Hi-Res, indexed palettes) | Deeper-color and off-screen surfaces |
| Off-screen drawing | Direct SHR buffers | A formal off-screen-surface abstraction |
| File systems | ProDOS + HFS + AppleShare via FSTs | Additional FST caching / reliability work |
| Fonts | Bitmap fonts via Font Manager | Scalable-font pipeline |
| Inter-app comm | Limited | A messaging/eventing facility |

Because the public toolchain targets stock GS/OS, every enhancement direction is measured
against the owned reference above and against real-hardware behavior — not against any
external OS source tree.

---

## Toolchain touchpoints

Enhancements that require assembling, linking, or packaging IIgs code use the Rosetta
tools; the relevant owned reference for each is:

| Task | Tool | Reference |
|------|------|-----------|
| Assemble 65816 | `asmiigs` | [REFERENCE.md](REFERENCE.md) |
| Link OMF / ExpressLoad | `linkiigs` | [REFERENCE.md](REFERENCE.md) |
| Inspect / recover OMF | `dumpiigs`, `deasmiigs` | [REFERENCE.md](REFERENCE.md) |
| Compile C / Pascal | `cciigs`, `pciigs` | [REFERENCE.md](REFERENCE.md) |
| Compile resources | `reziigs` | [REFERENCE.md](REFERENCE.md) |
| Build / inspect disk images | `diskiigs` | [DISK_METHODS_MATRIX.md](DISK_METHODS_MATRIX.md) |
| Explore / edit a ROM | `romiigs` | [rom/README.md](rom/README.md) |

The owned Toolbox and GS/OS interface headers consumed by `cciigs` (C) and the ORCA-style
equates consumed by `asmiigs` are generated from the same measured fact table that backs
this reference, so header, equate, and prose describe one consistent API surface.

---

## See also

- [api/toolbox/INDEX.md](api/toolbox/INDEX.md) — full toolbox index, dependency & startup graphs.
- api/gsos/GS.OS.md — GS/OS system-call overview.
- [rom/TOOL_NUMBERING.md](rom/TOOL_NUMBERING.md) — tool-number assignments and dispatch convention.
- [rom/ROM_MEMORY_MAP.md](rom/ROM_MEMORY_MAP.md) — tool locations in ROM.
- [rom/BOOT_SEQUENCE.md](rom/BOOT_SEQUENCE.md) — boot-time tool initialization order.
- [reference/GS Memory Map.md](reference/GS%20Memory%20Map.md) — system memory layout.
- [reference/GS Request Codes.md](reference/GS%20Request%20Codes.md) — GS/OS request codes.
