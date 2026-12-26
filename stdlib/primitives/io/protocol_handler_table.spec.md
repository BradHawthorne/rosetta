# prim.io.protocol_handler_table - CANONICAL SPEC (structural / keyed handler registry)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
A dynamic registry that binds a small set of PROTOCOL-TYPE numbers to handler routine addresses, so an arriving packet's type byte selects which upper-layer handler runs -- with runtime attach/remove and a single CATCH-ALL fallback for unregistered types. The table is a fixed-capacity array of parallel columns: a type-number column and (low,high) handler-address columns, indexed by slot. A separate one-entry catch-all holds a default handler.

FIND (FindProt): linear-scan the type column for a matching type number; on hit return the slot index (carry set). While scanning, ALSO remember the first FREE slot (a sentinel type, here $FF) in 'freeProt' so an attach that follows a failed find has its insertion point ready; if no free slot, freeProt = none.
ATTACH (AttachProt): reject illegal types (0 or the high-bit-set sentinel range); if the type is the catch-all marker, install into the catch-all entry (error if one already exists -> duplicate); else FindProt -- if found, duplicate error; if a free slot exists, write the type + handler address into it; if the table is full, full error.
REMOVE (RemoveProt): catch-all marker -> clear the catch-all (error if none); else FindProt -- if found, mark the slot free (sentinel type); if missing, missing error.
DISPATCH (the consumer): for the arriving packet, FindProt the type; on hit, load the slot's handler address and call it (passing the packet); on miss, if a catch-all is registered, call it; else drop the packet (free the buffer).

## DATA MODEL
- protTable: MaxProts slots x {type:byte, handlerLo:word, handlerHi:word} in parallel columns (so a type-column scan is tight and the address is reached by the same index into the address columns).
- the free sentinel ($FF) marks an empty slot; the table is initialized all-sentinel.
- catchProt: one {handlerLo, handlerHi} for the catch-all.
- freeProt: scratch holding the first free slot found during a scan.
- error codes: illegal-type, duplicate, full, missing.

## INVARIANTS
- THE TYPE COLUMN IS SCANNED, THE ADDRESS COLUMNS ARE INDEXED: type and handler-address live in parallel arrays keyed by the same slot index; the scan touches only the compact type column, then the matched index reaches the address. A struct-of-arrays layout, deliberate for scan speed.
- FIND DOUBLES AS THE ATTACH PROBE: one scan both looks up the type AND records the first free slot, so attach-after-failed-find needs no second pass. freeProt is the carried insertion point.
- SENTINEL TYPE MARKS FREE: $FF (and 0) are reserved/illegal as real types so they can mark empty/initial slots; attach rejects them as user types.
- ATTACH REJECTS DUPLICATES AND ILLEGALS, FAILS CLEANLY ON FULL: a type already present -> duplicate error (no double-install); an illegal type -> illegal error; a full table -> full error; none of these partially mutate the table.
- REMOVE OF A MISSING TYPE IS AN ERROR, NOT A SILENT NO-OP: removing a type not present returns missing-error; removing the catch-all when none is installed errors too.
- THE CATCH-ALL IS THE LAST RESORT: dispatch tries the keyed table first; only an unmatched type falls to the catch-all; an unmatched type with no catch-all DROPS the packet (frees the buffer) rather than mis-routing it.
- ATTACH/REMOVE RUN IN THE CRITICAL SECTION: the table is mutated under the subsystem critical section (EnterCrit) so a dispatch on the interrupt path never reads a half-updated slot.

## EVIDENCE
FindProt (lap_includes.aii): `ldy #$ffff/ldx #MaxProts*2 ... cmp |protTable,x/bne NotThis/sec/rts` (found); `ldy |protTable-1,x/bpl FPLoop` (occupied) else `txy/bra FPLoop2` (record free in freeProt). AttachProt: `cmp #$FF/bne NotCatch` (catch-all path, dup-check catchProt); `jsr FindProt/bcs IsDup`; `ldx freeProt/bpl NotFull` else FulProtErr; illegal-type guard `beq Illegal/bpl Legal`. RemoveProt mirrors with MisProtErr. Dispatch/coredispatch: `jsr FindProt/bcc NoProt` -> `ldy |protTable+4*MaxProts,X/lda |protTable+2*MaxProts,X` (the address columns) -> CallHandler; NoProt -> `ldy catchProt/bne IsCatch` else `jsr FreeBuf`. DDPInit installs ShortDDP (type 1) + LongDDP (type 2) via lattachprot.

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 1.
