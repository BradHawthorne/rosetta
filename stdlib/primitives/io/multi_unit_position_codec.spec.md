# prim.io.multi_unit_position_codec -- CANONICAL SPEC (interchangeable frames/time(MM:SS:FF base-75 BCD)/chapter position units)

**CANONICAL PRIMITIVE:** `prim.io.multi_unit_position_codec`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S distillation of the Media Control drivers + NDA. Owned-redrawn.
> A media POSITION is expressed in three interchangeable units selected by InChapters(1)/InFrames(2)/InTimes(3): a CHAPTER/track index, an absolute FRAME count, or a MM:SS:FF time. Time uses a BCD packed long (MM SS FF 00) at 75 frames per second (CD/laserdisc). The codec converts between them so the same StopAt/JogN/SearchTo/GetPosition call works in any unit.

## ALGORITHM (language-neutral, owned-redrawn)
- TIME <-> FRAMES: frames = ((MM*60)+SS)*75 + FF ; inverse: FF = frames % 75, then seconds = frames/75 -> SS = sec % 60, MM = sec / 60. The frame remainder uses the base-75 modular fixups `cmp #$75 / bcc / sbc #$75` (and the +-25 wrap when crossing a second in BCD).
- BCD <-> ASCII (CvtTime2ASCII): for each BCD byte, high nibble = (b>>4)|$30, low nibble = (b&$0F)|$30; emit MMSSFF as a 6-char string. Inverse (AddColons in the NDA) inserts ':' separators and right-justifies to a fixed field width.
- the address-type byte ($40 = absolute Min-Sec-Frame) tells the device the position is a time, vs a frame/chapter, when a command ships a position.

## DATA MODEL
- a position value: a long, interpreted per the unit selector (chapter#, frame#, or BCD MMSSFF00 time).
- the unit selector {InChapters=1, InFrames=2, InTimes=3}.
- the device address-type byte ($40 absolute time) embedded in play/search command blocks.

## INVARIANTS
- 75 frames = 1 second (CD/laserdisc) -- the modulus is base-75, NOT 100 or 60 (the BCD fixups subtract $75, not $100).
- TIME is carried as BCD (MM SS FF), so the ASCII codec is per-nibble | $30 -- not a binary radix_format.
- a 32-bit position compare is needed for zero-detection (the history notes a bug where only the low 16 bits were checked at min/sec=0).
- the unit selector is shared across drivers (the contract), so position math is transport-portable.
- chapter/track values display as 2 digits (the NDA's >99 mod-100 + 1-digit-pad fixes guard the display).

## EVIDENCE
CvtTime2ASCII at AppleCDSC.aii ~916-975 (per-nibble |$30 MMSSFF). The base-75 fixups at ~1257/1344/1450 (`cmp #$75`/`sbc #$75`). The address-type $40 in PlayAdrType/StopAt blocks. The history notes 'D24 MCJog returning $2612 for min,sec=0 -- was only checking low 16 bits' + the NDA chapter '>99 mod 100' fix.

## PROVENANCE
GS/OS 6.0.1 A.U.G/MediaCtl AppleCDSC.aii + MediaCtlNDA -- Dan Hitchens (DDH), 1989-1991. (C) Apple 1989-1991. occ. 2 (driver + NDA).

---
