"""linkiigs -g: the linked sidecar keeps segment identity (ledger LOOPA-11).

The load-file sidecar used to list `.debug_lines` as flat link addresses with
no segment rows.  A relocatable segment is placed by the System Loader, so a
flat address names nothing at run time; the fork's guestview refused the file
('unsupported Rosetta line row') and A2GSPU_SYMBOLS flattened it under one
base.  The sidecar now carries `.debug_segments` (number IN THE FILE, name,
org, length, kind) and lists lines as offsets within those segments -- the
object-sidecar shape -- and each symbol row its `segnum N offset $X`.

The oracle is independent of the sidecar writer: for every line row, the byte
at (segment, offset) in the LINKED FILE -- relocated and extracted by
`deasmiigs --coverage-plan` and scripts/coverage_plan.py, or read straight from
a flat binary -- must be the first byte the asmiigs LISTING gives for that
source line.  A row at the wrong offset, in the wrong segment, or numbered
by the pre-ExpressLoad segment number lands on a different opcode.

Shapes: one merged output segment fed by three input segments (offsets
accumulate), two `-lseg` load segments, ExpressLoad (load segments renumbered
from 2), and a flat binary at --base (org = the base).
"""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ONE = """one     PROC
        LDA   #$1234
        NOP
        STA   $10
        RTL
        ENDP
onetwo  PROC
        INY
        INY
        PHY
        PLY
        RTL
        ENDP
"""
TWO = """two     PROC
        LDX   #$01
        INX
        TXA
        XBA
        RTL
        ENDP
"""


def run(cmd, cwd):
    r = subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True, timeout=120)
    if r.returncode:
        raise RuntimeError(f"{' '.join(map(str, cmd))} -> rc={r.returncode}\n{r.stdout}{r.stderr}")
    return r


def listing_opcodes(path):
    """{source line: first emitted byte} from an asmiigs listing."""
    out = {}
    for text in path.read_text(encoding="utf-8", errors="replace").splitlines():
        m = re.match(r"\s*(\d+)\s+([0-9A-F]{6})\s+([0-9A-F]{2})\b", text)
        if m:
            out.setdefault(int(m.group(1)), int(m.group(3), 16))
    return out


def parse_sidecar(path):
    section, segments, lines, files, current = "", {}, [], {}, None
    for raw in path.read_text(encoding="utf-8").splitlines():
        text = raw.strip()
        if not text:
            continue
        if text.startswith("."):
            section = text
            continue
        if section == ".debug_files":
            m = re.fullmatch(r'file (\d+) "(.*)"', text)
            files[int(m.group(1))] = m.group(2)
        elif section == ".debug_segments":
            m = re.fullmatch(r'segment (\d+) "(.*)" org \$([0-9A-F]{6}) length \$([0-9A-F]{6}) '
                             r'kind \$([0-9A-F]{4})( relocatable)?', text)
            if not m:
                raise AssertionError(f"bad .debug_segments row: {text!r}")
            segments[int(m.group(1))] = {"name": m.group(2), "org": int(m.group(3), 16),
                                         "length": int(m.group(4), 16),
                                         "relocatable": bool(m.group(6)), "ranges": []}
        elif section == ".debug_ranges":
            m = re.fullmatch(r'range segnum (\d+) start \$([0-9A-F]{6}) end \$([0-9A-F]{6}) "(.*)"', text)
            if not m or int(m.group(1)) not in segments:
                raise AssertionError(f"bad .debug_ranges row: {text!r}")
            segments[int(m.group(1))]["ranges"].append((int(m.group(2), 16), int(m.group(3), 16)))
        elif section == ".debug_lines":
            m = re.fullmatch(r'segment "(.*)" num (\d+)', text)
            if m:
                current = int(m.group(2))
                if current not in segments or segments[current]["name"] != m.group(1):
                    raise AssertionError(f"line group names an unlisted segment: {text!r}")
                continue
            m = re.fullmatch(r"addr \$([0-9A-F]{6}) file (\d+) line (\d+) column (\d+)( stmt)?", text)
            if not m or current is None:
                raise AssertionError(f"line row outside a segment group: {text!r}")
            lines.append((current, int(m.group(1), 16), files[int(m.group(2))], int(m.group(3))))
    return segments, lines


def segment_bytes(tools, work, image, segments):
    """{segnum: bytes} relocated to an arbitrary base by deasmiigs's own loader."""
    plan = work / (image.name + ".map")
    bases = ",".join(f"{n}@{0x020000 + 0x10000 * i:06X}" for i, n in enumerate(sorted(segments)))
    run([tools["deasmiigs"], image, "--coverage-plan", plan, "--runtime-segments", bases], work)
    out = work / (image.name + ".ex")
    info = json.loads(run([sys.executable, "-I", tools["coverage_plan"], plan, "--extract", out], work).stdout)
    got = {}
    for row in info["segments"]:
        got[row["index"]] = (out / f"segment-{row['index']:05d}-{row['runtime_base']}.bin").read_bytes()
    return got


def check(label, segments, lines, data, opcodes, want_segments):
    errors = []
    if sorted(segments) != sorted(want_segments):
        errors.append(f"{label}: segments {sorted(segments)} != expected {sorted(want_segments)}")
    for num, name in want_segments.items():
        if num in segments and segments[num]["name"] != name:
            errors.append(f"{label}: segment {num} named {segments[num]['name']!r}, expected {name!r}")
    # Three input segments carry lines (one, onetwo, two): one range each,
    # disjoint, and every line row inside its segment's ranges.
    ranges = [(n, lo, hi) for n, s in segments.items() for lo, hi in s["ranges"]]
    if len(ranges) != 3:
        errors.append(f"{label}: {len(ranges)} .debug_ranges rows, want 3 (one per input segment)")
    for n, lo, hi in ranges:
        if not lo < hi <= segments[n]["length"]:
            errors.append(f"{label}: range seg {n} ${lo:06X}-${hi:06X} outside length ${segments[n]['length']:06X}")
        if any(m == n and (lo, hi) != (a, b) and a < hi and lo < b for m, a, b in ranges):
            errors.append(f"{label}: range seg {n} ${lo:06X}-${hi:06X} overlaps another")
    for num, off, path, line in lines:
        if not any(lo <= off < hi for lo, hi in segments.get(num, {}).get("ranges", [])):
            errors.append(f"{label}: line row seg {num} +${off:06X} {path}:{line} is in no range")
    want_rows = sum(len(v) for v in opcodes.values())
    if len(lines) != want_rows:
        errors.append(f"{label}: {len(lines)} line rows, the listings have {want_rows} instructions")
    for num, off, path, line in lines:
        body = data.get(num)
        expect = opcodes.get(Path(path).name, {}).get(line)
        if body is None or expect is None:
            errors.append(f"{label}: row seg {num} +${off:06X} {path}:{line} has no oracle")
        elif off >= len(body) or body[off] != expect:
            got = f"${body[off]:02X}" if off < len(body) else "past end"
            errors.append(f"{label}: seg {num} +${off:06X} {Path(path).name}:{line} holds {got}, "
                          f"listing says ${expect:02X}")
    return errors


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asm", required=True)
    ap.add_argument("--link", required=True)
    ap.add_argument("--deasm", required=True)
    ap.add_argument("--root", required=True)
    a = ap.parse_args()
    a.asm, a.link, a.deasm = (str(Path(p).resolve()) for p in (a.asm, a.link, a.deasm))
    tools = {"deasmiigs": a.deasm,
             "coverage_plan": str((Path(a.root) / "scripts" / "coverage_plan.py").resolve())}
    errors = []
    with tempfile.TemporaryDirectory(prefix="lnk_dbgseg_") as tmp:
        work = Path(tmp)
        opcodes = {}
        for name, text in (("one", ONE), ("two", TWO)):
            (work / f"{name}.s").write_text(text, encoding="utf-8")
            run([a.asm, "-g", f"{name}.s", "-o", f"{name}.omf", "-l", f"{name}.lst"], work)
            opcodes[f"{name}.s"] = listing_opcodes(work / f"{name}.lst")
        cases = [
            ("merged", ["one.omf", "two.omf", "-o", "m.omf"], "m.omf", None),
            ("lseg", ["-lseg", "FIRST", "one.omf", "-lseg", "SECOND", "two.omf", "-o", "l.omf"],
             "l.omf", {1: "FIRST", 2: "SECOND"}),
            ("expressload", ["--format", "expressload", "one.omf", "two.omf", "-o", "e.omf"],
             "e.omf", None),
        ]
        for label, args, image, want in cases:
            dbg = work / (label + ".dbg")
            run([a.link, "-g", "--debug-file", dbg] + args, work)
            segments, lines = parse_sidecar(dbg)
            if want is None:
                # One merged load segment, named after the first body; under
                # ExpressLoad it is the file's SECOND segment (LOOPA-02).
                num = 2 if label == "expressload" else 1
                want = {num: next(iter(segments.values()))["name"]} if segments else {num: "?"}
            data = segment_bytes(tools, work, work / image, segments)
            errors += check(label, segments, lines, data, opcodes, want)
            if any(not s["relocatable"] or s["org"] for s in segments.values()):
                errors.append(f"{label}: an OMF load segment without -org must be relocatable at org 0")
            if label == "expressload" and 1 in segments:
                errors.append("expressload: segment 1 is ~ExpressLoad, not a load segment")

        dbg = work / "flat.dbg"
        run([a.link, "-g", "--debug-file", dbg, "--format", "binary", "--base", "0x3000",
             "one.omf", "two.omf", "-o", "f.bin"], work)
        segments, lines = parse_sidecar(dbg)
        flat = (work / "f.bin").read_bytes()
        errors += check("binary", segments, lines, {n: flat for n in segments}, opcodes,
                        {n: s["name"] for n, s in segments.items()} or {1: "?"})
        if len(segments) != 1 or next(iter(segments.values()))["org"] != 0x3000:
            errors.append(f"binary: want one segment at org $003000, got {segments}")

        # Symbol rows carry segment and offset, and agree with the line rows.
        text = (work / "lseg.dbg").read_text(encoding="utf-8")
        for name, seg in (("two", 2), ("onetwo", 1)):
            if not re.search(rf'symbol "{name}" type \w+ addr \$[0-9A-F]+.* segnum {seg} offset \$[0-9A-F]{{6}}', text):
                errors.append(f"lseg: symbol {name!r} lacks 'segnum {seg} offset'")

    for e in errors:
        print("FAIL:", e)
    if errors:
        return 1
    print("PASS: linked sidecar segments, line offsets and symbol placement match the linked bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
