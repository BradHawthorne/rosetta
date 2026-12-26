#!/usr/bin/env python3
"""The low word of a flagged proc pointer keeps its flag.  Ledger DSM-110.

Apple passes hook and filter procs with bit 31 set as a flag (WindMgr
NewCalls: `pushlong #myEventFilter+$80000000`, "bit 31 of event hook").  The
push is two records with the same value, Label+$80000000: a `shift=-16` one
for the bank word and a `shift=0` one for the low word.  The field of the low
word holds only the label's low sixteen bits.  ASM-66 spells the bank word
`pea Label+$80000000>>16`; the low word was spelled `pea Label`, which
reassembles to the same bytes and a record WITHOUT the flag.  While the
object writer packed that record into a SUPER (which reads its value back
from the field) the two agreed; once the writer keeps it as a RELOC with its
whole value (ASM-91) the reassembly loses the flag.

The low word is now spelled `!Label+$80000000` whenever the record starting at
the operand carries bit 31.

Checks (synthetic): `pea hook+$80000000>>16 / pea |hook+$80000000 /
lda |hook+$80000000` with `hook` traced (named) and untraced (named as an
anchor plus delta) reassembles to the same bytes and the same records,
values included.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

BODY = ("\t\tpea\thook+$80000000>>16\n\t\tpea\t|hook+$80000000\n"
        "\t\tlda\t|hook+$80000000\n")
HEAD = "\t\tMACHINE\tM65816\n\t\tLONGA\tON\n\t\tLONGI\tON\nMain\t\tPROC\tEXPORT\n"
CASES = {
    "traced": HEAD + BODY + "\t\tjsr\thook\n\t\trtl\nhook\t\trts\n\t\tENDP\n\t\tEND\n",
    "untraced": HEAD + BODY + "\t\trtl\nhook\t\trtl\n\t\tENDP\n\t\tEND\n",
}
REC_RE = re.compile(r"\$(E2|F5) c?RELOC\s+size=(\d) shift=(-?\d+) off=\$([0-9A-F]+) val=\$([0-9A-F]+)")


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300, errors="replace")


def records(dumpiigs, path):
    return sorted((int(s), int(sh), int(o, 16), int(v, 16))
                  for _k, s, sh, o, v in REC_RE.findall(run([dumpiigs, path]).stdout or ""))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--asmiigs", required=True)
    ap.add_argument("--deasmiigs", required=True)
    ap.add_argument("--dumpiigs", required=True)
    a = ap.parse_args()
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "..", "..", "..", "scripts"))
    from corpus_roundtrip import segment_code  # noqa: E402

    fails = []
    with tempfile.TemporaryDirectory(prefix="dsm110_") as td:
        for tag, src in CASES.items():
            s, o = os.path.join(td, tag + ".s"), os.path.join(td, tag + ".omf")
            out, rt = os.path.join(td, tag + ".dis.s"), os.path.join(td, tag + ".rt.omf")
            with open(s, "w", newline="\n") as fh:
                fh.write(src)
            r = run([a.asmiigs, s, "-o", o])
            if r.returncode:
                print("FAIL: %s did not assemble\n%s" % (tag, (r.stderr or r.stdout)[-300:]))
                return 1
            want = records(a.dumpiigs, o)
            flagged = [x for x in want if x[3] & 0x80000000]
            if len(flagged) != 3:
                print("FAIL: %s has %d flagged records, want 3: %r" % (tag, len(flagged), want))
                return 1
            r = run([a.deasmiigs, o, "-o", out])
            if r.returncode:
                fails.append("%s: deasmiigs failed" % tag)
                continue
            r = run([a.asmiigs, out, "-o", rt])
            if r.returncode:
                fails.append("%s: reassembly failed: %s" % (tag, (r.stderr or r.stdout)[-300:]))
                continue
            got = records(a.dumpiigs, rt)
            if got != want:
                fails.append("%s: records %r, want %r" % (tag, got, want))
            if dict(segment_code(rt) or []).get("Main") != dict(segment_code(o) or []).get("Main"):
                fails.append("%s: code bytes changed" % tag)
    if fails:
        print("FAIL:")
        for f in fails:
            print(" -", f)
        return 1
    print("PASS: the low word of a flagged proc pointer keeps its flag")
    return 0


if __name__ == "__main__":
    sys.exit(main())
