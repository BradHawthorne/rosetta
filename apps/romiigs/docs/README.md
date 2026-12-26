# romiigs Documentation

**romiigs** is the PySide6 Apple IIGS ROM explorer / archaeology tool shipped with
Project Rosetta (v3.0.0). It loads a ROM image, auto-classifies every byte into regions,
cross-references the on-disk toolbox / GS.OS / hardware reference corpus, and can split a
finished image into per-chip flash binaries. This directory holds **romiigs-specific**
documentation; the shared API reference lives at the Rosetta repo root under `docs/`.

- GUI entry point: `romiigs` (`romiigs.app:main`).
- CLI entry point: `romiigs-cli` — subcommands `info`, `peek`, `slice`, `compare`,
  `signatures`, `deploy`.
- Codebase: ~74,900 lines of Python across the romiigs app tree (~54,000 in the
  importable `romiigs` package plus tests/scripts), ~1,260 `test_*` functions.

## Reference corpus (repo-root `docs/`)

romiigs consumes **only `*.md`** files at runtime. The corpus is resolved
**CWD-independently** by a marker-based repo-root walk in
[`core/paths.py`](../src/romiigs/core/paths.py) — `find_repo_root()` / `find_docs_base()`
/ `find_toolbox_docs()` climb upward from the package until they find the
`docs/api/toolbox` marker directory. This replaced an earlier fixed parent-count
(`Path(__file__).parents[N]`) that was off-by-one for the double-nested package layout
(`apps/romiigs/src/romiigs/`) and silently loaded an **empty** corpus under the documented
`cd apps/romiigs; python run.py` launch. The walk is now both depth- and
CWD-independent.

The directories loaded (relative to this file, they live three levels up at the repo root):

```
../../../docs/api/toolbox/   ← canonical toolbox API reference (38 *.md)
../../../docs/api/gsos/      ← GS/OS component reference
../../../docs/rom/           ← ROM bank / memory-map / boot-sequence knowledge
../../../docs/hardware/      ← I/O registers and undocumented hardware behavior
../../../docs/reference/     ← supplementary GS reference material
```

```
package (any depth)                      repo root
  core/paths.py  ──find_repo_root()──►   <root>/          contains marker
     │  walk up until a parent            └─ docs/
     │  contains docs/api/toolbox            ├─ api/toolbox/   ┐
     ▼                                       ├─ api/gsos/      │  *.md only,
  find_docs_base() ─► <root>/docs/          ├─ rom/           │  loaded at
  find_toolbox_docs() ─► …/api/toolbox      ├─ hardware/      │  runtime
                                            └─ reference/     ┘
```

## Core capabilities (proven)

| Area | Detail |
|------|--------|
| ROM detection | `detect_rom_type()` prefers the most-specific match; supports ROM 01 / 03 / 04, packer-generated **ROM5** variants, and prototype ROMs. |
| Region model | 6 `BaseDetector` subclasses (code, fill, pointer, string, table, vector) classify bytes into 19 `RegionType` values. |
| CLI | `info` (metadata / bank order / vectors), `peek` (hexdump by address), `slice`, `compare`, `signatures` (Bank `$FF`), `deploy` (per-chip flash split). |
| AI annotation | **Opt-in**, local **Ollama** only; disabled by default. See the setup guide. |

## romiigs-specific guides

| Document | Description |
|----------|-------------|
| [ELEVATOR_PITCH.md](ELEVATOR_PITCH.md) | What romiigs is and who it is for |
| [AI_SETUP_GUIDE.md](AI_SETUP_GUIDE.md) | Setting up local Ollama for opt-in AI annotation |
| [PLUGIN_DEVELOPER_GUIDE.md](PLUGIN_DEVELOPER_GUIDE.md) | Writing romiigs plugins |
| [DATA_STRUCTURES.md](DATA_STRUCTURES.md) | Apple IIGS data-structure definitions |
| [REGION_DETECTION.md](REGION_DETECTION.md) | How region auto-detection works |
| [TROUBLESHOOTING.md](TROUBLESHOOTING.md) | Common issues and solutions |

## Reference-quality and design specs

| Document | Description |
|----------|-------------|
| [REFERENCE_QUALITY_SPEC.md](REFERENCE_QUALITY_SPEC.md) | Quality bar for the ROM reference corpus |
| [GSTOOLBOX_ROADMAP.md](GSTOOLBOX_ROADMAP.md) | GS toolbox documentation / romiigs integration roadmap |
| [ANNOTATION_VISUAL_SPEC.md](ANNOTATION_VISUAL_SPEC.md) | Annotation visual-representation specification |
| [UI_DESIGN.md](UI_DESIGN.md) | UI/UX design notes |
| [UI_COHERENCY_AUDIT.md](UI_COHERENCY_AUDIT.md) | PySide6 UI coherency audit |
| [DOCUMENTATION_PLAN.md](DOCUMENTATION_PLAN.md) | Documentation consolidation plan |
