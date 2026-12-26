# Font Manager Function Address Map

| Property | Value |
|----------|-------|
| Component | Font Manager Function Address Map |
| Tool Number | $1B |
| Address Range | $FC8800 - $FCA7FF |
| Size | 8,192 bytes |


ROM: Apple IIGS ROM
Tool Number: $1B

## Dispatch Entry

| Address | Label | Description |
|---------|-------|-------------|
| $E11B00 | FONT_DISPATCH | Font Manager toolbox dispatch |

## Boot/Startup Functions ($FCA000-$FCA1FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCA000 | FMBootInit | $011B | Cold boot initialization |
| $FCA040 | InitFontCache | - | Initialize font cache |
| $FCA080 | LoadSystemFont | - | Load Chicago as system font |
| $FCA0C0 | FMStartUp | $021B | Initialize for application |
| $FCA100 | AllocFMGlobals | - | Allocate globals workspace |
| $FCA140 | FMShutDown | $031B | Release resources |
| $FCA180 | FreeFMGlobals | - | Free globals |
| $FCA1C0 | FMVersion | $041B | Return version |
| $FCA1E0 | FMReset | $051B | Reset Font Manager |
| $FCA200 | FMStatus | $061B | Return status |

## Font Loading ($FCA200-$FCA5FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCA200 | InstallFont | $091B | Install font resource |
| $FCA240 | LoadFontResource | - | Load FONT/NFNT resource |
| $FCA280 | AddToCache | - | Add to font cache |
| $FCA2C0 | SetFontFamily | $0A1B | Set current family |
| $FCA300 | FindFamilyFont | - | Find font for family |
| $FCA340 | GetFontFamily | $0B1B | Get current family |
| $FCA380 | SetFontSize | $0C1B | Set current size |
| $FCA3C0 | FindSizeFont | - | Find font at size |
| $FCA400 | GetFontSize | $0D1B | Get current size |
| $FCA440 | SetFontStyle | $0E1B | Set current style |
| $FCA480 | GetFontStyle | $0F1B | Get current style |
| $FCA4C0 | FixFontSize | $161B | Find nearest available |

## Font Metrics ($FCA600-$FCA9FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCA600 | GetFontInfo | $101B | Get font metrics |
| $FCA640 | FetchFontRecord | - | Get current font record |
| $FCA680 | CopyMetrics | - | Copy to FontInfo struct |
| $FCA6C0 | CharWidth | $111B | Get character width |
| $FCA700 | LookupWidth | - | Look up in width table |
| $FCA740 | StringWidth | $121B | Get string width |
| $FCA780 | AccumulateWidths | - | Sum character widths |
| $FCA7C0 | GetFMGlobals | - | Access FM globals |

## Font Enumeration ($FCAA00-$FCADFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCAA00 | CountFamilies | $131B | Count installed families |
| $FCAA40 | WalkFontResources | - | Iterate font resources |
| $FCAA80 | GetFamilyList | $141B | Get family ID list |
| $FCAAC0 | BuildFamilyList | - | Build list from resources |
| $FCAB00 | GetFamilyName | $151B | Get family name |
| $FCAB40 | LoadFamilyName | - | Load from FOND resource |

## System Font ($FCAE00-$FCAFFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FCAE00 | FMSetSysFont | $171B | Set system font |
| $FCAE40 | FMGetSysFont | $181B | Get system font |
| $FCAE80 | GetSysFontInfo | - | Get system font metrics |

## Font Cache Management

The Font Manager maintains a cache of recently used fonts:

```asm
; Cache entry structure
;   +$00: Family ID (word)
;   +$02: Size (word)
;   +$04: Style (word)
;   +$06: Font handle (long)
;   +$0A: Last used tick (long)
;   +$0E: Reserved (word)
; Entry size: 16 bytes

; AddToCache: Add font to cache
; Input: Font handle in A/X, family/size/style set
AddToCache      PROC
                ; Check if cache full
                LDA CacheCount
                CMP #cacheSize
                BCC @hasRoom

                ; Purge oldest entry
                JSR FindOldest
                JSR PurgeEntry

@hasRoom        ; Find empty slot
                JSR FindEmptySlot
                ; Fill entry
                STA (CachePtr),Y    ; Family
                INY
                INY
                LDA FMCurSize
                STA (CachePtr),Y    ; Size
                ; ... etc ...
                RTS
                ENDP
```

## Style Derivation

When a styled font isn't available, derive algorithmically:

```asm
; DeriveBold: Create bold by overdraw
; Input: Font bitmap in FontBits
DeriveBold      PROC
                ; For each row
                LDY #0
@row            LDA FontBits,Y
                ORA FontBits+1,Y    ; Shift and OR
                STA TempBits,Y
                INY
                INY
                CPY BitmapSize
                BCC @row
                ; Copy back
                ; ...
                RTS
                ENDP

; DeriveItalic: Create italic by shearing
DeriveItalic    PROC
                ; Calculate shear amount per row
                LDA Ascent
                LSR A
                STA ShearMax
                ; Shift top rows right, bottom left
                ; ...
                RTS
                ENDP
```

## Calling Convention

Standard toolbox calling convention:

**Example - Set font and get width:**
```asm
        ; Set Geneva 12pt bold
        PushWord #genevaFont    ; Family ID
        LDX #$0A1B              ; _SetFontFamily
        JSL $E10000

        PushWord #12            ; Size
        LDX #$0C1B              ; _SetFontSize
        JSL $E10000

        PushWord #boldStyle     ; Style
        LDX #$0E1B              ; _SetFontStyle
        JSL $E10000

        ; Get width of string
        PushLong #MyString      ; Pascal string
        PushWord #0             ; Space for result
        LDX #$121B              ; _StringWidth
        JSL $E10000
        PullWord StringPixelWidth
```
