# 65GS832 Test Files

**Last reviewed:** January 22, 2026

Test files for the 65GS832 32-bit CPU extensions.

## Test Files

- **test_32bit.s** - Basic 32-bit immediate mode test
- **test_32bit_addr.s** - 32-bit long addressing mode test
- **test_jml_32bit.s** - JML indirect long with 32-bit addressing
- **test_long_y.s** - Long absolute,Y addressing mode test
- **test_65gs832_all.s** - Comprehensive test of all 32-bit features

## 65GS832 32-bit Mode

The 65GS832 extends the 65816 with 32-bit mode, controlled by the WDM instruction:

- `WDM #$32` - Enable 32-bit mode (sets e32_flag)
- `WDM #$00` - Disable 32-bit mode (clears e32_flag)

## Features in 32-bit Mode

| Feature | 16-bit Mode | 32-bit Mode |
|---------|-------------|-------------|
| Immediate (A) | 2 bytes | 4 bytes |
| Immediate (X/Y) | 2 bytes | 4 bytes |
| Long Absolute | 3 bytes (24-bit) | 4 bytes (32-bit) |
| Long Absolute,X | 3 bytes (24-bit) | 4 bytes (32-bit) |
| Long Absolute,Y | 3 bytes (24-bit) | 4 bytes (32-bit) |
| Indirect Long | 2 bytes | 4 bytes |

## Running Tests

```bash
# Assemble
asmiigs test_65gs832_all.s -o test.omf -l test.lst

# Disassemble (with 32-bit mode tracking)
deasmiigs --cpu 65GS832 --native --longa --longi --bytes test.bin
```
