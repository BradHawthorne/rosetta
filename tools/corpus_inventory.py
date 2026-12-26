#!/usr/bin/env python3
"""Create a deterministic, machine-readable inventory of validation corpora.

The inventory records facts only: paths, sizes, hashes, extensions, and a small
text/newline probe.  Interpretation and ownership policy belong in a checked-in
corpus descriptor, not in filename guesses made by this scanner.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
from typing import Iterable

SCHEMA = "rosetta-corpus-inventory-v1"


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def probe(path: Path) -> dict[str, object]:
    with path.open("rb") as stream:
        sample = stream.read(65536)
    nul = sample.count(b"\0")
    crlf = sample.count(b"\r\n")
    bare_cr = sample.count(b"\r") - crlf
    bare_lf = sample.count(b"\n") - crlf
    likely_text = bool(sample) and nul == 0
    return {
        "likely_text": likely_text,
        "sample_bytes": len(sample),
        "nul_bytes": nul,
        "newlines": {"crlf": crlf, "cr": bare_cr, "lf": bare_lf},
    }


def walk_files(root: Path) -> Iterable[Path]:
    yield from sorted((p for p in root.rglob("*") if p.is_file()),
                      key=lambda p: p.as_posix().casefold())


def parse_root(value: str) -> tuple[str, Path]:
    if "=" not in value:
        raise argparse.ArgumentTypeError("root must be LABEL=PATH")
    label, raw_path = value.split("=", 1)
    if not label.strip() or not raw_path.strip():
        raise argparse.ArgumentTypeError("root must contain a label and path")
    return label.strip(), Path(raw_path).expanduser().resolve()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", action="append", required=True, type=parse_root,
                        metavar="LABEL=PATH")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()

    roots = []
    entries = []
    missing = []
    for label, root in args.root:
        if not root.is_dir():
            missing.append({"label": label, "path": str(root)})
            continue
        count = 0
        total = 0
        for path in walk_files(root):
            stat = path.stat()
            count += 1
            total += stat.st_size
            entries.append({
                "corpus": label,
                "relative_path": path.relative_to(root).as_posix(),
                "extension": path.suffix.lower(),
                "size": stat.st_size,
                "sha256": sha256(path),
                "probe": probe(path),
            })
        roots.append({"label": label, "path": str(root), "files": count,
                      "bytes": total})

    document = {
        "schema": SCHEMA,
        "complete": not missing,
        "roots": roots,
        "missing_roots": missing,
        "files": entries,
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(document, indent=2, sort_keys=True) + "\n",
                           encoding="utf-8")
    print(json.dumps({
        "schema": SCHEMA,
        "output": str(args.output.resolve()),
        "complete": not missing,
        "corpora": len(roots),
        "files": len(entries),
        "missing": len(missing),
    }, sort_keys=True))
    return 0 if not missing else 2


if __name__ == "__main__":
    raise SystemExit(main())
