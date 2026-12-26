# GS Supervisory Driver IDs

## Overview

This document defines the Supervisory Driver ID assignments for the Apple IIgs. Supervisory Drivers are a GS/OS concept for managing shared hardware resources that multiple device drivers might need to access simultaneously.

## Document Purpose

Supervisory Drivers sit between GS/OS and device drivers, coordinating access to shared hardware. They are essential for:
- Preventing hardware conflicts between drivers
- Arbitrating bus access (SCSI, serial)
- Managing shared communication channels
- Ensuring proper hardware state during transitions

## Document Format

Entries follow this pattern:
```
$XXXX = Driver Name (description)
```

Where:
- `$XXXX` = Hexadecimal Supervisory Driver ID
- Driver name and responsible engineer (if noted)

## ID Number Constraints

GS/OS maintains a table of 8-byte entries indexed by driver number:
- Each entry contains a pointer to the driver's entry point and status flags
- The table is allocated through ALLOC_SEG
- Practical limit may be as small as 1024 entries
- IDs should be kept fairly low to conserve table space

## Apple Drivers

### SCC Manager ($0001)
**AppleTalk Supervisory Driver**

The SCC (Zilog Z8530 Serial Communications Controller) is the IIgs's serial/networking chip with two independent channels:
- **Port 1**: Typically modem port
- **Port 2**: Typically printer port

The SCC Manager coordinates access between:
- AppleTalk (uses Port 1 for LocalTalk networking by default)
- Serial device drivers (modem, printer, direct serial)

When AppleTalk is active, it "owns" a port through the SCC Manager, preventing serial drivers from interfering with network traffic.

**Hardware**: Zilog Z8530 SCC at $C038-$C03B

### SCSI Manager ($0002)
**SCSI Bus Supervisory Driver**

The SCSI Manager supervises the NCR 5380 SCSI controller chip on the Apple IIgs High-Speed SCSI card (usually in slot 7). It arbitrates bus access between:
- Hard disk drivers
- CD-ROM drivers
- Tape drives
- Scanners
- Other SCSI peripherals

**Important**: The NCR 5380 does not have DMA on the IIgs. All SCSI transfers are PIO (Programmed I/O), making proper bus arbitration critical for reliable operation.

**Hardware**: NCR 5380 SCSI controller on Apple High-Speed SCSI card

## A2PRO Allocation Block

### $0010-$001F
**Allocated by A2PRO**

This 16-entry block was allocated to A2PRO (Apple II Programmers on GEnie) for distribution to third-party hardware developers who needed supervisory driver IDs.

Individual assignments within this range were tracked by the A2PRO group.

## Third-Party Drivers

### RAMFast SCSI Interface ($0020)
**CV Technologies / Sequential Systems**

The RAMFast SCSI card was a high-performance third-party SCSI interface featuring:
- Dedicated 65C816 processor onboard
- Up to 1MB of cache RAM
- Significantly faster than Apple's SCSI card

The RAMFast needed its own supervisory driver because its hardware interface was completely different from the Apple card's NCR 5380.

**Developer**: Jawaid Bazyar (September 23, 1993)

### Serial Communications Manager ($0021)
**Third-Party Serial Manager**

A third-party serial communications manager providing enhanced serial port management beyond the built-in SCC Manager. Potential uses:
- Multi-port serial card support
- Higher-level serial protocol management
- SLIP/PPP for early Internet access

**Developer**: Jawaid Bazyar (September 23, 1993)

Jawaid Bazyar was also known for developing GNO/ME, a Unix-like environment for the Apple IIgs.

## Historical Context

The Supervisory Driver ID assignments were originally documented by Apple engineer Dave Lyons, beginning in September 1993, with the A2PRO third-party block ($0010-$001F) added in March 1995.

A2PRO served as a third-party ID allocation authority for the Apple IIgs community after Apple reduced its direct developer support.

## Related GS/OS Facilities

- **Device Dispatcher**: builds and manages the supervisory driver table at boot
- **Device drivers**: the disk, serial, and network driver stacks that a supervisory driver arbitrates for
- **AppleTalk / Serial firmware**: cooperates with the SCC Manager for port ownership

## Usage Notes

1. **Driver Table Size**: Keep ID numbers low to conserve space in the driver table. Don't allocate from high numbers unnecessarily.

2. **Hardware Sharing**: If your hardware is shared by multiple device drivers (like SCSI or serial), you need a supervisory driver to coordinate access.

3. **A2PRO Registration**: Third-party developers needing IDs should use the A2PRO-allocated range ($0010-$001F) or request an individual allocation.

4. **SCSI Considerations**: The lack of DMA on the IIgs SCSI interface means that SCSI operations are CPU-intensive. The SCSI Manager must carefully manage bus timing and arbitration.

5. **LocalTalk vs EtherTalk**: The SCC Manager handles LocalTalk (230.4 kbps over SCC serial). EtherTalk uses different hardware (third-party Ethernet cards) and may use separate driver infrastructure.

## Technical Notes

- Supervisory driver entry points are stored in an 8-byte table indexed by ID
- The table is created at boot by the Device Dispatcher
- Table space is allocated from bank 0 memory
- Maximum practical limit unknown but may be around 1024 entries
- The RAMFast's onboard processor made it essentially a SCSI coprocessor
- GNO/ME provided Unix-like features (shell, pipes, TCP/IP) on the IIgs
