# prim.io.message_center_handoff — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.message_center_handoff`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Producer: NewHandle a small block, write a 6-byte header + the payload (here a class-1 pathname), then _MessageCenter(action=1 addMessage, messageID, handle). The handle ownership transfers to the MessageCenter. Consumer (running later, possibly in a different launched program): _MessageCenter(action=2 getMessage, messageID, handle-out) retrieves a copy; it locks the handle, skips the 6-byte header to reach the payload, uses it, then _MessageCenter(action=3 deleteMessage, messageID) to release. carry on get = no such message (the absence is a clean, expected signal). The messageID is a private, registered constant ($0007 here, cleared with the system owner) -- never repurposed.

## DATA MODEL
MessageCenter slot keyed by a private 16-bit messageID; payload = {6-byte header (system bookkeeping the consumer skips), then the caller's data}. _MessageCenter macro = $1501 toolcall; actions {1=add,2=get,3=delete}.

## INVARIANTS
- ABSENCE IS A SIGNAL, NOT AN ERROR: get returning carry/no-message is the normal 'nothing was handed off' path and must be handled, not treated as failure. [channel: errcode-value (carry)]
- THE 6-BYTE HEADER IS SKIPPED, NEVER PARSED by the consumer payload code (the producer writes payload at +6). [channel: record-layout]
- messageID IS A FROZEN PRIVATE CONSTANT -- registered with the system owner, never reused for another meaning. [channel: the id freeze]
- DELETE-AFTER-CONSUME: the consumer deletes the message so a re-launch does not re-fire a stale handoff. [channel: side-effect]

## EVIDENCE
doBoot pea 1 / messageID / handle / _MessageCenter (put). Startup.Aii pea 2 (getMessage) ... adc #6 skip header; pea 3 (deleteMessage). SetStart.mac messageID equ $0007 'cleared with Dave Lyons'; _MessageCenter = ldx #$1501 jsl $E10000.

## PROVENANCE
Greg Branche / Darryl Lovato (the SetStart boot handoff). occ. 1 (NEW; consumer-side of an inter-launch channel).
