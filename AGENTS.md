# AGENTS.md

Guidance for contributors and coding agents working in this repository.

Rosetta Toolchain is a cross-platform development toolchain and source-recovery system for the Apple IIgs (65816), Apple IIe/IIc (65C02) and Apple II/II+ (6502). It is MIT licensed. The current version is **3.2.2**.

The toolchain has **13 command-line tools** and **4 shared libraries**. The documented test inventory is **992 CTest registrations**, including the two optional Python suites.

992 registered | 979 distinct commands | 2 optional Python suites

Linux configures 989 of those registrations when `romiigs_core` dependencies (`pytest`, `tomli-w`) are installed (988 without them). The other four are the two optional Python suites and two Windows-only platform tests. Some registered tests skip with a declared reason when an optional licensed input or the private oracle checkout is absent. A skip is not a pass.

## Current state, next steps and rules (2026-12-29)

### Current state

- Rosetta Toolchain v3.2.2 was published on 2026-12-29 at 6:40 AM CST. Tag `v3.2.2` points to `79d0f13` on the public repository's `main` branch.
- CI run [52517416475](https://github.com/BradHawthorne/rosetta/actions/runs/52517416475) (12 jobs) and Release run [52520248277](https://github.com/BradHawthorne/rosetta/actions/runs/52520248277) were both green. The release has 5 assets.
- Recent public history:
  - `c25de32`: v3.2.0.
  - `27b0afa`: fixes from the v3.2.0 audit.
  - `8fd32b6`: v3.2.1.
  - `eff74d3`: fixed the stale `acc_in_a` value after a fused division, signed-char mask casts, and the size of `-Os` multiplication by 256 (`x*256`).
  - `9a17a78`: stopped division fusion from moving past pointer reads and writes of the dividend. In the accumulator generator, `dp_of` maps `PC_LAP` through `dp_param`; the stack generator declines fusion when the dividend's address is taken.
  - `de381ef`: restored safe stack fusion by allowing address nodes used only as direct assignment destinations, including the quotient store and local initialization. The decimal example is 251 bytes and 2,690 cycles.
  - `79d0f13`: v3.2.2.
- The independent audits' regression cases are in `cciigs_audit_miscompiles` (`apps/cciigs/tests/test_audit_miscompiles.py`) and the related compiler tests.

### Next steps

1. Nonblocking: the `-Os` cost model for multiplying by a power of two ignores frame cost and narrower helper routines. `gx*4UL` is 27 bytes inline versus 21 bytes through a call.
2. RosettaGFX core waits for the maintainer's go-ahead. Send p2nux the ioctl shapes first.
3. Boot `hwproof.2mg` on the real ROM 3 Apple IIgs with the maintainer at the bench. v3.2.x has been verified only in emulation and simulation.
4. Repin p2nux's GS/NUX to v3.2.2 after the maintainer approves.

### Rules for every agent

- Use Brad Hawthorne <brad@hawthorne.net> as author and committer. Do not add `Co-Authored-By` trailers.
- Stage only explicit file paths. Never use `git add -A` or `git add .`. Do not use `git stash`, `git reset` or `git commit --amend`.
- Do not commit `.po` or `.2mg` files. Never commit untracked files owned by other contributors or agents: `apps/asmiigs/Include.Symbols`, `apps/asmiigs/tests/Include.Symbols`, `apps/cciigs/tests/test_acc_calldrop.py`, `apps/deasmiigs/tests/Include.Symbols`, `docs/design/LLVM_IIGS_PROPOSAL*.md`.
- Never touch `external/GSOS_6.0.1_source`. Read-only use through `GSOS_SRC` is allowed.
- Never push the private development tree to the public origin.
- Every new CTest registration must use `${ROSETTA_TEST_WRAP}`.
- Do not mask skips or lower ratchets.
- Builds must have 0 warnings. Run `python scripts/check_provenance.py --root .` and `python scripts/check_agent_docs_pair.py --root .`; both must pass. Keep the counts in `CLAUDE.md` and `AGENTS.md` in sync wherever both exist.
- Release flow: bump the version everywhere and date `CHANGELOG.md`; wait for green CI; create an annotated tag `vX.Y.Z` with the message `Rosetta Toolchain vX.Y.Z`; the Release workflow creates a draft; publish it with `gh release edit`. Pushing, tagging and publishing require the owner's approval.

- Build and test: `cmake -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build build --parallel 8`, `ctest --test-dir build -j 8 --output-on-failure`. Use `-R` to select tests, for example `-R "cciigs_w4b_divmod32|cciigs_audit_miscompiles"`.
- Windows MSVC: use `--config Release` when building and `-C Release` with CTest, and include `platform_test_launcher`. For a release, also run `ctest -R "provenance|agent_docs|tool_versions|ctest_coverage|runtime_abi_contract|rt_public_entries|docs_index|platform_test_launcher|version"` with the test directory and configuration.
- Linux ASan/UBSan: `cmake -B build-asan -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_C_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g"`, then build and test the affected tests.

## Build and test

A C11 compiler and CMake 3.16 or newer build the tools. The test suite also needs Python 3.

~~~sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
~~~

Documentation and provenance gates:

~~~sh
python3 scripts/check_public_hygiene.py --root .
python3 scripts/check_provenance.py --root .
python3 scripts/check_docs_index.py --root .
python3 scripts/check_agent_docs_pair.py --root .
python3 scripts/check_orca_compat.py --layer stdlib/orca-compat --sigdb data/sigdb.tsv
python3 scripts/check_no_private_paths.py --root .
~~~

Compiler warnings must stay at zero. Check a clean build log with `scripts/check_build_warnings.py`.

## Rules for changes

- Add a test that fails before a bug fix and passes after it.
- Do not lower a ratchet, and do not hide a failure with `WILL_FAIL`, `DISABLED`, or a masked skip.
- Update documentation in the same change when behaviour, flags or file formats change.
- Do not commit build products, disk images (`.po`, `.2mg`, `.dsk`, `.woz`), credentials, or local machine paths.
- Text files use LF line endings, as set in `.gitattributes`.
- Keep `AGENTS.md` counts in step with `platform/include/rosetta_version.h` and the registered test suite. `scripts/check_agent_docs_pair.py` checks those facts.

## Independent implementation and provenance rule

Rosetta Toolchain is an independently written, MIT-licensed implementation compatible with ORCA, MPW IIGS and APW syntax. Compatibility means it accepts and produces the documented syntax and formats; no Apple or Byte Works source code is copied into the repository. Some `stdlib` interface files are tagged `MODE-S` (interface facts verified against reference sources during authoring), so do not describe the repository as a strict legal clean-room where `MODE-S` was used.

- Do not paste source, comments, manuals or header text from Byte Works ORCA, Apple APW, Apple MPW IIGS, or Apple firmware and GS/OS sources.
- Keep implementation wording original, backed by observed behaviour, published syntax documentation, and Rosetta Toolchain's own tests. Document any `MODE-S` interface provenance accurately.
- Do not add Apple or Byte Works reference material, binaries or extracted symbol dumps to this repository.
- Record provenance in [NOTICE.md](NOTICE.md). The compatibility audit is [docs/legal/ORCA_MPW_APW_IP_AUDIT.md](docs/legal/ORCA_MPW_APW_IP_AUDIT.md).

Some assembler byte-diff gates compare against Apple reference files that are not in this repository. They look under `ROSETTA_ORACLE_DIR`, a private checkout with the same relative layout those files had under `validation/references/`. When `ROSETTA_ORACLE_DIR` is unset, those gates skip with a declared reason.

Licensed GS/OS 6.0.1 sources and ORCA libraries are located at run time through `GSOS_SRC` and `ORCA_AINCLUDE`. See [docs/reference/ENVIRONMENT.md](docs/reference/ENVIRONMENT.md).

## Where to read next

- [README.md](README.md) and [docs/guides/QUICKSTART.md](docs/guides/QUICKSTART.md)
- [CONTRIBUTING.md](CONTRIBUTING.md)
- [docs/RELEASE_3.0.md](docs/RELEASE_3.0.md)
- [docs/README.md](docs/README.md)
- [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md)

The active remediation ledger, `AUDIT_2026-08-28_LEDGER.md`, is kept with the private development history and is not part of this public repository.
