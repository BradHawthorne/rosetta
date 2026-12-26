# Region Detection System

This document explains romiigs's region classification system, which identifies and categorizes every byte in a ROM as code, data, strings, tables, or other types.

## Overview

The region detection system provides:
- Automatic detection of code vs. data regions
- Multiple detection sources with priority ordering
- Support for manual overrides
- Integration with disassembly and hex view

## Architecture

### Region Detection Flow

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                            ROM File Loaded                                   │
│                               (raw bytes)                                    │
└─────────────────────────────────────────────────────────────────────────────┘
                                    │
                                    ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│                         Detection Pipeline                                   │
│                                                                              │
│  ┌─────────────────────────────────────────────────────────────────────┐    │
│  │ Stage 1: Load User Overrides (Priority 60 - Highest)                │    │
│  │ Source: ~/.romiigs/regions/{checksum}.json                     │    │
│  │ • User-marked CODE regions                                          │    │
│  │ • User-marked DATA regions                                          │    │
│  │ • Manual labels and structure definitions                           │    │
│  └──────────────────────────────────┬──────────────────────────────────┘    │
│                                     ▼                                        │
│  ┌─────────────────────────────────────────────────────────────────────┐    │
│  │ Stage 2: Load Listing File (Priority 50)                            │    │
│  │ Source: .lst/.listing files                                         │    │
│  │ • Symbols and labels from original source                           │    │
│  │ • Code/data classification from assembler                           │    │
│  │ • Comments and annotations                                          │    │
│  └──────────────────────────────────┬──────────────────────────────────┘    │
│                                     ▼                                        │
│  ┌─────────────────────────────────────────────────────────────────────┐    │
│  │ Stage 3: Load AI Annotations (Priority 45)                          │    │
│  │ Source: ~/.romiigs/ai_annotations/{checksum}.json              │    │
│  │ • AI-generated region classifications                               │    │
│  │ • Only CODE regions (AI focuses on instructions)                    │    │
│  └──────────────────────────────────┬──────────────────────────────────┘    │
│                                     ▼                                        │
│  ┌─────────────────────────────────────────────────────────────────────┐    │
│  │ Stage 4: Load JSON Definitions (Priority 40)                        │    │
│  │ Source: resources/rom_definitions/*.json                            │    │
│  │ • Component boundaries (Tool Locator, Memory Manager, etc.)         │    │
│  │ • Known entry points and data structures                            │    │
│  │ • Predefined labels and constants                                   │    │
│  └──────────────────────────────────┬──────────────────────────────────┘    │
│                                     ▼                                        │
│  ┌─────────────────────────────────────────────────────────────────────┐    │
│  │ Stage 5: Load Annotation Files (Priority 30)                        │    │
│  │ Source: resources/annotations/*.json, user annotations              │    │
│  │ • Symbol tables                                                     │    │
│  │ • Cross-reference data                                              │    │
│  │ • Comment databases                                                 │    │
│  └──────────────────────────────────┬──────────────────────────────────┘    │
│                                     ▼                                        │
│  ┌─────────────────────────────────────────────────────────────────────┐    │
│  │ Stage 6: Run Plugins (Priority 20)                                  │    │
│  │ Source: Built-in and user plugins                                   │    │
│  │ • Signature scanner (find known patterns)                           │    │
│  │ • String finder (locate ASCII/Pascal strings)                       │    │
│  │ • Region detector (heuristic code/data detection)                   │    │
│  └──────────────────────────────────┬──────────────────────────────────┘    │
│                                     ▼                                        │
│  ┌─────────────────────────────────────────────────────────────────────┐    │
│  │ Stage 7: Auto-Detection Heuristics (Priority 10 - Lowest)           │    │
│  │ Source: Pattern analysis of ROM data                                │    │
│  │ • Opcode validation (check for valid 65816 instructions)            │    │
│  │ • Flow analysis (trace from known entry points)                     │    │
│  │ • Fill detection ($00, $FF regions)                                 │    │
│  │ • String detection (printable ASCII sequences)                      │    │
│  │ • Vector analysis (reset, IRQ, etc.)                                │    │
│  └──────────────────────────────────┬──────────────────────────────────┘    │
│                                     │                                        │
└─────────────────────────────────────┼────────────────────────────────────────┘
                                      │
                                      ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│                              RegionMap                                       │
│                     (Final merged classification)                            │
│                                                                              │
│  ┌─────────────────────────────────────────────────────────────────────┐    │
│  │                      Priority Resolution                             │    │
│  │                                                                      │    │
│  │  When regions overlap, higher priority wins:                        │    │
│  │                                                                      │    │
│  │  USER_OVERRIDE (60)  ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓  │    │
│  │  LISTING_FILE (50)   ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓░░░░░░░░  │    │
│  │  AI_ANNOTATION (45)  ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓░░░░░░░░░░░░░░  │    │
│  │  JSON_DEFINITION(40) ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓░░░░░░░░░░░░░░░░░░░░  │    │
│  │  ANNOTATION (30)     ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓░░░░░░░░░░░░░░░░░░░░░░░░░░  │    │
│  │  PLUGIN (20)         ▓▓▓▓▓▓▓▓▓▓░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░  │    │
│  │  AUTO_DETECTED (10)  ▓▓▓▓▓░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░  │    │
│  │                                                                      │    │
│  └─────────────────────────────────────────────────────────────────────┘    │
│                                                                              │
└─────────────────────────────────────────────────────────────────────────────┘
                                      │
                                      ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│                          UI Consumption                                      │
│                                                                              │
│  ┌─────────────────┐  ┌─────────────────┐  ┌─────────────────────────┐      │
│  │ Disassembly     │  │ Hex View        │  │ Region Panel            │      │
│  │                 │  │                 │  │                         │      │
│  │ CODE regions    │  │ Color-coded     │  │ List all regions        │      │
│  │ → disassemble   │  │ by region type  │  │ with type, size,        │      │
│  │                 │  │                 │  │ source, label           │      │
│  │ DATA regions    │  │ Blue = CODE     │  │                         │      │
│  │ → show as       │  │ Green = DATA    │  │ Click to navigate       │      │
│  │   DC.B/DC.W     │  │ Yellow = STRING │  │                         │      │
│  │                 │  │ Gray = FILL     │  │                         │      │
│  └─────────────────┘  └─────────────────┘  └─────────────────────────┘      │
│                                                                              │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Region Types

```
RegionType              Color       Description
───────────────────────────────────────────────────────────────────────
CODE                    Blue        65816 executable instructions
DATA_BYTE               Green       Byte array (DC.B)
DATA_WORD               Cyan        Word array (DC.W)
DATA_LONG               Cyan        Long array (DC.L, 24-bit)
DATA_DWORD              Cyan        Double word array (32-bit)
STRING_ASCII            Yellow      7-bit ASCII text
STRING_HIGH             Yellow      High-bit ASCII (Apple format)
STRING_PASCAL           Yellow      Length-prefixed string
STRING_C                Yellow      Null-terminated string
TABLE_JUMP              Orange      Jump table (JMP/JSR targets)
TABLE_DISPATCH          Orange      Tool dispatch table
TABLE_DATA              Orange      Generic data table
POINTER                 Purple      Single pointer
POINTER_TABLE           Purple      Array of pointers
STRUCTURE               Magenta     Structured data (known layout)
FILL                    Gray        Fill bytes ($00 or $FF)
HEADER                  White       ROM header/metadata
VECTOR                  Red         CPU vectors (reset, IRQ, etc.)
UNKNOWN                 Dark Gray   Unclassified
```

## Auto-Detection Heuristics

### Code Detection

```
┌────────────────────────────────────────────────────────────────────┐
│                    Code Detection Algorithm                         │
│                                                                     │
│  For each potential code address:                                  │
│                                                                     │
│  1. Check if byte is valid 65816 opcode                            │
│     ├── Valid: Continue to step 2                                  │
│     └── Invalid: Mark as DATA                                      │
│                                                                     │
│  2. Decode instruction length (1-4 bytes)                          │
│     └── Depends on M/X flags and addressing mode                   │
│                                                                     │
│  3. Score instruction based on:                                    │
│     ├── Common opcodes (LDA, STA, JSR) → +2 points                │
│     ├── Rare opcodes (WDM, STP) → -1 point                        │
│     ├── Valid operand range → +1 point                            │
│     └── Branches to valid code → +3 points                        │
│                                                                     │
│  4. If score > threshold for 8+ consecutive instructions:          │
│     └── Mark region as CODE                                        │
│                                                                     │
│  5. Trace branches/jumps to discover more code                     │
│                                                                     │
└────────────────────────────────────────────────────────────────────┘
```

### String Detection

```
┌────────────────────────────────────────────────────────────────────┐
│                    String Detection Algorithm                       │
│                                                                     │
│  For each potential string start:                                  │
│                                                                     │
│  1. Check for printable ASCII sequence (4+ bytes)                  │
│     ├── Range $20-$7E: Standard ASCII                              │
│     └── Range $A0-$FE: High-bit ASCII                              │
│                                                                     │
│  2. Detect string type:                                            │
│     ├── Byte 0 = length, bytes 1-N printable → PASCAL             │
│     ├── Ends with $00 → C_STRING                                   │
│     ├── All high-bit set → HIGH_ASCII                             │
│     └── Otherwise → ASCII                                          │
│                                                                     │
│  3. Validate context:                                              │
│     ├── Followed by another string? → String table                │
│     ├── Referenced by code? → Confirmed string                    │
│     └── In known data section? → Likely string                    │
│                                                                     │
└────────────────────────────────────────────────────────────────────┘
```

### Fill Detection

```
┌────────────────────────────────────────────────────────────────────┐
│                    Fill Detection Algorithm                         │
│                                                                     │
│  1. Scan for runs of identical bytes                               │
│     ├── $00 runs ≥ 16 bytes → FILL (erased/empty)                 │
│     └── $FF runs ≥ 16 bytes → FILL (EPROM unprogrammed)           │
│                                                                     │
│  2. Check for alignment fill:                                      │
│     └── Fill to $xx00 boundary → Likely padding                   │
│                                                                     │
│  3. Avoid false positives:                                         │
│     ├── Inside known data structure → Not fill                    │
│     └── Part of larger repeating pattern → Not fill               │
│                                                                     │
└────────────────────────────────────────────────────────────────────┘
```

## Using Region Classification

### In Disassembly View

- **CODE regions**: Disassembled as 65816 instructions with automatic comments:
  - I/O register names for $C000-$C0FF accesses (color: tan)
  - Toolbox call decoding for LDX/JSL $E10000 patterns (color: purple)
  - GS/OS and ProDOS 16 call identification (color: coral)
  - Processor mode descriptions for REP/SEP (color: teal)
  - Common idiom annotations (color: olive)
  - Branch direction context - loops vs skips (color: light blue)
- **DATA regions**: Shown as `DC.B`, `DC.W`, `DC.L` directives
- **STRING regions**: Shown as `DC.B "text"` with proper escaping
- **POINTER regions**: Shown as `DC.L $address` with label if known
- **UNKNOWN regions**: Shown as hex bytes with warning color

Auto-comments are color-coded by source type and never override user or listing file comments.

### In Hex View

- Bytes are color-coded by region type
- Tooltip shows region type, source, and label
- Click to select entire region

### Manually Marking Regions

1. Select address range in disassembly or hex view
2. Right-click → "Mark as..."
3. Choose region type from submenu
4. Region is saved with USER_OVERRIDE priority

### Exporting Regions

```
File → Export → Region Map (.json)
```

Creates a JSON file with all regions:

```json
{
  "rom_checksum": "d230e0df...",
  "regions": [
    {
      "start": "0xFC0000",
      "end": "0xFC1000",
      "type": "CODE",
      "source": "JSON_DEFINITION",
      "label": "ToolLocator"
    }
  ]
}
```

## Performance Considerations

- **Large ROMs**: Detection runs incrementally, not all at once
- **Caching**: Results cached in memory and on disk
- **Lazy evaluation**: Detailed analysis only for visible regions
- **Priority ordering**: Higher-priority sources checked first to avoid wasted work

## See Also

- [Plugin Developer Guide](../../guides/PLUGIN_DEVELOPER_GUIDE.md) - Creating custom detectors
- [AI Setup Guide](../../guides/AI_SETUP_GUIDE.md) - AI-assisted region classification
- [Troubleshooting](../../guides/TROUBLESHOOTING.md) - Common region detection issues
