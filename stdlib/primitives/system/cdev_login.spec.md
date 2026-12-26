[MERGE CANDIDATE — no new spec file. Fold into code_resource_converter + resource_store.]

ADD to stdlib/primitives/io/code_resource_converter.spec.md PROVENANCE (occ 1 -> 2): "+ GS/OS 6.0.1 Control
Panel CDEVMgr (CtlPanelIntfs/CDEVMgr.pii, Michael V. Stein 1990) = a documented CLIENT: it calls
ResConverter(GetCodeResConverter, CDEV_ResType($8018), login), LoadRes(CDEV_ResType) to get the relocated-on-read
runnable CDEV code, HLock + Disp(machineCDEV,...) to run it, then ReleaseRes(zombie) + ResConverter(...,logout).
This is the CONFIRMING second instance of the spec's own claim that CDEF/defproc CODE resources load through
exactly this relocate-on-read path — the CDEV is a code resource made runnable straight from the fork."

ADD to stdlib/primitives/io/resource_store.spec.md EVIDENCE (occ-bump): "+ the canonical SYSTEM resource-type-ID
namespace from the Resource Mgr interface (CtlPanelIntfs/RESMGR.H, ResMgr.pii): rIcon=$8001, rPicture=$8002,
rControlList=$8003, rControlTemplate=$8004, rWindow=$8005, rString=$8006, rStringList=$8007, rMenuBar=$8008,
rMenu=$8009, rMenuItem=$800A, rTextForLETextbox2=$800B, rCtlDefProc=$800C, rCtlColorTbl=$800D, rCDEVCode=$8018,
rCDEVFlags=$8019, rTwoRects=$801A — the high-bit-set ($8000+) = Apple-reserved system resource type band; +
the ResourceConverter login=1/logout=2 flags. The rControlTemplate($8004) type is the on-disk form of
prim.hi.control_template; rCtlDefProc($800C)/rCDEVCode($8018) are the code-resource types loaded via
code_resource_converter."

The Tool30 Resource-Mgr CALL LIST (40 calls, dispatcher inline 0xNN1e) is ORIGINAL interface-binding
composition (the dispatcher idiom is already prim.system.tool_dispatch / prim.io.call_dispatch) — NOT a new
primitive; noted here only so the curator does not re-fork it.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
