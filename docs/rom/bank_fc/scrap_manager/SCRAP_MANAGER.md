# Scrap Manager - Bank $FC Technical Reference

| Property | Value |
|----------|-------|
| Component | Scrap Manager - Bank $FC Technical Reference |
| Tool Number | $16 |
| Address Range | $FC8000 - $FC87FF |
| Size | 2,048 bytes |
| ROM Versions | ROM 01/03/04 compatible |
| Source Files | `GSToolbox/Scrap/scrap.asm` |


Source: `GSToolbox/Scrap/scrap.asm`
ROM Address: $FC9000 - $FC9FFF (4KB)
Tool Number: $16
Version: ROM 01/03/04 compatible

## Overview

The Scrap Manager provides system-wide clipboard functionality, enabling cut, copy, and paste operations between applications and desk accessories.

**Key Capabilities:**
- Multi-format clipboard storage
- Type negotiation between applications
- Memory-efficient scrap handling
- Inter-application data transfer
- Private scrap support for dialogs

## Historical Context: The Clipboard Revolution (1984-1986)

### Before Clipboard: Retype Everything

Early personal computers had no way to transfer data between programs:

```
1983 (no clipboard):                 1986 (with clipboard):
┌────────────────────────┐          ┌────────────────────────┐
│ Word Processor         │          │ Word Processor         │
│ "Total: $1,234.56"     │          │ "Total: $1,234.56"     │
│                        │          │        Cmd+C (Copy)    │
└────────────────────────┘          └────────────────────────┘
         │                                    │
    Write it down                        Clipboard
    on paper                              holds it
         │                                    │
         ▼                                    ▼
┌────────────────────────┐          ┌────────────────────────┐
│ Database               │          │ Database               │
│ Sales: _______         │          │ Sales: $1,234.56       │
│ (retype manually)      │          │        Cmd+V (Paste)   │
└────────────────────────┘          └────────────────────────┘
```

### Multi-Format Scrap

The genius of the Mac/IIGS clipboard is multiple simultaneous formats:

```
User copies formatted text:
┌──────────────────────────────────────────────────────────┐
│                     System Scrap                          │
├──────────────────────────────────────────────────────────┤
│ 'TEXT' : "Hello World"                  (plain text)     │
│ 'styl' : font=Geneva, size=12, bold     (style info)     │
│ 'PICT' : rendered image of text         (picture)        │
└──────────────────────────────────────────────────────────┘

Paste into word processor → gets TEXT + styl (formatted)
Paste into terminal      → gets TEXT only (plain)
Paste into paint program → gets PICT (image)
```

## Scrap Structure

### Scrap Record

```
Offset  Size  Name         Description
------  ----  -----------  --------------------------------
$00     4     scrapSize    Total scrap data size
$04     4     scrapHandle  Handle to scrap data
$08     2     scrapCount   Modification count
$0A     2     scrapState   Scrap state flags
```

### Scrap Data Format

The scrap is stored as a sequence of type/data pairs:

```
┌────────────────────────────────────────────────┐
│ Entry 1                                        │
├────────┬───────────┬──────────────────────────┤
│ Type   │ Size      │ Data                     │
│ 'TEXT' │ 00000020  │ "Hello World..." (32 b)  │
├────────┴───────────┴──────────────────────────┤
│ Entry 2                                        │
├────────┬───────────┬──────────────────────────┤
│ Type   │ Size      │ Data                     │
│ 'PICT' │ 00001000  │ <picture data> (4KB)     │
└────────┴───────────┴──────────────────────────┘
```

## Common Scrap Types

| Type | Name | Description |
|------|------|-------------|
| 'TEXT' | Text | Plain text (Pascal or C string) |
| 'PICT' | Picture | QuickDraw picture |
| 'styl' | Style | TextEdit style information |
| 'FREF' | File Ref | File reference (pathname) |
| 'snd ' | Sound | Sampled sound data |
| 'moov' | Movie | QuickTime movie (later) |

## API Reference

### Initialization

#### ScrapBootInit ($0116) - ROM-only
Initialize Scrap Manager during cold boot.
**Never call from applications.**

#### ScrapStartUp ($0216)
Initialize Scrap Manager for application use.
```
Input:  None
Output: A = error code
```

#### ScrapShutDown ($0316)
Release Scrap Manager resources.
```
Input:  None
Output: A = error code
```

### Scrap Access

#### ZeroScrap ($0916)
Clear the scrap (before writing new data).
```
Input:  None
Output: A = error code
```

#### PutScrap ($0A16)
Add data to the scrap.
```
Input:  Stack - Scrap type (long, e.g., 'TEXT')
               Data size (long)
               Data pointer (long)
Output: A = error code
```

#### GetScrap ($0B16)
Get data from the scrap.
```
Input:  Stack - Scrap type (long)
               Space for handle (long)
Output: Stack - Handle to data (long, or 0 if not found)
        A = error code
```

#### GetScrapSize ($0C16)
Get size of specific scrap type.
```
Input:  Stack - Scrap type (long)
               Space for result (long)
Output: Stack - Size (long, or 0 if not found)
```

#### GetScrapCount ($0D16)
Get scrap modification count.
```
Input:  Stack - Space for result (word)
Output: Stack - Count (word)
```

### Scrap Information

#### GetScrapHandle ($0E16)
Get handle to entire scrap.
```
Input:  Stack - Space for result (long)
Output: Stack - Scrap handle (long)
```

#### GetScrapState ($0F16)
Get scrap state flags.
```
Input:  Stack - Space for result (word)
Output: Stack - State flags (word)
```

### Type Enumeration

#### ScrapTypeCount ($1016)
Get number of types in scrap.
```
Input:  Stack - Space for result (word)
Output: Stack - Count (word)
```

#### GetIndScrapType ($1116)
Get type by index.
```
Input:  Stack - Index (word, 1-based)
               Space for result (long)
Output: Stack - Type code (long)
```

## Application Clipboard Flow

### Copy Operation

```asm
; Application Copy command
CopySelection   PROC
                ; Clear old scrap
                _ZeroScrap
                BCS @error

                ; Put plain text
                PushLong #textType      ; 'TEXT'
                PushLong TextSize
                PushLong TextPtr
                _PutScrap
                BCS @error

                ; Also put styled version if applicable
                PushLong #stylType      ; 'styl'
                PushLong StyleSize
                PushLong StylePtr
                _PutScrap
                ; Ignore error (optional format)

                CLC
@error          RTS
                ENDP
```

### Paste Operation

```asm
; Application Paste command
PasteAtCursor   PROC
                ; Try to get styled text first
                PushLong #stylType
                PushLong #0             ; Space for handle
                _GetScrap
                PullLong StyleHandle
                BCS @tryPlain           ; No style, try plain

                ; Got style, also get text
                PushLong #textType
                PushLong #0
                _GetScrap
                PullLong TextHandle
                BCS @cleanup
                JSR PasteStyledText
                BRA @cleanup

@tryPlain       ; Get plain text only
                PushLong #textType
                PushLong #0
                _GetScrap
                PullLong TextHandle
                BCS @noText
                JSR PastePlainText

@cleanup        ; Dispose handles
                PushLong TextHandle
                _DisposeHandle
                PushLong StyleHandle
                _DisposeHandle
                CLC
                RTS

@noText         ; Beep - nothing to paste
                _SysBeep
                SEC
                RTS
                ENDP
```

## Desk Accessory Scrap Protocol

When switching between an application and a desk accessory:

```
Application Active                    DA Becoming Active
┌──────────────┐                     ┌──────────────┐
│ App Scrap    │──ScrapExport()───►  │ System Scrap │
│ (private)    │                     │ (shared)     │
└──────────────┘                     └──────────────┘

DA Active                             App Becoming Active
┌──────────────┐                     ┌──────────────┐
│ System Scrap │──ScrapImport()───►  │ App Scrap    │
│ (shared)     │                     │ (private)    │
└──────────────┘                     └──────────────┘
```

Applications may keep a private scrap and call `LoadScrap`/`UnloadScrap` to synchronize.

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $1601 | scrapNotFound | Requested type not in scrap |
| $1602 | scrapTooBig | Scrap data exceeds memory |
| $1603 | scrapEmpty | Scrap is empty |
| $1604 | scrapBadType | Invalid scrap type code |

## Historical Notes

The Scrap Manager design reflects 1980s memory constraints:

1. **Single System Scrap**: Only one clipboard shared by all apps
2. **Handle-Based**: Scrap data is relocatable for memory efficiency
3. **Type Negotiation**: Applications request preferred format first
4. **Lazy Loading**: GetScrap returns handle, not copy
5. **DA Protocol**: Special handling for desk accessories