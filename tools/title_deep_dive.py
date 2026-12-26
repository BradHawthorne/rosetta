#!/usr/bin/env python3
"""
Deep-dive analysis helpers for archaeology titles.

Parses disassembly output to extract labels, equates, and strings,
and writes summary docs under analysis/deep_dive/.
"""

from __future__ import annotations

import re
from pathlib import Path
from typing import Dict, List, Set, Tuple


LABEL_RE = re.compile(r"^([A-Za-z_][A-Za-z0-9_.]*)\s*:")
EQU_RE = re.compile(r"^([A-Za-z_][A-Za-z0-9_.]*)\s+(EQU|=)\s+(.+)$")
AUTO_LABEL_RE = re.compile(r"^L[0-9A-Fa-f]{4,}$")
FUNCTION_RE = re.compile(r"^; Function \$([0-9A-Fa-f]+):\s*(.*)$")
FRAME_RE = re.compile(r"^;   Frame:\s*(\d+)\s+bytes,\s+Locals:\s*(\d+),\s+Params:\s*(\d+)")
LEAF_RE = re.compile(r"^;   Leaf:\s*(yes|no),\s+DP-relative:\s*(yes|no)")
LOOPS_RE = re.compile(r"^; Total loops:\s*(\d+)")
CALLS_RE = re.compile(r"^; Total call sites:\s*(\d+)")
FRAMES_RE = re.compile(r"^; Functions with frames:\s*(\d+)")
IO_SEQ_RE = re.compile(r"^; === I/O Pattern Sequences:\s*(\d+)\s+detected ===")


def _read_text(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return ""


def _strip_comment(line: str) -> str:
    if ";" in line:
        return line.split(";", 1)[0]
    return line


def _extract_strings(line: str) -> List[str]:
    found: List[str] = []
    for m in re.finditer(r"\"([^\"]{2,})\"", line):
        found.append(m.group(1))
    for m in re.finditer(r"'([^']{2,})'", line):
        found.append(m.group(1))
    return found


def analyze_disassembly(disasm_files: List[Path]) -> Dict[str, object]:
    labels: Set[str] = set()
    auto_labels: Set[str] = set()
    equates: Set[str] = set()
    strings: Set[str] = set()
    functions: List[Dict[str, str]] = []
    io_patterns: List[str] = []
    call_sites: List[str] = []
    per_file: Dict[str, Dict[str, int]] = {}

    for path in disasm_files:
        text = _read_text(path)
        file_labels: Set[str] = set()
        file_equates: Set[str] = set()
        file_strings: Set[str] = set()
        file_functions = 0
        file_loops = None
        file_calls = None
        file_frames = None
        in_call_sites = False
        in_io_patterns = False
        last_func: Dict[str, str] | None = None

        for raw_line in text.splitlines():
            line = _strip_comment(raw_line).strip()
            if not line:
                in_call_sites = False
                in_io_patterns = False
                continue

            func_match = FUNCTION_RE.match(raw_line)
            if func_match:
                addr = func_match.group(1)
                name = func_match.group(2).strip()
                file_functions += 1
                last_func = {
                    "file": path.name,
                    "address": addr,
                    "name": name,
                    "frame_bytes": "",
                    "locals": "",
                    "params": "",
                    "leaf": "",
                    "dp_relative": "",
                }
                functions.append(last_func)
                continue

            frame_match = FRAME_RE.match(raw_line)
            if frame_match and last_func is not None:
                last_func["frame_bytes"] = frame_match.group(1)
                last_func["locals"] = frame_match.group(2)
                last_func["params"] = frame_match.group(3)
                continue

            leaf_match = LEAF_RE.match(raw_line)
            if leaf_match and last_func is not None:
                last_func["leaf"] = leaf_match.group(1)
                last_func["dp_relative"] = leaf_match.group(2)
                continue

            loops_match = LOOPS_RE.match(raw_line)
            if loops_match:
                file_loops = int(loops_match.group(1))
                continue

            calls_match = CALLS_RE.match(raw_line)
            if calls_match:
                file_calls = int(calls_match.group(1))
                continue

            frames_match = FRAMES_RE.match(raw_line)
            if frames_match:
                file_frames = int(frames_match.group(1))
                continue

            io_match = IO_SEQ_RE.match(raw_line)
            if io_match:
                in_io_patterns = True
                continue

            if raw_line.startswith("; Call Sites"):
                in_call_sites = True
                continue

            if in_call_sites and raw_line.startswith(";   $"):
                call_sites.append(raw_line.lstrip("; ").strip())
                continue

            if in_io_patterns and raw_line.startswith(";   $"):
                io_patterns.append(raw_line.lstrip("; ").strip())
                continue

            label_match = LABEL_RE.match(line)
            if label_match:
                label = label_match.group(1)
                file_labels.add(label)
                labels.add(label)
                if AUTO_LABEL_RE.match(label):
                    auto_labels.add(label)
                continue

            equ_match = EQU_RE.match(line)
            if equ_match:
                label = equ_match.group(1)
                file_equates.add(label)
                equates.add(label)

            for s in _extract_strings(line):
                file_strings.add(s)
                strings.add(s)

        per_file[path.name] = {
            "labels": len(file_labels),
            "equates": len(file_equates),
            "strings": len(file_strings),
            "functions": file_functions,
            "loops": file_loops if file_loops is not None else 0,
            "call_sites": file_calls if file_calls is not None else 0,
            "frames": file_frames if file_frames is not None else 0,
        }

    named_labels = {l for l in labels if l not in auto_labels}
    return {
        "labels": labels,
        "auto_labels": auto_labels,
        "named_labels": named_labels,
        "equates": equates,
        "strings": strings,
        "functions": functions,
        "io_patterns": io_patterns,
        "call_sites": call_sites,
        "per_file": per_file,
    }


def write_deep_dive(title_dir: Path, analysis: Dict[str, object]) -> Path:
    analysis_dir = title_dir / "analysis" / "deep_dive"
    analysis_dir.mkdir(parents=True, exist_ok=True)

    labels = sorted(analysis["labels"])
    auto_labels = sorted(analysis["auto_labels"])
    named_labels = sorted(analysis["named_labels"])
    equates = sorted(analysis["equates"])
    strings = sorted(analysis["strings"])
    functions: List[Dict[str, str]] = analysis.get("functions", [])
    io_patterns: List[str] = analysis.get("io_patterns", [])
    call_sites: List[str] = analysis.get("call_sites", [])

    (analysis_dir / "labels_all.txt").write_text("\n".join(labels), encoding="utf-8", errors="replace")
    (analysis_dir / "labels_auto.txt").write_text("\n".join(auto_labels), encoding="utf-8", errors="replace")
    (analysis_dir / "labels_named.txt").write_text("\n".join(named_labels), encoding="utf-8", errors="replace")
    (analysis_dir / "equates.txt").write_text("\n".join(equates), encoding="utf-8", errors="replace")
    (analysis_dir / "strings.txt").write_text("\n".join(strings), encoding="utf-8", errors="replace")
    if functions:
        header = "file,address,name,frame_bytes,locals,params,leaf,dp_relative"
        rows = [header]
        for f in functions:
            rows.append(
                "{file},{address},{name},{frame_bytes},{locals},{params},{leaf},{dp_relative}".format(**f)
            )
        (analysis_dir / "functions.csv").write_text("\n".join(rows), encoding="utf-8", errors="replace")
    if io_patterns:
        (analysis_dir / "io_patterns.txt").write_text("\n".join(io_patterns), encoding="utf-8", errors="replace")
    if call_sites:
        (analysis_dir / "call_sites.txt").write_text("\n".join(call_sites), encoding="utf-8", errors="replace")

    summary = []
    summary.append(f"# Deep Dive Summary: {title_dir.name}")
    summary.append("")
    summary.append(f"- Disassembly files: {len(analysis['per_file'])}")
    summary.append(f"- Labels: {len(labels)}")
    summary.append(f"- Auto labels: {len(auto_labels)}")
    summary.append(f"- Named labels: {len(named_labels)}")
    summary.append(f"- Equates: {len(equates)}")
    summary.append(f"- Strings: {len(strings)}")
    summary.append(f"- Functions: {len(functions)}")
    summary.append(f"- I/O patterns: {len(io_patterns)}")
    summary.append(f"- Call sites: {len(call_sites)}")
    summary.append("")
    summary.append("## Per-File Counts")
    summary.append("")
    summary.append("| File | Labels | Equates | Strings | Functions | Loops | Call Sites | Frames |")
    summary.append("|------|--------|---------|---------|-----------|-------|------------|--------|")
    for fname, counts in sorted(analysis["per_file"].items()):
        summary.append(
            f"| {fname} | {counts['labels']} | {counts['equates']} | {counts['strings']} | "
            f"{counts['functions']} | {counts['loops']} | {counts['call_sites']} | {counts['frames']} |"
        )
    summary.append("")

    summary_path = analysis_dir / "summary.md"
    summary_path.write_text("\n".join(summary), encoding="utf-8", errors="replace")
    return summary_path


def update_title_notes(title_dir: Path, analysis: Dict[str, object]) -> None:
    notes_path = title_dir / "tools" / "TITLE_NOTES.md"
    if not notes_path.exists():
        return

    text = _read_text(notes_path)
    if "## Deep Dive Summary" in text:
        return

    labels = analysis["labels"]
    auto_labels = analysis["auto_labels"]
    named_labels = analysis["named_labels"]
    equates = analysis["equates"]
    strings = analysis["strings"]
    functions = analysis.get("functions", [])
    io_patterns = analysis.get("io_patterns", [])
    call_sites = analysis.get("call_sites", [])
    per_file = analysis["per_file"]

    lines: List[str] = []
    lines.append(text.rstrip())
    lines.append("")
    lines.append("## Deep Dive Summary")
    lines.append("")
    lines.append(f"- Disassembly files: {len(per_file)}")
    lines.append(f"- Labels: {len(labels)} (auto {len(auto_labels)}, named {len(named_labels)})")
    lines.append(f"- Equates: {len(equates)}")
    lines.append(f"- Strings: {len(strings)}")
    lines.append(f"- Functions: {len(functions)}")
    lines.append(f"- I/O patterns: {len(io_patterns)}")
    lines.append(f"- Call sites: {len(call_sites)}")
    lines.append("")
    notes_path.write_text("\n".join(lines), encoding="utf-8", errors="replace")


def run_deep_dive(title_dir: Path) -> int:
    title_dir = Path(title_dir)
    disasm_dir = title_dir / "disassembly"
    disasm_files = sorted(disasm_dir.glob("*.s")) if disasm_dir.exists() else []
    analysis = analyze_disassembly(disasm_files)
    write_deep_dive(title_dir, analysis)
    update_title_notes(title_dir, analysis)
    return 0
