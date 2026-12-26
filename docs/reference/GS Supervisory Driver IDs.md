# GS Supervisory Driver IDs

## Overview

This reference catalogs the Supervisory Driver ID assignments used on the Apple
IIgs under GS/OS. A supervisory driver is the GS/OS layer that takes exclusive
ownership of one physical transport — a SCSI bus, an SCC serial channel — and
hides that hardware from the ordinary loadable device drivers stacked above it.
Because several device drivers may want the same chip at the same time, GS/OS
interposes a single arbiter, the supervisory driver, and hands out a small
numeric ID so drivers can find it.

## Document Purpose

Supervisory drivers sit between GS/OS proper and the individual device drivers.
Their job is to:

- Keep two drivers from colliding on the same shared chip
- Arbitrate contention for a shared bus (SCSI, serial)
- Own a shared communication channel and hand out access to it
- Hold the hardware in a coherent state across driver start-up, shut-down, and OS switches

A device driver never touches an arbitrated chip directly; it makes a call to the
supervisory driver, which serializes and completes the operation on its behalf.

## Document Format

Each assignment is written as:

```
$XXXX = Driver Name (description)
```

where `$XXXX` is the hexadecimal Supervisory Driver ID and the remainder names
the driver and, where known, the responsible engineer.

## How a Supervisory Driver Is Packaged and Reached

A supervisory driver ships as a relocatable GS/OS load file with file type `$BB`
(loaded device driver) and auxiliary type `$0140` (the supervisory-driver class).
Because the driver is relocatable, GS/OS loads it into memory at boot and relocates it
there rather than running it from ROM; the loader places the code wherever free memory
allows. Only the driver's private zero page (its 65816 direct page) is required to live
in bank 0, and that page is allocated at STARTUP.

The load file begins with a fixed **Supervisor Information Block (SIB)** header of
six fields, followed by a command-handler table:

| Field | Size | Meaning |
|-------|------|---------|
| entry | long | Address of the driver's dispatch routine |
| managerID | word | The Supervisory Driver ID (this document's `$XXXX`) |
| version | word | Driver version; `$1000` encodes version 1.0 |
| namePtr | long | Pointer to a Pascal name string, padded to 32 bytes |
| characteristics | word | Flag word; bit 15 (`$8000`) marks the driver **restartable** |
| reserved | word | Reserved, zero |

Immediately after the header is a command table of `dc.w handler` entries. The two
lowest call numbers are fixed for every supervisory driver — call 0 is **STARTUP**
and call 1 is **SHUTDOWN** — and manager-specific calls follow. The SCSI Manager,
for example, adds ReqDevs, ClaimDevs, and IO; the SCC Manager adds its own
DevStartup / GetStatus / SetStatus / GetSlotNumber calls. The count of valid calls
(`max_cmd`) is computed from the table size at assembly time.

### The dispatch path

GS/OS routes every supervisory-driver call through a single system-service vector,
`sup_drvr_disp`, at **$01FCA4** in the bank-1 system service table. The driver's
dispatch routine is entered in full native mode (e=m=x=0) with the accumulator
holding its own driver number, X holding the call number, Y holding the supervisor
ID, and the direct-page register pointing at the GS/OS direct page. Before running
a handler the dispatcher:

1. Switches the data bank to the driver's own code bank.
2. Applies a **busy gate** — a re-entrancy fence. If the manager is already mid-call
   the second entry returns a busy error and never touches the transport; this is
   specifically what stops a desk accessory from cutting into an in-flight
   transaction. Otherwise it brackets the call with a counted busy flag that is
   released on every exit path, including errors.
3. **Range-checks** the call number against `max_cmd`; an out-of-range call returns
   a command error rather than jumping to a wild address.
4. On a STARTUP call, chooses a warm or cold path (see "Restartable drivers" below),
   then switches to the driver's private direct page so handlers run on their own
   zero-page storage.
5. Dispatches (`asl call# ; jsr (cmd_table,x)`).

On return the dispatcher reports success or failure through the carry flag: carry
clear with the driver number in A on success, carry set with an error code in A on
failure. The Supervisor Dispatcher reads that carry. SHUTDOWN is the exception — it
tears the driver down and returns the driver number directly rather than through the
normal exit.

## ID Number Constraints

GS/OS tracks live supervisory drivers in a table of 8-byte entries indexed by
driver number:

- Each entry holds a pointer to the driver's dispatch routine plus status flags.
- The table is obtained through `alloc_seg` (`$01FC1C`) and released through
  `release_seg` (`$01FC20`).
- The usable index range is bounded — the practical ceiling may be as low as 1024
  entries.
- Because the index range costs table space, IDs should be assigned from the low
  end and kept small; there is no benefit to reserving a high number.

## Restartable Drivers

A driver whose SIB `characteristics` word sets bit 15 (`$8000`) is **restartable**:
it is designed to survive a GS/OS OS-switch as a warm sleep instead of a hard kill.
On a warm SHUTDOWN the driver saves its private zero page into an internal buffer and
disposes only that handle; on the next warm STARTUP it re-allocates the page and
restores the saved image, so live state — its device-table pointers and any channel
claims — carries across the switch. A cold path allocates fresh work memory on
start-up and calls `DisposeAll` plus `DeleteID` on shut-down. If teardown itself
fails, the driver invokes the fatal-error handler `sys_death` (`$01FC44`) rather than
silently leaking a resource. Both the SCSI Manager and the SCC Manager ship with the
restartable bit set.

## Assigned IDs

| ID | Driver | Owner / Registrant |
|----|--------|--------------------|
| `$0001` | SCC Manager (AppleTalk / serial supervisor) | Apple |
| `$0002` | SCSI Manager (SCSI-bus supervisor) | Apple |
| `$0010`–`$001F` | Reserved third-party block | A2PRO |
| `$0020` | RAMFast SCSI interface supervisor | Jawaid Bazyar (23 Sep 1993) |
| `$0021` | Serial Communications Manager (third-party) | Jawaid Bazyar (23 Sep 1993) |

## Apple Drivers

### SCC Manager ($0001)

**AppleTalk / serial supervisory driver.**

The SCC is the Zilog Z8530 Serial Communications Controller, the IIgs's built-in
serial-and-networking chip. It provides two independent channels, exposed at the
back panel as:

- **Port 1** — the Printer port. This is Channel A, and it is the default path for
  LocalTalk / AppleTalk networking.
- **Port 2** — the Modem port. This is Channel B.

Because there is only one SCC register set on the motherboard, GS/OS lets exactly one
owner drive it at a time. The SCC Manager arbitrates between:

- AppleTalk, which takes Port 1 for LocalTalk by default
- Serial device drivers (modem, printer, and direct serial clients)

While AppleTalk is running it holds its port through the SCC Manager, keeping serial
drivers from stepping on network traffic. LocalTalk itself runs at 230.4 kbps over
the SCC serial hardware; EtherTalk is a different story entirely — it lives on
separate third-party Ethernet cards and does not go through this driver.

The SCC Manager is a single-module driver, assembled from one 65816 source and linked
to the standard `$BB` / `$0140` supervisory packaging.

**Hardware:** Zilog Z8530 SCC register block at **$C038–$C03B**. The two channels are
interleaved so that Channel B lands on the even (lower) pair of addresses and Channel A
on the odd (upper) pair — the reverse of the port numbering, which is a frequent source
of confusion:

| Address | Equate | Channel | Port | Register |
|---------|--------|---------|------|----------|
| `$C038` | `SCCBREG`  | Channel B | Port 2 (Modem)   | command / control |
| `$C039` | `SCCAREG`  | Channel A | Port 1 (Printer) | command / control |
| `$C03A` | `SCCBDATA` | Channel B | Port 2 (Modem)   | data |
| `$C03B` | `SCCADATA` | Channel A | Port 1 (Printer) | data |

The command/control register of each channel carries the write-register pointer and the
RR0/WR0 status-and-command traffic; the data register carries the byte stream. Because
the two SCC channels share one command port each but the internal write registers are
addressed indirectly (write the register number to the command port, then the value),
the SCC Manager must serialize even single register pokes. Port 1 (Printer, Channel A)
is the LocalTalk / AppleTalk default; Port 2 (Modem) is Channel B.

### SCSI Manager ($0002)

**SCSI-bus supervisory driver.**

The SCSI Manager owns the NCR 5380 SCSI controller found on the Apple IIgs
High-Speed SCSI card (typically installed in slot 7). It serializes bus access for
every SCSI device driver above it:

- Hard-disk drivers
- CD-ROM drivers
- Tape drives
- Scanners
- Any other SCSI peripheral driver

A device driver reaches the manager through a SCSI Manager call buffer carried in its
Device Information Block (at DIB offset `$7A`), passing a SCSI command packet
(standard 6- or 10-byte CDB), a data-control block, transfer length, timeout, and a
completion routine.

**Important:** the Apple High-Speed SCSI card is a DMA design on the IIgs. Rather than the
CPU copying each byte, the card moves NCR 5380 transfers into system RAM through a DMA path
(the driver's "pseudo-DMA" and, later, System-RAM-DMA modes). That DMA is the root of the
card's memory-card compatibility constraints — because it writes directly into system
memory, it depends on RAM-expansion hardware that honors DMA — and the manager's bus timing
and arbitration remain the difference between reliable and corrupt transfers.

The SCSI Manager is the larger of the two Apple supervisory drivers. Its build recipe
(`make.SCSImanager`) assembles eleven `SCSIM.*` source modules — each built against the
shared `SCSIM.Equates` plus the common equates (`common.equ.src`, `driver.equ.src`,
`hw.equ.src`) — and links them, in this order, into one `$BB` / `$0140` driver:

| Module | Role |
|--------|------|
| `SCSIM.Header`     | Driver header / SIB and version info |
| `SCSIM.History`    | In-source change log (May 1988 – Jan 1991) |
| `SCSIM.Variables`  | Global variables and data structures |
| `SCSIM.Entry`      | Entry point and call dispatch |
| `SCSIM.Startup`    | SCSI-bus initialization (STARTUP / call 0) |
| `SCSIM.Shutdown`   | Cleanup and bus release (SHUTDOWN / call 1) |
| `SCSIM.Req.Devs`   | Device-discovery request handling (ReqDevs) |
| `SCSIM.Claim.Devs` | Device claiming / releasing (ClaimDevs) |
| `SCSIM.IO.Calls`   | SCSI command execution (IO) |
| `SCSIM.Mgmnt`      | Bus-management functions |
| `SCSIM.Misc`       | Utility functions |

The makefile records the driver as created 13 June 1989 and last modified 29 August
1989.

**Hardware:** NCR 5380 SCSI controller on the Apple High-Speed SCSI card.

## A2PRO Allocation Block ($0010–$001F)

This sixteen-entry range was handed as a whole to A2PRO — Apple II Programmers, the
developer roundtable on GEnie — for sub-allocation to third-party hardware developers
who needed a supervisory ID. Individual assignments inside the block were tracked by
the A2PRO group rather than by Apple.

## Third-Party Drivers

### RAMFast SCSI Interface ($0020)

**Hardware by CV Technologies / Sequential Systems.**

The RAMFast was a high-performance third-party SCSI card. What set it apart:

- A dedicated 65C816 processor on the card itself
- Up to 1 MB of onboard cache RAM
- Substantially faster throughput than Apple's SCSI card

Its onboard processor effectively made it a SCSI coprocessor rather than a bare
controller, and its host interface bore no resemblance to the Apple card's NCR 5380 —
so it required its own supervisory driver rather than sharing the SCSI Manager.

**Registered by:** Jawaid Bazyar (23 September 1993).

### Serial Communications Manager ($0021)

**Third-party serial supervisor.**

A third-party serial-communications manager offering port management beyond the
built-in SCC Manager. Anticipated uses included:

- Multi-port serial-card support
- Higher-level serial-protocol handling
- SLIP / PPP for early Internet connectivity

**Registered by:** Jawaid Bazyar (23 September 1993).

Bazyar is also well known for GNO/ME, the Unix-like multitasking environment for the
Apple IIgs (shell, pipes, and TCP/IP), which frames the serial and networking work
these IDs supported.

## Historical Context

The Supervisory Driver ID list was one of the developer registries kept by
Dave Lyons of Apple II Developer Technical Support and circulated to developers
through the A2PRO roundtable on GEnie. As Apple wound down its direct Apple II
developer support, A2PRO took over as the community's third-party ID-allocation
authority, which is why the `$0010`–`$001F` block is theirs to sub-assign.

- **Registry keeper:** Dave Lyons (Apple II Developer Technical Support)
- **Registry opened:** 22 September 1993
- **RAMFast ($0020) and serial ($0021) registered:** 23 September 1993
- **Last recorded revision:** 30 March 1995 (added the `$0010`–`$001F` A2PRO block)
- **A2PRO contact:** Tim Tobin / Lunatic Bruce E'Sex (a2pro@genie.geis.com)

Engineer attribution, honored as historical fact: the SCSI Manager traces to GAA
(1988); the SCC / AppleTalk supervisory work to TGH, MSD, and DAL (1988–1993). The
AppleTalk driver carried a "removed supervisor calls" revision dated 15 December 1988,
marking where its dependence on these supervisory entry points was reworked.

## Related GS/OS Facilities

- **Device Dispatcher** (`dev_dispatcher`, `$01FC00`) — routes ordinary device-driver
  calls; the supervisory table is built alongside it at boot.
- **Supervisory dispatch vector** (`sup_drvr_disp`, `$01FCA4`) — the single entry
  every supervisory-driver call passes through.
- **install_driver** (`$01FCA8`) — installs a loaded driver.
- **Device drivers** — the disk, serial, and network stacks whose calls a supervisory
  driver arbitrates.
- **AppleTalk / serial firmware** — cooperates with the SCC Manager for port ownership.

## Usage Notes

1. **Keep IDs low.** Table space scales with the index range, so allocate from the
   bottom and do not reach for a high number without cause.

2. **Add a supervisory driver only when the hardware is shared.** If several device
   drivers must reach the same chip (as with SCSI or the SCC), a supervisory driver is
   the mechanism that coordinates them; a driver that owns its hardware outright does
   not need one.

3. **Register through A2PRO.** Third-party developers should draw from the
   A2PRO-managed `$0010`–`$001F` block or request an individual allocation.

4. **Mind DMA on SCSI.** The IIgs High-Speed SCSI card transfers by DMA into system RAM,
   which is the source of its memory-card compatibility constraints; the SCSI Manager must
   still ride the bus timing and arbitration carefully.

5. **LocalTalk versus EtherTalk.** The SCC Manager covers LocalTalk (230.4 kbps over
   the SCC serial hardware). EtherTalk rides separate Ethernet hardware and its own
   driver infrastructure, outside this registry.

## Technical Notes

- Supervisory-driver dispatch routines are held in a table of 8-byte entries indexed
  by ID, built at boot next to the Device Dispatcher and allocated from bank-0 memory
  via `alloc_seg`.
- The practical index ceiling is not published but appears to sit near 1024 entries.
- A supervisory driver is a `$BB` / `$0140` load file whose SIB header carries its ID,
  version (`$1000` = 1.0), name, and characteristics; call 0 is always STARTUP and
  call 1 is always SHUTDOWN.
- The busy gate is a hard re-entrancy fence: a second entry while a call is in flight
  returns a busy error and leaves the transport untouched, which is what protects an
  in-progress transaction from a desk accessory.
- Dispatch is bounds-checked against `max_cmd`; an out-of-range call number is an error
  return, never a wild jump.
- Restartable drivers (`characteristics` bit 15) save and restore their private zero
  page across an OS-switch, preserving live device-table and channel state.
- The RAMFast's onboard 65C816 made it, in effect, a SCSI coprocessor.
- GNO/ME supplied Unix-like facilities — a shell, pipes, and TCP/IP — on the IIgs.

## Provenance and basis

The facts recorded here — ROM and RAM addresses, tool/type/error/request numbers, version
numbers, release dates, and the names of the Apple engineers who wrote this software — are not
copyrightable, and are set down with honored attribution to their Apple development-era origin
(long-abandoned Apple IIgs system software, ~1986–1993). The wording, structure, and descriptions
throughout are our own.

Numeric addresses and constants that also appear in our own in-tree ROM disassembly tables (under
`docs/rom/bank_*/` and the GS/OS equate tables under `docs/api/gsos/`) are corroborated there and
cited to those tables. Everything else — registry entries, version timelines, engineer rosters, and
descriptive context — is honored historical attribution to Apple's development-era documentation,
re-authored here in our own words rather than recovered from disassembly.

The GS/OS system-service vectors named here — `dev_dispatcher` (`$01FC00`), `alloc_seg` (`$01FC1C`),
`release_seg` (`$01FC20`), `sys_death` (`$01FC44`), `sup_drvr_disp` (`$01FCA4`), and `install_driver`
(`$01FCA8`) — are corroborated in `docs/api/gsos/FSTs/FSTs.md`, and the Z8530 SCC command/data
register addresses `$C038`–`$C03B` in `docs/rom/bank_ff/components/Serial/EQUATES.md`.
