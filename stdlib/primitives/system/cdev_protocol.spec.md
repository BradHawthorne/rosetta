[MERGE CANDIDATE — no new spec file. Fold into stdlib/primitives/hi/defproc_dispatch.spec.md.]

ADD to defproc_dispatch PROVENANCE (occ 7 -> 8): "+ GS/OS 6.0.1 Control Panel CDEV protocol (CtlPanelIntfs/
CDEVMgr.pii Disp, Michael V. Stein 1990): a control-panel plugin (CDEV) is a defproc invoked by a small message
Disp(message,data1,data2,codePtr) over the 16-message CDEV lifecycle vocabulary (machineCDEV=1, boot=2,
init=4, close=5, events=6, create=7, about=8, rect=9, hit=10, run=11, + reserved/never-used to 16)."

ADD to defproc_dispatch INVARIANTS the CAPABILITY-ADVERTISING variant note: "A plugin/defproc MAY advertise
WHICH messages it answers via a response bitmask (the CDEV want* mask: wantMachine=1, wantBoot=2, wantInit=8,
wantClose=16, wantEvents=32, wantCreate=64, wantAbout=128, wantRect=256, wantHit=512, wantRun=1024, +
updateSSfromBRAM, CanBeUnActive). The host sends a message only if the corresponding want* bit is set — the
defproc protocol is negotiated, not assumed-complete. This is the host-plugin generalization of the
control-CDEF's 'answer only the messages you implement, unknown -> null' invariant (cdef_dispatch): the CDEV
makes the answered-set EXPLICIT (a bitmask) rather than implicit (a null-return)."

The Disp call mechanics (the stack-rewrite indirect call to the plugin's code pointer) are
prim.system.rtl_trampoline_call (a sibling; formerly minted as stack_rewrite_indirect_call, folded 2026-07-06), NOT part of defproc_dispatch.

## EVIDENCE
Recognition MATCH to prim.hi.defproc_dispatch: a per-class/per-plugin proc invoked by a small message code, result via the param block. The CDEV protocol is a control-panel-plugin specialization. NET-NEW facet to fold = the WANT-BITMASK capability negotiation (the plugin advertises its answered-message set explicitly). MERGE: occ-bump 7->8 + add the CDEV instance + the want-bitmask invariant. Per method v3 keep-guts-fold-evidence.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
