# prim.io.text_screen_charcell — CANONICAL SPEC (the //e/IIgs 40/80-column text screen char-cell addressing + cursor model)

**CANONICAL PRIMITIVE:** prim.io.text_screen_charcell
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Console Driver screen layer (display_it, cv_bas_calc/bas_calc/line_tbl, the 80-col even/odd page split, con_right/con_lf cursor advance+wrap). Owned-redrawn. The data model + write discipline of the legacy text screen, decoupled from the control interpreter that drives it. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The text screen is a 24-row grid. A row's base address is a NON-LINEAR function of the row (the //e interleaved memory map: rows are not contiguous), so it is resolved by a 24-entry base-address TABLE (line_tbl[cv] -> the row's first byte). cv_bas_calc(cv) = line_tbl[cv] -> cur_base (a long; bank held at 0 = direct mega// memory).

Writing a cell at column `ch`:
- 40-column mode (`col_size`=$00): the cell is cur_base[ch] in main RAM (txtpage1 selected).
- 80-column mode (`col_size`=$80): columns interleave two banks. ch/2 = the byte offset; ch's low bit selects the bank: EVEN column -> AUX RAM (write txtpage2 then store), ODD column -> MAIN RAM (write txtpage1 then store). The 80STORE/PAGE2 soft-switches steer the store to the correct bank for the SAME address.

After a cell write, if cons_advance is set, advance the cursor (con_right): if ch < wnd_right, inc ch; else if cons_wrap, ch=wnd_left and line-feed (con_lf, which may scroll); else stay (cursor sticks at the right edge). A line's clear/fill bounds are computed from wnd_left/wnd_right (cmp_bnds), halved for 80-col (each logical column is half a byte-offset).

## DATA MODEL

- `ch`,`cv` (bytes): cursor column/row.
- `wnd_left/top/right/bottom`,`wnd_width/length`: the active viewport (a sub-rectangle of the 24x40/80 grid).
- `col_size` ($00=40 / $80=80): the column mode (the high bit is the test).
- `cur_base`/`line_base` (long): the resolved row base address (bank 0).
- `line_tbl[24]`: the row -> base-address table (the interleaved //e map).
- `cons_advance`/`cons_wrap`/`cons_lf`/`cons_scroll`: the cursor-motion policy flags.

## INVARIANTS

- row base is TABLE-resolved (never base+row*width) — the //e text map is interleaved; a linear formula is WRONG.
- 80-col cell addressing splits column parity across two banks at the SAME byte offset via 80STORE/PAGE2; the store MUST select the bank softswitch IMMEDIATELY before the store and the driver saves/restores the global HIRES switch around the whole call so page-flipping text doesn't disturb hi-res buffers.
- cursor advance is viewport-relative (wnd_left..wnd_right), not screen-relative; wrap is gated by cons_wrap; at the bottom, line-feed is gated by cons_scroll.
- the screen state block is a contiguous record (cons_stat_blk, c_stat_size bytes) so it can be push/pop'd whole by textport_save_stack.
- writes are 8-bit; base-calc returns in 16-bit and the caller re-enters 8-bit (the per-cell mode discipline).

## EVIDENCE

display_it's two arms (display_it_1 main / the txtpage2 aux arm) + the `lsr a; bcs main` parity test are the 80-col interleave. cv_bas_calc reads line_tbl (the 24-entry interleaved table). con_right's three exits (move / wrap+LF / stick) encode the advance policy. The HIRES save/restore in the dispatcher (rdhires push; lores; ...; restore) is the documented page-flip-safety fix. cmp_bnds_1's `lsr a` left-bound halving is the 80-col byte-offset.

## PROVENANCE

GS/OS 6.0.1 Console Driver (Console.aii) — Andy Stadler, based on Neal Johnson/Lou Infeld/Jay Schaffer; Apple 1985-88. occ.1. The line_tbl interleave map is the classic Apple // text-base table. MODE-S; no code copied.

## IMPL (LAYER 2) — ON DEMAND

c/asm: a text_screen_charcell model exposing cellAddr(ch,cv)->(bankSwitch,addr) + advanceCursor(policy); the GS/OS-guts of the TEXT40/80 surface that any text-mode display renderer draws from.
