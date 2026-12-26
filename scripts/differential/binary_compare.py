"""Raw-binary comparison with classification + region reporting.

The foundation layer of M0.5: given two binary files, produce a
classified diff report that downstream layers can use to decide
regression/improvement/neutral status.

Output is deliberately machine-readable (dataclass) so scripts can
consume it and so CTest assertions can grep expected tokens.
"""

from __future__ import annotations

import hashlib
import io
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterator, Optional


@dataclass
class DiffRegion:
    """A contiguous span of differing bytes."""
    offset: int
    length: int
    baseline_bytes: bytes
    candidate_bytes: bytes


@dataclass
class BinaryCompareResult:
    """Result of comparing two binary files."""
    baseline_path: str
    candidate_path: str
    baseline_size: int
    candidate_size: int
    baseline_md5: str
    candidate_md5: str
    identical: bool
    size_matches: bool
    first_diff_offset: Optional[int] = None
    diff_byte_count: int = 0
    diff_region_count: int = 0
    regions: list[DiffRegion] = field(default_factory=list)

    def summary(self) -> str:
        if self.identical:
            return f"IDENTICAL ({self.baseline_size} bytes, MD5 {self.baseline_md5[:8]}...)"
        parts = []
        if not self.size_matches:
            parts.append(
                f"size differs: baseline={self.baseline_size}, "
                f"candidate={self.candidate_size} "
                f"({self.candidate_size - self.baseline_size:+d} bytes)"
            )
        parts.append(
            f"{self.diff_byte_count} diff bytes across {self.diff_region_count} region(s), "
            f"first at 0x{self.first_diff_offset:X}"
            if self.first_diff_offset is not None else "no byte differences"
        )
        return "DIFFERS: " + "; ".join(parts)


def _md5_of_bytes(data: bytes) -> str:
    return hashlib.md5(data).hexdigest()


def _iter_diff_regions(
    a: bytes, b: bytes, max_regions: int = 256
) -> Iterator[DiffRegion]:
    """Yield contiguous spans where a[i] != b[i].

    Treats len mismatch as extra regions beyond the shorter length.
    Caps output at max_regions to avoid runaway memory on wildly
    different files.
    """
    n = min(len(a), len(b))
    i = 0
    emitted = 0
    while i < n and emitted < max_regions:
        if a[i] != b[i]:
            start = i
            while i < n and a[i] != b[i]:
                i += 1
            yield DiffRegion(
                offset=start,
                length=i - start,
                baseline_bytes=a[start:i],
                candidate_bytes=b[start:i],
            )
            emitted += 1
        else:
            i += 1
    # Trailing-length mismatch reported as a final region
    if emitted < max_regions and len(a) != len(b):
        start = n
        yield DiffRegion(
            offset=start,
            length=abs(len(a) - len(b)),
            baseline_bytes=a[start:] if len(a) > n else b"",
            candidate_bytes=b[start:] if len(b) > n else b"",
        )


def compare_binaries(
    baseline_path: str | Path, candidate_path: str | Path
) -> BinaryCompareResult:
    """Compare two binary files byte-for-byte.

    Returns a BinaryCompareResult; does not raise on size mismatch
    (that's a classification, not an error condition).
    """
    baseline = Path(baseline_path).read_bytes()
    candidate = Path(candidate_path).read_bytes()

    b_md5 = _md5_of_bytes(baseline)
    c_md5 = _md5_of_bytes(candidate)

    if baseline == candidate:
        return BinaryCompareResult(
            baseline_path=str(baseline_path),
            candidate_path=str(candidate_path),
            baseline_size=len(baseline),
            candidate_size=len(candidate),
            baseline_md5=b_md5,
            candidate_md5=c_md5,
            identical=True,
            size_matches=True,
        )

    regions = list(_iter_diff_regions(baseline, candidate))
    first_offset = regions[0].offset if regions else None
    total_bytes = sum(r.length for r in regions)

    return BinaryCompareResult(
        baseline_path=str(baseline_path),
        candidate_path=str(candidate_path),
        baseline_size=len(baseline),
        candidate_size=len(candidate),
        baseline_md5=b_md5,
        candidate_md5=c_md5,
        identical=False,
        size_matches=len(baseline) == len(candidate),
        first_diff_offset=first_offset,
        diff_byte_count=total_bytes,
        diff_region_count=len(regions),
        regions=regions,
    )


def format_region_report(
    result: BinaryCompareResult, max_regions: int = 10, hex_width: int = 16
) -> str:
    """Produce a human-readable region-by-region diff report.

    Truncates to max_regions for readability; full region list is on
    the result object for programmatic consumers.
    """
    lines: list[str] = []
    lines.append(result.summary())
    if result.identical:
        return "\n".join(lines)

    lines.append("")
    lines.append(
        f"Baseline: {result.baseline_path} ({result.baseline_size} bytes, MD5 {result.baseline_md5[:8]}...)"
    )
    lines.append(
        f"Candidate: {result.candidate_path} ({result.candidate_size} bytes, MD5 {result.candidate_md5[:8]}...)"
    )
    lines.append("")
    shown = min(len(result.regions), max_regions)
    lines.append(f"First {shown} of {len(result.regions)} diff region(s):")
    for i, region in enumerate(result.regions[:shown]):
        lines.append(
            f"  [{i + 1}] offset 0x{region.offset:08X}, length {region.length}"
        )
        b_preview = region.baseline_bytes[:hex_width].hex(" ")
        c_preview = region.candidate_bytes[:hex_width].hex(" ")
        lines.append(f"      baseline:  {b_preview}{' ...' if region.length > hex_width else ''}")
        lines.append(f"      candidate: {c_preview}{' ...' if region.length > hex_width else ''}")
    if len(result.regions) > max_regions:
        lines.append(f"  ... {len(result.regions) - max_regions} more region(s)")
    return "\n".join(lines)
