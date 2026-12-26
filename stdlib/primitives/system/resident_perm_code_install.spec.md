# prim.system.resident_perm_code_install — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.resident_perm_code_install`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A TRANSIENT host plug-in installs a SEPARATE, PERMANENT agent so behavior persists after the plug-in's window closes. (1) The plug-in resource fork carries two executable resources: the body (loaded + run + disposed per open) and the agent (a code resource loaded ONCE and left resident). (2) At a boot/install lifecycle message, the body LoadResource's the agent (locked+fixed, detached so it survives), and sends it a self-init request. (3) The agent's self-init is IDEMPOTENT: a one-shot flag makes a second install a no-op ('not do any damage on a redundant call') so re-running the plug-in does not double-chain the vector or double-patch the FPT. (4) The self-init does the durable wiring: chain a system vector (save the old target into the shared globals, install the agent's handler with a tail-chain to the saved target -- patch_vector_intercept), install a private partial toolset FPT (temporary_toolset_override), and register a notify proc to release owned hardware on a system event (a P8 switch / shutdown). (5) The body and the agent communicate ONLY through a shared GLOBALS block (the live handles + the saved old-vector + the owner memory-ID), exchanged via a set/get-globals request pair so the agent (which may run at interrupt time) and the body (event time) never desync. (6) A duplicate-copy guard: if the boot finds another copy already installed (the vector already points at an agent), it signals the host to X-out its icon and does not re-install.

## DATA MODEL
two resources: rCDEVCode (transient body) + rCodeResource (permanent agent); the agent's idempotency flag (oops, 0->1 on first install); the shared GLOBALS block { configHandle, soundsHandle, ownerMemID, chainOldVector (a jml to the saved old target) }; the set/get-globals request codes that BlockMove the block between the two resources.

## INVARIANTS
- the agent is a SEPARATE permanent code resource (loaded+detached+left resident), NOT part of the transient body -- so closing the plug-in window must NOT dispose it (the persistent behavior, e.g. the beep remap, has to survive the window)
- self-init is IDEMPOTENT: a one-shot flag makes a second install do nothing (no double-chain of the vector, no double-patch of the FPT) -- re-opening the plug-in is safe (the 7-Jul-92 'not do any damage on a redundant call' fix)
- the saved old-vector target lives in the SHARED globals (not a private agent local) so the agent can really tail-chain to it (the 30-Oct-91 'made ChainBellVector a global so I can really use it' fix) -- a vector chain whose old target is unreachable cannot fall through correctly
- body<->agent state passes ONLY through the negotiated globals block (set/get-globals), never by direct cross-resource memory reference -- the two resources are independently relocatable and run in different contexts (event vs IRQ)
- a duplicate install is DETECTED (the vector already chained) and DECLINED, with a visible signal (icon X-out) rather than a silent double-install

## EVIDENCE
Sound.r `read rCDEVCode(1) Sound.Load` + `read rCodeResource(1) ReqProc.Load` (the two resources). sound.aii doBoot: jsr InstallReqProc, `bcc @ok` else `lda #1 / sta [data1]` (the duplicate-copy icon-X). ReqProc.aii helloWorld: `lda oops / bne @doNothing / inc oops` then jsr InstallSoundNP + jsr PatchSoundTools (the idempotent self-init). The GLOBALS PROC block (configHandle/soundsHandle/myProcMemID/ChainBellVector) + setGlobals/getGlobals via srqSetSoundGlobals/srqGetSoundGlobals. The 30-Oct-91 'made ChainBellVector a global' + 7-Jul-92 'made srqHelloWorld not do any damage on a redundant call' dated fixes are the invariant-harvest source.

## PROVENANCE
GS/OS 6.0.1 Sound CDEV ReqProc.aii (helloWorld/InstallSoundNP + the two-resource install) -- David A. Lyons (DAL, 24-Jun-91 skeleton..7-Jul-92 idempotency). (C) Apple 1991-1992. occ.1. THE founding system/ resident-permanent-agent-installed-by-a-transient-plug-in primitive. Broadly relevant: any resident firmware agent (vector-chained, hardware-owning, idempotently installed) has exactly this two-object lifecycle. Composes patch_vector_intercept + temporary_toolset_override + notification_queue_client (occ-bump each).
