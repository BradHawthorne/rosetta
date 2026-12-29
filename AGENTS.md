# AGENTS.md

Guidance for contributors and coding agents working in this repository.

Rosetta Toolchain is a cross-platform development toolchain and source-recovery system for the Apple IIgs (65816), Apple IIe/IIc (65C02) and Apple II/II+ (6502). It is MIT licensed. The current version is **3.1.0**.

The toolchain has **13 command-line tools** and **4 shared libraries**. The documented test inventory is **983 CTest registrations**, including the two optional Python suites.

983 registered | 973 distinct commands | 2 optional Python suites

Linux configures 976 of those registrations when `romiigs_core` dependencies (`pytest`, `tomli-w`) are installed (975 without them). The other four are the two optional Python suites and two Windows-only platform tests. Some registered tests skip with a declared reason when an optional licensed input or the private oracle checkout is absent. A skip is not a pass.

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
