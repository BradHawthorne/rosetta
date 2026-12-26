# SP.REV.HIST.aii — SmartPort Revision History

| Property | Value |
|----------|-------|
| Component | SP.REV.HIST.aii — SmartPort Revision History |
| Location | Bank $FF |
| Address Range | $FF5600 - $FF63FF |
| Size | 3,584 bytes |


<!-- ROM_EXPLORER_ANNOTATIONS
{
  "file_type": "revision_history",
  "component": "SmartPort",
  "version_range": {
    "earliest": "0.02",
    "latest": "Rev04"
  },
  "date_range": {
    "start": "1984-12",
    "end": "1991-05"
  },
  "authors": [
    {"initials": "MSA", "name": "Michael Askins", "role": "original author"},
    {"initials": "RBM", "name": "Ray Montagne", "role": "IIGS port"},
    {"initials": "JOA", "name": "John O. Arkley", "role": "Rev D, MPW conversion"}
  ],
  "products": [
    {"name": "UniDisk 3.5 Driver", "version": "1.0"},
    {"name": "AppleDisk 3.5 Driver", "version": "1.1"},
    {"name": "Ram Disk Driver", "version": "1.0"},
    {"name": "Rom Disk Driver", "version": "1.0"}
  ],
  "milestones": [
    {"date": "1985-05", "event": "v1.0 RELEASE (shipping //e)"},
    {"date": "1985-09", "event": "Initial Apple IIGS port"},
    {"date": "1986-12", "event": "Rev01 ROM01 release"},
    {"date": "1988-11", "event": "Rev03 major fixes"},
    {"date": "1991-05", "event": "Rev04 MPW conversion"}
  ]
}
-->

## Purpose

Documentation-only file containing the complete modification history of the SmartPort firmware from December 1984 through May 1991. Included by SmartPort.aii for reference — generates no code or data.

## Timeline

```
1984 ─────────────────────────────────────────────────────────────────
  Dec 84  v0.02  MSA   First release (Sony = UniDisk 3.5 codename)

1985 ─────────────────────────────────────────────────────────────────
  Jan 85  v0.03  MSA   Apple //c support, retries, timeouts
  Feb 85  v1.00A MSA   Alpha release
  Mar 85  ----   MSA   Interrupt support, ID bytes, retransmit
  Mar 85  v1.00B MSA   Beta release (//e version)
  Apr 85  v1.01B MSA   Decimal mode fix, status improvements
  May 85  v1.0   MSA   RELEASE VERSION (shipping //e firmware)
  Jul 85  ----   MSA   Phoenix motor-off patch
  Sep 85  ----   RBM   Initial Apple IIGS ("Cortland") port
  Dec 85  ----   RBM   Re-ORG for IIGS ROM and RAM layout

1986 ─────────────────────────────────────────────────────────────────
  Jan 86  ----   RBM   Final PC (Program Counter) extension
  Mar 86  β1.0   RBM   QC-10 fix, Ram/RomDisk parameters, BETA 1.0
  Apr 86  ----   RBM   RamDisk boot fix, PR#5 no-disk fix
  Oct 86  ----   RBM   C5XX space reduction, INTCXROM fix
  Dec 86  Rev01  RBM   MAC BLOCK fix, boot STATEREG, IWM mode fix

1987 ─────────────────────────────────────────────────────────────────
  Jan 87  Rev01  RBM   D=$00 fix for copy protection compatibility

1988 ─────────────────────────────────────────────────────────────────
  Aug 88  Rev03  JOA   Zero page save before use (bug fix)
  Sep 88  Rev03  JOA   Control list bank byte increment fix
  Sep 88  Rev03  JOA   C5xx→Entry vector indirection
  Sep 88  Rev03  JOA   Remove A3.5 driver's SetMode dependency
  Oct 88  Rev03  JOA   Test&ResetFlag for GS/OS access control
  Nov 88  Rev03  JOA   Offline error priority fix (inherited bug)
  Nov 88  Rev03  JOA   RamDisk error code pass-through
  Nov 88  Rev03  JOA   Slot Arbiter integration

1989 ─────────────────────────────────────────────────────────────────
  Jul 89  Rev03  JOA   ROM disk INIT dispatch fix

1991 ─────────────────────────────────────────────────────────────────
  May 91  Rev04  JOA   MPW 3.2 / AsmIIGS conversion
```

## Authors

| Initials | Name | Extension | Role |
|----------|------|-----------|------|
| MSA | Michael Askins | x6243 | Original UniDisk 3.5 driver author |
| RBM | Ray Montagne | x6255 | Apple IIGS port and slot ROM work |
| JOA | John O. Arkley | x6893 | Rev D changes, MPW conversion |

## Product Lines

| Product | Version | Description |
|---------|---------|-------------|
| UniDisk 3.5 Driver | v1.0 | Original external 3.5" floppy driver |
| AppleDisk 3.5 Driver | v1.1 | Renamed UniDisk driver |
| Ram Disk Driver | v1.0 | IIGS expanded RAM as virtual disk |
| Rom Disk Driver | v1.0 | ROM-based read-only storage |

## Notable Bug Fixes

1. **Copy protection compatibility** (Jan 87): Games that used undocumented zero-page behavior broke when the Direct Page register wasn't $00. Fix: set D=$00 in C500 entry code.

2. **Offline vs NoWrite priority** (Nov 88): When a device was both offline and write-protected, the error code returned was NoWrite ($2B) instead of the more informative Offline ($2F). This was inherited from ROM 01.

3. **Bank byte increment** (Sep 88): When extracting the control list length word for extended commands, the bank byte of the pointer wasn't being incremented if the length word crossed a bank boundary.

4. **GS/OS access control** (Oct 88): GS/OS needed a way to prevent backdoor access to devices through the slot 5 firmware entry point. Solution: a Test&ResetFlag mechanism maintaining per-device permission words.

## Key Design Decisions

- The SmartPort protocol was designed for 1MHz bus timing (32 cycles/byte)
- Retries (RC1=1000 attempts for commands, RC2=5 for data) provide robustness
- The C5XX→Entry indirection (Rev03) decoupled the slot ROM from the main driver, allowing reassembly without touching the fixed-address slot code
- Slot Arbiter integration (Rev03) allows cooperative sharing of slot 6 hardware between SmartPort and the separate AppleDisk 3.5 driver

## Version Evolution

```mermaid
graph LR
    subgraph "Apple //e Era"
        V002[v0.02<br/>Dec 84] --> V003[v0.03<br/>Jan 85]
        V003 --> V100A[v1.00A<br/>Feb 85]
        V100A --> V100B[v1.00B<br/>Mar 85]
        V100B --> V101B[v1.01B<br/>Apr 85]
        V101B --> V10[v1.0<br/>May 85]
    end

    subgraph "Apple IIGS Era"
        V10 --> IIGS[IIGS Port<br/>Sep 85]
        IIGS --> BETA[β1.0<br/>Mar 86]
        BETA --> REV01[Rev01<br/>Dec 86]
        REV01 --> REV03[Rev03<br/>Aug-Nov 88]
        REV03 --> REV04[Rev04<br/>May 91]
    end

    style V10 fill:#90EE90
    style REV01 fill:#87CEEB
    style REV04 fill:#FFD700
```

## Cross-References

- **SmartPort.aii** — Orchestrator that includes this history file
- **smartdrvr.aii** — Main driver body where most changes were made
- **C5XXcode.aii** — Slot 5 ROM page (C5XX→Entry indirection in Rev03)
- **C6XXcode.aii** — Slot 6 code (Disk II compatibility)