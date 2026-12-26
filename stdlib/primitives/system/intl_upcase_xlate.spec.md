# prim.system.intl_upcase_xlate - CANONICAL SPEC (kernel: table-driven international case-fold)

TAGS: {level: kernel, form: asm}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED. House-format re-authored.

## ALGORITHM (language-neutral)
Fold a character to upper case with an ASCII FAST-PATH and a TRANSLATION TABLE for the high range - the international-aware case-fold used by list sort, type-select, and the public CompareStrings. The fast path handles plain a..z arithmetically; everything at/above the table base goes through a lookup table that encodes the locale's accented-letter case rules.

Mechanism (upcase, In/Out: A = char):
1. Mask to a byte. If char > 'z', it is in the high range -> table lookup (UpcaseTranslate2 indexed by char - $7B, the table covering $7B upward).
2. Else if char in ['a'..'z']: arithmetic upcase (and #$DF clears bit5). The LOWER bound check ('a') is mandatory (5-May-92 DAL): without it, $20..$3F and $60 were wrongly 'upcased' (bit5 cleared) - a real bug in 6.0.
3. Else (below 'a'): leave unchanged.
upcase8 is the 8-bit-accumulator twin (same logic, longa off) for byte-at-a-time string walks.

## DATA MODEL
- input/output: A holds the char (16-bit upcase / 8-bit upcase8 variant).
- UpcaseTranslate2: a translation table BASED AT $7B (indexed by char-$7B), mapping each high char to its uppercase form per the active locale.
- the ASCII window ['a'..'z'] is handled by and #$DF (no table).

## INVARIANTS
- The lower bound 'a' MUST be checked before the arithmetic fold (5-May-92 DAL) - chars $20..$3F and $60 are NOT lowercase and must pass through unchanged; clearing bit5 on them corrupts punctuation/digits.
- Only the high range (> 'z') uses the table; the table is based at $7B so its index is char-$7B (a compact table, not a full 256 entries).
- The fold is locale-parametric via the table (UpcaseTranslate2 was tuned per Yvan's advice for international correctness) - swapping the table changes the locale, not the code.
- upcase and upcase8 must agree (the 8/16-bit twins) - the same range tests, same table.
- The fold is idempotent (upcase(upcase(c)) == upcase(c)) - the table maps uppercase to itself.

## EVIDENCE
upcase/upcase8 (listmgr.asm): cmp #'z'+1 / bcs table; the 5-May-92 added cmp #'a'/bcc skip (the lower-bound fix); table read lda >UpcaseTranslate2-$7B,x. CompareStrings ($18) exposes the fold as a public call (bit15 = GS/OS strings). The 5-May-92 DAL change-log ('Check lower bound... Bug in 6.0') + the 'Modified UpcaseTranslate... advice of Yvan' (international) entries are the source-grounded invariants.

## PROVENANCE
GS/OS 6.0.1 List Manager Tool#28 listmgr.asm (upcase/upcase8/UpcaseTranslate2/CompareStrings) - Dave Lyons (DAL, the table + the lower-bound fix), Yvan (intl table tuning); (c) Apple 1986-93. occ. many (SortList/ListKey/CompareStrings). Behavior understanding; no Apple code copied.
