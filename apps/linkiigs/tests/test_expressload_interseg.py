#!/usr/bin/env python3
"""ExpressLoad output must renumber every segment reference.  Ledger LOOPA-02.

`link_write_expressload` inserts `~ExpressLoad` as SEGNUM 1, so every load
segment's number goes up by one.  The RelocDict it wrote still carried the
pre-ExpressLoad numbers in each cINTERSEG/INTERSEG, so every intersegment
reference named the segment BEFORE its target.  Apple's ExpressLoad loader
resolves a reference through `get_seg_base`, which indexes the header entry
table at `segnum - 2` ("allow for ExpressLoad segment", GS.OS/Loader/
ExpressLoad.a), and the shipped System 6.0.1 files agree: MEDIACONTROL's
`main` (SEGNUM 2) references `~global` as seg=3, and FINDER's `~JumpTable`
entries name its dynamic segments 12..14 -- file numbers, not pre-ExpressLoad
ones.  On the GSSquared fork the stale file jumped into the wrong segment and
hit a BRK, while `linkiigs --verify` printed OMFCHECK PASS and the existing
`linkiigs_expressload` test passed, because neither ever resolved a reference.

The oracle here is independent of liblink and dumpiigs: this file walks the
OMF itself, resolves each intersegment reference by the target's SEGNUM header
field, models ExpressLoad's `get_seg_base` lookup through the index segment,
and then runs the program in the lib65816 simulator, which (like GS/OS
InitialLoad, Init.Load.a) skips the dynamic `~ExpressLoad` segment.

Cross-file names are EXPORT.  ENTRY is file-local (GSOS61-39) and does
not publish a symbol another object can import.

Cases:
  * s16 control: the same three-segment link without ExpressLoad.
  * `-E` and `--format tool`: every reference resolves to the right segment,
    by SEGNUM and through the ExpressLoad index, and the program computes the
    right values in the simulator.
  * a dynamic segment: the `~JumpTable` entry's SegNum is renumbered too.
  * `--verify` rejects a file whose references carry the stale numbers
    (built here by undoing the renumbering on a good file).
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HDR = ("        MACHINE 65816\n"
       "        LONGA   ON\n"
       "        LONGI   ON\n"
       "        CASE    ON\n")

MAIN = HDR + """
Main    PROC
        IMPORT  Helper
        IMPORT  Marker
        PHK
        PLB
        REP     #$30
        JSL     Helper            ; INTERSEG call into HELP
        STA     >$004000          ; expect $1234
        LDA     #Marker           ; low 16 bits of Marker (INTERSEG into DATA)
        STA     $00
        SEP     #$20
        LONGA   OFF
        LDA     #^Marker          ; bank of Marker (INTERSEG, shift -16)
        STA     $02
        REP     #$20
        LONGA   ON
        LDA     [$00]             ; read through the relocated long pointer
        STA     >$004004          ; expect $A55A
        LDA     #$4F4B            ; reached the end
        STA     >$004008
        STP
        ENDP
        END
"""

HELPER = HDR + """
HelpSeg PROC
        DS      300               ; Helper at offset $12C, not 0
        EXPORT  Helper
Helper  ANOP
        LDA     #$1234
        RTL
        ENDP
        END
"""

DATA = ("        MACHINE 65816\n"
        "        CASE    ON\n"
        "DataSeg PROC\n"
        "        DS      500\n"
        "        EXPORT  Marker\n"
        "Marker  DC.B    $5A,$A5\n"
        "        ENDP\n"
        "        END\n")

MAIN_DYN = HDR + """
Main    PROC
        IMPORT  Dyn
        JSL     Dyn               ; through the ~JumpTable
        RTL
        ENDP
        END
"""

DYN = HDR + """
DynSeg  PROC
        DS      40
        EXPORT  Dyn
Dyn     ANOP
        LDA     #$0007
        RTL
        ENDP
        END
"""

HELPER_OFF = 300
MARKER_OFF = 500
DYN_OFF = 40

failures: list[str] = []


def check(label: str, ok: bool, detail="") -> None:
    print(f"  {'PASS' if ok else 'FAIL'}  {label}" + (f"   {detail}" if detail else ""))
    if not ok:
        failures.append(label)


# --------------------------------------------------------------------------
# Independent OMF walk (no liblink, no dumpiigs).
# --------------------------------------------------------------------------
class Seg:
    def __init__(self, pos, segnum, kind, length, name, dispdata, bytecnt):
        self.pos, self.segnum, self.kind, self.length = pos, segnum, kind, length
        self.name, self.dispdata, self.bytecnt = name, dispdata, bytecnt
        self.data = bytearray()
        self.intersegs = []   # (record file offset, opcode, size, shift, off, file, seg, segoff)
        self.lconst_at = None


def walk(b: bytes) -> list[Seg]:
    segs, pos = [], 0
    while pos + 44 <= len(b):
        bytecnt = struct.unpack_from("<I", b, pos)[0]
        if bytecnt == 0:
            break
        length = struct.unpack_from("<I", b, pos + 8)[0]
        kind = struct.unpack_from("<H", b, pos + 20)[0]
        segnum = struct.unpack_from("<H", b, pos + 34)[0]
        dispname, dispdata = struct.unpack_from("<HH", b, pos + 40)
        nl = b[pos + dispname + 10]
        name = b[pos + dispname + 11:pos + dispname + 11 + nl].decode("latin-1")
        s = Seg(pos, segnum, kind, length, name, dispdata, bytecnt)
        q, end = pos + dispdata, pos + bytecnt
        while q < end:
            op = b[q]
            if op == 0x00:
                break
            if op == 0xF2:
                n = struct.unpack_from("<I", b, q + 1)[0]
                s.lconst_at = q + 5
                s.data += b[q + 5:q + 5 + n]
                q += 5 + n
            elif 0x01 <= op <= 0xDF:
                s.data += b[q + 1:q + 1 + op]
                q += 1 + op
            elif op == 0xF1:
                s.data += bytes(struct.unpack_from("<I", b, q + 1)[0])
                q += 5
            elif op == 0xF5:
                q += 7
            elif op == 0xE2:
                q += 11
            elif op == 0xF6:
                size, shift, off, sn, so = struct.unpack_from("<BbHBH", b, q + 1)
                s.intersegs.append((q, op, size, shift, off, 1, sn, so))
                q += 8
            elif op == 0xE3:
                size, shift, off, fn, sn, so = struct.unpack_from("<BbIHHI", b, q + 1)
                s.intersegs.append((q, op, size, shift, off, fn, sn, so))
                q += 15
            elif op == 0xF7:
                # LNK-36: a lone interseg site packs as a one-site SUPER.  Its
                # target segment and offset are in the image (3-byte subtypes
                # $02-$0D) or in the subtype ($0E-$19 2-byte, $1A-$25 shift -16).
                cnt = struct.unpack_from("<I", b, q + 1)[0]
                st, body = b[q + 5], b[q + 6:q + 5 + cnt]
                i, page = 0, 0
                while i < len(body):
                    c = body[i]
                    if c & 0x80:
                        page += c & 0x7F
                        i += 1
                        continue
                    for lo in body[i + 1:i + 2 + c]:
                        off = page * 256 + lo
                        so = struct.unpack_from("<H", s.data, off)[0]
                        if 0x02 <= st <= 0x0D:
                            s.intersegs.append((q, op, 3, 0, off, st - 1, s.data[off + 2], so))
                        elif 0x0E <= st <= 0x19:
                            s.intersegs.append((q, op, 2, 0, off, 1, st - 0x0D, so))
                        elif 0x1A <= st <= 0x25:
                            s.intersegs.append((q, op, 2, -16, off, 1, st - 0x19, so))
                    page += 1
                    i += 2 + c
                q += 5 + cnt
            else:
                raise ValueError(f"unexpected record ${op:02X} in segment {name}")
        segs.append(s)
        pos += bytecnt
    return segs


def by_segnum(segs, n):
    hits = [s for s in segs if s.segnum == n]
    return hits[0] if len(hits) == 1 else None


def el_index(b: bytes, segs):
    """(SegConversion, [header SEGNUM], [header SEGNAME]) from the ~ExpressLoad LCONST."""
    s = segs[0]
    q = s.lconst_at
    cnt = struct.unpack_from("<H", b, q + 4)[0]
    n = cnt + 1
    conv = [struct.unpack_from("<H", b, q + 6 + 8 * n + 2 * i)[0] for i in range(n)]
    hsegnum, hname = [], []
    for i in range(n):
        eoff = 6 + 8 * i
        h = q + eoff + struct.unpack_from("<H", b, q + eoff)[0]
        hsegnum.append(struct.unpack_from("<H", b, h + 38)[0])
        nl = b[h + 58]
        hname.append(b[h + 59:h + 59 + nl].decode("latin-1"))
    return conv, hsegnum, hname


def resolved_targets(segs, src="MAIN"):
    """[(size, shift, target name, target offset)] for every INTERSEG in `src`, by SEGNUM."""
    main = [s for s in segs if s.name == src][0]
    out = []
    for (_, _, size, shift, _off, _fn, sn, so) in main.intersegs:
        t = by_segnum(segs, sn)
        out.append((size, shift, t.name if t else f"<no SEGNUM {sn}>", so))
    return sorted(out)


EXPECTED = sorted([(3, 0, "HELP", HELPER_OFF), (2, 0, "DATA", MARKER_OFF),
                   (1, -16, "DATA", MARKER_OFF)])


def main() -> int:
    ap = argparse.ArgumentParser()
    for t in ("asmiigs", "linkiigs", "sim"):
        ap.add_argument(f"--{t}", required=True)
    args = ap.parse_args()
    for t in ("asmiigs", "linkiigs", "sim"):
        if not Path(getattr(args, t)).exists():
            print(f"FAIL: {t} not present: {getattr(args, t)}")
            return 1
        setattr(args, t, Path(getattr(args, t)).resolve())

    tmp = Path(tempfile.mkdtemp(prefix="loopa02_"))

    def run(exe, *a):
        return subprocess.run([str(exe), *map(str, a)], capture_output=True, text=True,
                              cwd=tmp, timeout=60)

    for name, src in (("main", MAIN), ("helper", HELPER), ("data", DATA),
                      ("main_dyn", MAIN_DYN), ("dyn", DYN)):
        (tmp / f"{name}.s").write_text(src)
        r = run(args.asmiigs, f"{name}.s", "-o", f"{name}.omf")
        if r.returncode != 0:
            print(f"FAIL: assembling {name}\n{r.stdout}{r.stderr}")
            return 1

    lsegs = ["-lseg", "MAIN", "main.omf", "-lseg", "HELP", "helper.omf",
             "-lseg", "DATA", "data.omf"]
    sim_asserts = ["4000:16=1234", "4004:16=A55A", "4008:16=4F4B"]

    print("control: the same link as s16 (no ExpressLoad)")
    r = run(args.linkiigs, "--load-file", "--format", "s16", *lsegs, "-o", "multi.s16")
    check("s16 link succeeds", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
    segs = walk((tmp / "multi.s16").read_bytes())
    got = resolved_targets(segs)
    check("s16 references resolve to HELP+$12C / DATA+$1F4", got == EXPECTED, got)
    r = run(args.sim, "multi.s16", "2000", *sim_asserts)
    check("s16 computes the right values in the simulator", r.returncode == 0,
          (r.stdout + r.stderr).strip().splitlines())

    for label, extra, out in (("-E (ExpressLoad)", ["-E"], "multi_el.s16"),
                              ("--format tool -T 1", ["--format", "tool", "-T", "1"],
                               "multi.tol")):
        print(f"\n{label}: every segment reference names the right segment")
        r = run(args.linkiigs, "--load-file", *extra, *lsegs, "-o", out)
        check("the link succeeds", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
        if r.returncode != 0:
            continue
        b = (tmp / out).read_bytes()
        segs = walk(b)
        check("segment 1 is ~ExpressLoad and SEGNUMs run 1..n",
              segs[0].name == "~ExpressLoad" and
              [s.segnum for s in segs] == list(range(1, len(segs) + 1)),
              [(s.segnum, s.name) for s in segs])
        conv, hsegnum, hname = el_index(b, segs)
        body = segs[1:]
        check("index headers carry each body segment's SEGNUM and name",
              hsegnum == [s.segnum for s in body] and hname == [s.name for s in body],
              list(zip(hsegnum, hname)))
        check("SegConversion maps original segment k to file segment k+1",
              conv == [s.segnum for s in body], conv)
        got = resolved_targets(segs)
        check("references resolve (by SEGNUM) to HELP+$12C / DATA+$1F4", got == EXPECTED, got)
        # ExpressLoad.a get_seg_base: HET entry index = segnum - 2.
        el_view = []
        for (_, _, size, shift, _o, _f, sn, so) in [s for s in segs if s.name == "MAIN"][0].intersegs:
            idx = sn - 2
            el_view.append((size, shift, hname[idx] if 0 <= idx < len(hname)
                            else f"<HET[{idx}]>", so))
        check("ExpressLoad get_seg_base (HET[segnum-2]) finds the same targets",
              sorted(el_view) == EXPECTED, sorted(el_view))
        v = run(args.linkiigs, "--verify", out)
        check("--verify accepts it", v.returncode == 0 and "OMFCHECK PASS" in v.stdout,
              (v.stdout + v.stderr).strip().splitlines())
        r = run(args.sim, out, "2000", *sim_asserts)
        check("it computes the right values in the simulator", r.returncode == 0,
              (r.stdout + r.stderr).strip().splitlines())

        if out == "multi_el.s16":
            # Negative control for --verify: undo the renumbering (every
            # reference names the segment one below its target) -- the exact
            # shape the pre-fix writer produced.
            bad = bytearray(b)
            for s in segs:
                for (q, op, *_rest) in s.intersegs:
                    if op == 0xF7:
                        continue   # a SUPER site's target is in the image; the singles suffice
                    if op == 0xF6:
                        bad[q + 5] -= 1
                    else:
                        struct.pack_into("<H", bad, q + 9,
                                         struct.unpack_from("<H", bad, q + 9)[0] - 1)
            (tmp / "stale_el.s16").write_bytes(bytes(bad))
            v = run(args.linkiigs, "--verify", "stale_el.s16")
            check("--verify REJECTS the stale-numbered file",
                  v.returncode != 0 and "OMFCHECK FAIL" in v.stdout,
                  (v.stdout + v.stderr).strip().splitlines()[:4])

    print("\n-E with a dynamic segment: the ~JumpTable entry is renumbered too")
    r = run(args.linkiigs, "--load-file", "-E", "-lseg", "MAIN", "main_dyn.omf",
            "-lseg:$8000", "DYN", "dyn.omf", "-o", "dyn_el.s16")
    check("the link succeeds", r.returncode == 0, (r.stdout + r.stderr).strip()[-200:])
    if r.returncode == 0:
        b = (tmp / "dyn_el.s16").read_bytes()
        segs = walk(b)
        names = [(s.segnum, s.name, f"${s.kind:04X}") for s in segs]
        jt = [s for s in segs if (s.kind & 0x1F) == 0x02]
        check("a ~JumpTable segment exists", len(jt) == 1, names)
        if jt:
            d = jt[0].data
            ent = []
            for o in range(8, len(d) - 4, 14):
                _uid, fn, sn, off = struct.unpack_from("<HHHI", d, o)
                if fn == 0:
                    break
                t = by_segnum(segs, sn)
                ent.append((t.name if t else f"<no SEGNUM {sn}>", off))
            check("the entry names DYN (by SEGNUM) at Dyn's offset",
                  ent == [("DYN", DYN_OFF)], {"entries": ent, "segments": names})
            got = resolved_targets(segs)
            check("MAIN's reference names the ~JumpTable segment",
                  len(got) == 1 and got[0][2] == jt[0].name, got)
        v = run(args.linkiigs, "--verify", "dyn_el.s16")
        check("--verify accepts it", v.returncode == 0 and "OMFCHECK PASS" in v.stdout,
              (v.stdout + v.stderr).strip().splitlines())
        if jt:
            # Negative control: a jump-table entry naming the segment below DYN.
            bad = bytearray(b)
            base = jt[0].lconst_at
            sn = struct.unpack_from("<H", bad, base + 8 + 4)[0]
            struct.pack_into("<H", bad, base + 8 + 4, sn - 1)
            (tmp / "stale_jt.s16").write_bytes(bytes(bad))
            v = run(args.linkiigs, "--verify", "stale_jt.s16")
            check("--verify REJECTS a stale ~JumpTable SegNum",
                  v.returncode != 0 and "OMFCHECK FAIL" in v.stdout,
                  (v.stdout + v.stderr).strip().splitlines()[:4])

    print()
    if failures:
        print(f"FAIL: expressload_interseg - {len(failures)} assertion(s): {failures}")
        print(f"artifacts: {tmp}")
        return 1
    print("PASS: expressload_interseg - ExpressLoad/tool references name the right segments")
    return 0


if __name__ == "__main__":
    sys.exit(main())
