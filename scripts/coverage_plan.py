#!/usr/bin/env python3
"""Inspect A2MAP1/A2COV2 provenance and extract relocated segment payloads.

  deasmiigs program.omf --coverage-plan program.map --runtime-segments 1@028000,2@05A000
  python scripts/coverage_plan.py program.map --extract loaded

The JSON response gives source SHA-256, each independent runtime base, and
CTRL load commands. After loading, use `cov map program.map`, execute, and
`cov write run.cov`. Rebind for each overlay; artifacts never silently union
different sources/generations. Inspect run.cov with the same script.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct


def inspect(path, extract=None):
    path = Path(path)
    if path.stat().st_size > 40 * 1024 * 1024:
        raise ValueError("artifact exceeds format size limit")
    blob = path.read_bytes()
    result = {"schema": "rosetta-coverage-inspect-v1", "path": str(path.resolve())}
    bound = blob[:8] == b"A2COV2\0\0"
    if bound:
        if len(blob) < 40:
            raise ValueError("truncated A2COV2")
        length, reserved, run, generation = struct.unpack_from("<IIQQ", blob, 8)
        h = 1469598103934665603
        for byte in blob[:-8]:
            h = ((h ^ byte) * 1099511628211) & 0xffffffffffffffff
        if h != struct.unpack_from("<Q", blob, len(blob) - 8)[0]:
            raise ValueError("artifact checksum mismatch")
        if reserved or not run or not generation or length > len(blob) - 40:
            raise ValueError("invalid A2COV2 header")
        plan, payload = blob[32:32 + length], blob[32 + length:-8]
        result.update(format="A2COV2", run_id=run, generation=generation)
    else:
        plan, payload = blob, b""
        result["format"] = "A2MAP1"
    if len(plan) < 56 or plan[:8] != b"A2MAP1\0\0":
        raise ValueError("not an A2MAP1 coverage plan")
    count, form, source_size = struct.unpack_from("<IIQ", plan, 8)
    if not 0 < count <= 65536 or form not in (1, 2):
        raise ValueError("invalid map count or source format")
    result.update(source_sha256=plan[24:56].hex(), source_bytes=source_size,
                  source_format="binary" if form == 1 else "OMF", segments=[])
    p, q = 56, 0
    records = []
    for _ in range(count):
        if p + 12 > len(plan):
            raise ValueError("truncated segment descriptor")
        index, base, size = struct.unpack_from("<III", plan, p)
        p += 12
        if not size or base + size > 0x1000000 or size > len(plan) - p:
            raise ValueError("invalid segment range")
        data = plan[p:p + size];p += size
        row = {"index": index, "runtime_base": f"{base:06X}", "bytes": size,
               "loaded_sha256": hashlib.sha256(data).hexdigest()}
        if bound:
            n = (size + 7) // 8
            if q + n + size > len(payload):
                raise ValueError("truncated coverage payload")
            row["proven_bytes"] = sum(b.bit_count() for b in payload[q:q + n])
            row["instruction_starts"] = sum(bool(b) for b in payload[q + n:q + n + size])
            q += n + size
        records.append((index, base, size, data, row))
        result["segments"].append(row)
    if p != len(plan) or q != len(payload):
        raise ValueError("trailing plan or coverage bytes")
    if len({r[0] for r in records}) != count:
        raise ValueError("duplicate segment map")
    ordered = sorted(records, key=lambda r: r[1])
    if any(a[1] + a[2] > b[1] for a, b in zip(ordered, ordered[1:])):
        raise ValueError("overlapping runtime maps")
    if extract:
        target = Path(extract).resolve()
        target.mkdir(parents=True, exist_ok=True)
        for index, base, _, data, row in records:
            dest = target / f"segment-{index:05d}-{base:06X}.bin"
            dest.write_bytes(data)
            row.update(payload=str(dest), load_command=f"load {base:06X} {dest.as_posix()}")
    return result


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("artifact", type=Path)
    ap.add_argument("--extract", type=Path)
    args = ap.parse_args()
    try:
        result = inspect(args.artifact, args.extract)
    except (OSError, ValueError, struct.error) as error:
        ap.exit(1, f"coverage plan: {error}\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
