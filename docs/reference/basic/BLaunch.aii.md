# BLaunch.aii

**File:** `BASIC.SYSTEM/BLaunch.aii` (664 lines)

**Purpose:** GS/OS native-mode launcher for BASIC.SYSTEM. Loads BASIC.SYSTEM from the boot volume, patches a startup filename obtained from the Finder's MessageCenter, switches to emulation mode, and jumps to the interpreter. **This file is OBSOLETE as of System 6.0** and is not included in the shipped system.

---

## Authors and Version

| Author | Role |
|--------|------|
| Steven Glass | Original implementation |
| Greg Branche | Modifications and maintenance |

**Version:** 2.1 (1988-89)

---

## Why This Exists

On Apple IIGS System 5 and earlier, the Finder could not directly launch Applesoft BASIC programs. Instead, it launched this intermediate program (BLaunch), which:
1. Retrieved the target filename from the Finder via MessageCenter
2. Loaded BASIC.SYSTEM into memory
3. Patched the startup filename
4. Transferred control to BASIC.SYSTEM in emulation mode

---

## Execution Flow

### Phase 1: Toolbox Initialization (Native Mode)

The launcher starts in 65816 native mode with 16-bit registers:

1. **_TLStartUp** -- Initialize the Tool Locator
2. **_MMStartUp** -- Initialize the Memory Manager
3. **_TLTextMountVolume** -- Display "insert disk" dialog if boot volume is not mounted

### Phase 2: Get Target Filename

4. **_MessageCenter** -- Query the Finder's message system
   - Action: Get message (read filename passed from Finder)
   - If no message available: display "no file" error and QUIT
   - If message found: extract the pathname of the BASIC file to run

### Phase 3: Load BASIC.SYSTEM

5. Build the path string: `*/System/BASIC.SYSTEM`
   - The `*` prefix resolves to the boot volume
6. **OPEN** ($C8) via ProDOS 8 MLI at $BF00 -- open BASIC.SYSTEM
7. **READ** ($CA) -- read the entire file into memory at $2000
8. **CLOSE** ($CC) -- close the file

### Phase 4: Patch and Launch

9. Copy the target filename (from MessageCenter) into the startup name area at $2006
10. Switch to emulation mode:
    ```
    SEC
    XCE     ; Exchange carry with emulation flag
    ```
11. **JMP $2000** -- Transfer control to BASIC.SYSTEM's loader

---

## Error Handling

| Condition | Response |
|-----------|----------|
| No filename from MessageCenter | Display "no file" message, call QUIT |
| BASIC.SYSTEM not found on boot volume | Display file error message, call QUIT |
| Interpreter does not support startup name | Display compatibility warning, call QUIT |

### QUIT Mechanism

All error exits use the ProDOS 8 QUIT call:
```
JSR $BF00      ; MLI entry
DC.B $65       ; QUIT command
DC.W quit_parms
```
This returns control to the GS/OS Finder or launching application.

---

## Why Obsolete in System 6.0

System 6.0's Finder has built-in knowledge of Applesoft BASIC programs (file type $FC). When a user double-clicks a BASIC file, the Finder:
1. Loads BASIC.SYSTEM directly
2. Patches the startup filename itself
3. Launches in emulation mode

This eliminates the need for BLaunch as an intermediary. The file remains in the source tree for historical reference but is not compiled or shipped.

---

## Key Addresses and Constants

| Item | Value | Purpose |
|------|-------|---------|
| ProDOS 8 MLI | `$BF00` | Machine Language Interface entry |
| BASIC.SYSTEM load address | `$2000` | Standard SYS file load point |
| Startup name offset | `$2006` | Pascal string patched by launcher |
| Tool Locator entry | `$E10000` | GS/OS toolbox dispatch |
| QUIT command | `$65` | ProDOS 8 QUIT call number |

---

## File Structure

```
BLaunch.aii
  |
  +-- Includes: BLaunch.macros (macro definitions)
  |
  +-- Code sections:
       +-- Startup (native mode init)
       +-- GetMessage (retrieve Finder message)
       +-- LoadBasic (open/read/close BASIC.SYSTEM)
       +-- PatchAndLaunch (write filename, switch to emulation, JMP)
       +-- ErrorHandlers (display messages, QUIT)
       +-- Data (path strings, parameter blocks, message buffers)
```
