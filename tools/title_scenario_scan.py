#!/usr/bin/env python3
"""
Scenario data scanner for archaeology titles.

Finds candidate text-like or table-like data files and exports readable
excerpts to analysis/scenario/.
"""

from __future__ import annotations

from pathlib import Path
from typing import Dict, List, Tuple


def _read_bytes(path: Path) -> bytes:
    try:
        return path.read_bytes()
    except OSError:
        return b""


def _printable_ratio(data: bytes) -> float:
    if not data:
        return 0.0
    printable = 0
    total = 0
    for b in data:
        total += 1
        c = b & 0x7F
        if c in (10, 13) or 32 <= c < 127:
            printable += 1
    return printable / total if total else 0.0


def _extract_highbit_text(data: bytes, limit_lines: int = 200) -> str:
    lines: List[str] = []
    cur: List[str] = []
    for b in data:
        if b == 0xFF:
            lines.append("".join(cur))
            cur = []
            if len(lines) >= limit_lines:
                break
            continue
        if b == 0x00:
            if cur:
                lines.append("".join(cur))
                cur = []
            if len(lines) >= limit_lines:
                break
            continue
        c = chr(b & 0x7F)
        if c == "\r":
            c = "\n"
        cur.append(c)
    if cur and len(lines) < limit_lines:
        lines.append("".join(cur))
    return "\n".join(lines)


def scan_extracted(title_dir: Path) -> List[Dict[str, object]]:
    extracted = title_dir / "extracted"
    results: List[Dict[str, object]] = []
    if not extracted.exists():
        return results

    for path in sorted(p for p in extracted.rglob("*") if p.is_file()):
        if path.name.endswith(".dproj"):
            continue
        data = _read_bytes(path)
        if not data:
            continue
        ratio = _printable_ratio(data)
        ff_count = data.count(0xFF)
        zero_count = data.count(0x00)
        results.append(
            {
                "path": str(path.relative_to(title_dir)),
                "size": len(data),
                "printable_ratio": ratio,
                "ff_count": ff_count,
                "zero_count": zero_count,
            }
        )
    return results


def write_candidates(title_dir: Path, results: List[Dict[str, object]]) -> Path:
    analysis_dir = title_dir / "analysis" / "scenario"
    analysis_dir.mkdir(parents=True, exist_ok=True)

    # Rank by printable ratio and FF count
    ranked = sorted(
        results,
        key=lambda r: (r["printable_ratio"], r["ff_count"], -r["size"]),
        reverse=True,
    )

    lines = ["# Scenario Data Candidates", ""]
    lines.append("| File | Size | Printable Ratio | 0xFF | 0x00 |")
    lines.append("|------|------|------------------|------|------|")
    for r in ranked[:200]:
        lines.append(
            f"| {r['path']} | {r['size']} | {r['printable_ratio']:.2f} | "
            f"{r['ff_count']} | {r['zero_count']} |"
        )
    report_path = analysis_dir / "candidates.md"
    report_path.write_text("\n".join(lines), encoding="utf-8", errors="replace")

    # Export text for high-likelihood candidates
    for r in ranked[:50]:
        if r["printable_ratio"] < 0.25 and r["ff_count"] == 0:
            continue
        src = title_dir / r["path"]
        data = _read_bytes(src)
        text = _extract_highbit_text(data)
        if not text.strip():
            continue
        out_name = src.name.replace("#", "_") + ".txt"
        (analysis_dir / out_name).write_text(text, encoding="utf-8", errors="replace")

    return report_path


def run_scenario_scan(title_dir: Path) -> int:
    title_dir = Path(title_dir)
    results = scan_extracted(title_dir)
    write_candidates(title_dir, results)
    return 0


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser()
    parser.add_argument("title_dir", help="Path to archaeology title directory")
    args = parser.parse_args()
    raise SystemExit(run_scenario_scan(Path(args.title_dir)))
