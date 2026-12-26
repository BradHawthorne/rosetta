#!/usr/bin/env python3
"""
Build a disk utility method matrix by scanning disassembly text.

Outputs:
  docs/DISK_METHODS_MATRIX.md
  docs/DISK_METHODS_GAPS.md
  docs/DISK_METHODS_MATRIX.json
"""

from __future__ import annotations

import json
import re
from dataclasses import dataclass, asdict
from datetime import datetime
from pathlib import Path
from typing import Dict, List, Set


ROOT = Path(__file__).resolve().parents[1]
DISK_DIR = ROOT / "archaeology" / "utility" / "disk"
OUTPUT_MATRIX = ROOT / "docs" / "DISK_METHODS_MATRIX.md"
OUTPUT_GAPS = ROOT / "docs" / "DISK_METHODS_GAPS.md"
OUTPUT_JSON = ROOT / "docs" / "DISK_METHODS_MATRIX.json"
REFERENCE_DIRS = [
    ROOT / "docs" / "api" / "gsos" / "P8",
    ROOT / "docs" / "archive",
    ROOT / "docs" / "api" / "gsos" / "Boot",
]


@dataclass
class ScanResult:
    title: str
    files: int
    source: str
    c0xx: int
    disk2_io: int
    rwts: int
    nibble: int
    gcr: int
    interleave: int
    half_track: int
    six_and_two: int
    five_and_three: int
    dos33: int
    dos32: int
    prodos: int
    smartport: int
    copy_prot: int
    format: int
    woz: int
    nib_image: int
    img2: int
    notes: str


PATTERNS: Dict[str, re.Pattern[str]] = {
    "rwts": re.compile(r"\brwts\b", re.IGNORECASE),
    "nibble": re.compile(
        r"\bnib(?:ble|bil|)\b|nibblize|prenib|denib|bit\s*copy|bit\s*stream|d5\s*aa\s*(96|ad)",
        re.IGNORECASE,
    ),
    "gcr": re.compile(
        r"\bgcr\b|self[\s-]?sync|sync\s+field|address\s+field|data\s+field|6[-&]?\s*and\s*2|5[-&]?\s*and\s*3",
        re.IGNORECASE,
    ),
    "interleave": re.compile(
        r"interleave|skew|sector\s+order|dos\s+order|prodos\s+order|sector\s+skew",
        re.IGNORECASE,
    ),
    "half_track": re.compile(r"half[-\s]?track|quarter[-\s]?track|phase\s+\d", re.IGNORECASE),
    "six_and_two": re.compile(r"6[-&]?\s*and\s*2|6&2|6-and-2", re.IGNORECASE),
    "five_and_three": re.compile(r"5[-&]?\s*and\s*3|5&3|5-and-3", re.IGNORECASE),
    "dos33": re.compile(r"dos\s*3\.?3|vtoc|catalog|t/s\s+list", re.IGNORECASE),
    "dos32": re.compile(r"dos\s*3\.?2|13[-\s]?sector|13\s+sector", re.IGNORECASE),
    "prodos": re.compile(r"prodos|mli|\$bf00|bstart", re.IGNORECASE),
    "smartport": re.compile(r"smartport|block\s+device|s5l\d", re.IGNORECASE),
    "copy_prot": re.compile(
        r"protection|copy\s*prot|weak\s+bit|fuzzy\s+bit|long\s+track|short\s+track|nibble\s+count|sync\s+gap",
        re.IGNORECASE,
    ),
    "format": re.compile(r"\bformat\b|initialize\s+disk|init\s+disk", re.IGNORECASE),
    "woz": re.compile(r"\bwoz\b|woz\s*[12]", re.IGNORECASE),
    "nib_image": re.compile(r"\.nib\b|\bnib\s+image\b", re.IGNORECASE),
    "img2": re.compile(r"\b2mg\b|\b2img\b|\b2img\b", re.IGNORECASE),
}

ADDR_RE = re.compile(r"\$C0[0-9A-Fa-f]{2}")
DISK2_RE = re.compile(r"\$C0E[0-9A-Fa-f]")

TEXT_EXTS = {".s", ".asm", ".a", ".lst", ".inc", ".txt", ".md", ".aii", ".n", ".src", ".equ"}


def _iter_text_files(root: Path) -> List[Path]:
    return [p for p in root.rglob("*") if p.suffix.lower() in TEXT_EXTS]


def scan_reference_files() -> List[Path]:
    files: List[Path] = []
    for ref_dir in REFERENCE_DIRS:
        if ref_dir.exists():
            files.extend(_iter_text_files(ref_dir))
    return files


def _read_text(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return ""


def scan_title(title_dir: Path) -> ScanResult:
    disasm_dir = title_dir / "disassembly"
    source_dir = title_dir / "source"
    docs_dir = title_dir / "docs"
    tools_dir = title_dir / "tools"
    basic_dir = title_dir / "basic"
    analysis_dir = title_dir / "analysis"

    files: List[Path] = []
    source_label = ""

    if disasm_dir.exists():
        files = _iter_text_files(disasm_dir)
        if files:
            source_label = "disassembly"

    if not files and source_dir.exists():
        files = _iter_text_files(source_dir)
        if files:
            source_label = "source"

    if not files:
        fallback: List[Path] = []
        for d in (docs_dir, tools_dir, basic_dir, analysis_dir):
            if d.exists():
                fallback.extend(_iter_text_files(d))
        files = fallback
        if files:
            source_label = "docs/tools"

    counts = {k: 0 for k in PATTERNS.keys()}
    c0xx: Set[str] = set()
    disk2: Set[str] = set()
    scanned = 0
    for path in files:
        text = _read_text(path)
        scanned += 1
        for name, regex in PATTERNS.items():
            counts[name] += len(regex.findall(text))
        c0xx.update(m.group(0).upper() for m in ADDR_RE.finditer(text))
        disk2.update(m.group(0).upper() for m in DISK2_RE.finditer(text))

    notes = ""
    if scanned == 0:
        notes = "no disassembly"

    return ScanResult(
        title=title_dir.name,
        files=scanned,
        source=source_label or "none",
        c0xx=len(c0xx),
        disk2_io=len(disk2),
        rwts=counts["rwts"],
        nibble=counts["nibble"],
        gcr=counts["gcr"],
        interleave=counts["interleave"],
        half_track=counts["half_track"],
        six_and_two=counts["six_and_two"],
        five_and_three=counts["five_and_three"],
        dos33=counts["dos33"],
        dos32=counts["dos32"],
        prodos=counts["prodos"],
        smartport=counts["smartport"],
        copy_prot=counts["copy_prot"],
        format=counts["format"],
        woz=counts["woz"],
        nib_image=counts["nib_image"],
        img2=counts["img2"],
        notes=notes,
    )


def build_matrix(results: List[ScanResult]) -> str:
    lines: List[str] = []
    lines.append("# Disk Utility Method Matrix")
    lines.append("")
    lines.append(f"Generated: {datetime.now().isoformat(timespec='seconds')}")
    lines.append("")
    lines.append("| Title | Files | Source | C0xx | DiskII | RWTS | Nib | GCR | Interleave | Half | 6&2 | 5&3 | DOS33 | DOS32 | ProDOS | SmartPort | CopyProt | Format | WOZ | NIB img | 2MG | Notes |")
    lines.append("|------|-------|--------|------|--------|------|-----|-----|------------|------|-----|-----|-------|-------|--------|-----------|----------|--------|-----|---------|-----|-------|")
    for r in sorted(results, key=lambda x: x.title.lower()):
        lines.append(
            f"| {r.title} | {r.files} | {r.source} | {r.c0xx} | {r.disk2_io} | {r.rwts} | "
            f"{r.nibble} | {r.gcr} | {r.interleave} | {r.half_track} | {r.six_and_two} | "
            f"{r.five_and_three} | {r.dos33} | {r.dos32} | {r.prodos} | {r.smartport} | "
            f"{r.copy_prot} | {r.format} | {r.woz} | {r.nib_image} | {r.img2} | {r.notes} |"
        )
    lines.append("")
    lines.append("Legend: values are hit counts from disassembly scans (heuristic).")
    return "\n".join(lines)


def build_gaps(results: List[ScanResult]) -> str:
    observed = {
        "ProDOS": any(r.prodos > 0 for r in results),
        "DOS 3.3": any(r.dos33 > 0 for r in results),
        "DOS 3.2": any(r.dos32 > 0 for r in results),
        "RWTS": any(r.rwts > 0 for r in results),
        "Nibble": any(r.nibble > 0 for r in results),
        "GCR": any(r.gcr > 0 for r in results),
        "Interleave/Skew": any(r.interleave > 0 for r in results),
        "Half-track": any(r.half_track > 0 for r in results),
        "Disk II softswitch": any(r.disk2_io > 0 for r in results),
        "Copy Protection": any(r.copy_prot > 0 for r in results),
        "SmartPort": any(r.smartport > 0 for r in results),
        "WOZ": any(r.woz > 0 for r in results),
        "NIB Image": any(r.nib_image > 0 for r in results),
        "2MG": any(r.img2 > 0 for r in results),
        "Format": any(r.format > 0 for r in results),
    }

    # Current toolchain coverage summary (best-effort)
    support = {
        "ProDOS": "supported",
        "DOS 3.3": "supported",
        "DOS 3.2": "supported (list/extract/convert)",
        "RWTS": "analysis only",
        "Nibble": "supported (6-and-2, 5-and-3, scan, csv/sector-csv, export)",
        "GCR": "partial (6-and-2, 5-and-3)",
        "Interleave/Skew": "supported (order detection, auto output order)",
        "Half-track": "partial (heuristic selection, scan; quarter-track aware)",
        "Disk II softswitch": "analysis only",
        "Copy Protection": "partial (track anomaly scan, raw export)",
        "SmartPort": "partial (block device info, partition map, fs hints)",
        "WOZ": "supported (decode/convert/scan, csv/sector-csv/export, raw bits)",
        "NIB Image": "supported (decode/convert/scan, csv/export)",
        "2MG": "supported (ProDOS + DOS + NIB payload routing)",
        "Format": "supported (create/format)",
    }

    lines: List[str] = []
    lines.append("# Disk Utility Method Gaps")
    lines.append("")
    lines.append("Observed methods (from matrix) and current toolchain coverage.")
    lines.append("")
    lines.append("| Method | Observed | Coverage |")
    lines.append("|--------|----------|----------|")
    for key in observed.keys():
        lines.append(f"| {key} | {'yes' if observed[key] else 'no'} | {support.get(key, 'unknown')} |")
    lines.append("")

    method_counts = {
        "ProDOS": ("prodos",),
        "DOS 3.3": ("dos33",),
        "DOS 3.2": ("dos32",),
        "RWTS": ("rwts",),
        "Nibble": ("nibble",),
        "GCR": ("gcr",),
        "Interleave/Skew": ("interleave",),
        "Half-track": ("half_track",),
        "6-and-2": ("six_and_two",),
        "5-and-3": ("five_and_three",),
        "Disk II softswitch": ("disk2_io",),
        "Copy Protection": ("copy_prot",),
        "SmartPort": ("smartport",),
        "WOZ": ("woz",),
        "NIB Image": ("nib_image",),
        "2MG": ("img2",),
        "Format": ("format",),
    }

    lines.append("## Example Titles")
    lines.append("")
    for key, fields in method_counts.items():
        candidates = []
        for r in results:
            total = sum(getattr(r, f) for f in fields)
            if total > 0:
                candidates.append((total, r))
        if not candidates:
            lines.append(f"- {key}: (no hits)")
            continue
        top = sorted(candidates, key=lambda x: (-x[0], x[1].title.lower()))[:3]
        parts = []
        for count, r in top:
            parts.append(f"{r.title} ({count}, {r.source})")
        lines.append(f"- {key}: " + "; ".join(parts))
    lines.append("")

    gaps = [
        k
        for k, v in observed.items()
        if v and not support.get(k, "unsupported").startswith("supported")
    ]
    if gaps:
        lines.append("## Priority Gaps")
        lines.append("")
        for g in gaps:
            lines.append(f"- {g}: {support.get(g, 'unknown')}")
        lines.append("")

    ref_files = scan_reference_files()
    if ref_files:
        ref_counts: Dict[Path, Dict[str, int]] = {}
        for path in ref_files:
            text = _read_text(path)
            file_counts = {k: len(regex.findall(text)) for k, regex in PATTERNS.items()}
            ref_counts[path] = file_counts

        lines.append("## Reference Evidence (Non-utility Docs)")
        lines.append("")
        for key, fields in method_counts.items():
            hits = []
            for path, counts in ref_counts.items():
                total = sum(counts.get(field, 0) for field in fields)
                if total > 0:
                    hits.append((total, path))
            if not hits:
                continue
            top = sorted(hits, key=lambda x: (-x[0], str(x[1]).lower()))[:3]
            parts = []
            for count, path in top:
                parts.append(f"{path.relative_to(ROOT)} ({count})")
            lines.append(f"- {key}: " + "; ".join(parts))
        lines.append("")

    lines.append("## Suggested Next Steps")
    lines.append("")
    lines.append("- Add NuFX/ShrinkIt regression fixtures to cover Squeeze, LZW, and Unix compress variants.")
    lines.append("- Expand quarter-track and skew heuristics for protected nib images.")
    return "\n".join(lines)


def main() -> int:
    if not DISK_DIR.exists():
        print("Disk utility directory not found:", DISK_DIR)
        return 1

    results: List[ScanResult] = []
    for title_dir in sorted(DISK_DIR.iterdir()):
        if title_dir.is_dir():
            results.append(scan_title(title_dir))

    OUTPUT_MATRIX.parent.mkdir(parents=True, exist_ok=True)
    OUTPUT_MATRIX.write_text(build_matrix(results), encoding="utf-8")
    OUTPUT_GAPS.write_text(build_gaps(results), encoding="utf-8")
    OUTPUT_JSON.write_text(json.dumps([asdict(r) for r in results], indent=2), encoding="utf-8")
    print(f"Wrote {OUTPUT_MATRIX}")
    print(f"Wrote {OUTPUT_GAPS}")
    print(f"Wrote {OUTPUT_JSON}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
