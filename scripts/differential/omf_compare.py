"""OMF-aware comparison that's semantically meaningful.

Byte-level binary comparison (binary_compare.py) is the baseline, but
OMF files have structure: segments, records, symbols, relocations.
Two OMFs can differ byte-for-byte yet be semantically equivalent
(different record ordering, different padding conventions, etc.).

This module layers on top of `deasmiigs --compare` (the existing
OMF inspection tool) to produce semantic-level diffs useful for
the M1 per-module classification:
  - "byte identical" → trivial PASS
  - "semantically identical, bytes differ" → classify each diff as
    regression/improvement/neutral/convention
  - "semantically different" → regression unless explicitly justified
"""

from __future__ import annotations

import shutil
import subprocess
from dataclasses import dataclass
from pathlib import Path
from typing import Optional

from .binary_compare import compare_binaries, BinaryCompareResult


@dataclass
class OmfCompareResult:
    """Semantic-level comparison of two OMF files."""
    baseline_path: str
    candidate_path: str
    byte_result: BinaryCompareResult
    # Populated when deasmiigs is available
    deasmiigs_available: bool = False
    semantic_equal: Optional[bool] = None
    semantic_report: str = ""
    error: str = ""

    @property
    def identical(self) -> bool:
        return self.byte_result.identical

    @property
    def semantic_match(self) -> bool:
        """True if either bytes match OR deasmiigs says semantic match."""
        if self.identical:
            return True
        if self.semantic_equal is True:
            return True
        return False

    def classification(self) -> str:
        """One-word summary for downstream scripts."""
        if self.identical:
            return "IDENTICAL"
        if self.semantic_equal is True:
            return "SEMANTIC_MATCH"
        if self.semantic_equal is False:
            return "DIFFERS"
        if not self.deasmiigs_available:
            return "DIFFERS_BYTE"  # no semantic comparison ran
        return "UNKNOWN"


def _find_deasmiigs() -> Optional[str]:
    """Locate deasmiigs binary; return None if not found."""
    candidates = [
        "build/apps/deasmiigs/Release/deasmiigs.exe",
        "build/apps/deasmiigs/Debug/deasmiigs.exe",
        "build/apps/deasmiigs/deasmiigs",
    ]
    for c in candidates:
        if Path(c).exists():
            return str(Path(c).resolve())
    # Fall back to PATH
    path = shutil.which("deasmiigs")
    return path


def compare_omf_files(
    baseline_path: str | Path,
    candidate_path: str | Path,
    deasmiigs: Optional[str] = None,
) -> OmfCompareResult:
    """Compare two OMF files byte-level + semantically.

    If `deasmiigs` is None, auto-discover the binary. If deasmiigs
    isn't available, the byte-level comparison still runs — the
    semantic layer is populated only when the tool is found.
    """
    baseline = Path(baseline_path)
    candidate = Path(candidate_path)

    byte_result = compare_binaries(baseline, candidate)

    result = OmfCompareResult(
        baseline_path=str(baseline),
        candidate_path=str(candidate),
        byte_result=byte_result,
    )

    if byte_result.identical:
        result.deasmiigs_available = True
        result.semantic_equal = True
        result.semantic_report = "bytes identical; semantic comparison skipped"
        return result

    tool = deasmiigs or _find_deasmiigs()
    if not tool:
        result.deasmiigs_available = False
        result.error = "deasmiigs not found; semantic comparison skipped"
        return result

    result.deasmiigs_available = True
    try:
        proc = subprocess.run(
            [tool, "--compare", str(candidate), str(baseline)],
            capture_output=True,
            text=True,
            timeout=60,
        )
        result.semantic_report = (proc.stdout or "") + (proc.stderr or "")
        # deasmiigs --compare exits 0 on match, nonzero on difference
        result.semantic_equal = proc.returncode == 0
    except subprocess.TimeoutExpired:
        result.error = "deasmiigs --compare timed out"
    except OSError as exc:
        result.error = f"deasmiigs execution failed: {exc}"

    return result


def format_omf_report(result: OmfCompareResult, include_byte_detail: bool = False) -> str:
    """Produce human-readable report of an OMF comparison."""
    from .binary_compare import format_region_report

    lines: list[str] = []
    cls = result.classification()
    lines.append(f"OMF Compare: {cls}")
    lines.append(f"  baseline:  {result.baseline_path}")
    lines.append(f"  candidate: {result.candidate_path}")

    if result.identical:
        lines.append(
            f"  bytes identical ({result.byte_result.baseline_size} bytes, "
            f"MD5 {result.byte_result.baseline_md5[:8]}...)"
        )
        return "\n".join(lines)

    if result.byte_result.size_matches:
        lines.append(f"  same size ({result.byte_result.baseline_size} bytes)")
    else:
        lines.append(
            f"  size differs: baseline={result.byte_result.baseline_size}, "
            f"candidate={result.byte_result.candidate_size} "
            f"({result.byte_result.candidate_size - result.byte_result.baseline_size:+d})"
        )
    lines.append(
        f"  {result.byte_result.diff_byte_count} diff bytes "
        f"across {result.byte_result.diff_region_count} region(s)"
    )

    if result.deasmiigs_available:
        if result.semantic_equal is True:
            lines.append("  deasmiigs says: SEMANTICALLY EQUIVALENT (safe to classify as improvement/convention)")
        elif result.semantic_equal is False:
            lines.append("  deasmiigs says: SEMANTICALLY DIFFERENT (likely regression or major improvement)")
        if result.semantic_report:
            lines.append("")
            lines.append("  deasmiigs --compare output:")
            for line in result.semantic_report.splitlines()[:20]:
                lines.append(f"    {line}")
    else:
        lines.append(f"  (deasmiigs unavailable: {result.error})")

    if include_byte_detail and not result.identical:
        lines.append("")
        lines.append(format_region_report(result.byte_result, max_regions=5))

    return "\n".join(lines)
