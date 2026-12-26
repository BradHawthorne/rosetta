# GS Battery RAM

## Overview

This document describes the Apple IIgs battery-backed CMOS RAM (BRAM) locations used for storing persistent system settings. The IIgs has 256 bytes of BRAM that retains user preferences, hardware configuration, and system state when the computer is powered off.

## Document Purpose

BRAM provides persistent storage for:
- Control panel settings (display type, RAM disk size, slot configuration)
- Toolbox preferences (menu blink, desk accessory sorting)
- Network configuration (AppleTalk node numbers, network medium)
- Accessibility options (CloseView settings)
- Boot preferences (GS/OS vs ProDOS 8)

## Document Format

Entries follow this pattern:
```
$XX  ParameterName    description
```

Where:
- `$XX` = Logical BRAM byte number (used with ReadBParam/WriteBParam)
- Bit fields are described as `bit N = meaning`

## Hardware Details

- **Chip**: Dallas DS1216 SmartWatch or equivalent CMOS RAM chip
- **Size**: 256 bytes total
- **Power**: 3.6V lithium battery on motherboard
- **Access**: Through battery RAM GLU (General Logic Unit) interface
- **Mirror**: BRAM is copied to $E1/02C0 at boot for fast firmware access

## Key BRAM Locations

### System Settings ($54-$5A)
| Address | Name | Description |
|---------|------|-------------|
| $54 | Reset RAM | Reset RAM at next Reset |
| $55 | Delay To Start | Boot delay in seconds |
| $56 | Acceleration | CPU speed setting |
| $57 | Maximum Speed | Maximum CPU speed limit |
| $5A | Key Translation | Keyboard layout selection |

### Accessibility ($5B)
**CloseView Settings** (screen magnification):
- Bits 0-3 (`cvPowerMask`): Magnification power (zoom level)
- Bit 4 (`cvUseKeys`): Keyboard shortcuts enabled
- Bit 5 (`cvMagnify`): Magnification currently active
- Bit 6 (`cvInvert`): Inverted color display
- Bit 7 (`cvEnabled`): CloseView master enable

### System Preferences ($5E)
**AUG_Param** (miscellaneous preferences):
- Bit 0: No closed captioning (Video Overlay Card)
- Bit 1: Standard time vs daylight saving time
- Bit 2: Auto daylight savings enable
- Bits 3-4: Menu item blink count (0-3)

### Toolbox Settings ($5F, $60)
**$5F - Toolbox Miscellaneous** (System 6.0+):
- Bits 6-7: Initialization signature (must be "10" binary)
- Bit 5: Reserved
- Bit 4: Reserved
- Bit 3: Suppress AppleTalk config warnings (planned for 6.0.1)
- Bit 2: QDStartUp calls SetIntUse(0)
- Bit 1: Suppress ShowBootInfo icons
- Bit 0: Alphabetize desk accessory lists
- **Default Value**: $81 (initialized, DA lists alphabetized)

**$60 - WaitUntil Scaling**: Timing adjustment for different CPU speeds

### Network Configuration ($61, $63-$69, $80)
| Address | Name | Description |
|---------|------|-------------|
| $61 | Network Medium | 1=LocalTalk, 2=EtherTalk |
| $62 | Boot OS | 1=GS/OS, 2=ProDOS 8 |
| $65 | Hierarchical Drag Delay | Ticks before menu "gives up" |
| $66 | Hierarchical Pop-up Delay | Ticks before submenu appears |
| $67-$68 | Ethernet Network Hint | 16-bit AppleTalk network number |
| $69 | Ethernet Node Hint | 8-bit AppleTalk node number |
| $80 | AppleTalk Node | LocalTalk node number |

### Cache Settings ($81)
**$81 - GS/OS Cache Size**: Disk cache allocation setting

### System Reserved ($84, $A1-$B6)
| Address | Description |
|---------|-------------|
| $84 | Device dispatcher config (mysterious, undocumented) |
| $A1-$B6 | Corrupted by "at least one strange application" |

### Checksum ($FC-$FF)
The last 4 bytes contain a checksum computed over all other bytes. If validation fails at boot, BRAM is reset to factory defaults and the initial setup screen appears.

## ROM 03 Address Remapping

ROM 03 reorganized the physical BRAM layout for compatibility. A remapping table translates logical byte numbers to physical addresses:

| Logical | Physical | Parameter |
|---------|----------|-----------|
| $52 | $32 | Disk Eject 1 |
| $53 | $33 | Disk Eject 2 |
| $54 | $38 | Reset RAM at next Reset |
| $55 | $3B | Delay To Start |
| $56 | $3C | Acceleration |
| $57 | $3D | Maximum Speed |
| $58 | $58 | New Slot 1 (no remapping) |

## Historical Context

- **Author**: Dave Lyons (Apple Computer, Inc.)
- **Created**: February 7, 1991
- **Modifications**:
  - February 22, 1992: Documented $5F bits 1 and 2
  - April 6, 1992: Allocated $63-$64 for EtherTalk
  - June 4, 1992: Allocated $65 for hierarchical menu delay
  - June 8, 1992: Allocated $66 for hierarchical pop-up delay
  - September 17, 1992: Added note on mysterious $84
  - October 21, 1992: Fixed $61, reserved bit 3 in $5F
  - February 12, 1993: Final documented update

## Cross-References

- **GSToolbox/Tool038/**: MiscTool (ReadBParam/WriteBParam implementation)
- **GSFirmware/**: BRAM access firmware, ROM 03 remapping table
- **A.U.G/ControlPanel/**: Control panels that modify BRAM settings
- **A.U.G/CloseView/**: CloseView accessibility feature
- **GS.OS/CacheManager/**: Uses $81 for cache size
- **GS.OS/OS/DeviceDispatcher/**: References mysterious $84

## Usage Notes

1. **Always Use ReadBParam/WriteBParam**: Direct manipulation of the $E1/02C0 buffer bypasses checksum updates, potentially corrupting BRAM on next power-off.

2. **Initialization Detection**: Check if bits 7-6 of $5F equal "10" binary to determine if System 6.0+ has initialized the byte. If not, initialize to defaults.

3. **Dead Battery Symptoms**: When the BRAM battery dies, the IIgs shows the initial setup screen at every power-on because the checksum fails.

4. **Third-Party Compatibility**: Some applications write to unexpected BRAM locations ($A1-$B6). Well-behaved software should only use documented locations.

5. **ROM Version Differences**: ROM 01 uses direct BRAM mapping; ROM 03 uses a remapping table. Always use the toolbox calls for compatibility.

## Technical Notes

- ReadBParam is MiscTool function $0C03
- WriteBParam is MiscTool function $0B03
- Standard documentation for locations $00-$51 is in Toolbox Reference Volume 1, page 14-12
- This document covers additional locations beyond the standard documentation
- AppleTalk network hints speed up initialization by remembering previous network numbers
