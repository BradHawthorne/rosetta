# EXT32 Test Fixtures

**Status:** experimental. `EXT32` is a **non-standard 32-bit superset of the 65816
instruction set** modeled end-to-end by the toolchain (both `asmiigs` and
`deasmiigs` understand it). It is not a shipping or physical CPU — these fixtures
exercise the assembler's ability to size operands under a 32-bit mode and the
disassembler's ability to track that mode back out. Treat the encodings here as a
research vehicle, not a stable ABI.

The `EXT32` target is selected either in-source with the `MACHINE EXT32` directive
(alias `CPU EXT32`) or on the command line with `--cpu EXT32` (case-insensitive;
alias `E32`). All fixtures in this directory set `MACHINE EXT32` at the top, so no
extra CLI flag is required to assemble them.

## Test Files

| File | Focus |
|------|-------|
| `test_32bit.s`      | Basic 32-bit immediate (`LDA/LDX/LDY #imm32`) |
| `test_32bit_addr.s` | 32-bit long absolute and long absolute,X addressing |
| `test_jml_32bit.s`  | `JML [indirect]` with 32-bit indirect-long addressing |
| `test_long_y.s`     | Long absolute,Y addressing (an `EXT32`-only mode) |
| `test_ext32_all.s`  | Comprehensive pass over every 32-bit addressing form |

## The WDM mode switch

`EXT32` reuses the 65816's otherwise-reserved `WDM` opcode (`$42`, a two-byte
instruction: opcode + signature byte) as an in-stream mode marker. The assembler
statically tracks a `e32_flag` in its CPU state and uses it to widen operands —
analogous to how `LONGA`/`LONGI` track the `M`/`X` flags to size immediates:

| Marker | Bytes | Effect |
|--------|-------|--------|
| `WDM #$32` | `42 32` | set `e32_flag` — enter 32-bit mode |
| `WDM #$00` | `42 00` | clear `e32_flag` — return to 16/24-bit mode |

Any other `WDM` signature byte is left as a reserved no-op. The flag only affects
sizing when the active target is `EXT32`; on a plain `65816` target it is inert.

```
  MACHINE EXT32
        LDA  >$123456        e32=0  ->  3-byte (24-bit) long absolute
        WDM  #$32            ------------ e32 := 1 ------------
        LDA  >$12345678      e32=1  ->  4-byte (32-bit) long absolute
        WDM  #$00            ------------ e32 := 0 ------------
        LDA  >$C0FFEE        e32=0  ->  back to 3-byte long absolute
```

## Operand widths by mode

| Addressing form   | 16/24-bit mode (`e32=0`) | 32-bit mode (`e32=1`) |
|-------------------|--------------------------|-----------------------|
| Immediate, A      | 2 bytes                  | 4 bytes               |
| Immediate, X / Y  | 2 bytes                  | 4 bytes               |
| Long absolute     | 3 bytes (24-bit)         | 4 bytes (32-bit)      |
| Long absolute,X   | 3 bytes (24-bit)         | 4 bytes (32-bit)      |
| Long absolute,Y   | 3 bytes (24-bit)         | 4 bytes (32-bit)      |
| Indirect long     | 2 bytes                  | 4 bytes               |

Outside 32-bit mode, immediate widths follow `LONGA`/`LONGI` as usual (1 byte in
8-bit mode, 2 bytes in 16-bit mode). When `e32_flag` is set, immediates become
4 bytes unconditionally — it overrides the `M`/`X` size — and long-address forms
switch from 24- to 32-bit operands.

Note that **long absolute,Y is an `EXT32`-only addressing mode** — the base 65816
has no `abs long,Y` form. On a `65816` target `asmiigs` rejects it (see the guard
test [`../invalid_65816_long_y.s`](../invalid_65816_long_y.s), which is wired into
`ctest` as `asmiigs_invalid_65816_long_y`); with `EXT32` selected it is encoded via
the `$42` `WDM` prefix followed by the `abs,Y` opcode and a 3- or 4-byte address.

## Running the fixtures

```bash
# Assemble (MACHINE EXT32 is in the source, so no --cpu flag needed)
asmiigs test_ext32_all.s -o test.omf -l test.lst

# Disassemble the produced OMF, tracking the 32-bit mode across WDM markers
deasmiigs --cpu EXT32 --native --longa --longi --bytes test.omf
```

`deasmiigs` defaults to `--format auto`, which detects the OMF produced above; the
`--native --longa --longi` flags seed the assumed entry mode, and the disassembler
flips its own `e32` state when it decodes each `WDM #$32` / `WDM #$00` marker.

## Scope

These fixtures cover only the 32-bit **operand-width** modes. The full `EXT32`
definition (in `libs/lib65816/src/opcodes.c`, `gs832_ext_table`) also adds
`WDM`-prefixed extension opcodes — integer math (`MUL`/`DIV`/`MOD`, signed and
unsigned), barrel-shift/rotate (`SHL`/`SHR`/`ASR`/`ROTL`/`ROTR`), `ADD`/`SUB`,
bit operations (`FFB`), register save/restore (`SAVR`/`RESR`/`CFRC`), ISA-mode
switches (`ENM`/`EXM`), general-purpose-register transfers (`TAR`/`TRA`/…), and
`HAL` traps — each encoded as `$42 <ext-byte>`. Those opcodes are defined in the
table but are out of scope for the fixtures in this directory, which target only
the operand-width modes.
