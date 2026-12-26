#!/usr/bin/env python3
"""An ORG'd segment's tempOrg PROC keeps relocation sites inside the segment.

Orchard 6.1 build census, defect H (program plan GSOS61-40).

GQuit.src places `load_app PROC tempOrg $1010` inside `SEG 'seg_e0'`, which
was opened with `proc org e0_obj_pstn` (`$E0D000`). The block is copied to
`$1010` and runs there. At default flags the assembler left the location
counter at `$1010` after ENDP, and a `DC.W` inside the block recorded its
patch site as `logical PC - segment ORG` (`$1019 - $E0D000` =
`$FF1F4019`). linkiigs then refused the object: 200 sites outside the
segment, 5 of them still outside when `ROSETTA_TEMPORG_REVERT=1`.

The moved block's own addresses stay the `$1010` values, with no
same-segment relocation. An inter-segment `DC.W` inside the block records
the physical byte (`save_pc + (pc - base) - ORG`), not `pc - base`. The
next PROC continues at the physical PC, and every patch site lies inside
the emitted segment. No best-effort link flag.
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

# seg_e0 shape: an absolute ORG, a tempOrg block, then another PROC.
SRC = """\
\tmachine m65816
\tlonga on
e0_obj_pstn\tequ $E0D000
\tseg 'other'
extproc\tproc
\trtl
\tendp
\tseg 'seg_e0'
org_dummy\tproc org e0_obj_pstn
\tendp
anchor\tproc
\trtl
\tendp
load_app\tproc temporg $1010
load_app_begin
\tdc.w plist
\trtl
plist\tdc.w load_app_begin
\tdc.w extproc
\tendp
after\tproc
\tlda anchor
\tdc.w after
\trtl
\tendp
\tend
"""

OFF_RE = re.compile(
    r"\$(?:E2|E3|F5|F6)\s+\w+\s+size=(\d+)\s+shift=-?\d+\s+off=\$([0-9A-Fa-f]+)"
)
GLOBAL_RE = re.compile(r"GLOBAL\s+sym=(\S+).*val=\$([0-9A-Fa-f]+)")
SEG_RE = re.compile(r'^  segment \d+ .* name="([^"]*)"')


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True)


def main():
    if not ASM or not DUMP or not LINK:
        print("skip: ASMIIGS_BIN, DUMPIIGS_BIN, LINKIIGS_BIN required")
        return 77
    td = tempfile.mkdtemp(prefix="orgproc_")
    src = os.path.join(td, "orgproc.s")
    obj = os.path.join(td, "orgproc.omf")
    linked = os.path.join(td, "orgproc.s16")
    with open(src, "w", newline="\n") as f:
        f.write(SRC)
    env = os.environ.copy()
    for key in ("ROSETTA_TEMPORG_REVERT", "ROSETTA_LINK_BEST_EFFORT",
                "ROSETTA_SEG_RESUME"):
        env.pop(key, None)
    asm = run([ASM, src, "-o", obj])
    if asm.returncode != 0:
        sys.stderr.write(asm.stderr or asm.stdout or "")
        print("assemble failed")
        return 1
    segs = segment_code(obj)
    body = None
    for name, data in segs or []:
        if name == "seg_e0":
            body = data
            break
    if body is None:
        print("missing seg_e0, have", [n for n, _ in (segs or [])])
        return 1
    # dc.w plist ($1013) / rtl / dc.w load_app_begin ($1010).
    baked = bytes([0x13, 0x10, 0x6B, 0x10, 0x10])
    if baked not in body:
        print("tempOrg block bytes", body.hex())
        return 1
    dump = run([DUMP, obj])
    if dump.returncode != 0:
        sys.stderr.write(dump.stderr or "")
        return 1
    text = dump.stdout or ""
    cur = None
    globals_ = {}
    sites = []
    for line in text.splitlines():
        m = SEG_RE.match(line)
        if m:
            cur = m.group(1)
            continue
        if cur != "seg_e0":
            continue
        m = GLOBAL_RE.search(line)
        if m:
            globals_[m.group(1).lower()] = int(m.group(2), 16)
        m = OFF_RE.search(line)
        if m:
            size = int(m.group(1))
            off = int(m.group(2), 16)
            sites.append((off, size))
            if off + size > len(body):
                print(f"patch site ${off:X} size {size} past segment length {len(body)}")
                return 1
    after = globals_.get("after")
    anchor = globals_.get("anchor")
    if after is None or anchor is None:
        print("globals", globals_)
        return 1
    # Physical continuation. The leaked tempOrg PC is $1010 or above.
    # anchor rtl, five baked bytes, then the inter-segment DC.W: after is $8.
    if anchor != 0 or after != 0x8:
        print(f"anchor ${anchor:X} after ${after:X} (tempOrg PC leaked)")
        return 1
    # Old cursor was pc - temporg_base ($5). The physical byte is $6.
    if (6, 2) not in sites:
        print("interseg DC.W sites", [(f"${o:X}", s) for o, s in sites])
        return 1
    link = subprocess.run([LINK, obj, "-o", linked], capture_output=True, text=True, env=env)
    err = (link.stderr or "") + (link.stdout or "")
    if link.returncode != 0 or "outside their segment" in err:
        print(err[-500:])
        print(f"link rc={link.returncode} sites={len(sites)}")
        return 1
    linked_segs = segment_code(linked)
    linked_body = None
    for name, data in linked_segs or []:
        if baked in data:
            linked_body = data
            break
    if linked_body is None:
        print("linked image lost the $1010 tempOrg block")
        for name, data in linked_segs or []:
            print(name, data.hex())
        return 1
    print(f"ok seg_e0 {len(body)} bytes, {len(sites)} sites, after=${after:X}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
