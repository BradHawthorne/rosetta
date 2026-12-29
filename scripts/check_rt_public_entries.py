#!/usr/bin/env python3
"""Fail if a public runtime helper is a secondary ENTRY inside another segment.

Packagers and some linkers resolve whole START/ENDP segments by the segment
name.  A helper exported only as ENTRY inside another segment is invisible to
them (GS/NUX tools/mkgsflt.py: "no runtime helper ~LBYTE32").
"""
import pathlib, re, sys

root = pathlib.Path(__file__).resolve().parents[1]
rt = root / "stdlib" / "runtime"
bad = []
for path in sorted(rt.glob("*.s")):
    seg = None
    for n, line in enumerate(path.read_text(errors="replace").splitlines(), 1):
        code = line.split(";", 1)[0]
        m = re.match(r"^(\S+)\s+START\b", code)
        if m:
            seg = m.group(1)
            continue
        if re.match(r"^\s+ENDP\b", code) or re.match(r"^\s+END\b", code):
            seg = None
            continue
        m = re.match(r"^\s+ENTRY\s+(~\S+)", code)
        if m and seg is not None:
            bad.append("%s:%d: public helper %s is a secondary ENTRY in segment %s"
                       % (path.relative_to(root), n, m.group(1), seg))

if bad:
    print("FAIL: secondary ENTRY helpers")
    print("\n".join(bad))
    sys.exit(1)
print("PASS: every public runtime helper is its own segment")
