# prim.system.bram_anomaly_repair — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.bram_anomaly_repair`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
ReadBParam a specific BRAM location ($59, the programmer-CDA flag). If it holds a sentinel-garbage value ($00FF -- a cell that powered up uninitialized / was left $FF), WriteBParam a sane default ($00) back. This runs once at boot so a corrupted/uninitialized cell never poisons downstream reads. It is a targeted poke, not a full BRAM checksum.

## DATA MODEL
BRAM location $59 (programmer CDAs flag). garbage sentinel = $FF (high byte 0). repaired value = $00. _ReadBParam $0C03 / _WriteBParam $0B03.

## INVARIANTS
- REPAIR ONLY ON THE SENTINEL: write the default ONLY when the read == the garbage value ($FF); a valid cell is left untouched (idempotent, non-destructive). [channel: side-effect (write iff sentinel)]
- BOOT-ONCE: the repair runs on the boot path so later consumers see a sane cell. [channel: ordering]

## EVIDENCE
doBoot.aii (15-Jan-93 DAL): pha; pea $59; _ReadBParam; pla; cmp #$00ff; bne @iLike; pea 0; pea $59; _WriteBParam; @iLike. Header note: 'initialize location $59 (programmer CDAs) to $00 if there is a $FF there.'

## PROVENANCE
Darryl Lovato 15-Jan-93. occ. 1 (NEW; a dated defensive BRAM-repair fix).
