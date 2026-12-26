#!/usr/bin/env python3
"""lineprofile.py -- attribute a per-PC machine profile to source lines.

Ledger LOOPX-19.  The emulator and the simulator both observe the program by
PC; an agent changes it by source line.  This joins the two:

  python -I tools/lineprofile.py --profile counts.json --debug linked.dbg \\
      --place 1@002000 [--compiler-assembly prog.s ...] [-o lines.json]

--profile   a2profile-v1: `sim_runner --profile=` or the fork's
            `cov counts write` (both write it; extra per-row counters such as
            sim_runner's reads/writes/io/slow/shadow/m8/x8/toolcalls are summed
            the same way as instructions and cycles).
--debug     a linked `linkiigs -g` sidecar: `.debug_segments`, `.debug_ranges`,
            segment-relative `.debug_lines` and `.debug_symbols` (LOOPA-11).
--place     N@HEX, the runtime base of file segment N.  Required for every
            relocatable segment that carries lines; a fixed-ORG segment
            defaults to its ORG.  The System Loader picks relocatable bases,
            so they are inputs, never guesses.
--compiler-assembly  a cciigs/pciigs .s with `;@rosetta-source-v1` markers;
            its assembly lines are re-attributed to the marked C/Pascal line
            (the marker covers the lines below it until the next marker, and
            `line=0 filehex=-` ends coverage), as the fork's guestview does.

Every profile row lands in exactly one bucket:
  lines     the PC is a line-row start inside a `.debug_ranges` range;
  unlined   the PC is in a placed segment but outside every range (runtime or
            library code built without -g), rolled up by the nearest symbol;
  unplaced  the PC is in no placed segment (ROM, tools, another program).
The buckets must add up to the profile's totals for every counter, or the
join refuses.  It also refuses, unless explicitly allowed:
  interior  a PC inside a range that is not a line-row start.  For compiled
            code every instruction is its own row, so this means a wrong base
            or a decode that does not match the image -- a shifted placement
            lands here (--allow-interior for macro-expanded assembly, where one
            source line emits several instructions);
  unplaced  any unplaced PC (--allow-unplaced when tool or ROM code is
            expected in the profile).
An allowance is recorded in the output, never silent.

Output: rosetta-line-profile-v1 JSON (stdout or -o), lines sorted by cycles.
Exit: 0 joined; 1 refused; 2 usage or unreadable input.
"""
import argparse
import bisect
import hashlib
import json
import os
from pathlib import Path
import re
import sys

BASE_KEYS = ("instructions", "cycles")


class JoinError(Exception):
    pass


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def read_profile(path):
    doc = json.loads(Path(path).read_text(encoding="utf-8"))
    if doc.get("schema") != "a2profile-v1" or doc.get("model") != "instruction-cycles":
        raise JoinError(f"{path}: not an a2profile-v1 instruction-cycles profile")
    rows = doc.get("pcs")
    if not isinstance(rows, list):
        raise JoinError(f"{path}: no pcs list")
    seen = set()
    for row in rows:
        pc = row.get("pc")
        if type(pc) is not int or not 0 <= pc <= 0xFFFFFF or pc in seen:
            raise JoinError(f"{path}: invalid or duplicate PC {pc!r}")
        if type(row.get("instructions")) is not int or row["instructions"] < 1:
            raise JoinError(f"{path}: PC ${pc:06X} has no instruction count")
        seen.add(pc)
    for key, total in (("instructions", "total_instructions"), ("cycles", "total_cycles")):
        if doc.get(total) != sum(r.get(key, 0) for r in rows):
            raise JoinError(f"{path}: {total} does not equal the sum of its rows")
    return doc


def counters(row):
    """The additive integer fields of a profile row, plus its tool histogram."""
    out = {k: v for k, v in row.items() if k != "pc" and type(v) is int}
    return out, dict(row.get("tools") or {})


def add_into(acc, row):
    vals, tools = counters(row)
    for k, v in vals.items():
        acc[k] = acc.get(k, 0) + v
    if tools:
        t = acc.setdefault("tools", {})
        for k, v in tools.items():
            t[k] = t.get(k, 0) + v
    acc["pcs"] = acc.get("pcs", 0) + 1


def read_debug(path):
    files, segments, lines, symbols = {}, {}, {}, []
    section, current = "", None
    for raw in Path(path).read_text(encoding="utf-8").splitlines():
        text = raw.strip()
        if not text:
            continue
        if text.startswith("."):
            section = text
            continue
        if section == ".debug_files":
            m = re.fullmatch(r'file (\d+) "(.*)"', text)
            if m:
                files[int(m.group(1))] = m.group(2)
        elif section == ".debug_segments":
            m = re.fullmatch(r'segment (\d+) "(.*)" org \$([0-9A-Fa-f]+) length \$([0-9A-Fa-f]+) '
                             r'kind \$([0-9A-Fa-f]+)( relocatable)?', text)
            if not m:
                raise JoinError(f"{path}: unsupported .debug_segments row {text!r}")
            segments[int(m.group(1))] = {"name": m.group(2), "org": int(m.group(3), 16),
                                         "length": int(m.group(4), 16),
                                         "relocatable": bool(m.group(6)), "ranges": []}
        elif section == ".debug_ranges":
            m = re.fullmatch(r'range segnum (\d+) start \$([0-9A-Fa-f]+) end \$([0-9A-Fa-f]+) "(.*)"', text)
            if not m or int(m.group(1)) not in segments:
                raise JoinError(f"{path}: unsupported .debug_ranges row {text!r}")
            segments[int(m.group(1))]["ranges"].append((int(m.group(2), 16), int(m.group(3), 16), m.group(4)))
        elif section == ".debug_lines":
            m = re.fullmatch(r'segment "(.*)" num (\d+)', text)
            if m:
                current = int(m.group(2))
                if current not in segments:
                    raise JoinError(f"{path}: line group for unlisted segment {current}")
                continue
            m = re.match(r"addr \$([0-9A-Fa-f]+) file (\d+) line (\d+)", text)
            if not m or current is None:
                raise JoinError(f"{path}: line row outside a segment group: {text!r}")
            off, f, ln = int(m.group(1), 16), int(m.group(2)), int(m.group(3))
            if f not in files:
                raise JoinError(f"{path}: line row names unknown file {f}")
            # Several rows may share an offset (a label line and its
            # instruction); the last one written is the instruction's.
            lines.setdefault(current, {})[off] = (files[f], ln)
        elif section == ".debug_symbols":
            m = re.match(r'symbol "(.*?)" type (\w+) addr \$[0-9A-Fa-f]+.*?segnum (\d+) offset \$([0-9A-Fa-f]+)', text)
            if m and m.group(2) not in ("LOCAL", "EQU", "SET", "PRIVATE"):
                symbols.append((int(m.group(3)), int(m.group(4), 16), m.group(1)))
    if not segments:
        raise JoinError(f"{path}: no .debug_segments section (a pre-LOOPA-11 sidecar, or an object sidecar)")
    return files, segments, lines, symbols


def read_markers(paths):
    """{resolved asm path: [(asm line, (file, line) | None), ...]} and provenance."""
    docs, prov = {}, []
    for p in paths:
        raw = Path(p).read_bytes()
        entries = []
        for i, text in enumerate(raw.decode("utf-8").splitlines(), 1):
            text = text.strip()
            if not text.startswith(";@rosetta-source-"):
                continue
            m = re.fullmatch(r";@rosetta-source-v1 line=(\d+) filehex=([0-9a-f]+|-)", text)
            if not m:
                raise JoinError(f"{p}:{i}: unsupported source marker {text!r}")
            ln, enc = int(m.group(1)), m.group(2)
            entries.append((i, None if ln == 0 or enc == "-" else (bytes.fromhex(enc).decode("utf-8"), ln)))
        if not entries:
            raise JoinError(f"{p}: no ;@rosetta-source-v1 markers (compiled without -g?)")
        key = os.path.normcase(str(Path(p).resolve()))
        if key in docs:
            raise JoinError(f"{p}: supplied twice")
        docs[key] = entries
        prov.append({"path": str(p), "sha256": hashlib.sha256(raw).hexdigest()})
    return docs, prov


def build_resolver(docs):
    """asm (file, line) -> source (file, line, asm_origin)."""
    by_base = {}
    for key in docs:
        by_base.setdefault(os.path.basename(key), []).append(key)

    def find(asm_path):
        key = os.path.normcase(str(Path(asm_path).resolve()))
        if key in docs:
            return key
        cands = by_base.get(os.path.normcase(os.path.basename(asm_path)), [])
        if len(cands) > 1:
            raise JoinError(f"assembly {asm_path!r} matches {len(cands)} supplied files by name; "
                            "pass the exact path the sidecar records")
        return cands[0] if cands else None

    cache = {}

    def resolve(asm_path, asm_line):
        if asm_path not in cache:
            cache[asm_path] = find(asm_path)
        key = cache[asm_path]
        if key is None:
            return asm_path, asm_line, None
        entries = docs[key]
        i = bisect.bisect_right([e[0] for e in entries], asm_line) - 1
        loc = entries[i][1] if i >= 0 else None
        if loc is None:
            return asm_path, asm_line, None
        return loc[0], loc[1], f"{asm_path}:{asm_line}"

    return resolve


def join(profile, debug, places, assemblies, allow_interior=False, allow_unplaced=False):
    files, segments, lines, symbols = debug
    docs, prov = read_markers(assemblies)
    resolve = build_resolver(docs)

    bases = {}
    for num, seg in segments.items():
        if num in places:
            bases[num] = places[num]
        elif not seg["relocatable"]:
            bases[num] = seg["org"]
        elif seg["ranges"]:
            raise JoinError(f"segment {num} ({seg['name']}) is relocatable and carries lines; "
                            f"state its runtime base with --place {num}@HEX")
    for num in places:
        if num not in segments:
            raise JoinError(f"--place names segment {num}, which the sidecar does not list")
    spans = sorted((b, b + segments[n]["length"], n) for n, b in bases.items())
    for (a0, a1, n0), (b0, b1, n1) in zip(spans, spans[1:]):
        if b0 < a1:
            raise JoinError(f"placements of segments {n0} and {n1} overlap")
    starts = [s[0] for s in spans]
    sym_by_seg = {}
    for seg, off, name in sorted(symbols):
        sym_by_seg.setdefault(seg, []).append((off, name))
    line_starts = {n: sorted(rows) for n, rows in lines.items()}

    totals, buckets = {}, {"lines": {}, "unlined": {}, "unplaced": {}}
    per_line, per_func, unlined, unplaced, interior = {}, {}, {}, [], []
    for row in profile["pcs"]:
        pc = row["pc"]
        add_into(totals, row)
        i = bisect.bisect_right(starts, pc) - 1
        if i < 0 or pc >= spans[i][1]:
            add_into(buckets["unplaced"], row)
            unplaced.append(pc)
            continue
        base, _end, num = spans[i]
        off = pc - base
        syms = sym_by_seg.get(num, [])
        k = bisect.bisect_right([s[0] for s in syms], off) - 1
        func = f"{syms[k][1]}" if k >= 0 else f"<segment {num}>"
        add_into(per_func.setdefault(func, {"segnum": num}), row)
        rng = next((r for r in segments[num]["ranges"] if r[0] <= off < r[1]), None)
        if rng is None:
            add_into(buckets["unlined"], row)
            add_into(unlined.setdefault(func, {"segnum": num}), row)
            continue
        loc = lines.get(num, {}).get(off)
        if loc is None:
            starts_n = line_starts.get(num, [])
            j = bisect.bisect_right(starts_n, off) - 1
            interior.append({"pc": pc, "segnum": num, "offset": off,
                             "after_row": starts_n[j] if j >= 0 else None})
            if not allow_interior:
                continue
            loc = lines[num][starts_n[j]] if j >= 0 else ("<before first row>", 0)
        add_into(buckets["lines"], row)
        src_file, src_line, origin = resolve(*loc)
        entry = per_line.setdefault((src_file, src_line), {"file": src_file, "line": src_line, "asm": set()})
        if origin:
            entry["asm"].add(origin)
        add_into(entry, row)

    problems = []
    if interior and not allow_interior:
        problems.append(f"{len(interior)} PC(s) fall inside a line range but on no line-row start "
                        f"(first ${interior[0]['pc']:06X}, segment {interior[0]['segnum']} "
                        f"+${interior[0]['offset']:06X}): wrong --place, or the image is not "
                        "the one the sidecar describes")
    if unplaced and not allow_unplaced:
        problems.append(f"{len(unplaced)} PC(s) are in no placed segment (first ${unplaced[0]:06X}); "
                        "pass --place for every segment, or --allow-unplaced if tool/ROM code is expected")
    keys = set(totals) - {"tools"}
    accounted = {k: sum(b.get(k, 0) for b in buckets.values()) for k in keys}
    if not (interior and not allow_interior):
        for k in sorted(keys):
            if accounted[k] != totals[k]:
                problems.append(f"conservation: {k} buckets sum to {accounted[k]}, profile has {totals[k]}")
    if problems:
        raise JoinError("; ".join(problems))

    def finish(d):
        d = dict(d)
        if "asm" in d:
            d["asm"] = sorted(d["asm"])
        return d

    out_lines = sorted((finish(v) for v in per_line.values()),
                       key=lambda d: (-d.get("cycles", 0), d["file"], d["line"]))
    return {
        "schema": "rosetta-line-profile-v1",
        "producer": profile.get("producer", "unstated"),
        "cycle_model": profile.get("cycle_model", "unstated"),
        "access_model": profile.get("access_model", "unstated"),
        "placement": {str(n): f"{b:06X}" for n, b in sorted(bases.items())},
        "compiler_assemblies": prov,
        "allowed": {"interior": allow_interior, "unplaced": allow_unplaced},
        "totals": totals,
        "buckets": buckets,
        "lines": out_lines,
        "functions": sorted(({"name": k, **v} for k, v in per_func.items()),
                            key=lambda d: -d.get("cycles", 0)),
        "unlined": sorted(({"name": k, **v} for k, v in unlined.items()),
                          key=lambda d: -d.get("cycles", 0)),
        "unplaced_pcs": [f"{pc:06X}" for pc in unplaced],
        "interior_pcs": interior,
    }


def parse_place(text):
    m = re.fullmatch(r"(\d+)@\$?([0-9A-Fa-f]{1,6})", text)
    if not m:
        raise argparse.ArgumentTypeError(f"--place wants N@HEX, got {text!r}")
    return int(m.group(1)), int(m.group(2), 16)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--profile", required=True)
    ap.add_argument("--debug", required=True)
    ap.add_argument("--place", action="append", type=parse_place, default=[])
    ap.add_argument("--compiler-assembly", action="append", default=[])
    ap.add_argument("--allow-interior", action="store_true")
    ap.add_argument("--allow-unplaced", action="store_true")
    ap.add_argument("-o", "--output")
    a = ap.parse_args(argv)
    places = {}
    for n, b in a.place:
        if n in places:
            ap.error(f"--place {n} given twice")
        places[n] = b
    try:
        result = join(read_profile(a.profile), read_debug(a.debug), places, a.compiler_assembly,
                      a.allow_interior, a.allow_unplaced)
    except JoinError as e:
        print(f"lineprofile: REFUSED: {e}", file=sys.stderr)
        return 1
    except (OSError, ValueError) as e:
        print(f"lineprofile: {e}", file=sys.stderr)
        return 2
    result["inputs"] = {"profile_sha256": sha256(a.profile), "debug_sha256": sha256(a.debug)}
    text = json.dumps(result, indent=1, sort_keys=False)
    if a.output:
        Path(a.output).write_text(text + "\n", encoding="utf-8")
    else:
        print(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
