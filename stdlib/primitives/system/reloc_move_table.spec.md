# prim.system.reloc_move_table -- CANONICAL SPEC (the ProDOS-8 boot relocation/move/zero table engine)

**CANONICAL PRIMITIVE:** `prim.system.reloc_move_table`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> Source-input distillation of GS/OS 6.0.1 ProDOS-8 (MliSrc.aii, reloc). Owned-redrawn.
> The ProDOS-8 loader lays out the whole kernel image (MLI, drivers, global page, clock) at boot by
> WALKING a self-describing control table of segment operations. One interpreter (`reloc`) executes
> opcodes: 0 = zero a range, 1 = move src->dst, 2/3 = relocate (patch high-only / lo+hi address refs
> against limit/offset range lists) then move, 4 = relocate a program, >4 = end. It is the 8-bit
> ancestor of the OMF relocation dictionary -- whole-image, table-driven, position-independent.

## ALGORITHM (language-neutral, owned-redrawn)

1. ENTRY: X/Y = the control-table address. Loop (`rloop`): read the opcode byte; >= 5 => end.
2. Read the DST address (2 bytes) + the byte COUNT (2 bytes); a count with bit15 set is an error (>=32K).
3. opcode 0 (zero): fill [dst, dst+count) with 0.
4. opcode 1 (move): read SRC (2 bytes); block-move count bytes src->dst (uses the blockmove idiom).
5. opcode 2/3/4 (relocate): read SRC; element size = (opcode) {1=hi-only ref, 2=lo+hi, 3=long}; read the
   number of address RANGES; then per range read parallel limit-low / limit-high / offset lists. For each
   address-shaped datum in the segment, if its value falls within a [limit-low, limit-high] page range,
   ADD that range's offset (the relocation delta) before storing; then move the segment to dst.
6. On any malformed table or illegal opcode, return carry set with A=0 (table error) or A=$FF (bad opcode)
   and X/Y = the offending source address.

## DATA MODEL (the control-table record, one per segment)

`{ opcode:byte, dst:word, count:word, [src:word, segments:byte, limit-low[s+1], limit-high[s+1], offset[s+1]] }`
terminated by an opcode byte >= 5 (cdone = $FF).

## INVARIANTS

- A count >= $8000 (bit15 set) is rejected -- segments are < 32K. channel: errcode-value (A=0).
- An opcode >= 5 ends the table; only 0..4 are operations. channel: control-flow.
- Relocation tests each address datum against the range list and adds the matching offset -- code is
  assembled position-independent and the table carries the load-vs-run delta. channel: side-effect.
- The error return carries A=0 (input-table error) vs A=$FF (illegal opcode) + X/Y = the failing source,
  so the boot can report a precise 'Relocation/Configuration Error'. channel: errcode-value.
- The loader image is a fixed $B00 bytes (hard-coded in source + makefile) -- expansion requires the
  loader-expansion cookbook (rev #101 made room for the QD2 GS patch this way).

## EVIDENCE

- reloc/rloop/zero/movem source; the opcode equates (czero/cmove/cradd/crloc/cdone); the tablitp/tabl64/
  rlclk64/dsp64/cortclock control tables; the documented table format comment block; the loader-expansion notes.

## PROVENANCE

- **Source**: GS/OS 6.0.1 ProDOS-8 loader source (`MliSrc.aii`: reloc + the control tables) + the loader-expansion notes
- **Mode**: source-input distillation
- **Authors**: James R. Huston (JRH) -- original loader/relocator; Greg Branche (GAB) -- loader 1991; Monte Benaresh (MB) -- the AsmIIGS port + the loader-expansion cookbook 1989
- **Owned-redrawn**: re-authored macro form; no Apple bytes copied.
