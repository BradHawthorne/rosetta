# prim.system.msg_table — CANONICAL SPEC (indexed localized message table: id -> string, perm/temp split, mode-adaptive)

**CANONICAL PRIMITIVE:** `prim.system.msg_table`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Error Message File (English). Owned-redrawn.

## ALGORITHM (language-neutral)

The OS's user-facing strings are a single language-specific resource: a table indexed by message id, each entry a length-prefixed (Pascal) string, structured to keep the OS small and mode-portable:
- PERMANENT vs TEMPORARY partition: boot/load-time messages live in a TEMPORARY section discardable after boot (perm_size vs total_size), minimizing the resident footprint.
- MODE-ADAPTIVE text: a string can embed a token (space_cr) that renders as a SPACE in graphics mode and a CARRIAGE-RETURN in text mode, so ONE string serves both modes.
- Alert metadata: a message destined for an AlertWindow carries button RETURN VALUES so the chosen button is reported back (and surfaced in the Finder under a sys-prefs bit).
- LOCALIZATION: the whole table is the unit of translation; a different language is a different table with the same ids.

## DATA MODEL

- message table: id -> {length-prefixed string, optional alert button-return values}.
- the perm/temp boundary (perm_size) marking the discardable tail.
- the space_cr mode token resolved at render by the current display mode.

## INVARIANTS

- ids are STABLE: a message id always denotes the same logical message (consumers reference by id, not offset).
- the TEMPORARY section is safely discardable post-boot: nothing PERMANENT references a TEMPORARY string.
- one string renders correctly in BOTH text and graphics via the mode token.
- localization preserves ids: translating swaps strings, never renumbers.

## EVIDENCE

Distilled from the English error-message file: the perm/temp division (CAE 2/13/89, perm_size), the space_cr token (CAE 5/18/89), the removal of graphics-only variants (CAE 5/17/89), the AlertWindow button-return values (TGH 3/2/89, sys_prefs bit 13).

## PROVENANCE

GS/OS 6.0.1 Error Message File (English) — JJ (Jim Jatczynski), ADS (Andy Stadler), CAE, MSD, TGH, GAB, BPA, FAB/MSA. (c) Apple Computer, Inc. 1988,1989. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: ship your own localized table, additive, same id contract.
