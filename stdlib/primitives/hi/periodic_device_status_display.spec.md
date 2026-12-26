# prim.hi.periodic_device_status_display -- CANONICAL SPEC (periodic device-status poll with per-char dirty-diff redraw)

**CANONICAL PRIMITIVE:** `prim.hi.periodic_device_status_display`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S distillation of the Media Control NDA. Owned-redrawn.
> A desk accessory shows a LIVE device value (the current media position) by polling the device each run-cycle and re-rendering the formatted display, redrawing ONLY the characters that CHANGED since the last frame (a per-char dirty diff) so the display does not flicker. On a device error it degrades: try the other position unit, or stop polling that channel.

## ALGORITHM (language-neutral, owned-redrawn)
1. on each DARun (the periodic desk-accessory tick), if this channel WANTS display: call MCReadPos(channel, unit) to get the current position; on a timeout error, spin a wait-cursor retry (a transient device-busy); on an unsupported-unit error, FALL BACK to the other unit (frames<->times) and re-read.
2. FORMAT the value (multi_unit_position_codec: long -> MM:SS:FF or frame string, right-justified to a fixed field).
3. DIFF vs the last frame: for each character position i, if newStr[i] != oldStr[i], first draw a blank/cover at i wide enough to erase the old glyph (handle the colon/space cases), then draw the new char at i. Save newStr as the last frame.
4. the CHAPTER field is drawn similarly with its own old-value cache (force-redraw flag on error, '--' on no-value, >99 -> mod 100 to keep 2 digits).
5. throttle: an ActiveCtr cycles channels so not every channel is polled every tick when inactive.

## DATA MODEL
- per-channel: WantDisplay flag, displaytog (current unit), MyOldString1 (last formatted frame), myOldChapter, ForceDsply.
- the fixed display field geometry (column/row + char stride).
- ActiveCtr (the round-robin throttle).

## INVARIANTS
- redraw is per-CHARACTER dirty-diff (only changed positions repainted) -> no whole-field flicker.
- a changed char is ERASED (blank cover) before the new glyph is drawn (variable-width safe).
- a device timeout is transient (wait-cursor retry); a persistent error stops polling that channel (WantDisplay:=0).
- an unsupported-unit error falls back to the alternate unit before giving up.
- the chapter field caps at 2 digits (>99 -> mod 100) and shows '--' when unknown.

## EVIDENCE
DAAction DARun at MediaCtlNDA.pii ~330-453: the MCReadPos poll + $2604 timeout wait-cursor retry + $2607/$2601 unit-fallback, the per-char `MyOldString1[i]<>MyString[i]` diff with the blank-cover, the chapter '>99 mod 100' + '--' handling, the ActiveCtr throttle. History: '1.0d16 changed display toggeling', 'chapter/track display bug where it would become more than two digits'.

## PROVENANCE
GS/OS 6.0.1 A.U.G/MediaCtl MediaCtlNDA.pii -- Dan Hitchens (DDH). (C) Apple 1988-1990. occ. 1.
