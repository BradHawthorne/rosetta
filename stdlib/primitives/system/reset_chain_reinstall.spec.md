# prim.system.reset_chain_reinstall — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.reset_chain_reinstall`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** A RAM-resident module that patches live system state (vectors, tables,
device records) must survive a soft reset (Ctrl-Reset), which restores ROM defaults and wipes the module's
working RAM. At install time the module (1) reads the current soft-reset vector (`softreset`, IIgs $03F0-ish /
the AppleTalk `$FDF064` jreset), SAVES it internally (`oldreset`), and (2) writes a jml-to-its-own-`ourreset`
into the vector. On every reset, `ourreset` first `jsl`s the SAVED old vector (so every predecessor in the
reset chain runs FIRST — strict LIFO chaining: last installed = first to re-init), then re-runs its own
RAM-state init (zero its tables, re-mark slots free), then `rtl`s. The chain is built additively: each
sub-protocol (ASP, PAP, RPM, ZIP, PFI, ATPatch echo) inserts its own link, so a reset cascades through all of
them in install order.

**DATA MODEL.** `oldreset` = a self-contained `jml $000000` whose operand is overwritten at install with the
captured vector. `ourreset` = `php / phb / jsl oldreset / phk / plb / jsr reinit / plb / plp / rtl`. The
vector slot holds `jml ourreset`. Init must be IDEMPOTENT (re-runnable any number of resets).

**INVARIANTS.**
- Capture-then-install order is mandatory: read `softreset`→`oldreset` BEFORE writing `jml ourreset`, else the
  link self-references and the chain loops.
- `ourreset` calls the OLD vector FIRST (predecessor protocols re-init before us); re-entry order is the
  REVERSE of install order (LIFO chain). A protocol that depends on a lower one (PAP on ATP) must install
  AFTER it so it re-inits AFTER it on reset.
- The reinit is the SAME routine called at first install (`spinit`/`zipinit`/`papinit`/`pfiinit`) — single
  source of truth for "clean state", so install and reset converge to identical state.
- Vector writes are done with the language card bank-2 switched in writable (`lda lcbank2` twice) and inside
  `php/sei` where other vectors are also touched — a reset arriving mid-patch must not see a half-written jml.
- Some state is DELIBERATELY excluded from the zero-on-reset block (PAP `statcmdlist` was pulled out of the
  zeroed range — 5/25/89 TGH — so a pending PAPStatus survives a re-init); the zeroed range is a contract.

**EVIDENCE.** Verbatim across SIX files: ATPatch `patchesreset`, ASP `ourreset`/`oldreset`, ZIP `ourreset`,
PAP `ourreset`, RPM `ourreset`, PFI `ourreset` — all open `php/phb/jsl oldreset/phk/plb/jsr <x>init/plb/plp/
rtl`. ATPatch additionally re-installs the echo protocol on reset (`jsl echoinstall`). The 5/25/89 TGH comment
("anything that called papinit would wipe out any pending PAPStatus, so I init statcmdlist by hand") is the
excluded-state invariant, dated.

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
