# prim.graphics.menu_path_ellipsize — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.menu_path_ellipsize`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Initialize the target buffer to '==' + blanks (maxNameLen, even). Scan the full pathname BACKWARD for the last ':' separator to isolate the filename. If filename length <= maxNameLen, copy it whole. Else SHRINK: copy the first maxNameLen/2 chars, insert a single ellipsis glyph, then copy maxNameLen/2-1 chars from the END of the name -> 'aaaaa...bbbbb'. The result is exactly maxNameLen wide. CHARACTER-COUNT based (vs the pixel-width variant in ple.aii).

## DATA MODEL
bootname buffer maxNameLen (even, =20); ellipsis = a single 8-bit glyph; works in 8-bit accumulator for the byte copies, 16-bit for length math.

## INVARIANTS
- STRIP TO LEAF FIRST: only the filename (after the last ':') is shown, never the full path. [channel: output]
- FIXED EVEN WIDTH: the output is exactly maxNameLen chars; maxNameLen is even so the head/tail split is clean. [channel: record-layout]
- MIDDLE TRUNCATION KEEPS BOTH ENDS: head N/2 + ellipsis + tail N/2-1, so the disambiguating start and end survive. [channel: output]

## EVIDENCE
getMenuName.aii: init '=='+blanks; backscan cmp #':'; cpx #maxNameLen+1 bcc good_len; else copy first maxNameLen/2, ellipsis glyph, copy maxNameLen/2-1 from end; maxNameLen equ 20.

## PROVENANCE
Greg Branche / Darryl Lovato. occ. 1. MERGE-candidate with aug.cdev.logon ple.aii (pixel-width middle-truncate) -> prim.graphics.string_ellipsize with a measure-mode parameter.
