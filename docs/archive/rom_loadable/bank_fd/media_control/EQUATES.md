# Media Control Equates (Tool #38/$26)

| Property | Value |
|----------|-------|
| Component | Media Control Equates (Tool #38/$26) |
| Tool Number | $26 (38) |
| ROM Versions | 1.0 |
| Source Files | `GSToolbox/MediaCtlTool/` |


Source: `GSToolbox/MediaCtlTool/`
Version: 1.0
Tool Number: $26 (38)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| MCToolNum | $26 | Tool set number (38) |
| MCVersion | $0100 | Version 1.0 |
| MaxChannelNo | 8 | Maximum channels |
| DriverID | $3883 | Driver identifier |
| DriverFileType | $BB | Driver file type |
| DriverAuxType | $0400 | Driver aux type |

## System Vectors

| Address | Name | Description |
|---------|------|-------------|
| $E10064 | IncBusyFlg | Increment busy |
| $E10068 | DecBusyFlg | Decrement busy |

## Driver Entry Point Offsets

| Offset | Name | Description |
|--------|------|-------------|
| 0 | omcGetName | Get driver name |
| 4 | omcDStartUp | Driver startup |
| 8 | omcDShutDown | Driver shutdown |
| 12 | omcGetFeatures | Get capabilities |
| 16 | omcPlay | Play |
| 20 | omcPause | Pause |
| 24 | omcSendRawData | Send raw data |
| 28 | omcGetStatus | Get status |
| 32 | omcControl | Control command |
| 36 | omcScan | Scan |
| 40 | omcGetSpeeds | Get speeds |
| 44 | omcSpeed | Set speed |
| 48 | omcStopAt | Set stop position |
| 52 | omcJogN | Jog frames |
| 56 | omcSearchTo | Search to position |
| 60 | omcSearchDone | Search complete? |
| 64 | omcSearchWait | Wait for search |
| 68 | omcGetPosition | Get position |
| 72 | omcSetAudio | Set audio |
| 76 | omcGetTimes | Get times |
| 80 | omcGetDiscTOC | Get TOC |
| 84 | omcGetDiscID | Get disc ID |
| 88 | omcGetNoTracks | Get track count |
| 92 | omcRecord | Record |
| 96 | omcStop | Stop |
| 100 | omcWaitRawData | Wait for data |
| 104 | omcSetVolume | Set volume |

## Direct Page Layout

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | Temp1 | 4 | Temporary pointer |
| $04 | Temp2 | 4 | Temporary pointer |
| $08 | DP0-DP6 | var | Working storage |

## Error Codes ($26xx)

| Value | Name | Description |
|-------|------|-------------|
| $2601 | UnImp | Unimplemented |
| $2602 | BadSpeed | Invalid speed |
| $2603 | BadUnitType | Invalid unit |
| $2604 | TimeOutErr | Device timeout |
| $2605 | NotLoaded | Driver not loaded |
| $2606 | BadAudio | Invalid audio value |
| $2607 | DevRtnError | Device error |
| $2608 | UnRecStatus | Unrecognized status |
| $2609 | BadSelector | Invalid selector |
| $260A | FunnyData | Bad data |
| $260B | InvalidPort | Invalid port |
| $260C | OnlyOnce | Single scan |
| $260D | NoResMgr | Resource Mgr inactive |
| $260E | ItemNotThere | Item not found |
| $260F | WasShutdown | Already shutdown |
| $2610 | WasStarted | Already started |
| $2611 | BadChannel | Invalid channel |
| $2612 | InvalidParam | Invalid parameter |
| $2613 | CallNotSupported | Not supported |

## File System Errors (Passed Through)

| Value | Name | Description |
|-------|------|-------------|
| $002B | WriteProtected | Write protected |
| $0043 | InvalidRefNum | Invalid ref |
| $0045 | VolumeNotFound | Volume not found |
| $0046 | FileNotFound | File not found |
| $004E | FileLocked | File locked |

## References

- GSToolbox/MediaCtlTool/
- Apple IIGS Toolbox Reference Volume 3