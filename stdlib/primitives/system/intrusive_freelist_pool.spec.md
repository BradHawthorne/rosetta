# prim.system.intrusive_freelist_pool - CANONICAL SPEC (kernel / fixed-node free-list allocator)

TAGS: {level: kernel, form: asm}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
The simplest real allocator: carve a fixed contiguous memory region into N equal-size NODES and thread them onto a singly-linked FREE LIST, so allocation is an O(1) pop from the list head and release is an O(1) push to the head. Each node's first word(s) double as the next-link while the node is free (intrusive -- no separate metadata). Used when a subsystem needs a bounded pool of identical fixed-size control blocks (here the ATP response control blocks) without invoking the general memory manager -- a deliberate lightweight stand-in (the source notes 'use fixed memory for now, but later call memory manager').

BUILD (makefreelist): starting at the region base, for each of N nodes, push it onto the free list (freemem), then advance by the node stride; the count N = region-size / node-size.
ALLOCATE (getmem): pop the head node off the free list (return it, or a null/zero if the list is empty). Here the pop is expressed as a one-step list walk that takes the first node and deletes it -- but the canonical form is just 'unlink and return the head'.
RELEASE (freemem): push a node onto the free list head (node->next = oldHead; head = node) -- O(1), no search.

The empty-list case returns a null sentinel so the caller can fail gracefully (e.g. an exactly-once transaction that cannot get a control block degrades rather than corrupting).

## DATA MODEL
- the region [base, base + N*stride) + the node stride (the fixed block size).
- the free-list head pointer (availhead); each free node's first link field holds the next-free pointer (intrusive).
- N = region-size / stride (computed at build).

## INVARIANTS
- THE LINK IS INTRUSIVE: a free node stores the next-free pointer in its own first field; no side metadata. While allocated, that field is repurposed by the owner. So the pool needs zero per-node overhead beyond the node itself.
- POP AND PUSH ARE O(1) AT THE HEAD: allocate pops the head, release pushes to the head; neither searches. Order of reuse is LIFO (most-recently-freed reused first) -- fine for interchangeable nodes.
- EMPTY RETURNS A NULL SENTINEL, NEVER OVERRUNS: an allocate from an empty list returns null; the caller checks and fails gracefully. The pool never grows past its fixed region.
- ALL NODES ARE IDENTICAL FIXED SIZE: the pool serves ONE block size; a variable-size request is out of scope (use a bitmap/MM allocator). The stride is the control-block size.
- BUILD PUSHES EVERY NODE ONCE: makefreelist links exactly N nodes; the count is region/stride. A miscount leaks or over-runs the region.
- POINTERS ARE BANK-AWARE LONGS: nodes can live in a non-zero bank; the link follow and the stride add carry into the high word.
- (RE-ENTRANCY) ALLOCATE/RELEASE RUN UNDER THE SUBSYSTEM LOCK: getmem/freemem are called under forbid/permit so a concurrent timer-scan freeing a node does not race an allocate.

## EVIDENCE
makefreelist (atp_includes.aii): `lda #freechunk/sta r0 ... ldx #512/rspcbsize` (N = region/stride) then `makeloop: jsr freemem/clc/lda r0/adc #rspcbsize/sta r0/dex/bne makeloop`. freemem: `lda availhead/sta [r0] (node->next=head)/ldy #0002/lda availhead+2/sta [r0],y; lda r0/sta availhead (head=node)`. getmem: `pea availhead-0/pea getspc/stz r0/ldy #0000/jsr listmanager`; getspc: `lda curr/sta r0/lda curr+2/sta r0+2/jsr dodelete/sec` (take the head, unlink); `lda r0/ora r0+2` sets Z=1 if empty. The 'use fixed memory for now but later call memory manager' comment marks it a deliberate lightweight allocator.

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 1.
