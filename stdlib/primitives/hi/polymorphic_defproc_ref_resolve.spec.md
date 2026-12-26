# prim.hi.polymorphic_defproc_ref_resolve — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.polymorphic_defproc_ref_resolve`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 Control Manager). No Apple code copied.
> ROLE: The Control Manager's polymorphic CtlProc RESOLVER — the single routine that, BEFORE dispatching any message, decodes a control's `CtlProc` slot (a tagged union of {standard-defproc-number, custom code pointer, super-control code pointer, super-control resource ID, internal manager-hosted ID}) into a concrete handler address AND its calling convention. One `CMDispatch` entry thereby serves built-in, custom-pointer, resource-backed, and manager-hosted (LineEdit / TextEdit / Menu / List) defprocs uniformly. The kind is inferred from high-bit tags on the stored value plus one flag bit — the reference IS its own type descriptor.

## ALGORITHM

`CMDispatch` saves the caller's message/task word and (through the patch vector) enters `RealCMDispatcher`, which dereferences the control handle to `ctlPtr` and then resolves `CtlProc` as a tagged union in one linear cascade of tag tests, never invoking the defproc before the kind is known:

1. **Super vs. legacy (bit 15 of `CtlProc+2`).** Read the high word of `CtlProc`; `bpl` (bit 15 clear) branches to the legacy `DoOldWay` path. Bit 15 set marks a super control (the modern reference form).

2. **Legacy path (`DoOldWay`).** Read the low 24 bits of `CtlProc` as two overlapping words (low word = bytes 0-1 at offset 0, middle word = bytes 1-2 at offset 1). If EITHER is non-zero the slot is a raw pointer to a custom CDEF → `do_custom` → `customDispatch` (a `jsl long_call` to that pointer). If BOTH are zero the slot is a standard built-in: read the high word of `CtlProc` (bytes 2-3) — the low 24 bits being zero, the defproc NUMBER lives in the HIGH byte (byte 3). Mask off the super bit (`and #$7FFF`), then `xba` to move that number (already a word offset, = slot×2) into the low byte, and index the `my_procs` word table (simple button / check box / radio / scroll bar / grow box) via `standardDispatch`.

3. **Super path: pointer-or-ID (`FctlProcRefNotPtr` in `ctlMoreFlags`).** For a super control, read `ctlMoreFlags` and test `FctlProcRefNotPtr` ($1000). Clear → the reference is a code POINTER (carry clear → `CallByThisPtr`). Set → the reference is a resource ID (carry set → `CallByThisID`). The full 32-bit reference is loaded into A/Y with the message preserved in X across the branch.

4. **`CallByThisPtr`.** Re-shuffle the register pair so A holds the low word and X the middle/high bytes of the procPtr with the message in Y, then fall into `customDispatch` (the same `jsl long_call` used by custom pointers).

5. **`CallByThisID` — internal-ID vs. real-resource discriminant.** Test whether the ID's low word AND middle word are BOTH zero. If so the ID is an INTERNAL sentinel where only the high byte carries meaning (e.g. `$80000000` simpleButton … `$8D000000` picture): mask the super bit (`and #$007F`), range-check against `LastSpecial+1`, and index `WhereTable`. Its entries route:
   - `OldBuiltIn` (simpleButton / check / radio / scrollBar / grow) → `StandardDispatch` (the `my_procs` number table).
   - `DoStatText` → `StatTextProc`, `DoPicture` → `PicProc` → `CustomDispatch` (in-manager built-in defprocs).
   - `ItsALineEdit` / `ItsATextEdit` / `ItsAPopUp` / `ItsAList` → fetch the hosting manager's defproc pointer at runtime (`_GetLEDefProc` / `_TEGetDefProc` / `_GetPopUpDefProc` / `_GetListDefProc`) and join at `JoinExternal` → `CustomDispatch`.
   Otherwise the ID is a genuine resource ID → `NotSpecial`: mask the super bit (`and #$7FFF`), `LoadCodeResource` (type `rCtlDefProc`), `CustomDispatch` the single message, then `ReleaseResource` (load-use-release; ties `prim.io.transient_resource_borrow`).

Every arm converges on exactly one of two calling conventions — `standardDispatch` (message in X → `my_procs` jump table) or `customDispatch` (defproc address in A/X, message/task in Y → `jsl long_call`) — so resolution and dispatch are cleanly separated: the resolver only decides WHICH handler and HOW to call it.

## DATA MODEL

- `CtlProc` (long, at `NewCtlRecord.CtlProc`): the tagged-union slot. High word (`CtlProc+2`) bit 15 = super-control tag. When it is a standard built-in, the low 24 bits are zero and the HIGH byte of the high word (byte 3) is the defproc number — a word offset (= slot×2) into `my_procs`, reached via `and #$7FFF` then `xba`.
- `ctlMoreFlags` (word, offset `octlMoreFlags`=60): carries `FctlProcRefNotPtr` ($1000) — set ⇒ `CtlProc` holds a resource ID, clear ⇒ it holds a code pointer (only consulted on the super path).
- Internal-ID sentinels: 32-bit constants whose low three bytes are zero and whose high byte is the class index (`simpleButtonControl`=$80000000 … `pictureControl`=$8D000000). `WhereTable` is a word jump table indexed by that high byte after masking; `LastSpecial` bounds it.
- `rCtlDefProc`: the resource type used to load a resource-backed CDEF in the `NotSpecial` arm.
- Two calling conventions: `standardDispatch` (message in X indexes `my_procs`) and `customDispatch` (A/X = defproc addr, Y = message/task, `jsl long_call`, symmetric handle save/restore around the call).

## INVARIANTS

- **HIGH-BIT DISCRIMINANT SELECTS SUPER vs. LEGACY.** Bit 15 of `CtlProc+2` (`bpl DoOldWay`) chooses the modern super-control resolver over the legacy pointer/number path. A valid 24-bit code address never sets that bit, so the tag is stolen for free (ties `prim.system.pointer_highbit_flags`). [channel: internal]
- **REFERENCE KIND FROM `ctlMoreFlags`.** On the super path, `FctlProcRefNotPtr` ($1000) is the single bit that distinguishes a resource ID (`CallByThisID`) from a raw code pointer (`CallByThisPtr`); nothing else disambiguates the two 32-bit values. [channel: internal]
- **ALL-ZERO LOW-24-BITS ⇒ INTERNAL SENTINEL ID.** In `CallByThisID`, an ID whose low word and middle word are both zero is an internal class sentinel routed through `WhereTable` (built-in / manager-hosted defprocs); any other value is treated as a real resource ID and loaded. [channel: internal]
- **LEGACY ZERO-POINTER ⇒ STANDARD-BY-NUMBER.** In `DoOldWay`, a `CtlProc` whose low 24 bits (bytes 0-2) are zero means "standard built-in, dispatch by number" (`my_procs`, the number taken from the high byte); a non-zero low-24-bits value means "custom code pointer, dispatch by call". [channel: internal]
- **RESOLUTION PRECEDES DISPATCH; MESSAGE THREADED UNTOUCHED.** The task/message word is saved/restored across every union test and delivered to the resolved handler unchanged — in X for `standardDispatch`, in Y for `customDispatch` — so the outcome is identical regardless of which union arm was taken. [channel: internal]
- **MANAGER-HOSTED DEFPROCS RESOLVE LATE.** LineEdit / TextEdit / Menu / List sentinels do not store an address; the resolver asks the hosting manager for its current defproc pointer at dispatch time (`_Get*DefProc`) before joining `CustomDispatch`, so those defprocs may relocate between calls. [channel: side-effect]
- **RESOURCE-BACKED DEFPROCS ARE LOAD-USE-RELEASE.** The `NotSpecial` arm brackets a single `CustomDispatch` with `LoadCodeResource` … `ReleaseResource` (type `rCtlDefProc`), so a resource CDEF is resident only for the duration of one message. [channel: side-effect]
- **THE RESOLVER IS SHARED WITH CONSTRUCTION.** The identical tag decode (`TemplateRecord.MoreFlags` → `FctlProcRefNotPtr` → `CallByThisID` / `CallByPtr`) runs at `NewControl` time to obtain `recSize`/`initCntl` before the record exists, and the super bit is written into `ctlProc+2` with `ora #$8000`; construction and dispatch cannot drift because they call the same resolver. [channel: internal]

## IMPROVEMENT

none

## EVIDENCE

- `CMDispatch PROC EXPORT` (label `CMDispatch`, ~L4297) saves the message, enters via the patch vector `oCMDispatcher`; `RealCMDispatcher` (label, ~L4316) `jsr dereference`, then `ldy #NewCtlRecord.CtlProc+2 / lda [ctlPtr],y / bpl DoOldWay` (super-vs-legacy at ~L4325-4327).
- Super path (~L4334-4349): `ldy #NewCtlRecord.ctlMoreFlags / lda [ctlPtr],y / and #FctlProcRefNotPtr / beq ItsAPtr` sets carry for a resource ID; the reference is loaded into A/Y and `bcs CallByThisID / bra CallByThisPtr`.
- `DoOldWay` (~L4351-4374): tests the low 24 bits of `CtlProc` — the two overlapping words at offsets 0 and 1 (`bne do_custom` twice) → `do_custom`/`customDispatch`; else reads the high word (`CtlProc+2`) and falls into `standardDispatch`, which does `and #$7FFF` / `xba` ("Get standard defProc number into low byte", ~L4369-4370: number is in the high byte) before `jmp (my_procs,x)` (`simp_proc`/`check_proc`/`radio_proc`/`scroll_proc`/`grow_proc`).
- `CallByThisPtr` (label, ~L4439) reshuffles regs and `bra CustomDispatch`. `CallByThisID` (label, ~L4468-4499): `lda 1,s … lda 2,s` both-zero test, `and #$007F`, `cmp #LastSpecial+1`, `jmp (WhereTable,x)`; `WhereTable` entries `OldBuiltIn`/`DoStatText`/`ItsALineEdit`/`ItsATextEdit`/`ItsAPopUp`/`ItsAList`/`DoPicture` with class constants `simpleButtonControl`=$80000000 … `pictureControl`=$8D000000.
- `NotSpecial` (~L4512-4549): `and #$7FFF`, `LoadCodeResource` (type `#rCtlDefProc`), `CustomDispatch`, `ReleaseResource`. External sentinels (~L4610-4678) `_GetListDefProc`/`_GetPopUpDefProc`/`_TEGetDefProc`/`_GetLEDefProc` → `JoinExternal` → `CustomDispatch`.
- `octlMoreFlags equ 60` (~L2220); `FctlProcRefNotPtr equ $1000` (`SuperEquates.asm` L56 / `CtlCustomEqus.asm` L180); `rCtlDefProc equ $800C` (`SuperEquates.asm` L410).
- Shared-with-construction: `NewControl2.asm` `and #FctlProcRefNotPtr / beq IsPtr … bcc CallByPtr / jsr CallByThisID` (~L482-500) and `ora #$8000 ;set the highest bit - indicates super` writing `ctlProc+2` (~L687). (CR-terminated source; labels authoritative, line numbers approximate. Source-verified against `GSToolbox/ControlMgr/ControlMgr.asm` + `NewControl2.asm`.)

## PROVENANCE

GS/OS 6.0.1 Control Manager (`GSToolbox/ControlMgr/ControlMgr.asm`, `NewControl2.asm`; `RealCMDispatcher` / `CallByThisID` / `CallByThisPtr`). Steven Glass (super-control dispatch, 05-11 Oct 88), David A. Lyons. Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.hi.cdef_dispatch` (the message-indexed CDEF trampoline this resolver hands off to), `prim.hi.control_class_probe` (read-only classification by `ctlProc` hi-word), `prim.system.pointer_highbit_flags` (the super high-bit tag; folds the former `pointer_msb_variant_tag`), `prim.system.plugin_declared_record_size` (the same resolver fetches `recSize` at construction), `prim.io.transient_resource_borrow` (the `NotSpecial` load-use-release arm).
