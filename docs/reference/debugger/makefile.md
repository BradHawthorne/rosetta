# makefile, debug.make, debug.rom.make

**Lines:** 38 + 16 + 18

**Purpose:** MPW build scripts for the three GSBug configurations.

## Why Three Build Configurations?

GSBug needs to run in different contexts with different constraints:

```
  ┌─────────────────────────────────────────────────────────────────────┐
  │ Configuration       │ Use Case                                      │
  ├─────────────────────┼───────────────────────────────────────────────┤
  │ debug.init          │ System 6 shipped debugger - loads as init     │
  │ (makefile)          │ file on boot, full feature set, Desk Mgr      │
  │                     │ request breaks                                │
  ├─────────────────────┼───────────────────────────────────────────────┤
  │ debug               │ Standalone RAM version - for developers       │
  │ (debug.make)        │ running from ProDOS, no GS/OS required        │
  ├─────────────────────┼───────────────────────────────────────────────┤
  │ debug.rom           │ ROM-resident version - for factory or         │
  │ (debug.rom.make)    │ burned into expansion ROM, no GS/OS           │
  └─────────────────────────────────────────────────────────────────────┘
```

The `ThisIsRam` conditional controls code paths:
- `ThisIsRam=0`: ROM version (no RAM allocation, fixed address)
- `ThisIsRam=1`: Init file (System 6 memory manager, full features)
- `ThisIsRam=2`: Standalone RAM (simpler memory model)

## makefile (debug.init - System 6 version)

The master build for the System 6 init-file version:

- **Objects:** debug.aii.obj, toolnames.aii.obj, dosnames.aii.obj, requestnames.aii.obj, history.aii.obj, misc.aii.obj
- **Assembly flags:** `-t -d ThisIsRam=1 -d SpongeBoy={System6Stuff} -d SpongeMan={System61Stuff}`
- **Link:** `LinkIIGS {Objs} -t $B6 -o debug.init` (file type $B6 = system init file)
- **Targets:** `debug.init` (System 6.0+6.0.1), `debug.init.1.5` (pre-6.0)
- **Helper targets:** SetSystem6True/False, SetSystem61True/False (control SpongeBoy/SpongeMan)
- **Auto-duplicate:** Copies to current directory if AutoDuplicate=1

## debug.make (standalone RAM version)

- **Objects:** Same as makefile minus requestnames.aii.obj
- **Assembly flags:** `-t -d ThisIsRam=2 -l` (with listing)
- **Link:** `LinkIIGS {Objs} -o debug`
- No SpongeBoy/SpongeMan conditionals
- No requestnames (Desk Manager requests not supported in standalone mode)

## debug.rom.make (ROM version)

- **Objects:** Same as debug.make (no requestnames)
- **Assembly flags:** `-d ThisIsRam=0 -l` (no -t trace flag)
- **Link + Binary:** `LinkIIGS {Objs} -o debug.rom.temp` then `makebiniigs debug.rom.temp -o debug.rom -org $F80000`
- Origin at $F80000 (ROM firmware address space)
- Intermediate temp file deleted after binary conversion

## Build Differences Summary

| Feature | makefile | debug.make | debug.rom.make |
|---------|----------|------------|----------------|
| ThisIsRam | 1 | 2 | 0 |
| Type | $B6 (init) | none | binary |
| Origin | relocatable | relocatable | $F80000 |
| requestnames | yes | no | no |
| SpongeBoy/Man | configurable | no | no |
| Listing (-l) | no | yes | yes |
| Trace (-t) | yes | yes | no |

## MPW Build Syntax Reference

| Syntax | Meaning |
|--------|---------|
| `ƒ` | Dependency operator (target depends on files) |
| `∂` | Line continuation |
| `-d NAME=VALUE` | Define assembler symbol |
| `-t` | Generate trace information |
| `-l` | Generate listing file |
| `-o FILE` | Output file name |
| `-t $B6` | Set file type (B6 = system init) |
| `-org $ADDR` | Set load address for binary |
| `{Variable}` | Variable expansion |

## How to Build

From MPW shell with the debugger directory as current:

```
# Build System 6.0.1 init version:
SetSystem6True
SetSystem61True
Make -f makefile debug.init

# Build standalone RAM version:
Make -f debug.make debug

# Build ROM version:
Make -f debug.rom.make debug.rom
```
