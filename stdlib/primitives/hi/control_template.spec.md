# prim.hi.control_template — CANONICAL SPEC (the self-describing variadic NewControl2 template ABI)

**CANONICAL PRIMITIVE:** `prim.hi.control_template`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation of the GS/OS 6.0.1 Control Panel new-control interface headers
> (CtlPanelIntfs/NewControls.h + NewInterface.h/.pii). Owned-redrawn. The CREATION-TIME data model of the
> super-control system: a self-describing variadic NewControl2 template param-block, one record shape per
> control class, with the class encoded in a high-bit-flagged procRef. The DATA TWIN of `prim.hi.control_record`
> (the 62-byte runtime CtlRec this template instantiates).

## ALGORITHM (language-neutral, owned-redrawn — a DATA model, not a routine)

A control is created from a TEMPLATE: a flat param-block whose layout is shared across all classes for the
first fields and class-specific after. The shared prefix is:
  { pCount:W, ctlID:L, ctlRect:Rect, ctlProcRef:L, ctlFlag:W, ctlMoreFlags:W, ctlRefCon:L, <class-specific...> }
Key encodings:
- **pCount** is the FIRST word = the number of parameters that follow — the template is self-describing and
  FORWARD-COMPATIBLE: a newer manager reads pCount to know how many fields the (possibly older/newer) template
  carries; extra fields can be appended without breaking old callers.
- **ctlProcRef** is a 32-bit class selector with the HIGH BIT SET: $80000000=simpleButton, $81=statText,
  $82=check, $83=editLine, $84=radio, $85=editText, $87=popUp, $88=scrollBar, $89=list, $8A=grow,
  $8B=iconButton, $8D=picture. The high bit marks 'this is a standard-class ID, not a code-pointer'.
- **ctlMoreFlags** carries `fCtlProcRefNotPtr` ($1000): when set, ctlProcRef is a class ID (the manager
  supplies the CDEF); when clear, ctlProcRef is a literal pointer to a custom CDEF. Plus fCtlActive/
  fCtlCanBeActive/fCtlWantEvents control-state bits.
- The class-specific tail differs per class: simpleButton/radio/check add {TitleRef:L, [InitialValue:W,]
  colorRef:L}; popUp adds {TitleWidth:W, MenuRefRef:L, InitialValue:W}; editLine adds {ctlMaxSize, ctlDefaultRef,
  ctlTextSize}; list adds the list geometry+draw-proc+mem fields; statText adds {ctlTextRef, ctlTextSize}.
  Title/menu/text refs are RESOURCE IDs (the top-2-bits-set convention) or pointers.

The MANIFEST facet (FlagsRec, the plugin descriptor) is the same self-describing-record idea applied to a
plugin: { CDEVFlags:W (the response BITMASK — which of the 16 messages the plugin answers: wantMachine..
wantRun + updateSSfromBRAM + CanBeUnActive), Enabled:B, Version:B, Machine:B, [System:B,] DataRect:Rect,
name:Str15, author:Str32, versStr:Str8 }. It is the manifest RECORD that prim.io.plugin_discovery_cache caches
and prim.io.plugin_capability_probe gates on.

## DATA MODEL

- template prefix (all classes): pCount:W, ctlID:L, ctlRect:Rect(8B), ctlProcRef:L, ctlFlag:W, ctlMoreFlags:W,
  ctlRefCon:L. Class tail: per the class table above.
- the runtime CtlRec (NewCtlRec) this instantiates: {ctlNext, ctlOwner, ctlRect, ctlFlag, ctlHilite, ctlValue,
  ctlProc, ctlAction, ctlData, ctlRefCon, ctlColor, ctlReserved[16], ctlID:L, ctlMoreFlags:W, ctlVersion:W} —
  the super-control extension (ctlID/ctlMoreFlags/ctlVersion appended past the classic CtlRec). See
  prim.hi.control_record for the frozen 62-byte base.
- the manifest record (FlagsRec): response-bitmask + machine/version gates + name/author/version metadata.

## INVARIANTS

- pCount is the leading word and is AUTHORITATIVE for the field count — the template is forward/backward
  compatible by reading pCount, never by a fixed sizeof (additive-extensible: append fields, bump pCount).
- ctlProcRef high bit = standard-class-ID; combined with fCtlProcRefNotPtr it distinguishes class-id from
  custom-CDEF-pointer — a custom control is the SAME template with a pointer procRef and the flag clear.
- Title/menu/text refs follow the top-2-bits-set = resource-ID convention (else pointer) — the template
  references content by resource ID so the control is resource-driven (skinnable).
- The class tail is class-specific but the shared prefix (through ctlRefCon) is IDENTICAL across all classes —
  generic control code can read id/rect/proc/flags/refcon without knowing the class.
- The manifest FlagsRec CDEVFlags bitmask is the SAME 16-message vocabulary the CDEV dispatch uses (each want*
  bit = answers message N) — the descriptor and the dispatcher share one enum (additive: the later headers
  added updateSSfromBRAM/CanBeUnActive without renumbering the base messages).

## EVIDENCE

NewControls.h: the $8x000000 control-class enum, fCtlProcRefNotPtr/fCtlActive/fCtlCanBeActive/fCtlWantEvents,
NewCtlRec (ctlID/ctlMoreFlags/ctlVersion super-control tail), editLineCtl/listCtlRec/statTextCtl templates.
NewInterface.h/.pii: simpleButtonRec/RadioButtonRec/CheckButtonRec/PopUpRec templates (pCount=7 / 9), the
NewControl2 inline `tool 16,$31` taking {wind, inputType, reference}. FlagsRec in NewControls.h (the manifest).
The 16-message CDEV vocabulary + the want* response bitmask (machineCDEV..NeverUsed2, wantMachine..CanBeUnActive).

## PROVENANCE

GS/OS 6.0.1 Control Panel new-control interface — Michael V. Stein (CDEV headers, 1990); the control-class +
NewControl2 model from the Control Manager super-control work (Steven Glass, DAL). (C) Apple 1990. occ. 1.
CROSS-REF prim.hi.control_record (the runtime twin). Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only; a Pascal / C record family on demand (IM-shaped). Skinnable widgets are
created through these templates; the resource-ID content refs are the skin hook.
