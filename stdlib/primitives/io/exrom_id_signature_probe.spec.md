# prim.io.exrom_id_signature_probe -- CANONICAL SPEC (peripheral-presence detect by exact $Cn-ROM byte-vector match)

**CANONICAL PRIMITIVE:** `prim.io.exrom_id_signature_probe`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk5.25 (DISK][) driver startup hardware probe.
> Owned-redrawn. Confirms a specific peripheral CARD is physically present in a slot by reading its $Cn-page
> expansion ROM at Apple-fixed offsets and matching an exact identification byte VECTOR -- before driving any of
> the card's hardware. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A loadable driver supports MANY slots (this driver ships 14 DIBs = slots 1-7 x 2 drives). At STARTUP, before a
DIB is installed into the device list, the driver must verify the matching CARD is actually plugged into that
slot -- otherwise it would drive empty I/O space.

1. **build the $Cn base:** take the DIB's slot number, mask to 0-7, OR with $C001 to form the address $Cn01
   (the first ID byte). The $Cn page is the slot's 256-byte peripheral-card ROM window.
2. **match the byte VECTOR at fixed offsets:** read and compare a SEQUENCE of bytes at Apple-fixed $Cn offsets;
   ANY mismatch fails the probe immediately:
   - `$Cn01 == $20`  (the Pascal-1.1 / disk-controller signature byte)
   - `$Cn03 == $00`
   - `$Cn05 == $03`  (the generic/firmware-class byte)
   - `$CnFF == $00`  (the device-specific personality byte -- for DISK][ this distinguishes it from SmartPort/etc)
   The vector is read in 8-bit M; the offsets are NON-CONTIGUOUS and the values are exact.
3. **verdict:** all match -> hardware found, continue startup (install the VBL task, generate a unique name).
   any mismatch -> the driver returns a no-device / purge error so the device dispatcher SKIPS installing this
   DIB (the same skip mechanism a 'No Device Connected' $28 from a deeper drive-check would trigger).

The probe is PASSIVE and READ-ONLY: it touches only the $Cn ROM bytes, never a softswitch, so it cannot disturb
a card that is present nor a different card that happens to occupy the slot.

## DATA MODEL

the slot number (0-7, masked from the DIB slot field), the computed $Cn base, the fixed-offset/expected-value
ID vector (here {$01:$20, $03:$00, $05:$03, $FF:$00}), the no-device/purge error code.

## INVARIANTS

- the ID bytes sit at Apple-FIXED $Cn offsets ($Cn01/$Cn03/$Cn05/$CnFF for the Pascal-1.1 firmware protocol);
  the contract is positional and frozen by the platform, not by this driver.
- the match is an EXACT multi-byte VECTOR, not a single ID byte -- enough bytes to distinguish this peripheral
  PERSONALITY from every other card that uses the same $Cn protocol (the $CnFF byte is the personality discriminator).
- the probe is READ-ONLY on the $Cn ROM (no softswitch touched), so it is non-perturbing and safe to run on a
  populated OR empty slot.
- a mismatch is a CONDITION (skip this DIB), not an error to the caller -- the driver self-prunes per slot, so
  one driver file safely covers all slots and only the populated ones become live devices.
- this is the READ/CONSUMER side; prim.io.prodos_fw_signature is the firmware WRITE/PUBLISH side of the same
  positional contract.

## EVIDENCE

startup probe at AppleDisk5.25.src lines ~1456-1483: `ora #$C001` to build $Cn01, then sequential `lda >0,x` /
`cmp #$20` ($Cn01), `bne` ($Cn03==0), `cmp #$03` ($Cn05), `ldx #$FF` `beq` ($CnFF==0). On any mismatch `brl
no_disk2` -> `lda #drvr_no_dev / sec / rts` (purge the device). The platform offsets are the Pascal-1.1
peripheral-card firmware protocol. Dated context: the 7/31/91 GAB note added a deeper drive-presence check
returning $28 (later removed 8/12/92 DAL because it false-negatived), but the ROM signature probe itself is the
load-bearing presence gate that survived.

## PROVENANCE

GS/OS 6.0.1 AppleDisk5.25 driver startup -- Ray Montagne (RBM, initial 1987-88), Dave Lyons (DAL, the
drive-check removal 8/92 that left this as the sole gate). (C) Apple 1987-1992. occ. 1 in this piece. MODE-S;
no Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

asm/c: a `_probe_card_id` routine parameterized by {slot, (offset,expected)[] vector, fail-action}; reusable
for any Apple-II peripheral-presence detect. The exact-vector-at-fixed-offsets + self-prune-on-mismatch shape
generalizes; the {$01:$20,$03:$00,$05:$03,$FF:$00} vector is the DISK][ instance.


---
