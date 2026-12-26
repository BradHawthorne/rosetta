# AD35driver.aii - Master Assembly File

| Property | Value |
|----------|-------|
| Component | AD35driver.aii - Master Assembly File |
| Location | Bank $FF |
| Address Range | $FF3400 - $FF55FF |
| Size | 8,704 bytes |


## Purpose

This is the top-level assembly source file for the Apple IIGS 3.5" floppy disk driver firmware. It serves as the master include file that pulls together all driver components into a single assembly unit. The assembled output occupies ROM addresses `$FF3400`-`$FF55FF` (8,704 bytes).

The driver handles both GCR (400K/800K) and MFM (720K/1440K) disk formats using the IWM and SWIM disk controllers, and is invoked by SmartPort firmware to service disk I/O requests from GS/OS or ProDOS.

## Architecture

```
                         +---------------------+
                         |   SmartPort Layer    |
                         |  (ROM, calls driver) |
                         +----------+----------+
                                    |
                                    v
  +------------------------------------------------------------------+
  |                    AD35driver.aii (this file)                     |
  |                   ORG $FF3400 - $FF55FF                          |
  |------------------------------------------------------------------|
  |  Global Config:  VERSION=$3000, CODE=$FF, DATA_BANK=$E1          |
  |------------------------------------------------------------------|
  |                                                                  |
  |  +--------------+  +-----------------+  +-----------+  +-------+ |
  |  | mainline.aii |  | subroutines.aii |  | read.aii  |  |write. | |
  |  |              |  |                 |  |           |  |aii    | |
  |  | Entry point  |  | IWM/SWIM access |  | GCR/MFM  |  |GCR/  | |
  |  | Cmd dispatch |  | Drive sense/cmd |  | read      |  |MFM   | |
  |  | Init/Status  |  | Timing loops    |  | Nibble    |  |write  | |
  |  | Control/Seek |  | Bank switching  |  | decode    |  |Nibble | |
  |  | Format       |  | Hook dispatch   |  | tables    |  |encode | |
  |  +--------------+  +-----------------+  +-----------+  +-------+ |
  |                                                                  |
  |  FillTo $FF5600 (pad remaining space with $00)                   |
  +------------------------------------------------------------------+
                  |                              |
                  v                              v
        +------------------+          +-------------------+
        | Zero Page $42-61 |          | Bank $E1 Vars     |
        | (shared w/SPort) |          | $E10F00-$E10FFF   |
        +------------------+          +-------------------+
```

## Key Sections

### Global Configuration Equates

| Symbol | Value | Description |
|--------|-------|-------------|
| `VERSION` | `$3000` | Firmware version 3.0 (BCD encoded) |
| `CYAREG` | `$C036` | Mega II speed/mapping control register |
| `CODE` | `$FF` | ROM bank for driver execution |
| `CODE_BANK` | `$FF0000` | Full 24-bit ROM base address |
| `FAKE_IT` | `$00` | Bank for I/O space access |
| `DATA_BANK` | `$E1` | Persistent variable storage bank |
| `POWER1/2` | `$0FB6/$0FB7` | SmartPort cold-boot validation bytes |
| `A35DRIVER` | `$3400` | Driver base offset within bank $FF |
| `A35LGTH` | `$2200` | Total allocated ROM space (8,704 bytes) |

### Include File Sequence (Order-Critical)

1. **`AD35.REV.HIST.aii`** - Revision history documentation
2. **`equates.aii`** - All hardware/software constant definitions
3. **`mainline.aii`** - Command dispatch and high-level operations
4. **`subroutines.aii`** - Utility routines
5. **`read.aii`** - Read logic with page-aligned nibble tables
6. **`write.aii`** - Write logic and nibble encoding

### Assembly Directives

- `MACHINE M65816` - Targets the 65C816 processor
- `LONGA OFF / LONGI OFF` - 8-bit accumulator and index registers
- `WITH AD35_ZPAGE` - Zero page variable scope ($42-$61)
- `WITH E1_AD35VARS` - Bank $E1 variable scope ($E10F00+)

## Critical Constraints

1. **Include order is critical**: The nibble decode tables (`DNIBTAB`, `NIBTAB`) in `read.aii` must land at page-aligned addresses. The table is accessed using the encoded nibble value as an index, so byte position directly determines decode correctness.

2. **Write accumulator trick**: During write operations, the upper 8 bits of the 16-bit accumulator hold extra nibble bits. The driver toggles between 8-bit and 16-bit accumulator modes (`REP #$20` / `SEP #$20`) to access both halves without extra memory operations.

3. **Size constraint**: All code must fit within `A35LGTH` ($2200 = 8,704 bytes). The `FillTo` directive pads remaining space and will generate an error if code exceeds the allocation.

## Cross-References

- **equates.aii** - All constants and memory layouts referenced here
- **AD35.REV.HIST.aii** - Documents evolution from UniDisk 3.5 through ROM 3.0
- **AD35Driver.make** - Build script that assembles this file
- **../BuildFFROM** - ROM builder that places output at offset $3400
- **mainline.aii** - Contains `DSONY_ENTRY`, the actual entry point label