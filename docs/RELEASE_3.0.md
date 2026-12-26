# Rosetta 3.0.0 release: scope, triage and gates

Written 2026-12-16 for the first tagged release (target 2026-12-25).  This is the
release's own record: which parts are **production** and which are
**experimental**, the evidence behind each call, the known issues, and the local
oracle gate that stands in for the CI job that cannot see the licensed inputs.
User-facing steps are in [guides/QUICKSTART.md](guides/QUICKSTART.md).

## What the labels mean

- **Production**: the tool's main job is covered by tests that compare it with
  something outside Rosetta (Apple's GS/OS 6.0.1 source and shipped files, ORCA's
  libraries, a decompile/reassemble/relink round trip), those gates pass, and no
  severity 1 or 2 ledger item is open against it.  Behaviour changes after 3.0.0
  are bug fixes or are called out in the changelog.
- **Experimental**: ships in the archives and is tested, but its main job is not
  yet proven against an outside reference, or it has had no outside users.  Output
  may change between releases without notice.

## Triage

Test counts are CTest registrations on Linux (954 in all on 2026-12-16), matched
by label and name prefix; one test can count for several tools.  "Oracle" means
the comparison named in the evidence column.  Ledger IDs are in
internal/AUDIT_2026-08-28_LEDGER.md.

| Component | Class | Evidence | Known limitations |
|---|---|---|---|
| **asmiigs** (assembler) | Production | 325 tests. The GS/OS 6.0.1 corpus assembles and holds its blessed hashes in three scopes: 127 toolbox `.asm` modules, 95 of 100 toolbox `.a`/`.aii` modules, 96 GS/OS masters (local oracle run 2026-12-16, all passed). `byte_diff_serial` compares with Apple's shipped serial firmware binary. Shipped PRO.FST and TOOL015 bytes confirmed the A9 MULTIDEF fixes; ProBoot reassembles byte-identical to shipped PRODOS (gsos61 `owned/ProBoot`). No open S1/S2 item (ASM-252, ASM-253 fixed 2026-12-15). | 5 of the 100 toolbox `.a`/`.aii` modules still fail to assemble (allowed by the gate, not hidden). A duplicate definition is a MULTIDEF warning that keeps the first value, where MPW and ORCA reject it. MPW IIGS syntax compatible rules are cited from the MPW 3.0 manual and checked against corpus bytes; no MPW IIGS Assembler Reference was in reach. |
| **linkiigs** (linker) | Production | 89 tests by name, 113 by label. Links every module of the round-trip corpus (74 linked images in `deasmiigs_linked_roundtrip`); `linkiigs_lib_private_relexpr` pulls private symbols and expressions from Apple's GSOString.lib; `--mpw` mode (LNK-77) and `-s` strip (LNK-76) landed 2026-12-15. | No byte comparison against Apple's LinkIIGS output, because running Apple's tools is reserved (owner decision D5). A bare link (no `-t`) writes relinkable OMF with its symbol records, which GS/OS will not load; give `-t S16` (or another load type, $B3-$BD) or `--load-file` for a program. `--mpw` gives MPW IIGS syntax compatible linker behaviour (ExpressLoad unless `-x`). |
| **reziigs** (Rez compiler) | Production | 24 `rez_*` tests, 27 by label (`rez_types_r_codes`: Types.r type codes and Menu Manager flag names, ROS-4). The rFileMemo layout is measured from seven of Apple's shipped resource forks (REZ-20); Apple Rez `-d[efine]` (REZ-19); `diskiigs_reziigs_rfork_roundtrip`. | Two rFileMemo words with no documented meaning are written as zero; the memo date is written only when `SOURCE_DATE_EPOCH` is set. Mac-target Rez is out of scope (owner decision D3). Some template forms (rControlTemplate `switch` arms, rMenuItem/rStyleBlock/rAlertString bodies) were open in the 2026-10-26 register and were not re-measured for this release. |
| **diskiigs** (disk images) | Production for ProDOS, 2IMG and DOS 3.x images | 14 tests: ProDOS entry integrity, a full volume named with its block counts, timestamps, manifests, 2IMG overflow, WOZ CRC and bit-count clamp, 5-and-3 round trip, resource-fork round trip with reziigs. Used by the template build and package checks. | HFS is refused (`diskiigs_hfs_unsupported`). The preservation and analysis commands (`rwts-*`, `protect-scan`, `softswitch-scan`, `smartport-*`) have little coverage and should be treated as experimental. `create --bootable` writes Rosetta's own boot block (written from the documented boot protocol, not copied), which loads the first SYS file among the first 12 volume directory entries; it does not follow tree files or directory continuation blocks. ProDOS itself is not shipped. |
| **dumpiigs** (OMF dumper) | Production | 6 tests by name, 10 by label, and every relocation/expression gate reads objects through it (`omf_sites.py`), so its output is checked indirectly by hundreds of tests. Read-only. | Text format is for people; scripts should use the record fields, not column positions. |
| **deasmiigs** (disassembler) | Production for disassembly and OMF round trip; source-recovery and analysis features experimental | 115 tests. Oracle run 2026-12-16 with GS/OS source: `deasmiigs_linked_roundtrip` passes at its ratchet of 74 linked images identical, `deasmiigs_reloc_fidelity` and `deasmiigs_corpus_roundtrip` pass at their thresholds. DSM-140, the last round-trip defect, was fixed 2026-12-16. | The thresholds are ratchets, not 100%: some relocation records in data are still lost (DSM-32 is a recorded design limit). Name inference, pseudocode, CIDAR annotation and the optional `--ai`/Ollama assistance are heuristics. |
| **cciigs** (C compiler) | Experimental | 106 tests, ORCA C headers compile (`cciigs_orca_headers`), value harness on Rosetta's simulator. | COMP-04 is open: C floating point is not proven bit-exact against SANE, and no registered gate runs a compiled C program through the GS/OS loader in GSSquared (LOOPA-13). |
| **pciigs** (Pascal compiler) | Experimental | 22 tests, ORCA Pascal units (`pciigs_orca_units`). | Same COMP-04 gap as cciigs. Four Pascal P1 register rows (CodeGen.p, Parser.p, Scanner.p, uGlobals.p) were open on 2026-10-26. |
| **Runtime** (`stdlib/runtime`: `rt.s`, `crt0.s`, `rt_fixed.s`) | Experimental | 6 `rt_*` value tests, `runtime_abi_contract`, compiled-program value tests on the simulator. | Its users are the experimental compilers; SANE parity is COMP-04. `stdlib/wozix/core/float.s` defines the same `~F*` names and must not be linked with it. |
| **Owned interfaces** (`interfaces/owned`, `data/equates.tsv`) | Production | Generated from the owned fact table `data/equates.tsv`; `sigdb_no_vendor_text` guards the C signature database. | Constants and tool numbers only; no calling glue. |
| **Toolbox call macros** (`stdlib/toolbox/*.macros.asm`, `stdlib/gsos`) and the **`sys16`, `nda` and `tool` templates** | Production (since 2026-12-16 evening) | Generated from `data/sigdb.tsv` by `scripts/gen_toolbox_macros.py` (1273 macros, 38 files). `stdlib_toolbox_macros` checks every macro's bytes (result space, parameter order and size, call number, result pull), misuse errors and the known-issue-12 cases, and that `minimal_app.s`, the four templates and the template host assemble; `stdlib_gsos_macros` checks the GS/OS calls and wrappers. Run in GSSquared ROM 3: `minimal_app.s` (window drawn, Cmd-Q to the Finder); `sys16` (quits to the Finder); the template host loads `tool` as TOOL060 (Version $0100, Status 1, function 9 $5253: "OK") and opens and draws the `nda`. | Correct relative to `sigdb.tsv`, which is checked against the Toolbox Reference; only the calls the proofs make have run. The **`cda` template stays experimental at run time**: it builds and its header is checked, but GSSquared's key rail did not raise the Control-Open-Apple-Escape menu (not even the ROM's Control Panel), so no run reached it. Graphics/game macro libraries outside `stdlib/toolbox` are not in `rosetta.macros.asm` (name clashes) and stay experimental. |
| **rosetta** (CLI wrapper) | Production for `new` and `build` | `rosetta_new_scaffold`, `rosetta_template_build`, `rosetta_unicode_prefix`, `release_package` (four templates build from the staged package). | `rosetta run` and `rosetta lsp` hand off to experimental tools. |
| **lspiigs** (language server) | Experimental | 13 `lsp_*` protocol tests (framing, malformed input, fuzz, UTF-16 positions). | No editor integration is tested; no outside users. |
| **runiigs** (emulator launcher) | Experimental | Version and help checks only. | Depends on an emulator Rosetta does not ship; no gate launches one. |
| **fesextract** (GS/OS front-end-surface extractor) | Experimental | `fes_selftest`. | Needs the GS/OS source tree; a maintainer tool. |
| **romiigs** (ROM explorer, Python GUI) | Experimental, not in the binary archives | About 1,260 pytest tests (optional suites `romiigs_core`, `romiigs_gui`). | Distributed as source; no outside users yet. |
| **lib65816, liblink, libdisk** | Production as parts of the tools above | Tested through asmiigs, linkiigs, deasmiigs, dumpiigs and diskiigs. | Their headers ship in `include/` but are not a stable public API in 3.x. |
| **libcg** (compiler back end) | Experimental | Tested through cciigs and pciigs. | Same as the compilers. |

## Known issues in 3.0.0

1. **C and Pascal floating point (COMP-04).**  Not proven bit-exact against SANE,
   and no gate yet runs a compiled program under the GS/OS loader.  The compilers
   and runtime are experimental for this reason.
2. **Five toolbox `.a`/`.aii` sources do not assemble** (95 of 100).  The gate
   allows five failures and fails on a sixth.
3. **Duplicate definitions warn instead of failing.**  asmiigs reports MULTIDEF and
   keeps the first value; MPW and ORCA stop.
4. ~~Seven warnings when a template assembles.~~  Fixed 2026-12-16: the
   templates and `minimal_app.s` assemble with no warnings (generated macros, one
   definition per equate); `stdlib_toolbox_macros` checks it.
5. ~~Compiler warnings in a clean build.~~  Fixed 2026-12-16: the 100 distinct
   GCC warnings were triaged to none.  Several were real defects (asmiigs DPAGE wrote
   into const operand text; a signed/unsigned ORG compare; unchecked `fread`s;
   a CRLF short read left uninitialised text in deasmiigs; empty-name
   placeholders never printed); the rest were rewritten so the compiler can see
   they are safe, none silenced.  `scripts/check_build_warnings.py LOG` fails on
   any compiler warning; it accepts only glibc's link-time `tmpnam` note from
   eight test programs (they also build with MSVC, which has no `mkstemp`).
6. **Some gates cannot run on GitHub's runners.**  The GS/OS source, the ORCA
   libraries and GSSquared cannot be stored there; those gates skip in CI with a
   declared reason and run in the local release gate below.
7. **Two oracle gates skip even locally**: `asmiigs_corpus_external_oracle`
   needs Apple's shipped binaries under `ROSETTA_GSOS_REFERENCE`, and
   `asmiigs_gsos_common_equ_listing` needs Apple's own listing of common.equ.
8. **rFileMemo**: two words are zero, and the date is written only with
   `SOURCE_DATE_EPOCH`.
9. **diskiigs refuses HFS images**, and its preservation and analysis commands are
   lightly tested.
10. **romiigs is not in the binary archives.**
11. ~~The `--version` copyright line~~  Resolved 2026-12-25: the owner chose
    "Brad Hawthorne <brad@aii.gs>".  `LICENSE`, the `--version` line of
    asmiigs, linkiigs and deasmiigs (was "Copyright (c) 2025 Project Rosetta"),
    the README licence line and the project's own source copyright banners now
    all say "Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>".
12. ~~The toolbox call macros in `stdlib/toolbox` have wrong calls.~~  Fixed
    2026-12-16 evening: the macros are generated from `data/sigdb.tsv`
    (`scripts/gen_toolbox_macros.py`); `#expr` pushes a constant or address and a
    bare operand pushes the stored value, results go to an optional last
    argument, and too few arguments or an immediate destination is an assembly
    error.  The old faults (address-for-value pushes, reversed `_NewHandle`,
    `_AppendMenu` = MenuRefresh, invented calls, wrong GS/OS class numbers and
    part codes, a non-assembling `minimal_app.s`) fail `stdlib_toolbox_macros` /
    `stdlib_gsos_macros`.  Run-time proof: see the triage row.  The CDA template
    is the one piece not run (no Control-Open-Apple-Escape in GSSquared's key
    rail).
13. **A bare `linkiigs` link is not a load file.**  With no `-t`, `--load-file`,
    `-s`, `-apw` or `--mpw`, linkiigs writes a relinkable OMF that keeps its GLOBAL
    records, and GS/OS refuses to launch it with system error $110A.  Since
    2026-12-16 any load-file type given with `-t` ($B3-$BD: S16, RTL, EXE, PIF,
    TIF, NDA, CDA, TOL, DVR, LDF, FST) writes the load-file form, and the
    templates pass `-t`.  Before that, `-t $B3` alone still wrote the
    relinkable form; that is what the first cold boot of the hardware proof hit.
    `linkiigs --verify FILE` and `scripts/omf_load_records.py FILE` check a file.

## The local oracle release gate

A release is tagged only after this gate passes on the commit being tagged.

**Inputs**: a Release build of that commit, and on the machine running it:

| Variable | Points at |
|---|---|
| `GSOS_SRC` | the GS/OS 6.0.1 source tree (`external/GSOS_6.0.1_source`, git-ignored) |
| `ORCA_AINCLUDE` | the ORCA `Libraries` directory (with `AInclude`, `ORCACDefs`, `ORCAPascalDefs`) |
| `ROSETTA_GSOS_REFERENCE` | optional: Apple's shipped GS/OS binaries |
| `ROSETTA_EMULATOR_GSSQUARED` | optional: the GSSquared fork, for the three emulator gates |

**Command**, from the repository root:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel
ctest --test-dir build --output-on-failure          # the full suite first
GSOS_SRC=... ORCA_AINCLUDE=... python3 scripts/release_gate.py \
    --build-dir build --out release-gate-3.0.0.md --jobs 4
```

**Gates**, all in `scripts/release_gate.py`:

- *Required* (each must pass, not skip): `asmiigs_gsos_corpus`,
  `asmiigs_gsos_corpus_a`, `asmiigs_gsos_corpus_masters`,
  `asmiigs_corpus_orca_absent`, the four `asmiigs_env_gates_removed_*` tests,
  `linkiigs_lib_private_relexpr`, `deasmiigs_linked_roundtrip`,
  `deasmiigs_reloc_fidelity`, `deasmiigs_corpus_roundtrip`,
  `cciigs_orca_headers`, `pciigs_orca_units`.
- *Optional* (recorded, may skip when the input is absent):
  `asmiigs_corpus_external_oracle`, `asmiigs_gsos_common_equ_listing`,
  `cciigs_shape_gsos`, `lineprofile_dual`, `value_harness_dual`.

**Record**: the script writes `release-gate-3.0.0.md` with the version, the
commit, the date, which inputs were set, the SHA-256 of every tool binary it
tested, and each gate's result, plus the full CTest log beside it.  Paste that
report into the GitHub release notes.  The archives the release workflow builds
are separate binaries from the ones the gate tested; their checksums are in the
release's `SHA256SUMS.txt`, and both name the same commit in `--version`.

## Trademarks and non-affiliation

ORCA is a trademark of its owner (Byte Works). Apple, APW (Apple Programmer's
Workshop), and MPW (Macintosh Programmer's Workshop) are trademarks of Apple Inc.
Rosetta is an independent implementation compatible with ORCA, MPW IIGS, and APW
syntax. It is not affiliated with or endorsed by Byte Works or Apple.

See [`NOTICE.md`](../NOTICE.md) and [`docs/legal/ORCA_MPW_APW_IP_AUDIT.md`](legal/ORCA_MPW_APW_IP_AUDIT.md) for what was audited, what was rewritten, and what stays internal (never packed in release archives).

## Release checklist

1. CI green on the commit to be tagged (Linux, macOS, Windows MSVC and MinGW,
   sanitizers).
2. Full local suite green in Release and Clang ASan/UBSan.
3. Local oracle release gate passes on that commit; report saved.
4. Hardware proof done ([guides/HARDWARE_PROOF.md](guides/HARDWARE_PROOF.md)):
   passed in GSSquared (ROM 3) on 2026-12-16; the real ROM 3 IIgs boot is the
   owner's.  The Christmas 2026 showcase (`validation/xmas2026`: S16 app with
   resource-fork menus, NDA, user tool set TOOL061, Finder icon file, 320-mode
   demoscene) also boots and runs all four acts there (CTest
   `xmas2026_demo_builds` builds it).
5. `CHANGELOG.md` dated, `ROSETTA_VERSION_STRING` equal to the tag.
6. Owner tags `v3.0.0` and pushes the tag; the release workflow builds a
   **draft** release with the four archives and `SHA256SUMS.txt`.
7. Owner pastes the gate report into the draft and publishes it.
