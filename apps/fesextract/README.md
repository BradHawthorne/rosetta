# fesextract — GS/OS front-end-surface extractor + contract linter

`fesextract` is the keystone of the GS/OS conformance toolchain. It statically parses the GS/OS
6.0.1 toolbox dispatch tables and the class-1 file-call ABI from the GS/OS source into a single frozen,
hashable **front-end contract**, and gates a modified build against it. The front end (the app/data-facing ABI) is
preserved; the back end (internal symbols/bodies) is free.

Standalone C11, no `liblink`/`lib65816` dependency — a pure source reader. Built as `apps/fesextract`; the
committed gate is the self-contained `--selftest` (ctest `fes_selftest`).

> The cross-cutting design — the front/back-end model and where `fesextract` sits among the other tools —
> lives in the toolchain architecture doc:
> [`docs/design/ARCHITECTURE.md`](../../docs/design/ARCHITECTURE.md) (the *reziigs / dumpiigs / fesextract*
> section and the *front-end contract* description). This file is the **tool reference**.

## Pipeline

```
   pinned GS/OS 6.0.1 source (reference-gated, non-redistributable; --src-root)
                 │
 manifest ───────┤  21 ROM-resident dispatch tables + version words
 (gsos-601)      │
 toolnames.aii ──┤  public call names (ToolCall <Name>,<callword>)
                 ▼
           ┌────────────┐
           │ fesextract │  parse tables · classify entries · house-FNV hash
           └────────────┘
                 │
     ┌───────────┼────────────────────┬─────────────────┐
     ▼           ▼                    ▼                 ▼
 frontend-   contract.bin        iigs_callnames    --check
 contract    (frozen              .gen.h           (declared ==
 .json        baseline)           (tracer table)    entries+1)
                 │
                 ▼  --baseline  (the front-door gate)
        current extraction   vs   frozen baseline
        FAIL (drift) · WARN (version bump) · ALLOWED (additive)
```

The front end (public `name` + `callword` + `impl` + `version`) is frozen and hashed; the internal
`symbol` (the GS/OS source label) is the free-to-rework back-end side, invisible to the gate.

## The one canonical key

```
callword = (func << 8) | toolset        (16-bit)
```

This is simultaneously the value gssquared keys results on, the per-entry comment in the GS/OS source
(`DC.L LoadTools-1 ;0e01`), and the `ToolCall <Name>,<callword>` literal in `Debugger/toolnames.aii`. No
consumer re-derives it. `func` is the **1-based table ordinal** (the dispatch index = the ABI floor);
position is authoritative, the source comment is cross-check only.

## Usage

```
fesextract --manifest <m> --src-root <gsos-src> --out <json>
           [--toolnames <rel>] [--emit-header <callnames.h>]
           [--emit-bin <baseline.bin>] [--baseline <frozen.bin>] [--check]
fesextract --class1 <SCM.src> --src-root <gsos-src> [--toolnames dosnames.aii] [--out <json>]
fesextract --selftest
```

| Option | Effect |
|--------|--------|
| `--manifest <m>` | toolset map (see below) |
| `--src-root <dir>` | the pinned GS/OS source tree; all manifest paths are relative to it |
| `--toolnames <rel>` | fill the public `name` column from `Debugger/toolnames.aii` (toolbox) or `dosnames.aii` (class-1) |
| `--out <json\|->` | write `frontend-contract.json` (`-` = stdout) |
| `--emit-header <h>` | write `iigs_callnames.gen.h` — a `callword → name` table for the emulator tracer |
| `--emit-bin <f>` | freeze the packed `contract.bin` baseline (per-func `callword`/`impl`/`name` + `tool`/`version` + the precomputed hash + counts; **no** `symbol` or `in_bytes`) |
| `--baseline <f>` | **the front-door gate**: diff the current extraction vs a frozen baseline (exit 1 on front-end drift) |
| `--check` | per-toolset `declared == entries+1`, deferral, and orphan-canary report |
| `--class1 <SCM.src>` | extract the GS/OS file-call front-end instead of the toolbox (separate machinery) |
| `--selftest` | self-contained gate — the `DC.L-PROC` and `DC.W-FPT` dialects + the contract diff on embedded tables; no source tree required |

## The manifest

`manifests/gsos-601.manifest` — one whitespace-separated `key=value` line per ROM-resident toolset:

```
tool=4 file=GSToolbox/QD/CallTable.asm label=CallTable end=TheEnd name="QuickDraw II" short=QD version=0x8306
```

The parser auto-detects the count-cell **dialect by form**, so the manifest carries no format hint. It
covers the 21 ROM-resident toolsets; the 8 RAM-loaded `DummyTable` slots are intentionally excluded. The
`version` is the authoritative front-end version word (cross-checked against the four pre-confirmed values
MM `0300`, QD `8306`, EM `0300`, Window `0400`).

## Dialects, conditionals, line endings

Three count-cell grammars, all auto-detected by the `(End-Start)/k` *form* (found even at a bare inner
label or label-prefixed like `FPT DC.W (...)`):

| Dialect | Count cell | Pad | Entries |
|---------|-----------|-----|---------|
| `DC.L-PROC` | `DC.L (End-Start)/4` | — | `DC.L sym-1` |
| `DC.W-FPT` | `DC.W (ENDFPT-FPT)/4` | `DC.W 0` | `DC.L sym-1` |
| `DC.L-FPT` | `DC.L (ENDFPT-FPT)/4` | — | `DC.L sym-1` |

- **Conditional assembly** (`if/elseif/else/endif/fin`) is evaluated against a minimal build config
  (`RAMVersion=0`, the ROM branch; undefined symbols ⇒ 0) so only the **active branch** is counted. This
  fixed a real Tool Locator desync (both branches were being double-counted).
- All GS/OS source files use **classic-Mac CR-only line endings**; the loader normalises CR/CRLF → LF.
- Entry sentinels (consume an ordinal but are not a live public call): `oEndCall0` (spare),
  `NotImp`/`Reserved`/`nil`/`0` (notimp). The `-1` dispatch bias is stripped and is optional.

## The artifact

`frontend-contract.json` carries, per function, a public `name` (frozen — the linter compares it), an
internal `symbol` (the GS/OS source label — free in a back-end rework), and `inBytes` — the input-parameter
byte count harvested from the function's `EndCall<N>`/`ErrOut<N>` (also `BusyEC<N>`/`BusyErr<N>`) epilogue, a
front-end ABI shape fact (`-1` when the body is not in this toolset's own source file). The **contract hash**
uses the **house truncated-FNV** basis `1469598103934665603` / prime `1099511628211` (the same non-canonical
basis the bus-trace/render goldens use — **not** canonical FNV) over `(tool, version, per-func
callword+impl+name+in_bytes)`; `symbol` is excluded. Extraction is deterministic.

`contract.bin` (`--emit-bin`): a length-prefixed little-endian pack of the per-func `callword`/`impl`/`name`
plus per-toolset `tool`/`version`, the precomputed contract hash, and the toolset/entry counts — for the gate
to read back. It is neither *exactly the hashed fields* (it omits `in_bytes`, which IS hashed) nor hashed-only
(it also stores the hash and counts); `symbol` is excluded.

## The front-door gate (`--baseline`)

| Outcome | Trigger |
|---------|---------|
| **FAIL** (exit 1) | a frozen call removed / `impl` changed / `name` changed; a toolset removed |
| **WARN** | a `versionWord` changed (a deliberate bump is legal) |
| **ALLOWED** | a brand-new `callword` or toolset — the additive "expanded front end" |
| **INVISIBLE** | any `symbol` change — the back-end frontier (not stored in the baseline) |

Fast-paths on the contract hash (equal ⇒ `PRESERVED`). It lints at the **source** level because the
discriminating fields (impl status, public name, version) do not survive into a linked image; this is a
fesextract subcommand (not a linkiigs flag) so there is one parser, one model, one hash basis.

## The class-1 file-call leg (`--class1`)

`SCM.src`'s `info_ptr` is a flat contiguous `DC.W <descriptor> ;$NN-<name>` table (count cell
`(end_info_ptr-info_ptr)/2`), so the 1-based ordinal **is** the call number. Names come from the same
`ToolCall` macro in `Debugger/dosnames.aii` (looked up as class-0 `0x00NN` then class-1 `0x20NN`). Emits
`class1-contract.json` (~58 calls, $01..$3A as measured from the pinned source); validates 6/6 known wire
numbers ($2001 CREATE … $2014 CLOSE).

## Verification

- `fesextract --selftest` — the committed gate, run on embedded in-memory tables (no source tree, no
  fixtures). It exercises the bare-CR normaliser; the `DC.L-PROC` dialect and the `DC.W-FPT` dialect (the
  latter with the pad-word skip, a label-prefixed inner count cell, and lowercase `dc.l`); the sentinel
  classifier (`oEndCall0` ⇒ spare, `DC.L 0` / `Reserved` ⇒ notimp); the optional `-1` dispatch bias; and the
  three-way contract diff (identical ⇒ pass; additive ⇒ pass; renamed/impl-changed frozen call ⇒ fail). The
  PASS banner reads `PASS (DC.L-PROC + DC.W-FPT + contract diff)`. Wired as ctest `fes_selftest`.
- **Validated only over real source (not in the embedded selftest):** the `DC.L-FPT` dialect,
  conditional-assembly branch selection, and the `--check` orphan/ordinal canary. Real-source extraction
  (over the reference-gated, non-redistributable GS/OS source tree, via `--src-root`) is a manual/local
  invocation; `--check` reports any `declared != entries+1` desync and flags orphaned ordinals.

## Build

```sh
cmake -S . -B build -G Ninja
cmake --build build --target fesextract
ctest --test-dir build -R fes_selftest
```
