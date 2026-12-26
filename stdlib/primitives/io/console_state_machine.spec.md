# prim.io.console_state_machine — CANONICAL SPEC (the byte-at-a-time terminal control-stream interpreter)

**CANONICAL PRIMITIVE:** prim.io.console_state_machine
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> MODE-S source-input distillation of the GS/OS 6.0.1 Console Driver output engine (Console.aii: console / char_out / con_table / comp_tbl, console_state). Owned-redrawn. THE keystone of a character output device: a one-byte state register turns a flat byte stream into a control-language with multi-byte parameterized commands, WITHOUT a parser stack. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A WRITE delivers a counted byte buffer. console loops byte-by-byte (console_loop: while msg_len != 0) calling char_out(byte), decrementing a 32-bit length and incrementing the buffer pointer. char_out is a 3-way classifier driven by `console_state` (one byte):

1. `console_state != 0` — we are MID-COMMAND. Jump through `comp_tbl[console_state]` (the COMPLETION-handler table). The completion handler consumes THIS byte as a command PARAMETER (e.g. a viewport edge, a tab column), then EITHER (a) sets console_state to the next handler index — chaining a further parameter byte (the goto-XY chain: con_goto_xy sets state=20 -> comp_goto_x sets state=22 -> comp_goto_y zeroes state) — OR (b) zeroes console_state, ending the command.
2. `console_state == 0` and `byte < $20` — a fresh CONTROL character. Jump through `con_table[byte]` (the 32-entry control-character table). The handler either acts immediately (bell, clear-line, cursor move) or PRIMES a multi-byte command by setting console_state to its first completion index (e.g. con_set_vp sets state=1 so the next 4 bytes become the viewport L/T/R/B).
3. `console_state == 0` and `byte >= $20` — a PRINTABLE character. Map it (char_display_map) and write it to the screen cell (text_screen_charcell), advancing the cursor.

The parameter convention: a command parameter byte is biased by +$20 (so it is a printable character, survives a Pascal text stream) and clipped to the current viewport bounds by its completion handler (sbc #32; bpl/clip-low; cmp #edge/clip-high). This is the canonical 'CHGR-style' Apple // text-control language reframed as an explicit state machine.

## DATA MODEL

- `console_state` (byte): 0 = top-level; N = 'the next byte is a parameter, dispatch comp_tbl[N]'.
- `con_table` (32 words): control-char ($00..$1F) -> handler address (asl byte; jmp (con_table,x); handlers RTS).
- `comp_tbl` (M words): completion index -> handler (index 0 is a dummy; chained indices implement multi-byte commands).
- `msg_ptr` (long) + `msg_len` (4 bytes): the WRITE byte cursor + remaining count.
- the screen state block (ch/cv/wnd_* bounds, the cons_* flags) the handlers mutate.

## INVARIANTS

- console_state is the ENTIRE parser memory: there is no stack; a multi-byte command is a hand-rolled chain of single-byte states. State MUST be reset to 0 by the final completion handler (else the next byte is mis-consumed).
- control dispatch is bounds-SAFE by construction: byte<$20 indexes a full 32-entry table; printable bytes never reach con_table.
- a parameter byte is interpreted relative to (+$20 bias) and CLIPPED to the live viewport before it mutates ch/cv/wnd_* — an out-of-range parameter never escapes the window.
- char_out runs in 8-bit accumulator mode; console_loop arithmetic runs in 16-bit mode (the mode is switched explicitly across the call — a per-byte mode discipline).
- the WRITE is RESTARTABLE only at byte granularity: console_state persists across WRITE calls, so a command split across two WRITEs completes correctly (a real property — the state lives in the driver, not the call).

## EVIDENCE

The con_table 32 entries map 1:1 to the documented Apple // / Pascal console control set ($07 bell, $08/$1C left/right, $0A LF, $0C clear-vp, $0D return, $0E/$0F normal/inverse, $11/$12 40/80-col, $15 cursor-mode, $16/$17 scroll, $19 home, $1E goto-XY). comp_tbl entries are the parameter sinks for the 11 commands that take parameters. The chain con_goto_xy->comp_goto_x->comp_goto_y is the 3-state proof of multi-byte parameterization. The +$20 bias + bounds-clip recurs in every comp_vp_*/set_htab/set_vtab. Dated fixes (RT, 1988-89) hardened the bounds + the no-wait re-entry, confirming the state-persistence-across-calls invariant was load-bearing.

## PROVENANCE

GS/OS 6.0.1 Console Driver (Console.aii) — Andy Stadler (GS/OS author), based on Neal Johnson / Lou Infeld / Jay Schaffer; Rob Turner (bounds/terminator fixes); Apple 1985-88. occ.1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

c: a console_state_machine<Ops> that takes a byte and a state-register pointer, dispatching a control-table + completion-table the host supplies; the GS/OS-guts factor of the terminal COMPONENT (a full ANSI terminal engine is the same shape with a larger escape grammar).
