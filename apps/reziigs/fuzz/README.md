# reziigs libFuzzer harness

Coverage-guided fuzzing for the reziigs Rez resource compiler, per
[`docs/design/DEBUG_ROADMAP.md`](../../../docs/design/DEBUG_ROADMAP.md)
Iteration 8 (fuzz testing, per tool).

The harness in [`fuzz_rez_parse.c`](fuzz_rez_parse.c) drives untrusted
bytes straight into the parser entry point:

```c
/* apps/reziigs/src/parser.c */
bool rez_parse(rez_file_t *rf, const char *source, size_t length,
               const rez_options_t *options);
```

`rez_parse` is an internal symbol — `rez.h` exports the public API
(`rez_file_create` / `rez_file_free` / `rez_compile` / `rez_add_resource`
/ `rez_find_resource` / `rez_write_resource_fork` / `rez_write_applesingle`
/ `rez_write_binary` / `rez_get_error`) but not the parser entry point — so
the harness forward-declares it and links against the reziigs object code
directly. Each fuzz iteration
allocates a `rez_file_t`, parses the fuzzer buffer, and frees — memory and
addressability bugs surface under AddressSanitizer.

## Status

- **Proven:** `fuzz_smoke` (a truncation + byte-flip mutator,
  [`scripts/fuzz_smoke.py`](../../../scripts/fuzz_smoke.py)) runs in the
  ctest gate (`ctest -L fuzz`, ~30 s, Python3-gated). It gives partial
  crash-mode coverage on the Windows/MSVC build path where libFuzzer is
  unavailable. It seeds from `docs/source/corpus` (override with the
  `ROSETTA_CORPUS_DIR` env var); on a clean checkout that seed corpus is
  absent, so the test prints `SKIP` and passes without fuzzing.
- **Wired but off-by-default:** the libFuzzer harness has a real CMake
  target (`fuzz_rez_parse`, plus a `reziigs_lib` static library) gated
  behind **three** conditions (see `apps/reziigs/CMakeLists.txt`):
  `-DREZIIGS_BUILD_FUZZER=ON`, a Clang toolchain, **and** an existing
  corpus directory — the `option()`/target live inside an
  `if(EXISTS "${REZIIGS_CORPUS_DIR}")` block, so `corpus/rez` (or a
  `-DREZIIGS_CORPUS_DIR=<dir>` override pointing at an existing directory)
  must be present or the target is never defined. It builds as a
  compile-smoke so the entry point stays link-clean as the parser
  evolves; it is **not** run in CI.
- **Planned:** campaign-scale, coverage-guided runs. MSVC libFuzzer
  support is limited, so sustained fuzzing is a Linux/Clang path (WSL,
  devcontainer, or a future Linux CI runner).

```
                 in-gate (today)              real coverage (clang)
   corpus  ──►  fuzz_smoke.py  ──┐        ┌──  fuzz_rez_parse (libFuzzer)
   (.r)         trunc+byteflip   ├─►  rez_parse()  ◄─┤   +ASan
                                 ┘        └── coverage-guided mutation
                                      │
                                   crash?  ──►  minimize ──► fixture ──► CTest
```

## Build (Linux / Clang, via CMake)

The canonical build turns on the fuzzer option with a Clang compiler.
`reziigs_lib` compiles `lexer.c parser.c types.c output.c encoder.c` —
everything but `main.c` (libFuzzer supplies its own `main`). `encoder.c`
must be included: `parser.c` calls `rez_encode_body` /
`rez_template_add_field` / `rez_template_free`, which are defined only
there, so leaving it out fails to link with undefined symbols.

The fuzzer target is also nested under `if(EXISTS "${REZIIGS_CORPUS_DIR}")`,
so a corpus directory must exist (default `corpus/rez`, or point
`-DREZIIGS_CORPUS_DIR=<dir>` at one) or the target is never configured:

```bash
# From repo root
CC=clang cmake -B build_fuzz -G Ninja \
    -DCMAKE_BUILD_TYPE=Debug \
    -DREZIIGS_BUILD_FUZZER=ON \
    -DREZIIGS_CORPUS_DIR=$PWD/corpus/rez
cmake --build build_fuzz --target fuzz_rez_parse
```

This links `-fsanitize=fuzzer,address` and produces
`build_fuzz/apps/reziigs/fuzz_rez_parse`.

### Manual build (no CMake)

Compile the parser sources directly against the harness — list the
sources explicitly rather than globbing objects, to avoid pulling in
`main.o` (libFuzzer supplies its own `main`). `encoder.c` **is**
required — `parser.c` depends on `rez_encode_body` /
`rez_template_add_field` / `rez_template_free`, defined only there:

```bash
clang -g -O1 -fsanitize=fuzzer,address \
    -I apps/reziigs/include \
    -I platform/include \
    -I libs/lib65816/include \
    apps/reziigs/fuzz/fuzz_rez_parse.c \
    apps/reziigs/src/lexer.c \
    apps/reziigs/src/parser.c \
    apps/reziigs/src/types.c \
    apps/reziigs/src/output.c \
    apps/reziigs/src/encoder.c \
    libs/lib65816/src/*.c \
    -o fuzz_rez_parse
```

## Run

```bash
mkdir -p corpus
# Seed from real .r files (e.g. the reziigs test inputs and Types.r)
cp path/to/rez-corpus/*.r corpus/
./fuzz_rez_parse corpus/ -max_total_time=600 -print_final_stats=1
```

## Crash workflow

Per [`docs/design/DEBUG_ROADMAP.md`](../../../docs/design/DEBUG_ROADMAP.md)
section **D4** — every crash becomes a permanent regression fixture. No
exceptions. The cost of a fixture is ~5 minutes; the value compounds
forever.

1. **Minimize** — `./fuzz_rez_parse -minimize_crash=1 crash-XXXX`
   (or `afl-tmin`).
2. **Diagnose** — one-sentence root cause.
3. **Fix**.
4. **Commit fixture** — copy the minimized input to
   `validation/fixtures/reziigs/crash_NNN_<short>.r`, add a CTest entry
   that runs reziigs over it expecting a clean exit.
5. **Log** in `validation/CRASHES.md` with date, tool, input, cause,
   fix commit, and test name.

`validation/CRASHES.md` and `validation/fixtures/reziigs/` do **not** yet
exist in the tree — per D4 they are established on the first real crash,
following the directory layout in the roadmap. Each fixture gets a CTest
entry so the gate fails if any fixture ever regresses.
