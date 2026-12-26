# prim.io.sysuse_ext_decode -- CANONICAL SPEC (the ISO System-Use vendor-extension signature decoder)

**CANONICAL PRIMITIVE:** `prim.io.sysuse_ext_decode`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn study of the GS/OS 6.0.1 High Sierra FST (`check_apple_ext` / `check_xa` /
> `get_ext_type`, Bryan Atsatt). ISO-9660 reserves a **System-Use** area in volume/dir
> records for vendor extensions. The FST sniffs that area for two signatures -- the Apple-Extensions string
> (which carries native ProDOS filetype/auxtype + a name-transformation flag) and the CD-ROM-XA label -- and
> sets per-volume capability flags + derives native metadata from the matched extension's payload.

---

## ALGORITHM (language-neutral, owned-redrawn)

The System-Use area is a fixed region (per record) holding zero or more vendor extension blobs. Detection is
a **fixed-string compare at a known offset**:

**(1) Apple-Extensions probe (`check_apple_ext`).** At the system-ID offset (format-dependent), compare the
region against the 28-byte Apple signature ('APPLE COMPUTER, INC., TYPE: '). On a full match, read the
following byte: its ProDOS-format bit -> the volume's **ProDOS-transformation** flag (shifted into the state
word), and set the **Apple-extensions** flag. (A mismatch leaves the flags clear -> the disc is treated as
generic ISO/HS.)

**(2) XA probe (`check_xa`).** At the CD-ROM-XA label offset, compare against the 'CD-XA001' signature; on a
full match set the **XA** flag.

**(3) Per-file native-type derive (`get_ext_type`).** In a directory record's System-Use field, after the
file identifier, look for the Apple **signature word** (an old form and a new form are both accepted), then --
if a ProDOS sub-field is present -- read the embedded **filetype** and **auxtype** directly (the disc author
wrote native ProDOS types into the extension). When present, these OVERRIDE the suffix-derived default type
(see `prim.io.metadata_xlate`'s derive-when-native-zero rule and the suffix map). When absent, the type
falls back to a filename-suffix map.

The pattern: **vendor-extension capability sniffing** = (fixed signature, fixed offset, on-match set a
capability flag and/or extract a typed payload). It is forward-compatible (unknown extensions are ignored)
and additive (each signature is an independent arm).

## DATA MODEL

- the Apple signature (28 bytes), the XA signature (8 bytes), the per-record Apple signature word (old/new).
- the state/capability word: ISO bit, Apple-ext bit, ProDOS-transform bit, XA bit.
- the extension payload: a ProDOS sub-field carrying (filetype, auxtype).
- offsets are format-dependent (HS system-ID offset vs ISO) via the active offset table; the XA label is a
  fixed ISO offset.

## INVARIANTS

- **Signature-gated.** A capability flag is set ONLY on a full byte-for-byte signature match; a partial match
  sets nothing (no false positives).
- **Two Apple signature forms accepted** (an old and a new word) -- backward compatibility with earlier
  authoring tools (dated 4/6/89: "Added support for Apple Extensions on CD-ROM XA discs"; 3/10/89: "support
  for version 2 of the Apple Extensions").
- **Native type overrides derived type.** When the extension carries an explicit ProDOS filetype/auxtype, it
  wins over the filename-suffix-derived default (the disc author's intent is authoritative).
- **8-bit-A entry requirement.** The signature compares run in 8-bit accumulator mode (the routines document
  "must be entered with 8-bit accumulator").
- **Forward-compatible / additive.** Unknown System-Use content is ignored; each signature arm is independent
  (Apple-ext and XA are orthogonal flags).
- **Padding tolerance.** `get_ext_type` handles a padding field before the signature (dated 8/12/88).

## EVIDENCE

`check_apple_ext`: byte loop vs `apple_string` (apple_str_len 28) at the system-ID offset; on match read the
next byte, `and #prodos_format`, shift to prodos_bit, `ora #apple_bit`, fold into state_flag. `check_xa`: loop
vs `xa_string` 'CD-XA001' at vol_xa_label_1; on match `ora #xa_bit`. `get_ext_type`: signature_loop accepts
`apple_sig1`/`apple_sig2` (old/new), then a ProDOS sub-field -> filetype (X) + auxtype (A). state_flag bits:
apple_bit/prodos_bit/xa_bit/iso_bit. Distinct from `prim.io.metadata_xlate` (the foreign<->ProDOS reconcile
rules) and `prim.io.suffix_type_map` (the filename-suffix default) -- this is the *on-disc vendor-extension*
source those two consume.

## PROVENANCE

GS/OS 6.0.1 High Sierra FST (`check_apple_ext`/`check_xa`/`get_ext_type`/`apple_string`/`xa_string`) -- Bryan
Atsatt. (C) Apple 1987-1992. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only: a System-Use sniffer = a list of {signature, offset, on-match: set-flag | extract-typed-payload}
arms over a record region. An ISO mount uses it to honor Apple-extension native types + recognize XA;
adding Rock Ridge / SUSP is a new signature arm (additive, forward-compatible by construction).
