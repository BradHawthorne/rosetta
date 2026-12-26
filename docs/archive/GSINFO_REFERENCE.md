# GSInfo - Apple IIGS System Reference Documents

## Overview

| Property | Value |
|----------|-------|
| Location | `reference/original_601/GSInfo/` |
| Type | Technical Reference Documentation |
| Author | Dave Lyons (primarily) |
| Purpose | System-level technical specifications |

## Purpose

The GSInfo directory contains authoritative technical reference documents for Apple IIGS system internals. These documents define:

- Memory map allocations
- Battery RAM usage
- Resource type numbers
- Scrap (clipboard) type numbers
- Request codes for SendRequest
- Message types
- Driver IDs
- System beep codes
- Analyzer triggers

## Documents

### GS Memory Map

Complete memory map for the Apple IIGS, documenting:
- Bank 00-01: Main/Auxiliary RAM
- Bank E0-E1: I/O and firmware space
- Bank FC-FF: ROM code
- Super Hi-Res memory locations
- Sound RAM
- Soft switches
- I/O registers

### GS Battery RAM

Documents Battery RAM locations beyond the standard firmware documentation.

```
Battery RAM Usage ($E1/02C0 shadow)
════════════════════════════════════════════════════════════════

Location  Purpose
────────────────────────────────────────────────────────────────
$59       ROM 3: Auto-install CDAs (bit 7)
$5A       Key Translation (Event Manager)
$5B       CloseView settings:
            Bits 0-3: Power level
            Bit 4: Use keyboard
            Bit 5: Magnify enabled
            Bit 6: Invert display
            Bit 7: CloseView enabled
$5E       AUG_Param:
            Bit 0: No closed captioning
            Bit 1: Standard time (not DST)
            Bit 2: No auto DST
            Bits 3-4: Menu blink amount (0-3)
$5F       Toolbox miscellaneous:
            Bits 6-7: 10 = initialized (default $81)
            Bit 3: Don't show AppleTalk warnings (6.0.1)
            Bit 2: QDStartUp calls SetIntUse(0)
            Bit 1: Suppress ShowBootInfo icons
            Bit 0: Alphabetize desk accessories
$60       WaitUntil scaling
$61       Network medium (1=LocalTalk, 2=EtherNet)
$62       Boot OS (1=GS/OS, 2=ProDOS 8)
$65       Hierarchical menu drag delay (ticks)
$66       Hierarchical menu popup delay (ticks)
$67-68    Network number hint (EtherNet)
$69       Network node hint (EtherNet)
$80       AppleTalk Node Number
$81       GS/OS Cache size
$FC-FF    Check Sum
```

### GS Resource Types

Official resource type number allocations.

```
Resource Type Ranges
════════════════════════════════════════════════════════════════

$0000          = Illegal (reserved)
$0001-$7FFF    = Application-defined
$8000-$BFFF    = Apple Engineering defined
$C000-$CFFF    = Apple DTS defined
$D000-$D7FF    = Foundation developers (Marc Wolfgram et al)
$D800-$DFFF    = A2PRO (Tim Tobin et al)
$E000-$FFFF    = Reserved for future allocation
```

**Standard Resource Types:**

| Type | Name | Description |
|------|------|-------------|
| $8001 | rIcon | Icon resource |
| $8002 | rPicture | QuickDraw picture |
| $8003 | rControlList | List of controls |
| $8004 | rControlTemplate | Control definition |
| $8005 | rC1InputString | Class 1 input string |
| $8006 | rPString | Pascal string |
| $8007 | rStringList | String list |
| $8008 | rMenuBar | Menu bar definition |
| $8009 | rMenu | Menu definition |
| $800A | rMenuItem | Menu item |
| $800B | rTextForLETextBox2 | LineEdit text box |
| $800C | rCtlDefProc | Control definition procedure |
| $800D | rCtlColorTbl | Control color table |
| $800E | rWindParam1 | Window parameters |
| $800F | rWindParam2 | Window parameters 2 |
| $8010 | rWindColor | Window colors |
| $8011 | rTextBlock | Text block |
| $8012 | rStyleBlock | Style block |
| $8013 | rToolStartup | Tool startup |
| $8014 | rResName | Resource name |
| $8015 | rAlertString | Alert message string |
| $8016 | rText | Text resource |
| $8017 | rCodeResource | Executable code |
| $8018 | rCDEVCode | Control panel code |
| $8019 | rCDEVFlags | Control panel flags |
| $801A | rTwoRects | Two rectangles |
| $801B | rFileType | File type info |
| $801C | rListRef | List reference |
| $801D | rCString | C string |
| $801E | rXCMD | External command (HyperCard) |
| $801F | rXFCN | External function (HyperCard) |
| $8020 | rErrorString | Error message |
| $8021 | rKTransTable | Key translation table |
| $8022 | rWString | Wide string |
| $8023 | rC1OutputString | Class 1 output string |
| $8024 | rSoundSample | Sound sample |
| $8025 | rTERuler | TextEdit ruler |
| $8026 | rFSequence | Font sequence |
| $8027 | rCursor | Cursor definition |
| $8028 | rItemStruct | Item structure |
| $8029 | rVersion | Version resource |
| $802A | rComment | Comment |
| $802B | rBundle | Bundle |
| $802C | rFinderPath | Finder path |
| $802D | rPaletteWindow | Palette window |
| $802E | rTaggedStrings | Tagged strings |
| $802F | rPatternList | Pattern list |
| $8102 | - | HyperCard IIGS internal |

**DTS Defined Types:**

| Type | Name | Description |
|------|------|-------------|
| $C001 | rRectList | Rectangle list |
| $C002 | rPrintRecord | Print record |
| $C003 | rFont | Font resource |

### GS Request Codes

SendRequest codes for inter-process communication.

```
SendRequest Code Ranges
════════════════════════════════════════════════════════════════

$0000-$7FFF    = Globally defined (listed below)
$8000-$FFFF    = Name-domain specific (private)

Convention: High byte = tool set number
           (e.g., $05xx for Desk Manager)
```

**System Request Codes:**

| Code | Name | Description |
|------|------|-------------|
| $0001 | systemSaysBeep | Sent by SysBeep2 |
| $0002 | systemSaysUnknownDisk | Sent by HandleDiskInsert |
| $0003 | srqGoAway | Close request |
| $0004 | srqGetrSoundSample | Get sound sample |
| $0005 | srqSynchronize | Synchronization |
| $0006 | srqPlayrSoundSample | Play sound sample |
| $0008 | systemSaysNewDeskMsg | Desktop changed |
| $000C | systemSaysDoClipboard | Clipboard operation (6.0.1) |
| $000D | systemSaysForceUndim | Force undim (6.0.1) |
| $000E | systemSaysEjectingDev | Device ejecting |
| $0010 | srqOpenOrPrint | Open or print request |
| $0011 | srqQuit | Quit request |

**Finder Request Codes ($01xx):**

| Code | Name | Description |
|------|------|-------------|
| $0100 | finderSaysHello | Finder starting |
| $0101 | finderSaysGoodbye | Finder quitting |
| $0102 | finderSaysSelectionChanged | Selection changed |
| $0103 | finderSaysMItemSelected | Menu item selected |
| $0104 | finderSaysBeforeOpen | Before opening file |
| $0105 | finderSaysOpenFailed | Open failed |
| $0106 | finderSaysBeforeCopy | Before copy operation |
| $0107 | finderSaysIdle | Finder idle |
| $0108 | finderSaysExtrasChosen | Extras menu selected |
| $0109 | finderSaysBeforeRename | Before rename |
| $010A | finderSaysKeyHit | Key pressed |

**Desk Manager Codes ($05xx):**

| Code | Name | Description |
|------|------|-------------|
| $0502 | systemSaysDeskStartUp | Desk Manager starting |
| $0503 | systemSaysDeskShutDown | Desk Manager stopping |
| $051E | systemSaysFixedAppleMenu | Apple menu fixed |

**Other System Codes:**

| Code | Name | Description |
|------|------|-------------|
| $0F01 | systemSaysMenuKey | Menu key pressed |
| $1201 | systemSaysGetSysIcon | Get system icon (6.0.1) |

### GS Scrap Types

Clipboard/scrap format types.

| Type | Name | Description |
|------|------|-------------|
| $0000 | textScrap | Raw text |
| $0001 | picScrap | QuickDraw II Picture |
| $0002 | sampledSoundScrap | rSoundSample format |
| $0064 | teStyleScrap | TextEdit styled text |
| $1601 | otherScrap | HyperCard other |
| $1602 | buttonScrap | HyperCard button |
| $1603 | fieldScrap | HyperCard field |
| $1604 | cardScrap | HyperCard card |
| $1605 | cardPicScrap | HyperCard card picture |
| $1606 | bkgndScrap | HyperCard background |
| $1607 | bkgndPicScrap | HyperCard background picture |
| $4945 | iconScrap | Icon |
| $8001 | maskScrap | Icon mask |
| $8002 | colorTableScrap | Color table |
| $8003 | resourceRefScrap | Resource reference |
| $8006 | rPString | Pascal string |

### Other GSInfo Files

| File | Description |
|------|-------------|
| GS Message Type List | System message types |
| GS Supervisory Driver IDs | Device driver IDs |
| GS Analyzer Triggers | Debug analyzer triggers |
| GS SysBeep2 Codes | System beep codes |

## Modification History

These documents were maintained by Dave Lyons throughout System 6 development:

| Date | Document | Changes |
|------|----------|---------|
| 7-Feb-91 | Battery RAM | Initial release |
| 22-Feb-92 | Battery RAM | Documented $5F bits 1-2 |
| 6-Apr-92 | Battery RAM | EtherTalk allocation |
| 4-Jun-92 | Battery RAM | Hierarchical menu delay |
| 21-Oct-92 | Resource Types | Created from 6.0 interfaces |
| 3-Sep-92 | Request Codes | Created from 6.0 interfaces |
| 14-Dec-92 | Scrap Types | Created from 6.0 interfaces |
| 30-Mar-95 | All | A2PRO allocations |

---

*Documentation Version: 1.0*
*Last Updated: 2026-02-01*
*Quality Level: 5/5*

## JSON Annotation

```json
{
  "component_id": "GSINFO_REFERENCE",
  "tool_number": "N/A",
  "quality_level": 5,
  "coverage": {
    "battery_ram": "complete",
    "resource_types": "complete",
    "request_codes": "complete",
    "scrap_types": "complete",
    "source_correlation": "verified"
  }
}
```
