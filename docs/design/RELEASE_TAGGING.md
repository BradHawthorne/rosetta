# Release Tagging Discipline

**Purpose:** every Rosetta release carries enough structured
information that users reporting regressions can bisect, and
maintainers can attribute observed behavior to specific code changes.

**Why it matters:** this is the backbone of the community feedback
loop. Without release tagging, a regression report of the form "my
build broke" is forensically expensive. With it, "it broke in
v2.3.2 but worked in v2.3.1" is actionable.

---

## Rosetta toolchain releases

### Versioning scheme

Semver 2.0.0: `MAJOR.MINOR.PATCH`.

- **MAJOR**: breaking changes to the toolchain's CLI, config format,
  or internal library APIs consumed by other tools (`lib65816`,
  `libcg`, `liblink`, `libdisk`).
- **MINOR**: new features, new directive / language support, new
  CLI flags that are backwards-compatible.
- **PATCH**: bug fixes, documentation updates, internal refactors
  with no user-visible behavior change.

### Version source of truth

The canonical version is defined in exactly two places, and a bump
must edit **both together**:

| Location | Field |
|---|---|
| `CMakeLists.txt` | `project(... VERSION 3.0.0)` |
| `platform/include/rosetta_version.h` | `ROSETTA_VERSION_STRING "3.0.0"` |

The current canonical version is **`3.0.0`** — the umbrella version,
defined once in `rosetta_version.h` (`ROSETTA_VERSION_STRING`) and once in
`CMakeLists.txt`. Tools surface it directly: `asmiigs`, `linkiigs`, and
`deasmiigs` each print a `Part of Project Rosetta Toolchain v3.0.0` line
from `ROSETTA_VERSION_STRING`. Some components additionally carry their own
per-component version string that does **not** track the umbrella (for
example `reziigs` reports `1.0.0`, and `lib65816_version()` returns
`2.0.0`), so the umbrella tag is authoritative and a release tag always
names the umbrella version, never a per-component string.

> **"v3" was the reorg name, now the version.** This third public-prep rebuild
> was referred to internally as "v3"; the maintainer approved shipping it publicly
> as the MAJOR bump to **`3.0.0`** (2026-07-15), so the first public release tag is
> `v3.0.0`. Any *further* MAJOR bump (and whether a publish resets history) remains
> a maintainer decision, flagged — not made unilaterally in a doc or tag.

### Tag format

`v{MAJOR}.{MINOR}.{PATCH}` at the commit being released.

Pre-release identifiers via `-rc{N}` suffix for release candidates
(`v3.0.0-rc1`) when needed.

### Release note requirements

Release notes live in **`CHANGELOG.md`** at the repo root, which follows
[Keep a Changelog](https://keepachangelog.com/en/1.0.0/) with an
`[Unreleased]` section that graduates to a dated `[MAJOR.MINOR.PATCH]`
heading at tag time. Every release tag must resolve to a CHANGELOG entry
containing:

1. Summary (one paragraph)
2. Changes since previous release, grouped by:
   - **Breaking** (for MAJOR bumps only)
   - **Added**
   - **Changed**
   - **Fixed**
   - **Deprecated** (noted; removal waits for next MAJOR)
3. Known issues carried forward
4. Commit range reference (for automated bisect)

Additive, flag-gated, default-OFF features (the tree's standing
compatibility contract — a default invocation stays byte-identical to
the prior release) belong under **Added**, with the enabling flag /
env var named so a bisector can toggle the new path on and off.

---

## Bisect-friendliness checklist

Before tagging a release:

- [ ] Every commit since the previous tag has a message that identifies
      which change (and, where relevant, which behavior-affecting fix)
      it implements
- [ ] `CHANGELOG.md` `[Unreleased]` enumerates every behavior-affecting
      change and is promoted to the new dated version heading
- [ ] **CTest is green at HEAD: `201/201`, run serial.** (`ctest -N`
      must report `Total Tests: 126`; `#6 asmiigs_determinism` is a
      `-j` parallel-ordering flake, so CI runs serial.) Fixture-gated
      scenarios that skip-gracefully on a clean checkout still count as
      pass.
- [ ] The `differential_harness` CTest scenario passes at HEAD (missing
      optional fixtures / stub emulators skip cleanly; a hard scenario
      failure blocks the tag)
- [ ] No unreviewed behavior-affecting changes are present in the tree
- [ ] Changelog links resolve (not dead)

---

## Bisect workflow (for community-reported regressions)

When a user reports "my build broke between v{N} and v{N+1}":

1. Enumerate the behavior-affecting changes landed in N+1 (from the
   `CHANGELOG.md` entry for that version)
2. Narrow to candidates that touch the subsystem(s) the report
   exercises (changelog cross-references make this tractable)
3. Check each candidate's notes for backward-compatibility gaps; for a
   flag-gated feature, first confirm whether the regression reproduces
   with the flag OFF (default) or only with it ON
4. Reproduce the user's scenario against a revert of each candidate
5. Identify the change introducing the regression
6. Either:
   - **Fix the change** (re-verify backward compatibility)
   - **Revert the change** (document why; add the reporter's pattern
     to known-blockers)
7. Land the regression fixture as a permanent CI scenario (see
   `scripts/differential/README.md`)

The goal is a bisect turnaround measured in hours-to-days, not weeks.

### The release → feedback flywheel

Tagging is one turn of a loop: each community-reported regression that
gets reproduced becomes a permanent CTest scenario, so the same defect
cannot ship twice.

```
   tag vX.Y.Z ──▶ CHANGELOG.md release notes ──▶ users
        ▲                                          │
        │                                          ▼
   land fix +                              regression report
   re-verify compat                               │
        ▲                                          ▼
        │                                  reproduce & bisect
   permanent CTest  ◀── register scenario ──┘  (narrow via changelog)
   scenario (green)     scripts/differential/
                        → differential_harness
```

A regression is only "closed" once its fixture is green in
`differential_harness`; from then on any future change touching that
code path has to keep it passing.

---

## References

- [`../../CHANGELOG.md`](../../CHANGELOG.md) — canonical release notes (Keep a Changelog + SemVer)
- [`../../ROADMAP.md`](../../ROADMAP.md) — milestone sequencing and release readiness
- [`../../scripts/differential/README.md`](../../scripts/differential/README.md) — differential test harness (`differential_harness` CTest scenario)
