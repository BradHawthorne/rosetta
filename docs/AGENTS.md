# Repository Guidelines

This file orients contributors and coding agents working in the Project Rosetta
toolchain: a 65816 / Apple IIgs cross-development suite (assembler, linker, C and
Pascal compilers, resource compiler, disk tools, and the CIDAR source-recovery
engine). Every claim below is verified against the live tree; keep it that way.

## Project Structure & Module Organization

The tree is grouped by role: compiled command-line tools live under `apps/`, shared
libraries under `libs/`, and generated/owned interface facts under `interfaces/` and
`data/`.

```
rosetta/
├── apps/                 # 13 command-line tools (one add_subdirectory each)
│   ├── asmiigs/          #   65816 macro assembler (MPW/ORCA-M syntax)
│   ├── linkiigs/         #   OMF linker (relocation, archives, ExpressLoad)
│   ├── deasmiigs/        #   CIDAR source-recovery engine (51 C modules)
│   ├── reziigs/          #   Rez resource compiler
│   ├── diskiigs/         #   ProDOS / disk-image tool (2mg/po/dsk)
│   ├── dumpiigs/         #   record-level OMF object dumper
│   ├── fesextract/       #   GS/OS front-end-surface extractor + contract linter
│   ├── cciigs/           #   C compiler (C89..C23) → libcg
│   ├── pciigs/           #   Pascal compiler (ISO 7185 + ORCA ext) → libcg
│   ├── lspiigs/          #   language server (drives tools/vscode-rosetta)
│   ├── runiigs/          #   emulator launcher
│   ├── rosetta-cli/      #   unified `rosetta` CLI dispatcher (single main.c)
│   └── romiigs/          #   PySide6 ROM explorer/editor (Python, no C target)
├── libs/                 # 4 shared libraries
│   ├── lib65816/         #   CPU model, OMF read/write, simulator
│   ├── libcg/            #   p-code IR → 65816 code generator (cc/pc backend)
│   ├── liblink/          #   relocation, archives, ExpressLoad segments
│   └── libdisk/          #   ProDOS / disk-image container access
├── interfaces/owned/     # owned ORCA E16/M16 toolbox equates (generated facts)
├── apps/cciigs/include/  #   iigs/*.h — owned C headers (tbox.h = 1,275 protos)
├── data/sigdb.tsv        # owned toolbox signature DB (1,329 rows) — the #68 source
├── stdlib/               # re-authored assembly runtime + libraries (see below)
├── templates/            # `rosetta new` project skeletons: boot cda nda sys16 tool
├── platform/             # cross-platform C compat shims (include/, src/)
├── tools/                # Python archaeology tools + tools/vscode-rosetta extension
├── scripts/              # validation / archaeology utility scripts
└── docs/                 # consolidated reference documentation
```

Notes and non-obvious placements:
- **`pkgiigs` and `testiigs` are NOT built executables.** They are aspirational roles
  whose jobs are already covered elsewhere: packaging by ad-hoc workflows, test-running
  by CTest. There is no separate `pkgiigs`/`testiigs` binary and no `rosetta pkg`
  subcommand.
- **Assembly runtime** lives in `stdlib/runtime/`: `rt.s` (5,620-line ORCA-compatible
  runtime), `crt0.s` (79-line C startup), and `rt_fixed.s` (1,453-line 16.16
  fixed-point drop-in for SANE floating point, selected with `-ffixed`; it shares the
  `~FADD`/`~Sin` symbol names so it links without source changes). The default SANE
  path uses real 80-bit Extended arithmetic via FP816, not stubs.
- **Assembly assets:** libraries and macros under `stdlib/` (`math/`, `graphics/`,
  `gsos/`, `toolbox/`, `string/`, …), the shared macro file `stdlib/rosetta.macros.asm`,
  and shared includes/equates under `stdlib/include/` (`iigs.equ`, `apple2.equ`,
  `prodos.equ`, C headers). There is no top-level `includes/`, `sysincl/`, `include/`,
  or `src/` — platform compat sources live under `platform/`.
- **Tests** live alongside each module: `apps/<tool>/tests/`, `libs/<lib>/tests/`.
- **GUI/IDE:** `apps/romiigs/` (Python/PySide6) and `tools/vscode-rosetta/` (VS Code
  extension backed by `lspiigs`).

## Build, Test, and Development Commands
- Configure/build (CMake, C11): `cmake -B build -DCMAKE_BUILD_TYPE=Release` then
  `cmake --build build`. Executables land under `build/apps/<tool>/` and
  `build/libs/<lib>/`.
- Windows MSVC generator example: `cmake -B build -G "Visual Studio 17 2022" -A x64`.
- Run the C/C++ + assembly test suite: `cd build && ctest --output-on-failure`. The
  full serial gate is **201 registered, 201 passing** (measured 2026-08-29, serial). Two of them are the GS/OS + ORCA source-corpus gates, which need licensed trees this repository cannot ship: without `GSOS_SRC` and `ORCA_AINCLUDE` they exit 77 and CTest records `Skipped`, so a green run on a bare checkout says nothing about them. See *What the test suite actually reports* in `AGENTS.md` for the qualifications behind the bare number. (some tests skip-gracefully without their
  private fixtures). Run serial in CI; `asmiigs_determinism` is a `-j` parallel flake.
- The unified CLI dispatcher is `build/apps/rosetta-cli/rosetta` (add it to PATH as
  `rosetta`). It provides `rosetta new <template> <name>` (from `templates/`) and
  forwards `asm`, `link`, `rez`, `disasm`, `cc`, `pc`, `disk`, `run`, and `lsp` to the
  matching tool. Assembly test blocks (`.s`) are registered as CTest cases — run them
  through `ctest`, not a standalone runner.
- romiigs (Python): `cd apps/romiigs && pip install -e ".[dev,ai]"` then `pytest`
  (use `pytest -m "not ollama"` to skip AI-backed tests). romiigs is ~74,500 Python
  LOC with ~1,260 `def test_` functions; its pytest suite is registered as ctest gates
  (`romiigs_core` fast, `romiigs_gui` slow).

## Coding Style & Naming Conventions
- C code targets C11 and uses 4-space indentation with K&R braces; follow the
  surrounding file.
- Functions/variables are `snake_case`; types typically end in `_t`; macros are
  `UPPER_SNAKE_CASE`.
- No repo-wide formatter is enforced; keep diffs minimal and consistent with the local
  module style.
- Assembly sources follow MPW/ORCA-M-compatible syntax; keep label and macro naming
  consistent with nearby code.

## Testing Guidelines
- Prefer adding tests alongside existing suites (`test_*.c`, `test_*.s`, `*_test.s`).
- Use `ctest` for C/C++ suites; assembly `.s` test blocks are exercised as CTest cases
  (the `testiigs` role is covered by CTest, not a separate binary).
- The compiler back ends are proven end-to-end: the `cciigs` → `asmiigs` → OMF pipeline
  has ~191 e2e cases and the `pciigs` pipeline has 201.
- When fixing defects, add a regression test in the closest matching test folder.

## Commit & Pull Request Guidelines
- Commit messages are short, imperative (e.g., "Add...", "Fix..."); conventional
  prefixes like `feat:`, `test:`, `docs:` appear--use them when helpful.
- PRs should include a clear summary, tests run, and linked issues. Add screenshots for
  UI changes in `apps/romiigs/` or `tools/vscode-rosetta/`.
- The canonical version is `3.0.0`. Version bumps are owner-gated: do not change
  `CMakeLists.txt` `VERSION` or `platform/include/rosetta_version.h` in a routine PR.

## Configuration & Validation Notes
- Tool paths are configured via `rosetta.toml` (see `rosetta.toml.example`): a
  `[toolchain]` table with an optional `bin_dir` plus per-tool overrides (`asmiigs`,
  `linkiigs`, `reziigs`, `deasmiigs`, `runiigs`, `lspiigs`).
- `RUNIIGS_BOOT_IMAGE` sets the default bootable `.2mg` image for `runiigs`.

## CIDAR Source Recovery Pipeline (deasmiigs)

`deasmiigs` implements **CIDAR** (Context-Informed Disassembly and Automated Recovery),
a multi-pass source-recovery engine across **51 C11 modules** (50 in `src/`, plus
`src/hw/io_patterns.c`). Given a raw Apple II / IIgs binary it recovers structured,
reassemblable assembly source with named functions, hardware equates, string detection,
and branch annotations. Key areas:

- **Core analysis** (`disasm.c`, `cfg.c`, `dataflow.c`): flow tracing, CFG
  construction, reaching definitions. Developed across 19 documented iterations
  (65+ defects fixed; see `CHANGELOG.md`).
- **Equate/symbol system** (`luma_equates.c`, `prodos8.c`, `symbol_lookup.c`,
  `output.c`): hardware-I/O, ROM, zero-page, and constant equate substitution with
  grouped EQU-block emission.
- **Name inference** (`name_inference.c`): pattern-based function naming from hardware
  access, ROM calls, opcode patterns, and caller/callee propagation. On the ABM test
  binary (Muse Software, 1980) this contributes to the recovery's 5/5 quality-dashboard
  score.
- **Inline param detection** (`disasm.c`, phases 1–6): `TSX`+`LDA $0103,X` idiom
  detection with trampoline chaining, variable-length string params, and a convergence
  loop.
- **Data typing** (`strings.c`, `output.c`): high/low-ASCII string detection, typed
  directives (DB/DW/DS/ASC), jump-table and pointer-table rendering.
- **Output** (`output.c`): function summaries, branch-condition comments, section
  headers, a quality-metrics dashboard, and `--clean` mode.
- **Validation**: byte-identical round-trip (disassemble → reassemble with `asmiigs` →
  binary compare) is proven across the CIDAR stress corpus — 10/10 binaries scoring
  5/5 on the quality dashboard, with the ABM binary at 5/5.

### CIDAR development workflow
1. Make changes in `apps/deasmiigs/src/` (C11).
2. Build: `cmake --build build`.
3. Run on a binary, e.g.
   `build/apps/deasmiigs/deasmiigs binary.bin --cpu 6502 --format binary --load 0x0800 --entry 0x0800 --apple2-rom --equates --clean --quality-report -o recovered.s`
4. Round-trip validate: assemble `recovered.s` with `asmiigs`, extract the object
   image, and binary-compare with the original (`deasmiigs <file> --validate` drives
   this for OMF inputs).
5. Review output quality: check naming, equate substitution, string detection, and data
   typing against the quality-report dashboard.

## Archaeology & Utility Scripts

Two directories hold Python helpers. `tools/` holds the game-data archaeology and
interface-generation tools; `scripts/` holds validation/utility scripts.

`tools/` (Python):
- `u3_roster.py`, `u3_bestiary.py`, `u3_map.py` — Ultima III roster / bestiary / map
  viewers and editors.
- `mh_tools.py` — Mystery House data extractor (messages, rules, graphics, rooms).
- `cidar_annotate.py` — CIDAR annotation management (stats, validation, export, rename).
- `gen_tbox.py` — generate the owned cciigs toolbox headers from `data/sigdb.tsv`.
- `verify_sigdb.py` — validate the owned toolbox signature database.

`scripts/` (Python):
- `analyze_binary.py` — classify and summarize an unknown Apple II binary.
- `extract_sprites.py` — extract and visualize Apple II shape tables.
- `extract_sound.py` — extract sampled / synthesized sound data.
- `generate_equates.py` — generate `.equ` include files from the equate sources.
- `omf_compare.py` / `omf_image_diff.py` — diff two OMF objects / linked images
  record-by-record.
- `roundtrip_test.py` / `archaeology_validate.py` — run round-trip validation, or
  batch-score CIDAR recovery over a corpus.

## Active Development Areas

- **CIDAR pipeline** (`apps/deasmiigs/`): source-recovery engine, 19 iterations
  complete. Future work: generalization to additional Apple II binaries and macro
  recovery.
- **C compiler** (`apps/cciigs/`): C89/C99/C11/C23 targeting 65816 via the shared
  `libcg` code generator; functionally complete and e2e-proven (~191 pipeline cases).
- **Pascal compiler** (`apps/pciigs/`): ISO 7185 Pascal + ORCA-compatible extensions
  targeting 65816 via `libcg`; functionally complete and e2e-proven (201 pipeline
  cases).
- **Owned interfaces** (`interfaces/owned/`, `apps/cciigs/include/iigs/`, `data/`):
  ORCA E16 equates and C headers are generated from owned facts in `data/sigdb.tsv`
  (call numbers/offsets are facts, re-authored, not copied). The ORCA and C emitter
  arms are the shipped MVP; the struct-width resolver and Rez/Pascal emitter arms are
  planned.
- **romiigs** (`apps/romiigs/`): Python/PySide6 ROM explorer/editor with AI-assisted
  annotation via Ollama and ROM5 support.

## See Also
- `docs/README.md` — documentation index and entry points.
- `docs/REFERENCE.md` — tool-by-tool reference.
- `docs/ANNOTATION_TEMPLATE.md` — annotation format conventions (documentation structure
  is indexed in `docs/README.md`, above).
