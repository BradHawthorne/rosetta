# prim.math.float_decstr_scanner - CANONICAL SPEC (backtracking decimal-numeral string scanner)

**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `math/`

> A finite-state machine that scans a (Pascal or C) string for the longest valid numeric prefix - optional sign,
> digits, fraction, signed exponent, or the special tokens INF / NaN(code) - producing a SANE Decimal record AND
> returning the index of the first unconsumed character (a 'valid-prefix' flag + updated pointer). Owned-redrawn
> (Clayton Lewis' scanner, re-authored).

## ALGORITHM
States: State0 (leading whitespace), State1 (sign), State2 (leading zeros), State4 (integer digits), State5/6/7
(fraction), State8 (exponent E/e + sign + digits), State99/StateINF (the INF and NaN(xxxx) tokens), StateNum/
StateFin (canonicalize + write back).
- **GetChar** abstracts Pascal-string (length-prefixed) vs C-string (NUL-terminated) input behind CSTRING +
  LASTCHARPTR; at end-of-scan it sets the valid-prefix flag and unwinds (popping the right number of return
  addresses via STACKADJ).
- **AppendDigit** writes digits into the Decimal significand up to 28 (SIGDIGLEN); beyond that it just bumps an
  EXPADJUST loss-counter (digits past the 28th are not stored but DO shift the exponent).
- **Overscan backup:** whenever the scanner commits to a tentative parse that may fail (e.g. a trailing '123e'
  with no exponent digits), it SAVES the current pointer (UpdatePtr); on failure StateBackup restores it so the
  returned index points at the last fully-valid character - the classic 'longest valid prefix' guarantee.
- **GetMapped** folds case (bit 5) so 'inf'/'INF' and 'nan'/'NaN' both match; NaN(code) parses a hex-ish code
  into the significand.
- **Init template:** the Decimal record is pre-seeded with a signaling-NaN pattern (SNaN = '00 00 00 00 05 N0011')
  so an empty/garbage scan yields a defined sNaN, not random bytes.

## INVARIANTS
- **Longest-valid-prefix:** the returned pointer is the last index that formed a syntactically valid number;
  overscan never consumes characters it cannot use (the SAVEDCHARPTR backtrack).
- **>=28 stored digits, excess shifts the exponent** (no precision lost, no buffer overrun).
- **Pascal vs C source is a single flag** (CSTRING) - one FSM serves both.
- **Empty/invalid input -> a defined signaling NaN** (the SNaN seed), never undefined.
- **Exponent overflow clamped to ~5120** so a later conversion produces a clean over/underflow, not wrap.
- **Case-insensitive INF/NaN** via bit-5 fold.

## EVIDENCE
The dated change-log (Clayton Lewis 1984-85: State2 '0)' fix, State6 '..' fix, the 28th-digit AppendDigit cutoff,
the signalling-NaN bit change) is the regression corpus. The SNaN seed bytes are an explicit DC.B. This is a
textbook backtracking lexer; the Pascal/C unification + the loss-counter are the reusable techniques.

## IMPL (LAYER 2)

## IMPL (LAYER-2)
`form: spec-only`. A table/FSM; the SPEC is the deliverable. Filled on demand (an atof/strtod for a card-resident
SANE).

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
