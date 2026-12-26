# Animation Equates (Tool #37/$25)

| Property | Value |
|----------|-------|
| Component | Animation Equates (Tool #37/$25) |
| Tool Number | $25 (37) |
| ROM Versions | 1.0 |
| Source Files | `GSToolbox/Animation/` |


Source: `GSToolbox/Animation/`
Version: 1.0
Tool Number: $25 (37)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| AnimToolNum | $25 | Tool set number (37) |
| SizeOfAnimRec | $40 | Animation record size |
| SectSize | 256 | Sector data size |
| MonsSize | $80 | Monster record size |

## Character Animation Record ($40 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | CXPosOff | 2 | X position |
| $02 | CYPosOff | 2 | Y position |
| $04 | CCurPOff | 2 | Current phase |
| $06 | CMinPOff | 2 | Minimum phase |
| $08 | CMaxPOff | 2 | Maximum phase |
| $0A | CDXOff | 2 | Delta X (velocity) |
| $0C | CDYOff | 2 | Delta Y (velocity) |
| $0E | CIterOff | 2 | Iteration counter |
| $10 | cColFlags | 2 | Collision flags |
| $12 | CXCenter | 2 | X center point |
| $14 | CYCenter | 2 | Y center point |
| $16 | CHeightOff | 2 | Character height |
| $18 | CWidthOff | 2 | Character width |
| $1A | CFTabOff | 4 | Frame table pointer |
| $1E | CMTabOff | 4 | Mask table pointer |
| $22 | CharTSize | 2 | Character table size |
| $22 | CNorthPhase | 4 | North animation range |
| $26 | CEastPhase | 4 | East animation range |
| $2A | CSouthPhase | 4 | South animation range |
| $2E | CWestPhase | 4 | West animation range |
| $32 | CShootPhase | 8 | Shooting phases |
| $38 | CDirOff | 2 | Current direction |
| $3A | CSpeedOff | 2 | Movement speed |
| $3C | CCoLInfo | 4 | Collision info |

## Collision Flags

| Value | Name | Description |
|-------|------|-------------|
| $8000 | StageCollide | Hit stage/background |
| $4000 | ActorCollide | Hit another actor |

## Direction Constants

| Value | Name | Description |
|-------|------|-------------|
| 1 | DIRNorth | North |
| 2 | DIRNorthEast | Northeast |
| 3 | DIREast | East |
| 4 | DIRSouthEast | Southeast |
| 5 | DIRSouth | South |
| 6 | DIRSouthWest | Southwest |
| 7 | DIRWest | West |
| 8 | DIRNorthWest | Northwest |
| 9 | DIRFade | Fading out |

## Movement Types

| Value | Name | Description |
|-------|------|-------------|
| 0 | Walking | Ground movement |
| 1 | Flying | Air movement |
| 2 | Swimming | Water movement |

## Sector Structure (256 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | SectTerrain | 100 | 10x10 terrain data |
| $64 | SectMonLevel | 2 | Monster difficulty |
| $66 | SectMonType | 2 | Monster type |
| $68 | SectNumMons | 2 | Monster count |
| $6A | SectLastExit | 4 | Last exit used |
| $6E | SectDelay | 4 | Sector delay |
| $72 | SectDestN | 2 | North destination |
| $74 | SectDestS | 2 | South destination |
| $76 | SectDestW | 2 | West destination |
| $78 | SectDestE | 2 | East destination |
| $7A | SectDestX | 2 | Extra destination |
| $7C | SectType | 2 | Sector type |
| $7E | SectAltData | 176 | Alternate data |
| $FE | SectColor | 2 | Color scheme |

## Monster Record ($80 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | MonsName | 80 | Name (Pascal string) |
| $50 | MonsType | 2 | Type code |
| $52 | MonsTreasChance | 2 | Treasure chance |
| $54 | MonsTreasType | 2 | Treasure type |
| $5C | MonsLevel | 2 | Level |
| $5E | MonsMoveMeth | 2 | Movement method |
| $60 | MonsHoming | 2 | Homing behavior |
| $62 | MonsProjectile | 2 | Projectile type |
| $64 | MonsHitPoint | 2 | Hit points |
| $66 | MonsContactDam | 2 | Contact damage |
| $68 | MonsShotDamage | 2 | Shot damage |
| $6A | MonsSpeed | 2 | Speed |
| $6C | MonsFlags | 2 | Flags |

## Script Commands

| Value | Name | Description |
|-------|------|-------------|
| 0 | ScriptEnd | End of script |
| 1 | GotoItem | Jump to item |
| 2 | MoveRel | Move relative |
| 3 | MoveAbs | Move absolute |
| 4 | SetVariable | Set variable |
| 5 | IncVariable | Increment |
| 6 | DecVariable | Decrement |
| 7 | IfVariable | Conditional |
| 8 | KillChar | Remove character |

## File Types

| Value | Name | Description |
|-------|------|-------------|
| 0 | FTMap | Map data |
| 1 | FTPallet | Palette |
| 2 | FTColor | Color table |
| 3 | FTMonster | Monster definition |
| 4 | FTBitMap | Bitmap |
| 5 | FTSound | Sound data |

## Error Codes ($25xx)

| Value | Name | Description |
|-------|------|-------------|
| $2500 | ToolCallHighNum | Call too high |
| $2501 | NotSupportedCall | Not implemented |
| $2502 | AlreadyStarted | Already init |
| $2503 | BadParm | Bad parameter |
| $2504 | ToolNotStarted | Not started |
| $2505 | ToolExplosion | DP link error |
| $2506 | ToolNeeded | Required tool missing |
| $2510 | TockListOverflow | Too many tasks |

## References

- GSToolbox/Animation/
- Apple IIGS Toolbox Reference Volume 3