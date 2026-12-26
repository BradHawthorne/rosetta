# prim.io.boot_code_rotadd_cksum — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.boot_code_rotadd_cksum`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.boot_code_rotadd_cksum -- CANONICAL SPEC (the Inside-Mac-V boot-driver rotate-add checksum)

**CANONICAL PRIMITIVE:** `prim.io.boot_code_rotadd_cksum`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Advanced Disk Utility DrvrCksum. Owned-redrawn.
> Compute the boot-code checksum a Macintosh boot ROM verifies (Inside Macintosh Vol V, p.580): a 16-bit
> running sum where each source byte is added in, then the sum is rotated left feeding its old high bit back
> into the new low bit -- so every bit position participates. A final sum of 0 is reported as $FFFF (so a
> valid driver never checksums to 0, the 'no checksum' sentinel). No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

1. sum = 0.
2. for each byte of the driver image (driverSize bytes): take the low byte (mask $00FF), ADD it to sum; then ASL sum (shift the high bit into carry, a 0 into bit 0); then ADC #0 (copy the carried-out high bit back into bit 0) -- the add-then-rotate-with-carry-feedback step.
3. after all bytes: if sum == 0, set sum = $FFFF (a 0 checksum is converted to all-ones -- 0 is the 'unchecksummed' sentinel, so a real driver must never report 0).
4. the result is the 16-bit checksum (stored into the boot-driver descriptor in Mac byte order by the caller).

The driver's own checksum field must be ZEROED before computing (so the field does not checksum itself) -- the caller handles this; the routine computes over the (zeroed-field) image.

## DATA MODEL

- the driver image (a byte buffer) + its size.
- the 16-bit running sum (result).
- the boot-driver descriptor's checksum field (the result is stored there, byte-swapped to Mac order).

## INVARIANTS

- the step is ADD-then-ROTATE-with-carry-feedback (lda byte / adc sum / asl / adc #0) -- not a plain sum; the rotate spreads every byte across all 16 bits (the Inside-Mac-V algorithm exactly; a plain sum would not match a Mac's verification).
- a final sum of 0 becomes $FFFF -- 0 is the reserved 'no checksum present' value, so a real boot driver can never checksum to 0.
- only the low byte of each fetched word participates (the image is walked byte-wise via a word fetch + mask).
- the checksum field in the image is zeroed before the compute (the field cannot checksum itself) -- a precondition the caller enforces.
- the size passed is the BYTE size of the boot code (the caller derives it from the descriptor's boot-size field, taking the swapped high word for Mac order).

## EVIDENCE

OS.aii DrvrCksum: `DoCksum stz <Cksum ... CkLoop lda [drvr_ptr],y / and #$00FF / clc / adc <Cksum / asl a / adc #$0000 / sta <Cksum / iny / dex / bne CkLoop` (the add-rotate-feedback loop), `CkDone lda <Cksum / bne exit / dec <Cksum` (the 0 -> $FFFF conversion). The header comment cites 'page 580 of Inside Macintosh Volume V'. SetParts calls it as `pmBootCkSum := SwapLong(DrvrCksum(...))` over the boot-size high word.

## PROVENANCE

GS/OS 6.0.1 Advanced Disk Utility OS.aii DrvrCksum (Monte Benaresh, after Inside Macintosh Vol V p.580). (C) Apple 1987-92. occ. 1; cross-leg = any Mac-compatible disk-image writer. MODE-S; no Apple code copied.

## IMPL (LAYER 2)

asm: a macro `_BootCksum &imgPtr,&byteSize -> sum` that runs the add-then-asl-then-adc#0 step per byte and converts a 0 result to $FFFF. Tests: a double-expansion + a behavioral case (a known image checksums to the IM-V value; a 0-result image becomes $FFFF).

---
