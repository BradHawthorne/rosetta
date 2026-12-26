# prim.system.cross_bank_portmove — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.cross_bank_portmove`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Move a byte buffer between two 24-bit addresses that may live in different
banks / different memory residencies (main vs aux vs "off the card"), where a simple `mvn`/`LDA abs` won't do
because the source and destination banks are determined at runtime from the RAMRD/RAMWRT/ALTZP soft-switch
state. The mover (1) probes the soft switches (`isramrd` for aux-RAM, `ALTZP` for the zero-page bank) to set a
per-direction bank selector, then (2) copies via indirect-long pointers (`lda [srcbuf],y / sta [destbuf],y`)
in 8-bit chunks, handling an odd leading byte then word-stepping. It is the "two-port" move: each endpoint is
independently main/aux/card-resident.

**DATA MODEL.** zero-page longs `srcbuf`, `destbuf` (24-bit), `count` (16-bit). `pl_bank`/`pfi_bank`/`ZP_BANK`
selectors set from `isramrd`/`ALTZP`. The move is byte-indirect-long (bank-correct by the pointer's bank byte).

**INVARIANTS.**
- The bank selectors are derived from the LIVE soft-switch state at call entry (not assumed) — a ProDOS call
  may arrive from main or aux.
- Indirect-long addressing makes each access bank-correct via the pointer's high byte; no DBR assumption.
- Odd-length handled first (one byte), then word steps — exact byte count, no overrun.
- The move is explicitly "off the card" capable (the FI buffers are peripheral-card-resident) — the canonical
  two-port main↔peripheral-card buffer-move idiom.

**EVIDENCE.** PFI `setup` (`lda >isramrd / bpl usexmode / ldx #01` + `lda >ALTZP / bpl XUSE_MODE / LDX #01`)
sets `pl_bank`/`pfi_bank`/`ZP_BANK`; `BUFFMOVE` does the odd-byte-then-word `lda [srcbuf],y/sta [destbuf],y`
loop. Every FI get/set (CFINAME/CFIUSERBUF/CFIMOUNT) calls BUFFMOVE with "TWO PORT MOVE - OFF OF CARD".

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
