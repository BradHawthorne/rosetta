# prim.io.reliable_block_download_stream — CANONICAL SPEC (the transaction-per-block retrying download stream over a request/response transport)

**CANONICAL PRIMITIVE:** prim.io.reliable_block_download_stream
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 net-boot ATP block fetch (Boot.aii fetch + Fizzy.aii load_one). Owned-redrawn. How a bootstrap downloads a multi-block file reliably over an unreliable datagram network, one transactional request per block, with retry built into the request descriptor. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The transport is a TRANSACTION protocol (request -> at-least-one response, here AppleTalk ATP): you send a request packet carrying USER BYTES (an opaque few-byte key the server uses to pick what to return) + a RESPONSE BUFFER DESCRIPTOR (BDS: {bufferLen, bufferAddr, returnedUserBytes, actualLen}) + a RETRY POLICY ENCODED IN THE PACKET ITSELF (retryInterval, retryCount, a response-bitmap of which response packets you still need). The transport retries on its own until it gets the response or exhausts the count.

The streamer loop (one transaction per block):
1. set the per-request bytesWanted (min(bytesLeft, blockSize)) into the BDS bufferLen, and the block-number into the request's user bytes.
2. reset the response bitmap to 'want 1 response'.
3. fire the transaction (transport_dispatch); on transport/timeout error after the encoded retries, ABORT the whole download (a boot restart — there is no partial-file recovery at this layer).
4. on success: advance the destination buffer pointer by one block ($200), advance the block number, subtract the bytes just read from bytesLeft; update the on-screen progress (spinner mod 4 + thermometer cell = blocksDone*N/total via Multiply/UDivide).
5. loop until bytesLeft == 0.

The USER BYTES are the application key: here {machineType, blockNumber} so the server's block-server returns exactly the requested block of the requested file. The block size is FIXED ($200) and the destination is contiguous (pointer auto-advance by block).

## DATA MODEL

- request descriptor: {syncFlag, fiCmd=SendATPReq(18), result, completion, socket, destAddr, TID, reqBufLen/addr, userBytes[3]={machine,blockNum,unused}, numRespBuffers=1, BDS ptr, atpFlags, retryInterval, retryCount, responseBitmap, numReceived, reserved}.
- BDS (Buffer Data Structure): {responseBufLen(W), bufferAddr(L), returnedUserBytes(L), actualLen(W)}.
- stream cursor: {destPtr, blockNum, bytesLeft}.

## INVARIANTS

- retry is DECLARATIVE: the interval+count live in the request packet; the streamer does not hand-roll a retry loop (the transport owns reliability).
- one transaction == one block; the block number in the user bytes IS the server's selector.
- a transport failure after the encoded retries is UNRECOVERABLE at this layer -> restart the bootstrap (no partial-file state survives).
- the destination pointer + block number auto-advance by exactly one fixed block per success; bytesLeft is the loop terminator (the LAST block may be < blockSize, set via min()).
- the response bitmap is reset to 'want 1' before every transaction (it is mutated to 'received' by the transport).

## EVIDENCE

Boot.aii: the atp record (dc.b 0,18 SendATPReq; user bytes 'machine / blocknum / unused'; '8,32 retry every 2 seconds, 32 times'; bds with the 512 response buffer); fetch's 'inc buffer+1 / inc buffer+1' ($200 advance) + 'dec atp_count'. Fizzy.aii load_one: the @loop min(bytes_left,$200) into BDS; ATPreq's '4,64 retry interval,count'; 'inc BDSAddr+1 x2 / inc ATPBlockNum'; the Multiply/UDivide thermometer cell math; '@err: pla / brl Restart' (unrecoverable). The user-byte machine/blockNumber pair is the server's selector.

## PROVENANCE
Mark Day (MSD), Richard B. Hoiberg (RBH), Greg Seitz, David A. Lyons (DAL), David Su (DES); Apple 1983-1993. Owned-redrawn; DES against public FIPS-46; no Apple bytes copied. occ. 1.
