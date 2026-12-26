# ACE Equates (Tool #29/$1D)

| Property | Value |
|----------|-------|
| Component | ACE Equates (Tool #29/$1D) |
| Tool Number | $1D (29) |
| ROM Versions | 1.3 |
| Source Files | `GSToolbox/ACE/` |


Source: `GSToolbox/ACE/`
Version: 1.3
Tool Number: $1D (29)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| ACEToolNum | $1D | Tool set number (29) |
| VersionNumber | $0103 | Version 1.3 |
| DPASize | 256 | Direct page size required |
| BlockSize | 512 | Standard block size |

## Compression Methods

| Value | Name | Description |
|-------|------|-------------|
| 1 | Method1 | 4-bit encoding (1:2 ratio) |
| 2 | Method2 | 3-bit encoding (1:2.67 ratio) |

## Compression Ratios

| Method | Input | Output | Ratio |
|--------|-------|--------|-------|
| 4-bit | 512 bytes | 256 bytes | 50% |
| 3-bit | 512 bytes | 192 bytes | 37.5% |

## Direct Page Layout

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | ExpIPoint | 2 | Expansion index point |
| $02 | ExpMAEDA | 2 | Expansion MAEDA |
| $04-0F | (reserved) | 12 | Reserved for saxel |
| $10 | OldDP | 2 | Caller's DP |
| $12 | DPToolNum | 2 | Tool number |
| $14 | OldBank | 2 | Caller's DBR |
| $16 | ErrSP | 2 | Error stack pointer |
| $18 | ErrCode | 2 | Error code |
| $1A | IQUNWPtr | 4 | IQUNW table pointer |
| $1E | IPShiftPtr | 4 | IP shift pointer |
| $22 | SrcPtr | 4 | Source data pointer |
| $26 | DestPtr | 4 | Destination pointer |
| $2A | NumBits | 2 | Bits per sample (3/4) |
| $2C | NumBlks | 2 | Number of blocks |
| $2E | CompIPoint | 2 | Compression index |
| $30 | CompMAEDA | 2 | Compression MAEDA |
| $80+ | LocalArea | var | Call-local workspace |

## State Record (saxelsize = 16 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | ExpIPoint | 2 | Expansion index point |
| $02 | ExpMAEDA | 2 | Expansion MAEDA |
| $04 | (reserved) | 12 | Reserved |

## IQUNW Table (Step Sizes)

```
Index Quantization UnNormalized Weights:
  43 entries from 0 to 264:
  3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 15, 16, 18,
  20, 22, 24, 26, 29, 32, 35, 39, 43, 47, 52, 57,
  63, 69, 76, 84, 92, 102, 112, 123, 135, 149, 164,
  180, 198, 218, 240, 264
```

## Index Shift Values

| Encoding | Shift Pattern |
|----------|---------------|
| 3-bit | -1, -1, +2, +5 |
| 4-bit | -1, -1, -1, -1, +2, +4, +6, +8 |

## Initial State Values

| Name | Value | Description |
|------|-------|-------------|
| CompIPoint | 1 | Initial compression index |
| ExpIPoint | 0 | Initial expansion index |
| MAEDA | $80 | Zero crossing level |

## Error Codes ($1Dxx)

| Value | Name | Description |
|-------|------|-------------|
| $1D00 | ACENoError | No error |
| $1D01 | ACEIsActive | Already started |
| $1D02 | ACEBadDP | Bad direct page |
| $1D03 | ACENotActive | Not started |
| $1D04 | ACENoSuchParam | Invalid parameter |
| $1D05 | ACEBadMethod | Invalid method (not 1/2) |
| $1D06 | ACEBadSrc | Bad source handle |
| $1D07 | ACEBadDest | Bad destination handle |
| $1D08 | ACEDataOverlap | Source/dest overlap |
| $1DFF | ACENotImplemented | Not implemented |

## References

- GSToolbox/ACE/
- Apple IIGS Toolbox Reference Volume 3