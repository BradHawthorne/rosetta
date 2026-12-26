# prim.io.code_resource_bind - CANONICAL SPEC (GS/OS-leg, load-and-bind executable resource)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
To make an EXECUTABLE resource (an rCDEVCode / rCodeResource = an OMF code image stored in a resource fork) CALLABLE at a known entry vector:
  1. LOGIN the code-resource CONVERTER for that resource type (GetCodeResConverter -> ResourceConverter(handle, type, loginAsApp)). The converter is what turns the on-disk OMF load-file image into a relocated, runnable code handle when LoadResource runs.
  2. ISOLATE the source fork (set resource-file depth 1 to that file) so the right code is found.
  3. LoadResource(codeType, id) -> a handle to the runnable code.
  4. LOCK / deref to a pointer (the code must not move while it is the live entry).
  5. WRITE that pointer into the call VECTOR: either patch a self-modifying `jml` operand (the host's single shared vector) OR call it via a stackful trampoline (-> prim.system.rtl_trampoline_call). The single-vector form means the bound code is re-pointed per active plug-in (and that shared vector is save/restored across re-entry).
  6. on unbind: unlock / zombie the code resource (ReleaseResource), and LOGOUT the converter when the host shuts down.
The key property: the host holds NO compiled-in knowledge of the plug-in's code - it is discovered, converted, and bound entirely through the resource system, so plug-ins ship and update independently.

## DATA MODEL
- the executable resource = an OMF code load-file stored as resource bytes (loaded by the CodeResConverter, which relocates it).
- the call vector = either a `jml absolute` whose 3-byte operand is patched (smc_jml_vector_table) or a (codePtr) the trampoline jumps to.
- the binding is recorded per plug-in (in the window refcon: owbCDevCodePtr) so it can be re-installed (SetupCDevGlobals) without re-loading.

## INVARIANTS
1. LOGIN BEFORE LOAD: the code-resource converter MUST be logged in for the type before LoadResource, or the bytes are not relocated/runnable (the resource comes back as raw data, not callable). LOGOUT on shutdown to avoid a stale converter.
2. LOCK WHILE BOUND: the code handle is locked (or its pointer captured under a lock) for as long as it is the live vector target - it must not move under a compaction. On unbind it is released/zombied.
3. ISOLATE THE LOAD: load the code with the source fork at depth 1 so a same-id code resource in another open file is not picked up by accident.
4. THE BINDING IS REPLAYABLE: the captured code pointer is stored in the plug-in's per-instance state so the vector can be re-pointed (when switching active plug-ins) without a reload - bind once, re-point cheaply.
5. MISSING-CODE IS GRACEFUL: if the code resource is absent, the host must not crash - it flags the plug-in dead (X-out + beep), does not bind.

## EVIDENCE
- CtlPanel.aii LoadTheCDev: UseOnlyThisFile (depth-1) -> LoadResource(rCDEVCode,1) -> `lda [3]; sta JumpToCDev+1; lda [3],y; sta JumpToCDev+2` (patch the jml operand) -> RestoreOldFile.
- StartResourceManager: `GetCodeResConverter; ResourceConverter(..., rCDEVCode, 1)` (login as application converter); StopResourceManager: ResourceShutDown.
- CDEVMgr.pii GetAndUpdateCDEVS: `ResConverter(GetCodeResConverter, CDEV_ResType, login); tempHdl := LoadRes(CDEV_ResType,1); HLock(tempHdl); Disp(machineCDEV,0,0,tempHdl^); ReleaseRes(...); ResConverter(..., logout)` - the SAME login/load/lock/call/release/logout cycle, here just to run the MachineCDEV admission probe.
- SetupCDevGlobals: re-points JumpToCDev from owbCDevCodePtr in the refcon (the replay).

## PROVENANCE
- Source: GS/OS 6.0.1 - A.U.G/CtlPanel/CtlPanelNDA/CtlPanel.aii (LoadTheCDev/Start-StopResourceManager), CtlPanelIntfs/CDEVMgr.pii (GetAndUpdateCDEVS).
- Authors: David A. Lyons (host), Michael V. Stein (CDEVMgr). (c) Apple 1990-1993.
- Leg / piece: GS/OS leg . aug.ctlpanel.core . occ.2
- Owned-redrawn: re-authored; no Apple code copied.
