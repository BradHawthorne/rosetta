# Hybrid Evolution: GS/OS + System 7.1 Ideas

## Philosophy

**Don't abandon GS/OS users. Evolve the platform by borrowing the best from System 7.1.**

```
NOT THIS:                          THIS:
──────────                         ─────
GS/OS → Replace with Sys 7.1       GS/OS → Orchard 6.1 → GS/OS 7
        (breaks everything)                (evolutionary, compatible)
                                           (borrows 7.1 concepts)
```

## Guiding Principles

1. **Existing apps keep working** — API compatibility is non-negotiable
2. **New features are additive** — High tool numbers, new calls, opt-in
3. **GS/OS character preserved** — It's still GS/OS, not "Mac OS for IIGS"
4. **Best ideas, not wholesale copy** — Cherry-pick what makes sense
5. **65GS832 enables more** — Some features only practical with more power

---

## System 7.1 Concepts Worth Borrowing

### Tier 1: High Value, Low Risk

These can be added without breaking anything:

| Concept | System 7.1 | GS/OS Adaptation |
|---------|------------|------------------|
| **Gestalt Manager** | System capability queries | New tool $2A: `GestaltStartUp`, `Gestalt`, `ReplaceGestalt` — unified hardware/software detection |
| **Alias Manager** | File references that track moves | New tool $2B: `NewAlias`, `ResolveAlias` — works with existing FSTs |
| **Notification Manager** | Background app alerts | New tool $2C: `PostNotification` — system-wide alerts |
| **Edition Manager** | Publish/Subscribe | New tool $2D: live document linking (powerful on 65GS832) |
| **Help Manager** | Balloon help | New tool $2E: context-sensitive help for GS/OS apps |

### Tier 2: Medium Effort, High Value

| Concept | System 7.1 | GS/OS Adaptation |
|---------|------------|------------------|
| **AppleEvents** | Inter-app communication | New tool $2F: AppleEvent Manager — enables scriptability, drag-drop |
| **Thread Manager** | Cooperative threads | New tool $30: lightweight threading within apps |
| **Process Manager improvements** | Better multitasking | Enhanced Scheduler ($07) — better context switching |
| **Temporary Memory** | App can use free system RAM | Memory Manager extension — `TempNewHandle`, `TempDisposeHandle` |

### Tier 3: 65GS832-Enhanced Features

These are practical only with 65GS832 performance:

| Concept | Why 65GS832 | Benefit |
|---------|-------------|---------|
| **Full AppleEvents** | Message parsing overhead | Scriptable apps, automation |
| **WorldScript** | Unicode/script processing | International text support |
| **QuickTime-like** | Video processing | Multimedia capabilities |
| **Virtual Memory** | MMU + performance | Larger address space |

---

## What NOT to Borrow

Some System 7.1 concepts don't fit GS/OS:

| Concept | Why Skip |
|---------|----------|
| **Finder replacement** | GS/OS Finder has its own character — enhance, don't replace |
| **System 7 look** | Keep the GS/OS aesthetic — platinum is Mac, not IIGS |
| **68K trap mechanism** | GS/OS toolbox dispatch works fine |
| **MultiFinder model** | GS/OS already has process model |

---

## Proposed Evolution Path

### Phase 1: ROM5 / Orchard 6.1 (Current Work)
- Clean up existing code
- Fix known bugs
- Optimize performance
- Document everything
- **No new features** — just make what exists better

### Phase 2: System 6.2 "GS/OS Extended"
- Add Gestalt Manager (capability detection done right)
- Add Alias Manager (file references)
- Add Notification Manager (background alerts)
- Enhanced Memory Manager (temp memory)
- **New features are opt-in** — old apps unchanged

### Phase 3: System 6.5 "GS/OS Advanced"
- AppleEvent Manager (inter-app communication)
- Edition Manager (publish/subscribe)
- Thread Manager (cooperative threading)
- **Requires ROM5** — uses extended functions

### Phase 4: GS/OS 7 (65GS832 Native)
- Full AppleEvents with scripting
- WorldScript (international text)
- Hardware GPU integration
- Preemptive multitasking option
- **65GS832 required** — leverages full hardware

---

## Implementation Strategy

### New Tools Don't Break Old Apps

```asm
; Old app - doesn't know about Gestalt
        _NewWindow              ; Works exactly as before
        _EventLoop
        _CloseWindow

; New app - uses Gestalt for capability detection
        _GestaltStartUp         ; Initialize Gestalt Manager
        ldx     #gestaltMemorySize
        _Gestalt                ; Query system RAM
        sta     AvailableRAM
        ; Adapt behavior based on capabilities
```

### Graceful Degradation

```asm
; Try to use new feature, fall back if unavailable
        ldx     #$2A00          ; Gestalt tool number
        _GetTSPtr
        bcc     @has_gestalt

        ; No Gestalt Manager - use old detection method
        jsr     LegacyDetection
        bra     @continue

@has_gestalt
        _GestaltStartUp
        ; Use modern capability detection
@continue
```

### Feature Flags via Gestalt

```asm
; System 6.2+ apps can query capabilities
GestaltSelectors:
    gestaltVersion      = 'vers'    ; System version
    gestaltCPUType      = 'cput'    ; 65816 vs 65GS832
    gestaltMemorySize   = 'mems'    ; Installed RAM
    gestaltHasAliases   = 'alis'    ; Alias Manager present
    gestaltHasAppleEvents = 'evnt'  ; AppleEvent Manager present
    gestaltHasGPU       = 'gpu '    ; 65GS832 GPU available
    gestaltNetworkType  = 'netw'    ; LocalTalk, Uthernet, etc.
```

---

## Borrowing from OS7 Project

The `the OS7 source tree` codebase has portable implementations we can reference:

| OS7 Component | GS/OS Use |
|---------------|-----------|
| `toolbox/Events.*` | Reference for AppleEvent implementation |
| `toolbox/Memory.*` | Ideas for temp memory, better heap |
| `toolbox/Gestalt.*` | Direct port to 65816 asm |
| `toolbox/Aliases.*` | Reference for Alias Manager |
| `hal/` concept | Ideas for hardware abstraction cleanup |

**Key insight:** OS7's portable C implementations document the algorithms clearly. We can reimplement in 65816 assembly for performance, using OS7 as specification.

---

## Borrowing from System 7.1 Source

The `the System 7.1 source tree` has original Apple implementations:

| Source | Use |
|--------|-----|
| `Interfaces/CIncludes/` | Canonical data structure definitions |
| `OS/` | Memory Manager, Device Manager ideas |
| `Toolbox/` | Algorithm reference for managers |

**Key insight:** The original source shows Apple's design intent. We can adapt concepts while keeping GS/OS's unique character.

---

## What Makes GS/OS Unique (Preserve This)

| Aspect | GS/OS Character |
|--------|-----------------|
| **Visual style** | 3D controls, distinct from Mac platinum |
| **Desktop** | Finder 6 with its own personality |
| **Toolbox** | 65816-native, not 68K emulation |
| **Sound** | Ensoniq DOC - distinctive audio |
| **Graphics** | Super Hi-Res - 320/640 modes |
| **File system** | GS/OS FST architecture |

These define "Apple IIGS" — they shouldn't become "Mac clone."

---

## Success Criteria

A successful hybrid evolution means:

1. **All existing GS/OS apps run unchanged**
2. **New apps can use enhanced features**
3. **It still feels like Apple IIGS, not Macintosh**
4. **65GS832 users get extra capabilities**
5. **Original hardware users aren't left behind**

---

## Relationship to Documentation Work

The comprehensive documentation we're creating enables this:

- **Understanding GS/OS deeply** → Know what to preserve
- **Documenting System 7.1** → Know what to borrow
- **Analysis documents** → Identify where 7.1 concepts fit
- **65GS832 knowledge** → Know what's possible with more power

**Documentation is the foundation. Hybrid evolution is the destination.**

---

*This document guides feature planning for System 6.2+*
