# prim.hi.custom_cdef_template_init - CANONICAL SPEC (Mac-leg HI behavior)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
When a custom (extended) control is created, the Control Manager sends the CDEF an initCtl message with a pointer to the resource/in-line TEMPLATE; the CDEF copies the template's NON-standard fields into the (already-allocated, standard-prefix) control record. The template is a VARIABLE-LENGTH parameter block whose first word is a pCount: the control accretes optional fields over releases, and pCount says how many are present. So Init is a PROGRESSIVE OVERRIDE:
  1. write BUILT-IN DEFAULTS for every custom field (so an old short template still yields a valid record).
  2. for each optional field, `lda [template]; cmp #minPCount; bcc done` - i.e. copy field N only if pCount >= the count at which field N was introduced.
This makes the template forward/backward compatible: a pCount-6 template and a pCount-12 template both init correctly; new fields are purely additive at the tail. Init also performs mode-dependent fixups (FrameControl halves the pen width in 320 mode; IconButton zeroes a NIL color ref to mean 'use default'; Thermodial copies value+scale and the optional color-table ref).

## DATA MODEL
- template = { pCount:word, ID:long, rect[8], procRef:long, flag:word, moreFlags:word, refCon:long, <custom fields...> }. The first 6 (through refCon) are the STANDARD template prefix; custom fields start at offset +26.
- the record = standard 62-byte control record + the CDEF's extended fields appended past octlVersion.
- pCount thresholds: FrameControl {6 base, 8 adds height/width, 9 adds penMask, 10 adds penPattern}; IconButton {7 base, 8 title, 9 colorTable, 10 displayMode, 11 keyEquiv, 12 initValue}; Thermodial {8 base value/scale, 9 colorTable}.

## INVARIANTS
1. DEFAULTS FIRST, then override: a field absent from the template (pCount too low) keeps its built-in default - an old template is never invalid (the additive-template invariant; this is what lets the control grow new params without breaking existing resources).
2. The optional-field tests are MONOTONE in pCount (each `cmp #N; bcc done` with N ascending), so the copy stops at the first absent field - the template fields MUST be ordered by the release that introduced them.
3. The standard prefix is fixed; custom fields are tail-appended ONLY (never inserted) - mirrors the control_record 'base frozen, extended appended' invariant.
4. Mode fixups (320 half-width) run AFTER the copy so they apply to whatever value (default or template) ended up in the field.
5. A NIL ref in an optional ref field means DEFAULT, distinct from 'field absent' - both must yield the default but via different paths (IconButton 6/8/89 'leave zero as an indicator' bug fix: a moved default-color-table pointer corrupted the control; the fix stores NIL and resolves to default at draw time, not init time).

## EVIDENCE
- FrameControl.aii InitControl: fills gray/black/invisible pattern + solid pen-mask defaults, then `lda [ctlParam]; cmp #8/#9/#10; bcc @done` to pull height/width, pen mask, pen pattern; then `_GetMasterSCB ... and #$80; bne @640` halves width in 320.
- IconButton.aii initCtl: `cmp #9 ... cmp #8 (title) ... cmp #10 (displayMode) ... cmp #11 (keyEquiv) ... cmp #12 (initVal)` progressive copy; the 6/8/89 comment documents Invariant 5.
- thermodial.aii InitControl + GetColorFromTemplate: `cmp #9` to decide colorTable presence.

## PROVENANCE
- Source: GS/OS 6.0.1 - `GSToolbox/Sys.Resources/FrameControl.aii` (InitControl), `IconButton.aii` (initCtl), `thermodial.aii` (InitControl/GetColorFromTemplate).
- Authors: Xavier Schott, Dave Lyons (FrameControl); Konstantin Othmer, Monte Benaresh, Dave Lyons (IconButton); Don Brady, Monte Benaresh, Dave Lyons (Thermodial).
- Leg / piece: GS/OS leg . tb.sysresources . occ.3
- Owned-redrawn: re-authored; no Apple code copied.
