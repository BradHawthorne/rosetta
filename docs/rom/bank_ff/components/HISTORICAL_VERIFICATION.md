# ROM4 Historical Verification Notes

| Property | Value |
|----------|-------|
| Component | ROM4 Historical Verification Notes |
| Location | Bank $FF |
| Address Range | $FF0000 - $FFFFFF |
| Size | 65,536 bytes |


## Overview

This document cross-references the prototype Bill of Materials (BOM) with ROM4 source code comments, author attributions, and hardware assumptions.

## Prototype BOM Summary (Prototype #5)

**Board**: 4933-22-0001
**Date Codes**: 1990-1991
**ROM Label**: 4933-02-0057, dated June 1991

### Key Hardware Findings

| Component | BOM Value | ROM4 Source Reference | Notes |
|-----------|-----------|----------------------|-------|
| CPU | G65SC816P-4 (4MHz) | All 65816 assembly | Standard IIGS CPU |
| Floppy Controller | **IWM** (343S0052B) | AD3.5Driver supports IWM+ISM | See analysis below |
| SCC | Z8530 | Serial driver equates | Standard IIGS SCC |
| DOC | 344S0049-B | Sound diagnostics | Ensoniq 5503 |
| ROM Size | 512KB EPROM | BuildFFROM: 256KB ($FC-$FF) | Larger EPROM allows prototyping |
| RAM | 2MB (4× 4Mbit) | Standard IIGS memory map | |
| SCSI | L53C80JC2 + custom PAL | Not in firmware ROM | Separate SCSI card ROM |

## IWM vs SWIM Analysis

### BOM Finding

The prototype #5 uses the **IWM** (Integrated Wozniak Machine), part number 343S0052B, dated 9030 (week 30, 1990).

This is significant because:
- Production ROM 03 machines use the **SWIM** (SuperWoz Integrated Machine)
- SWIM adds ISM mode for MFM encoding (1440K SuperDrive support)
- IWM-only machines are limited to GCR formats (400K/800K)

### Source Code Evidence

The AD3.5Driver explicitly supports both chips:

```
From write.aii:
;   GCR (Group Coded Recording) - 800K format, uses IWM chip
;   MFM (Modified Frequency Modulation) - 1440K format, uses ISM (SWIM)
```

The driver includes conditional paths:
- `WriteData~GCR` - Works with IWM
- `mfmWriteData` - Requires ISM (SWIM in ISM mode)

### Implications

1. **Prototype #5** (with IWM) could only test GCR code paths
2. **MFM/1440K testing** required SWIM-equipped boards
3. The ROM4 source code was designed for production SWIM hardware
4. This may explain why some prototypes have "bodge wires" - hardware updates

## Author Attribution Verification

### Source Code Authors vs BOM Timeline

| Author | Component | Source Comment | BOM Date | Match |
|--------|-----------|----------------|----------|-------|
| MSA (Michael Askins) | Serial | "Michael S. Askins" in header | Pre-1986 | OK |
| FAB (Fern Bachman) | Serial, Diag | "Fern Bachman" fixes | 1986-1987 | OK |
| JOA (Joe Abram) | All | AsmIIGS conversion May 1991 | ROM: 6/91 | **Match** |
| BS Soh | Diagnostics | "Gyro" (ROM 03) additions | 1988 | OK |
| Ray Montagne | Sound Diag | DOC tests | Pre-1987 | OK |
| Karl Grabe | Diagnostics | Cork, Ireland facility | 1985 | OK |

The June 1991 ROM EPROM label matches JOA's AsmIIGS conversion timeline.

## Custom PAL Analysis (EUB3)

The SCSI subsystem PAL (EUB3) is labeled "0055" with date code 06/91:

- **Engineering number**: 0055 (not production 342-xxxx format)
- **Package**: PAL16L8 in PLCC-20
- **Date**: Matches ROM4 conversion timeline

The PAL connects:
- L53C80JC2 SCSI controller
- Dual 74LS373 latches
- Dual 74LS245 transceivers
- Apple II bus

**Status**: PAL logic not in ROM4 source (separate SCSI card firmware)

## Clock Frequencies

| Oscillator | BOM Value | Source Reference | Purpose |
|------------|-----------|-----------------|---------|
| OS1 | 28.63636 MHz | Standard IIGS master | Video, CPU timing |
| OS2 | 15.6672 MHz | Serial driver | Baud rate generation |

Both match standard IIGS specifications.

## Verification Summary

| Check | Status | Notes |
|-------|--------|-------|
| CPU architecture match | **PASS** | G65SC816P-4 matches all source |
| Floppy driver compatibility | **PASS** | IWM supported, SWIM optional |
| Serial port hardware | **PASS** | Z8530 SCC matches equates |
| Sound chip match | **PASS** | DOC 344S0049-B for diagnostics |
| Author dates consistent | **PASS** | June 1991 ROM matches conversion |
| ROM size adequate | **PASS** | 512KB EPROM > 256KB ROM image |

## Open Questions

1. **Were MFM routines ever tested on prototype #5?**
   - Unlikely without SWIM hardware
   - Later prototypes (#12) may have SWIM

2. **What was the SCSI PAL programmed with?**
   - Separate firmware, not in ROM4 source
   - May need reverse engineering from PCB traces

3. **Why 512KB EPROM for 256KB ROM?**
   - Standard part availability
   - Room for debugging/expansion
   - Easier UV erasure window access

---

*Verified: 2026-01-26*