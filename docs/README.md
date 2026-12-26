# Rosetta Documentation

Reference documentation supporting the Rosetta Apple IIgs toolchain and romiigs ROM explorer.

## Current Project Status

Use these as source-of-truth for current implementation and validation status:
- [`STATUS.md`](STATUS.md) — canonical current-state snapshot, including the four
  qualifications on the CTest figure.
- The active remediation ledger and the maintainer handoffs are kept in the
  private development repository, not in this public tree.

Many other documents in this tree are reference or historical planning records and can
include superseded assumptions. Where that is true and known, the document now says so in
its own header — `ROADMAP.md` and `validation/VALIDATION_LOG.md` carry an explicit banner. A document without such a banner is not
thereby guaranteed current; if it makes a numeric or capability claim, check it against
`STATUS.md`.

### Reference documents added 2026-08-28

These fill gaps the audit found — behaviour that was specified nowhere:

| Document | What it settles |
|---|---|
| [`reference/EXPRESSIONS.md`](reference/EXPRESSIONS.md) | The asmiigs expression language: precedence (which differs from C), operators, the 20 `&FUNCTION`s, and the failure modes. Derived from the recursive-descent call chain, which *is* the specification. |
| [`reference/ENVIRONMENT.md`](reference/ENVIRONMENT.md) | Every environment variable that steers tool behaviour, classified by whether it can change emitted bytes. Two provably can, and neither appeared in any help text. |
| [`design/RUNTIME_ABI.md`](design/RUNTIME_ABI.md) | The `stdlib/runtime/rt.s` calling contract: register widths, stack discipline, the two different return conventions its comments previously described with identical wording, direct-page footprint and bank residency. |

## Quick Navigation

| Need | Go To |
|------|-------|
| **Multi-consumer / shared-foundation rules** | [SHARED_FOUNDATION.md](SHARED_FOUNDATION.md) |
| Current project/tool status | [STATUS.md](STATUS.md) |
| **3.0.0 release: production vs experimental, known issues, release gate** | [RELEASE_3.0.md](RELEASE_3.0.md) |
| Quick start (install, first program, disk image) | [guides/QUICKSTART.md](guides/QUICKSTART.md) |
| `legal/` | Provenance and IP audits ([ORCA / MPW IIGS / APW IP audit](legal/ORCA_MPW_APW_IP_AUDIT.md), [public release audit](legal/PUBLIC_RELEASE_AUDIT.md)). |
| **Active remediation ledger (2026-08-28)** | AUDIT_2026-08-28_LEDGER.md |
| Expression language & precedence | [reference/EXPRESSIONS.md](reference/EXPRESSIONS.md) |
| Environment variables (incl. byte-affecting) | [reference/ENVIRONMENT.md](reference/ENVIRONMENT.md) |
| Runtime calling contract | [design/RUNTIME_ABI.md](design/RUNTIME_ABI.md) |
| Toolbox function reference | [api/toolbox/](api/toolbox/INDEX.md) |
| ROM address/symbol lookup | [rom/](rom/) |
| Hardware registers | [hardware/](hardware/) |
| How-to guides | [guides/](guides/) |
| Historical remediation ledger | AUDIT_REMEDIATION.md |
| Assembler / linker / tool CLI reference | [REFERENCE.md](REFERENCE.md) |
| Reassembly pipeline, end to end | [REASSEMBLY_PIPELINE.md](REASSEMBLY_PIPELINE.md) |
| Contributor guide (repo layout, conventions) | [AGENTS.md](AGENTS.md) |
| Where things live in the workspace | [WORKSPACE_ORGANIZATION.md](WORKSPACE_ORGANIZATION.md) |
| CIDAR annotation: phases, workflow, template | [ANNOTATION_PHASES.md](ANNOTATION_PHASES.md) · [ANNOTATION_WORKFLOW.md](ANNOTATION_WORKFLOW.md) · [ANNOTATION_TEMPLATE.md](ANNOTATION_TEMPLATE.md) |
| Title-processing methodology | [TITLE_PROCESSING_METHODOLOGY.md](TITLE_PROCESSING_METHODOLOGY.md) |
| Disk-method coverage and gaps | [DISK_METHODS_MATRIX.md](DISK_METHODS_MATRIX.md) · [DISK_METHODS_GAPS.md](DISK_METHODS_GAPS.md) |
| GS/OS improvement guide | [GSOS_IMPROVEMENT_GUIDE.md](GSOS_IMPROVEMENT_GUIDE.md) |
| Debugging-hardening status | [DEBUGGING_HARDENING_STATUS.md](DEBUGGING_HARDENING_STATUS.md) |
| Phase tracker | [PHASE_TRACKER.md](PHASE_TRACKER.md) |
| Reproduced defect write-ups | [bugs/](bugs/) |
| ROM annotation knowledge base | [rom-knowledge-base/](rom-knowledge-base/) |
| Project vision and scope | [VISION.md](VISION.md) |
| GS/OS enhancement roadmap | [GSOS_ENHANCEMENT_ROADMAP.md](GSOS_ENHANCEMENT_ROADMAP.md) |
| CIDAR annotation master record | [ANNOTATION_MASTER.md](ANNOTATION_MASTER.md) |
| Where a given file lives | [FILE_LOCATION_MAP.md](FILE_LOCATION_MAP.md) |
| Community announcement draft | [COMMUNITY_POST_DRAFT.md](COMMUNITY_POST_DRAFT.md) |
| CIDAR methodology, ADRs, campaign ledgers | [cidar/](cidar/) |
| This index's own pointer file | [INDEX.md](INDEX.md) |

## Directory Structure

Ledger **DOC-11**. Every tracked subdirectory appears here, and every top-level
`docs/*.md` appears in Quick Navigation above. `scripts/check_docs_index.py`
(CTest `docs_index`) fails if either stops being true, so this list cannot quietly
fall behind the tree again — it was 12 links against 687 files when the audit
measured it.

```
docs/
├── api/                    # OWNED API REFERENCE, re-authored from facts
│   └── toolbox/            # Toolbox calls, one file per tool set (INDEX.md)
│
├── rom/                    # ROM REFERENCE for romiigs (README.md)
│   ├── bank_fc/  bank_fd/  bank_fe/  bank_ff/
│   └── .../components/     # Per-component docs
│
├── rom-knowledge-base/     # ROM annotation knowledge base (romiigs AI context)
├── hardware/               # HARDWARE REFERENCE (INDEX.md); iigs/ for IIgs-only
├── guides/                 # USER GUIDES (setup, troubleshooting)
├── design/                 # ARCHITECTURE and design documents
├── reference/              # TOOL REFERENCE (INDEX.md): expressions, environment
├── bugs/                   # Reproduced defect write-ups, one file per defect
├── cidar/                  # CIDAR methodology, ADRs, distillation campaign
├── legal/                  # Provenance and IP audits
└── archive/                # HISTORICAL research and reference (INDEX.md)
```

### Maintainer records and `archive/`

Maintainer ledgers, handoffs and agent instructions are kept in the private development repository. This public tree keeps the user, design, API, ROM and legal documentation.

`archive/` holds historical research about the subject matter: Apple systems, ROM archaeology and historical equates. It is reference material, not a maintainer ledger.

### GS/OS source material

Apple GS/OS source listings are not part of this public repository. The owned Toolbox API pages remain under `api/toolbox/`.

## Documentation Types

### API Reference (`api/`)
- **Purpose:** Function signatures, parameters, return values, error codes
- **Quality:** Comprehensive for toolbox, work-in-progress for GS/OS
- **Consumers:** Developers, toolchain users

### ROM Reference (`rom/`)
- **Purpose:** Address tables, entry points, equates, component boundaries
- **Quality:** Partial coverage, being enhanced
- **Consumers:** romiigs (docs tab, AI annotation), ROM hackers

### Hardware Reference (`hardware/`)
- **Purpose:** Memory map, I/O registers, softswitch documentation
- **Quality:** Partial, needs enhancement
- **Consumers:** Low-level developers, emulator authors

## romiigs Integration

### Docs Tab Sources
The romiigs docs tab pulls content from:
- `api/toolbox/` - Toolbox function documentation
- `rom/bank_*/` - ROM component documentation
- `hardware/` - Hardware reference

### AI Annotation Context
AI annotation uses these for context:
- `api/toolbox/` - Function descriptions for toolbox calls
- `rom/` - Address maps and equates

## Related Resources

### JSON ROM Definitions
Machine-readable definitions in `romiigs/resources/rom_definitions/` — a full
catalog of 24 JSON files plus `BANK_DOCUMENTATION.md` (per-bank variant notes:
5 unique $FE variants, 7 unique $FF variants):
- Per-ROM definitions: `alpha.json`, `bt.json`, `rom01.json`, `rom03.json`,
  `rom03_tenspeed.json`, `rom04.json`, `rom04_prototype12.json`
- Per-bank definitions across variants: the full four-bank sets for the 256KB
  ROMs — `rom03_bank_fc.json` … `rom03_bank_ff.json` and
  `rom04_bank_fc.json` … `rom04_bank_ff.json` — plus the Alpha / BT / ROM01 /
  Tenspeed `*_bank_fe.json` / `*_bank_ff.json` counterparts
- `bank_catalog.json` - Combined bank fingerprint / metadata catalog

### Extracted Symbols
Symbol tables extracted from Apple firmware and GS/OS sources are not part of this public repository. romiigs does not load them at runtime.

## Tracking Completeness

Open documentation gaps are tracked in the private development repository.

## Standards & Planning

- Annotation format spec (13-dimension): [ANNOTATION_TEMPLATE.md](ANNOTATION_TEMPLATE.md)
- Documentation structure: see the [Directory Structure](#directory-structure) above
- Annotation template: [ANNOTATION_TEMPLATE.md](ANNOTATION_TEMPLATE.md)

## Contributing

1. Read [CONTRIBUTING.md](../CONTRIBUTING.md).
2. Follow the existing format in the target directory (annotation docs follow `ANNOTATION_TEMPLATE.md`).
3. Update `STATUS.md` after adding docs.
