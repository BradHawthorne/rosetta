# Rosetta Standard Library Examples

**Last reviewed:** July 14, 2026

This directory contains example programs demonstrating how to use the Rosetta Standard Library macros.

## Examples

### minimal_app.s
A minimal Apple IIgs desktop application demonstrating:
- Tool startup sequence
- Window creation
- Event loop with TaskMaster
- Menu handling
- Clean shutdown

**Key stdlib modules used:**
- `app/app.macros.asm` - Application helpers, event constants
- `toolbox/toollocator.macros.asm` - Tool loading

### util_demo.s
Demonstrates utility macros for common 65816 operations:
- Register manipulation (`_PushAll`, `_PullAll`)
- 32-bit long operations (`_LoadLong`, `_StoreLong`, `_MoveLong`)
- Stack frame setup for subroutines (`_EnterProc`, `_LeaveProc`)
- CPU mode switching (`_Native16`, `_Acc8`, `_Index16`)
- Loop constructs (`_ForX`, `_RepeatX`)
- Memory operations (`_ZeroMem`, `_FillMem`, `_CopyMem`)
- Bit manipulation (`_SetBit`, `_ClearBit`, `_TestBit`)

### math_string_demo.s
Demonstrates math and string macros:

**Math operations:**
- Basic: `_Negate16`, `_Abs16`, `_Min16`, `_Max16`
- Arithmetic: `_Inc16`, `_Dec16`, `_Add16Mem`, `_Sub16Mem`
- Multiply/Divide: `_Mul16x8`, `_Div16`, power-of-2 optimized
- Range: `_Clamp16`, `_Swap16`, `_SignExtend8to16`

**String operations:**
- Length: `_StrLen`, `_PStrLen`
- Copy/Concat: `_StrCpy`, `_StrCat`
- Compare/Search: `_StrCmp`, `_StrChr`
- Character: `_IsDigit`, `_IsAlpha`, `_ToUpper`, `_ToLower`
- Hex: `_HexToNibble`, `_NibbleToHex`

### hardware_demo.s
Direct hardware access for games and demos:
- Keyboard input (`_WaitKey`, `_ReadKey`)
- Speaker (`_Click`, `_Beep`)
- Video modes (`_TextMode`, `_GrMode`, `_HGRMode`, `_SHRMode`)
- Speed control (`_FastMode`, `_SlowMode`)
- Shadow RAM control
- Super hi-res (`_SetSCB`, `_SetPalette`, `_ClearSHR`)
- VBL sync (`_VBLWait`)
- Game controllers (`_ReadButton0`, `_ReadPaddle`)
- Interrupt handling (`_EnableVBL`, `_IRQProlog`, `_IRQEpilog`)

### game_demo.s
A bouncing ball demo showing game development patterns:
- Fixed-point math for smooth movement (`_MakeFixed`, `_FixedAdd`, `_FixedToInt`)
- Random number generation (`_RandSeedFromTick`, `_Rand16XOR`, `_RandBit`)
- Direct SHR graphics (`_SHRMode`, `_SetPalette`, `_ClearSHR`)
- VBL synchronization for smooth animation
- Keyboard input for exit

### sprite_demo.s
Sprite and tile-based game development:
- Sprite structures and initialization (`_SpriteInit`, `_SpriteSetPos`)
- Sprite animation (`_SpriteAnimate`, `_SpriteSetAnim`)
- Collision detection (`_BoxCollide`)
- Tile map setup (`_TileMapInit`)
- Scrolling (`_TileMapScroll`)

### shooter_demo.s
A simple space shooter exercising the higher-level game systems:
- State machine for game flow (title / play / game over)
- Enhanced input with edge detection and deadzones
- Particle effects for explosions
- Timers for fire cooldowns and enemy spawning
- Bullet and enemy collision detection
- Score and lives tracking

## Building the Examples

From the examples directory:

```bash
# Build an example
asmiigs minimal_app.s -o minimal_app.omf -I ../ -l minimal_app.lst

# Or from project root
asmiigs stdlib/examples/util_demo.s -o util_demo.omf -I stdlib/ -l util_demo.lst
```

## Using the Standard Library in Your Projects

### Option 1: Include everything
```asm
        INCLUDE 'rosetta.macros.asm'
```

### Option 2: Include specific modules
```asm
        INCLUDE 'util/util.macros.asm'
        INCLUDE 'math/math16.macros.asm'
```

## Available Modules

| Module | Description |
|--------|-------------|
| `rosetta.macros.asm` | Master include (all modules) |
| **Utility** | |
| `util/util.macros.asm` | Register, stack, mode, loops, memory, bits |
| `util/datastructs.macros.asm` | Linked lists, stacks, queues, object pools |
| **Math** | |
| `math/math16.macros.asm` | 16-bit math operations |
| `math/fixed16.macros.asm` | 16.16 fixed-point arithmetic |
| `math/trig.macros.asm` | Sine/cosine tables, angle math |
| `math/random.macros.asm` | XORshift PRNG, ranges, booleans |
| `math/vector2d.macros.asm` | 2D vector math for games |
| `math/bezier.macros.asm` | Bezier curves and path following |
| **String** | |
| `string/string.macros.asm` | String manipulation (copy, compare, search, trim, pad) |
| `string/strconv.macros.asm` | Number/string conversions (dec, hex, binary) |
| `string/pascal.macros.asm` | Pascal (length-prefixed) string operations |
| **Debug** | |
| `debug/debug.macros.asm` | Breakpoints, assertions (conditional) |
| `debug/overlay.macros.asm` | FPS counter, variable watches, timers |
| `debug/console.macros.asm` | In-game developer console |
| `debug/profile.macros.asm` | Performance timing and profiling |
| **Application** | |
| `app/app.macros.asm` | Application startup/shutdown patterns |
| **ProDOS** | |
| `prodos/mli.macros.asm` | ProDOS 8 MLI calls |
| **GS/OS** | |
| `gsos/files.macros.asm` | GS/OS file operations (create, read, write, lock) |
| `gsos/devices.macros.asm` | Device enumeration and control |
| `gsos/system.macros.asm` | System info, version, memory |
| `gsos/forks.macros.asm` | Resource fork operations |
| `gsos/volumes.macros.asm` | Volume management and enumeration |
| **Graphics** | |
| `graphics/sprites.macros.asm` | Sprite blitting, collision, animation |
| `graphics/tilemap.macros.asm` | Tile maps, scrolling, parallax |
| `graphics/palette.macros.asm` | Color cycling, fading, interpolation |
| `graphics/buffer.macros.asm` | Double-buffering for smooth graphics |
| `graphics/animation.macros.asm` | Sprite animation sequences and timing |
| `graphics/text.macros.asm` | Bitmap font rendering for SHR |
| **Hardware** | |
| `hardware/iigs_hw.macros.asm` | Direct hardware access (video, keyboard, DOC sound) |
| `hardware/interrupt.macros.asm` | Interrupt handling |
| `hardware/timing.macros.asm` | Precise timing, delays, benchmarking, RTC |
| `hardware/serial.macros.asm` | Serial communications (SCC driver) |
| **Game Development** | |
| `game/statemachine.macros.asm` | Finite state machines for game/AI |
| `game/input.macros.asm` | Enhanced input with edge detection |
| `game/particles.macros.asm` | Particle system for effects |
| `game/timer.macros.asm` | Frame timers and cooldowns |
| `game/tween.macros.asm` | Animation interpolation with easing |
| `game/scores.macros.asm` | High score table management |
| `game/ai.macros.asm` | Chase, flee, wander, patrol behaviors |
| `game/transitions.macros.asm` | Screen fade, wipe, dissolve effects |
| `game/menu.macros.asm` | Vertical menus with cursor/callbacks |
| `game/savegame.macros.asm` | Save/load with checksum validation |
| `game/sound.macros.asm` | Direct DOC/Ensoniq for fast SFX |
| `game/camera.macros.asm` | Camera following, bounds, shake |
| `game/physics.macros.asm` | Gravity, velocity, collision response |
| `game/entity.macros.asm` | Entity pools with spawn/despawn/iterate |
| `game/collision.macros.asm` | AABB, circle, layer-based collision |
| `game/dialog.macros.asm` | Text boxes with typewriter reveal |
| `game/room.macros.asm` | Room/level management with exits |
| `game/sequence.macros.asm` | Simple audio sequence player |
| `game/inventory.macros.asm` | Item slots, stacking, equipment |
| `game/combat.macros.asm` | HP, damage, status effects, knockback |
| `game/pathfind.macros.asm` | Grid pathfinding, line-of-sight |
| `game/hud.macros.asm` | Health bars, score, lives display |
| `game/pool.macros.asm` | Pre-allocated object pools |
| `game/scene.macros.asm` | Scene stack, transitions, lifecycle |
| `game/spawner.macros.asm` | Timed/wave-based entity spawning |
| `game/event.macros.asm` | Event queue, message dispatch |
| `game/coroutine.macros.asm` | Cooperative multitasking, yield/resume |
| `game/trigger.macros.asm` | Area triggers, conditions, scripting |
| `game/config.macros.asm` | Key-value settings with validation |
| `game/achieve.macros.asm` | Achievement/trophy tracking system |
| `game/powerup.macros.asm` | Timed buffs/debuffs with stacking |
| `game/quest.macros.asm` | Quest objectives and progress tracking |
| `game/minimap.macros.asm` | Scaled world view with markers |
| `game/floattext.macros.asm` | Floating damage/score numbers |
| `game/screenfx.macros.asm` | Shake, flash, freeze, slowmo effects |
| `game/checkpoint.macros.asm` | Save points and respawn system |
| `game/tutorial.macros.asm` | Tutorial steps and context hints |
| `game/localize.macros.asm` | Multi-language string tables |
| `game/cutscene.macros.asm` | Scripted cinematic sequences |
| `game/weather.macros.asm` | Rain, snow, lightning, fog effects |
| `game/daynight.macros.asm` | Day/night cycle with ambient lighting |
| `game/replay.macros.asm` | Input recording and deterministic replay |
| `game/procgen.macros.asm` | Procedural dungeon/level generation |
| `game/formation.macros.asm` | Group movement patterns (line, wedge) |
| `game/gridmove.macros.asm` | Grid-based tile movement with interpolation |
| `game/notify.macros.asm` | Notification/popup queue system |
| **Utility** | |
| `util/prioqueue.macros.asm` | Min-heap priority queue for A* |
| `game/damage.macros.asm` | Floating damage numbers, combos |
| `game/steering.macros.asm` | Steering behaviors (seek, flee, wander) |
| `game/radar.macros.asm` | Proximity detection, target tracking |
| `game/shop.macros.asm` | Buy/sell system with currency |
| `game/level.macros.asm` | Level progression, stars, unlocks |
| `game/leaderboard.macros.asm` | Sorted high score rankings |
| `game/unlock.macros.asm` | Condition-based content unlocking |
| `game/wave.macros.asm` | Wave/round enemy spawning system |
| `game/skill.macros.asm` | Skill/ability system with cooldowns |
| `game/npc.macros.asm` | NPC management and interaction |
| `game/crafting.macros.asm` | Recipe-based item crafting |
| `game/faction.macros.asm` | Faction reputation system |
| `game/platform.macros.asm` | Platformer physics (jump, gravity) |
| `game/pickup.macros.asm` | Collectible items with magnet attract |
| `game/projectile.macros.asm` | Bullet/missile system with types |
| `game/boss.macros.asm` | Multi-phase boss battles |
| `game/hitbox.macros.asm` | Fighting game hitbox/hurtbox system |
| `game/chain.macros.asm` | Chain/rope physics (verlet) |
| `game/dialogue.macros.asm` | Branching dialogue trees with conditions |
| `game/targeting.macros.asm` | Target lock-on and selection system |
| `game/combo.macros.asm` | Fighting game combo input/hit tracking |
| `game/resource.macros.asm` | Mana/stamina/energy pool management |
| `game/movement.macros.asm` | Character movement with acceleration/dash |
| `game/objective.macros.asm` | Game objective/goal tracking |
| `game/worldmap.macros.asm` | Overworld map navigation system |
| `game/statusfx.macros.asm` | Status effects (poison, stun, buffs) |
| `game/interact.macros.asm` | World object interaction system |
| `game/equipment.macros.asm` | Equipment slots and stat bonuses |
| `game/fogofwar.macros.asm` | Fog of war visibility system |
| `game/minigame.macros.asm` | Minigame framework (meter, QTE, mash) |
| `game/buff.macros.asm` | Buff/debuff system with stacking |
| `game/marker.macros.asm` | Map markers and waypoint navigation |
| `game/scoremult.macros.asm` | Score multipliers and chain combos |
| `game/rank.macros.asm` | Letter grade ranking (S/A/B/C/D/F) |
| `game/stats.macros.asm` | Gameplay statistics tracking |
| `game/difficulty.macros.asm` | Difficulty scaling and DDA |
| `game/hint.macros.asm` | Contextual hint system |
| `game/lives.macros.asm` | Lives, continues, extra life thresholds |
| `game/aggro.macros.asm` | Threat/aggro system for AI targeting |
| `game/spawnpoint.macros.asm` | Spawn point management with cooldowns |
| `game/musicstate.macros.asm` | Music playback state and context switching |
| **Graphics** | |
| `graphics/parallax.macros.asm` | Multi-layer parallax scrolling |
| **Game Development** | |
| `game/msglog.macros.asm` | Scrolling in-game message log |
| `game/actionqueue.macros.asm` | Turn-based action queue system |
| `util/cooldown.macros.asm` | Named cooldowns and debounce timers |
| `game/loadscreen.macros.asm` | Loading screen with progress bar and tips |
| `game/loot.macros.asm` | Weighted loot tables with rarity tiers |
| `game/inputrecord.macros.asm` | Input recording/playback for demos |
| `graphics/paletteanim.macros.asm` | Palette cycling, fading, and flash |
| `graphics/screenfx.macros.asm` | Screen shake, flash, freeze, fade |
| `game/gameclock.macros.asm` | Game time, speed control, scheduled events |
| `game/gameflags.macros.asm` | Boolean/counter flags with conditions |
| `game/textbox.macros.asm` | Text boxes with typewriter and choices |
| `util/recycler.macros.asm` | Object pool with alloc/free/iterate |
| `game/audioqueue.macros.asm` | Priority-based sound effect queue |
| `graphics/viewport.macros.asm` | Camera bounds, culling, coord conversion |
| `game/gridmap.macros.asm` | Grid-based tile maps with collision |
| `game/btree.macros.asm` | Behavior tree AI (sequence/selector/action) |
| `game/zone.macros.asm` | Area zones with entry/exit callbacks |
| `game/pointer.macros.asm` | Mouse/pointer input with click/drag |
| `game/inputbuffer.macros.asm` | Command sequences and input buffering |
| `game/debris.macros.asm` | Physics debris/gib particles |
| `game/msgbus.macros.asm` | Publish/subscribe message bus |
| `game/tag.macros.asm` | Entity tagging and queries |

## Toolbox Modules

| Module | Description |
|--------|-------------|
| `toolbox/memory.macros.asm` | Memory Manager |
| `toolbox/quickdraw.macros.asm` | QuickDraw II |
| `toolbox/events.macros.asm` | Event Manager |
| `toolbox/windows.macros.asm` | Window Manager |
| `toolbox/menus.macros.asm` | Menu Manager |
| `toolbox/control.macros.asm` | Control Manager |
| `toolbox/dialog.macros.asm` | Dialog Manager |
| `toolbox/text.macros.asm` | Text Tools / Font Manager |
| `toolbox/sound.macros.asm` | Sound Tools / MIDI |
| `toolbox/list.macros.asm` | List Manager |
| `toolbox/scrap.macros.asm` | Scrap Manager (clipboard) |
| `toolbox/resource.macros.asm` | Resource Manager |
| `toolbox/misc.macros.asm` | Misc Tools (timers, heartbeat) |
| `toolbox/toollocator.macros.asm` | Tool Locator |
| `toolbox/adb.macros.asm` | ADB (keyboard/mouse) |
| `toolbox/print.macros.asm` | Print Manager |

## Owned Primitives

The `primitives/` tree is a separate, lower-level layer: canonical, re-authored
parameterized macros for idioms recognized during source-recovery distillation
(owned IP — understood and redrawn, never byte-copied). They target stock IIgs
hardware and are callable from `asmiigs` macros and from `cciigs` inline
assembly. Pull them in as a whole or by single domain:

```asm
        INCLUDE 'primitives/primitives.macros.asm'      ; everything
        INCLUDE 'primitives/math/fpmul.macros.asm'      ; one entry
```

| Domain | Entries (12 + the `primitives.macros.asm` master = 13 files) |
|--------|--------------------------|
| `primitives/system/` | `blockmove`, `call_memlock`, `bounded_table_lookup`, `sorted_index_bsearch`, `tool_callframe`, `tool_dispatch` |
| `primitives/io/` | `calldispatch`, `errcode_xlate`, `pblock` |
| `primitives/loader/` | `omf_reloc_patch`, `omf_super_decompress` |
| `primitives/math/` | `fpmul` |

## Statistics

Measured from the live tree (`*.macros.asm`):

- **174 macro files** (~83,000 lines), comprising:
  - **160 categorized app-dev modules** (~81,500 lines) — the tables above
  - **13 owned primitives** (~1,200 lines) in `primitives/`
  - **1 master aggregator** (`rosetta.macros.asm`)
- **7 example programs** (~2,200 lines)
