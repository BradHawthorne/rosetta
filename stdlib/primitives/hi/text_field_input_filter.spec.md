# prim.hi.text_field_input_filter — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.text_field_input_filter`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Filter keystrokes into a settings TEXT FIELD at the CDEV event-message level -- reject an illegal character set, enforce a max length, but always allow the editing keys -- by rewriting the offending event to a null event.

## ALGORITHM
On the CDEV's event message (hem), the event record is passed by pointer; the filter inspects keyDown/autoKey events bound for the username LineEdit: (1) CHARSET REJECT -- if the typed char is a filesystem-illegal character (':' or '/'), emit a bad-keypress beep (SysBeep2 sbBadKeypress) and REWRITE the event's 'what' field to a null event so the LineEdit never sees it. (2) MAX-LENGTH CLAMP -- if the field is already at the max (the user name max is 31 = unamelen), reject FURTHER printable input the same way (an alert 'the user name can only be 31 characters long' + null the event), BUT EXEMPT the editing keys: delete ($7F), clear ($18), tab ($09), left-arrow ($08), right-arrow ($15) are always allowed through (so the user can still edit/navigate a full field). (3) PASS-THROUGH -- any allowed key is left untouched for the Dialog/LineEdit to process. The filter mutates the event IN PLACE (sets what=nullEvt) to swallow a rejected key -- the cleanest way to veto input without owning the LineEdit's internals.

## DATA MODEL
the event record (via data1 ptr): what@owhat, message@omessage (char = message & $ff). The illegal set = {':','/'}; the max = unamelen (31); the editing-key allowlist = {$7F delete, $18 clear, $09 tab, $08 left, $15 right}. ghl reads the current LineEdit text length (LEGetTextHand + LEGetTextLen). nullEvt = the swallow value.

## INVARIANTS
- REJECT BY NULLING THE EVENT: a vetoed keystroke is swallowed by rewriting the event's 'what' to a null event (in place), so the LineEdit never receives it -- the filter does not reach into the control. [channel: side-effect (event mutated)]
- CHARSET REJECT IS FILESYSTEM-SAFE: ':' and '/' (path separators) are rejected with a bad-keypress beep because the name becomes part of a pathname/identity. [channel: output (rejected set)]
- MAX-LENGTH EXEMPTS EDITING KEYS: at the length cap, printable input is rejected (with an alert) but delete/clear/tab/left/right are ALWAYS allowed so a full field stays editable/navigable. [channel: output (allowlist)]
- CHAR IS THE MESSAGE LOW BYTE: the typed character is event.message & $ff; the test runs only for keyDown/autoKey. [channel: record-layout]

## IMPROVEMENT
none

## EVIDENCE
netprinter.aii hem: `ldy #owhat/lda [data1],y/cmp #keyDownEvt|autoKeyEvt`; `ldy #omessage/lda [data1],y/and #$ff/cmp #':'|'/'` -> `pea $0008/_SysBeep2`(sbBadKeypress) + hem4 (`lda #nullEvt/sta [data1],owhat`); the length path `jsr ghl/cmp #unamelen/bcc ok`, then the editing-key allowlist (`cmp #$7f/$18/$9/$8/$15 beq ok`) before `lda #emess1/jsr dam` + null the event. netdata.aii emess1 'The user name can only be 31 characters long.', edctl (editLineControl, username, NameLen), usertitle 'User Name:'.

## PROVENANCE
Michael V. Stein (the filter), David A. Lyons (25-Aug-92 SysBeep2 sbBadKeypress). occ. 1 (NEW; the CDEV settings-text-field input filter).
