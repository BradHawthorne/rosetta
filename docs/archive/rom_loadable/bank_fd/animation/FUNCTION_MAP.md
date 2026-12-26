# Animation Function Map (Tool #37/$25)

| Property | Value |
|----------|-------|
| Component | Animation Function Map (Tool #37/$25) |
| Tool Number | $25 (37) |
| ROM Versions | 1.0 |
| Source Files | `GSToolbox/Animation/` |


Source: `GSToolbox/Animation/`
Tool Number: $25 (37)
Version: 1.0

## Animation Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0125 | AnimBootInit | Boot initialization |
| 2 | $0225 | AnimStartUp | Initialize animation |
| 3 | $0325 | AnimShutDown | Release resources |
| 4 | $0425 | AnimVersion | Get version |
| 5 | $0525 | AnimStatus | Check if active |
| 6 | $0625 | AnimReset | Reset |
| 7 | $0725 | (spare) | Not implemented |
| 8 | $0825 | (spare) | Not implemented |

### Character Management

| Call Number | Label | Description |
|-------------|-------|-------------|
| $0925 | CreateChar | Create new character |
| $0A25 | DestroyChar | Remove character |
| $0B25 | DrawChar | Draw character |
| $0C25 | MoveChar | Update position |
| $0D25 | SetCharPhase | Set animation phase |
| $0E25 | SetCharDir | Set direction |
| $0F25 | GetCharPos | Get position |

### Animation Control

| Call Number | Label | Description |
|-------------|-------|-------------|
| $1025 | StartAnim | Start animation |
| $1125 | StopAnim | Stop animation |
| $1225 | PauseAnim | Pause animation |
| $1325 | ResumeAnim | Resume animation |
| $1425 | AnimateAll | Animate all chars |

### Collision

| Call Number | Label | Description |
|-------------|-------|-------------|
| $1525 | CheckCollision | Check collision |
| $1625 | GetCollisionInfo | Get collision data |
| $1725 | SetCollisionMask | Set collision mask |

### Sector Management

| Call Number | Label | Description |
|-------------|-------|-------------|
| $1825 | LoadSector | Load sector data |
| $1925 | DrawSector | Draw sector |
| $1A25 | ScrollSector | Scroll display |
| $1B25 | GetSectorInfo | Get sector info |

### Monster Management

| Call Number | Label | Description |
|-------------|-------|-------------|
| $1C25 | CreateMonster | Create monster |
| $1D25 | DestroyMonster | Remove monster |
| $1E25 | UpdateMonsters | Update all monsters |
| $1F25 | HitMonster | Apply damage |

### Script Execution

| Call Number | Label | Description |
|-------------|-------|-------------|
| $2025 | RunScript | Execute script |
| $2125 | StopScript | Stop script |
| $2225 | SetVariable | Set script var |
| $2325 | GetVariable | Get script var |

## Notes

1. **Game-oriented** tool set for action games.

2. **8-way direction** system.

3. **Tile-based** sector/background system.

4. **Scripting** for complex animation sequences.

5. **Monster AI** with homing and projectiles.

6. **Collision** detection per-frame.

7. **Scrolling** background support.

8. **Authors**: Mensch and Williamson.

## References

- GSToolbox/Animation/
- Apple IIGS Toolbox Reference Volume 3