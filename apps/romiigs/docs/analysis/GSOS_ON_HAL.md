# GS/OS on OS7 HAL: Multitasking Evolution

## The Idea

Use the OS7 Hardware Abstraction Layer as a clean foundation for a next-generation GS/OS:

```
┌─────────────────────────────────────────────────────────────────┐
│                  GS/OS Applications                             │
│              (existing apps work unchanged)                     │
├─────────────────────────────────────────────────────────────────┤
│                 GS/OS Toolbox (Enhanced)                        │
│   Tool Locator, Memory Mgr, QuickDraw, Window/Menu/Event, etc.  │
│   + System 7.1 UI concepts (better visuals, AppleEvents)        │
├─────────────────────────────────────────────────────────────────┤
│              Multitasking GS/OS Kernel                          │
│   Preemptive on 65GS832, Cooperative fallback on 65816          │
├─────────────────────────────────────────────────────────────────┤
│                    OS7 HAL Layer                                │
│   hal_display, hal_input, hal_memory, hal_storage, hal_timer    │
├─────────────────────────────────────────────────────────────────┤
│              65816 / 65GS832 Hardware                           │
└─────────────────────────────────────────────────────────────────┘
```

## Why the OS7 HAL?

The HAL already exists and is proven (`the OS7 kernel 65816 sources`):

| HAL Component | Status | What It Does |
|---------------|--------|--------------|
| `hal_display_iigs.c` | Working | Super Hi-Res framebuffer, palette |
| `hal_input_iigs.c` | Working | ADB keyboard/mouse with Mac keycodes |
| `hal_memory_iigs.c` | Working | RAM detection, heap management |
| `hal_storage_iigs.c` | Working | Block device abstraction |
| `hal_timer_iigs.c` | Working | System timebase, RTC |
| `hal_network_iigs.c` | Working | Uthernet II TCP/IP |
| `hal_serial_iigs.c` | Working | Debug output, serial I/O |

**Plus 65GS832 variants** (`the OS7 kernel 65832 sources`) that leverage enhanced hardware.

## What This Enables

### 1. Clean Hardware Abstraction

GS/OS currently has hardware access scattered throughout:
- QuickDraw writes directly to $E12000
- Sound Manager talks directly to DOC registers
- Event Manager polls ADB directly

With HAL:
```c
// Instead of direct hardware access:
// *(uint8_t*)0xE12000 = pixel;

// Clean HAL call:
hal_display_set_pixel(x, y, color);
hal_display_flush();  // Batched updates
```

### 2. Real Multitasking

Current GS/OS: Cooperative multitasking via SystemTask
- Apps must yield voluntarily
- One hung app freezes everything

With HAL + new kernel:
```
65816 Mode: Enhanced cooperative (timer-based nudging)
65GS832 Mode: True preemptive (timer interrupts + fast context switch)
```

### 3. Portable Testing

The HAL runs on x86 too. We can:
- Develop and test GS/OS changes on modern hardware
- Run automated tests in QEMU
- Debug with modern tools
- Then deploy to real IIGS / 65GS832

### 4. Future Hardware Support

New hardware? Just write a HAL implementation:
```
kernel/
├── 65816/     # Original Apple IIGS
├── 65832/     # 65GS832 FPGA
├── mega65/    # Future: MEGA65 support?
└── ...
```

---

## Architecture Details

### HAL Interface (Already Defined)

From `the OS7 HAL include directory`:

```c
// Display
void hal_display_init(void);
void hal_display_set_mode(int width, int height, int depth);
void hal_display_set_palette(int index, uint8_t r, uint8_t g, uint8_t b);
void* hal_display_get_framebuffer(void);
void hal_display_flush(void);

// Input
void hal_input_init(void);
int hal_input_get_key(void);
void hal_input_get_mouse(int* x, int* y, int* buttons);

// Memory
void hal_memory_init(void);
void* hal_memory_alloc(size_t size);
void hal_memory_free(void* ptr);
size_t hal_memory_available(void);

// Timer
void hal_timer_init(void);
uint32_t hal_timer_get_ticks(void);  // Milliseconds
void hal_timer_sleep(uint32_t ms);

// Storage
void hal_storage_init(void);
int hal_storage_read_block(int device, uint32_t block, void* buffer);
int hal_storage_write_block(int device, uint32_t block, const void* buffer);

// Network
void hal_network_init(void);
int hal_network_send(const void* data, size_t len);
int hal_network_recv(void* buffer, size_t max_len);
```

### GS/OS Toolbox on HAL

Map existing GS/OS tools to HAL:

| GS/OS Tool | Maps To |
|------------|---------|
| QuickDraw ($04) | hal_display_* |
| Event Manager ($06) | hal_input_* + hal_timer_* |
| Memory Manager ($02) | hal_memory_* (or native for speed) |
| Sound Manager ($08) | hal_audio_* (new HAL component) |
| ADB Manager ($09) | hal_input_* |

**Critical decision:** Some tools (Memory Manager, QuickDraw inner loops) may bypass HAL for performance. That's OK — HAL is for abstraction where it helps, not dogma.

### Multitasking Kernel

New kernel sits between HAL and Toolbox:

```c
// Process table
typedef struct {
    uint16_t pid;
    uint16_t state;         // READY, RUNNING, BLOCKED, ZOMBIE
    uint32_t stack_ptr;
    uint32_t direct_page;
    uint16_t user_id;       // GS/OS User ID
    void*    heap;          // Process heap
    // ... saved registers, open files, etc.
} Process;

// Scheduler
void kernel_schedule(void);
void kernel_yield(void);
void kernel_sleep(uint32_t ms);

// On 65GS832: Timer interrupt calls kernel_schedule()
// On 65816: kernel_schedule() called from SystemTask points
```

### System 7.1 UI Enhancements

Borrow visual concepts, implement in GS/OS style:

| System 7.1 Feature | GS/OS Adaptation |
|--------------------|------------------|
| 3D window frames | Enhanced Window Manager WDEF |
| Better scrollbars | Enhanced Control Manager CDEF |
| Popup menus | Menu Manager extension |
| Balloon help | New tool: Help Manager ($2E) |
| Drag & drop | New tool: Drag Manager ($31) |

---

## Implementation Approach

### Phase 1: HAL Validation

1. Build minimal GS/OS toolbox on HAL
2. Run on x86 (QEMU) for fast iteration
3. Verify on real IIGS hardware
4. Ensure no performance regressions

### Phase 2: Multitasking Kernel

1. Design process model compatible with existing apps
2. Implement cooperative scheduler first
3. Add preemptive support for 65GS832
4. Ensure single-tasking apps still work (compatibility mode)

### Phase 3: UI Enhancements

1. New WDEFs for modern window appearance
2. New CDEFs for enhanced controls
3. Help Manager integration
4. Drag & drop support

### Phase 4: New Managers

1. AppleEvent Manager (inter-app communication)
2. Alias Manager (file references)
3. Edition Manager (publish/subscribe)
4. Thread Manager (in-app threading)

---

## Compatibility Strategy

### Existing Apps

```
Existing GS/OS App
        │
        ▼
┌─────────────────────────────────┐
│     GS/OS Compatibility Shim    │
│  (translates to new internals)  │
└─────────────────────────────────┘
        │
        ▼
    New Kernel + HAL
```

Apps that:
- Use documented toolbox APIs → Work unchanged
- Use documented GS/OS calls → Work unchanged
- Poke hardware directly → May need compatibility layer

### New Apps

New apps can:
- Use new managers (AppleEvents, Aliases, etc.)
- Use threading APIs
- Target 65GS832 features with fallback

---

## Relationship to Other Projects

### From OS7 (`the OS7 source tree`)

- **Use:** HAL architecture and 65816/65GS832 implementations
- **Use:** Reference implementations of managers in portable C
- **Don't use:** Mac-specific toolbox (wrong API)

### From System 7.1 (`the System 7.1 source tree`)

- **Use:** Algorithm reference for new managers
- **Use:** UI concepts and design patterns
- **Use:** Data structure definitions
- **Don't use:** 68K-specific code

### From ROM5/Orchard 6.1 Work

- **Use:** Documented, cleaned-up toolbox as foundation
- **Use:** All the analysis documents
- **Build on:** This is the evolution, not replacement

---

## Open Questions

1. **HAL performance overhead** — Is the abstraction too expensive for inner loops?
   - Answer: Bypass HAL for hot paths (QuickDraw blits, etc.)

2. **Memory model** — How does HAL memory interact with GS/OS heap?
   - Answer: GS/OS Memory Manager can use HAL for detection, native for allocation

3. **Interrupt handling** — Who owns interrupts?
   - Answer: Kernel owns timer/input interrupts, farms out to HAL and tools

4. **Boot sequence** — How does HAL kernel boot integrate with GS/OS boot?
   - Answer: HAL boot → minimal kernel → load GS/OS System file → full init

---

## Why This Might Be Worth It

| Benefit | Value |
|---------|-------|
| **Real multitasking** | Apps don't freeze each other |
| **Modern UI** | System 7.1 visual improvements |
| **Cleaner architecture** | Easier to maintain and extend |
| **Portable development** | Test on x86, deploy to IIGS |
| **65GS832 leverage** | Preemptive multitasking, more RAM |
| **Future-proof** | New hardware = new HAL, not new OS |

---

## Why This Might Be Too Ambitious

| Risk | Mitigation |
|------|------------|
| **Compatibility breaks** | Extensive testing, compatibility shims |
| **Performance regression** | Profile, bypass HAL where needed |
| **Massive effort** | Incremental approach, ROM5/6.1 first |
| **Splits community** | Make it 100% backwards compatible |

---

## Recommendation

**Don't abandon ROM5/Orchard 6.1 work.** That's the foundation.

But keep "GS/OS on HAL" as a long-term architectural direction:

1. **Now:** ROM5 / Orchard 6.1 (clean up existing code)
2. **Next:** System 6.2 (add new managers, keep architecture)
3. **Later:** Consider HAL-based kernel for GS/OS 7 (if community wants it)

The documentation and analysis work we're doing now is essential regardless — we need to understand GS/OS deeply before we can evolve it safely.

---

*This is an architectural exploration, not a commitment. The priority remains ROM5/Orchard 6.1.*
