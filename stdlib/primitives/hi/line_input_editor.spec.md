# prim.hi.line_input_editor — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.line_input_editor`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
The classic teletype line editor: read a line of input into a fixed buffer with prompt-echo and minimal in-line editing, no screen record. GETLNZ emits CR then the prompt; GETLN1 inits the input index X=1. The loop: RDCHAR reads a key (with cursor); ctrl-U ($95) PICKs the on-screen character under the cursor (40/80-col aware) so the user can copy what's displayed; TESTDEL maps delete/backspace ($FF) to a left-arrow ($88) and decrements X (backspacing past column 0 restarts at a fresh prompt via GETLNZ); CR ($8D) clears to end-of-line (CROUT1->CLREOL) and terminates; any other char is echoed (COUT) and stored to IN,X. The buffer IN is the shared monitor/command input line the dispatcher then parses.

## DATA MODEL
IN[] (the input line buffer, indexed by X), PROMPT (the prompt char), BASL/CH (the screen cursor for the ctrl-U pick), the 40/80-column mode (RD80VID) for the pick fixup.

## INVARIANTS
- backspace past column 0 RESTARTS the line (GETLNZ) — you cannot delete into the prompt; the prompt is a floor
- delete/backspace is normalized to a left-arrow echo ($FF->$88) so the visual matches the buffer edit — the displayed cursor and the buffer index stay in sync
- ctrl-U picks the on-screen character (40-col vs 80-col aware) — the teletype 'copy what's shown' affordance; an 80-col pick needs the PICKFIX path
- CR clears to end-of-line before terminating so a shortened re-typed line doesn't leave stale trailing characters on screen
- the buffer is the SHARED IN line the monitor dispatcher parses — the editor's contract is 'fill IN, terminate on CR', nothing about the line's meaning

## EVIDENCE
GETLNZ/GETLN/GETLN1/BCKSPC/NXTCHAR/TESTDEL/CROUT read in full in autostart.aii (the Woz MONITOR II maintained entry points $FD67/$FD6A/$FD0C); the backspace-to-prompt floor, the $FF->$88 normalization, the ctrl-U pick, and the CR->CLREOL terminate are explicit.

## PROVENANCE
Apple II MONITOR II line input (S. Wozniak 1977; IIgs 40/80-col + cursor extensions Fern Bachman/Joe Bo 1985-89). (C) Apple 1977-1989. (occ.1)
