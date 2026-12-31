# Changelog

All notable changes to Rosetta Toolchain will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Fixed

- CIDAR now uses the generated Toolbox database for pattern descriptions
  and call sites. The pattern for selector `$1515` now names DlgDelete.
  A preceding PEA can no longer name a call from a stack argument.
  Numeric call-site identifiers retain their existing encoding.
- The assembler rejects a repeated ordinary label under `--strict-symbols`,
  including a label defined by including the same source line twice in a
  single scope. Default assembly behavior is unchanged.
- Include searches on case-sensitive hosts resolve mixed-case directories
  in classic paths. Exact matches take priority. A directory or an ambiguous
  spelling cannot silently supply the contents of an include file.
- The assembler recognizes a 32-bit immediate split across consecutive
  typed PEA encodings within one macro. An isolated out-of-range word
  or a mismatched pair still produces a diagnostic.

## [3.2.2] - 2026-12-29

### Fixed

- Stack division fusion again combines unaliased divisions when every use
  of the dividend's address is the destination of a direct assignment,
  such as a local initialization or the quotient assignment.
- Division fusion preserves intervening reads and writes through pointers
  to the dividend in both code generators, including a parameter whose
  address is taken and a local whose address is taken earlier.
- After combining a remainder expression with a later division, the
  accumulator generator reloads the quotient for assignments and branches.
- Both generators preserve signed byte conversions in masks applied to
  right shifts of 32-bit values.
- In size and auto constant-multiply modes, 32-bit multiplication by a
  power of two, such as x * 256UL and 256UL * x, uses the same size
  comparison as other constant multiplies and calls the runtime when the
  inline shift is larger. Speed mode is unchanged.

## [3.2.1] - 2026-12-29

### Fixed

- The accumulator generator evaluates each 16-bit multiplication operand
  once when size optimization selects a runtime call.
- Adjacent division and remainder assignments to the same variable now
  preserve the second result for signed and unsigned 16-bit and 32-bit values.
- The stack generator now applies the byte mask after shifting right by
  16 bits and checks all 32 bits of a mask before selecting a byte or
  nibble extraction.
- The accumulator generator no longer narrows a long shifted right by 8 or
  16 bits to a single byte when the conversion target is a 16-bit type,
  such as (unsigned short)(x >> 8).

## [3.2.0] - 2026-12-29

### Fixed

- **Stack generator: `(uint8_t)(v >> 8k)` left a 32-bit stack slot.** The
  Wave 4g byte extraction skipped the conversion to byte, and that conversion
  also dropped the high word. The slot stayed four bytes wide, so later
  arguments were displaced and a function could return to the wrong address.
  GS/NUX `gs_mli_call` crashed a ProDOS 8 guest this way. The high word is now
  dropped, and a signed-char result is sign-extended. The accumulator
  generator's `(uint8_t)(v >> 16)` now masks the selected word to a byte.

### Changed

- **`~LBYTE32` is its own runtime segment**, not a secondary `ENTRY` inside
  `~LNIB32`, so packagers that resolve whole segments can find it.
- **`-finline-const-mul=speed|size|auto`.** `speed` is the `-O2` default and
  keeps the current inlining. `size` and `auto` inline a constant multiply or a constant
  divide/remainder sequence only when that sequence is no larger than the call. `-Os` and `-Oz`
  select `-O2` with `auto` unless the flag overrides it.
- **`size` and `auto` also drop specialized 32-bit constant divide/remainder
  helpers and the 16-bit `/7` and `/13` reciprocal helpers.** Those helpers are
  smaller at the call site, but their linked bodies are larger than the generic
  divide they sit beside. Generic unsigned 32-bit division and remainder under
  `size`/`auto` call compact IRQ-safe helpers `~UDIV32C` and `~UMOD32C`, which
  keep the IRQ-safe frame and omit the power-of-two fast path. Default `-O2`
  speed output is unchanged.

- **IRQ sweep is cheaper under ASan.** `--irq-sweep` restores only banks written
  since the snapshot, copies scalar CPU state instead of the bank-pointer table,
  and does not print the per-trial status, write set, or assertion lines. Coverage
  is unchanged: every instruction index is still tried. Snapshot allocations are
  released on every exit, including a failed save.

### Changed

- **Wave 4g (remaining GS/NUX constant multiply, 16-bit constant div/mod, byte/nibble extraction):**
  Both --gen=acc and --gen=stack now inline the remaining constant 32-bit
  multiplies, including *1000000 (gsh, net), *146097, and *365, plus the
  remaining constant 16-bit multiplies and widening 16x16 constant multiplies
  such as (long)a * 194. Shift distances in the multiply planner now include
  6, 7 and 9..15, and any other constant multiplier falls back to a binary
  shift-add sequence instead of ~UMUL32/~MUL32.
  Added IRQ-safe, bank-independent SP +0 helpers ~UDIVMOD7_16, ~UDIVMOD13_16
  and ~SDIVMOD5_16, with matching ~UMOD7_16 and ~UMOD13_16. The reciprocal
  helpers multiply with ~UMUL16X16. /12, /24 and /48 are composed from
  ~UDIVMOD3_16, and /80 from ~UDIVMOD5_16, each with a matching ~UMOD
  wrapper. Unsigned /7, /12, /13, /24, /48 and /80, and signed /5, are
  routed only because each is strictly faster than the generic 16-bit
  divide or remainder on every 16-bit input. /26, /105 and /153 are not
  routed: those reciprocal forms were slower than ~UDIV16/~UMOD16, so the
  helpers were removed. Each kept helper was checked against the generic
  16-bit divide or remainder for every 16-bit input.
  cciigs_rt_div_irq still injects an IRQ before every instruction index of
  every helper, but sim_runner now runs those offsets in one process
  (--irq-sweep), restoring the loaded state between trials.
  Constant byte and nibble extraction from 32-bit values, (x >> 8k) & 0xFF,
  (x >> 4k) & 0xF, and (uint8_t)(x >> 8k), now uses XBA and high-word
  loads in both generators instead of shift loops. Variable 32-bit right
  shifts whose count is a multiple of 8 or 4 and whose result is then masked
  to a byte or nibble, or converted to a byte, call the new ~LBYTE32 /
  ~LNIB32 helpers in --gen=acc. Unmasked variable shifts stay on ~LSHR32.
  Extended cciigs_rt_div_irq for the new helpers.

- **Wave 4f (8-bit multiply fast paths, word/byte-step shifts, 64-bit mul/div fast paths):**
  ~UMUL16X16 and ~MUL16X16 use an IRQ-safe 8-iteration path when either
  operand fits in 8 bits, swapping operands when needed, which nearly halves
  the dominant GS/NUX struct-stride multiplies without growing call sites.
  ~MUL16 and ~UMUL16 swap operands when b >= 256 and a < 256 so the
  early-exit loop finishes in at most 8 iterations. ~SHL32, ~LSHR32,
  ~ASHR32, ~SHL64, ~LSHR64 and ~ASHR64 move whole words and bytes
  before the 0..7 bit tail. ~MUL64 and ~UMUL64 have 16-bit operand fast
  paths for both operand orders, and ~DIV64 and ~MOD64 use the IRQ-safe
  64/16 word-skipping path already used by ~UDIV64/~UMOD64.
  Added cciigs_w4f_rt_fast and extended cciigs_rt_div_irq.

- **Wave 4e (signed constant div/mod, time divisors, generalized c_num fusion, fast 32-bit div/mod):**
  Added 19 IRQ-safe SP +0 helpers: signed 16/32-bit divmod and /10, %10,
  /3, %3 (~SDIVMOD16, ~SDIVMOD10_16, ~SMOD10_16, ~SDIVMOD3_16,
  ~SMOD3_16, ~SDIVMOD32, ~SDIVMOD10_32, ~SMOD10_32, ~SDIVMOD3_32,
  ~SMOD3_32) and unsigned /5, %5, /60, %60, %100
  (~UDIVMOD5_16, ~UMOD5_16, ~UDIVMOD60_16, ~UMOD60_16,
  ~UDIVMOD5_32, ~UMOD5_32, ~UDIVMOD60_32, ~UMOD60_32, ~UMOD100_32),
  sharing unsigned cores. Routed unsigned 16/32-bit /5, %5, /60, %60,
  %100, %400, /3600, /86400, /(3<<k) and /(10<<k), signed
  /10, %10, /100, /1000, /3 and %3, and inlined signed /2^k
  and %2^k. The 32/16 fast paths in ~UDIV32, ~UMOD32, ~UDIVMOD32,
  ~DIV32 and ~MOD32 keep the remainder in A with two-pass 16-bit word
  division, and ~UDIV32/~UMOD32 gained runtime power-of-two fast paths.
  Paired div+mod fusion now covers signed divisors, /5 and /60, and
  c_num-style mod+div fusion works across non-aliasing stores and counter
  increments. Fixed stale operand-offset comments in rt_core1.s.
  Added cciigs_w4e_sdiv_const and extended cciigs_rt_div_irq.

- **Wave 4d (64-bit codegen & runtime):** Inlined all 64-bit constant shifts (0..63, byte-shift + bit-shift), 64-bit constant bitwise ops (covering % 512 and % 4096), small constant 64-bit add/sub, and all signed/unsigned 64-bit compare-to-zero forms in gen.c; added IRQ-safe 64/16 fast paths in ~UDIV64/~UMOD64 (6.5x-11x faster for 16-bit divisors including /1000) and dedicated IRQ-safe SP +0 ~UDIVMOD10_64/~UMOD10_64 helpers (u64_div_10 9,512 -> 1,471 cycles, 6.47x faster).

### Added

- **Wave 4c 16-bit mul/div/mod and shift tuning (libs/libcg/src/gen_acc.c, gen.c, stdlib/runtime/rt_core1.s):**
  Added IRQ-safe, bank-independent SP +0 16-bit helpers ~UDIVMOD16,
  ~UDIVMOD10_16, ~UMOD10_16, ~UDIVMOD3_16, and ~UMOD3_16 (exact Hacker's
  Delight reciprocals). Expanded 16-bit constant shift-add multiply inlining
  in both --gen=acc and --gen=stack, routed unsigned 16-bit /10, %10, /100,
  /1000, /(10<<k), /3, %3, /(3<<k), added signed power-of-2 divide inlining
  and paired 16-bit div+mod fusion in --gen=acc, and inlined 16-bit constant
  shifts (all counts masked & 15) plus simple-operand variable 16-bit shifts
  (e.g. 1 << n) in --gen=acc. Added cciigs_w4c_word_shift and extended
  cciigs_rt_div_irq for all five new helpers.

- **Wave 4b 32-bit divide/mod tuning (libs/libcg/src/gen_acc.c, gen.c, stdlib/runtime/rt_core1.s):**
  Added IRQ-safe, bank-independent SP +0 runtime helpers ~UDIVMOD32 (returns
  both quotient and remainder in place), ~UDIVMOD10_32 / ~UMOD10_32 and
  ~UDIVMOD3_32 / ~UMOD3_32 using exact Hacker's Delight shift-add reciprocals
  with 16-bit dividend fast paths. Routed unsigned /10, %10, /100, /1000,
  /(10<<k), /3, %3, and /(3<<k) through them in both --gen=acc and --gen=stack.
  Added paired div+mod fusion in --gen=acc (q = a/b; r = a%b -> ~UDIVMOD32 /
  ~UDIVMOD10_32 / ~UDIVMOD3_32) and c_num-style (x % 10; x /= 10) fusion in
  --gen=stack. Added cciigs_w4b_divmod32 and extended cciigs_rt_div_irq to
  fire IRQs at every instruction of all five new helpers.

- **Wave 4a 32-bit multiply tuning (libs/libcg/src/gen_acc.c, gen.c, stdlib/runtime/rt_core1.s):**
  Expanded constant 32-bit multiply shift-add inlining in both --gen=acc and
  --gen=stack to cover ((1<<d) +/- 1) << tz (d in 1..5, 8, 16), two-step
  factored odd products ({3,5,7,9} * {3,5,7,9} << tz, including *25/*100),
  negated small constants, general non-DP expressions, and struct array strides
  (12B, 20B, 24B, 48B, etc.). Added 16x16->32 range analysis in --gen=acc
  dispatching proven 16-bit operands to new IRQ-safe, bank-independent runtime
  helpers ~UMUL16X16 and ~MUL16X16 (SP + 0, in-place 4-byte result).
  Added cciigs_w4a_mul32 and extended cciigs_rt_div_irq to fire IRQs at
  every instruction of ~UMUL16X16 and ~MUL16X16.

### Fixed

- **32-bit divide/remainder IRQ safety (stdlib/runtime/rt_core1.s):** ~UDIV32,
  ~UMOD32, ~DIV32 and ~MOD32 kept their remainder (and, when signed, sign)
  scratch at direct-page offset <0 with D = S. The byte at address S is the
  one the next push writes, so a native-mode interrupt, which pushes PBR,
  PCH, PCL and P, overwrote the low remainder byte; on GS/NUX with timer IRQs
  enabled, seq printed corrupted numbers. The frame is now addressed from
  <1, so every scratch byte is above S. Sizes and cycles are unchanged
  (~UDIV32 172 B, ~UMOD32 172 B, ~DIV32 241 B, ~MOD32 234 B). Reported by
  GS/NUX. The other integer, shift, block-move, memory and string helpers in
  rt_core1.s and rt_core2.s were checked and do not touch address S or below.
  sim_runner gains IRQ injection (--irq-at-cycle, --irq-at-insn, --irq-every,
  --irq-window, --irq-vector) and a --check-below-sp checker, and the new
  cciigs_rt_div_irq test fires an IRQ before every instruction of each helper.

- **asmiigs INCBIN ranges:** an explicit length that runs past the end of the
  file is now a hard error naming the file, file size, offset and length,
  instead of silently including fewer bytes. Negative, out-of-range and
  overflowing offsets and lengths, empty arguments and extra arguments are
  also errors. An omitted length still reads to the end of the file.
- **stdlib sprite blits (stdlib/graphics/sprites.macros.asm):** _BlitMasked
  now keeps its scratch in a bank-$00 stack frame used as a direct page,
  making it reentrant and ROM-safe, and reads and writes through direct-page
  long pointers, so it assembles and works with any DBR. Partial masks now
  compute destination = (destination AND NOT mask) OR (source AND mask)
  (mask bit 1 = opaque), preserving transparent destination bits. _BlitRect,
  _ClearRect and _CalcSHRAddr use the same stack-based approach, all three
  drawing macros support odd widths, and they and _SpriteInit now store the
  actual bank byte of 24-bit pointers instead of the high word.

## [3.1.0] - 2026-12-28

### Changed

- **Smaller 32-bit division runtime (`stdlib/runtime`):**
  - `~UDIV32`, `~UMOD32`, `~DIV32` and `~MOD32` now address their operands
    in place: the direct page is pointed at the routine's stack frame, and
    the dividend and divisor are read and shifted in their own stack slots
    (DP-relative, so still bank-`$00` and independent of `DBR`) instead of
    being copied into frame scratch. The frame shrinks to the remainder
    (4 bytes unsigned, 6 bytes signed including the sign flag), and the
    quotient of `~UDIV32`/`~DIV32` is built directly in the result slot, so
    no final copy is needed. The 16/16 and 32/16 fast paths, bank
    independence, IRQ reentrancy (no static scratch) and RT-06
    (`~IOError := $8001`, result 0 on divide by zero) are unchanged.
  - Segment sizes: `~UDIV32` 195 -> 172 B, `~UMOD32` 187 -> 172 B,
    `~DIV32` 264 -> 241 B, `~MOD32` 249 -> 234 B; an applet linking both
    `~UDIV32` and `~UMOD32` drops from 382 B to 344 B.
  - Dropping the operand copies and the quotient copy also saves cycles
    (for example `~UDIV32` 12345/10 935 -> 878, 1000000/10 1792 -> 1735 on
    `sim_runner`, including the call harness).

- **Inline 32-bit comparisons & targeted 64-bit optimizations (`libcg`):**
  - Expanded accumulator-generator (`gen_acc.c`) coverage so word/wide direct-page
    locals/parameters (`PC_LOD`/`PC_LOP`) and string literals (`PC_LCA`) may wait
    on the stack across ternary (`?:`) joins (matching `acc_spine`), and allowed
    global/local/string addresses (`is_wide_v`) as operands of wide comparisons
    (`PC_EQU`..`PC_GEQ`, `PC_NOT`, `PC_FJP`/`PC_TJP`). Preserves `--shape=mpw`.
  - Replaced `JSL ~CMP32`/`~CMPU32` in the stack generator (`gen.c`) with inline
    32-bit comparisons (`EOR`/`ORA` for `==`/`!=`, `SEC`/`SBC` for `<`/`>=`,
    operand-swapped `SEC`/`SBC` for `>`/`<=`) plus constant-RHS specializations
    (including 2-byte signed `< 0`/`>= 0` and 6-byte `== 0`/`!= 0`) and direct
    `PC_FJP`/`PC_TJP` branch fusion, eliminating all compiler-emitted
    `~CMP32`/`~CMPU32` calls.
  - Added 64-bit (`long long`) constant folding, power-of-two strength reduction
    (`*`, unsigned `/`, unsigned `%`), and identity elimination in `optimize.c`,
    plus inline word-aligned 64-bit constant shifts (`0/16/32/48`) and 64-bit
    zero comparisons (`== 0`, `!= 0`, signed `< 0`/`>= 0`) with branch fusion
    in `gen.c`.
  - Added `cciigs_acc_cmp32` (`apps/cciigs/tests/test_acc_cmp32.py`) verifying
    signed/unsigned 32-bit comparisons across boundary values and contexts,
    `gen_acc` retention, and 64-bit optimizations on `sim_runner` across
    `-O0`, `-O2`, `--gen=acc`, and `--gen=stack`.
- **Bank-independent, IRQ-reentrant runtime & 16-bit fast paths (`stdlib/runtime`):**
  - Converted all 16/32/64-bit integer multiply/divide/modulo and 32/64-bit
    shift helpers, `~BLKMOV`, and the C heap/memory/string helpers
    (`~malloc`, `~malloc32`, `~free`, `~strlen`, `~strcmp`, `~strcpy`,
    `~memcpy`, `~memset`, `~memcpy32`, `~memset32`, `~MOVELEFT`,
    `~MOVERIGHT`, `~FILLCHAR`) in `rt_core1.s` and `rt_core2.s` from
    DBR-relative static scratch (`DS` / `LDA #_tmp / TCD`) to stack-framed
    bank-`$00` Direct Page scratch. Callers running with `DBR != $00` and
    preemptive IRQs can now link stock `rt.omf` directly without forking.
  - Added early-exit 16-bit operand fast paths to `~MUL32`/`~UMUL32` (both
    `b_hi == 0` and `a_hi == 0`, sharing unsigned two's-complement low-word
    multiplication) and 16/16 + 32/16 fast paths to `~UDIV32`/`~UMOD32`/
    `~DIV32`/`~MOD32`, plus fixed 17-bit/33-bit/65-bit remainder carry
    handling when the divisor high bit is set.
  - Added `cciigs_rt_reentrant` (`apps/cciigs/tests/test_rt_reentrant.py`)
    verifying all converted helpers on `sim_runner` with `DBR = $02`,
    `DP = $0420`, `--check-sp`, `--check-writes`, bank-crossing
    `~memcpy32`/`~memset32`, RT-06 divide-by-zero, and nested frames.
- **32-bit codegen optimizations (`libcg`):**
  - Constant-count 32-bit shifts (`<<`, unsigned `>>`, signed `>>`) are
    generated inline by both the accumulator generator (`gen_acc.c`) and the
    stack generator (`gen.c`), keeping the runtime's `count & 31` semantics:
    word and byte moves for 16 and above, an `XBA` byte shift for 8, unrolled
    shifts for small counts and a short counted loop for the rest.
  - 32-bit unsigned division and remainder by a power of two become a logical
    right shift and a mask. Signed division and remainder are unchanged.
  - 32-bit signed and unsigned multiply by 0, 1 or a power of two is reduced
    to zero, the operand or a shift. The accumulator generator also inlines
    `* 3` and `* 5` of an addressable operand and `* 65535` and `* 65537`;
    other constants stay on `~MUL32`/`~UMUL32` to keep code small.
  - 32-bit identity operations (`+ 0`, `- 0`, `| 0`, `^ 0`, shifts by 0,
    `* 1`, `/ 1`, `& 0xFFFFFFFF`) are removed by the IR optimizer, and direct
    local access now follows 32-bit shifts.

### Fixed

- The accumulator code generator now reloads a stored 32-bit value before
  branching on zero when the registers no longer hold both words. This
  prevents incorrect branches after a fused arithmetic or bitwise store
  and after an in-place increment.

## [3.0.2] - 2026-12-26

A correctness, data-integrity, and documentation release for Rosetta Toolchain,
fixing all nine GPT Astra audit findings (`ROS-006` through `ROS-014`) and the
Opus 5.6 follow-up findings on `v3.0.1`.

### Fixed

- **ROS-006 (high, asmiigs): multiplication `*` bypassed cross-bank branch
  checks.**  `cg_rel_target_checkable()` now consults an evaluator-tracked
  `refs_pc` flag set only when `*` is parsed as the program-counter atom, so
  `BRL $8001*2`, `BEQ $8001*2`, `BRA $8001*2`, `BNE $8001*2`, and `PER $8001*2`
  are rejected in both flat binary and OMF output while genuine PC-relative
  expressions (`BRL *+18`, `BRA *-4`) continue to work.
- **ROS-007 (high, asmiigs): `BRAS` skipped cross-bank validation.**  `BRAS`
  now runs the shared cross-bank check before selecting its `BRL` or `JMP`
  encoding, rejecting cross-bank targets on both paths.
- **ROS-008 (high, linkiigs): `--incremental` returned stale output after
  `inc A -> full B -> inc A`.**  The incremental cache (schema v2) now stores
  schema version, tool version, input signature, and content digests of the
  output executable, map file, and debug sidecar; verifies every requested
  output digest on cache lookup; and invalidates stale cache files after full
  (non-incremental) links.
- **ROS-009 / ROS-010 / Opus #1 (high, libdisk): transactional save replaced
  symlinks, overwrote `0444` read-only images, and could replace special files.**
  `libdisk_save()` now resolves symlinks to their canonical target, stages the
  temporary file beside that resolved target (updating the target while keeping
  the symlink intact), refuses dangling symlinks, refuses non-regular files
  (block/char devices, FIFOs, sockets, directories), refuses hard-linked
  targets (`st_nlink > 1` on POSIX), and refuses read-only targets (checking
  mode bits as well as `access()`/`FILE_ATTRIBUTE_READONLY`).
- **ROS-011 (medium, libdisk): trailing non-block-aligned bytes on raw images
  were silently dropped on save.**  Raw trailing bytes are preserved across
  load and save (e.g. a 143,374-byte image remains 143,374 bytes with identical
  trailer).
- **ROS-012 (medium, libdisk): directory rename skipped strict parent-linkage
  validation.**  `libdisk_rename_file()` now validates subdirectories with
  `subdir_link_ok()` before mutating either parent or subdirectory blocks.
- **ROS-013 (medium, romiigs): `firmware_min.s` failed assembly under
  `asmiigs`.**  Updated open-code `AIF` guards to `C:<sym>` and `.label`
  sequence symbols so all 7 real-tool firmware build tests pass.
- **ROS-014 (medium, romiigs): `toolbox_md_parser.py` missed table-formatted
  Tool Locator functions.**  Added Markdown summary-table parsing alongside
  heading-based parsing (`TOOL_LOCATOR.md` now parses cleanly; 940 passed,
  0 failed in the non-GUI core suite) and wired `romiigs-core` into CMake and
  GitHub Actions CI.
- **Opus #2 (diskiigs): DOS 3.3 / 3.2 BASIC file conversion left the 2-byte
  length header intact.**  `dos33_extract_file()` and `dos32_extract_file()`
  now strip the 2-byte little-endian length header on Applesoft (`A`) and
  Integer (`I`) BASIC files, use the header length as exact EOF, and set
  auxtype `$0801` for Applesoft (`$FC`).
- **Opus #4 (asmiigs / reziigs): remaining silent truncations.**
  - `asmiigs`: rejects out-of-range resolved constant `DC I1`/`I2`/`I3` values
    (while allowing explicit shift/window selectors such as `DC I2'(Later)|-8'`),
    rejects invalid hex digits and odd nibbles in `DC H'...'`, rejects `>24-bit`
    addresses in long addressing modes (`LDA $1000000`), and checks the full
    opcode table systematically so non-long instructions (`INC`, `BIT`, `DEC`,
    `ASL`, etc.) reject `>16-bit` constant addresses unless explicitly forced
    with `|`/`!`.
  - `reziigs`: diagnoses missing required `pstring`/`cstring`/`wstring`/`string`
    fields instead of silently emitting empty strings (explicit `""` remains
    supported).
- **Opus Small (diskiigs): `create 32M` and volume name validation.**  `32M` /
  `32MB` now maps to the ProDOS 65,535-block convention, and `create`/`format`
  validate volume names with `libdisk_name_is_valid()`.
- **Opus #3 / #5 / docs:** scrubbed the stale pre-rewrite 3.0.0 commit hash from
  `CHANGELOG.md`, updated version references to `3.0.2` in `README.md`,
  `docs/STATUS.md`, `docs/REFERENCE.md`, `AGENTS.md`, and
  `platform/include/rosetta_version.h`, standardized on **Rosetta Toolchain**
  naming in updated docs, and reworded "clean-room" guidance to accurately
  describe an independently written MIT-licensed implementation with `MODE-S`
  reference provenance documented honestly.

## [3.0.1] - 2026-12-25

A correctness and data-integrity release.  It fixes the five defects reported
by the Astra audit of the published 3.0.0, and the defects reported
by the Opus 5.6 audit of the same release, and adds permanent regression tests
for them.

### Fixed

- **ROS-001 (critical, libdisk): an overlength final path component resolved to
  a different entry.**  `resolve_directory()` truncated the last component of a
  path to 15 characters, while intermediate components were already rejected,
  so `diskiigs delete img ABCDEFGHIJKLMNOP -r` removed the directory
  `ABCDEFGHIJKLMNO` and everything in it.  A final component longer than 15
  characters is now rejected for every operation that resolves a path (stat,
  read, extract, list, delete, recursive delete, rename, add), with a
  diagnostic naming the component.
- **ROS-002 (critical, libdisk): a failed save could destroy the original disk
  image and still report success.**  `libdisk_save()` opened the destination
  with `"wb"`, truncating the original before writing, and ignored the result
  of `fclose()`.  Saves are now transactional: the image is written to a
  uniquely named temporary file in the destination's own directory, every
  `fwrite()`, `fflush()`, the flush to stable storage (`fsync()` /
  `_commit()`) and `fclose()` are checked, and only a completely written file
  replaces the destination (`rename()` on POSIX, `MoveFileExA()` with
  `MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH` on Windows).  On any
  failure the temporary file is removed, the original is left byte-for-byte
  unchanged, and the call fails (diskiigs exits non-zero).  On POSIX the
  destination's permission bits are kept, and `SIGXFSZ` from a process
  file-size limit is held off while writing so the cleanup can run.
- **ROS-003 (high, asmiigs): relative branches to an address in another
  program bank silently assembled to the wrong destination.**  A 65816
  relative branch cannot change the program bank, but `ORG $FFF0; BRL $010002`
  emitted `82 0F 00`, a branch to `$00:0002`, and `ORG $2000; BRL $012010`
  produced the same bytes as `BRL $002010`.  One shared check now covers BRA,
  BRL, BEQ, BNE, BCC, BCS, BMI, BPL, BVC, BVS, PER and the Jcc/BLE
  pseudo-branches, including the relaxation and expansion paths: a resolved
  target above `$FFFF` whose bank differs from the bank of the instruction is
  an error naming both banks.  A target of `$FFFF` or less is a 16-bit address
  inside the current program bank (`ORG $012000; BRA label`,
  `ORG $FFF0; BRL $0002`), and a PC-relative operand (`*+n`) wraps within the
  bank, so both keep their previous encoding.  Imports and labels in another
  segment are left to the linker, which already enforces the bank rule.  The
  assembler does not rewrite a cross-bank relative branch into JML: that would
  change the instruction the source named and the sizes of everything after
  it, so the diagnostic asks for JML/JSL instead.
- **ROS-004 (high, diskiigs): the file name could silently change an image's
  container.**  The output format came from a case-sensitive
  `strstr(path, ".2mg")` over the whole path, so an in-place `mkdir disk.2MG`
  rewrote a 2IMG image as raw ProDOS order (losing its 64-byte header), and
  `mkdir archive.2mg/r.po` wrapped a raw image in a 2IMG header.  In-place
  mutations (add, add-forked, delete, rename, mkdir) now keep the container
  the image was loaded in.  New images and explicit conversions use the final
  extension of the basename, compared case-insensitively.
- **ROS-005 (medium, libdisk): renaming a subdirectory left its header with
  the old name.**  Only the entry in the parent directory was updated.  The
  subdirectory's own header (storage `$E`) now gets the same new name in the
  same in-memory change, which is saved as one transaction; a directory whose
  key block holds no subdirectory header is refused without changes.

- **Opus 5.6 (deasmiigs): raw binaries rewrote low absolute addresses.**
  `format_operand` treated a raw image as an OMF segment, so a program loaded
  at `$6000` disassembled `STA $0400` as a store to `$6400`. The segment range
  is cleared when the input is not OMF, for 6502, 65C02 and 65816.
- **Opus 5.6 (libdisk): saving a multi-partition image dropped the trailing
  partitions.** Loading clamped the image to the first volume's block count,
  and the save wrote only that much. The full backing image is kept and
  written back.
- **Opus 5.6 (diskiigs): the `.2img` extension was not recognised for new
  images.** `2img` is now accepted case-insensitively beside `2mg`, so
  `game.2img` is written as a 2IMG container.
- **Opus 5.6 (diskiigs): DOS 3.3 and DOS 3.2 conversion produced names ProDOS
  rejects, and plain `convert` copied a DOS image unchanged.** Converted files
  get valid ProDOS names (1 to 15 characters) and keep their DOS file type and
  auxiliary type in the ProDOS metadata. Plain `convert` converts a DOS 3.3 or
  DOS 3.2 image to ProDOS instead of copying the raw sectors.
- **Opus 5.6 (cciigs): a shift took the type of its count.** `x >> n` and
  `x << n` now have the promoted type of the left operand, so `-10 >> 2UL`
  stays negative.
- **Opus 5.6 (cciigs): a `char` parameter could keep a stale high byte.**
  After `c &= 0x7F`, passing `c` from a function that uses the stack generator
  could pass `$FF41` instead of `$0041`. Byte parameters are loaded as bytes
  and sign-extended when the parameter is signed.
- **Opus 5.6 (asmiigs, reziigs): values that do not fit were truncated
  silently.** `DC.W 70000`, `DC.B` outside -128..255, `LDA $123,S` and
  `STX $12345` are errors. Signed 16-bit values such as `DC.W -1` stay valid,
  and `PEA`/`JSR` forms that legitimately name a 24-bit constant in a 16-bit
  field are unchanged. `reziigs` reports an out-of-range scalar and a missing
  required field instead of truncating or zero-filling it.
- **Opus 5.6 (linkiigs): `--incremental` could keep old output.** An object
  rebuilt within the same second at the same size was treated as unchanged.
  The incremental signature now includes an FNV-1a 64-bit hash of each input's
  contents.
- **Opus 5.6 (diskiigs): `make` exited 0 when an input file was missing**,
  `create d.po 800K` treated `800K` as 800 blocks, and locked ProDOS files
  could be deleted or renamed. A missing input is an error. A `K` or `M`
  suffix is a byte size (`800K` is 1600 blocks); a plain integer is still a
  block count. Delete and rename refuse a file whose destroy or rename access
  bit is clear.
- **Opus 5.6 (cciigs): `unsigned short(unsigned` crashed and
  `n(struct{return` did not terminate.** Both now report a syntax error and
  exit.
- **Opus 5.6 (repository): a disassembly of Apple IIgs serial firmware and a
  backup copy of the wrapper source were tracked.**
  `apps/romiigs/assembled_serial.s` and
  `apps/rosetta-cli/src/main.c.pre_unicode_bak` are removed from the tree, the
  ignore rule names the current path, and `check_public_hygiene.py` rejects
  those names if they are tracked again. `check_package.py` removes cache
  files written by its smoke run and fails if any remain under the prefix.

### Tests

- `diskiigs_audit_integrity`: negative cases for ROS-001 (delete, recursive
  delete, extract, stat, rename, list, nested leaf, image unchanged), failed
  saves for ROS-002 on `.po` and `.2mg` (RLIMIT_FSIZE write failure,
  unwritable directory, read-only destination on Windows, missing directory;
  original preserved, no temporary file left, successful save still works),
  ROS-004 (`disk.2MG`, `archive.2mg/r.po`, a 2IMG image named `.po`, explicit
  conversions) and ROS-005 (raw parent entry and subdirectory header bytes
  agree after reopening, `.po` and `.2mg`).
- `asmiigs_branch_bank_matrix`: 782 checks over every branch opcode, 6502,
  65C02 and 65816, forward and backward targets, the signed displacement
  boundaries -128, +127, -129, +128, -32768 and +32767, program-bank
  boundaries, forward-referenced EQUs and labels, relaxation on and off,
  `--no-branch-expand`, and flat binary and OMF output.

- `deasmiigs_opus_raw_low_address`: raw-binary disassembly and reassembly at
  load addresses `$2000`, `$6000` and `$8000` for 6502, 65C02 and 65816,
  including `LDA $0200` and `STA $0400`.
- `diskiigs_opus_audit`: a two-partition image keeps its size and the second
  partition byte-for-byte after a directory is added to the first; `.2img`
  output keeps the 2IMG header; `dos33-convert`, `dos32-convert` and
  `convert` produce valid ProDOS names and preserve contents and types;
  `make` fails on a missing input; `K`/`M` size suffixes; locked files are
  not deleted or renamed.
- `asmiigs_opus_value_ranges`: out-of-range `DC.B`, `DC.W`, stack-relative
  and index-register operands are rejected, and `DC.W -1` is accepted;
  `reziigs` rejects out-of-range and missing required fields.
- `linkiigs_opus_incremental_content`: an object rebuilt with the same size
  and the same modification time is linked again.
- `cciigs_opus_audit`: shift result types and `char` parameters under the
  stack, accumulator and default generators, and the two malformed
  declarations that previously crashed or hung.

## [3.0.0] - Unreleased (tag planned for 2026-12-25)

The first **tagged** release.  The entry below dated 2026-07-15 described a
3.0.0 that was never tagged or published (see the correction appended to it);
everything in it is part of this release, plus the work since.  Which tools are
**production** and which are **experimental**, the evidence for each, the known
issues and the local oracle release gate are in
[`docs/RELEASE_3.0.md`](docs/RELEASE_3.0.md).  First steps:
[`docs/guides/QUICKSTART.md`](docs/guides/QUICKSTART.md).

### IP audit & syntax-compatibility labeling (2026-12-25)

- Full ORCA, MPW IIGS, and APW IP audit recorded in
  [`docs/legal/ORCA_MPW_APW_IP_AUDIT.md`](docs/legal/ORCA_MPW_APW_IP_AUDIT.md).
- Replaced 704 verbatim/vendor-typo notes in `data/equates.tsv` with owned
  Rosetta Toolchain factual labels and regenerated `interfaces/owned/orca/`,
  `apps/cciigs/include/`, and `apps/pciigs/include/` (0 verbatim vendor
  comments >=18 chars remain in shipped compatibility layers).
- Updated `scripts/gen_orca_compat.py` to discard vendor comments, omit raw
  unreduced vendor lines, and canonically sort `stdlib/orca-compat/`.
- Consistently labeled CLI `--help`, headers, `README.md`,
  `docs/RELEASE_3.0.md`, `NOTICE.md`, and `PACKAGE.txt` as ORCA / MPW IIGS /
  APW syntax compatible, with trademark and non-affiliation notices.
- Extended `scripts/check_orca_compat.py` with IP hygiene regression checks.

### Production in 3.0.0

asmiigs, linkiigs, reziigs, diskiigs (ProDOS, 2IMG and DOS 3.x images), dumpiigs,
deasmiigs (disassembly and OMF round trip), the owned interfaces
(`interfaces/owned`), the `rosetta` wrapper's `new` and `build`, and lib65816,
liblink and libdisk as parts of those tools.

### Experimental in 3.0.0

cciigs and pciigs and the runtime they use (C and Pascal floating point is not
yet proven bit-exact against SANE: ledger COMP-04), libcg, lspiigs, runiigs,
fesextract, romiigs (source only), deasmiigs's source-recovery and analysis
features, the `cda` template's run-time behaviour (it builds, but no emulator
run has reached it), and the graphics/game macro libraries outside
`stdlib/toolbox`.  The toolbox call macros and the `sys16`, `nda` and
`tool` templates moved to production on 2026-12-16 (below).

### Added

- Every tool's `--version` prints a second line, `commit <hash>`, naming the git
  commit it was built from (`-dirty` when tracked files differ; `unknown` for a
  tree with no `.git` unless configured with `-DROSETTA_GIT_COMMIT=<hash>`).
- Release workflow: a `v*` tag must equal `ROSETTA_VERSION_STRING`, the archives
  ship with `SHA256SUMS.txt`, and the GitHub release is created as a draft.
- `scripts/release_gate.py`: the local oracle release gate (GS/OS 6.0.1 corpus,
  ORCA libraries, decompile round trip), reporting tool hashes and results.
- linkiigs `--mpw` (MPW LinkIIGS mode) and `-s`/`--strip`; reziigs `-t`/`-c`
  fill rFileMemo in the layout measured from Apple's shipped resource forks, and
  Apple Rez `-d[efine] name[=value]`.
- deasmiigs prints a cross-segment short branch whose displacement carries an
  expression record as the branch, so the relinked program keeps it (DSM-140).
- A hardware proof (`validation/hwproof`, `docs/guides/HARDWARE_PROOF.md`): a
  toolbox desktop app on a bootable 800K GS/OS disk, built from your own
  GS/OS 6.0.1 image.  It boots in GSSquared (ROM 3), shows its menu bar and
  "Hello from Rosetta" window, and quits to the Finder.
- `scripts/gen_toolbox_macros.py` generates every `stdlib/toolbox/*.macros.asm`
  from `data/sigdb.tsv` (1273 macros); CTests `stdlib_toolbox_macros` and
  `stdlib_gsos_macros` check them byte for byte.
- `validation/templates`: a template host and `build_templates_proof.sh`, which
  build boot disks that run the `sys16`, `nda`, `cda` and `tool` templates.
- `scripts/check_build_warnings.py` fails on compiler warnings in a build log.
- `scripts/omf_load_records.py` checks that a load file holds only the records
  the System Loader takes, with a parser independent of liblink.
- The Christmas 2026 showcase (`validation/xmas2026`): one bootable 800K GS/OS
  disk built only with Rosetta Toolchain -- the Finder with a custom icon and a floating
  Telemetry NDA, a 640-mode Telemetry Dashboard with resource-fork menus,
  QuickDraw II against a bare-metal blitter, a 320-mode demoscene in a user
  tool set (TOOL061), and Ensoniq DOC music.  It runs in GSSquared (ROM 3) and
  quits to the Finder.  CTest `xmas2026_demo_builds`.
- reziigs `Types.r` names the APW reference kinds, ref shifts and menu and
  item flags (`refIsResource`, `itemRefShift` = $1000, `itemDivider`, ...).
- Toolbox macros for calls with more than one result word
  (`data/sigdb_multi.tsv`: ReadTimeHex, FWEntry, UDivide, ...).

### Changed

- Copyright holder (ROS-3): the owner chose "Brad Hawthorne <brad@aii.gs>".
  `LICENSE` now reads "Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>", and
  the `--version` line of asmiigs, linkiigs and deasmiigs, which said
  "Copyright (c) 2025 Project Rosetta", now matches it.  The README licence
  line and the project's own source copyright banners (deasmiigs
  `export_analysis`, `stdlib/wozix`, `tools/theme`) name the same holder.
  Third-party and Apple notices are unchanged.
- linkiigs: a load-file type given with `-t` ($B3-$BD) now writes the
  load-file form (no GLOBAL/ENTRY/EXPR records), as `--load-file` does.  Before,
  `-t $B3` alone wrote a relinkable OMF that GS/OS refused with $110A.  A link
  with no `-t` is still relinkable.  The templates' build scripts pass `-t`.
- Toolbox call macros (known issue 12): generated, not hand-written.  `#expr`
  pushes a constant or address, a bare operand the stored value, the result goes
  to an optional last argument, and misuse is an assembly error.  Invented
  macros (`_AppendMenu`, `GSGetLInfo`, `_GSUnmountVolume`, ...) and
  `toolbox/compression.macros.asm` are gone; the GS/OS macros use class-1
  numbers.  `rosetta.macros.asm` no longer pulls in the graphics/game libraries.
- The four templates are rewritten on the macros and boot in GSSquared (ROM 3);
  the NDA window has a content defproc, without which a TaskMaster host never
  cleared its update.
- dumpiigs labels SUPER records RELOC2/RELOC3/INTERSEG1..36 (every site was
  already listed; the reported "9 of 10" did not reproduce).
- The clean GCC build has no compiler warnings (was 100 distinct); the real
  defects among them are fixed (asmiigs DPAGE wrote into const text, a signed
- deasmiigs frees the DSM-59 suppressed-name list; under LeakSanitizer the
  report made `omf_reader_fuzz` time out on a fuzzed object (test
  `deasmiigs_suppress_leak`).
  ORG compare, unchecked `fread`s, a CRLF short read in deasmiigs).

### Fixed (highlights since 2026-07-15)

- Windows CI (ROS-6):
  - `xmas2026_demo_builds` runs a portable Python driver,
    `validation/xmas2026/build_xmas2026.py`, with the exact tool paths from
    `$<TARGET_FILE:...>`, instead of `sh build_xmas2026.sh` and tool paths
    guessed from the build directory (no `.exe`, no MSVC `Release/` folder).
    `build_xmas2026.sh` still works standalone and forwards to the driver;
    its output is byte-identical to before.
  - `sim_runner_refusal_leak` sends an `--input` just past sim_runner's
    1024-byte limit instead of 100,000 bytes, which exceeded the Windows
    32,767-character command-line limit (WinError 206).
  - `asmiigs_include_path_truncation`: on Windows the control case opens the
    decoy through a directory junction to the long search directory, because
    the CRT cannot open paths past MAX_PATH.  (A first version used the
    directory's 8.3 short name, which GitHub's windows-latest runners do not
    have.)
- External audit 2026-12-17 (ledger EXT-01..07):
  - diskiigs `delete -r` no longer follows a forged or cyclic subdirectory
    link and wipes the volume: every link is checked against its header
    before anything is freed.  `list -R` and `extract-all` refuse
    directory cycles and NUL-named `$D` entries (which re-listed the root)
    instead of overflowing the stack.
  - `/MYVOL/SUB` on volume MYVOL names SUB in the root instead of creating a
    folder MYVOL; a root entry of the same name makes the path ambiguous.
  - linkiigs refuses an ORG or `--base` outside the 65816's 24-bit address
    space instead of allocating ~4 GB for `ORG $FFFF1C06`.
  - deasmiigs stops at a truncated instruction instead of reading past the
    end of its input (`call_analysis.c`, `tail_calls.c` -> `cpu_state.c`
    and the other walks; shared helper `deasm_bytes.h`).
  - `ctest_coverage_gate` hashes the Python executable once instead of in
    every child (8.5 s -> 3.0 s on one core; 34 s against TIMEOUT 30 on a
    2-core box before).
  - asmiigs never opens a truncated include search path or a cut INCLUDE
    name, and a directory is not an include file; GCC Release and Debug
    builds report 0 warnings (`scripts/check_build_warnings.py`).
- reziigs `Types.r` had wrong resource type codes (rMenuBar was not $8008:
  a boot disk died with "Could not load resource Type=8008 ID=1 Error=1E06");
  every code now comes from the type table (test `rez_types_r_codes`).
- diskiigs: a manifest file that does not fit now reports "volume full (needs
  N blocks, M free of T)", counting index and key blocks
  (test `diskiigs_manifest_volume_full`).
- sim_runner leaked the OMF file and the simulator context when it refused a
  load ("load_omf placed 0 bytes", a bad `--patch`, an unreadable OMF, an
  over-long `--input`).  Under LeakSanitizer the report stalled
  `linkiigs_foreign_equate_expressions` past its 60 s limit in the Clang
  ASan/UBSan suite (test `sim_runner_refusal_leak`).
- `stdlib/gsos`: equates defined in two include files no longer warn when
  both are included; `_GetROMVersion` calls the ID routine ($FE1F through
  FWEntry) instead of reading $FBB3.

The full record is the ledger,
`docs/internal/AUDIT_2026-08-28_LEDGER.md`.
The GS/OS 6.0.1 corpus now has 127 toolbox
`.asm`, 95 of 100 toolbox `.a`/`.aii` and 96 GS/OS master sources assembling
at blessed hashes; asmiigs's removed environment switches are gone for good;
MPW bare `DIV` and UTF-8 `≠` in macro `IF` are evaluated; `--macro-args`
matches an include under any spelling of its name; the signature database was
regenerated from the real ORCA C headers; and the decompile/reassemble/relink
round trip reaches all 74 linked images.

### Test suite

961 CTest registrations on Linux (965 counting the two Windows-only gates and
the two optional Python suites).  The external audit of 2026-12-17 (ledger
EXT-01..07) added seven: `diskiigs_delete_forged_subdir`,
`diskiigs_list_dir_cycle`, `diskiigs_extract_all_dir_cycle`,
`diskiigs_volume_name_path`, `linkiigs_org_24bit_bounds`,
`deasmiigs_operand_at_end` and `asmiigs_include_path_truncation`.  The single `asmiigs_env_gates_removed`, which
timed out at 1800 s, is now four tests: one per corpus scope plus a binary-name
check that runs everywhere.

## [3.0.0-baseline] - 2026-07-15 — untagged development baseline

> **Correction appended 2026-12-16.** This entry was headed "[3.0.0] - 2026-07-15 —
> first public release".  No 3.0.0 tag or GitHub release was ever made (on
> 2026-12-16 `git tag` is empty and the repository has no releases; its history
> starts 2026-07-22), so nothing was published under that number.  The heading
> now says what it was, a development baseline; the text below is unchanged.  The
> first tagged release is the 3.0.0 entry above, which includes this work.

**Rosetta Toolchain's first public release**, marking the full-tree "v3"
reorganization: the `apps/` + `libs/` layout, an owned interface layer
(re-authored ORCA/toolbox facts) replacing any vendor SDK, 13 command-line tools
+ 4 shared libraries, `dumpiigs` / `fesextract` added, and a 126/126 (serial)
CTest gate. MIT licensed.

> **Correction appended 2026-08-28.** A changelog is a record of what was released, so
> corrections are appended rather than applied retroactively — editing the original claims
> out would destroy the evidence of what a user of 3.0.0 was told. Two entries below need
> qualifying, and the audit that found them is recorded in
> `docs/internal/AUDIT_2026-08-28_LEDGER.md`:
>
> 1. **The three OMF-writer features are only half-wired.** They are implemented in the
>    asmiigs writer but appear in no `--help` text, and on `linkiigs` all three plus
>    `--eval-expr` print "not yet implemented (accepted but has no effect)". The
>    "byte-identical when off" claim is not in question — the flags being *reachable* is.
> 2. **The CTest figure was 126/126 at the time of writing and is now 201/201**, measured
>    serially. That is not a regression: the earlier number omitted conditionally
>    registered tests and assumed a pass-as-skip behaviour that the repository cannot
>    actually produce (nothing sets `SKIP_RETURN_CODE` or its siblings). The emit changes below are **additive** and flag-gated
**default-OFF**, so a default invocation stays **byte-identical** to the prior
2.3.0 release by construction.

### Added

#### Three OMF-writer features, all DEFAULT-OFF
Central flag registry: `platform/include/dialect_flags.h`. Each flag turns on
via a `--flag` CLI option **or** a truthy env var (value-gate idiom: absent /
`""` / `"0"` = OFF). With every flag OFF the writer emits the same bytes as
before.
- **`--super-interseg`** (`ROSETTA_SUPER_INTERSEG`) — SUPER (`$F7`) inter-segment
  relocation compaction on output.
- **`--wide-reloc`** (`ROSETTA_WIDE_RELOC`) — `$E2`/`$E3` wide-relocation
  escalation for `>64K` offsets / segment number `>255`. Fixes the AppleDisk3.5
  `>64K` silent-truncation case (the writer previously narrowed wide relocs).
- **`--honor-org`** (`ROSETTA_HONOR_ORG`) — honor the `$E1` ORG body-record
  operand (re-emit the origin marker; `org=0` is boot-inert).
- *(ExpressLoad byte-exact integrated index is intentionally **deferred**, not
  yet landed.)*

#### `--eval-expr` — OMF `$EB`/`$F3` EXPR/LEXPR reader leg (DEFAULT-OFF)
`lib65816` `rd_expr` / `rd_lexpr` route through `omf_expr_eval` under
`--eval-expr` (`ROSETTA_EVAL_EXPR`), replacing the previous zeros-stub that
silently decoded EXPR trees to zero. Flag-OFF is byte-identical to the prior
behavior; flag-ON evaluates foreign arithmetic relocation trees and stays
byte-identical on the test corpus. Default-ON adoption is a deferred decision.

#### cciigs `<iigs/tbox.h>` — sigdb-driven C → toolbox lowering (KEYSTONE / MVP)
A C call to any sigdb-known toolbox function now **lowers in the compiler** to
the typed toolglue frame (`LDX #callnum` / `JSL $E10000`): `sema.c` resolves the
`AST_CALL` name via `sigdb_find_tool` and emits `cg_emit_toolbox_call`.
`tools/gen_tbox.py` generates `apps/cciigs/include/iigs/tbox.h` (1275
deterministic prototypes typed by ABI kind) from `data/sigdb.tsv`. Proven end to
end (`cciigs_e2e`): a cciigs-compiled C program drives genuine QuickDraw.
**This is an MVP keystone, not a full backend** — void/word/long/ptr returns +
params and the Resource Manager set work; GS/OS class-1 (`$E100A8`),
record-returning calls, and far-data remain (separable broadening phases).

#### reziigs typed-template encoder (KEYSTONE / MVP)
`apps/reziigs/src/encoder.{h,c}` — a fieldspec engine that emits each
`type NAME { ... }` field at its correct width/encoding instead of the old
brace-skip / type-blind 2-byte heuristic. Byte-exact on the fixed-layout chrome
types (rMenuItem 14B, rWindParam1 80B, cross-checked vs `TypesIIGS.r`) and on the
array family — `array [NAME] {...}` plus `$$Countof(NAME)` count fields with
pre-reserve/backpatch (rMenuBar, rStringList, multi-field arrays all byte-exact;
`apps/reziigs/tests/test_encoder.c`, 15/15). Types using a not-yet-supported
field kind (string/switch/inline `array[n]`/`wide array`) are marked
`encodable=false` and fall back to the existing raw path (regression-safe).
**MVP keystone, not the full template language** — switch/case
(rControlTemplate), the defaulted-field positional-skip, additional string kinds,
and multi-input `$FFF0` backpatch remain.

### Fixed (hardening)

Input-validation guards and diagnostics across both tools; all byte-neutral on
the test corpus. Round-1 and round-2 critical/high tier cleared.
- **lib65816 OMF reader / liblink apply** — 64-bit RELOC offset+size bounds
  (crafted-`.omf` wild ~4 GB heap write), DISPNAME/DISPDATA validation
  (twin-reader convergence with liblink), DS/DCB overflow guard.
- **asmiigs** — `INCRES` BE32 `data_len` PC-corruption / 4 GB-spin guard;
  forward `Jxx` (JSR/JML) reference resolution + branch-relax hardening (also the
  root cause of the ad35driver byte-diff re-baseline — see below).
- **reziigs** — `ftell` → `fread(SIZE_MAX)` wild-write guard; include-recursion
  depth cap (~32) against self/cyclic `#include`.
- **cciigs** — designated-initializer heap-overflow + negative-index guards.
- **diskiigs** — WOZ2 `bit_count` clamp (3 sites).

### Changed

- **ad35driver byte-diff reference re-baselined** (16671 → 15620 bytes). The
  2026-05-16 snapshot captured **buggy** output (155× `JSR $007F` + 10× `JML
  $00007F` unresolved forward-ref placeholders); the forward-`Jxx`-resolution fix
  corrected them, so re-baselining fixed a stale-buggy reference rather than
  masking a regression. The data-table tail is byte-identical old-vs-new. Full
  rationale: `validation/references/ad35driver/README.md` (and the
  `byte_diff_ad35driver` block in `CMakeLists.txt`). The companion
  `serial.expected.bin` ratchet was bumped (5872 → 5878) for the same root cause;
  that reference is Apple's shipped binary and was **not** re-captured.

## [2.3.0] - 2026-03-01

### Added

#### Extended 32-bit ISA (ext32) First-Class Support
- **26 named mnemonics** for ext32 WDM extension instructions, all gated behind `CPU_EXT32`
- **AM_IMPLIED (19)**: MUL, MULS, DIV, DIVS, MOD, MODS, SHL, SHR, ASR, ROTL, ROTR, ADD, SUB, FFB, SAVR, RESR, CFRC, ENM, EXM
- **AM_IMMEDIATE (7)**: TAR/TRA/TXR/TRX/TYR/TRY #0-7 (GPR transfers), HAL #0-15 (HAL traps)
- Separate `ext32_ext_table[26]` in lib65816 opcodes.c to avoid opcode byte conflicts with standard 65816
- `F_EXT32_EXT` flag in `opcode_info_t` for encoder/decoder identification
- CPU target validation uses `info->cpu_mask` directly (not `opcode_cpu_compat[]`) to avoid extension byte conflicts
- Disassembler awareness: `lib65816_decode()` recognizes named extensions in WDM prefix sequences
- Existing `WDM #$nn` syntax continues to work on all targets

#### New Directives
- **STRUCT/FIELD/ENDSTRUCT**: Data structure definition with auto-calculated offsets and `StructName_SIZE` symbol
- **INCBIN**: Binary file inclusion with optional offset and length parameters (`INCBIN 'file'[,offset[,length]]`)
- **INCRES**: Mac resource fork inclusion with optional byte-swap (`INCRES 'file','type',id[,SWAP16]`)
- All new directives registered in both `parser.c` directives[] and `directives.c` directive_table[] (dual-list fix)

#### New Expression Functions
- **`&RGB565(r,g,b)`**: Pack 8-bit RGB components to 16-bit RGB565 format with clamping
- **`&RGB888(r,g,b)`**: Pack 8-bit RGB components to 24-bit $RRGGBB format with clamping

### Fixed
- **Dual directive list sync**: Discovered and fixed systemic issue where `parser.c` directives[] and `directives.c` directive_table[] were out of sync, causing new directives to silently become macro calls. Added STRUCT, STRUC, ENDSTRUCT, ENDSTRUC, FIELD, FLD, INCRES, RESOURCE, RSRC, REZ, RDEF, REND, INTERLEAVE to parser.c

---

## [2.2.0] - 2026-02-20

### Added

#### SANE Floating-Point Support (Phase 1)
- **Float codegen** (libcg/gen.c): PC_LDO/PC_SRO/PC_STR/PC_LOD/PC_IND/PC_STO extended for CG_TYPE_EXTENDED (10-byte SANE extended)
- **Float constant emission** (libcg/emit_asm.c): `DC F8'value'` format for 10-byte SANE extended constants
- **CRT startup** (crt0.s): SANEStartUp ($020A) initialization and SANEShutDown ($030A) cleanup
- **20 SANE stubs** (rt.s): FADD/FSUB/FMUL/FDIV/FNEG/FABS/FCMP + 6 conversions (INT2EXT/EXT2INT/LONG2EXT/EXT2LONG/FLT2EXT/EXT2FLT) + 7 transcendentals (FSIN/FCOS/FTAN/FATAN/FEXP/FLN/FSQRT)
- **Float e2e tests**: 7 cciigs + 13 pciigs float tests added to e2e suites

#### Debugging/Hardening Campaign — Iteration 26
- **14 cross-component fixes**: CRITICAL PLX flag clobber in 16-bit comparisons, 32-bit comparison stack result, PC_ABL sign check, PC_LAP address offset, pciigs function return value, ~BLKMOV operand order, main local_size guard, type propagation for large constants, .5 float literal, preprocessor fixes (#if escapes, shift/bitwise ops, __has_include), NULL AST node types, asmiigs peephole buffer, CIDAR Phase 6 realloc
- **test_codegen use-after-free fix**: Parser freed before sema accessed AST sym pointers; reordered cleanup

#### CIDAR Source Recovery — Iteration 26
- **BLOAD cross-reference report** (`--bload-report`): Auto-detects DOS file operations (BLOAD/BSAVE/BRUN) from inline strings, lists call sites with parsed filenames and addresses
- **Memory range cross-reference** (`--memory-xref ADDR:SIZE[:NAME]`): Finds all instructions reading/writing to specified memory ranges, grouped by function context
- **Inline string auto-detection**: Expanded to recognize high-ASCII DOS command strings ($FF now printable)
- **Gap recovery expansion**: Larger data blobs recovered with fall-through detection

#### Runtime Library (stdlib/runtime/)
- **Shared runtime**: rt.s (~3,700 lines) + crt0.s for compiled C and Pascal programs
- **Arithmetic**: 16/32/64-bit multiply, divide, modulus, shifts, compare (signed + unsigned)
- **Pascal I/O**: WriteChar/Int/Long/String/Bool/Ln, ReadChar/Int/Long/String/Ln
- **Memory**: NEW (NewHandle wrapper), DISPOSE (DisposeHandle), HALT
- **Strings**: ~SCMP (length-prefixed string comparison)
- **Sets**: SETUNION, SETINTER, SETDIFF, SETEQ, SETIN, SETSUBSET, SETSUPSET (8 operations)
- **CRT startup** (crt0.s): CLC/XCE native mode, REP #$30, TextStartUp, JSL main, GS/OS QuitGS
- **Build**: CMake custom commands → build/stdlib/rt.omf + crt0.omf

#### Debugging/Hardening Campaign (Iterations 8-26)
- **19 iterations** with 65+ bugs found and fixed across all components
- Zero known bugs remaining (all CRITICAL, HIGH, MEDIUM, LOW issues resolved)
- Full validation integrity audit: all false-pass behaviors removed
- Key areas: codegen correctness, type-aware operations, parameter access, OMF interoperability, runtime correctness

#### CIDAR Quality (Iteration 25)
- All 10 code archaeology stress test binaries score 5/5
- False function filter, func_ prefix fix, fallback naming pass
- Titles validated: ABM, Mystery House, Ultima III ULT3/EXOD, Locksmith 4.1, Back It Up III, Chuck Yeager, Apple Logo, Genetic Drift, Alge-Blaster

#### Archaeology Tools (tools/)
- `u3_roster.py` — Ultima III character roster viewer/editor (20 slots, 64-byte BCD records)
- `u3_bestiary.py` — Ultima III monster bestiary viewer/editor (columnar MON files)
- `u3_map.py` — Ultima III map viewer (overworld 64x64, town 64x64, dungeon 16x16x8)
- `mh_tools.py` — Mystery House data extractor (messages, rules, graphics, rooms)
- `cidar_annotate.py` — CIDAR annotation management (stats, validation, export CSV, rename)
- `tools/README.md` — Documentation for all archaeology tools

#### C Compiler (cciigs) - Phase 10 Complete
- **New tool**: Complete C compiler targeting 65816 via shared libcg backend
- **Language support**: C89 baseline with C99/C11/C23 extensions (long long, _Bool, designated initializers)
- **Pipeline**: scanner → preprocessor → parser → AST → sema (p-code emission) → libcg backend → asmiigs .s output
- **65816 types**: char=8-bit, short=int=16-bit, long=32-bit, pointer=4 bytes (24-bit + padding)
- **Features**: all C expressions, control flow (if/else/while/do-while/for/switch/goto), function calls, string literals, global/local variables, pointer operations, struct/union/enum, typedef, bitfields, compound literals, variadic functions
- **Standard headers**: stddef.h, limits.h, stdarg.h, string.h, stdio.h, stdlib.h, ctype.h, errno.h, assert.h
- **Preprocessor**: #include, #define (object + function-like with rescan), #ifdef/#ifndef/#if/#elif, #pragma, __LINE__/__FILE__
- **Tests**: 19 codegen + 26 libcg (IR+optimizer+peephole) + scanner + preprocessor + parser tests; 152 e2e tests

#### Pascal Compiler (pciigs) - Phase 11 Complete
- **New tool**: Complete Pascal compiler targeting 65816 via shared libcg backend
- **Language support**: ISO 7185 Standard Pascal + ORCA-compatible extensions
- **Pipeline**: scanner → parser → AST → sema (p-code emission) → libcg backend → asmiigs .s output
- **Pascal types on 65816**: boolean=2 (word), char=1, integer=2, longint=4, real=8 (SANE extended), pointer=4, string[n]=n+1, set=32 (256-bit)
- **Features**: PROGRAM/UNIT, USES, CONST/TYPE/VAR, procedures/functions with nesting, VAR params, FOR..TO/DOWNTO, REPEAT..UNTIL, CASE with OTHERWISE, WITH statement, SET constructors, FORWARD declarations, nested procedures, @address-of
- **ORCA-compatible extensions**: USES, STRING[n], OTHERWISE in CASE, //comments, $hex literals, compiler directives ($DEBUG, $OPTIMIZE, $STACKSIZE, $MEMORYMODEL, $DATABANK, $RTLCALL)
- **Built-in functions**: write/writeln, read/readln, new/dispose, ord/chr/succ/pred, length/sizeof/copy/concat/pos/delete/insert, trunc/round/sin/cos/sqrt/exp/ln/arctan, halt, inc/dec, abs/sqr/odd
- **Tests**: 115 end-to-end tests, 18 scanner, 21 parser, 14 codegen tests

#### Shared Code Generator (libcg)
- **New library**: Unified backend shared by cciigs and pciigs
- **P-code IR**: Platform-independent intermediate representation with type-aware operations
- **Optimizer**: 6-pass p-code peephole (constant folding, strength reduction MPI→SHL, identity elimination, branch simplification, dead code removal, load-store peephole)
- **Code generator**: P-code to 65816 native code with M/X flag tracking
- **Native peephole**: LDA+PHA→PEA, redundant load elimination, stack adjust merging
- **Assembly output**: Generates asmiigs-compatible .s files with PROC/ENDP segments

#### CIDAR Source Recovery Pipeline (deasmiigs iterations 1-19)
- **Equate system** (Pass 1A): Hardware I/O, ROM, zero-page equates substituted in operands; grouped EQU block at file top with per-category sections (Hardware, Monitor ROM, Applesoft ROM, System, Constants, DP Variables)
- **Standard equate include files** (Pass 1B): `stdlib/include/` ships apple2.equ (145 entries), apple2rom.equ (149), prodos.equ (47), iigs.equ (158); auto-generated by `scripts/generate_equates.py`
- **Constant extraction** (Pass 1C): Context-aware KEY_* constant naming for CMP/CPX/CPY with high-ASCII immediates; keyboard context detection prevents false positives on non-keyboard functions
- **String directives** (Pass 2A): ASC "text" (high-ASCII) and DB "text" (low-ASCII) instead of raw hex; CR-boundary splitting; null-terminator detection
- **Typed data directives** (Pass 2B): DB $xx, DW $xxxx, DS count instead of HEX dumps
- **Table structure detection** (Pass 2C): Jump tables as DW label1, label2; address pointer tables resolved to symbolic names; data region size annotations
- **DP variable inference** (Pass 3B): Zero-page access pattern analysis yields zp_ptr_XX (pointer pairs), zp_tmp_XX (shift/counter), zp_var_XX (general) names
- **Stack frame docs** (Pass 3C): Register preservation annotations (Preserves: A X Y) in function headers
- **Pattern-based naming** (Pass 4A): 73% of ABM functions auto-named from hardware access, ROM calls, opcode patterns (shift/arithmetic/CMP-branch), structural analysis (entry/init/dispatch), callee/caller propagation
- **Name propagation** (Pass 4C): Callee-to-caller and caller-to-callee naming; hash-correct symtab_rename; deduplication
- **Function summaries** (Pass 5A): Separator headers with callers, callees, ROM calls, hardware I/O, key checks
- **Branch condition comments** (Pass 5B): Inline `; if A == KEY_ESC` / `; if X < $03` on conditional branches preceded by CMP/CPX/CPY #imm
- **Section headers** (Pass 5C): DISPLAY, INPUT, SOUND, TEXT OUTPUT, GAME LOGIC groupings by call graph proximity and shared data access
- **Quality metrics** (Pass 6D): `--quality-report` flag emits star rating (1-5) with binary size, label coverage, function naming %, equate count, string count, DP/constant count
- **Inline param detection** (Iteration 8): TSX+LDA $0103,X idiom for inline data after JSR; core reader detection, trampoline chaining, variable-length null-terminated string params
- **Context-aware KEY_* constants** (Iteration 9): Non-universal KEY_* names restricted to functions that read keyboard I/O
- **Applesoft FP math equates** (Iteration 10): FADD, FSUB, FMULT, MOVFM, MOVMF, FCMP + HGR graphics routines (HPOSN, HPLOT0, HGLIN, DRAW1, SETHCOL)
- **Label coherence** (Iteration 11): is_code overrides is_data for labels; ROM equate category separation (Monitor vs Applesoft BASIC)
- **String rendering improvements** (Iteration 12): High-ASCII string detection in data regions despite garbled is_code bitmaps; FP trampoline naming (fp_load, fp_add, fp_store, etc.)
- **Noise reduction** (Iteration 13): Dead code marker suppression in --clean mode; false-positive string rejection; HGR ROM call naming; data-as-code guards
- **Inline strings + BEL** (Iteration 14): BEL character ($87) support; variable-length inline string detection (Phase 5); content-quality false positive rejection
- **Illegal NOP bypass** (Iteration 15): Flow tracer NMOS illegal NOP bypass for $E2 SEP used as 2-byte NOP; equate read/write name dedup
- **Convergence loop** (Iteration 16): Phase 5+6 convergence loop for iterative inline param/string discovery; FP constant ROM entries (CON_ONE, CON_TEN, CON_HALF, etc.)
- **Re-trace fixes** (Iteration 17): is_data guard in trace_code_flow; relaxed Phase 4 is_code gate; inline param string ASC rendering; +897 code bytes recovered
- **Convergence fixes + gap recovery** (Iteration 18): Phase 5 re-trace fix; post-convergence cleanup pass; small code gap recovery (3-20 byte data gaps between code regions); label generation xref fallback
- **Quality convergence** (Iteration 19): Iterative caller-to-callee name propagation (5 convergence rounds); relaxed multi-caller naming (3 tiers); string data labels (str_<first_word>); branch labels renamed to funcname_Ln; guard relaxation for 2+ caller functions; AI-assisted naming via Ollama; ABM: 96% function naming, 68% label naming, 5/5 stars
- **--clean mode**: Suppresses machine noise, keeps labels, XREF, function headers, loop markers, data regions, strings
- **--cpu 6502 strict**: Rejects 65816 opcodes in flow tracer and output
- **Orphan label EQUs**: Labels at non-landable addresses emitted as EQU directives for round-trip correctness
- **ORG emission**: Binary format outputs ORG directive for correct address resolution
- **Project persistence**: .dproj files save annotations and renames across runs

#### Archaeology Tools (Python scripts)
- `scripts/extract_prodos.py` - Extract files from ProDOS disk images
- `scripts/detokenize_basic.py` - Convert Applesoft BASIC tokens to readable source
- `scripts/disasm6502.py` - Lightweight Python disassembler with flow tracing
- `scripts/extract_sprites.py` - Extract and visualize Apple II shape tables
- `scripts/memviz.py` - Visualize binary memory layout (code/data/string regions)
- `scripts/generate_equates.py` - Generate .equ include files from luma_equates.c

#### Project Organization
- Moved root documentation files to proper subdirectories: AGENTS.md→docs/, GEMINI.md→docs/, VALIDATION_LOG.md→validation/
- Moved validation script: validate_all.ps1→scripts/
- Moved root tests/ (43 assembler integration test files) to asmiigs/tests/integration/
- Moved VS Code extension: vscode-rosetta/→tools/vscode-rosetta/
- Updated all documentation path references across README, CLAUDE.md, ROADMAP, REFERENCE, ARCHITECTURE

#### Other
- LSP integration smoke test and Windows CI guard for stray `lspiigs`
- Boot image helper scripts and `templates/boot` documentation
- `pkgiigs` minimal workflow (`init`, local `install`)
- VS Code extension LSP client bootstrap (auto-launch)
- Validation assets placeholder (`validation/`) with usage notes

### Changed
- deasmiigs renamed from "decompiler" to "source recovery engine" to reflect CIDAR capabilities
- deasmiigs module count: 47 (up from initial release)
- CTest suite: 50 tests passing (up from 26)
- Full compile → assemble → link pipeline producing working Apple IIgs S16 executables
- cciigs: 152 end-to-end tests passing
- pciigs: 115 end-to-end tests passing
- Documentation refresh across README, CLAUDE.md, ARCHITECTURE.md, STATUS.md
- `libdisk` directory creation and recursive delete support documented
- Validation scripts now use repo-relative paths with env overrides
- `runiigs` boot image messaging tightened

### Fixed
- LSP integration test robustness on Windows (stdio parsing, timeouts)
- GCC/Clang warnings across core tools and libraries
- Equate round-trip: AM_ABSOLUTE_X and AM_ABSOLUTE_Y `!` prefix for ZP-range values
- Flow tracer Phase 5/6 convergence interference (inline string vs trampoline re-trace)
- MSVC silent missing prototype causing pointer truncation on x64

## [2.1.2] - 2026-01-20

### Fixed

#### Cross-Platform CI Compatibility
- **getopt_compat.h**: Renamed from `getopt.h` to avoid shadowing system `<getopt.h>` on macOS/Linux
- **strcasecmp/strncasecmp**: Added proper `#ifdef _MSC_VER` guards, use standard POSIX functions on non-MSVC
- **strdup**: Replaced `_strdup` with standard `strdup` on POSIX systems
- **io_patterns.c**: Fixed platform compatibility using `platform_compat.h` instead of `#ifdef _WIN32`
- **symbol_lookup.h**: Renamed `symbol_type_t` to `sym_lookup_type_t` to avoid conflicts with lib65816
- **CMakeLists.txt**: Added `_GNU_SOURCE` compile definition for GCC/Clang to enable `getopt_long`

### Changed
- All main.c files now use conditional includes for getopt:
  - MSVC: `#include "getopt_compat.h"`
  - POSIX: `#include <getopt.h>`

---

## [2.1.1] - 2026-01-18

### Added

#### Resource Compiler (reziigs)
- **New tool**: Complete resource compiler for Apple IIgs Rez files
- Lexer, parser, and output modules for resource file compilation
- Support for rVersion, rComment, rPString, rIcon, rMenu, rWindow, and more
- Integrated into main build system

#### Decompiler Enhancements (deasmiigs)
- **AI-Assisted Decompilation**: `--ai-name`, `--ai-describe` with Ollama LLM integration
- **Intermediate Representation**: `--ir`, `--ir-json` for advanced tooling
- **ProDOS 8 Support**: `--prodos8` for Apple II MLI call detection
- **Round-Trip Validation**: `--validate`, `--validate-exact`, `--validate-json`
- **OMF Inspection**: `--inspect`, `--inspect-segments`, `--inspect-relocs`, `--inspect-symbols`
- **File Comparison**: `--compare`, `--compare-hex`, `--compare-json`
- 45 analysis modules now fully wired and operational

#### Standard Macro Library (stdlib/)
- 8 macro files for Toolbox and GS/OS development
- QuickDraw, Events, Windows, Menus, Memory, Control, Dialog macros
- GS/OS file operation macros

#### Build System
- GitHub Actions release workflow for 4 platforms (Windows, macOS x64/ARM64, Linux)
- reziigs added to main CMakeLists.txt

### Fixed
- MSVC compatibility in reziigs (platform_compat.h, stdarg.h)
- lib65816 library target name in reziigs CMakeLists.txt

### Changed
- All documentation updated to reflect current feature status
- ROADMAP.md updated with completed features
- PLAN.md marked all 8 phases complete (Comprehensive Feature Integration Plan)

## [2.1.0] - 2025-01-05

### Added

#### New Directives
- **PHASE/DEPHASE**: Code phasing for relocated code. Allows assembling code that will run at a different address than where it's stored.
  ```asm
  PHASE $0300       ; Assemble as if at $0300
  ; ... code here uses $0300 addresses for labels/branches
  DEPHASE           ; Return to physical addressing
  ```

- **DC.P2/PSTR2**: 2-byte length-prefixed Pascal strings (little-endian).
  ```asm
  str DC.P2 "Hello"  ; Outputs: 05 00 48 65 6C 6C 6F
  ```

- **FILL**: Fill memory with a byte value.
- **FILLTO**: Fill memory up to a target address.
- **ALIGNFILL**: Align with custom fill byte.
- **SCOPE/ENDSCOPE**: Label scoping for local symbols.
- **REPEAT/ENDR**: Repeat block directive.

#### New Pseudo-Instructions
- **BRAS**: Smart branch that auto-selects BRL (±32KB) or JMP based on target distance.
  ```asm
  BRAS target       ; Uses BRL if in range, JMP otherwise
  ```

#### Expression Enhancements
- **Ternary operator**: C-style conditional expressions.
  ```asm
  val EQU DEBUG ? $FF : $00
  ```

- **Underscore separators**: Improved readability for numeric literals.
  ```asm
  addr EQU $1234_5678
  mask EQU %1111_0000_1111_0000
  size EQU 1_000_000
  ```

- **New expression functions**:
  | Function | Description |
  |----------|-------------|
  | `&DEFINED(sym)` | Returns 1 if symbol is defined, 0 otherwise |
  | `&STRLEN('str')` | Returns length of string literal |
  | `&HIBYTE(x)` | High byte (bits 8-15) |
  | `&LOBYTE(x)` | Low byte (bits 0-7) |
  | `&BANK(x)` | Bank byte (bits 16-23) |
  | `&HIGH(x)` | Alias for HIBYTE |
  | `&LOW(x)` | Alias for LOBYTE |
  | `&UPCASE(c)` | Convert character to uppercase |
  | `&LOWCASE(c)` | Convert character to lowercase |
  | `&BITCOUNT(x)` | Count number of set bits |
  | `&LOG2(x)` | Floor of log base 2 |
  | `&ISPOW2(x)` | Returns 1 if x is power of 2 |
  | `&MIN(a,b)` | Minimum of two values |
  | `&MAX(a,b)` | Maximum of two values |
  | `&ABS(x)` | Absolute value |
  | `&SGN(x)` | Sign (-1, 0, or 1) |
  | `&NOT(x)` | Logical NOT |

### Fixed
- Parser now correctly recognizes all v2.1.0 directives (PHASE, DEPHASE, PSTR2, etc.)

### Changed
- Version updated to 2.1.0 across all tools (asmiigs, linkiigs, deasmiigs, lib65816)

## [2.0.0] - 2025-12-31

### Added
- Complete rewrite with modular architecture
- Shared lib65816 library for assembler/disassembler/linker
- Full MPW IIgs assembler compatibility
- OMF v2.1 output format support
- Two-pass assembly with forward reference resolution
- Comprehensive macro system (MACRO/ENDM, LCLA/LCLC/LCLB, SETA/SETC/SETB)
- Conditional assembly (IF/ELSE/ENDIF, AIF, AGO)
- WHILE/ENDWHILE structured loops
- All 256 65816 opcodes with 27 addressing modes
- Long branch pseudo-instructions (JEQ, JNE, JCC, JCS, JMI, JPL, JVC, JVS)
- Auto-expansion of out-of-range branches
- Expression evaluator with full operator support
- Symbol table with scoping
- Listing file generation
- Cross-platform support (Windows, macOS, Linux)

## [1.0.0] - 2025-12-01

### Added
- Initial release
- Basic 65816 assembler functionality
- Simple directive support
