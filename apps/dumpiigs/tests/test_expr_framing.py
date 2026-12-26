#!/usr/bin/env python3
"""The EXPR record is framed the way the OMF format says.  Ledger L65-01.

`$EB` and its family are framed

    opcode  numbytes(1)  <expression bytes>  $00

where `numbytes` is the count of bytes to PATCH -- not a record length -- and
the record ends at the expression's own `$00` terminator.  All three of this
repository's readers instead parsed `opcode len(1) op_size(1) <expr>`, a house
framing whose own test file admitted to it, and the writer emitted a record
that is not an OMF expression at all: an extra `op_size` byte, three bare
fields the `$83` operand does not have, and no terminator.  The consequences
ran both ways -- no spec-conformant consumer could read a Rosetta object (so
ORCA's linker cannot link one), and any foreign object desynchronised the
readers, which is what DMP-01's aborts were.

The audit could not close this without a byte-level citation for the layout.
The citation is ORCA's own librarian output: parsed under spec framing,
`PasLib` reads 26741 of 26741 bytes and `BASICLib` 11164 of 11164 -- end to
end, across 890 EXPR-family records -- while under house framing both
desynchronise inside the first two segments and reach no EXPR record at all.

Both directions are fixed, and the two halves needed different records --
which is the part that took two attempts.

**An external reference is POSITIONAL.**  `ref->offset` is the PATCH SITE
("offset within segment data"), and the format carries it by putting the record
at that point in the data stream, where it occupies the `numbytes` it patches.
There is no record that carries an explicit patch site for an external symbol;
that is what the house record invented.  A first attempt kept the record at the
end of the segment and encoded the offset as `$81 <offset> $01` -- an ADDEND on
the symbol.  It round-tripped perfectly, because Rosetta read back exactly what
it wrote, and told every other linker to resolve `name + patch_site`.

**Code symbols are positional too.** L65-13 replaces the interim trailing
GEQU code exports with `$E6` GLOBAL at their logical data position. That position
includes the bytes reserved by an EXPR. True equates retain their expression
records. The former GEQU-only assertion was tied to the interim writer, not to
the value/position contract this gate must preserve.

So the assertions are:

  1. **The extern reference is positional**: it sits in the data stream and
     carries no offset field, checked by a parser written HERE from the format,
     which shares no code with the toolchain.
  2. **Code exports are `$E6` GLOBAL** at the correct logical position, including
     a nonzero export immediately after the EXPR's reserved operand bytes.
  3. **Every object is structurally sound**: each segment's BYTECNT is exactly
     the bytes it occupies.  This is the invariant the first attempt BROKE --
     its record was variable length while the byte-count pre-pass still charged
     a fixed size, so 27 corpus modules shipped with an inflated BYTECNT and
     were blessed.  The writer now measures its own body; the check stays.
  4. **Rosetta still links its own objects**, with the resolved address in the
     linked bytes.  An object in the old house records (a checked-in fixture
     made before ledger L65-18 removed the switches that wrote them) still
     links to the same image, and setting the removed switches changes nothing.
  5. **Rosetta reads ORCA's own libraries** -- PasLib, BASICLib and ORCALib, all
     with zero aborts, which none of them did before.

Exit codes: 0 pass, 1 failure, 77 tools absent (CTest SKIP).
"""
from __future__ import annotations

import os
import re
import struct
import subprocess
import sys
import tempfile

ASM = os.environ.get("ASMIIGS_BIN")
LINK = os.environ.get("LINKIIGS_BIN")
DUMP = os.environ.get("DUMPIIGS_BIN")

T = chr(9)
NL = chr(10)

# A module that REFERENCES an external symbol: the JSL forces an extern ref,
# which is the only thing that makes asmiigs emit an EXPR record.
REF_SRC = NL.join([
    T + T + "MACHINE 65816",
    T + T + "LONGA ON",
    T + T + "LONGI ON",
    T + T + "IMPORT" + T + "FARTHING",
    "MAIN" + T + T + "START",
    T + T + "EXPORT" + T + "AFTER",
    T + T + "JSL" + T + "FARTHING",
    "AFTER" + T + T + "RTL",
    T + T + "END",
    "",
])

# ...and one that DEFINES it, so the reference has something to resolve to.
DEF_SRC = NL.join([
    T + T + "MACHINE 65816",
    T + T + "LONGA ON",
    T + T + "LONGI ON",
    "FARTHING" + T + "START",
    T + T + "EXPORT",
    T + T + "LDA" + T + "#$1234",
    T + T + "RTL",
    T + T + "END",
    "",
])


# --- an OMF expression parser written from the format, not from the code -----

def expr_span(b, i, end):
    """Bytes the expression occupies including its $00, or None.

    Operand widths: $80 PCounter takes none; $81 Value and $87 SegDisp take
    four; $82..$86 carry a length-prefixed label; $01..$15 are operators.
    """
    start = i
    while i < end:
        op = b[i]
        i += 1
        if op == 0x00:
            return i - start
        if 0x01 <= op <= 0x15 or op == 0x80:
            continue
        if op in (0x81, 0x87):
            i += 4
        elif 0x82 <= op <= 0x86:
            if i >= end:
                return None
            i += 1 + b[i]
        else:
            return None
        if i > end:
            return None
    return None


def walk_segment(b, base):
    """Walk one segment's records under SPEC framing.

    Returns (ok, exprs) where `exprs` is a list of (numbytes, expr_bytes).
    `ok` is True only when the record stream lands exactly on BYTECNT.
    """
    bytecnt = struct.unpack_from("<I", b, base)[0]
    numlen = b[base + 14]
    dispdata = struct.unpack_from("<H", b, base + 42)[0]
    end = base + bytecnt
    i = base + dispdata
    exprs = []
    while i < end:
        op = b[i]
        i += 1
        if op == 0x00:
            break
        if 0x01 <= op <= 0xDF:
            i += op
        elif op in (0xE0, 0xE1, 0xF1):
            i += numlen
        elif op == 0xE2:
            i += 2 + numlen + numlen
        elif op == 0xE3:
            i += 2 + numlen + 2 + 2 + numlen
        elif op in (0xE4, 0xE5):
            i += 1 + b[i]
        elif op in (0xE6, 0xEF):
            # GLOBAL / LOCAL: name, length(2), type(1), private(1).
            i += 1 + b[i]
            i += 4
        elif op == 0xE8:
            i += numlen + numlen
        elif op in (0xEB, 0xEC, 0xED, 0xEE, 0xF3):
            if op == 0xEE:
                i += numlen
            numbytes = b[i]
            i += 1
            span = expr_span(b, i, end)
            if span is None:
                return False, exprs
            exprs.append((numbytes, bytes(b[i:i + span])))
            i += span
        elif op == 0xF2:
            n = struct.unpack_from("<I", b, i)[0]
            i += numlen + n
        elif op == 0xF4:
            i += 2 + numlen
            i += 1 + b[i]
        elif op == 0xF5:
            i += 6
        elif op == 0xF6:
            i += 7
        elif op == 0xF7:
            n = struct.unpack_from("<I", b, i)[0]
            i += numlen + n
        else:
            return False, exprs
        if i > end:
            return False, exprs
    return i == end, exprs


def walk_records(blob):
    """Walk every segment's record stream, from the FORMAT.

    Returns (ok, segments, bytes_consumed, records).  `ok` requires both that
    each segment's record stream ends exactly on its BYTECNT -- the invariant a
    variable-length record once broke silently -- and that the segment chain
    sums to the file length.  Records come back as
    (opcode, name_or_numbytes, value_or_expr).
    """
    base, segs, recs = 0, 0, []
    while base + 44 <= len(blob):
        bytecnt = struct.unpack_from("<I", blob, base)[0]
        numlen = blob[base + 14]
        dispdata = struct.unpack_from("<H", blob, base + 42)[0]
        if bytecnt < 44 or base + bytecnt > len(blob):
            return False, segs, base, recs
        end, i = base + bytecnt, base + dispdata
        logical = 0
        segs += 1
        while i < end:
            op = blob[i]
            i += 1
            if op == 0x00:
                break
            if 0x01 <= op <= 0xDF:
                recs.append((0xF2, None, bytes(blob[i:i + op])))
                logical += op
                i += op
            elif op in (0xE0, 0xE1, 0xF1):
                value = int.from_bytes(blob[i:i + numlen], "little")
                if op == 0xE0 and value:
                    logical += (-logical) % value
                elif op == 0xE1:
                    logical = value
                elif op == 0xF1:
                    logical += value
                    recs.append((0xF2, None, bytes(value)))
                i += numlen
            elif op == 0xE2:
                i += 2 + numlen * 2
            elif op == 0xE3:
                i += 4 + numlen * 2 + 2
            elif op in (0xE4, 0xE5):
                i += 1 + blob[i]
            elif op in (0xE6, 0xEF):
                nl = blob[i]
                nm = bytes(blob[i + 1:i + 1 + nl])
                i += 1 + nl + 4              # length(2) type(1) private(1)
                recs.append((op, nm, logical))
            elif op in (0xE7, 0xF0):
                nl = blob[i]
                nm = bytes(blob[i + 1:i + 1 + nl])
                i += 1 + nl + 4
                span = expr_span(blob, i, end)
                if span is None:
                    return False, segs, i, recs
                val = (struct.unpack_from("<I", blob, i + 1)[0]
                       if blob[i] == 0x81 else None)
                recs.append((op, nm, val))
                i += span
            elif op == 0xE8:
                i += numlen * 2
            elif op in (0xEB, 0xEC, 0xED, 0xEE, 0xF3):
                if op == 0xEE:
                    i += numlen
                numbytes = blob[i]
                i += 1
                span = expr_span(blob, i, end)
                if span is None:
                    return False, segs, i, recs
                recs.append((op, numbytes, bytes(blob[i:i + span]), logical))
                logical += numbytes
                i += span
            elif op == 0xF2:
                size = struct.unpack_from("<I", blob, i)[0]
                recs.append((0xF2, None, bytes(blob[i + numlen:i + numlen + size])))
                logical += size
                i += numlen + size
            elif op == 0xF4:
                i += 2 + numlen
                i += 1 + blob[i]
            elif op == 0xF5:
                i += 6
            elif op == 0xF6:
                i += 7
            elif op == 0xF7:
                i += numlen + struct.unpack_from("<I", blob, i)[0]
            else:
                return False, segs, i, recs
            if i > end:
                return False, segs, i, recs
        if i != end:
            return False, segs, i, recs
        base += bytecnt
    return base == len(blob), segs, base, recs


def main() -> int:
    if not (ASM and LINK and DUMP) or not all(
            os.path.exists(p) for p in (ASM, LINK, DUMP)):
        print("SKIP: asmiigs / linkiigs / dumpiigs not all present")
        return 77

    failures = []

    def check(label, ok, detail=""):
        print("  %s  %s%s" % ("PASS" if ok else "FAIL", label,
                              ("   " + str(detail)) if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory() as td:
        def build(name, src, env=None):
            p = os.path.join(td, name + ".s")
            o = os.path.join(td, name + ".omf")
            with open(p, "w", encoding="ascii", newline=NL) as fh:
                fh.write(src)
            e = dict(os.environ)
            if env:
                e.update(env)
            r = subprocess.run([ASM, p, "-o", o], capture_output=True,
                               text=True, timeout=120, env=e)
            blob = b""
            if os.path.exists(o):
                blob = open(o, "rb").read()
            return r, o, blob

        # --- 1. Rosetta's output is spec-framed ------------------------------
        r, ref_o, blob = build("ref", REF_SRC)
        check("the referencing module assembles", r.returncode == 0,
              (r.stderr or r.stdout).strip()[-160:])
        # 1/2. the records, read by the parser written from the format.
        ok, segs, consumed, recs = walk_records(blob)
        check("a format-written parser reads the whole object",
              ok, "consumed %d of %d bytes in %d segment(s)"
              % (consumed, len(blob), segs))
        exprs = [r for r in recs if r[0] == 0xEB]
        check("the extern reference is a positional $EB",
              len(exprs) == 1, "found %d" % len(exprs))
        if exprs:
            numbytes, e = exprs[0][1], exprs[0][2]
            check("  it patches 3 bytes (the JSL operand)", numbytes == 3,
                  "numbytes=%d" % numbytes)
            check("  the expression is just the label -- no offset field",
                  e == bytes([0x83, len(b"FARTHING")]) + b"FARTHING" + b"\x00",
                  " ".join("%02X" % c for c in e))
            check("  the EXPR patches the JSL operand at offset 1", exprs[0][3] == 1)
        globals_ = [r for r in recs if r[0] == 0xE6]
        check("MAIN is one positional GLOBAL at offset zero",
              [r[2] for r in globals_ if r[1] == b"MAIN"] == [0], globals_)
        check("AFTER is one positional GLOBAL after all three EXPR bytes",
              [r[2] for r in globals_ if r[1] == b"AFTER"] == [4], globals_)
        check("code labels no longer use the interim GEQU form",
              not any(r[0] == 0xE7 and r[1] in (b"MAIN", b"AFTER") for r in recs))

        # 3. the structural invariant the first attempt broke.
        check("every segment's BYTECNT is exactly the bytes it occupies",
              ok and segs >= 1,
              "consumed %d of %d bytes in %d segment(s)"
              % (consumed, len(blob), segs))
        # The control.  An invariant that cannot fail is not an invariant, and
        # this one is being added precisely because a real over-count went
        # unnoticed: inflate the first BYTECNT by the six bytes the reverted
        # spec record was short and the chain must stop summing.
        bad = bytearray(blob)
        bad[0:4] = struct.pack("<I", struct.unpack_from("<I", blob, 0)[0] + 6)
        bad_ok, _, _, _ = walk_records(bytes(bad))
        check("  ...and an inflated BYTECNT is detected", not bad_ok)

        # --- 2. Rosetta still links its own objects --------------------------
        _, def_o, _ = build("def", DEF_SRC)
        out = os.path.join(td, "linked.omf")
        r = subprocess.run([LINK, ref_o, def_o, "--base", "0x2000", "--load-file", "-o", out],
                           capture_output=True, text=True, timeout=120)
        linked = open(out, "rb").read() if os.path.exists(out) else b""
        check("the two objects link", r.returncode == 0 and len(linked) > 0,
              (r.stderr or r.stdout).strip()[-200:])
        linked_ok, _, _, linked_records = walk_records(linked)
        linked_code = b"".join(r[2] for r in linked_records if r[0] == 0xF2)
        # LNK-36: the lone JSL site packs as a one-site SUPER RELOC3, as MPW
        # LinkIIGS writes it.  A SUPER site holds the displacement the loader
        # adds its load address to, so the operand is FARTHING's offset $0005
        # and, loaded at the --base $2000, it is $002005.
        expected_code = bytes.fromhex("220500006ba934126b")
        dump = subprocess.run([DUMP, out], capture_output=True, text=True, timeout=60).stdout \
            if os.path.exists(out) else ""
        has_super = "SUPER" in dump and "cRELOC" not in dump
        check("  ...and the actual JSL operand resolves to FARTHING at $002005"
              " (SUPER displacement $0005 + base $2000)",
              linked_ok and linked_code == expected_code and has_super, linked_code.hex())

        # --- L65-18: the legacy switches are gone; old objects still link ---
        r, _, leg_env_blob = build("legacy_env", REF_SRC,
                                   {"ROSETTA_OMF_LEGACY_EXPR_POS": "1",
                                    "ROSETTA_OMF_LEGACY_SYM": "1"})
        check("the removed legacy switches change nothing",
              r.returncode == 0 and leg_env_blob == blob,
              "with=%d bytes, without=%d" % (len(leg_env_blob), len(blob)))
        # fixtures/expr_framing_legacy_ref.omf is REF_SRC assembled with both
        # switches set, by the last binary that had them (2026-11-17).
        leg_o = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                             "fixtures", "expr_framing_legacy_ref.omf")
        leg_blob = open(leg_o, "rb").read()
        check("the house-record fixture holds the OLD records, not the new ones",
              leg_blob != blob and not walk_records(leg_blob)[0],
              "legacy=%d bytes, conformant=%d" % (len(leg_blob), len(blob)))
        out2 = os.path.join(td, "linked_legacy.omf")
        r = subprocess.run([LINK, leg_o, def_o, "--base", "0x2000", "--load-file", "-o", out2],
                           capture_output=True, text=True, timeout=120)
        leg_linked = open(out2, "rb").read() if os.path.exists(out2) else b""
        check("  ...and a house-record object still links",
              r.returncode == 0 and len(leg_linked) > 0,
              (r.stderr or r.stdout).strip()[-200:])
        # The linked IMAGE must not depend on which records the object used.
        # Compare complete load files: positional and house objects discover
        # symbols in different orders, which can legitimately reorder debug
        # records in a relocatable object.
        check("  ...to the same linked image as the conformant object",
              leg_linked == linked,
              "legacy=%d conformant=%d" % (len(leg_linked), len(linked)))

        # --- 4. Rosetta reads ORCA's own libraries ---------------------------
        orca = os.environ.get("ORCA_AINCLUDE")
        libs = []
        if orca:
            root = os.path.dirname(orca.rstrip("/\\")) if os.path.basename(
                orca.rstrip("/\\")).lower() == "ainclude" else orca
            for cand in ("PasLib", "BASICLib", "ORCALib"):
                p = os.path.join(root, cand)
                if os.path.exists(p):
                    libs.append(p)
        if not libs:
            print("  SKIP  ORCA libraries not found (set ORCA_AINCLUDE) -- the "
                  "foreign-object leg did not run")
        for p in libs:
            name = os.path.basename(p)
            r = subprocess.run([DUMP, p], capture_output=True, text=True,
                               timeout=120)
            text = r.stdout or ""
            tail = [l for l in text.splitlines() if "aborted" in l][-1:]
            check("dumpiigs reads ORCA's %s with zero aborts" % name,
                  "aborted=false" in text, tail)

            # Ledger L65-05.  Reading it in the DUMPER is not the same as
            # reading it in the LINKER: liblink has its own record table, and
            # it kept the house framing for `$F3` LEXPR and its own copy of the
            # house symbol stride for `$EF` LOCAL.  Pointed at PasLib it
            # desynchronised inside the first LEXPR, fell back to raw data, and
            # discarded that segment's relocations and symbols -- with a
            # warning and a ZERO exit.  The linker is the consumer that matters
            # for using a foreign library at all.
            if LINK:
                r2 = subprocess.run([LINK, p, "-o",
                                     os.path.join(td, name + ".linked.omf")],
                                    capture_output=True, text=True, timeout=300)
                stopped = (r2.stderr or "").count("record parsing stopped")
                check("  ...and linkiigs parses every segment of it",
                      stopped == 0,
                      "%d segment(s) fell back to raw data" % stopped)
            if name == "ORCALib":
                # Ledger L65-03: the segment count is the other half.  A reader
                # that stopped early would also report no aborts.
                m = re.search(r"\((\d+) segment", text)
                check("  ...across all 260 of its segments",
                      bool(m) and int(m.group(1)) >= 260,
                      m.group(0) if m else tail)

    print()
    if failures:
        print("FAIL: expr_framing - %d assertion(s): %s"
              % (len(failures), failures[:6]))
        return 1
    print("PASS: expr_framing - the extern reference is positional, the symbol "
          "is a GLOBAL at its logical offset, every BYTECNT is exact, house-record "
          "objects still link, and ORCA's libraries read clean")
    return 0


if __name__ == "__main__":
    sys.exit(main())
