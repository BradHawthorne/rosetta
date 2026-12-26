# prim.io.onsig_reformat_classify -- CANONICAL SPEC (structural / spec-only)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

> prim.io.onsig_reformat_classify -- classify a volume by on-disk signature bytes + force-reformat an unwanted empty format

## ALGORITHM (language-neutral)
Decide whether a volume needs reformatting by READING its directory block and testing a small set of fixed-offset signature bytes, ordered so a more-distinctive signature (HFS) is excluded FIRST to avoid a false positive on the format under test. RAM5/NukeIfEmptyPascal: deref the first chunk handle, read block 2; (1) word0 != 0 => has an HFS signature => NOT the empty-Pascal case (bail); (2) +006 == $5204 ('RAM5' as a UCSD Pascal volume) ; (3) io_file_count (+010) == 0 => an EMPTY Pascal RAM5 => clear FormatFlag to force a ProDOS rewrite (the ROM mis-formats RAM5 as Pascal when the boot scan passes slot 5 before the environment is ProDOS). FormatIfNeeded then, if FormatFlag is clear, calls the ROM directory writer (via cross_bank_rts_bridge) to lay down an empty ProDOS directory.

## DATA MODEL
the directory block (block 2), the signature offsets (+000 HFS-exclude, +006 the format magic, +010 the empty-test field), FormatFlag (the reformat trigger).

## INVARIANTS
- exclude the more-distinctive format FIRST (HFS word0 != 0) before testing the format under test -- ordering prevents a false classify.
- classify by FIXED-OFFSET signature bytes, not a heuristic scan -- the offsets are the on-disk format's defined fields.
- reformat is triggered by a flag the format step consumes (FormatFlag clear => FormatIfNeeded rewrites), decoupling detect from rewrite.
- only an EMPTY volume of the unwanted format is nuked (io_file_count == 0) -- never destroy user data (the empty test gates the reformat).

## EVIDENCE
NukeIfEmptyPascal: deref handle -> ldy #$0400 lda [1],y (HFS sig word, bne @notPascal) ; ldy #$0406 cmp #$5204 (the 'RAM5' Pascal magic) ; ldy #$0410 io_file_count bne @notEmpty ; sta >FormatFlag (clear). The 6-May-93 DAL comment explaining the scan-past-slot-5 cause. FormatIfNeeded gates on FormatFlag bmi @alreadyFormatted.

## PROVENANCE
RAM5 driver -- Matt Deatherage (1990-92), Dave Lyons (DAL), Steve Stephenson (SS), J.C.Mourey (JCM); Apple 1990-93. Owned-redrawn; no Apple code copied. (occ. 1)
