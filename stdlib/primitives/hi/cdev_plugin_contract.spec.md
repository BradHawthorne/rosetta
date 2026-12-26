# prim.hi.cdev_plugin_contract — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.cdev_plugin_contract`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A Control-Panel CDEV is a single code resource exporting ONE entry, AppleShare_DEFPROC(message, data1, data2) -> Longint. The host (cdev_host_contract) calls it once per lifecycle event with an Integer message selector and two Longint args whose meaning is message-keyed. The body brackets EVERY call in a data-bank save/restore (SaveDB/RestoreDB) so the host's DBR is never corrupted, dispatches on `message` via a switch, and returns a per-message result (e.g. for Boot, *(int*)data1 := 1 asks the Control-Panel NDA to draw an X over the icon). The canonical message set + their data contract: InitCDEV (the CDEV's controls already exist; do per-show setup, data1=unused), CreateCDEV (data1=GrafPortPtr; create the controls via NewControl2 into that port), MachineCDEV (return 0/keep-or-reject by machine), BootCDEV (boot-time, run headless auto-logon; data1=icon-X out-flag), CloseCDEV (tear down), RunCDEV (null/idle tick -> poll background work), EventsCDEV (data1=WmTaskRecPtr, data2=GrafPort; pre-filter the event, may rewrite what=nullEvt to swallow a keystroke), AboutCDEV (data1=port; add the about text control), HitCDEV (data1=the hit control handle). The plug-in owns its controls but draws into the HOST's window/port; it must be re-entrancy-safe (BootCDEV can fire inside the host's DeskShutDown -> never call DeskStartUp/DeskShutDown from inside a CDEV, the 13-Mar-91 fix).

## DATA MODEL
in: message:Integer (selector); data1:Longint (port | task-rec-ptr | icon-flag-ptr, message-keyed); data2:Longint (port for Events). out: Longint result (message-keyed). The CDEV declares its capabilities to the host via the wantXXX bitmask resource (see cdev_host_contract) so the host only sends messages the plug-in opted into. Controls are NewControl2'd into data1's GrafPort; the plug-in keeps control handles in its own globals.

## INVARIANTS
- Every dispatch is bank-bracketed: dbr=SaveDB() at entry, RestoreDB(dbr) at exit, on EVERY path (the CDEV runs with the host's unknown DBR).
- The plug-in must NOT start/stop shared managers it does not own (DeskStartUp/DeskShutDown) - BootCDEV is reachable while the host is mid-DeskShutDown, so doing so is doubly re-entrant and crashes (DAL 13-Mar-91).
- draw/create messages target data1's port, never FrontWindow() assumptions; the host owns the window.
- EventsCDEV may CONSUME an event by rewriting taskRec->what=nullEvt (e.g. swallow ':'/'/' in the user-name field, or a 32nd character) - a look-only-style filter, never a semantic mutation of the host.
- BootCDEV is the HEADLESS path: no dialogs unless a password is actually required; it must be runnable before the desktop is up.
- Capability messages the plug-in did not opt into (wantXXX) are never delivered (host-enforced) -> the body may assume only its declared subset.

## EVIDENCE
Appleshare.c AppleShare_DEFPROC switch over the 9 messages with the SaveDB/RestoreDB bracket; the 13-Mar-91 DAL AutoLogon.c comment removing DeskStartUp/DeskShutDown ('BootCDEV time happens within DeskShutDown, so we were accidentally re-entrant in a big way'); the GAB 07/01/91 BootCDEV `*(int*)data1=1` icon-X handshake; the EventsCDEV taskRec->what=nullEvt keystroke swallow. Cross-checked against cdev_host_contract (the host that emits these messages).

## PROVENANCE
Scott Kuechle (CDEV+AFP/ASP client), Michael V. Stein/MSD, David A. Lyons (DAL), G. Branche (GAB), David Su/tde/Rick Hoiberg/srk (DES kernel, Paramis Corp + Apple 1986-91). MODE-S owned-redrawn. occ. 1.
