# prim.hi.localized_menu_truncate — CANONICAL SPEC (author the full option universe, truncate in place to the installed/available count)

**CANONICAL PRIMITIVE:** prim.hi.localized_menu_truncate
**TAGS:** {level: hi-behavior, form: asm}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED.

> MODE-S source-input distillation of the GS/OS 6.0.1 General control panel's keyboard/display-language menu truncation (general.aii ccc1 + GeneralData.aii Trick/Trick1, Michael V. Stein 1990). Owned-redrawn. The reusable technique: a pop-up menu is authored ONCE with the COMPLETE universe of options (here 20 locales), but only the FIRST k are valid on this machine (k = the number of installed languages, a BRAM count). At create time the menu string is truncated in place to k items by writing the menu's '.' end-of-menu SENTINEL at the byte where item k+1 begins — located by indexing a precomputed per-item BANK-OFFSET TABLE with k. No per-configuration menu authoring; one superset menu serves every machine.

## ALGORITHM (language-neutral, owned-redrawn)

1. AUTHOR THE SUPERSET: the menu's item-string is written with ALL N possible options (locale 0..N-1), each item terminated by the menu format's item separator ($0D), the whole menu ending in a '.' sentinel.
2. PRECOMPUTE THE OFFSET TABLE: a parallel table (here Trick/Trick1) holds, for each possible count k (0..N), the OFFSET (a low word; the bank/high word is constant) of the byte in the menu string where item k+1 starts — i.e. where the '.' sentinel must go to keep exactly k items. (In source these are labels `zero/one/two/.../twenty` pointing at each item's start, gathered into the Trick table.)
3. READ THE LIVE COUNT: at create time, read the installed count from BRAM (param $41 = #keyboard languages, $38 = #display languages).
4. INDEX + TRUNCATE: `k*2` indexes the offset table -> the low word of the truncation address; combine with the constant high word -> the full pointer; store a '.' (the sentinel) through it. The menu now ends after item k.
5. The same is done for each such menu (keyboard + display), then the controls are created from the (now-truncated) templates.

## DATA MODEL
- the superset menu string: N items, $0D-separated, '.'-terminated (the standard menu-template string form).
- the OFFSET TABLE: a word array indexed by count k, each entry = the low-word offset of item (k+1)'s start within the menu string; the high/bank word is a single shared constant (the menu lives in one bank).
- the live COUNT: a BRAM parameter (installed-locale count).
- the SENTINEL: the menu format's end marker ('.').

## INVARIANTS
1. AUTHOR-ONCE-TRUNCATE-MANY: the menu is authored with the full universe; the machine-specific subset is produced by truncation, never by a per-machine menu (so adding a locale = appending one item + one offset entry, additive).
2. THE OFFSET TABLE IS PARALLEL + EXACT: entry k must point at the EXACT byte that begins item k+1; an off-by-one leaves a partial item or drops a valid one. (The labels zero..twenty are emitted INLINE in the menu string so the offsets are exact by construction.)
3. TRUNCATE BEFORE CREATE: the '.' is stuffed before the control/menu is instantiated from the template — the Control/Menu Manager then sees only k items. (ccc stuffs l1/l2 then falls through to NewControl2.)
4. THE SENTINEL IS THE FORMAT'S END MARKER: writing '.' is not a hack — '.' IS the menu-string terminator in this template format; truncation = relocating the existing terminator earlier.
5. COUNT 0 IS LEGAL: k may be small; the table must have a valid entry for every count the BRAM can hold (0..N).

## EVIDENCE
- general.aii ccc1: `ldx #$41 / jsr rbp` (read #kbd langs) `/ asl a / tax / lda trick,x / sta l1` (low word of truncation loc); `ldx #$38 / jsr rbp` (read #display langs) `/ asl/tax/ lda trick1,x / sta l2`; `lda #^trick / sta l1+2 / sta l2+2` (the shared high word); then `shortm / lda #'.' / sta [l1] / sta [l2] / longm` (stuff the sentinel through both).
- GeneralData.aii: `export trick / Trick dc.w zero,one,two,...,twenty` and the inter1menu/keyboard4menu strings where zero/one/.../twenty are inline labels at each item's start ('== U.S.A.', '== U.K.', ... '== Hindi'), '.'-terminated.
- the `other1` control's menuRef $07ff1000 ('from the System resource file, so that it will follow localization') is the SAME intent via the System resource path — a cross-ref data point.

## PROVENANCE
GS/OS 6.0.1 General control panel — Michael V. Stein, 1990. (c) Apple 1990. occ. 1. CROSS-REF prim.system.bounded_table_lookup, prim.hi.menu_record. MODE-S; no Apple code copied.

## IMPL (LAYER 2)
asm house macro `_TruncateMenuToCount &menuStr,&offsetTbl,&count` expanding to the `asl/tax/lda tbl,x` index + the `lda #'.' / sta [ptr]` sentinel stuff. INPUT: count in A/X, the offset table + menu bank. CLOBBERS: A,X + the menu string's terminator byte.
