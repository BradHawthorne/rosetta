# prim.io.firmware_fatal_screen_alert — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.firmware_fatal_screen_alert`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## algorithm
When a slot card dies, its death-vector handler runs in a degraded context where the GS/OS toolbox may be unavailable — so the alert is painted by HAND on the 40-column text screen rather than via a window/dialog: (1) SAVE text state (_SaveTextState) and force text mode + clear screen via firmware (_FWEntry $FB2F / $FC58) + 40-column ($C00C); (2) BLACK-ON-BLACK RECOVERY: read the text color softswitch ($C022); if text and background are both black (the all-black case), force text white ($F0) so the message is visible; (3) draw a centered framed box by writing space/inverse-bar characters directly to the screen-line addresses ($600/$7A8 top+bottom, a LineTable of row base addresses for the sides), then OR #$8080 (set high bits = normal video) each message-line character into its screen position; (4) format the death detail INTO the message strings beforehand: the card's P register, PC (bank+addr), BRK value (hex-formatted from the card's Cn00 Card2MBPB), the card firmware version ($CnF7), and the time of death (_ReadAsciiTime); (5) if currently in ProDOS-8, RESTORE the $BF00->$BF4B MLI jump first so the user can still save work to local disks (the card had captured it); (6) DRAIN the keyboard (wait + clear $C010 strobe in a delay loop) before accepting a key, so a held key doesn't instantly dismiss; (7) accept Return to dismiss (restore text state) OR Esc to escape into the EtherTalk CDA via _SendRequest to 'Apple~EtherTalkCDA~' with reqCode $8000.

## data model
Card2MBPB = $AE in the card's $Cn00 page (P / PC(3) / BRK(1)). MB_ZP = $FB (ptr to $Cn00). Text-screen line bases: $400/$428/$4A8/$528/.. + a LineTable of 10 row addresses. $C022 = text-color softswitch (black-on-black test). $C00C = 40-column. $C010 = keyboard strobe; $C000 = keyboard data; $C068 = STATEREG (saved/masked during the kbd drain). Message buffers: TextLine1/b/2/4, Button2 (hex fields patched in). _SaveTextState/_RestoreTextState, _ReadAsciiTime, _HexIt, _SendRequest toolbox calls; _FWEntry for text/clear.

## invariants
- the alert is painted by DIRECT screen writes (OR #$8080 normal-video chars into $4xx/$5xx/$6xx/$7xx line addresses), NOT via the Window/Dialog toolbox — because the toolbox may be dead when the CARD died; the renderer assumes only firmware + screen RAM.
- BLACK-ON-BLACK RECOVERY: if $C022 reads all-black, force text white ($F0) — a fatal alert that is invisible is worse than useless (16-Oct-92 DAL fix).
- in ProDOS-8, RESTORE $BF01->$BF4B (the real MLI entry) BEFORE showing the alert, because the card had patched $BF01 to its own entry and is now dead — without this the user cannot save to local disk (25-Mar-93 DAL fix).
- DRAIN the keyboard (delay + clear strobe) before reading a dismiss key, so a key held at death does not auto-dismiss; STATEREG ($C068) is saved/masked across the drain and restored.
- the death detail (P/PC/BRK/version/time) is read from the CARD's $Cn00 Card2MBPB and hex-formatted into the message strings before paint — the alert is diagnostic, not just 'it died'.
- Esc escapes to the EtherTalk CDA via _SendRequest('Apple~EtherTalkCDA~', reqCode $8000); if that fails (bcs) it stays in the alert (21-Oct-92 DAL).

## evidence
CardDied / ShowPrettyMessage / GetKeypress (ETalk.aii). SetupCardDied installs CardDied as the Q&D debug exception handler via RamDispatch ($0072). ShowPrettyMessage: _SaveTextState; $C022 all-black -> #$F0 (16-Oct-92); _FWEntry #$FB2F (text) / #$FC58 (clear); $C00C 40-col; frame draw via LineTable + OR #$8080; @theText loop ORs TextLine*/Button2 into screen. CardDied: P8 -> restore $00BF01<-#$BF4B (25-Mar-93); GetHexValue from Card2MBPB; _ReadAsciiTime; $CnF7 version. GetKeypress: $C068 save/mask, delay loop clearing $C010, read $C000, restore. Esc -> _SendRequest theCDAName reqCode $8000 (21-Oct-92).

## provenance
David A. Lyons (DAL, the 13/16/21-Oct-92 + 25-Mar-93 death-handler fixes), Mark S. Day (MSD); Wes (the GSOSmsgHandler QuickMail note); Apple 1992-93. EtherTalk driver ETalk.aii (CardDied/ShowPrettyMessage/GetKeypress/FWEntry). MODE-S owned-redrawn. occ. 1.

## improvement note
bugfix-encoded: FOUR dated fixes hardened this renderer (16-Oct-92 black-on-black visibility; 21-Oct-92 Esc-to-CDA; 13-Oct-92 delay+kbd-clear before dismiss; 25-Mar-93 restore $BF4B for P8 save-your-work) — each is a real fatal-path robustness invariant the canonical entry freezes. The 'show card version + time of death' (13-Oct-92) makes it a diagnostic, not a bare alert.
