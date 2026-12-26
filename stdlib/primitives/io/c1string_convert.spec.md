# prim.io.c1string_convert — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.c1string_convert`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
GS/OS speaks Class-1 strings {length:word, char[]} (and Class-1 OUTPUT result-buffers {bufSize:word, length:word, char[]}); the classic toolbox/ProDOS world wants pstrings {length:byte, char[]}. This cluster converts between them. (1) PStringToNewC1String: allocate a handle of size 2+len, copy the pstring chars after a length WORD. (2) C1OutputToC1Input: an SF reply comes back as a C1OUTPUT (bufSize,length,bytes); to feed it to the Resource Mgr (which wants C1INPUT = length,bytes) slide the {length+bytes} block down 2 bytes over the bufSize word (a BlockMove of size-2 from +2 to +0). (3) C1OutputToPString: convert a C1Output in place to a pstring by writing the (byte) length from the C1 length word's low byte at offset 0 and sliding the chars from +4 to +1. (4) ExtractFilename: given a C1 path handle, read the leading length word, scan BACKWARD for the last ':' separator, and copy the tail (the leaf filename) into a pstring output. Each is a small pointer/length juggle around the length-prefix difference.

## DATA MODEL
C1Input {len:word, char[]}. C1Output / ResultBuf255 {bufSize:word, len:word, char[]}. pstring {len:byte, char[]}. The conversions are all in-place or single-alloc slides keyed on the 1-byte vs 2-byte length prefix and the extra bufSize word.

## INVARIANTS
- C1 length is a WORD, pstring length is a BYTE — the conversion must move by the right prefix width (a 1-vs-2 byte error shifts the whole string).
- C1Output has an EXTRA leading bufSize word vs C1Input — Output->Input slides down 2 bytes; forgetting the slide feeds the Resource Mgr a string offset by the bufSize word.
- In-place conversions (C1OutputToC1Input/ToPString) overwrite the SAME handle — the slide direction (down, low-to-high source) must not clobber unread source bytes (BlockMove handles overlap correctly here because it copies low->high with dest<src).
- ExtractFilename scans BACKWARD from end for ':' so it gets the LAST path component — a forward scan returns the volume, not the leaf.
- ExtractFilename writes a pstring (byte length) tail — the output length byte must be set after the char copy.
- PStringToNewC1String allocates 2+len (word prefix), not 1+len — under-allocating by one truncates the last char.

## EVIDENCE
uUtils.inc.p PStringToNewC1String (NewHandle(2+size); BlockMove chars to +2; TheNewHandle^^ := size), C1OutputToC1Input (BlockMove ptr+2 -> ptr, size GetHandleSize-2), C1OutputToPString (MyPointer^[0]:=MyPointer^[2]; BlockMove +4 -> +1), ExtractFilename (len from WordPtr; backward while pathPtr[i+2]<>':' ; BlockMove tail; len byte). Sibling of StdFile gsos_to_pstring. Recognized as a UNIQUE/MERGE family (the C1 conversion cluster).

## PROVENANCE
GS/OS 6.0.1 Teach uUtils.inc.p (PStringToNewC1String/C1OutputToC1Input/C1OutputToPString/ExtractFilename) — Apple. occ. 1 (MERGE with prim.io.gsos_to_pstring expected in reconcile).

## SIGNATURE
PStringToNewC1String(pstr)->handle (len-word + bytes); C1OutputToC1Input(h): slide a C1Output {len,maxLen,bytes} down by 2 to a C1Input {len,bytes}; C1OutputToPString(h): rewrite the result-buffer head so a C1Output becomes an in-place pstring; ExtractFilename(pathHandle, outTitle): backward-scan a C1 path for the last ':' separator, copy the tail as a pstring.
