# Disk Utility Method Gaps

Gap inventory for `diskiigs` / `libdisk`: it maps each Apple II disk-access method to the
toolchain's current command surface and states what is proven versus planned. Two columns
are tracked:

- **Observed** — whether the method appears in the heuristic scan of the analysis title
  corpus (companion: [DISK_METHODS_MATRIX.md](DISK_METHODS_MATRIX.md)). This is a
  provenance signal about the corpus, **not** a capability signal.
- **Coverage** — what `diskiigs` / `libdisk` actually implement today, exercised by
  `apps/diskiigs/tests/test_diskiigs_cli_regression.py` plus the WOZ CRC and
  WOZ2 bit-count ctests.

For canonical project-wide status and the remediation backlog, see:
- [STATUS.md](STATUS.md) — the `diskiigs` / `libdisk` status section.
- internal/AUDIT_REMEDIATION.md — active remediation ledger.

> **Currency note.** The coverage below reflects the CLI surface *after* the first
> implementation pass of the mitigation plan
> (internal/DISK_GAPS_FULL_MITIGATION_PLAN.md).
> The `rwts-*`, `protect-scan`, `preserve-copy`, `softswitch-scan`, `smartport-*`,
> `img2-*`, and `shk-*` command families now exist and are regression-tested; the
> remaining work is depth / acceptance-criteria, not missing commands.

## Coverage matrix

Coverage tiers: **supported** = lossless/complete path with regression coverage;
**partial** = command exists but the method's depth (variant framing, density model,
protection taxonomy) is incomplete; **analysis** = static/heuristic scanner only, no
extraction or reconstruction.

| Method | Observed | Coverage | `diskiigs` command(s) |
|--------|----------|----------|------------------------|
| ProDOS | yes | supported | `info` `list` `stat` `extract` `extract-all` `add` `add-forked` `delete` `rename` `mkdir` `create` `format` `make` `convert` |
| DOS 3.3 | yes | supported | `dos33-info` `dos33-list` `dos33-extract` `dos33-extract-all` `dos33-convert` |
| DOS 3.2 | yes | supported | `dos32-info` `dos32-list` `dos32-extract` `dos32-extract-all` `dos32-convert` |
| RWTS | no | partial — heuristic profile + best-effort extract | `rwts-scan` (profile JSON; non-zero unless `--best-effort`) `rwts-extract` |
| Nibble | yes | supported — 6-and-2, 5-and-3, scan, csv / sector-csv, export | `nib-info` `nib-scan` `nib-extract-track` `nib-convert` |
| GCR | no | partial — 6-and-2 and 5-and-3 codecs; no generalized variant-framing engine | (via `nib-*` / `woz-*`) |
| Interleave / Skew | no | supported — order detection, auto output order | (via `*-convert`, `--order dos\|prodos\|auto`) |
| Half-track / Quarter-track | no | partial — quarter-track-aware heuristic selection + scan; no full density model | (via `woz-scan`) |
| Disk II softswitch | yes | analysis — static `C0E0`–`C0EF` access-timeline scan | `softswitch-scan` (binary / asm / trace; JSON) |
| Copy protection | yes | partial — weak-bit / anomaly profile + preservation copy | `protect-scan` (JSON) `preserve-copy` (WOZ; refuses lossy unless `--allow-lossy`) |
| SmartPort / block device | no | supported — partition info, extraction, build, verify | `smartport-info` `smartport-extract` `smartport-build` `smartport-verify` |
| WOZ (1.0 / 2.0) | no | supported — decode / convert / scan, csv / sector-csv / export, raw bits & tracks | `woz-info` `woz-scan` `woz-extract` `woz-extract-track` `woz-convert` |
| NIB image | no | supported — decode / convert / scan, csv / export | `nib-info` `nib-scan` `nib-extract-track` `nib-convert` |
| 2MG / 2IMG | no | supported — info / convert / repack; routes `2mg` `po` `dsk` `do` `nib` | `img2-info` `img2-convert` `img2-repack` |
| NuFX / ShrinkIt (SHK / SDK) | — | supported — list / extract with full LZW-1/2, Unix-12/16, Squeeze, RLE decode | `shk-info` `shk-list` `shk-extract` |
| Format / create | yes | supported | `create` `format` `make` |

## Maturity tiers at a glance

```
supported  ProDOS · DOS 3.3 · DOS 3.2 · Nibble · Interleave/Skew · WOZ · NIB · 2MG ·
           SmartPort · NuFX/ShrinkIt · Format
partial    RWTS (profile + best-effort extract) · GCR (no variant framing) ·
           Half/Quarter-track (no density model) · Copy protection (weak-bit/anomaly only)
analysis   Disk II softswitch (static access-timeline scan)
```

## Remaining gaps (depth, not missing commands)

- **GCR** — generalized variant framing (prolog / epilog variants, sync-run handling,
  confidence-scored field recovery) beyond fixed 6-and-2 / 5-and-3.
- **Half / quarter-track** — a real track-density model with overlap windows and
  confidence-ranked candidate selection, replacing the current heuristic.
- **Copy protection** — extend `protect-scan` past weak-bit / anomaly detection to
  long/short-track, phantom / duplicate-sector, and checksum / epilog taxonomies.
- **RWTS** — harden `rwts-extract` logical-file reconstruction when catalog structures
  are absent but RWTS patterns are recoverable.
- **Disk II softswitch** — promote `softswitch-scan` from a static access-timeline to
  inferred drive / phase-transition reconstruction with risk flags.

Acceptance criteria and a fixture-corpus contract for each item are specified in
internal/DISK_GAPS_FULL_MITIGATION_PLAN.md.

## Analysis-corpus provenance

The **Observed** column is derived from the heuristic method scan in the companion matrix
([DISK_METHODS_MATRIX.md](DISK_METHODS_MATRIX.md) / `DISK_METHODS_MATRIX.json`, generated
2026-02-11). Hit counts are per-title, per-method, from disassembly / source scans and are
heuristic — they indicate where a method *appears* in the analysis corpus, not decode
certainty. Representative titles per observed method:

- **ProDOS** — Apple Backup II 1.0.1 (44); Back It Up III (10)
- **DOS 3.3** — Copy5 3 + Test FDU (5); Locksmith 5.0 rev C (2); Back It Up III (1)
- **DOS 3.2** — Copy5 3 + Test FDU (2); Back It Up III (1)
- **Nibble** — Copy5 3 + Test FDU (2); Back It Up III (1)
- **Disk II softswitch** — Apple Backup II 1.0.1 (1)
- **Copy protection** — Back It Up III (1)
- **Format** — Copy5 3 + Test FDU (6); Locksmith 5.0 rev C (1)

RWTS, GCR, Interleave/Skew, Half-track, SmartPort, WOZ, NIB image, and 2MG show no corpus
hits — these are format / hardware methods the toolchain implements independently of the
analysis corpus.

> **Provenance.** These counts are the product of our own disassembly analysis, not of any
> Apple source. [`scripts/build_disk_methods_matrix.py`](../scripts/build_disk_methods_matrix.py)
> heuristically scans each title's `disassembly/` (or `source/`) text in the private
> `archaeology/utility/disk/` title-fixture corpus and records the per-method occurrence
> counts. That corpus is a **private title-fixture set absent from the public checkout**, so
> the numbers cannot be regenerated from public sources; only the owned, generated
> derivatives — [`DISK_METHODS_MATRIX.md`](DISK_METHODS_MATRIX.md),
> `DISK_METHODS_MATRIX.json`, and this file — ship in the public tree.

## Suggested next steps

- **Done** — NuFX / ShrinkIt decode now covers Squeeze, LZW-1/2, and Unix-12/16 compress
  variants (`shk-*`); the earlier "add NuFX/ShrinkIt fixtures" note is closed.
- Expand quarter-track and skew heuristics into a density model for protected NIB / WOZ
  images.
- Execute the remaining depth items of the mitigation blueprint in
  internal/DISK_GAPS_FULL_MITIGATION_PLAN.md
  (protection taxonomy, GCR variant framing, softswitch state reconstruction) and land the
  fixture-corpus acceptance contract.
