# prim.io.afp_marshal — CANONICAL SPEC (request/reply byte-cursor marshalling)

**CANONICAL PRIMITIVE:** `prim.io.afp_marshal`
**TAGS:** `{level: manager, form: spec-only}`  (request/reply command marshalling; impl on demand)
**DOMAIN:** `io/` (FST ↔ network-protocol transport)

> **Source-input distillation** of the AppleShare FST (GS/OS 6.0.1). The value here is the
> *understanding* of the marshalling protocol — the byte-cursor build/parse discipline an FST uses to turn
> a GS/OS call into a wire command and the reply back into GS/OS results. The impl is a thin transport
> wrapper (asm or cciigs-C) filled ON DEMAND when a network/remote FST callable is needed.
>
> **OWNED — NO APPLE CODE COPIED.** This describes the technique (a forward write-cursor for the request,
> a forward read-cursor for the reply), re-stated in our own words. No Apple source bytes reproduced.

---

## ALGORITHM (language-neutral)

A file-system translator that fronts a *network* file service (here AFP — the AppleTalk Filing Protocol)
cannot issue local block I/O; it must **marshal** each GS/OS call into a request command, send it, and
**unmarshal** the reply. The discipline is a pair of **byte cursors** over a shared transport buffer:

**Request build (write-cursor):**
1. `StartPacket(cmd)` — reset the write-cursor to the start of the request buffer and emit the AFP command
   byte that selects the operation (e.g. *GetFileDirParms*, *Move*, *Create*, *MapName*).
2. Append the operands in the **exact order and width** the command's wire format demands, via typed
   appenders that advance the cursor: `PutByte` (1), `PutWord` (2), `PutLong` (4), `PutPString`
   (length-prefixed string), `PutPath`/`PutPartPath` (a pathname, optionally with a trailing pad/alignment
   byte), `PutIDs` (the session's Volume-ID + Directory-ID pair), `PutBlock` (a fixed record).
3. `SendPacket()` — hand the assembled request to the transport (an `SPCommand`/`SPWrite` ASP call) and
   wait for the reply; surface any transport/AFP error with carry set.

**Reply parse (read-cursor):**
1. `StartReply()` — point the read-cursor at the returned data.
2. Pull fields in the order the reply's wire format defines, via typed extractors that advance the cursor:
   `GetWord`, `GetLong`, `GetPString` (into a caller buffer), `GetPlace` (snapshot the cursor so a later
   field can be re-found), `GetSize`. Skip-reads (`GetLong` whose value is ignored) walk past header words
   the FST does not need.
3. Map the extracted fields into the GS/OS result slots of the caller's parameter block (see
   `prim.io.pblock_field`), translating foreign metadata as needed (see `prim.io.metadata_xlate`).

The **AFP result bitmap** is the keystone: GetFileDirParms-style calls send a *bitmap* of which attributes
are wanted (one bit per field — long name, parent DirID, fork length, flags …); the reply returns exactly
those fields, in bitmap order. The marshaller therefore writes the bitmap with `PutWord`/`PutLong` and the
parser walks the reply in the SAME bit order — the bitmap is the contract that keeps the two cursors in sync.

## DATA MODEL

- **write-cursor / read-cursor** — a position into the shared transport buffer, advanced by each typed
  append/extract; the buffer base + length frame the command/reply.
- **AFP command byte** — selects the operation; the first thing `StartPacket` emits.
- **bitmap** — the wanted/returned field set (word for files-or-dirs, often a file-bitmap and a dir-bitmap
  side by side) that orders the operand and result streams.
- **session keys** — Volume-ID + Directory-ID (emitted by `PutIDs`), the server-side handle pair the FST
  threads through every call.
- **wire strings** — Pascal-style length-prefixed (PString); pathnames may carry an alignment pad.

## INVARIANTS

- **Order is the contract.** The request appenders run in the command's defined field order; the reply
  extractors run in the reply's defined field order. A mismatch desynchronizes both cursors — so the order
  is authored from the protocol spec, never improvised.
- **The bitmap drives both streams.** Whatever field bits are set in the request bitmap determine exactly
  which fields appear in the reply, in bit order; the parser must walk them in that same order.
- **Build is non-destructive to inputs.** Marshalling reads the GS/OS parameter block and the session
  keys; it does not mutate the caller's record except to write back results during unmarshal.
- **Errors short-circuit.** `SendPacket` failure (transport or AFP error) returns carry-set immediately;
  no reply parse is attempted on a failed send.
- **Skip-reads are explicit.** A header word the FST ignores is still *read* (cursor advanced), never
  silently offset-skipped — the cursor stays the single source of position truth.

## EVIDENCE

Recognized as the uniform request/reply discipline across the AppleShare FST: every call does
`StartPacket(afpXxx)` → a fixed sequence of `PutIDs`/`PutLong`(bitmaps)/`PutPath`/`PutPString` →
`SendPacket` → `StartReply` → `GetLong`(ignore bitmaps)/`GetWord`/`GetLong`/`GetPString`. The
GetFileDirParms bitmap (`$4200` = long-name + parent-DirID) appears verbatim as the wanted-field selector
and the reply is parsed in that order. Correctness is argued from the order-is-the-contract +
bitmap-drives-both-streams invariants.

## PROVENANCE

GS/OS 6.0.1 AppleShare FST (ChangePath / Create / GetInfo / FindPath) — **Mark Day (MSD)**, with thanks to
**Rob Turner** (GS/OS FST guidance), 6.0.1 maintenance **David A. Lyons (DAL)**. occ. many (every remote
call site). Source-input distillation; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

- **Default `c` (cciigs):** a small marshaller struct holding {buffer, write-pos, read-pos} with
  `put_*`/`get_*` methods over a pluggable transport callback (so the same cursor logic fronts AFP today,
  another remote protocol later). Authored from this SPEC.
- **`asm` (asmiigs):** the GS/OS-native form is a set of leaf helpers (StartPacket/PutWord/.../GetPString)
  sharing a direct-page cursor — a hot path worth an asm kernel if measured.

When a remote/network FST callable is needed, fill the chosen artifact under `io/`, flip `form` from
`spec-only`, add a transport stub + test, and check the cross-leg merge against any Mac AFP-client SPEC.
