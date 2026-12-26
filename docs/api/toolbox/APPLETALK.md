# AppleTalk Tool ($2A) - Complete Technical Reference

## Overview

| Property | Value |
|----------|-------|
| Component | AppleTalk Tool |
| Tool Number | $2A (42) |
| Location | Bank $FF, Offset $343A |
| ROM Versions | ROM01, ROM3 |
| Dependencies | Memory Manager ($02), Scheduler ($07) |
| Original Authors | Ed Lai, Greg Seitz (Apple Computer, 1986) |

## Purpose

The AppleTalk Tool provides the network protocol stack for LocalTalk networking on the Apple IIGS:
- **DDP (Datagram Delivery Protocol)** - Core packet delivery
- **NBP (Name Binding Protocol)** - Network name registration and lookup
- **RTMP (Routing Table Maintenance Protocol)** - Network routing information
- **Socket Management** - Network endpoint handling

## Historical Context

### AppleTalk: Zero-Configuration Networking

```
AppleTalk: Zero-Configuration Networking (1985)
════════════════════════════════════════════════════════════════

Before AppleTalk:
────────────────────────────────────────────────────────────────
  - Networks required expensive, complex hardware
  - Manual IP address configuration
  - Technical expertise needed for setup
  - No consumer-grade networking solution

AppleTalk Innovation:
────────────────────────────────────────────────────────────────
  - Zero configuration ("plug and play")
  - Automatic node addressing (no IP addresses needed!)
  - Built-in printer/file sharing discovery
  - Works over simple phone wire (LocalTalk)
  - Affordable for home/small office

   ┌─────────────────────────────────────────────────────────┐
   │  "Just plug in the cable and it works"                  │
   │                                                         │
   │  Mac ──────┬────────┬────────┬────────── LaserWriter   │
   │            │        │        │                          │
   │         IIGS     Mac SE   ImageWriter                   │
   │                                                         │
   │  All devices automatically find each other              │
   └─────────────────────────────────────────────────────────┘
```

### The Protocol Stack

```
AppleTalk Protocol Layers
════════════════════════════════════════════════════════════════

        Application Layer
              │
              ▼
    ┌─────────────────────────────────────────────────────────┐
    │  AFP (AppleTalk Filing Protocol) - File Sharing         │
    │  PAP (Printer Access Protocol) - Printing               │
    │  ZIP (Zone Information Protocol) - Network Zones        │
    └──────────────────────────┬──────────────────────────────┘
                               │
    ┌──────────────────────────▼──────────────────────────────┐
    │  ATP (AppleTalk Transaction Protocol) - Reliable Xfer   │
    │  NBP (Name Binding Protocol) - Name Registration        │
    │  RTMP (Routing Table Protocol) - Routing Updates        │
    └──────────────────────────┬──────────────────────────────┘
                               │
    ┌──────────────────────────▼──────────────────────────────┐
    │  DDP (Datagram Delivery Protocol) - Packet Delivery     │
    │      - Addressed by Network:Node:Socket                 │
    │      - Unreliable (like UDP)                            │
    │      - 586 bytes max payload                            │
    └──────────────────────────┬──────────────────────────────┘
                               │
    ┌──────────────────────────▼──────────────────────────────┐
    │  LAP (Link Access Protocol) - Hardware Interface        │
    │      - LocalTalk (230.4 Kbps serial)                    │
    │      - EtherTalk (10 Mbps Ethernet)                     │
    └─────────────────────────────────────────────────────────┘
```

## Architecture

### Memory Layout

```
AppleTalk RAM Usage (Bank $E1)
════════════════════════════════════════════════════════════════

$E1D000  ┌────────────────────────────────────────────────────┐
         │ ramdata - AppleTalk working memory                 │
         ├────────────────────────────────────────────────────┤
lapdest  │ Packet header information                          │
         │   lapdest  - Destination node                      │
         │   lapsrce  - Source node                           │
         │   lapprot  - LAP protocol type                     │
         ├────────────────────────────────────────────────────┤
ddphead  │ DDP header buffer (13 bytes)                       │
         ├────────────────────────────────────────────────────┤
thisnet  │ Network number (2 bytes)                           │
ourNode  │ This node's address (1 byte)                       │
abridge  │ Bridge node number (1 byte)                        │
         ├────────────────────────────────────────────────────┤
DDPRAM   │ DDP working area                                   │
         │   wddphead    - Write DDP header                   │
         │   wdlapcmnd   - LAP command                        │
         │   listentable - Socket listener table (512 bytes)  │
         │   dynamtable  - Dynamic socket table (512 bytes)   │
         ├────────────────────────────────────────────────────┤
NBPEnd   │ NBP (Name Binding Protocol) area                   │
         │   nbpwrarea   - NBP write parameters               │
         │   namelist    - Registered names linked list       │
         │   NBPTmCmd    - NBP timer command                  │
         └────────────────────────────────────────────────────┘
```

### AppleTalk Addressing

```
AppleTalk Address Format
════════════════════════════════════════════════════════════════

  Network:Node:Socket
     │      │     │
     │      │     └── Socket (1-254) - like a port number
     │      └──────── Node (1-254) - device on network
     └─────────────── Network (0-65534) - network segment

Examples:
  0:45:2     - Node 45, Socket 2 (DDP socket), local network
  1234:78:6  - Network 1234, Node 78, Socket 6

Special Values:
  Network 0     = Local network (no routing)
  Node 255      = Broadcast to all nodes
  Socket 0      = Invalid
  Socket 255    = Invalid

Reserved Sockets:
  1 = RTMP (Routing Table Maintenance Protocol)
  2 = NIS/NBP (Names Information Socket)
  4 = Echo
  6 = Zone Information Socket
```

## DDP (Datagram Delivery Protocol)

### Packet Formats

```
Short DDP Header (5 bytes) - Local Network Only
════════════════════════════════════════════════════════════════

Offset  Size  Field         Description
─────────────────────────────────────────────────────────────────
$00     2     length        Packet length (10-bit, network order)
$02     1     dstSocket     Destination socket number
$03     1     srcSocket     Source socket number
$04     1     protocol      DDP protocol type

Maximum data: 586 bytes


Long DDP Header (13 bytes) - Routable
════════════════════════════════════════════════════════════════

Offset  Size  Field         Description
─────────────────────────────────────────────────────────────────
$00     2     length        Packet length + hop count
$02     2     checksum      DDP checksum (0 = none)
$04     2     dstNet        Destination network number
$06     2     srcNet        Source network number
$08     1     dstNode       Destination node
$09     1     srcNode       Source node
$0A     1     dstSocket     Destination socket
$0B     1     srcSocket     Source socket
$0C     1     protocol      DDP protocol type

Maximum data: 586 bytes
```

### DDP Protocol Types

| Type | Protocol | Description |
|------|----------|-------------|
| 1 | RTMP | Routing Table Maintenance Protocol |
| 2 | NBP | Name Binding Protocol |
| 3 | ATP | AppleTalk Transaction Protocol |
| 4 | AEP | AppleTalk Echo Protocol |
| 5 | RTMP Request | RTMP data request |
| 6 | ZIP | Zone Information Protocol |
| 7 | ADSP | AppleTalk Data Stream Protocol |

## Function Reference

### Socket Management

#### OpenSocket

**Opens a DDP socket for receiving packets.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: OpenSocket                                                         │
│ Purpose:  Open a socket and register a packet listener                       │
├─────────────────────────────────────────────────────────────────────────────┤
│ Parameters:                                                                  │
│   CmOSKSkt ($04): Socket number (1-127 = well-known, 128-254 = dynamic)    │
│                   0 = system assigns dynamic socket                          │
│   CmOSKLst ($05): Pointer to listener routine (long)                        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Returns:                                                                     │
│   Error code at offset $02                                                   │
│   If dynamic, assigned socket at CmOSKSkt                                   │
├─────────────────────────────────────────────────────────────────────────────┤
│ Socket Ranges:                                                               │
│   1-127:   Well-known sockets (application must specify)                    │
│   128-254: Dynamic sockets (system can assign)                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:                                                                      │
│   $0301 (tablefull)  - No more socket slots available                       │
│   $0302 (socketopen) - Socket already in use                                │
│   $0304 (badsocket)  - Invalid socket number (0 or 255)                     │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### CloseSocket

**Closes a DDP socket.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: CloseSocket                                                        │
│ Purpose:  Close socket and unregister listener                               │
├─────────────────────────────────────────────────────────────────────────────┤
│ Parameters:                                                                  │
│   CmClsSkt ($04): Socket number to close                                    │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:                                                                      │
│   $0302 (scktnotopen) - Socket was not open                                 │
│   $0304 (badsocket)   - Invalid socket number                               │
└─────────────────────────────────────────────────────────────────────────────┘
```

### DDP Operations

#### DDPWrite

**Sends a DDP datagram.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: DDPWrite                                                           │
│ Purpose:  Send a DDP packet to specified destination                         │
├─────────────────────────────────────────────────────────────────────────────┤
│ Parameters (Command List):                                                   │
│   CmChkSum  ($04): Checksum flag (0 = no checksum)                          │
│   CmDstNet  ($05): Destination network (2 bytes)                            │
│   CmDstNode ($07): Destination node (1 byte)                                │
│   CmDstSckt ($08): Destination socket (1 byte)                              │
│   CmSrcSckt ($09): Source socket (1 byte)                                   │
│   CmProtTyp ($0A): DDP protocol type (1 byte)                               │
│   CmWDS     ($0B): Write Data Structure pointer (long)                      │
├─────────────────────────────────────────────────────────────────────────────┤
│ Write Data Structure (WDS):                                                  │
│   Each entry: Length (2) + Pointer (4)                                      │
│   Terminated by $FFFF                                                        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Packet Routing:                                                              │
│   - DstNet = 0 or thisnet: Use short DDP (local)                            │
│   - DstNet ≠ thisnet: Use long DDP, send to bridge                          │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:                                                                      │
│   $0302 (scktnotopen) - Source socket not open                              │
│   $0304 (badsocket)   - Invalid socket (0 or 255)                           │
│   $0305 (largeDDP)    - Packet too large (>586 bytes)                       │
│   $0306 (nobridge)    - No bridge for remote network                        │
└─────────────────────────────────────────────────────────────────────────────┘
```

## NBP (Name Binding Protocol)

### Entity Names

```
NBP Entity Name Format
════════════════════════════════════════════════════════════════

  Object:Type@Zone
     │     │    │
     │     │    └── Zone name (or "*" for local zone)
     │     └─────── Type (e.g., "LaserWriter", "AFPServer")
     └───────────── Object name (e.g., "Marketing Printer")

Each field:
  - 1 byte length + up to 32 characters
  - Case insensitive matching
  - "=" wildcard matches any value

Examples:
  "LaserWriter Plus:LaserWriter@*"
  "=:AFPServer@Engineering"
  "John's Mac:Macintosh@*"
```

### NBP Functions

#### NBPRegister

**Registers a name on the network.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: NBPRegister                                                        │
│ Command:  $0E                                                                │
│ Purpose:  Register entity name for network visibility                        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Parameters:                                                                  │
│   CmEntAdr  ($08): Pointer to entity name (long)                            │
│   CmRegSkt  ($10): Socket to register with                                  │
│   CmSetIt   ($11): If nonzero, skip duplicate check                         │
│   CmTimOut  ($0C): Timeout per attempt (ticks)                              │
│   CmRetry   ($0D): Number of retries                                        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Process:                                                                     │
│   1. Validate entity name format                                            │
│   2. Check for duplicates on network (unless CmSetIt)                       │
│   3. Add to local name table                                                │
│   4. Name becomes visible to NBPLookup                                      │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:                                                                      │
│   $0401 (toomanynames) - Too many names registered on socket                │
│   $0402 (duplname)     - Name already exists on network                     │
│   $0406 (badName)      - Invalid entity name format                         │
│   $0407 (diffsckt)     - Socket mismatch                                    │
│   $0408 (manyNBP)      - NBP operation already in progress                  │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### NBPLookup

**Searches for entities on the network.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: NBPLookup                                                          │
│ Command:  $10                                                                │
│ Purpose:  Find entities matching name pattern                                │
├─────────────────────────────────────────────────────────────────────────────┤
│ Parameters:                                                                  │
│   CmEntAdr  ($08): Pointer to entity pattern (long)                         │
│   CmTimOut  ($0C): Timeout per attempt (ticks)                              │
│   CmRetry   ($0D): Number of retries                                        │
│   CmRsbSiz  ($10): Response buffer size (2 bytes)                           │
│   CmRsbAdr  ($12): Response buffer address (long)                           │
│   CmMaxrsp  ($16): Maximum responses wanted                                 │
├─────────────────────────────────────────────────────────────────────────────┤
│ Returns:                                                                     │
│   CmRspCnt  ($17): Number of responses received                             │
│   Buffer filled with NBP tuples                                             │
├─────────────────────────────────────────────────────────────────────────────┤
│ NBP Tuple Format (in response buffer):                                       │
│   Network (2) + Node (1) + Socket (1) + Enumerator (1) + Entity Name        │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:                                                                      │
│   $0404 (buffull) - Response buffer full                                    │
│   $0406 (badName) - Invalid search pattern                                  │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### NBPConfirm

**Confirms an entity still exists at specified address.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: NBPConfirm                                                         │
│ Command:  $11                                                                │
│ Purpose:  Verify entity exists at known address                              │
├─────────────────────────────────────────────────────────────────────────────┤
│ Parameters:                                                                  │
│   CmEntAdr   ($08): Pointer to entity name                                  │
│   CmCfmNet   ($10): Expected network number                                 │
│   CmCfmNode  ($12): Expected node number                                    │
│   CmCfmSckt  ($13): Expected socket number                                  │
├─────────────────────────────────────────────────────────────────────────────┤
│ Returns:                                                                     │
│   CmCfmActSkt ($14): Actual socket if confirmed                             │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:                                                                      │
│   $0403 (wrongName) - Entity not found at address                           │
│   $0407 (diffsckt)  - Entity at different socket                            │
└─────────────────────────────────────────────────────────────────────────────┘
```

#### NBPRemove

**Removes a registered name.**

```
┌─────────────────────────────────────────────────────────────────────────────┐
│ Function: NBPRemove                                                          │
│ Purpose:  Unregister entity name from network                                │
├─────────────────────────────────────────────────────────────────────────────┤
│ Parameters:                                                                  │
│   CmRmvEntity ($04): Pointer to entity name to remove                       │
├─────────────────────────────────────────────────────────────────────────────┤
│ Errors:                                                                      │
│   $0403 (wrongName) - Name not found in local table                         │
│   $0406 (badName)   - Invalid entity name                                   │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Error Codes

### DDP Errors ($03xx)

| Code | Name | Description |
|------|------|-------------|
| $0301 | tablefull | Socket table full |
| $0302 | scktnotopen | Socket not open |
| $0303 | socketopen | Socket already open |
| $0304 | badsocket | Invalid socket number (0 or 255) |
| $0305 | largeDDP | Packet exceeds maximum size |
| $0306 | nobridge | No bridge to remote network |

### NBP Errors ($04xx)

| Code | Name | Description |
|------|------|-------------|
| $0401 | toomanynames | Too many names on socket |
| $0402 | duplname | Duplicate name on network |
| $0403 | wrongName | Name not found |
| $0404 | buffull | Response buffer full |
| $0406 | badName | Invalid entity name format |
| $0407 | diffsckt | Socket number mismatch |
| $0408 | manyNBP | NBP operation already in progress |
| $0409 | NBPaborted | NBP operation was cancelled |
| $040A | BadParamBlock | Invalid parameter block |

## Usage Examples

### Opening a Socket and Sending Data

```asm
;═══════════════════════════════════════════════════════════════════════════
; Open a socket and send a DDP packet
;═══════════════════════════════════════════════════════════════════════════

; Command block for OpenSocket
OpenCmd     DC.W    OpnSktCmd       ; Open socket command
            DC.W    0               ; Result
            DC.B    0               ; Socket (0 = dynamic)
            DC.L    MyListener      ; Packet listener

; Open a dynamic socket
OpenMySocket:
            ldx     #OpenCmd
            ldy     #^OpenCmd
            jsr     ADispatch
            lda     OpenCmd+2       ; Check result
            bne     @Error
            lda     OpenCmd+4       ; Get assigned socket
            sta     MySktNum
            rts

; Send a packet
SendPacket:
            ; Set up command block
            lda     #0              ; No checksum
            sta     CmdBlock+CmChkSum
            stz     CmdBlock+CmDstNet   ; Local network
            lda     DestNode
            sta     CmdBlock+CmDstNode
            lda     DestSocket
            sta     CmdBlock+CmDstSckt
            lda     MySktNum
            sta     CmdBlock+CmSrcSckt
            lda     #2              ; Protocol type (NBP)
            sta     CmdBlock+CmProtTyp
            lda     #WriteDS
            sta     CmdBlock+CmWDS
            lda     #^WriteDS
            sta     CmdBlock+CmWDS+2

            ; Call DDPWrite
            ldx     #CmdBlock
            ldy     #^CmdBlock
            jsl     DDPWrite
            rts

; Write Data Structure
WriteDS     DC.W    DataLen         ; Length of data
            DC.L    MyData          ; Pointer to data
            DC.W    $FFFF           ; End marker
```

### Registering a Network Name

```asm
;═══════════════════════════════════════════════════════════════════════════
; Register a name on the network
;═══════════════════════════════════════════════════════════════════════════

; Entity name: "My Service:MyType@*"
EntityName:
            DC.B    10              ; Object length
            DC.B    "My Service"
            DC.B    6               ; Type length
            DC.B    "MyType"
            DC.B    1               ; Zone length
            DC.B    "*"             ; Local zone

RegisterName:
            ; Set up NBP register command
            lda     #NBPREGN        ; $0E = register
            sta     NBPCmd+1
            lda     #EntityName
            sta     NBPCmd+CmEntAdr
            lda     #^EntityName
            sta     NBPCmd+CmEntAdr+2
            lda     MySktNum
            sta     NBPCmd+CmRegSkt
            stz     NBPCmd+CmSetIt  ; Check for duplicates
            lda     #60             ; 1 second timeout
            sta     NBPCmd+CmTimOut
            lda     #3              ; 3 retries
            sta     NBPCmd+CmRetry

            ldx     #NBPCmd
            ldy     #^NBPCmd
            jsl     NBPRegister

            ; Check result
            lda     NBPCmd+2
            bne     @Error
            rts
```

## Source Correlation

### Source File Mapping

| Component | Source File | Description |
|-----------|-------------|-------------|
| DDP Layer | `(toolbox source)` | DDPWrite, OpenSocket, CloseSocket |
| NBP Layer | `(toolbox source)` | NBPRegister, NBPLookup, NBPConfirm |
| RTMP | `(toolbox source)` | RTMPlisten, RTMPTimer |
| LAP Interface | `(toolbox source)` | Link Access Protocol |
| ATP Layer | `(toolbox source)` | Transaction Protocol |


## Cross-References

### Dependencies

| Tool | Purpose |
|------|---------|
| Memory Manager ($02) | Buffer allocation |
| Scheduler ($07) | Timer management for retries |

### Used By

| Component | Purpose |
|-----------|---------|
| File Sharing | AFP protocol over AppleTalk |
| Print Manager | PAP printer access |
| Chooser | Network device discovery |

## Validation Status

### ROM Version Comparison

| Feature | ROM01 | ROM3 |
|---------|-------|------|
| DDP Support | Yes | Yes |
| NBP Support | Yes | Yes |
| Long DDP | Yes | Yes |
| Max packet fix | No | Yes |

### Known Issues

- ROM01 has incorrect `maxDDPp1` constant (587 instead of 600)
- Fixed in ROM 2.0 and later

---

*Documentation Version: 1.0*
*Last Updated: 2026-02-01*
