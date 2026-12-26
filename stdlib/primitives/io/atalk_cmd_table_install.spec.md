# prim.io.atalk_cmd_table_install — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.atalk_cmd_table_install`
**TAGS:** `{level: structural, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** The GS/OS AppleTalk dispatcher routes a numbered protocol command to a
handler via a flat command-vector table living in bank $E1 at $D600. Each table entry is 4 bytes:
`DC.A handler` (a 2-byte same-bank address) + `DC.B zplen` (how much zero page the handler needs saved). A
protocol installs its slice by `mvn`-ing a contiguous run of entries (`ourcmds..endcmds`) into
`$E10000 + $D600 + (firstCmd# * 4)` — i.e. the destination index is the command NUMBER times 4. Slices are
sparse and additive: ASP owns $1C-$21, PAP $22-$27, RPM $28 + $47/$48, ZIP $1A-$1B + $3C-$3F, PFI $2A-$3A.
Unsupported commands are filled `DC.A 0 / DC.B 0` (a hole the dispatcher rejects). This is the PRODUCER side
of `prim.io.call_dispatch` (the dispatcher is the consumer).

**DATA MODEL.** entry = `{addr:word, zplen:byte}` (3-byte stride in the *table*; the install uses a 4-byte
DC.A+DC.B because DC.A emits 2 + alignment — the install length is `endcmds-ourcmds-1` bytes via `mvn`).
Base = `$E1D600`. Slot = base + cmd#*4. The handler runs with DBR=$E1 implicit and the dispatcher having
saved `zplen` bytes of zero page.

**INVARIANTS.**
- The destination is computed as `cmd# * 4` — the table stride and the command-number space are the contract
  with the dispatcher; a protocol may only own command numbers in its assigned band.
- Install is ADDITIVE: a protocol writes only its own slice; Phase-II calls ($3C-$3F) are a SECOND `mvn` to a
  higher band (ZIP/RPM each do two installs) — never a full-table rewrite.
- `zplen` per entry is the handler's zero-page-save contract; 0 means the handler saves none.
- The `mvn` runs in full native 16-bit with the source in the code bank and dest bank $E1; the LC bank-2 must
  be switched writable first (the $E1D600 area is language-card RAM).

**EVIDENCE.** `ldx #ourcmds / ldy #$d600+($1c*4) / lda #endcmds-ourcmds-1 / mvn ourcmds,$e10000` in ASP
(`$1c`), PAP (`$22`), RPM (`$28` + `$47`), ZIP (`$1a` + `$3c`), PFI (`$2a`). The DC.A/DC.B entry shape is
identical in every `ourcmds` block.

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
