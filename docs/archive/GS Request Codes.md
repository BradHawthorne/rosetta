# GS Request Codes

## Overview

This document defines the globally-registered SendRequest request codes used for inter-process communication (IPC) on the Apple IIgs. SendRequest is part of the Tool Locator (Tool #1) and provides an event-driven messaging mechanism between applications, desk accessories, and system components.

## Document Purpose

SendRequest allows components to:
- Broadcast notifications to registered listeners
- Intercept and respond to system events
- Implement extensible plug-in architectures
- Communicate between applications and the Finder

This is the IIgs equivalent of Apple Events on the Macintosh.

## Document Format

Entries follow this pattern:
```
XXXX = requestName, description
```

Where:
- `XXXX` = Hexadecimal request code
- `requestName` = The constant name used in source code

## Code Numbering Convention

Request codes follow a semi-structured convention:
- **$00xx**: Miscellaneous system events
- **$01xx**: Reserved for Finder
- **$TTxx**: Tool set TT (high byte) sends related codes
- **$7Fxx**: Third-party allocation (A2PRO)
- **$8000+**: Private codes within named domains

Example: DeskStartUp (Tool #5, function $02) sends request code $0502.

## System Request Codes ($00xx)

| Code | Name | Description |
|------|------|-------------|
| $0001 | systemSaysBeep | Sent by SysBeep2 |
| $0002 | systemSaysUnknownDisk | HandleDiskInsert found unrecognized disk |
| $0003 | srqGoAway | System requests application to quit |
| $0004 | srqGetrSoundSample | Request to retrieve sound sample data |
| $0005 | srqSynchronize | Synchronization request |
| $0006 | srqPlayrSoundSample | Request to play a sound sample |
| $0008 | systemSaysNewDeskMsg | Desktop pattern/picture changed |
| $000C | systemSaysDoClipboard | Clipboard conversion needed (6.0.1) |
| $000D | systemSaysForceUndim | Force screen to un-dim (6.0.1) |
| $000E | systemSaysEjectingDev | Device being ejected |
| $0010 | srqOpenOrPrint | Open/print files (check MessageCenter $0011) |
| $0011 | srqQuit | Application quit request |

## Finder Request Codes ($01xx)

| Code | Name | Description |
|------|------|-------------|
| $0100 | finderSaysHello | Finder has launched |
| $0101 | finderSaysGoodbye | Finder is quitting |
| $0102 | finderSaysSelectionChanged | File selection changed |
| $0103 | finderSaysMItemSelected | Menu item selected in Finder |
| $0104 | finderSaysBeforeOpen | About to open selected item |
| $0105 | finderSaysOpenFailed | Failed to open file |
| $0106 | finderSaysBeforeCopy | Copy operation about to begin |
| $0107 | finderSaysIdle | Finder idle time |
| $0108 | finderSaysExtrasChosen | Extras menu item selected |
| $0109 | finderSaysBeforeRename | Rename operation about to begin |
| $010A | finderSaysKeyHit | Key pressed while Finder frontmost |

## Desk Manager Codes ($05xx)

| Code | Name | Description |
|------|------|-------------|
| $0502 | systemSaysDeskStartUp | Desk accessory environment initialized |
| $0503 | systemSaysDeskShutDown | Desk accessory environment shutting down |
| $051E | systemSaysFixedAppleMenu | Apple menu rebuilt |

## Menu Manager Codes ($0Fxx)

| Code | Name | Description |
|------|------|-------------|
| $0F01 | systemSaysMenuKey | Menu keyboard equivalent pressed |

## QDAux Codes ($12xx)

| Code | Name | Description |
|------|------|-------------|
| $1201 | systemSaysGetSysIcon | Request for custom system icon (6.0.1) |

## Third-Party Allocations

| Range | Allocation |
|-------|------------|
| $7F00-$7FFF | A2PRO (Tim Tobin / Lunatic Bruce E'Sex) |
| $8000+ | Private codes within named domains |

## Named Domains

Codes $8000+ are only meaningful within a specific named domain. Each request procedure registers with a unique Pascal-string name (e.g., "~MyApp~") and can define its own private codes in this range.

This provides unlimited extensibility without requiring global code coordination:
- Use AcceptRequests to register your named procedure
- Use SendRequest with the name and code $8000+ to send private messages

## Historical Context

- **Author**: Dave Lyons (Apple Computer, Inc.)
- **Created**: September 3, 1992 (from System 6.0 Interface files + 6.0.1)
- **Modifications**:
  - September 8, 1992: Added systemSaysDoClipboard
  - October 21, 1992: Added srqQuit and srqOpenOrPrint
  - March 30, 1995: Allocated $7F00-$7FFF for A2PRO

## Cross-References

- **GSToolbox/Tool001/**: Tool Locator (SendRequest, AcceptRequests implementation)
- **GSToolbox/Tool038/**: MiscTool (SysBeep2 sends $0001)
- **GSToolbox/Tool005/**: Desk Manager ($0502, $0503, $051E)
- **GSToolbox/Tool014/**: Window Manager ($0008)
- **GSToolbox/Tool015/**: Menu Manager ($0F01)
- **GSToolbox/Tool016/**: Scrap Manager ($000C in 6.0.1)
- **GSToolbox/Tool019/**: QDAux ($1201 in 6.0.1)
- **A.U.G/Finder/**: Finder ($01xx codes)
- **GS.OS/OS/**: GS/OS Message Center (srqOpenOrPrint data)

## Usage Notes

1. **Finder Extensions**: Register a request procedure to receive $01xx codes and add functionality to the Finder. Use finderSaysExtrasChosen ($0108) to add custom commands via the Extras menu.

2. **Sound Interception**: Handle systemSaysBeep ($0001) to play custom sounds or suppress the default beep.

3. **Clipboard Conversion**: In System 6.0.1, systemSaysDoClipboard ($000C) enables "lazy clipboard" conversion - convert your private data to standard scrap types on demand rather than at every cut/copy.

4. **Application Launch**: When the Finder launches your application with documents, check Message Center type $0011 for the file list (GS/OS string paths).

5. **Named Domains**: For private communication between your own components, use a named domain. Your unique name prevents collisions with other developers.

## Technical Notes

- SendRequest and AcceptRequests are Tool Locator (Tool #1) functions
- Request procedures can return "handled" to indicate they processed the request
- Multiple procedures can register for the same request code
- Codes $000D ("Force Undim") and $000E ("Ejecting") use ASCII mnemonics (CR, SO)
- Tool numbers can collide with request code high bytes as high as Tool #38 ($26)
- EasyMount 1.0 (Beagle Bros) uses systemSaysEjectingDev for volume tracking
