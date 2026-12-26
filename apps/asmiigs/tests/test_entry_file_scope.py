#!/usr/bin/env python3
"""An ENTRY label is visible across segments of one assembly, and is not a
public OMF GLOBAL.

Orchard 6.1 build census, defect G (program plan GSOS61-39).

windmgr.asm lists `ENTRY pushwrect` and defines that label inside
`pushyrat PROC`. WDefProc.asm publishes a different `pushwrect PROC`.
Apple links both objects into the Window Manager. Rosetta wrote the ENTRY
label as `GLOBAL priv=0`, and the linker reported the name defined twice.

EXPORT and GLOBAL stay linker-public. An ENTRY equate stays a GEQU.
A PROC name stays the public definition.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
from corpus_roundtrip import segment_code  # noqa: E402

ASM = os.environ.get("ASMIIGS_BIN")
DUMP = os.environ.get("DUMPIIGS_BIN")
LINK = os.environ.get("LINKIIGS_BIN")

# File-top ENTRY, then the label inside another PROC.  That is the WindMgr
# shape.  `EXPORT kept` must remain a public GLOBAL.
MOD_A = """\
\tmachine m65816
\tlonga on
\tentry localent
caller\tproc
\tjsl localent
\trtl
\tendp
host\tproc
\tentry localent
localent
\trtl
\texport kept
kept
\trtl
\tendp
constants\tproc
\tentry absval
absval\tgequ $123456
\tendp
\tend
"""

MOD_B = """\
\tmachine m65816
localent\tproc
\trtl
\tendp
\tend
"""

# Scanlon's label-field form: the name is on the directive, and another
# segment of the same assembly calls it.
MOD_LABEL = """\
\tmachine m65816
\tlonga on
caller\tproc
\tjsl AltEnt
\trtl
\tendp
scanlon\tproc
AltEnt\tentry
\trtl
\tendp
\tend
"""

# ASM-124: the private GLOBAL MPW writes for an ENTRY label (type $4D, priv=1) is file scope;
# only a public record counts here.
EXPORT_RE = re.compile(r"(?:GLOBAL|GEQU)\s+sym=(\S+)(?=\s)(?!\s+type=\$4D\s+priv=1)")
GEQU_VAL = re.compile(r"GEQU\s+sym=absval\b.*?val=\$([0-9A-Fa-f]+)", re.I)


def dump_text(omf: str) -> str:
    r = subprocess.run([DUMP, omf], capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit(f"dumpiigs failed\n{r.stdout}{r.stderr}")
    return r.stdout


def assemble(src: str, path: str, omf: str) -> subprocess.CompletedProcess[str]:
    with open(path, "w", newline="\n") as fh:
        fh.write(src)
    return subprocess.run([ASM, path, "-o", omf], capture_output=True, text=True)


def main() -> int:
    if (not ASM or not os.path.isfile(ASM) or not DUMP or not os.path.isfile(DUMP)
            or not LINK or not os.path.isfile(LINK)):
        print("SKIP: ASMIIGS_BIN, DUMPIIGS_BIN or LINKIIGS_BIN is not set")
        return 77

    failures: list[str] = []

    def check(label: str, ok: bool, detail: str = "") -> None:
        print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"  {detail}" if detail else ""))
        if not ok:
            failures.append(label)

    with tempfile.TemporaryDirectory(prefix="gsos61_39_") as td:
        a_s, b_s = os.path.join(td, "a.s"), os.path.join(td, "b.s")
        a_o, b_o = os.path.join(td, "a.omf"), os.path.join(td, "b.omf")
        linked = os.path.join(td, "linked.omf")
        ar = assemble(MOD_A, a_s, a_o)
        text = (ar.stdout or "") + (ar.stderr or "")
        check("entry object assembles", ar.returncode == 0, text.strip())
        if ar.returncode == 0:
            check("no external-reference warning",
                  "external" not in text.lower(), text.strip())
            dump = dump_text(a_o)
            names = {n.lower() for n in EXPORT_RE.findall(dump)}
            check("ENTRY label is not a GLOBAL", "localent" not in names,
                  " ".join(sorted(names)))
            check("EXPORT spelling stays a GLOBAL", "kept" in names,
                  " ".join(sorted(names)))
            check("PROC names stay public",
                  {"caller", "host", "constants"} <= names,
                  " ".join(sorted(names)))
            m = GEQU_VAL.search(dump)
            check("ENTRY equate stays a GEQU",
                  m is not None and int(m.group(1), 16) == 0x123456,
                  m.group(0) if m else "no GEQU absval")
            check("cross-segment call is an INTERSEG",
                  "INTERSEG" in dump)
            segs = segment_code(a_o) or []
            caller = next((body for name, body in segs if name.lower() == "caller"), None)
            check("caller is jsl / rtl",
                  caller is not None and caller[:1] == b"\x22" and caller[-1:] == b"\x6b",
                  caller.hex() if caller else "missing")

        br = assemble(MOD_B, b_s, b_o)
        check("PROC object assembles", br.returncode == 0,
              ((br.stdout or "") + (br.stderr or "")).strip())
        if br.returncode == 0:
            bnames = {n.lower() for n in EXPORT_RE.findall(dump_text(b_o))}
            check("PROC name is the public GLOBAL", "localent" in bnames,
                  " ".join(sorted(bnames)))

        if ar.returncode == 0 and br.returncode == 0:
            lr = subprocess.run([LINK, a_o, b_o, "-o", linked],
                                capture_output=True, text=True)
            link_text = ((lr.stdout or "") + (lr.stderr or "")).strip()
            check("ENTRY object links with the PROC of the same name",
                  lr.returncode == 0, link_text)

        c_s, c_o = os.path.join(td, "c.s"), os.path.join(td, "c.omf")
        cr = assemble(MOD_LABEL, c_s, c_o)
        ctext = ((cr.stdout or "") + (cr.stderr or "")).strip()
        check("label-field ENTRY assembles", cr.returncode == 0, ctext)
        if cr.returncode == 0:
            check("label-field ENTRY is not external",
                  "external" not in ctext.lower(), ctext)
            cdump = dump_text(c_o)
            cnames = {n.lower() for n in EXPORT_RE.findall(cdump)}
            check("label-field ENTRY is not a GLOBAL", "altent" not in cnames,
                  " ".join(sorted(cnames)))
            check("label-field call is an INTERSEG", "INTERSEG" in cdump)

    if failures:
        print(f"FAIL: {len(failures)} check(s)")
        return 1
    print("PASS: ENTRY is file-visible and not a public GLOBAL")
    return 0


if __name__ == "__main__":
    sys.exit(main())
