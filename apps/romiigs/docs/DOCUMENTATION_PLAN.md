# Documentation Plan

**Scope:** This note explains where the Apple IIGS reference documentation that
`romiigs` consumes actually lives, how the application resolves and loads it, and
what the corpus contains. It is a *romiigs-specific* file inside
`apps/romiigs/docs/`; the reference corpus it describes is **not** in this
directory — it lives at the **Rosetta repository root** under `docs/`.

Two distinct doc trees are easy to confuse:

| Tree | Location | Contents |
|------|----------|----------|
| romiigs developer docs | `apps/romiigs/docs/` (this dir) | Setup, plugin, UI, region-detection, troubleshooting guides |
| **IIGS reference corpus** | `<repo-root>/docs/` | Toolbox / GS·OS / ROM / hardware Markdown that romiigs indexes at runtime |

For the romiigs developer guides, see [README.md](README.md). The canonical
navigation index for the reference corpus is
[`docs/README.md`](../../../docs/README.md) (with a stable stub at
[`docs/INDEX.md`](../../../docs/INDEX.md)).

---

## Reference corpus structure (repo root)

The corpus is a flat-per-topic tree of Markdown files at the repository root.
romiigs consumes **only `*.md`** from it — no source, binaries, or equates are
read at runtime. The subtrees the loader actually indexes are marked `◄ loaded`.

```
<repo-root>/docs/
├── README.md / INDEX.md / STATUS.md   # navigation + status
├── api/
│   ├── toolbox/        ◄ loaded   Per-tool toolbox reference (Docs tab + AI exemplars)
│   └── gsos/           ◄ loaded   GS/OS: OS, Loader, FSTs, Drivers, Boot, P8
├── rom/                ◄ loaded   ROM overview + per-bank knowledge base
│   ├── *.md                       Boot sequence, memory map, interrupt architecture
│   ├── bank_fc/ bank_fd/ bank_fe/ # Toolbox managers by residency bank
│   └── bank_ff/components/         Firmware: Monitor, SmartPort, Serial, ATALK,
│                                   Applesoft, Diagnostics, AD3.5 driver, vectors
├── hardware/           ◄ loaded   I/O registers ($C0xx), undocumented features
├── reference/          ◄ loaded   Legacy debugger / BASIC reference
├── rom-knowledge-base/            Supplemental bank notes
├── gsos/ archive/ design/ guides/ internal/   # supporting / historical material
```

> The live GS/OS reference is `docs/api/gsos/`. Implementation-level GS/OS
> annotations are *planned* owned CIDAR output (deasmiigs) destined for
> `docs/annotated/`; that directory is not yet populated, so nothing depends on
> it today.

---

## Measured coverage (corpus, `*.md`)

Counts are measured from the live tree, not asserted as "complete." They describe
breadth of the reference material, not a completion percentage.

| Subtree | Path | `*.md` files | Role |
|---------|------|-------------:|------|
| Toolbox API | `docs/api/toolbox/` | 38 (37 tools + index) | Per-tool reference; AI few-shot exemplars |
| GS/OS API | `docs/api/gsos/` | 84 | OS / Loader / FST / driver reference |
| ROM banks | `docs/rom/bank_fc…ff/` | 237 | Per-bank component knowledge base |
| ROM overview | `docs/rom/*.md` | 10 | Boot sequence, memory map, interrupts |
| Reference | `docs/reference/` | 36 | Debugger / BASIC legacy reference |
| Hardware | `docs/hardware/` | 5 | I/O registers, undocumented features |

The toolbox loader globs the **top level only** of `docs/api/toolbox/` and skips
`INDEX.md`, yielding 37 tool component documents. The Bank-$FF firmware tree is
read recursively for the firmware-context path.

---

## Quality standard

Each reference file targets academic precision, and these files double as
few-shot exemplars for the AI annotation prompts:

- Overview tables with addresses, sizes, and dependencies
- ASCII-art architecture diagrams
- Byte-level data-structure layouts
- Function references with calling conventions and stack frames
- Historical context for design decisions
- Cross-references to related components

Claims should distinguish **proven** (measured against the live tree) from
**planned** (e.g. the `docs/annotated/` CIDAR output above).

---

## How romiigs resolves and loads the corpus

Resolution is **CWD-independent and depth-independent**. Because the package is
double-nested (`apps/romiigs/src/romiigs/`) and modules live at differing depths
(`core/*.py` vs `ui/widgets/*.py`), the earlier fixed-parent-count resolver was
off-by-one for some callers and off-by-two for others, and left the Docs tab and
AI context empty in the documented `python run.py` launch. That miscount is
**fixed**: resolution now
walks **up** from the module location until it finds the `docs/api/toolbox`
marker directory.

```
apps/romiigs/src/romiigs/core/paths.py
    find_repo_root(start=__file__)
        └─ walk parents until (base / "docs/api/toolbox").is_dir()
              │
              ▼  <repo-root>
    find_docs_base()      -> <repo-root>/docs
    find_toolbox_docs()   -> <repo-root>/docs/api/toolbox

<repo-root>/docs/  ──►  core/ai_docs_loader.py (DocsLoader)  ─► AI annotation context
                   ──►  ui/widgets/doc_viewer.py (Docs tab)  ─► in-app browser
                        both read ONLY *.md
```

- **`core/paths.py`** — shared marker-based resolver:
  `find_repo_root` / `find_docs_base` / `find_toolbox_docs`. All corpus consumers
  route through it; a CWD-relative last resort keeps callers safe on unusual
  installs.
- **`core/ai_docs_loader.py`** (`DocsLoader`) — indexes the corpus for AI
  annotation: toolbox components, Bank-$FF firmware, GS/OS (`docs/api/gsos`), ROM
  knowledge base (`docs/rom/bank_*`), reference, and hardware I/O registers.
- **`ui/widgets/doc_viewer.py`** — the **Docs** tab, an in-app Markdown browser
  wired to the same resolver.

Because both the GUI browser and the AI context share one resolver — whose
upward marker walk starts from `core/paths.py` itself, not from the caller — the
corpus is discovered identically regardless of the current working directory or
which `core/*.py` module initiates the load.

---

*romiigs consumes the reference corpus read-only. See
[`docs/README.md`](../../../docs/README.md) for the corpus index and
[README.md](README.md) for romiigs-specific developer guides.*
