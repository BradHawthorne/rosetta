# prim.hi.alertwindow_template - CANONICAL SPEC (Mac-leg HI behavior)

TAGS: {level: structural, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM
An AlertWindow message is a single self-describing STRING TEMPLATE that data-describes an entire alert (window size, icon, body text with substitutions, button labels) so the alert can be raised with one _AlertWindow call and no dialog construction. The grammar (as used by the GS/OS error reporter + custom alerts):
  <descriptor> <sep> <body-with-substitutions> <sep> <button-list>
  - leading descriptor: a small ASCII code selecting WINDOW SIZE + ICON. A single digit ('0') = custom-window mode (the body then carries explicit bounds + icon image). A digit-pair ('52','62','74','23','93') = {window-size, icon-index}: size 2..7, icon 0=none,1=talking-head,2=stop,4=caution.
  - separator: the first char after the descriptor IS the field separator for THIS string ('/' or '|' - whichever the author picked, so text containing '/' can use '|').
  - body: the message text, may embed `*0..*N` substitution markers (filled by the AlertWindow subStr param) and `\0x0D`/`\n` line breaks; custom-window mode embeds bounds rect + a '1'+icon-pointer+w+h + style/just token blocks (`\1'S'<word>` = font style, `\1'J'<word>` = justification).
  - button-list: `^#n` (a standard button by index) or `^Label` (literal button text), separated like the body.

## DATA MODEL
- the template is a C-string (NUL-terminated) resource (rErrorString/rAlertString) or an inline const.
- the descriptor's size digit indexes a standard alert-window geometry; the icon digit indexes a standard alert icon (drawn from the system resource set's rIcon).
- substitution registers *0..*N come from the AlertWindow call's subStr array.

## INVARIANTS
1. The SEPARATOR is per-string (the first post-descriptor char) - so a message containing the usual separator picks the alternate; the parser must read the separator before the body, not assume '/'.
2. The descriptor digit-pair = (size, icon); '0' alone = fully custom (bounds+icon in the body). Legacy '3x' = size-3-no-icon; the migration to '62' (size-6 + stop) is the modern default.
3. Substitution markers `*N` are resolved at SHOW time from the call's subStr array; an absent register is an empty expansion (do not leave the literal `*N`).
4. The icon is loaded from the system resource set by the icon-index (so the alert icons are the SAME rIcon assets as cursors/disk icons - one chrome source).
5. The whole template is presentation data, not code - it carries no behavior beyond size/icon/text/buttons (the stage escalation is a separate alert_stage_ladder concern).

## EVIDENCE
- sys.resources.r: `rErrorString($07FF0010){"52/Device not found ($10)./^#6\0x00"}` (52=size5/icon2, '/' sep, ^#6 button); `rErrorString($07ff0096){"74|...|^Eject|Initialize\0x00"}` (74=size7/2-button, '|' sep); `rAlertString($07ff1701){"93|...*0...*1...*2...*3...|*4|^Edit New Name\0x00"}` (substitutions + custom buttons).
- Launcher.aii aboutString: the `'0'` custom-window form with explicit bounds, `'1'`+iconImage pointer+w+h, `'/'` sep, `1,'S'`+style word, `1,'J'`+just word, body, `^Nifty!` button.

## PROVENANCE
- Source: GS/OS 6.0.1 - `GSToolbox/Sys.Resources/sys.resources.r` (rErrorString/rAlertString), `Launcher.aii` (aboutString).
- Authors: David A. Lyons (DAL) - the 6.0.1 error/alert strings; Steven Glass (about-box).
- Leg / piece: GS/OS leg . tb.sysresources . occ.1
- Owned-redrawn: re-authored; no Apple code copied.
