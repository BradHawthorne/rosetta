# Apple IIGS ROM Bank Documentation

This document provides documentation for known ROM bank variants.

## Overview

The Apple IIGS ROM is organized into 64KB banks:
- **Bank $FC** - Toolbox Dispatch (256KB ROMs only)
- **Bank $FD** - Toolbox Code (256KB ROMs only)
- **Bank $FE** - Toolbox Entry / Core Tools
- **Bank $FF** - Firmware (Serial, SmartPort, Monitor, Applesoft)

128KB ROMs (ROM 00, ROM 01, Alpha, BT) contain only banks $FE and $FF.
256KB ROMs (ROM 03, ROM 04, Tenspeed) contain all four banks.

---

## Bank $FC - Toolbox Dispatch

### Variants: 1 (shared across all 256KB ROMs)

| Checksum | ROM Versions | Notes |
|----------|--------------|-------|
| `dbe41a805acef4f4` | ROM03, ROM04, Tenspeed | 100% identical across all |

**Components:**
- System Managers (Memory Manager, Scheduler, etc.)
- Tool dispatch tables
- Toolbox initialization code

**Definition File:** `rom04_bank_fc.json`

---

## Bank $FD - Toolbox Code

### Variants: 1 (shared across all 256KB ROMs)

| Checksum | ROM Versions | Notes |
|----------|--------------|-------|
| `528356bdc123a63b` | ROM03, ROM04, Tenspeed | 100% identical across all |

**Components:**
- UI Managers (Menu, Window, Control, Dialog)
- List Manager
- Scrap Manager
- Font Manager extensions

**Definition File:** `rom04_bank_fd.json`

---

## Bank $FE - Toolbox Entry

### Variants: 5 unique

| Checksum | ROM Version | Similarity to ROM04 | Notes |
|----------|-------------|---------------------|-------|
| `56269dfed01739d4` | Alpha | 4.4% | Earliest known, very different |
| `43ebac058a1cdb68` | BT, ROM01 | 3.1% | Shared between BT and ROM01 |
| `8df632b31362c926` | ROM01/PVT92 | 1.9% | No reset vector (this IS $FE) |
| `bf5adc093be8562f` | ROM03, ROM04 | 100% | Production toolbox |
| `41dfb3c90aa747e3` | Tenspeed | 99.9% | 41 bytes differ from ROM03/04 |

**Evolution:**
- Alpha/BT/ROM01 toolbox is completely different from ROM03/04
- 128KB ROMs had minimal toolbox in ROM; most tools loaded from disk
- 256KB ROMs (ROM03+) have full toolbox in ROM

**Definition Files:**
- `rom04_bank_fe.json` - Reference (ROM03/04)
- `rom01_bank_fe.json` - ROM01 version
- `alpha_bank_fe.json` - Alpha version (stub)
- `tenspeed_bank_fe.json` - Tenspeed variant

---

## Bank $FF - Firmware

### Variants: 7 unique

| Checksum | ROM Version | Similarity to ROM04 | Reset Vector |
|----------|-------------|---------------------|--------------|
| `22af41422ef9165c` | Alpha | 21.3% | $FA62 |
| `fe428384ffdd3812` | BT | 23.8% | $FA62 |
| `6c475f3b12f95bae` | ROM01 | 23.8% | $FA62 |
| `d7e1242fc086e6ed` | ROM01/PVT92 | 24.0% | $FA62 |
| `e39b6fb81cc9efab` | ROM03 | 82.9% | $FA62 |
| `0e5f2c076a37b310` | Tenspeed | 82.9% | $FA62 |
| `c75b0c6934d78b31` | ROM04 | 100% | $FA62 |

### Component-Level Analysis (vs ROM04)

| Component | Size | Alpha | BT | ROM01 | ROM03 | Tenspeed | ROM04 |
|-----------|------|-------|-----|-------|-------|----------|-------|
| Serial | 7174 | 4% | 1% | 1% | 100% | 100% | 100% |
| AppleTalk | 3 | 33% | 0% | 0% | 100% | 100% | 100% |
| SerialData | 6135 | 4% | 1% | 1% | 100% | 100% | 100% |
| AD35 | 8704 | 3% | 2% | 2% | 9% | 9% | 100% |
| SmartPort | 3584 | 2% | 2% | 2% | 18% | 18% | 100% |
| Diagnostics | 4608 | 2% | 1% | 1% | 100% | 100% | 100% |
| Monitor | 18944 | 2% | 1% | 1% | 98% | 98% | 100% |
| SlotROMs | 2048 | 30% | 52% | 52% | 100% | 100% | 100% |
| VideoFW | 2048 | 31% | 99% | 99% | 100% | 100% | 100% |
| Applesoft | 12288 | 93% | 96% | 96% | 100% | 100% | 100% |

**Key Observations:**
1. **Applesoft BASIC** is the most stable component (93-100% across all versions)
2. **Video Firmware** stabilized early (99% by BT/ROM01)
3. **Serial driver** was completely rewritten for ROM03 (uses JMP $000C signature)
4. **AD35 and SmartPort** were majorly rewritten between ROM03 and ROM04 (bug fixes)
5. **Monitor** is 98% similar between ROM03 and ROM04 (minor tweaks)

**Definition Files:**
- `rom04_bank_ff.json` - Reference (ROM04, a future ROM revision)
- `rom03_bank_ff.json` - ROM03 (81% similar to ROM04)
- `rom01_bank_ff.json` - ROM01 version
- `alpha_bank_ff.json` - Alpha version (stub)
- `bt_bank_ff.json` - BT version (stub)
- `tenspeed_bank_ff.json` - Tenspeed variant

---

## ROM Version Timeline

| Date | ROM Version | Size | Banks | Notes |
|------|-------------|------|-------|-------|
| 1986-03-10 | Alpha 2.0 | 128KB | FE, FF | Earliest known IIGS ROM |
| 1986-06-26 | BT ROM | 128KB | FE, FF | Development ROM, shares $FE with ROM01 |
| 1987 | ROM 00 | 128KB | FE, FF | Pre-production |
| 1987 | ROM 01 | 128KB | FE, FF | First production ROM |
| 1988-1989 | Tenspeed | 256KB | FC-FF | Development variant, close to ROM03 |
| 1989 | ROM 03 | 256KB | FC-FF | Production 256KB ROM |
| 1990 | ROM 04 | 256KB | FC-FF | Prototype (a future ROM revision), bug fixes |

---

## Fingerprint Database

All bank checksums are cataloged in:
- `bank_fingerprints.py` - Python dict for code use
- `bank_catalog.json` - Full catalog with metadata

To identify an unknown bank:
```python
from romiigs.core.rom_file import KNOWN_BANK_FINGERPRINTS
import hashlib

checksum = hashlib.md5(bank_data).hexdigest()[:16]
info = KNOWN_BANK_FINGERPRINTS.get(checksum)
if info:
    rom_ver, bank_id, description = info
```

---

## Contributing New ROM Versions

If you encounter an unknown bank checksum, please consider contributing:
- Open a GitHub issue at https://github.com/BradHawthorne/rosetta/issues with the ROM fingerprint/hash metadata only (the unknown bank checksums, the ROM size, and any provenance information you have).
- Never attach or send copyrighted ROM images.

---

*Generated: 2026-01-31*
*Total unique banks documented: 15*
