# prim.io.client_login_session — CANONICAL SPEC (per-client login session: file-depth shadowing stack + manager self-login)

**CANONICAL PRIMITIVE:** `prim.io.client_login_session`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Resource Manager ResourceStartup/Shutdown. Owned-redrawn.

## ALGORITHM (language-neutral)

A flat array of client records (appFlag 0=free/1=used/$FFFF=end). ResourceStartup claims a free slot for a user-ID, initializing its file list/current/converters/read-flag/depth; duplicate startup with the same ID -> resDupStartUp. Each open file pushes onto the client's appFiles chain (mapNext) and becomes appCur; lookups walk up to appFileDepth maps so a more-recently-opened file SHADOWS earlier ones (the override stack). The Resource Mgr boots and logs ITSELF in as a client so the system resource file is reachable without an app, retiring all resNoCurApp checks. Shutdown frees only the maps/resources that client loaded; shutting down the special $401E (system) client is invalid (resInvalidShutDown).

## DATA MODEL

app record: appFlag(W) appID(W) appFiles(L) appCur(L) appConverters(L) appReadFlag(W) appFileDepth(W). curApp = pointer to the active record. The system file handle is added to EVERY client's file list.

## INVARIANTS

- there is ALWAYS a current client (the manager self-login) -> no resNoCurApp path.
- appFileDepth bounds the shadowing search (the file stack).
- duplicate startup with same ID -> resDupStartUp.
- system client ($401E) cannot be shut down -> resInvalidShutDown.
- Shutdown frees ONLY that client's loaded resources/maps (no cross-client free).

## EVIDENCE

ResourceStartup/ResourceShutdown @Resource.a + the app* equate block + curApp/applist work-area layout + the dated login bug-log (13-Jan-89 self-login, 20-Jan-89 system-file in every list, 26-Feb-91 DAL invalid-shutdown).

## PROVENANCE

GS/OS 6.0.1 Resource Manager ResourceStartup/Shutdown — Dan Oliver; DAL. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

c on demand; the session model is frozen from source.

---
