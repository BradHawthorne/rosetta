# Apple IIGS ROM Archaeology Report

## Executive Summary

This report documents the analysis of all available Apple IIGS ROM variations, identifying unique versions, byte-swapped dumps, and differences between production and prototype ROMs.

## ROM Inventory

### Unique ROM Versions Identified

| Version | Date | Size | Banks | Notes |
|---------|------|------|-------|-------|
| Alpha 2.0 | 1986-03-10 | 128KB | Unique | Earliest known prototype |
| BT ROM | 1986-06-26 | 128KB | Shares B0 with ROM00 | Pre-production |
| ROM 00 (342-0077-A) | ~1986 | 128KB | Production | First production ROM |
| ROM 01 (342-0077-B) | ~1987 | 128KB | Production | Minor revision |
| ROM 3 | 1988-1989 | 256KB | Production | 341-0728 + 341-0748/0749 |
| ROM 3 Tenspeed | Late 1988 | 256KB | Unique FE/FF | Prototype, 44 byte diffs from ROM3 |
| ROM 4 | ~1991 | 256KB | Unique FF | Final prototype |

### Bank Checksums (MD5, first 12 chars)

#### 256KB Full ROMs
| ROM | Bank FC | Bank FD | Bank FE | Bank FF |
|-----|---------|---------|---------|---------|
| ROM3.bin | dbe41a805ace | 528356bdc123 | bf5adc093be8 | e39b6fb81cc9 |
| Tenspeed | dbe41a805ace | 528356bdc123 | 41dfb3c90aa7 | 0e5f2c076a37 |
| ROM 4 | dbe41a805ace | 528356bdc123 | bf5adc093be8 | c75b0c6934d7 |

#### 128KB Half-ROMs
| ROM | Bank 0 | Bank 1 |
|-----|--------|--------|
| Alpha 2.0 | 56269dfed017 | 22af41422ef9 |
| BT ROM | 43ebac058a1c | fe428384ffdd |
| ROM 00 | 43ebac058a1c | 6c475f3b12f9 |
| ROM 01 | d7e1242fc086 | 8df632b31362 |
| ROM3 FC-FD (341-0728) | dbe41a805ace | 528356bdc123 |
| ROM3 FE-FF (341-0748) | e39b6fb81cc9 | bf5adc093be8 |
| ROM3 FE-FF (341-0749) | e39b6fb81cc9 | fcd6bcb56c16 |

## Issues Discovered

### Issue 1: Byte-Swapped Chip Dumps

Several ROM chip dumps have banks in the wrong order:

**PVT92 = Byte-swapped ROM 01**
- PVT92 Bank 0: 8df632b31362 = ROM 01 Bank 1
- PVT92 Bank 1: d7e1242fc086 = ROM 01 Bank 0
- **Fix**: Swap banks to restore correct order

**341-0748 vs 341-0748 (new)**
- 341-0748: B0=e39b6fb81cc9, B1=bf5adc093be8 (WRONG ORDER)
- 341-0748 (new): B0=bf5adc093be8, B1=e39b6fb81cc9 (CORRECT)
- **Finding**: The "(new)" versions have corrected bank order

### Issue 2: ROM3 FE-FF Chip Variations

The 341-0749 chip has a unique Bank 1 (fcd6bcb56c16) not found in any other ROM:
- This may represent a different ROM3 revision
- Requires further investigation to determine if functional

### Issue 3: ROM3.bin Reference Composition

The ROM3.bin reference file is correctly composed of:
- Banks FC-FD: Match 341-0728 chip (Toolbox)
- Banks FE-FF: Match 341-0748 (new) chip (Monitor/Firmware)

## ROM Memory Map

### Bank $FF (Firmware) - 64KB
| Address | Size | Component | ROM3=ROM4? |
|---------|------|-----------|------------|
| $FF0000 | 4KB | Serial Driver | SAME |
| $FF1000 | 8KB | (Data/Tables) | SAME |
| $FF3400 | 8KB | AD3.5 Driver | DIFFERENT |
| $FF5600 | 3.5KB | SmartPort Driver | DIFFERENT |
| $FF6400 | 4.5KB | (SmartPort cont.) | DIFFERENT |
| $FF7600 | 18.5KB | Monitor | DIFFERENT (minor) |
| $FFC100 | 256B | C1XX Serial Port 1 | SAME |
| $FFC200 | 256B | C2XX Serial Port 2 | SAME |
| $FFC300 | 256B | C3XX 80-column | SAME |
| $FFC400 | 256B | C4XX Mouse | SAME |
| $FFC500 | 256B | C5XX SmartPort | SAME |
| $FFC600 | 256B | C6XX Disk II | SAME |
| $FFC700 | 256B | C7XX AppleTalk | SAME |
| $FFF800 | 2KB | Autostart ROM | SAME |

### Bank $FE (Extended ROM) - 64KB
| Address | Size | Component |
|---------|------|-----------|
| $FED000 | 42KB | Applesoft BASIC (part) |

### Banks $FC-$FD (Toolbox) - 128KB
| Content | Notes |
|---------|-------|
| Toolbox ROM | Identical across ROM3/ROM4 |

## ROM3 vs ROM4 Differences

### Summary
- **Total differences**: ~11,500 bytes in Bank FF
- **Main changed areas**: AD3.5 Driver, SmartPort Driver, Monitor patches

### Detailed Diff Regions
| Address Range | Size | Component |
|---------------|------|-----------|
| $FF3400-$FF5375 | 8,054 bytes | AD3.5 Driver (major rewrite) |
| $FF5601-$FF5607 | 7 bytes | SmartPort dispatch |
| $FF5678-$FF6264 | 3,053 bytes | SmartPort code |
| $FF7B72-$FF7BF1 | 128 bytes | Monitor code |
| $FF82ED-$FF841E | 306 bytes | Monitor code |
| Various single bytes | ~20 bytes | Patches/fixes |

## ROM3 vs Tenspeed Differences

### Summary
- **Total differences**: 85 bytes total (41 in FE, 44 in FF)
- **Nature**: Code optimizations and branding change

### Key Discovery: "Turbo" Internal Codename

At address $FF7B72, the system identification string differs:
- **ROM3**: `Apple IIgs` (C1 F0 F0 EC E5 C9 C9 E7 F3)
- **Tenspeed**: `Turbo ->28` (D4 F5 F2 E2 EF AD BE B2 B8)

This confirms **"Turbo"** was an internal codename for this ROM revision, and "->28" likely refers to build/version 28.

### Detailed Changes

| Address | Size | Description |
|---------|------|-------------|
| $FE345F | 41 bytes | Toolbox/Applesoft code optimization |
| $FF6232 | 33 bytes | SmartPort driver code changes |
| $FF7B72 | 9 bytes | Branding: "Apple IIgs" -> "Turbo ->28" |
| $FFFFF6 | 2 bytes | Entry vector changed ($6250 -> $F283) |

### Analysis
The code changes appear to be optimizations - several branch offsets are 2 bytes shorter in Tenspeed, suggesting code was tightened up. This prototype represents a development branch that diverged from production ROM3.

## Prototype ROM Analysis

### Known Prototypes
1. **Alpha 2.0 (March 1986)** - Very early, unique code
2. **BT ROM (June 1986)** - Pre-production testing
3. **Tenspeed (Late 1988)** - Near-final ROM3 candidate
4. **ROM 4 (~1991)** - Final prototype

### Alpha 2.0 ROM (March 10, 1986) - Archaeological Finds

**Build Information:**
- Build timestamp: "8:00:00 March 10, 1986"
- Internal contact string: "Alpha 2.0 diags. 7-Mar-86. Contact: Karl x6083"
- Product name: "Apple //'ing - Alpha 2.0"

**Debug Messages:**
- "I really didn't boot over AppleTalk." (humorous debug string)
- Port naming: "Port 1 / Port 2 / AppleTalk" (pre-production naming)

**Key Differences from Production:**
- Copyright: "Copyright 1978-1986 by Apple Computer, Inc."
- Control Panel options different from production

### BT ROM (June 26, 1986) - Archaeological Finds

**Build Information:**
- Build timestamp: "18:00:00 June 18, 1986"
- **Embedded credits string**: "(C) Apple, 1986, Greg Seitz, Peter Richert, Ed Lai"

**Key Changes from Alpha:**
- Product name finalized: "Apple //gs"
- Port naming changed: "Printer / Modem / AppleTalk" (user-friendly names)
- Control Panel more complete with all production options
- Copyright updated: "Copyright 1977-1986 by Apple Computer, Inc."

### Prototype Functionality Assessment

| Prototype | Expected Functionality |
|-----------|----------------------|
| Alpha 2.0 | Likely non-functional without hardware match |
| BT ROM | Possibly functional on early IIGS |
| Tenspeed | Should be fully functional (ROM3 variant) |
| ROM 4 | Should be fully functional |

## Recommendations

### For ROM Preservation
1. Create "corrected" versions of byte-swapped dumps
2. Document the 341-0749 unique Bank 1 contents
3. Investigate if 341-0749 represents a distinct ROM revision

### For Emulation
1. Use ROM3.bin as reference for ROM3 emulation
2. Use the ROM 4 dump for ROM4 emulation
3. Consider supporting Tenspeed as a ROM3 variant

### For Development/Debugging
1. Tenspeed could be used to identify ROM3 bug fixes
2. Compare AD3.5 driver between ROM3/ROM4 for improvements
3. The prototype ROMs may reveal development history

---
*Generated: January 2026*
*Tool: Rosetta IIGS Toolchain*
