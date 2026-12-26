# Third-party provenance and trademarks

Rosetta is MIT-licensed; see [`LICENSE`](LICENSE). Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>.

This file records the repository's provenance audits: the original 2026-08-29 audit
(ledger **DOC-12**) and the 2026-12-25 **ORCA / MPW IIGS / APW IP audit** documented
in full at [`docs/legal/ORCA_MPW_APW_IP_AUDIT.md`](docs/legal/ORCA_MPW_APW_IP_AUDIT.md).

## Trademarks and non-affiliation

ORCA is a trademark of its owner (Byte Works). Apple, APW (Apple Programmer's
Workshop), and MPW (Macintosh Programmer's Workshop) are trademarks of Apple Inc.
Rosetta is an independent implementation compatible with ORCA, MPW IIGS, and APW
syntax. It is not affiliated with or endorsed by Byte Works or Apple.

Tool names (`asmiigs`, `linkiigs`, etc.) are kept for familiarity (owner decision,
2026-12-25); they are Rosetta's own tools, not Apple's or Byte Works'.

## Finding

No tracked source file in this repository carries Byte Works copyright headers or
third-party license text outside `LICENSE`. Measured 2026-12-25 across tracked files:
- **ORCA / Byte Works / Westerfield / ORCALib / ORCACDefs references:** 727 files
- **MPW / MPW IIGS references:** 515 files
- **APW / Apple Programmer's Workshop references:** 169 files
- **Apple copyright mentions:** 136 files (mostly historical attribution in `docs/api/`
  and `PROVENANCE:` notes in `stdlib/primitives/`).

The 2026-12-25 audit found and fixed verbatim vendor comment prose that had leaked into
generated compatibility files despite earlier claims to the contrary:
- `data/equates.tsv`: 703 rows matched Byte Works `AInclude/E16.*` comments (plus 1
  vendor typo). All 704 rows were replaced with concise Rosetta-owned factual labels,
  reducing exact vendor comment matches (>=8 chars) and 5-word n-gram overlaps to 0.
- `interfaces/owned/orca/` (shipped in release archives): regenerated from cleaned
  `data/equates.tsv`; vendor comment matches (>=18 chars) dropped from 515 across 28
  files to 0.
- `apps/cciigs/include/` and `apps/pciigs/include/` (source repo): regenerated from
  cleaned `data/equates.tsv`; vendor comment matches (>=18 chars) dropped from 524 /
  1,032 to 7 / 2 generic short phrases (`/* size in bytes */`, `scroll bar color table`).
- `stdlib/orca-compat/` (shipped in release archives): `scripts/gen_orca_compat.py`
  previously preserved vendor comment glosses and vendor ordering in 76 of 79 files.
  Updated to discard vendor comments, omit raw unreduced vendor lines, label headers
  "ORCA syntax compatible", and sort canonically; vendor comment matches (>=18 chars)
  dropped to 0 and identical ordering dropped to 19/80 (alphabetical overlap only).

## Apple material (internal reference / test oracle — never packed in releases)

- **`validation/references/`** — Apple firmware source (`serial/*.aii`,
  `atalk_port7/*.aii`) and shipped Apple binaries (`serial.expected.bin`,
  `Port7.expected.omf`). Nothing compiles them; they serve as external byte-diff
  oracles. Excluded from release archives by `scripts/package_release.py`.
- **`docs/api/gsos/`** (84 pages, 28 mentioning Apple copyright) and
  **`docs/api/toolbox/source/`** (58 pages, 2 mentioning Apple copyright) —
  annotation pages referencing GS/OS 6.0.1 / Toolbox sources. Excluded from release
  archives.
- **`apps/romiigs/resources/extracted_symbols/`** (~6.1 MB JSON symbol extracts) —
  excluded from binary release archives (`romiigs` is not packaged by
  `package_release.py`).

The four class (d) oracle paths listed above are excluded from this public
repository and from its history. They remain only in the private development
repository, which is not this repository. The oracle byte-diff gates look for
them under `ROSETTA_ORACLE_DIR` and skip with a declared reason when that
private checkout is not supplied. See `docs/legal/PUBLIC_RELEASE_AUDIT.md`.

## `apps/asmiigs/include/sigdb_gen.h`

Generated fact tables (call numbers, dispatcher addresses, field offsets and widths —
each with one correct value). Verified by the `sigdb_no_vendor_text` CTest gate
(ledger **DOC-14**). `apps/asmiigs/data/orcacdefs/` is not tracked.

## `platform/src/getopt.c`

A 215-line `getopt` / `getopt_long` for MSVC, compiled only under `#ifdef _MSC_VER`.
- Its structure resembles **neither** widely-copied implementation: glibc's is roughly
  1,200 lines built around `struct _getopt_data` and `__nextchar`; the BSD one is
  roughly 450 lines with `optreset`, `PRINT_ERROR` and `IDENTICAL_INTERPRETATION`.
  None of those identifiers, and no fragment of either, appears here.

Authorship, established 2026-12-25 by the owner: the file is original Rosetta work.
Every version of Rosetta was developed with AI coding agents under the owner's
direction, and this file came out of that work like the rest of the tree; no outside
implementation was copied. That is not verifiable from git history alone, as the file is
already present in the 2026-07-22 initial commit, so the record rests on the owner's
statement and on the structural comparison above. It is covered by the repository
`LICENSE` on the same footing as the rest of the tree.

The dead duplicate `apps/asmiigs/src/getopt.c` (byte-identical after line 7, claiming
"public domain") was deleted and is guarded by `scripts/check_provenance.py`.

## Reference documentation

The material under `docs/api/toolbox/` (outside `source/`), `docs/rom/`, and
`docs/archive/` records recovered facts (call numbers, offsets, structure layouts).
Validation inputs that are *not* owned (licensed GS/OS 6.0.1 and Byte Works ORCA
sources) are **not** in this repository; they are located at run time through
`GSOS_SRC` and `ORCA_AINCLUDE`, and those gates report CTest skips when absent. See
`docs/reference/ENVIRONMENT.md`.
