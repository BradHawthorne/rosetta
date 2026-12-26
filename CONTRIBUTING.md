# Contributing to Rosetta

Thanks for helping improve Rosetta, the Apple II / IIgs development toolchain and source-recovery system. Bug reports, fixes, tests and documentation corrections are all welcome. Please follow the [Code of Conduct](CODE_OF_CONDUCT.md).

## Build and test

A C11 compiler and CMake 3.16 or newer build the tools. The test suite also needs Python 3.

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Before opening a pull request, also run the documentation and provenance gates:

```sh
python3 scripts/check_agent_docs_pair.py --root .
python3 scripts/check_docs_index.py --root .
python3 scripts/check_provenance.py --root .
python3 scripts/check_orca_compat.py --layer stdlib/orca-compat --sigdb data/sigdb.tsv
python3 scripts/check_public_hygiene.py --root .
```

Some gates compare against licensed Apple GS/OS 6.0.1 sources or Byte Works ORCA libraries. Those inputs are not in this repository. When they are absent the gates skip with a declared reason; see [docs/reference/ENVIRONMENT.md](docs/reference/ENVIRONMENT.md). A skip is not a pass: say which gates skipped.

Do not lower a test ratchet, and do not hide a failure with `SKIP_RETURN_CODE`, `WILL_FAIL`, `DISABLED`, or a masked skip.

## What a change should include

- A test that fails before the fix and passes after it, when the change is a bug fix.
- Documentation updated in the same change when behaviour, flags or file formats change.
- No stray files, build products, or disk images (`.po`, `.2mg`, `.dsk`, `.woz`).

## Coding conventions

- C11 for the tools, Python 3 for scripts and tests.
- Keep compiler warnings at zero. `scripts/check_build_warnings.py` fails on any compiler warning in a clean GCC or Clang build log.
- Text files use LF line endings, as set in `.gitattributes`.
- Match the style of the file you are editing.

## Intellectual property and provenance rule

Rosetta Toolchain is an independently written, MIT-licensed implementation; see [LICENSE](LICENSE). Contributions are accepted under the same license.

Rosetta Toolchain is compatible with ORCA, MPW IIGS and APW syntax. Compatibility means Rosetta Toolchain accepts and produces the documented syntax and formats; no Apple or Byte Works source code is copied into this repository. Because some `stdlib` interface files are tagged `MODE-S` (interface facts checked against reference sources during authoring), we do not describe the project as a strict legal clean-room where `MODE-S` was used.

- Do not paste source, comments, manuals or header text from Byte Works ORCA, Apple APW, Apple MPW IIGS, or Apple firmware and GS/OS sources.
- Keep implementation wording original, backed by observed behaviour, published documentation of the syntax, and Rosetta Toolchain's own tests. Document any `MODE-S` provenance accurately.
- Do not add Apple or Byte Works reference material, binaries or extracted symbol dumps to the tree.
- Record third-party provenance in [NOTICE.md](NOTICE.md). The audit of the compatibility files is [docs/legal/ORCA_MPW_APW_IP_AUDIT.md](docs/legal/ORCA_MPW_APW_IP_AUDIT.md).

ORCA is a trademark of its owner (Byte Works). Apple, APW and MPW are trademarks of Apple Inc. Rosetta is not affiliated with or endorsed by Byte Works or Apple.

## Reporting problems

Open a [bug report](https://github.com/BradHawthorne/rosetta/issues/new?template=bug_report.md) or a [feature request](https://github.com/BradHawthorne/rosetta/issues/new?template=feature_request.md). Include the Rosetta version (`--version`), host OS, and a small source file that shows the problem.
