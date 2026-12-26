# prim.io.system_resource_set - CANONICAL SPEC (GS/OS-leg, the chrome resource seam)

TAGS: {level: manager, form: spec-only}  DOMAIN: io/
OWNED - NO APPLE CODE COPIED. Behavior + format SPEC re-stated in our own words.

## ALGORITHM (language-neutral)
A toolbox/OS ships its built-in look as a SINGLE system resource file (here SYS.RESOURCES, filetype $F9 = 'system resource set') that the Resource Manager opens and adds to the GLOBAL resource search path at boot. Thereafter ANY manager resolves a stock chrome asset by a reserved-range resource ID and a type code, with no compiled-in data of its own. The file is a self-describing AGGREGATE of two resource kinds:
  (1) DATA resources - cursors (rMyCursor), icons (rIcon), error/alert strings (rErrorString/rAlertString), window color tables (rWindColor), control/window/menu templates (rControlTemplate/rWindParam1/rMenu), pstrings (rPString);
  (2) CODE resources - custom control defprocs (rCtlDefProc) and standalone code (rCodeResource), each compiled+linked separately and READ into the set by reference at build time (`read rCtlDefProc (id,Convert,locked) "X.Load"`).
The build tool (reziigs) compiles the textual resource descriptions, RESOLVES the `read` directives by linking the named code-resource load files in, and emits the one binary resource fork. Each resource declares attributes (locked / fixed / preload / nospecialmemory / Convert) that the Resource Mgr honors on load.

The addressing discipline is the load-bearing part: a RESERVED ID RANGE ($07FF0000..$07FFFFFF here) is partitioned by convention so the high word ($07FF) tags 'system' and the low word encodes the asset (often the OS error code for rErrorString, or a small ordinal for cursors/icons, with a +$0100 offset distinguishing 320-mode from 640-mode variants of the same asset: $07ff0001 640-mode I-beam vs $07ff0101 320-mode I-beam).

## DATA MODEL
- system resource FILE: filetype $F9; a resource fork built by the resource compiler; opened by the Resource Mgr at boot and inserted into the search chain (so it is the LAST-RESORT provider - app resources of the same ID shadow it).
- resource = {type:word, id:long, attributes:flagset, body:bytes}. type is a 16-bit code with bit 15 split: $80xx = a system/standard type (rIcon=$8001, rControlTemplate=$800B, rCtlColorTbl=$800D, rPString=$8006, ...); $07FFxxxx ids = the reserved system range.
- the `read` directive: a code resource is an EXTERNAL load-file linked in at compile (the .r names the file, the type, the id, and Convert/locked attrs). reziigs splices it in.
- attribute flags: locked (never purged), fixed (never moved), preload (loaded at file-open not on demand), nospecialmemory (not in bank-$00/$01 special pages), Convert (run the type's resource converter on load/save).
- the rErrorString mini-format: a pascal-ish text body `"<win>/<text>/^#<button>\0x00"` where the leading digit pair encodes window size + icon index (3=size3/no-icon legacy, 52=size5/icon-2-stop, 62=size6/stop, 7x=alert with 2 buttons), text may embed `*0..*3` substitution markers and `\0x0D` line breaks, and `^#n` / `^Label` name the default-button text.

## INVARIANTS
1. The system resource set is the LOWEST-PRIORITY provider in the search chain: an application resource of the SAME id+type SHADOWS it (so the look is overridable WITHOUT modifying the system file - this is the additive-skin hook).
2. Reserved ID range is sacred: $07FFxxxx ids are owned by the system; an app must not mint ids in that range (the convention is the only enforcement).
3. 320/640 mode variants of one asset differ by a +$0100 id offset (the consumer picks the variant by the current MasterSCB bit 7). Net: one logical asset = two physical resources.
4. Code resources are `locked` (a CDEF must not move while a control points at it) and `Convert` (the rCtlDefProc converter turns the load-file image into a callable code handle on load).
5. An rErrorString id == ($07FF0000 + the GS/OS error code) for OS errors; Finder/UI messages use ids past $07FF0080. So the error reporter computes the resource id arithmetically from the errcode - no lookup table.
6. preload+locked+fixed assets (cursors, alert icons, the disk-insert dialog) are resident from file-open so they are available during low-memory/error conditions (you cannot afford a load failure while reporting 'out of memory').
7. The file is built reproducibly from the textual .r + the externally-linked code resources; it carries NO app data - it is pure system chrome.

## EVIDENCE
- sys.resources.r: the `read rCtlDefProc (0x07FF0001,Convert,locked) "IconButton.Load"` lines + the `resource rMyCursor(0x07ff0001,...)`/`(0x07ff0101,...)` 640/320 pairs + the `rErrorString($07FF0010){...}` ids == $07FF0000+errcode + the rComment(2) 'used internally by the Toolbox, you can't open it directly'.
- makefile: `reziigs -rd sys.resources.r -o SYS.RESOURCES -t "F9"` (filetype $F9) + per-code-resource `LinkIIGS -x ... -o X.Load`.
- the +$0100 320/640 offset is consistent across all 7 cursors and 12 icons.

## PROVENANCE
- Source: GS/OS 6.0.1 - `GSToolbox/Sys.Resources/sys.resources.r`, `makefile`.
- Authors: David A. Lyons (DAL) - 6.0/6.0.1; (SS) - final.
- Leg / piece: GS/OS leg . tb.sysresources . occ.1
- Owned-redrawn: re-authored spec form; no Apple code copied.
