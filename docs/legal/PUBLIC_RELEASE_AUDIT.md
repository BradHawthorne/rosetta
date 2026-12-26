# Public release audit (Rosetta)

This page records the public-repository state of Rosetta v3.0.0. It does not
change repository visibility, tags, branches or GitHub settings.

Related: [ORCA_MPW_APW_IP_AUDIT.md](ORCA_MPW_APW_IP_AUDIT.md), [NOTICE.md](../../NOTICE.md).

## Clean-slate public repository

The public repository is a new history with one root commit. It was exported
from the private development repository and then polished. The private
development repository keeps the full reference material, maintainer ledgers
and agent handoffs, and it is not this repository.

Removed from this public tree, and absent from its history because the history
starts here:

- `validation/references/`
- `docs/api/gsos/`
- `docs/api/toolbox/source/`
- `apps/romiigs/resources/extracted_symbols/`
- `CLAUDE.md`, `docs/internal/` and `.claude/`
- stale worktree dirty-map snapshots under `validation/`

Kept: the toolchain sources, tests, owned API and ROM documentation, guides,
design notes, historical `docs/archive/` research, legal audits, `LICENSE`,
`NOTICE.md`, `CONTRIBUTING.md`, `CODE_OF_CONDUCT.md`, and the GitHub issue and
pull-request templates. Root `AGENTS.md` is a public contributor guide.

The four oracle byte-diff gates stay registered. When the private oracle
checkout is not supplied, they skip with exit 77 and a message naming
`ROSETTA_ORACLE_DIR`. Set that variable to a private checkout that contains
`validation/references/` before configuring, so the baked reference paths and
the runtime check agree.

## Benchmark scorecard

Scores are out of 10 for each angle. The earlier private-tree polish moved the
score from 15/30 to 23/30. The remaining gap was the class (d) oracle files in
the tree and in history, plus internal documents and local machine paths.

| Angle | Private tree after polish | Clean-slate public tree | What changed |
|---|---:|---:|---|
| First-time user | 8 | 9 | Public README, quick start, license, notices and guides stay. The documentation index now describes only directories that exist here. |
| Compiler / retro engineer | 8 | 9 | Contributor guide, templates and gates stay. Oracle gates declare a skip instead of disappearing when the private references are absent. |
| Compliance and IP | 7 | 10 | The four class (d) oracle paths are absent from the tree and from the new history. Maintainer-only agent files are absent. Local machine paths were removed from tracked files. |

Total: 23/30 on the polished private tree, 28/30 on this clean-slate public
tree. The remaining points are owner actions outside the tree: GitHub
description, topics, wiki and projects settings, and the decision to replace
the private remote history. Those are not done by this repository.

## Checks

- `scripts/check_public_hygiene.py` checks every tracked markdown link, every
  tracked text file for local machine paths and credential patterns, the
  absence of the four oracle paths in the tree and in git history,
  and the community files plus `scripts/package_release.py`.
- `scripts/check_provenance.py`, `scripts/check_docs_index.py`,
  `scripts/check_agent_docs_pair.py` and `scripts/check_no_private_paths.py`
  remain part of the gate set.
- Release archives already omitted the oracle paths. `scripts/package_release.py`
  still copies only the install tree, the top-level license and notice files,
  and `interfaces/`.

## GitHub metadata still waiting on the owner

Read-only state observed on 2026-12-25, before any publish step:

| Item | Current |
|---|---|
| Visibility | PRIVATE |
| Description | empty |
| Topics | none |
| License detected by GitHub | MIT |
| Wiki | enabled |
| Projects | enabled |
| Default branch | main |
| `ranches | `main` only |
| Releases | none |
| Tags | none |

No push, force-push, tag, or GitHub settings change is part of this audit.
