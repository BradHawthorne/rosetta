# prim.io.param_block_reshape — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.param_block_reshape`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** Reshape a caller's parameter block between two ABI layouts (here ProDOS non-extended block
device ↔ SmartPort extended) by a COMMAND-DEPENDENT field permutation. Commands fall into classes (0..7 vs
8..9) with different remaps; each remap moves buffer/block/address fields to their extended-layout slots,
zero-fills the new bank/spare bytes, and (for non-read/write commands) clears the trailing spare. The
reverse path (ProDOS unit → SmartPort unit) decodes packed unit/drive bits by a documented ROL sequence
into a sequential unit number. The copy loop pulls the parm list out of the caller's bank into the
firmware's DP staging area (ExtBuff), assuming the extended length and trimming for non-extended.

**DATA MODEL.** the non-ext vs ext field maps (documented byte-by-byte in source: $45 CmdCode, $46 ParmCnt,
$47/$48 Buffer, $49/$4A Block/Count, $4B ^Block/Addr → extended slots $42/$43/$48/$49/$4A); the command-class
split (CMP #8); the ProDOS-unit ROL decode (76543210 → sequential); Plength/EPlength copy extents.

**INVARIANTS.**
- the remap is COMMAND-DEPENDENT: read/write (8..9) map differently from 0..7; the wrong map mislocates
  buffer/block (the source documents both tables explicitly).
- new/unused extended fields are ZERO-filled (bank bytes, spares) so stale caller bytes can't leak.
- the copy assumes the maximum (extended) length and trims for non-extended (BVS/BVC on the ext bit);
  the unit # is copied separately (already resolved) — the loop stops at CPY #1.

**EVIDENCE.** NONtoEXT/MapExt with the two documented field-map comment blocks; the ProDOS-unit ROL decode
at SP1/@10; the copyloop with the Plength/EPlength extents. Dated: 03-Sep-88 JOA "Fixed the increment of
bank byte bug for Control list pointer after extracting control list length word".

**PROVENANCE.** GS/OS 6.0.1 SmartPort `smartdrvr.aii` NONtoEXT/MapExt/copyloop (Michael Askins,
Ray Montagne, John Arkley). occ. 1. MODE-S, owned-redrawn.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
