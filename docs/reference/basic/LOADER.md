# LOADER

**File:** `BASIC.SYSTEM/LOADER` (383 lines)

**Purpose:** Bootstrap code loaded at $2000 by ProDOS 8. Relocates the command interpreter to its runtime address, initializes I/O vectors and device tables, sets the default prefix, and optionally runs a startup program.

---

## Boot Process Overview

1. ProDOS 8 loads BASIC.SYSTEM (file type $FF = SYS) at $2000
2. ProDOS jumps to $2000, which is a JMP to the LOADER routine
3. LOADER relocates code and globals, initializes the system
4. Control passes to either a startup program or the Applesoft warm-start prompt

---

## Memory Map During Boot

```
$0000-$01FF  Zero page + stack
$0200-$02FF  Input buffer (INBUF)
$2000-$2002  JMP LOADER
$2003-$2005  (reserved)
$2006-$20xx  STARTUP filename (Pascal string, patched by launchers)
$2400-$46FF  Command interpreter code (CIADR through CIADR+CILEN)
  ...
$9A00-$BCFF  Destination: relocated CI code (CIDST, 35 pages)
$BE00-$BEFF  Destination: globals page (CIGLB)
$BF00-$BFFF  ProDOS global page (MLI entry, system variables)
```

---

## Revision History

| Version | Year | Author | Changes |
|---------|------|--------|---------|
| 1.0 | 1983 | Arends | Original release |
| 1.1 | -- | -- | Added BYE command (quit to ProDOS) |
| 1.2 | -- | -- | CATALOG fixes (correct column formatting) |
| 1.3 | -- | -- | Added MTR command (enter Monitor) |
| 1.4 | -- | -- | GS/OS awareness (detects IIgs, avoids firmware conflicts) |
| 1.5 | 1990+ | -- | Final Apple revision |

---

## Relocation Process

The loader performs two block moves to place the interpreter at its runtime addresses:

### Step 1: Move Main Code

```
Source:      $2000 + (CIADR * $100) = $2000 + $2400 = $4400
Destination: CIDST * $100 = $9A00
Length:      CILEN * $100 = $2300 bytes (35 pages)
```

### Step 2: Move Globals

```
Source:      Immediately after main code in the load image
Destination: CIGLB * $100 = $BE00
Length:      1 page ($100 bytes)
```

After relocation, the memory from $2000-$95FF is free and becomes available to Applesoft programs (below HIMEM at $9600).

---

## Initialization Sequence

After relocation, the loader performs these steps:

### 1. Set Version Number

Stores the interpreter version number into `IVERSION` ($BFFD), a ProDOS global that identifies the active system program.

### 2. Device Scan

Scans slot ROM space ($C100-$C700) for device signature bytes:
- Checks for valid device ROM headers at each slot
- For each detected device, sets the corresponding OUTVECT/INVECT entry to the device's I/O routine address
- Slots without devices get `NODEVERR` (returns an error on any I/O attempt)

### 3. I/O Hook Installation

Patches the zero-page character I/O vectors:
- `CSWL/CSWH` ($36/$37) set to `DOSOUT` -- the interpreter's output intercept
- `KSWL/KSWH` ($38/$39) set to `DOSINP` -- the interpreter's input intercept

These hooks allow the interpreter to:
- Intercept Applesoft output for PR# file redirection
- Feed EXEC file contents as keyboard input
- Capture the `&` command for DOS command parsing

### 4. Set Default Prefix

Issues a `SET_PREFIX` MLI call using the boot device to establish the initial working directory. The boot device is read from `DEVNUM` ($BF30) in the ProDOS global page.

### 5. Initialize Applesoft

Sets `HIMEM` ($73) to `CIMEM` ($9600), preventing Applesoft from overwriting the interpreter. Clears program space and variables.

---

## Startup Program Handling

### Startup Name Location

The startup filename is stored as a Pascal string (length byte + characters) at offset $2006 in the load image. This location is well-known and can be patched by external launchers.

### Behavior

| Condition | Action |
|-----------|--------|
| Startup name is non-empty (length > 0) | Executes `-FILENAME` (equivalent to RUN) |
| Startup name is empty (length = 0) | Falls through to Applesoft warm start at $D43F |

### Launcher Patching

External launchers (such as BLaunch or the Finder) write a filename into $2006 before jumping to $2000. This causes BASIC.SYSTEM to automatically load and run the specified Applesoft program after initialization.

---

## Key Addresses

| Label | Address | Purpose |
|-------|---------|---------|
| `LOADER` | ~$2003 | Entry point (target of JMP at $2000) |
| `STARTUP` | $2006 | Startup filename (Pascal string) |
| `WARMDOS` | $9Axx | Warm-start entry in relocated code |
| `DOSOUT` | $9Axx | Output hook routine |
| `DOSINP` | $9Axx | Input hook routine |
| `$D43F` | -- | Applesoft warm-start (prints `]` prompt) |
