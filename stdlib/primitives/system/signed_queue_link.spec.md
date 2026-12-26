# prim.system.signed_queue_link — CANONICAL SPEC (signature-guarded singly-linked task queue)

**CANONICAL PRIMITIVE:** `prim.system.signed_queue_link`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> Source-input distillation of the GS/OS 6.0.1 Misc Toolset queue (Queue.asm AddToQueue/
> DeleteFromQueue/FindMatch, Steven Glass 12-Jan-88) + the heartbeat-chain link discipline. Owned-
> redrawn. A caller-owned-node singly-linked list where each node carries a MAGIC SIGNATURE word that
> (a) validates a node before linking it and (b) detects queue corruption during a walk. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Nodes are CALLER-OWNED records (not pool-allocated): each begins with a fixed header `{ link:LONG,
reserved:WORD, signature:WORD, routine:LONG... }`. The list is anchored by a `PtrToFirstPtr` (a pointer
TO the head pointer, so head-insert/head-delete are uniform with the general case).

ADD(node, &firstPtr): check `node.signature == $A55A` — reject (BadSignature) if not. Then FindMatch the
node against the existing chain; if already present, reject (AlreadyInQueue). Else walk to the tail
(IRQ-disabled) and link: tail.link := node; node.link := 0 (append, NIL-terminate).

DELETE(node, &firstPtr): check the signature; FindMatch returns the pointer to the node THAT POINTS AT
the target (or the tail on miss). If found, splice: prior.link := target.link (IRQ-disabled). On miss
return RecordNotFound.

FINDMATCH(node, &firstPtr) -> priorPtr + carry: walk CurPtr from the head; at each node compare
CurPtr==target; on a hit return CurPtr's PREDECESSOR (carry clear); on reaching NIL return the last
node (carry set = no match). FindMatch is shared by Add (must-not-find) and Delete (must-find) — one
walk, two callers.

The heartbeat chain (SetHeart/DelHeart) is the SAME discipline applied to VBL task nodes: the signature
is re-checked on every link traversal (a corrupted chain in an ISR is fatal -> SysFailMgr), and DelHeart
additionally tries to disable the VBL source if the chain became empty (see heartbeat_task_chain).

## DATA MODEL

- node header: `{ link:LONG (next node, 0=end), reserved:WORD, signature:WORD (==$A55A), routine:LONG }`.
- anchor: PtrToFirstPtr = a pointer to the head-pointer cell (uniform head handling).
- FindMatch result: priorPtr (the node whose link points at target, or the tail) + carry (clear=found).

## INVARIANTS

- a node is linked ONLY after its signature word == $A55A — an unsigned node is rejected, so a stray
  pointer can never enter the chain (the corruption tripwire at insert time).
- the signature is RE-CHECKED on every traversal in the IRQ-critical paths (heartbeat) — a mid-chain
  signature mismatch is a damaged-queue FATAL (queueDmgdErr/hbQueueBadErr -> SysFailMgr).
- link mutations are IRQ-bracketed (php/sei...plp) because the chain is walked by the VBL ISR.
- ADD rejects a duplicate (AlreadyInQueue) — FindMatch-before-link enforces set semantics (the 12-Jan-88
  SEG fix that added the duplicate check).
- the anchor is a pointer-TO-pointer so head insert/delete need no special case (FindMatch returns the
  anchor itself as the 'prior' for a head node).
- nodes are caller-owned (the queue never allocates) — the link/signature fields live in the caller's
  record; the queue only rewrites link fields.

## EVIDENCE

Queue.asm AddToQueue: `ldy #HeaderSignature / lda [RoutinePtr],y / cmp #QueueSignature ($A55A) / bne
SigError`, then `jsr FindMatch / bcs Continue` (no-match-required) then the IRQ-off tail link. DeleteFrom
Queue: same sig check, `jsr FindMatch / bcc FoundIt`, splice `[RoutinePtr] -> [PriorPtr]`. FindMatch is
the shared `Loop: lda [CurPtr]/ora [CurPtr],y/beq NoMatch ... cmp RoutinePtr` walk returning the prior.
misc.tools.asm SetHeart/DelHeart re-check `cmp #$A55A` per node and SysFailMgr on mismatch. The 12-Jan-88
SEG change-log (added duplicate check; made the search a shared subroutine) attaches.

## PROVENANCE

GS/OS 6.0.1 Misc Toolset Queue.asm + misc.tools.asm heartbeat links — Steven Glass (SEG, 12-Jan-88
duplicate-check + shared FindMatch). (C) Apple 1988. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a caller-owned-node signed singly-linked list {add(sig-checked), delete(splice), find(shared
walk)}. Reusable for any IRQ-walked task/notification chain where a corruption tripwire matters.
