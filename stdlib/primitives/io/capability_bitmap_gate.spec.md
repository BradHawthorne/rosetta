# prim.io.capability_bitmap_gate -- CANONICAL SPEC (the per-device command-support bitmap membership gate)

**CANONICAL PRIMITIVE:** `prim.io.capability_bitmap_gate`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 SCSI Main Driver capability check. Owned-redrawn.
> Decode a command number into (group-word offset, bit-in-word mask) and test that bit in the device's
> per-instance capability bitmap -- so a command a device does not implement is rejected BEFORE it is built.
> No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Each device carries an 8-group capability bitmap (8 longwords = 256 bits, one bit per possible command number 0..$FF) in its DIB, initialized per device type at assembly time. To gate command N:

1. extract the GROUP: the high nibble bits (bits 4..7) of N select one of 16 half-words; an offset table (bm_cmd_offset) maps that to the byte offset of the right group word within the DIB (group0..group7, low/high half each).
2. extract the BIT: the low nibble bits (bits 0..3) of N index a mask table (bm_cmd_mask) yielding the single-bit mask within that word (note the bit order is REVERSED -- command $x0 = bit 7, $x7 = bit 0, $x8 = bit 15, $xF = bit 8 -- matching the SCSI big-endian bit numbering).
3. AND the DIB's group word with the mask; non-zero = supported, zero = unsupported -> bad-command error.

The bitmap is per-INSTANCE (in the DIB), so a partition/device can advertise a different command set than the driver's default; the default_dib seeds it per device type (direct-access, CD, tape, scanner, ...), and 6.0.1 hard-coded the Apple CD-300's exact bitmap (DAL 15-Dec-92).

## DATA MODEL

- the capability bitmap: group0..group7 (8 longwords) in the DIB; bit (group*32 + reversed-bit-in-word) = command supported.
- bm_cmd_offset: 16 words mapping (cmd>>4) -> the group-word byte offset (low/high half-word).
- bm_cmd_mask: 16 words mapping (cmd&$0F) -> the reversed single-bit mask.

## INVARIANTS

- the bit order within a word is REVERSED (cmd $x0 = bit 7, ascending cmd = descending bit; $x8 = bit 15) -- matching SCSI's big-endian bit convention; the mask table encodes this, the decode must not assume natural order.
- the bitmap is per-DIB (per device/partition), seeded from the default_dib but overridable -- a device advertises its own command set.
- the gate runs BEFORE the packet is built (fail fast: an unsupported command never reaches translation/transport).
- a clear bit -> bad-command error (drvr_bad_code), distinct from a malformed request (drvr_bad_parm).

## EVIDENCE

SCSI Main Driver main_drvr: `and #bit_4+bit_5+bit_6+bit_7 / lsr*3 / tay / lda bm_cmd_offset,y / tay` (group offset), `and #bit_0..bit_3 / asl / tax / lda [dib_ptr],y / and bm_cmd_mask,x / bne @cmd_support` (bit test); bm_cmd_mask: `dc.w bit_7 (CMD $x0) ... dc.w bit_0 (CMD $x7) / dc.w bit_15 (CMD $x8) ... dc.w bit_8 (CMD $xF)` (the reversed order, commented). The default_dib group0..7 longwords per scsi_dtype; the CD-300 hard-code (DAL).

## PROVENANCE

GS/OS 6.0.1 SCSI Main Driver + default_dib bitmaps (Matt Gulick 1988; CD-300 bitmap DAL 15-Dec-92). (C) Apple 1988-93. occ. 1; cross-piece occ. = each SCSI device-type default_dib. MODE-S; no Apple code copied.

## IMPL (LAYER 2)

asm: a macro `_CmdSupported &dibPtr,&cmd# -> carry` that does the (group-offset, reversed-bit-mask) decode + the AND test; the offset/mask tables are data. Tests: a double-expansion + a behavioral case (supported bit -> ok; cleared bit -> bad-command; the reversed bit order verified at $x0/$x8 boundaries).

---
