# prim.io.synth_volume_name — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.synth_volume_name`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A DOS 3.3 volume identifies itself only by a 1-byte volume NUMBER, not a name — but GS/OS volumes need a name (the one the Finder/SCM shows). So the FST synthesizes a stable name from disk content: (1) CHECKSUM the first catalog sector — seed acc=0, walk words from offset $01FE down to $0000, eor each word into the accumulator, ROR the accumulator to scramble bits, and on a set sign bit eor #$7FFF (a content-dependent bit flip) — yielding a 16-bit checksum that is deterministic per disk image. (2) NAME = a constant alphabetic prefix ('DOS 3.3 v') copied char-by-char into the name buffer, then the low 11 bits of the checksum rendered as a DECIMAL number appended: a hand-rolled binary-to-BCD (repeatedly subtract 1000 counting hundreds-digit carries, then 100, then 10, emitting ASCII '0'+digit per place) gives a short numeric suffix. (3) Emit as a GS/OS g-STRING: write the chars, then back-patch the length word at the buffer head. The result is a human-readable, image-stable label (the same disk always gets the same name) without any stored volume-name field.

## DATA MODEL
inputs: the first catalog sector in gen_buf_ptr. outputs: a g-string at vol_name_ptr (length word + ASCII name). scratch: chksum (16-bit), bin_temp, bcd_result (long, 1 byte/decimal digit). name_tabl -> name1 = the 'DOS 3.3 v' alpha prefix (the historical Princeton dorm-name table was REMOVED 1/4/91 JEV, leaving the single prefix). alpha_len_limit caps the alpha part.

## INVARIANTS
- the name is DETERMINISTIC in disk content (the same image always yields the same name) — so a re-mount is stable; this is why a content checksum, not a counter, drives the suffix.
- the checksum walk is high-to-low ($01FE down to 0) over the directory sector words with the ror+conditional-eor scramble (a specific, reproducible hash, not a plain sum).
- only the low 11 bits of the checksum form the decimal suffix (and #$07FF) -> a bounded 0..2047 numeric tail.
- the result is a GS/OS g-string: the length word is back-patched AFTER the chars are written (sta (vol_name_ptr) with the final char count).
- error_priority is raised to $8000 immediately AFTER name generation — the FST now owns the volume, so any later error out-prioritizes a bounce (couples name-gen to the ownership transition).

## EVIDENCE
generate_name in the volume PROC: the @loop checksum (eor [gen_buf_ptr],y / ror / bpl / eor #$7FFF, dey dey), the copy_alpha prefix copy, the bcd @1000/@100/@10 subtract-and-emit decimal render, the g-string length back-patch, the error_priority := $8000 tail. 1/4/91 JEV removed the dorm-name table (now name1 only).

## PROVENANCE
GS/OS 6.0.1 DOS 3.3 FST generate_name — Monte Benaresh / Jack Valois. (c)Apple 1988-1992. occ.1. MODE-S, owned-redrawn.

## SIGNATURE
DOS 3.3 disks carry no volume name, so synthesize one deterministically: checksum the first directory sector (XOR each word with a ror-scrambled running sum across $01FE..$0000, conditional eor #$7FFF on the sign bit) -> a 16-bit chksum; the name = a fixed alpha prefix ('DOS 3.3 v') concatenated with the low 11 bits of the checksum rendered as a decimal (a hand-rolled binary->BCD by repeated subtract-1000/100/10 with ASCII digit emit); build the result as a GS/OS g-string (length word + chars).
