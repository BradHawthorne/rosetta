#!/usr/bin/env python3
"""
Ultima IV script text codec.

Assumptions:
- High-bit ASCII text.
- 0x8D is line break.
- 0x00 terminates a record.
- Other control bytes are preserved as <XX> tokens.
"""

from __future__ import annotations

import re
from pathlib import Path
from typing import Iterable, List


TOKEN_RE = re.compile(r"<([0-9A-Fa-f]{2})>")


def decode_bytes(data: bytes) -> List[List[str]]:
    records: List[List[str]] = []
    cur_line: List[str] = []
    cur_rec: List[str] = []

    def flush_line() -> None:
        nonlocal cur_line, cur_rec
        if cur_line:
            cur_rec.append("".join(cur_line))
            cur_line = []
        elif not cur_rec:
            cur_rec.append("")

    for b in data:
        if b == 0x00:
            flush_line()
            if cur_rec:
                records.append(cur_rec)
            cur_rec = []
            continue
        if b == 0x8D:
            flush_line()
            continue

        ch = chr(b & 0x7F)
        if ord(ch) < 0x20:
            cur_line.append(f"<{b:02X}>")
        else:
            cur_line.append(ch)

    flush_line()
    if cur_rec:
        records.append(cur_rec)
    return records


def encode_lines(lines: Iterable[str]) -> bytes:
    out = bytearray()
    first = True
    for line in lines:
        if not first:
            out.append(0x8D)
        first = False
        idx = 0
        while idx < len(line):
            m = TOKEN_RE.search(line, idx)
            if not m:
                for ch in line[idx:]:
                    out.append((ord(ch) & 0x7F) | 0x80)
                break
            # emit text before token
            for ch in line[idx:m.start()]:
                out.append((ord(ch) & 0x7F) | 0x80)
            token = int(m.group(1), 16)
            out.append(token)
            idx = m.end()
    return bytes(out)


def extract_file(in_path: Path, out_path: Path) -> None:
    data = in_path.read_bytes()
    records = decode_bytes(data)
    lines: List[str] = []
    for idx, rec in enumerate(records):
        lines.append(f"# Record {idx}")
        lines.extend(rec)
        lines.append("---")
    if lines and lines[-1] == "---":
        lines.pop()
    out_path.write_text("\n".join(lines) + "\n", encoding="utf-8", errors="replace")


def build_file(in_path: Path, out_path: Path) -> None:
    text = in_path.read_text(encoding="utf-8", errors="replace")
    blocks = [b.strip() for b in text.split("\n---\n")]
    out = bytearray()
    for block in blocks:
        if not block:
            continue
        lines = []
        for line in block.splitlines():
            if line.strip().startswith("#"):
                continue
            lines.append(line.rstrip("\n"))
        out.extend(encode_lines(lines))
        out.append(0x00)
    out_path.write_bytes(bytes(out))


def printable_ratio(data: bytes) -> float:
    if not data:
        return 0.0
    printable = 0
    for b in data:
        c = b & 0x7F
        if c in (10, 13) or 32 <= c < 127:
            printable += 1
    return printable / len(data)


def select_candidates(extracted_dir: Path, allow_prefixes: List[str] | None = None,
                      threshold: float = 0.6, max_size: int = 20000) -> List[Path]:
    out: List[Path] = []
    for path in sorted(p for p in extracted_dir.iterdir() if p.is_file()):
        if path.name.endswith(".dproj"):
            continue
        if allow_prefixes:
            if not any(path.name.upper().startswith(p) for p in allow_prefixes):
                continue
        data = path.read_bytes()
        if len(data) > max_size:
            continue
        if printable_ratio(data) >= threshold:
            out.append(path)
    return out
