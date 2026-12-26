# Disk Utility Method Matrix

Evidence snapshot correlating Apple II disk-utility disassemblies with the low-level disk
methods each one appears to exercise. It is the empirical base for the `diskiigs` / `libdisk`
method-coverage gap analysis in [`DISK_METHODS_GAPS.md`](DISK_METHODS_GAPS.md).

> **Status: recorded snapshot (historical, not auto-current).** Produced by
> [`scripts/build_disk_methods_matrix.py`](../scripts/build_disk_methods_matrix.py) from the
> `archaeology/utility/disk/` corpus. That corpus is a **private title-fixture set that is not
> part of the public checkout**, so the table below cannot be regenerated from public sources —
> it is preserved verbatim as the observation of record.
>
> **Snapshot captured:** 2026-02-11 (the counts reflect the archaeology corpus as it stood then).

## What this is — and is not

- **Descriptive, not prescriptive.** Every cell is a *heuristic hit count* from a
  case-insensitive regular-expression scan of a title's disassembly/comment text. Cells record
  what methods a title *appears* to touch; they are **not** verified semantic detections and
  **not** a statement of `diskiigs` capability.
- For what the toolchain actually supports versus what remains partial or planned, use the
  canonical coverage tables: [`DISK_METHODS_GAPS.md`](DISK_METHODS_GAPS.md) and the mitigation
  blueprint `internal/DISK_GAPS_FULL_MITIGATION_PLAN.md`.
- Remediation items derived from these gaps (K-1 … K-8) live in
  `internal/AUDIT_REMEDIATION.md`; current project state is in
  [`STATUS.md`](STATUS.md).
- The archaeology pipeline that produces each title's `disassembly/`, `source/`, and analysis
  artifacts is documented in
  [`TITLE_PROCESSING_METHODOLOGY.md`](TITLE_PROCESSING_METHODOLOGY.md).

## How it is built

```
archaeology/utility/disk/<title>/        private fixture corpus (absent from public checkout)
   |- disassembly/  --.
   |- source/          |-- text files (.s .asm .a .lst .inc .txt .md .aii .n .src .equ)
   '- docs | tools/  --'                 |
                                         v
        build_disk_methods_matrix.py     regex + $C0xx address scan (heuristic)
                                         |
        .--------------------------------+--------------------------------.
        v                                v                                v
 DISK_METHODS_MATRIX.md         DISK_METHODS_GAPS.md         DISK_METHODS_MATRIX.json
   (this file)                   (coverage/gaps)              (machine-readable)
```

For each title the scanner selects one text source in priority order — `disassembly/` →
`source/` → fallback (`docs/`, `tools/`, `basic/`, `analysis/`) — and records which one was
used under **Source** (`none` when nothing was scanned).

## Column glossary

| Column | Meaning |
|--------|---------|
| **Title** | `archaeology/utility/disk/<title>` directory name. |
| **Files** | Number of text files scanned for the title. |
| **Source** | Text source used: `disassembly` \| `source` \| `docs/tools` \| `none`. |
| **C0xx** | Count of **distinct** `$C0xx` soft-switch addresses referenced. |
| **DiskII** | Count of **distinct** `$C0Ex` Disk II controller I/O addresses referenced. |
| **RWTS … 2MG** | **Total occurrence** counts of the per-method text patterns (listed below). |
| **Notes** | `no disassembly` when the title had no scannable text. |

Method columns are raw occurrence counts for these patterns: **RWTS**; **Nib** (nibble /
bit-copy / `D5 AA 96`/`AD`); **GCR** (self-sync, address/data-field framing — folds in the
6-and-2 / 5-and-3 wording); **Interleave** (skew / sector order); **Half** (half- or
quarter-track, `PHASE n`); **6&2**; **5&3**; **DOS33** (VTOC / catalog / T-S list); **DOS32**
(13-sector); **ProDOS** (MLI / `$BF00`); **SmartPort** (block device); **CopyProt** (weak/fuzzy
bit, long/short track, nibble count, sync gap); **Format** (initialize / init disk); **WOZ**;
**NIB img** (`.nib`); **2MG** (`2mg` / `2img`).

Because the patterns match plain text, they **over-count** benign words (e.g. `catalog` counts
toward DOS33, `format` toward Format) and **under-count** methods the text does not name in
those words. Treat every cell as a lead to confirm, never as proof. A row with `$C0xx`
references but zero method hits (e.g. *Advanced Demuffin 1.5*) simply means the disassembly
touched the soft-switch page without any pattern-named method keyword.

## Matrix

| Title | Files | Source | C0xx | DiskII | RWTS | Nib | GCR | Interleave | Half | 6&2 | 5&3 | DOS33 | DOS32 | ProDOS | SmartPort | CopyProt | Format | WOZ | NIB img | 2MG | Notes |
|------|-------|--------|------|--------|------|-----|-----|------------|------|-----|-----|-------|-------|--------|-----------|----------|--------|-----|---------|-----|-------|
| Advanced Demuffin 1.5 (Boot Tracer + Source) | 1 | disassembly | 7 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |  |
| Apple Aids (patched) | 3 | disassembly | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |  |
| Apple Backup II 1.0.1 | 1 | disassembly | 18 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 44 | 0 | 0 | 0 | 0 | 0 | 0 |  |
| Back It Up III | 2 | disassembly | 20 | 0 | 0 | 1 | 0 | 0 | 0 | 0 | 0 | 1 | 1 | 10 | 0 | 1 | 0 | 0 | 0 | 0 |  |
| Copy II Plus 3.0 | 2 | source | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |  |
| Copy5 3 + Test FDU | 7 | disassembly | 19 | 0 | 0 | 2 | 0 | 0 | 0 | 0 | 0 | 5 | 2 | 0 | 0 | 0 | 6 | 0 | 0 | 0 |  |
| Disk Muncher 8.0 | 0 | none | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | no disassembly |
| lifesaver 17k file DOS (san inc pack) | 1 | disassembly | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |  |
| Locksmith 5.0 (Clean) | 2 | source | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |  |
| Locksmith 5.0 rev C | 7 | docs/tools | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 2 | 0 | 0 | 0 | 0 | 1 | 0 | 0 | 0 |  |

Legend: values are heuristic hit counts from disassembly/source text scans — distinct-address
counts for **C0xx** and **DiskII**, total occurrence counts for the method columns. The
machine-readable form is [`DISK_METHODS_MATRIX.json`](DISK_METHODS_MATRIX.json).
