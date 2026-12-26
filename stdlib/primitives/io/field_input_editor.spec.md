# prim.io.field_input_editor — CANONICAL SPEC (the driver-level single-field line-input editor with a terminator-list grammar)

**CANONICAL PRIMITIVE:** prim.io.field_input_editor
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Console Driver User Input Routine (the 'standard Apple // line edit', Lou Infeld 1984 / Jay Schaffer 1987 / Andy Stadler 1987). Owned-redrawn. A self-contained in-place text-FIELD editor at the device layer: it reads keys, echoes into a screen field with a blinking caret, supports a client-supplied terminator grammar + cursor modes + a default string, and is RE-ENTRANT across interrupt-key exits. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A READ call routes to either RAW mode (read_x1: each keypress stored, transfer-count updated per char, masked against the terminator set) or UIR mode (read_1a: the full field editor). The UIR:
- Frames an input FIELD on screen of width = min(request_count, window space left), at the current cursor origin (origin_h/origin_v/origin_x saved so the field can be redrawn).
- An input_info control block carries: fill_char, def_cursor / cursor_mode (insert vs overstrike), beep_flag, entry_type (0=initial / 1=interrupt re-entry), exit_type (which terminator fired), last_char/last_mod/last_term, cursor_pos, input_length, input_field.
- Each key: read_key (dual_source_key_read) -> classify: a TERMINATOR (matched against the terminator list via terminator_list_match) ENDS the field, reporting exit_type = the terminator index; an EDIT key (left/right/delete/insert toggle/word-bounds) mutates the in-field buffer + cursor_pos in place; a printable key is inserted/overstruck per cursor_mode with field-width clipping (bord_char saves the overstruck char at the edge).
- A blinking caret runs off the cursor heartbeat (flash_flag tri-state: -1 uninit / 0 cursor-shown / +1 char-shown; the heartbeat semaphore curs_int_flag drives the toggle).
- entry_type makes it RE-ENTRANT: an interrupt-key terminator exits with state preserved so a later call (entry_type=1) resumes the same field.
- A default string (def_str) can be pre-loaded and is editable.

## DATA MODEL

- input_info block (input_info_sz bytes): the published control/status record (the CONTROL call sets it, STATUS reads it).
- the terminator list (a vp: word mask + word count + N terminator words) — see terminator_list_match.
- the field geometry (origin_h/origin_x/origin_v, input_field width, max_length).
- the caret state (flash_flag, cursor_rate, curs_int_flag) — see heartbeat_task_chain (consumer).
- def_str_vp/def_str_len: the editable default.

## INVARIANTS

- the field is bounded: input never exceeds input_field width (= min(req, window space)); insert past the edge is clipped (bord_char overstrike-save).
- terminators are matched with the term mask applied (and #$D7FF removes the term-type bit) BEFORE compare — the modifier bits are normalized out.
- exit_type reports WHICH terminator fired (an index), 0 = no-wait/none; entry_type is set up for the NEXT call (the re-entry contract).
- the caret is non-destructive (XOR-style: it remembers the char under it, flash_flag tracks whether the cell currently shows the char or the cursor) and is torn down (rmv_cursor) before any field redraw / on close.
- raw mode and UIR mode are mutually exclusive per read_mode (bit15); raw mode still honors the terminator list + per-char transfer-count update (the char-driver contract).
- many RT 1988-89 fixes were field-edge / terminator / re-entry correctness (the 255-terminator, the no-wait check_immed 8/16-bit mode, the allow-control-char flag) — these ARE the load-bearing edge invariants.

## EVIDENCE

read routes on read_mode bit15 (read_x1 raw vs read_1a UIR). input_info is a contiguous published block (input_info_sz) set/read by CONTROL/STATUS (set_uir_info/get_uir_info). make_term_ptr/get_term_parms set up the terminator grammar (mask+count+list, empty fallback). The flash_flag tri-state + curs_int_flag heartbeat semaphore is the caret. entry_type's 0/1 (initial/interrupt-re-entry; the removed '2' no-wait) is the re-entry contract documented in the CONS.INPUT banner. bord_char saves the overstrike past the edge.

## PROVENANCE

GS/OS 6.0.1 Console Driver UIR (Console.aii CONS.INPUT) — Lou Infeld (original Apple // line edit, Nov-1984), Jay Schaffer (first IIgs adaptation, Mar-1987), Andy Stadler (GS/OS version, Oct-1987), Rob Turner (terminator/field/re-entry fixes 1988-89); Apple 1984-88. occ.1. MODE-S; no code copied.

## IMPL (LAYER 2) — ON DEMAND

c: a field_input_editor<Screen,Keys> driven by a terminator grammar + cursor-mode + caret hook; cross-references caret_blink (tb.lineedit), terminator_list_match, dual_source_key_read. The pre-toolbox text-field editor.
