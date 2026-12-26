# prim.io.nbp_tuple_buffer_walk — CANONICAL SPEC (walk a packed buffer of variable-length pascal-string tuples; index a fixed-stride member array)

**CANONICAL PRIMITIVE:** prim.io.nbp_tuple_buffer_walk
**TAGS:** {level: structural, form: asm}  DOMAIN: io/

> MODE-S source-input distillation of the GS/OS 6.0.1 Namer CDEV's NBP-response-buffer iterator (namer.aii mne/mneE/ane/goa, MVS 1990). Owned-redrawn. An NBP lookup returns a PACKED buffer of reply tuples, each = a fixed header {netnum,nodeid,sckt,enum} followed by THREE variable-length pascal strings (object, type, zone). Walking it requires advancing past each length-prefixed field; the parsed entries are copied into a PARALLEL fixed-stride member array (for the List Manager), indexed by i*sizeof.

## ALGORITHM (language-neutral, owned-redrawn)

1. ADVANCE-PAST-PASCAL-STRING (the core step): given a pointer at the length byte of a pascal string, advance it past the string: `ptr += (length_byte & $ff) + 1`, carrying into the high word. This is the one reusable micro-op the whole walk is built from. [mneE.]
2. ADVANCE-PAST-A-TUPLE: a full NBP tuple = a fixed 5-byte address header + three pascal strings (object, type, zone); advancing past it = skip 5 bytes, then advance-past-pstring three times (or, here, skip the header + object via a +5 then two mneE for type+zone, per the buffer's field order). [mne: +5 then two mneE.]
3. COPY A TUPLE INTO A MEMBER RECORD (ane): from the packed source, copy the address fields into the fixed member record (netnum/nodeid/sckt/enum), set the member's string pointer to point AT the object name IN the buffer (no string copy — the member references the in-buffer pstring), clear the member's select flag; then advance the source past this tuple and the dest to the next fixed-stride member. [ane.]
4. INDEX A FIXED-STRIDE MEMBER ARRAY (goa/gip/giz): member[i] address = base + i*sizeof, where i*sizeof is computed by an integer multiply (i x record-size). gip indexes the printers array, giz the zones array. [goa: _Multiply i, sizeof.]

## DATA MODEL
- the packed response buffer: [ {netnum:2,nodeid:1,sckt:1,enum:1, object:pstring, type:pstring, zone:pstring} ... ] contiguous, count = responses-received.
- the fixed-stride member array: memrec[i] = {memPtr:long (-> the in-buffer object pstring), memFlag:byte, netnum, nodeid, sckt, enum}; stride = memrec.sizeof.
- the walk cursor (a long pointer advanced past each field) + the dest member cursor (advanced by sizeof).

## INVARIANTS
1. ADVANCE BY LENGTH+1: past a pascal string is +`(len&$ff)+1` with a carry into the high word — the +1 for the length byte itself is load-bearing (omitting it desyncs the whole buffer). [mneE `and #$ff/sec/adc` — note sec so the +1 is the carry.]
2. MEMBER REFERENCES THE IN-BUFFER STRING (no copy): the member's string pointer points INTO the response buffer (the object name is not copied out) — so the buffer must outlive the member list. [ane: memPtr = l1 + offset(objname).]
3. FIXED HEADER THEN THREE STRINGS: each tuple is the 5-byte address header then object/type/zone pstrings in that order; the walk must skip exactly the header before the first string. [the entityrec layout: netnum(2)+nodeid(1)+sckt(1)+enum(1)+objname.]
4. STRIDE INDEX VIA MULTIPLY: the parallel fixed-record array is indexed by i*sizeof computed with a multiply (not a shift) because sizeof is not a power of two. [goa _Multiply.]
5. SELECT-FLAG CLEARED ON COPY: a freshly-copied member starts unselected. [ane memFlag=0.]

## EVIDENCE
- mneE/mne2: `lda [l1]/and #$ff/sec/adc l1/sta l1/bcc/inc l1+2` (advance past pstring, +1 via sec).
- mne: `lda l1/clc/adc #5/sta l1 ...` (skip the 5-byte header) then `jsr mneE` x2.
- ane: copy netnum/nodeid/sckt/enum from [l1] (entityrec offsets) to [l4] (memrec offsets); `lda l1/clc/adc #entityrec.objname/sta [l4],memptr` (member -> in-buffer name); memflag=0; ane3 advance l1 (mne) and l4 (+memrec.sizeof).
- goa: `pha x3/element/pushw #memrec.sizeof/_Multiply/pla->l4` (i*sizeof). gip/giz add the array base.

## PROVENANCE
GS/OS 6.0.1 AppleTalk Namer CDEV — Michael V. Stein, 1990. (c) Apple 1990-1992. occ. 1. CROSS-REF prim.io.pblock_field (fixed-field cursor), prim.system.list_iterator (callback variant). MODE-S; no Apple code copied.

## IMPL (LAYER 2)
asm house macros `_SkipPString &ptr` (`lda [ptr]/and #$ff/sec/adc ptr/...`), `_SkipTuple &ptr` (header+3 strings), `_MemberAt &base,&i,#sizeof` (i*sizeof via _Multiply + base). INPUT: a DP long ptr; CLOBBERS: A. The advance-past-pstring is the load-bearing reusable op.
