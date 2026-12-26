# SmartPort Equates Reference

| Property | Value |
|----------|-------|
| Component | SmartPort Equates Reference |
| Location | Bank $FF |
| Address Range | $FF5600 - $FF63FF |
| Size | 3,584 bytes |


## Purpose

This file documents `equates.aii`, the master constants/definitions file for the Apple IIGS SmartPort firmware driver. It defines all hardware registers, protocol constants, data structures, and error codes used for CBus serial communication with intelligent peripherals (hard drives, UniDisk 3.5", RAM/ROM disks).

---

## Overview

The equates are organized into these functional groups:

1. **ProDOS/SmartPort identification bytes** -- ROM card-detect signatures
2. **Zero-page workspace** -- temporary storage for packet processing
3. **Screenhole storage** -- persistent driver state in bank $E1
4. **System save RAM** -- register preservation areas
5. **Hardware registers** -- IWM, CYA, STATE, SHADOW, SLTROMSEL
6. **CBus protocol constants** -- packet markers, timeouts, retry counts
7. **Command and error codes** -- SmartPort MLI interface definitions

---

## Zero-Page Layout (SMART_ZPAGE at $40-$62)

The 65816 direct-page workspace used during command processing. Fast addressing via DP-relative modes.

| Offset | Label | Size | Purpose |
|--------|-------|------|---------|
| $40 | `CHECKSUM` | 1 | Running XOR checksum for packet verification |
| $41 | `TOPBITS` | 1 | MSB collector for group-of-7 encoding |
| $42 | `EXTBUFF` | 3 | 24-bit extended buffer pointer (lo/hi/bank) |
| $45 | `CMDCODE` | 1 | ProDOS command byte (0=status, 1=read, 2=write, 3=format) |
| $46 | `CMDUNIT` | 1 | Target unit number (1-based) |
| $47 | `CMDBUFFERL` | 1 | Buffer address low byte |
| $48 | `CMDBUFFERH` | 1 | Buffer address high byte |
| $49 | `CMDBLOCKL` | 1 | Block number low byte |
| $4A | `CMDBLOCKH` | 1 | Block number high byte |
| $4B | `CMDBLOCKS` | 1 | Block number bank byte (24-bit) |
| $4C | `CMDSPARE1` | 1 | Reserved |
| $4D | `CMDSPARE2` | 1 | Reserved |
| $4E | `GRP7CTR` | 1 | Group-of-7 decode position counter |
| $4F | `ODDBYTES` | 1 | Remaining bytes after last complete group |
| $50 | `NEXT1` | 1 | Aliases: STATBYTE, BYTECOUNT low, RCVBUF start |
| $51 | `NEXT2` | 1 | Aliases: AUXTYPE, BYTECOUNTH |
| $52 | `NEXT3` | 1 | Alias: RPACKETTYPE ($81=status, $82=data) |
| $53 | `NEXT4` | 1 | Alias: DEVICEID (source device) |
| $54 | `NEXT5` | 1 | Alias: HOSTID (destination) |
| $55-56 | `POINTER` | 2 | General 16-bit pointer |
| $57-5A | `BUFFER` | 4 | Primary 24-bit buffer pointer |
| $5B-5E | `BUFFER2` | 4 | Secondary buffer pointer (alias: AUXPTR) |
| $5F | `TEMP/TBODD` | 1 | Temporary / odd-byte encode scratch |
| $60 | `UNIT` | 1 | Current target unit number |
| $61 | `WPACKETTYPE` | 1 | Outgoing packet type byte |
| $62 | *(padding)* | 1 | Pads to end of reserved $40-$62 range |

Derived constants: `PLENGTH` = 8 (RCVBUF - CMDCODE), `EPLENGTH` = 11 (PLENGTH + 3).

---

## Screenhole Storage ($E10FB0-$E10FCF)

Persistent state preserved across calls. Relocated from Apple IIe text-page screen holes.

| Address | Label | Size | Purpose |
|---------|-------|------|---------|
| $E10FB0 | `PROFLAG` | 1 | Protocol mode: bit7=ProDOS mode, bit6=boot path |
| $E10FB1 | `RETRY` | 1 | General bus retry counter |
| $E10FB2 | `SHTEMP1` | 1 | Scratch byte |
| $E10FB3 | `RETRY2` | 1 | Secondary (inner) retry counter |
| $E10FB4 | `SHTEMPX` | 1 | Saved X register |
| $E10FB5 | `SHTEMPY` | 1 | Saved Y register |
| $E10FB6 | `POWER1` | 1 | Cold-boot signature byte 1 (=$A5) |
| $E10FB7 | `POWER2` | 1 | Cold-boot signature byte 2 (=$A5) |
| $E10FB8 | `NUMDEVICES` | 1 | Count of devices found on bus |
| $E10FB9 | `SVBCL` | 1 | Saved byte-count low |
| $E10FBA | `SVBCH` | 1 | Saved byte-count high |
| $E10FBB | `ASSIGNFLG` | 1 | AssignID mode flag |
| $E10FBC | `RAMUNIT` | 1 | RAM disk unit number |
| $E10FBD | `ROMUNIT` | 1 | ROM disk unit number |
| $E10FBE | `DUMBUNIT` | 1 | First Disk II (dumb) unit |
| $E10FBF | `SMARTUNIT` | 1 | First SmartPort (intelligent) unit |
| $E10FC0 | `REMAP` | 4 | Logical-to-physical device remap table |
| $E10FC4 | *(expansion)* | 2 | Remap expansion (reserved) |
| $E10FC6 | `SAVROMSEL` | 1 | Saved SLTROMSEL ($C02D) value |
| $E10FC7 | `SAVSLTARB` | 2 | Saved slot arbiter state |
| $E10FC9 | `INTENBL` | 1 | Saved interrupt enable state |
| $E10FCA | `BRAMFLAG` | 1 | Cached battery RAM config byte |
| $E10FCB | `CMDRETRY` | 1 | Command-level retry counter |
| $E10FCC | `CYASAVE` | 1 | Saved CYA register (speed) |
| $E10FCD | `ACCESSFLG` | 2 | Per-device access flags |
| $E10FCF | *(spare)* | 1 | Reserved |

---

## IWM Hardware Registers ($C0E0-$C0EF for slot 6)

Base address: `IWM` = $C080 + slot*16. For SmartPort on slot 5: $C0D0. For Disk II on slot 6: $C0E0.

| Offset | Label | Read/Write | SmartPort Function |
|--------|-------|-----------|-------------------|
| +0 | `REQCLR` | W | Clear REQ line (release request) |
| +1 | `REQSET` | W | Set REQ line (assert request to device) |
| +2 | `CA1CLR` | W | Clear CA1 control line |
| +3 | `CA1SET` | W | Set CA1 control line |
| +4 | `CA2CLR` | W | Clear CA2 control line |
| +5 | `CA2SET` | W | Set CA2 control line |
| +6 | `LSTRBCLR` | W | Clear latch strobe (data strobe off) |
| +7 | `LSTRBSET` | W | Set latch strobe (data strobe on) |
| +8 | `MONCLR` | W | Motor off / deselect drive |
| +9 | `MONSET` | W | Motor on / select drive |
| +10 | `ENABLE1` | W | Select Drive 1 |
| +11 | `ENABLE2` | W | Select Drive 2 / enter SmartPort mode |
| +12 | `L6CLR` | R | Read serial data input (Q6 low) |
| +13 | `L6SET` | W | Load write shift register (Q6 high) |
| +14 | `L7CLR` | R | Read BSY line / enter read mode (Q7 low) |
| +15 | `L7SET` | W | Enter write mode / send data (Q7 high) |

IWM mode register value `IWMMODE` = $07: timer disabled, async, latched.

---

## System Registers

### CYAREG ($C036) -- System Configuration
```
  Bit 7: System speed (1=fast 2.8MHz, 0=slow 1MHz)
  Bit 4: Shadow all RAM (1=enable)
  Bits 3-0: Motor detect per slot (read-only, 1=motor on)
    Bit 3=Slot 7, Bit 2=Slot 6, Bit 1=Slot 5, Bit 0=Slot 4
```
SmartPort forces slow (1MHz) mode during bus I/O for timing accuracy.

### STATEREG ($C068) -- Memory State (read-only)
```
  Bit 7: ALTZP (aux zero page/stack)     Bit 3: RDROM (ROM in $D000-$FFFF)
  Bit 6: PAGE2 (display page 2)          Bit 2: BANK2 (LC bank 2)
  Bit 5: RAMRD (reads from aux)           Bit 1: ROMBANK
  Bit 4: RAMWRT (writes to aux)           Bit 0: INTCXROM
```

### SLTROMSEL ($C02D) -- Slot ROM Select
Bits 1-7 correspond to slots 1-7. 0 = internal ROM visible; 1 = external card ROM.

### SHADOW ($C035) -- Shadow Register
Controls memory shadowing (bank $01+ writes mirrored to bank $00/$01 for Mega II display).

---

## CBus Protocol Constants

| Constant | Value | Description |
|----------|-------|-------------|
| `PACKETBEG` | $C3 | Start-of-packet sync mark |
| `PACKETEND` | $C8 | End-of-packet mark |
| `CMDMARK` | $80 | Command packet type (host-to-device) |
| `STATMARK` | $81 | Status response packet (device-to-host) |
| `DATAMARK` | $82 | Data payload packet (device-to-host, 512 bytes) |
| `CMDLENGTH` | 9 | Fixed command packet size (bytes) |
| `BSYTO1` | 50 | BSY timeout before send (~550us) |
| `BSYTO2` | 10 | BSY timeout after send (~120us) |
| `STATMTO` | 30 | Max bytes to scan for status mark |
| `RC1` | 1000 | Command retries (~1 second total) |
| `RC2` | 5 | Data packet retries |

---

## SmartPort Commands

| Code | Label | Description |
|------|-------|-------------|
| $00 | `STATUSCMD` | Get device status / block count / info |
| $01 | `READCMD` | Read 512-byte block |
| $02 | `WRITECMD` | Write 512-byte block |
| $03 | `FORMATCMD` | Format device media |
| $04 | `CONTROLCMD` | Device-specific control |
| $05 | `INITCMD` | Initialize device / assign unit |
| $0A | `SETFMTCMD` | Set format parameters |
| $0B | `GETFMTCMD` | Get format parameters |
| $0C | `RAWRDCMD` | Raw (uncooked) read |
| $0D | `TNRFLAGCMD` | Type/Name/Resource flags |

Status sub-codes: 0=device status, 1=get DCB, 2=newline status, 3=device info.

---

## Error Codes

**Bus-level errors** (bit flags, OR-able):

| Bit | Label | Meaning |
|-----|-------|---------|
| 0 | `NOANSWER` | Device never responded |
| 1 | `NOMARK` | Sync mark not found |
| 2 | `WASRESET` | Device was reset |
| 3 | `BYTECMP` | Echo compare failed |
| 4 | `CSUMERR` | Checksum mismatch |
| 5 | `NOPACKEND` | End mark missing |
| 6 | `BUSHOG` | Device holding BSY too long |

**Command-level errors** (status byte, bits 5-0):

| Code | Label | Meaning |
|------|-------|---------|
| $01 | `BADCMD` | Unsupported command |
| $04 | `BADPCNT` | Wrong parameter count |
| $06 | `BUSERR` | Bus communication failure |
| $11 | `BADUNIT` | Invalid unit number |
| $21 | `BADCTL` | Bad control code |
| $22 | `BADCTLPARM` | Bad control parameter |
| $27 | `IOERROR` | General I/O error |
| $28 | `NODRIVE` | No drive connected |
| $2B | `WRITEPROT` | Write protected |
| $2D | `BADBLOCK` | Invalid block number |
| $2F | `OFFLINE` | Media not inserted |

Bit 6 (`SOFT` = $40) marks recoverable errors; host should retry.

---

## Memory Map

```
Bank $00                        Bank $E1                     Bank $FF
+-----------+                   +------------+               +-----------+
| $0040-62  | SMART_ZPAGE       | $E102C0    | BRAM buffer   | $FFE000+  | SmartPort
| (DP temps)|                   | (256 bytes)|               | ROM code  |
+-----------+                   +------------+               +-----------+
| $0100     | Stack             | $E10FB0-CF | Screenhole    |
+-----------+                   | (persistent|               |
| $07F8     | MSLOT             |  state)    |               |
+-----------+                   +------------+               |
                                | $E114E2    | SYSSAVRAM(48) |
I/O Space ($C000-$C0FF)        | $E11512    | FWSAVRAM (48) |
+---------------------------+   | $E11542    | ENVSAV   (8)  |
| $C02D  SLTROMSEL          |   +------------+               |
| $C031  DISKREG            |                                |
| $C035  SHADOW             |   IWM (slot 5 = $C0D0)        |
| $C036  CYAREG             |   IWM (slot 6 = $C0E0)        |
| $C068  STATEREG           |                                |
| $C0D0-DF IWM slot 5 regs  |                                |
| $C0E0-EF IWM slot 6 regs  |                                |
| $CFFF  CLEARIOROMS        |                                |
+---------------------------+                                |
```

---

## Packet Formats

### Command Packet (Host → Device)

```
Byte  Field         Value/Description
────  ────────────  ─────────────────────────────────────
  0   Sync          $C3 (PACKETBEG) - start of packet
  1   Type          $80 (CMDMARK) - command packet
  2   Device ID     Target device (1-7)
  3   Command       $00-$0D command code
  4   Param 1       Unit number
  5   Param 2       Buffer address low
  6   Param 3       Buffer address high
  7   Param 4       Block number low
  8   Param 5       Block number high / extension
  9   Checksum Hi   XOR of bytes 2-8, bits 7,5,3,1
 10   Checksum Lo   XOR of bytes 2-8, bits 6,4,2,0
 11   End           $C8 (PACKETEND) - end of packet
```

### Status Response Packet (Device → Host)

```
Byte  Field         Value/Description
────  ────────────  ─────────────────────────────────────
  0   Sync          $C3 (PACKETBEG)
  1   Type          $81 (STATMARK) - status packet
  2   Source ID     Responding device
  3   Status        Error code (0 = success)
  4   Data 1        Block count low (status $00)
  5   Data 2        Block count high
  6   Data 3        Status flags
  7   Checksum Hi   XOR checksum high bits
  8   Checksum Lo   XOR checksum low bits
  9   End           $C8 (PACKETEND)
```

### Data Packet (Device → Host)

```
Byte    Field         Value/Description
──────  ────────────  ─────────────────────────────────────
   0    Sync          $C3 (PACKETBEG)
   1    Type          $82 (DATAMARK) - data packet
   2    Source ID     Responding device
 3-514  Data          512 bytes in groups of 7 (→ 587 encoded)
515-516 Checksum      XOR checksum (hi/lo)
  517   End           $C8 (PACKETEND)

Group-of-7 encoding:
  Raw:     B0 B1 B2 B3 B4 B5 B6 (7 bytes, 8 bits each)
  Encoded: T  b0 b1 b2 b3 b4 b5 b6 (8 bytes, 7 bits each OR $80)
           │  └──────────────────── Low 7 bits of each byte
           └── Top bits: bit6=B0[7], bit5=B1[7], ... bit0=B6[7]
```

### Timing Constants

```
Symbol    Value   Time @ 1MHz   Purpose
────────  ──────  ────────────  ────────────────────────────
BSYTO1    50      ~550µs        BSY timeout before send
BSYTO2    10      ~120µs        BSY timeout after send
STATMTO   30      ~30 bytes     Max scan for status mark
RC1       1000    ~1 second     Command retry limit
RC2       5       5 attempts    Data packet retry limit
```

---

## Cross-References

Other SmartPort source files that use these equates:

| File | Role |
|------|------|
| `SmartPort.aii` | Main driver: bus I/O, command dispatch, packet encode/decode |
| `C5XXcode.aii` | Slot 5 ROM ($C500-$C5FF): entry points, ProDOS interface |
| `C6XXcode.aii` | Slot 6 ROM ($C600-$C6FF): Disk II boot, SmartPort detection |
| `C6extnsn.aii` | Slot 6 extension: additional Disk II and SmartPort handlers |
| `SmartPort.make` | Build script linking all components |

These files `INCLUDE` or `LOAD` `equates.aii` to share the constant definitions.