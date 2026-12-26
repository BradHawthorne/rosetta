#!/usr/bin/env python3
"""An ORG'd segment keeps its ORG and its relocation records.  Ledger DSM-108.

asmiigs writes a same-segment record ORG-relative and its field ORG-absolute
(docs/design/OMF_ADDRESS_CONVENTIONS.md): in GQuit's `seg_gldr`, ORG $6800,
`sta |custom_boot` is `8D D8 7C` with `cRELOC off=$0004 val=$14D8`.  deasmiigs
compared every operand with the record's value as if the two were the same
number, so in an ORG'd segment no record matched its operand and every one
was written as a literal; and the PROC line carried no ORG, so the
reassembled header said ORG 0.  GQuit lost 677 of its records.

The operand is now compared with `value + ORG` (the bytes the record stands
for), looked up by the record's own value, and the PROC is written
`PROC EXPORT,ORG $6800`.

Checks:
  - synthetic: two ORG'd segments (one in bank $E0) and one relocatable,
    with absolute, indexed, indirect, long and immediate references and
    table words; decoded and reassembled: header ORGs, every record and the
    code bytes are unchanged.  Each segment has fewer than eight records of
    a size: at eight the object writer packs them into a SUPER record,
    which could not carry an ORG'd segment's value until ASM-91;
  - Apple: GQuit.src decoded by default keeps every segment's ORG and loses
    at most GQUIT_MAX_LOST records (677 before; 211 at DSM-108, 142 once
    ASM-91 stopped packing its ORG-relative records into SUPER).
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import tempfile

SYNTH = ("\t\tMACHINE\tM65816\n\t\tLONGA\tON\n\t\tLONGI\tON\n"
         "Lo\t\tPROC\tEXPORT,ORG $6800\n"
         "\t\tlda\t#$0000\n\t\tsta\tflag\n\t\tlda\ttable,X\n"
         "\t\tlda\t>flag\n\t\tjmp\t(vec)\n\t\tldx\t#table\n"
         "\t\tjsr\tsub\n\t\trts\n"
         "sub\t\trts\n"
         "flag\t\tdc.w\t0\nvec\t\tdc.w\tsub\ntable\t\tdc.w\tflag\n\t\tENDP\n"
         "Hi\t\tPROC\tEXPORT,ORG $E0D000\n"
         "\t\tlda\thword\n\t\tsta\t>hword\n\t\tjsr\thsub\n\t\trtl\n"
         "hsub\t\tstz\thword\n\t\trts\nhword\t\tdc.w\t0\n\t\tENDP\n"
         "Rel\t\tPROC\tEXPORT\n\t\tlda\trword\n\t\trts\nrword\t\tdc.w\t0\n\t\tENDP\n"
         "\t\tEND\n")

GQUIT_MAX_LOST = 150


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=600, errors="replace")


def orgs(path):
    """(segment name position, ORG) per segment header."""
    b, o, out = open(path, "rb").read(), 0, []
    while o + 44 <= len(b):
        bc = struct.unpack_from("<I", b, o)[0]
        out.append(struct.unpack_from("<I", b, o + 24)[0])
        if bc == 0:
            break
        o += bc
    return out


def roundtrip(a, td, tag, omf):
    out, rt = os.path.join(td, tag + ".s"), os.path.join(td, tag + ".rt.omf")
    r = run([a.deasmiigs, omf, "-o", out])
    if r.returncode:
        return None, "deasmiigs failed: " + (r.stderr or r.stdout)[-400:]
    r = run([a.asmiigs, out, "-o", rt])
    if r.returncode:
        return None, "reassembly failed: " + (r.stderr or r.stdout)[-400:]
    return rt, None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    scripts = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "scripts")
    sys.path.insert(0, scripts)
    import corpus_location  # noqa: E402
    import omf_sites  # noqa: E402
    from corpus_roundtrip import segment_code  # noqa: E402

    def code(o):
        return [x[1] for x in segment_code(o) or []]

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm108_") as td:
        s, omf = os.path.join(td, "synth.s"), os.path.join(td, "synth.omf")
        with open(s, "w", newline="\n") as fh:
            fh.write(SYNTH)
        r = run([a.asmiigs, s, "-o", omf])
        if r.returncode:
            print("FAIL: synthetic source did not assemble\n" + (r.stderr or r.stdout)[-400:])
            return 1
        if 0x6800 not in orgs(omf) or 0xE0D000 not in orgs(omf):
            print("FAIL: synthetic object lacks its ORGs: %r" % orgs(omf))
            return 1
        orig = omf_sites.reloc_sites(a.dumpiigs, omf)
        if len(orig) != 13:
            print("FAIL: synthetic object has %d records, want 13" % len(orig))
            return 1
        rt, err = roundtrip(a, td, "synth", omf)
        if err:
            fails.append("synthetic: " + err)
        else:
            _c, missing, _ad, wrong = omf_sites.compare(orig, omf_sites.reloc_sites(a.dumpiigs, rt))
            if missing or wrong:
                fails.append("synthetic: records lost %r wrong %r" % (missing, wrong))
            if orgs(rt) != orgs(omf):
                fails.append("synthetic: ORGs %r, want %r" % (orgs(rt), orgs(omf)))
            if code(omf) != code(rt):
                fails.append("synthetic: code bytes changed")

        src_root = corpus_location.find_corpus()
        orca = corpus_location.find_orca()
        if not src_root or not orca:
            print("  Apple half skipped: " + corpus_location.missing_message())
        else:
            src = os.path.join(src_root, "GS.OS", "OS", "GQuit", "GQuit.src")
            if not os.path.isfile(src):
                fails.append("GS.OS/OS/GQuit/GQuit.src not found")
            else:
                inc = list(corpus_location.orca_utility_argument_flags(orca))
                for d in [os.path.join(orca, "AInclude"), os.path.join(orca, "AppleUtil"),
                          os.path.join(orca, "m2defs"), os.path.join(src_root, "GS.OS", "Common"),
                          src_root, os.path.dirname(src)]:
                    if os.path.isdir(d):
                        inc += ["-I", d]
                gomf = os.path.join(td, "gquit.omf")
                r = run([a.asmiigs, src, "-o", gomf] + inc)
                if r.returncode:
                    print("FAIL: GQuit.src did not assemble\n" + (r.stderr or r.stdout)[-600:])
                    return 1
                gorig = omf_sites.reloc_sites(a.dumpiigs, gomf)
                rt, err = roundtrip(a, td, "gquit", gomf)
                if err:
                    fails.append("GQuit: " + err)
                else:
                    _c, missing, _ad, wrong = omf_sites.compare(gorig, omf_sites.reloc_sites(a.dumpiigs, rt))
                    lost = len(missing) + len(wrong)
                    print("  GQuit: %d of %d records lost; ORGs %s" %
                          (lost, len(gorig), " ".join("$%X" % x for x in orgs(rt))))
                    if lost > GQUIT_MAX_LOST:
                        fails.append("GQuit: %d records lost, ceiling %d" % (lost, GQUIT_MAX_LOST))
                    if orgs(rt) != orgs(gomf):
                        fails.append("GQuit: ORGs %r, want %r" % (orgs(rt), orgs(gomf)))
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: ORG'd segments keep their ORG and their records")
    return 0


if __name__ == "__main__":
    sys.exit(main())
