# prim.system.typed_clause_matcher - CANONICAL SPEC (structural, data-described masked predicate evaluator)

TAGS: {level: structural, form: spec-only}  DOMAIN: system/
OWNED - NO APPLE CODE COPIED. Algorithm + data model re-stated in our own words.

## ROLE
Match a record (here: a file's metadata) against a DATA-DESCRIBED rule (here: an icon-bundle's OneDoc), where the rule is a sequence of typed CLAUSES each testing one attribute with a wildcard MASK and a comparison OPERATOR - so associations like 'filetype=$50 AND auxtype high-byte=$54 (low byte = anything) AND HFS-creator=ttxt' are expressible as data, not code. The file-type-association / 'which app/icon owns this file' resolver.

## ALGORITHM (language-neutral)
A rule is a list of CLAUSES; a clause = { clauseType, [mask], [operator], value }.
  For each clause, dispatch by clauseType (filetype / auxtype / filename / create-date / mod-date / local-access / network-access / extended-flag / HFS-filetype / HFS-creator) to a per-type evaluator:
    - NUMERIC clauses (filetype/auxtype/HFS-type/HFS-creator): load the record's value, AND it AND the clause value with a per-byte MASK (selected from a 16-entry table indexed by a 4-bit wildcard pattern - each bit = 'this byte matters'), then compare for equality.
    - DATE clauses: compare the record's 8-byte time against the clause value with an OPERATOR (less-than / equal / greater-than), via a multi-byte borrow-chain compare dispatched through an operator table.
    - NAME clause: pattern-compare the filename.
    - ACCESS/flag clauses: bit-test the record's access/fork fields.
  A rule MATCHES iff every clause passes; the FIRST matching rule (across the bundle's OneDocs, across the app database) wins; a broad-filetype generic is the fallback.

## DATA MODEL
- the 16-entry MASK table: index 0..15 (a 4-bit per-byte-significance pattern) -> a 32-bit mask ($00000000, $000000FF, ... $FFFFFFFF) so any subset of the 4 bytes can be wildcarded.
- the clause-type DISPATCH table: clauseType -> evaluator address.
- the OPERATOR table: {lt, eq, gt, noMatch} for date comparisons.

## INVARIANTS
1. An unknown clauseType must FAIL the rule safely (not crash / not match) - forward-compat for new clause types. [channel: output]
2. The mask is applied to BOTH operands symmetrically (record-value & mask vs clause-value & mask) so wildcarded bytes are ignored on both sides. [channel: output]
3. Clauses are conjunctive (ALL must pass); rules are tried in order, first-match-wins (rule precedence is data order). [channel: output]
4. Date compare is a full multi-byte borrow chain (no truncation) - the 24-Mar-93 fix was exactly a too-many/wrong-location copy that broke date matches. [channel: output (harvested invariant from the dated fix)]
5. The generic-by-broad-filetype fallback guarantees EVERY file resolves to SOME icon (no unmatched file). [channel: output]

## EVIDENCE
match.aii: the 'addr' clause-dispatch table (lookFiletype/lookAuxtype/lookFilename/lookCreateDateTime/lookModDateTime/lookLocalAccess/lookNetworkAccess/lookExtended/lookHFSFileType/lookHFSCreator); the 'masks' 16-entry table $00000000..$FFFFFFFF; the @comparisons {lessThan,equalTo,greaterThan,noMatch} w/ the 8-byte borrow-chain SourceValue-CompareValue; the matchAuxtypeID etc. clause IDs; QueryDatabase first-match + generic fallback; the 24-Mar-93 JCM setupCompare fix (copied too many bytes to wrong location -> date matches always failed) -> invariant 4.

## PROVENANCE
GS Finder (C) Apple 1988-93: Don J. Brady & Dan Oliver (orig), David A. Lyons (TellFinder/EasyMount/KeyboardNav), Andy Nicholas (match engine), John C. Murphy, J.A. Mensch, Tim Harrington. MODE-S owned-redrawn. occ. 1.
