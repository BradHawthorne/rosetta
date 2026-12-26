# prim.io.credential_message_cache — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.credential_message_cache`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Use the GS/OS Desk Manager Message Center as a process-spanning key/value store for credentials that one transient CDEV invocation must hand to a later one (you cannot re-read a password from a logged-in server). On startup: MessageCenter(deleteMessage, MyID) any stale record, NewHandle a header {MessNext, MessType, MessCount=0}, MessageCenter(addMessage, MyID, handle). To STORE a credential: get the message handle, linear-scan its MessCount fixed-size records for a (net,node,socket[,volname]) key match; if absent, SetHandleSize(+1 record), bump MessCount, append the {net,node,socket,password[8]} (server) or {net,node,socket,volname,password[8]} (volume) record, addMessage to publish. To FETCH: get the handle, linear-scan by the same key, return a pointer to the password field or nil. Two parallel stores (MySrvrMessID, MyVolMessID) with two record shapes.

## DATA MODEL
MessageData header {Long MessNext, Word MessType, Word MessCount}. MySrvrData {Word NetNum, char NodeID, char Socket, char Password[8]}. MyVolData {Word NetNum, char NodeID, char Socket, char VolName[27], char Password[8]}. Records are appended contiguously after the header in a growable handle. Key = (NetNum,NodeID,Socket) (+ upstrcmp VolName for volumes).

## INVARIANTS
- The handle is resized BY ONE RECORD per add (SetHandleSize(old+recsize)); MessCount tracks the count independently of the handle size.
- addMessage is called AFTER mutating the handle to (re)publish the updated block to the message center.
- deleteMessage on startup clears stale state from a prior boot/session (the CDEV is transient; the message center persists).
- Find/store share one linear scan keyed by (net,node,socket); volume records additionally upstrcmp the volume name.
- The cache exists ONLY because a logged-in server's password is otherwise unrecoverable - it is a write-once-read-later hand-off, not a security store (passwords are also Scramble'd at rest in the .PREP file, not here).

## EVIDENCE
Dialog2.c GetPwrdFromMessCenter / StorePwrdInMessCenter / AddSrvrPwrd / AddVolPwrd (SetHandleSize(+recsize), MessCount bump, MessageCenter add/get); Appleshare.c InitOurMessageData (delete+init+add the two stores); the comment 'there is no way for us to get the password from a server we are currently logged in to, thus we must save it somewhere'.

## PROVENANCE
Scott Kuechle (CDEV+AFP/ASP client), Michael V. Stein/MSD, David A. Lyons (DAL), G. Branche (GAB), David Su/tde/Rick Hoiberg/srk (DES kernel, Paramis Corp + Apple 1986-91). MODE-S owned-redrawn. occ. 1.
