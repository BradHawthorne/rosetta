# prim.io.textport_save_stack — CANONICAL SPEC (a LIFO stack of context records held as a linked list of heap handles)

**CANONICAL PRIMITIVE:** prim.io.textport_save_stack
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Console Driver viewport save/restore ($01 push / $04 pop, con_save_vp/con_rest_vp/kill_port_chain). Owned-redrawn. A push/pop stack of a fixed-size state record, where each stack frame is a separately heap-allocated block linked through its own first long. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

PUSH (con_save_vp): allocate a block of (record_size + link_size) bytes via the GS/OS system-service alloc (call_alloc -> a handle). Write the CURRENT stack-head pointer into the new block's first long (the LINK), making it the new head; store the new handle as the stack head (port_chain). Then byte-copy the live state record (cons_stat_blk, c_stat_size bytes) into the block just past the link. Finally RE-INITIALIZE the live record to defaults (push-and-reset: the new context starts clean).

POP (con_rest_vp): if the stack is empty, just re-initialize the live record (a reset). Else dereference the head block, read its link (the next-older frame) into port_chain (unlinking the head), copy the saved record bytes back over the live record, then RELEASE the head block's memory.

DISPOSE (kill_port_chain on close): walk the chain releasing every block.

The block is referenced by a 'vp' (a handle/virtual-pointer that must be dereferenced through the GS/OS memory manager before use — it may move), so each access re-derefs; the link is stored as a vp too.

## DATA MODEL

- `port_chain` (4 bytes): the stack-head vp (0 = empty).
- each frame: { link:vp@0 (next-older), savedRecord:c_stat_size bytes @ link_size } in a heap handle.
- the live record: cons_stat_blk (ch..cons_fill, c_stat_size bytes) — the thing being saved/restored.

## INVARIANTS

- LIFO: push prepends at the head, pop removes the head; arbitrary-order removal is not supported.
- the link is the frame's FIRST long, stored as a vp (re-deref every access — the block may be relocated by a compaction between push and pop).
- push RE-INITIALIZES the live record after saving (the new viewport is a fresh full-window context, not a copy of the parent).
- pop on an EMPTY stack degrades to a reset (a documented graceful path, not an error — RT 12-Jan-89 / 02-Feb-89 hardened the zero-byte / zero-dimension restore cases).
- every pushed block is released (on pop, or on close via kill_port_chain) — no leak across an open/close cycle.

## EVIDENCE

con_save_vp: call_alloc(c_stat_size+4); store old port_chain as the link via dst_line; push_vp_lp copies c_stat_size bytes; falls into init_viewport (the reset). con_rest_vp: the empty test (port_chain ora), the deref, the link read into port_chain, pop_vp_lp copy-back, call_release. The 13-Jul-88 RT fix (dp_temp_2 word -> dp_temp_1 long) confirms the link is a full long. kill_port_chain releases the whole chain on close.

## PROVENANCE

GS/OS 6.0.1 Console Driver (Console.aii) — Andy Stadler; Rob Turner (zero-byte/zero-dim restore + temp-long fixes 1988-89); Apple 1985-88. occ.1. MODE-S; no code copied.

## IMPL (LAYER 2) — ON DEMAND

c: a save_stack<Rec> with push (alloc+link+snapshot+reset), pop (deref+unlink+restore+free), dispose (walk+free); the GS/OS-service-backed variant uses the memory-manager handle deref each access.
