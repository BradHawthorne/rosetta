# prim.system.c_heap_over_handle — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.c_heap_over_handle`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Give a C program a flat malloc/free heap layered over the GS/OS Memory Manager -- the cciigs C-runtime shim that the asm/Pascal CDEVs never exhibit.

## ALGORITHM
malloc(size): NewHandle(size, ownerID, attributes, location) where ownerID = MMStartUp() | $0F00 (the program's main memory ID with the aux nibbles set, so the block is owned by this code resource), attributes = $8000 (LOCKED, so the handle never moves and its dereferenced pointer stays valid for the lifetime C requires), location = NULL (anywhere). On success return *handle (the locked pointer); on NewHandle error return NULL. free(ptr): DisposeHandle(FindHandle(ptr)) -- FindHandle maps the raw C pointer back to its owning master handle (because C only kept the pointer, not the handle), then DisposeHandle releases it. The shim is the bridge between the C library's pointer-based heap contract and GS/OS's handle-based relocatable Memory Manager.

## DATA MODEL
ownerID = MMStartUp() | $0F00; attr = $8000 (attrLocked); NewHandle $0902 / DisposeHandle $1002 / FindHandle $1A02 (Memory Manager). The locked-handle invariant is what lets *handle be used as a stable C pointer.

## INVARIANTS
- LOCKED SO THE POINTER IS STABLE: the handle is allocated LOCKED ($8000) so the dereferenced pointer C holds cannot be invalidated by a heap compaction -- a moveable handle would break C pointer semantics. [channel: side-effect (handle locked)]
- FIND-HANDLE RECOVERS THE HANDLE FOR FREE: free has only the pointer, so it must FindHandle(ptr) to get the master handle before DisposeHandle -- the round-trip that makes a pointer-API free work over a handle-API heap. [channel: record-layout (ptr->handle map)]
- OWNED BY THIS RESOURCE'S ID: blocks are owned by MMStartUp()|$0F00 so they belong to this CDEV and are reclaimable as a group; no leak into the host or another plug-in. [channel: side-effect (owner ID)]
- NULL ON FAILURE: a NewHandle error yields a NULL pointer (the C contract), not a half-allocated block. [channel: errcode-value]

## IMPROVEMENT
none

## EVIDENCE
FolderPriv.c: `char *malloc(size){ Handle hndl; hndl = NewHandle((long)size, MMStartUp()|0x0F00, 0x8000, NULL); if(!_toolErr) ptr=*hndl; return ptr; }` and `#define free(ptr) DisposeHandle(FindHandle(ptr))` (defined at top of file, replacing the C library versions). getPath()/OpenFile() use this malloc; the CDEV `free(pathname)` at Close.

## PROVENANCE
Greg Branche (GAB), the cciigs CDEV idiom. occ. 1 (NEW; expect occurrence growth across every cciigs C program walked).
