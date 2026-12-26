# prim.io.windowed_transaction - CANONICAL SPEC (manager / reliable windowed request/response)

TAGS: {level: manager, form: spec-only}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED. (Manager-level: composes the net/system leaves; spec-only first.)

## ALGORITHM (language-neutral)
A reliable, transaction-oriented request/response protocol layered over an unreliable datagram service: a requester sends a REQUEST and expects up to N response packets back; each response carries a SEQUENCE number; the requester tracks which of the N it has received via a BITMAP; missing responses are re-requested; a transmit timer retransmits the request (or a status-bitmap of still-missing packets) until either all responses arrive or a retry budget is exhausted. Optional EXACTLY-ONCE semantics ensure a duplicated request does not cause a duplicated side-effect at the responder.

REQUESTER (send-request / its socket listener):
1. Open a dynamic socket for the reply, allocate a transaction id (tid), record the request control block in a pending list, send the request packet with a full bitmap (all N bits set = 'I want all N'), and start a retransmit timer.
2. As each response arrives (the listener), check its sequence number against the requested count, set the corresponding bitmap bit (responses received) and read the response data into the caller's buffer-descriptor slot for that sequence. The END-OF-MESSAGE (eom) flag on a response marks the last packet of the set; receiving it clears all the lower bitmap bits (everything below is implicitly complete). When the bitmap is fully satisfied the transaction completes (kill the request, call the completion routine).
3. On the retransmit timer (atptimer scanning the pending list): decrement the per-request retry-interval counter; when it hits zero, resend the request (or a STATUS request carrying the bitmap of still-missing packets), decrement the tries-left; when tries-left hits zero, fail the transaction (timeout).

RESPONDER (send-response / get-request / its socket listener):
1. A get-request waits for an incoming request on a socket; when one arrives, the data is delivered to the caller and the bitmap/tid recorded.
2. send-response sends the response packets named by a bitmap, setting the eom flag on the last; for EXACTLY-ONCE requests, the response set is retained in a RESPONSE CONTROL BLOCK (rspcb) attached by {source-socket, dest-net/node/socket, tid}; a retransmitted request that MATCHES an existing rspcb re-sends the SAME stored responses (idempotent) rather than re-executing; a RELEASE packet (or an expiry timer) frees the rspcb. add-response appends a packet to an in-progress response set.

The rspcb pool is a fixed free-list; each rspcb has a release timeout so an abandoned exactly-once transaction is reclaimed.

## DATA MODEL
- per request: {tid, dynamic reply socket, retry interval + tries-left, the response bitmap (N bits), N buffer-descriptor slots, a completion routine, a link into the pending-request list}.
- per response control block (rspcb): {link, attached send-response pointer, source socket, dest net/node/socket, tid, release timeout}.
- the packet header fields: function (request/response/release/status), the bitmap byte, the tid; user bytes.
- the masks: onebitmask[i] = 1<<i, lowbitmask[i] = all bits below i (for the eom 'everything below complete' rule).
- the pending-request list, the get-request list, the rspcb list (all walked by the reentrant list manager + matched by the compare-table matcher).

## INVARIANTS
- THE BITMAP IS THE COMPLETION ORACLE: a transaction is done when every requested response bit is set; retransmits carry the bitmap of STILL-MISSING packets so the responder resends only those. A response's sequence indexes its bit.
- EOM CLEARS ALL LOWER BITS: the end-of-message flag on a response means it is the last; receiving it implies all lower-sequence packets are accounted for, so the bitmap masks off everything below (lowbitmask). Missing a lower packet after eom still completes if the design intends a short set.
- RETRANSMIT IS TIMER-DRIVEN WITH A BUDGET: a per-request interval counter (decremented by the quarter-second scan) triggers a resend; a tries-left counter bounds total attempts; exhaustion fails the transaction with a timeout error. A try count of $FF means infinite (don't decrement).
- EXACTLY-ONCE = MATCH-OR-EXECUTE VIA THE RSPCB: an exactly-once request is keyed by {socket, dest, tid}; a matching rspcb means 'already serviced' -> re-send the stored responses, do NOT re-run the side-effect; no match -> execute and create the rspcb. This is the at-most-once guarantee.
- RSPCBS EXPIRE: each rspcb carries a release timeout; the timer scan frees an rspcb whose timeout elapses (or on an explicit release packet), reclaiming the pool so an abandoned transaction does not leak.
- THE TID IDENTIFIES THE TRANSACTION: every packet of a transaction carries the tid; the listener matches incoming packets to pending requests / rspcbs by tid (+ socket/address) via the compare-table matcher.
- ALL LIST MUTATIONS UNDER THE CRITICAL SECTION: requests/rspcbs/get-requests are added/removed under forbid/permit so a timer-scan or arriving packet never races a half-linked node.

## EVIDENCE
atpsendrequest (atp_includes.aii): opens a dynamic socket (ddpopenskt with atplisten), `inc atptid`, addlist to rqhead, `jsr sndrqpkt`. atplisten: `lda atpheader/and #$C0/cmp #$80` (response), looklist rsptable, `lda atpheader+1 (seq)/cmp [cmdlist],y (rbnum)`, `lda onebitmask,x/and [cmdlist],y (wanted?)`, on eom `lda lowbitmask,x/and` else `eor onebitmask,x`, `jsl killrequest` when bitmap clear. atptimer/rqscan: `ldy #atprq_timeleft/sbc decval/beq sendagain ... ldy #atprq_trysleft/beq kickout/dec a/cmp #$fe/beq sendit`. sendresponse/sendnrsp walk the bitmap setting eom on the last (`cmp [cmdlist],y (tpkts)/lda #atpeombit/ora atpheader`). attachrspcb/rsplstn: lookrspcb by {socket,dest,tid}, `lda #rspval/sta rspcb_timeout`, re-send stored responses on a matching request. rspscan expires rspcbs. The masks onebitmask/lowbitmask are the romblock tables.

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 1.
