# prim.io.sp_param_list_marshal — CANONICAL SPEC (SmartPort extended-call parameter-list template family)

**CANONICAL PRIMITIVE:** `prim.io.sp_param_list_marshal`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (the to_b0_core SmartPort call
> parameter-list templates + setup_sp_call). Owned-redrawn. The block-device CARRIER half of `transport_dispatch`:
> a uniform pre-built parameter-list shape for every SmartPort command. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Every SmartPort command the driver issues is a PRE-BUILT, STATICALLY-ALLOCATED parameter list with a uniform
shape: `{ cmd-byte, plist-ptr:long } -> plist{ param-count:byte, unit:byte, list-ptr:long, code:byte, ... }`.
The driver keeps one list per command (status / extended-status / control / read-block / write-block /
read-bytes / write-bytes / set-hook / set-adrs / download) and ISSUES one by loading X with the list's address
and calling the bank-0 core dispatcher `to_b0_core` (the `g_dispatch`/$01FC84 entry) with the device number in A.

The mutable fields (unit number, block number, buffer pointer, byte count, control payload) are PATCHED IN PLACE
just before the call (`setup_sp_call` writes drvr_blk_num/buf_ptr/blk_size + the DIB's unit# into ALL the
read/write lists at once). The command byte's high nibble encodes the call class ($40 status, $41 control-read,
$42 control-write, $44 control, $48 read-bytes, $49 write-bytes, $4A ext-control); the low part + the code byte
select the operation.

This is the SAME marshalling discipline as the AFP request/reply and the ATalk transport — a fixed register/
block hand-off to a fixed vector — specialized to the SmartPort firmware's extended-call ABI.

## DATA MODEL

The per-command static lists (unit0_stat/dib_stat/set_sides/set_intlv/blockread_list/blockwrite_list/
readbyts_list/writbyts_list/sethook_list/setAdrs_list/dnLoad_list/dsw_stat), each `{cmd, plist-ptr}` + a plist
with `{count, unit, sub-ptr, code, payload}`; the exported field labels (blockrd_blk/buf/unit etc.) are the
in-place patch points.

## INVARIANTS

- one statically-allocated list PER command; the call is "load X=&list, A=devnum, JSL to_b0_core."
- mutable fields are patched in place immediately before the call; setup_sp_call fans the common fields
  (blk/buf/unit) into all I/O lists in one pass.
- the command-byte high nibble is the call class; the code byte selects the operation within the class.
- read-block vs read-bytes ($41 vs $48) is chosen by block-size ($200 vs $20C Mac) — the Mac 524-byte block uses
  the bytes variant.
- the carrier (to_b0_core / $01FC84) is a fixed vector; this primitive only MARSHALS, it does not dispatch (the
  dispatch is the transport/call_dispatch family).

## EVIDENCE

The parameter-list templates in AD3.5.data; setup_sp_call/do_sp_readblk/do_sp_writeblk in AD3.5.read/AD3.5.cmds;
the to_b0_core ($01FC84 g_dispatch) calls throughout. Dated: 20-Mar-89 JOA (the read-bytes Mac-block variant).

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver SmartPort marshalling — RBM (original), JOA (the bytes variants), GAB (the
download lists). (C) Apple 1988-1992. occ. 1 in this piece; sibling of transport_dispatch/afp_marshal.
MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

asm/c: a `_sp_call &list, &devnum` macro + a static-list template generator; the patch-in-place + fixed-vector-
issue shape is the reusable marshalling. Cross-leg sibling of prim.io.transport_dispatch (the carrier) and
prim.io.afp_marshal (the request/reply streams).


---
