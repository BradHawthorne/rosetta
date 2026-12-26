# Workspace Organization

Running the toolchain's assemble / link / test loops (`asmiigs`, the `testiigs`
harness, and runtime checks) scatters small disposable outputs across the repository
root. This document defines a safe, repeatable, dry-run-first cleanup workflow so that
`git status` stays limited to real source and documentation changes.

## Goals

- Keep genuine source and docs changes visible in `git status`.
- Sweep disposable root-level test outputs into one dedicated, git-ignored artifact folder.
- Remove Python cache directories (`__pycache__/`) that add noise.
- Never touch in-progress source work.

## Mechanism

Both targets are already declared in the repository `.gitignore`, but the cleanup handles
them differently — root artifacts are **moved** into a git-ignored destination (which is
what removes them from `git status`), while `__pycache__/` directories are **deleted in
place** (they are already git-ignored, so deleting them clears local filesystem noise
rather than changing `git status`):

| Target | `.gitignore` entry | Handled by cleanup |
| --- | --- | --- |
| `validation/artifacts/root-output/` | `validation/artifacts/root-output/` | move destination (created on demand) |
| `__pycache__/` (any depth) | `__pycache__/` | removed in place |

The mover is `scripts/organize_workspace.ps1` (PowerShell). It is fail-loud
(`Set-StrictMode -Version Latest`, `$ErrorActionPreference = "Stop"`) and **dry-run by
default** — it only mutates the tree when passed `-Apply`.

### What it moves

Root-level files matching these globs are relocated (unchanged) into
`validation/artifacts/root-output/`:

```
test_*.omf          test_*.lst
testiigs_wrapper.omf   testiigs_wrapper.s
rt_tmp.*
tmp_*.s             tmp_*.json
```

### What it removes

Every `__pycache__/` directory found by a recursive scan of the repository, **excluding
anything under `.git/`**. These are byte-cache artifacts and are safe to delete; Python
regenerates them on next import.

The script matches only these known patterns. It does **not** delete source files,
documentation, or feature work, and it makes no other changes.

## Standard Cleanup Workflow

```
   organize_workspace.ps1            organize_workspace.ps1 -Apply
   ┌───────────────────┐             ┌────────────────────────────┐
   │ DRY-RUN (default) │  inspect →  │ APPLY                      │  verify →  git status --short
   │ report counts +   │             │ move root artifacts,       │
   │ list candidates   │             │ remove __pycache__ dirs    │
   └───────────────────┘             └────────────────────────────┘
```

1. **Dry run** — report only, no changes:
   - `pwsh -File scripts/organize_workspace.ps1`
   - Prints the count of matched root artifacts and `__pycache__` directories, then lists
     each candidate path so you can confirm before acting.
2. **Apply** — perform the moves/removals:
   - `pwsh -File scripts/organize_workspace.ps1 -Apply`
   - Creates `validation/artifacts/root-output/` if needed, moves the matched files there,
     removes the `__pycache__` directories, and reports final counts.
3. **Re-check** — confirm the tree is clean:
   - `git status --short`

## Notes

- The cleanup script only moves the known root artifact patterns above and removes
  `__pycache__/` directories; it does not delete source files, docs, or feature work.
- Because both targets are git-ignored, a clean run leaves `git status` showing only real
  changes.
- The dry-run default is intentional: always inspect the report before running `-Apply`.
