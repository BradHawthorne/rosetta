# Modern Hardware Assumptions for ROM5 / Orchard 6.1

## Context

In 1992, Apple designed GS/OS for the typical user:
- 1.25MB RAM (256KB + 1MB expansion)
- Single 3.5" floppy drive
- Maybe a 20MB hard drive
- No network or slow LocalTalk
- 2.8MHz CPU

In 2026, the typical Apple IIGS hobbyist has:
- 4-8MB RAM (cheap, widely available)
- SD card or USB mass storage (effectively unlimited, fast)
- Uthernet II or WiFi (TCP/IP networking)
- Accelerator card (8-14MHz+ common)
- Multiple modern peripherals

**ROM5 and Orchard 6.1 can be designed for 2026 hardware, not 1992 constraints.**

---

## Memory Assumptions

### What's Changed

| Aspect | 1992 Design | 2026 Opportunity |
|--------|-------------|------------------|
| **Total RAM** | Optimize for 1MB | Assume 4MB minimum, target 8MB |
| **Heap size** | Small handles, aggressive purging | Larger allocations, less purging |
| **Caching** | Minimal (RAM precious) | Aggressive (RAM abundant) |
| **Buffers** | Shared, small | Dedicated, generous |
| **Code loading** | Load on demand, unload quickly | Keep loaded, lazy unload |

### Design Implications

**Memory Manager:**
- Larger default heap granularity (32 bytes instead of 16)
- Less aggressive compaction (memory is cheap)
- Dedicated cache pools for FSTs, resources, fonts
- Preload more system code at boot

**Resource Manager:**
- Larger resource cache
- Keep recently used resources in memory
- Preload common resources at application launch

**QuickDraw:**
- Larger offscreen buffers
- Keep font caches in memory
- More aggressive glyph caching

**GS/OS:**
- Larger disk cache (256KB+ instead of 32KB)
- Keep directory structures cached
- Buffer entire small files

---

## Storage Assumptions

### What's Changed

| Aspect | 1992 Design | 2026 Opportunity |
|--------|-------------|------------------|
| **Media** | 800KB floppy, slow HD | SD card, USB (fast, large) |
| **Seek time** | 100+ ms (floppy) | <1ms (solid state) |
| **Transfer rate** | 30KB/s (floppy) | 500KB/s+ (SD) |
| **Capacity** | 800KB - 40MB | 2GB - 32GB+ |
| **Reliability** | Floppy corruption common | Solid state reliable |

### Design Implications

**FST Layer:**
- Sequential reads are still good, but random access is now fast
- Can afford to read larger blocks
- Don't need to minimize seeks as aggressively
- Can assume reliable media (less error retry needed)

**Loader:**
- Load entire segments, not partial
- Preload related segments speculatively
- Keep loaded code in memory

**Cache Manager:**
- Much larger cache (1MB+ feasible)
- Write-back instead of write-through
- Prefetch adjacent blocks

**Finder:**
- Cache entire directory trees
- Preload icons for visible folder contents
- Background folder scanning

---

## Network Assumptions

### What's Changed

| Aspect | 1992 Design | 2026 Opportunity |
|--------|-------------|------------------|
| **Protocol** | LocalTalk/AppleTalk | TCP/IP |
| **Speed** | 230 Kbps | 10 Mbps (Uthernet II) |
| **Connectivity** | Apple network only | Internet, modern servers |
| **Services** | AFP file sharing | HTTP, FTP, NFS, SSH |

### Design Implications

**New Capabilities for Orchard 6.1:**
- TCP/IP stack integration
- HTTP client for web resources
- NTP time synchronization
- Network-aware Finder (mount shares)
- Software update checking

**ROM5 Hooks:**
- Network driver interface in ROM
- Socket-like abstraction for tools
- Async I/O support for network operations

---

## CPU Speed Assumptions

### What's Changed

| Aspect | 1992 Design | 2026 Opportunity |
|--------|-------------|------------------|
| **Clock** | 2.8 MHz only | 8-14 MHz common (accelerators) |
| **Wait states** | 1MHz I/O, slow RAM | Fast RAM, reduced waits |
| **Optimization** | Every cycle counts | Can afford cleaner code |

### Design Implications

**Code Style:**
- Readability over micro-optimization in non-critical paths
- Use subroutines instead of inline code duplication
- More parameter validation (cycles are cheaper now)

**Where Speed Still Matters:**
- Inner loops (still optimize these)
- Interrupt handlers (still critical)
- Real-time audio (DOC timing unchanged)

**Where We Can Relax:**
- Startup code (user won't notice 50ms vs 100ms)
- Error paths (rarely executed)
- One-time initialization

---

## Peripheral Assumptions

### Modern Peripherals Available

| Peripheral | Interface | Opportunity |
|------------|-----------|-------------|
| USB keyboards/mice | USB card | Extended key support, scroll wheel |
| SD cards | CFFA3000, FloppyEmu | Fast mass storage |
| USB drives | USB card | Hot-swappable storage |
| WiFi | Uthernet II + WiFi | Wireless networking |
| Modern displays | VGA adapter | Higher resolution modes |

### Design Implications

**ADB Manager / Event Manager:**
- Extended keyboard support (multimedia keys)
- Mouse scroll wheel events
- Higher mouse resolution

**Device Dispatcher:**
- Hot-plug device support
- USB device abstraction layer
- Modern device classes (storage, HID)

---

## Compatibility Modes

Not everyone has modern hardware. ROM5 and Orchard 6.1 should gracefully handle:

### Detection Strategy

```asm
; At startup, detect available resources
        jsr     DetectRAMSize
        sta     SystemRAM           ; 1MB, 4MB, 8MB

        jsr     DetectAccelerator
        sta     CPUSpeed            ; 2.8, 8, 12, 14 MHz

        jsr     DetectNetworkCard
        sta     NetworkType         ; None, LocalTalk, Uthernet

        jsr     DetectStorageType
        sta     StorageFlags        ; Floppy, HD, SD, USB
```

### Graceful Degradation

| Feature | 8MB + SD | 1MB + Floppy |
|---------|----------|--------------|
| Disk cache | 1MB | 32KB |
| Resource cache | Aggressive | Minimal |
| Preloading | Yes | No |
| Network features | Full | Disabled |
| Font caching | Large | Small |

---

## Recommendations for ROM5

### Must Detect at Boot
1. Installed RAM size
2. Accelerator presence and speed
3. Network card type
4. Storage device types

### Scale Features to Hardware
1. Memory Manager heap policies based on RAM size
2. Cache Manager sizing based on available RAM
3. Loader preload aggressiveness based on storage speed
4. Network features based on card presence

### Expose to Applications
1. System info API returning hardware capabilities
2. Feature flags for optional capabilities
3. Recommended buffer sizes based on available resources

---

## Recommendations for Orchard 6.1

### Leverage Modern Hardware
1. Much larger disk cache when RAM available
2. Finder prefetches folder contents
3. Network-aware with TCP/IP stack
4. Background operations using accelerated CPU

### New Features Enabled by Hardware
1. System-wide search (fast storage + RAM for index)
2. Software update system (network)
3. Remote file access (network)
4. Larger clipboard (RAM)
5. Better font rendering / anti-aliasing (RAM + CPU)

---

## Design Principle

**Design for 2026 defaults, degrade gracefully to 1992.**

The typical user has 8MB RAM, SD storage, and maybe networking. Design for that experience first, then ensure 1MB + floppy still works (just slower/fewer features).

This is the opposite of Apple's 1992 approach, where they designed for minimal hardware and added features for expanded systems. We can assume the expanded case is the norm.

---

## Drop-In Upgrade: 65GS832

### Not a New Platform — An Upgrade Path

The 65GS832 is a **drop-in replacement** for the Apple IIGS CPU:

- Plugs into existing Apple IIGS machines
- All existing software runs unchanged (100% backwards compatible)
- New software can detect and use enhanced features
- Same ROM works on both original hardware and 65GS832

This is not "a new platform that happens to be compatible." It's the same Apple IIGS, upgraded.

### Working FPGA Hardware (v0.14)

The 65GS832 is not a concept — it's a working FPGA implementation:

**Platform:** Tang Nano 20K (Gowin GW2AR-18, 20,736 LUTs)
**Status:** v0.14 — 743 tests passing (100%)
**Source:** the `65gs832` FPGA project

| Aspect | 65816 (Current) | 65GS832 (v0.14) |
|--------|-----------------|------------------|
| **CPU Clock** | 2.8-14 MHz | 79 MHz |
| **GPU Clock** | N/A | 104.8 MHz |
| **Registers** | 16-bit A/X/Y | 32-bit A/X/Y + R0-R7 |
| **Address Space** | 16MB (banked) | 8MB PSRAM (expandable) |
| **Data Bus** | 8-bit | 32-bit |
| **Stack** | 16-bit pointer | 32-bit pointer |
| **Video Output** | Analog RGB | HDMI 960×600@60Hz |
| **Audio** | DOC (8-bit, 26kHz) | DOC emulation (16-bit, 44.1kHz) |

### Same Source, Different Targets

Rosetta v2 already supports 65GS832 in the assembler and simulator. This means:

```
Source Code (65816-compatible)
        │
        ├──► Assemble for 65816 ──► ROM5 / Orchard 6.1
        │    (runs on real hardware today)
        │
        └──► Assemble for 65GS832 ──► ROM6 / System 7
             (runs on FPGA hardware tomorrow)
```

### 65GS832 Instruction Extensions

**32-bit Mode Activation:**
```asm
WDM #$32        ; Enable 32-bit mode (e32_active = 1)
WDM #$00        ; Disable 32-bit mode (return to 65816)
```

**New General-Purpose Registers (R0-R7):**
| Register | Purpose |
|----------|---------|
| R0 | Math result high / syscall error code |
| R1-R3 | Syscall arguments |
| R4-R7 | General purpose |

**Register Transfers (WDM prefix):**
```asm
WDM #$40-47     ; TAR0-TAR7: A → R0-R7
WDM #$48-4F     ; TR0A-TR7A: R0-R7 → A
WDM #$50-57     ; TXR0-TXR7: X → R0-R7
WDM #$58-5F     ; TR0X-TR7X: R0-R7 → X
WDM #$60-67     ; TYR0-TYR7: Y → R0-R7
WDM #$68-6F     ; TR0Y-TR7Y: R0-R7 → Y
```

**Hardware Math (single cycle!):**
```asm
WDM #$70        ; MUL:  A × X (unsigned) → R0:A (64-bit)
WDM #$71        ; MULS: A × X (signed)   → R0:A (64-bit)
WDM #$72        ; DIV:  A ÷ X (unsigned) → A=quotient, R0=remainder
WDM #$73        ; DIVS: A ÷ X (signed)   → A=quotient, R0=remainder
WDM #$74        ; MOD:  A % X            → A=remainder
WDM #$75        ; MODS: A % X (signed)   → A=remainder
```

**GPU Coprocessor (COP1 prefix $42):**
- 4×4 matrix operations (4 cycles)
- Vertex transformation (4 cycles)
- Hardware rasterization with Z-buffer
- Bilinear texture filtering
- Alpha blending

### Design Implications

**Write 32-bit clean code now:**

```asm
; BAD: Assumes 16-bit
        lda     pointer
        sta     dest
        lda     pointer+2
        sta     dest+2

; GOOD: Works on both, optimal on 65GS832
        IF TARGET_65GS832
        ldal    pointer         ; 32-bit load (65GS832)
        stal    dest
        ELSE
        lda     pointer         ; 16-bit load (65816)
        sta     dest
        lda     pointer+2
        sta     dest+2
        ENDIF
```

**Avoid bank-switching assumptions:**

```asm
; BAD: Hardcoded bank assumptions
        phb
        lda     #$E1
        pha
        plb                     ; Set DBR to $E1

; GOOD: Use long addressing where possible
        ldal    $E10000         ; Works on both architectures
```

**Use handle abstractions:**

The Memory Manager handle system actually maps well to 32-bit:
- Handles become 32-bit pointers (no bank byte issues)
- Master pointers become true 32-bit pointers
- No more 64KB bank boundary concerns

### Performance Class Difference

| Operation | 65816 @ 14MHz | 65GS832 @ 79MHz | Speedup |
|-----------|---------------|-----------------|---------|
| 32-bit add | ~20 cycles | 1 cycle | ~110x |
| 32-bit multiply | ~200 cycles | 1 cycle | ~1100x |
| 32-bit divide | ~300 cycles | 1 cycle | ~1700x |
| Memory copy | ~8 cycles/byte | ~0.5 cycles/byte | ~90x |
| Toolbox call | ~60 cycles | ~10 cycles | ~34x |

**Hardware GPU adds:**
- Matrix multiply: 4 cycles (vs ~2000 cycles software)
- Vertex transform: 4 cycles
- Triangle rasterization: hardware
- Z-buffer: hardware
- Texture sampling: hardware (bilinear filtering)

At these speeds, things impossible on 65816 become trivial:
- Real-time 3D graphics (hardware GPU)
- Video processing
- Modern network protocols at full speed
- Compression/decompression
- Interpreted languages at usable speed

### ROM6 / System 7 Possibilities

With 65GS832, we could have:
- **True preemptive multitasking** (context switch overhead acceptable)
- **Memory protection** (32-bit address space enables it)
- **Modern filesystem** (journaling, large files, Unicode names)
- **TCP/IP stack in ROM** (CPU can handle protocol processing)
- **Unicode support** (memory and CPU for full implementation)
- **3D graphics API** (leveraging hardware GPU)
- **Real-time audio effects** (CPU headroom for DSP)

### Hardware Features Already Implemented (v0.14)

The 65GS832 FPGA project includes more than just the CPU:

| Feature | Status | Notes |
|---------|--------|-------|
| CPU Core | Production (79 MHz) | 205 tests passing |
| GPU Rasterizer | Production (104.8 MHz) | 87 tests passing |
| HDMI Output | Production | 960×600@60Hz + audio |
| DOC5503 Audio | Production | 32 oscillators, 44.1kHz |
| IWM Disk | Production | All formats supported |
| ADB Input | Production | 17 tests passing |
| SCC Serial | Production | 16 tests passing |
| **Total Tests** | **743 passing** | **100% pass rate** |

### Development Strategy

**Phase 1 (Now):** Write clean 65816 code for ROM5/Orchard 6.1
- Runs on real Apple IIGS hardware today
- Runs on 65GS832 FPGA in compatibility mode

**Phase 2 (Near-term):** Conditional 65GS832 optimizations
- Detect 65GS832 at runtime
- Use R0-R7 registers when available
- Use hardware multiply/divide
- Optional GPU acceleration

**Phase 3 (When ready):** Full 65GS832 ROM6/System 7
- Native 32-bit builds
- Hardware GPU integration
- New OS features (preemption, memory protection)

The Rosetta toolchain and 65GS832 hardware already support this progression.

### What This Means for ROM5/Orchard 6.1

ROM5 isn't just for "legacy" machines. It's the foundation for upgraded machines too:

```
┌─────────────────────────────────────────────────────────────────┐
│                        ROM5 / Orchard 6.1                        │
│                                                                 │
│   ┌─────────────────┐              ┌─────────────────┐         │
│   │ Original IIGS   │              │ 65GS832 IIGS    │         │
│   │ 2.8-14 MHz      │              │ 79 MHz + GPU    │         │
│   │ 1-8 MB RAM      │              │ 8 MB PSRAM      │         │
│   │                 │              │                 │         │
│   │ Runs ROM5 as-is │              │ Runs ROM5 +     │         │
│   │ Full benefit    │              │ detects enhanced│         │
│   │ from cleanup    │              │ features, uses  │         │
│   │ and optimization│              │ R0-R7, HW math, │         │
│   │                 │              │ GPU when avail  │         │
│   └─────────────────┘              └─────────────────┘         │
│                                                                 │
│   Same binary. Same ROM. Different capabilities detected.       │
└─────────────────────────────────────────────────────────────────┘
```

**Every improvement we make to ROM5 benefits both:**
- Original hardware users get cleaner, faster, more reliable code
- 65GS832 users get that PLUS the ability to use enhanced features

**Detection is simple:**
```asm
; Check for 65GS832
        WDM     #$32            ; Try to enable 32-bit mode
        WDM     #$48            ; TR0A - try to read R0
        cmp     #$0000          ; If A changed, we have 65GS832
        beq     @not_65gs832

        ; 65GS832 detected - use enhanced features
        sta     >Has65GS832
        WDM     #$00            ; Back to 65816 mode for now
        ...

@not_65gs832
        ; Standard 65816 - use classic code paths
```

### The Unified Platform Vision

```
Today's Apple IIGS ecosystem:
  - Original ROM 01/03/04 machines
  - Accelerated machines (TransWarp, ZipGS)
  - Memory-expanded machines (8MB)
  - Modern storage (SD, USB)
  - 65GS832 FPGA drop-in boards

ROM5 + Orchard 6.1 targets ALL of these as one platform.
Not fragmentation — unification with graceful enhancement.
```

---

*This document informs all analysis and improvement proposals.*
