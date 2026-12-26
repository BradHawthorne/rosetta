# Scrap Manager Function Address Map

| Property | Value |
|----------|-------|
| Component | Scrap Manager Function Address Map |
| Tool Number | $16 |
| Address Range | $FC8000 - $FC87FF |
| Size | 2,048 bytes |
| Source Files | Apple IIGS ROM (bank $FC toolbox) |


Source: Apple IIGS ROM (bank $FC toolbox)
ROM: Apple IIGS ROM
Tool Number: $16

## Dispatch Entry

| Address | Label | Description |
|---------|-------|-------------|
| $E11600 | SCRAP_DISPATCH | Scrap Manager toolbox dispatch |

## Boot/Startup Functions ($FC9000-$FC91FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC9000 | ScrapBootInit | $0116 | Cold boot initialization |
| $FC9040 | InitScrapRecord | - | Initialize scrap record |
| $FC9080 | ScrapStartUp | $0216 | Initialize for application |
| $FC90C0 | ScrapShutDown | $0316 | Release resources |
| $FC9100 | ScrapVersion | $0416 | Return version |
| $FC9140 | ScrapReset | $0516 | Reset Scrap Manager |
| $FC9180 | ScrapStatus | $0616 | Return status |

## Scrap Modification ($FC9200-$FC95FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC9200 | ZeroScrap | $0916 | Clear the scrap |
| $FC9220 | FreeScrapData | - | Dispose scrap handle |
| $FC9260 | IncrementCount | - | Bump modification count |
| $FC92A0 | PutScrap | $0A16 | Add data to scrap |
| $FC92C0 | FindScrapType | - | Find existing type entry |
| $FC9300 | ReplaceEntry | - | Replace existing entry |
| $FC9340 | AppendEntry | - | Add new entry |
| $FC9380 | GrowScrapHandle | - | Expand scrap storage |
| $FC93C0 | WriteEntryHeader | - | Write type/size header |
| $FC9400 | CopyEntryData | - | Copy data to scrap |

## Scrap Access ($FC9600-$FC99FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC9600 | GetScrap | $0B16 | Get data from scrap |
| $FC9640 | LocateType | - | Find type in scrap |
| $FC9680 | AllocResultHandle | - | Allocate result handle |
| $FC96C0 | CopyToResult | - | Copy data to handle |
| $FC9700 | GetScrapSize | $0C16 | Get type size |
| $FC9740 | GetScrapCount | $0D16 | Get modification count |
| $FC9780 | GetScrapHandle | $0E16 | Get scrap handle |
| $FC97C0 | GetScrapState | $0F16 | Get scrap state |

## Type Enumeration ($FC9A00-$FC9BFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC9A00 | ScrapTypeCount | $1016 | Count types in scrap |
| $FC9A40 | WalkScrapEntries | - | Iterate all entries |
| $FC9A80 | GetIndScrapType | $1116 | Get type by index |
| $FC9AC0 | IndexToEntry | - | Find Nth entry |

## Disk Operations ($FC9C00-$FC9FFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC9C00 | LoadScrap | $1216 | Load scrap from disk |
| $FC9C40 | OpenScrapFile | - | Open clipboard file |
| $FC9C80 | ReadScrapData | - | Read scrap data |
| $FC9CC0 | UnloadScrap | $1316 | Unload scrap to disk |
| $FC9D00 | WriteScrapFile | - | Write scrap data |
| $FC9D40 | CloseScrapFile | - | Close clipboard file |

## Internal Helper Functions

### Find Type in Scrap

```asm
; LocateType: Find entry with given type
; Input: Stack - Type code (long)
; Output: Y = offset to entry (or -1 if not found)
;         A = entry size (if found)
LocateType      PROC
                LDA ScrapHandle
                ORA ScrapHandle+2
                BEQ @notFound       ; Empty scrap

                LDY #0              ; Start at beginning
@loop           CPY ScrapSize
                BCS @notFound       ; Past end

                ; Compare type
                LDA [ScrapPtr],Y
                CMP TypeCode
                BNE @next
                INY
                INY
                LDA [ScrapPtr],Y
                CMP TypeCode+2
                BNE @nextMinus
                ; Found it!
                INY
                INY
                LDA [ScrapPtr],Y    ; Get size
                CLC
                RTS

@nextMinus      DEY
                DEY
@next           ; Skip to next entry
                INY
                INY
                INY
                INY
                LDA [ScrapPtr],Y    ; Size
                CLC
                ADC #8              ; + header
                TYA
                CLC
                ADC ...             ; Add to offset
                TAY
                BRA @loop

@notFound       LDY #$FFFF
                SEC
                RTS
                ENDP
```

### Scrap Entry Iteration

```asm
; WalkScrapEntries: Call procedure for each entry
; Input: Callback procedure on stack
; Callback receives: Y = entry offset, A = type code low
WalkScrapEntries PROC
                LDY #0
@loop           CPY ScrapSize
                BCS @done

                ; Get type code
                LDA [ScrapPtr],Y
                PHA
                INY
                INY
                LDA [ScrapPtr],Y
                PHA
                INY
                INY

                ; Call callback
                PHY                 ; Save offset
                JSL [Callback]
                PLY

                ; Skip data
                LDA [ScrapPtr],Y    ; Size
                CLC
                ADC #4              ; + remaining header
                ; ... advance Y ...
                BRA @loop

@done           RTS
                ENDP
```

## Calling Convention

Standard toolbox calling convention:

**Example - Put text to scrap:**
```asm
        _ZeroScrap              ; Clear first
        BCS @Error

        PushLong #textType      ; 'TEXT'
        PushLong MyTextSize
        PushLong MyTextPtr
        LDX #$0A16              ; _PutScrap
        JSL $E10000
        BCS @Error
```

**Example - Get text from scrap:**
```asm
        PushLong #textType      ; 'TEXT'
        PushLong #0             ; Space for handle
        LDX #$0B16              ; _GetScrap
        JSL $E10000
        PullLong TextHandle
        BCS @NotFound

        ; Use TextHandle...

        PushLong TextHandle
        _DisposeHandle          ; Clean up
```