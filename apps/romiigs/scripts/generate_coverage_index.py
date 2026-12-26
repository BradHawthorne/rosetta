#!/usr/bin/env python3
"""
generate_coverage_index.py - Generate coverage tracking for definitive reference

Scans gsos-source and generates:
1. INDEX.md for each component showing file-level coverage
2. Stub annotation files for sources without documentation
3. Master coverage rollup

Usage:
    python generate_coverage_index.py [--generate-stubs]
"""

import argparse
import json
import os
from pathlib import Path
from dataclasses import dataclass
from typing import Optional


@dataclass
class FileStatus:
    """Coverage status for a single source file."""
    source_path: str
    line_count: int
    has_annotation: bool
    how_status: str = "✗"      # ✓ ◐ ○ ✗
    why_status: str = "✗"
    history_status: str = "✗"
    diagrams_status: str = "✗"

    @property
    def score(self) -> int:
        """Calculate 0-5 score."""
        score_map = {"✓": 5, "◐": 3, "○": 1, "✗": 0, "n/a": 5}
        total = sum(score_map.get(s, 0) for s in [
            self.how_status, self.why_status,
            self.history_status, self.diagrams_status
        ])
        return round(total / 4)

    @property
    def status_str(self) -> str:
        score = self.score
        if score == 5:
            return "5/5 ✓"
        return f"{score}/5"


@dataclass
class ComponentStatus:
    """Coverage status for a component directory."""
    name: str
    files: list

    @property
    def total_files(self) -> int:
        return len(self.files)

    @property
    def complete_files(self) -> int:
        return sum(1 for f in self.files if f.score == 5)

    @property
    def partial_files(self) -> int:
        return sum(1 for f in self.files if 1 <= f.score < 5)

    @property
    def missing_files(self) -> int:
        return sum(1 for f in self.files if f.score == 0)

    @property
    def percentage(self) -> int:
        if not self.files:
            return 0
        total_score = sum(f.score for f in self.files)
        max_score = len(self.files) * 5
        return round(total_score / max_score * 100)


class CoverageGenerator:
    """Generates coverage tracking for the definitive reference."""

    def __init__(self, source_root: Path, annotated_root: Path):
        self.source_root = source_root
        self.annotated_root = annotated_root
        self.components: dict[str, ComponentStatus] = {}
        self._processed_files: set[str] = set()  # Track processed files to avoid duplicates

    def scan_sources(self) -> None:
        """Scan all source files and check for annotations."""
        # Scan ALL files to include support documents for maximum context
        for source_file in self.source_root.rglob("*"):
            if source_file.is_file():
                self._process_file(source_file)

    def _process_file(self, source_file: Path) -> None:
        """Process a single source file."""
        rel_path = source_file.relative_to(self.source_root)

        # Avoid processing the same file twice (e.g., due to case variations in glob patterns)
        file_key = str(rel_path).lower()
        if file_key in self._processed_files:
            return
        self._processed_files.add(file_key)

        parts = rel_path.parts

        if len(parts) < 2:
            return

        component = parts[0]  # e.g., "GSToolbox", "GSFirmware"

        # Check for corresponding annotation
        # For files without extensions, append .md instead of replacing suffix
        if rel_path.suffix:
            annotation_path = self.annotated_root / rel_path.with_suffix(".md")
        else:
            annotation_path = self.annotated_root / (str(rel_path) + ".md")
        has_annotation = annotation_path.exists()

        # Count lines
        try:
            with open(source_file, 'r', encoding='utf-8', errors='replace') as f:
                line_count = sum(1 for _ in f)
        except:
            line_count = 0

        # Check annotation quality if exists
        status = FileStatus(
            source_path=str(rel_path),
            line_count=line_count,
            has_annotation=has_annotation
        )

        if has_annotation:
            status = self._check_annotation_quality(annotation_path, status)

        # Add to component
        if component not in self.components:
            self.components[component] = ComponentStatus(name=component, files=[])
        self.components[component].files.append(status)

    def _check_annotation_quality(self, path: Path, status: FileStatus) -> FileStatus:
        """Check annotation file for coverage dimensions (13-dimension format)."""
        try:
            content = path.read_text(encoding='utf-8')

            # Check for How (technical documentation)
            how_indicators = [
                "## Routines", "**Algorithm:**", "## Entry Points",
                "## 1. How", "### How", "**Purpose:**",
                "## API", "## Functions", "| Function |"
            ]
            how_count = sum(1 for ind in how_indicators if ind in content)
            routine_count = content.count("### ") + content.count("**Purpose:**")
            if how_count >= 3 or routine_count >= 5:
                status.how_status = "✓"
            elif how_count >= 1 or routine_count >= 2:
                status.how_status = "◐"
            elif "Purpose:" in content or "Entry" in content:
                status.how_status = "○"

            # Check for Why (design decisions)
            why_indicators = [
                "**Why:**", "## Design", "## 2. Why",
                "**Design Decision", "**Rationale:**", "Trade-off",
                "design choice", "constraint", "because"
            ]
            why_count = sum(1 for ind in why_indicators if ind.lower() in content.lower())
            if why_count >= 3 or content.count("**Why:**") >= 2:
                status.why_status = "✓"
            elif why_count >= 1:
                status.why_status = "◐"
            elif "design" in content.lower():
                status.why_status = "○"

            # Check for History
            history_indicators = [
                "## History", "## 1. History", "| Date |", "| Version |",
                "File Evolution", "Academic Context", "## Change Log",
                "Original Author", "Contributors"
            ]
            history_count = sum(1 for ind in history_indicators if ind in content)
            if history_count >= 2 or ("| Date |" in content and "| Author |" in content):
                status.history_status = "✓"
            elif history_count >= 1:
                status.history_status = "◐"
            elif "history" in content.lower() or "version" in content.lower():
                status.history_status = "○"

            # Check for Diagrams
            diagram_indicators = [
                "```mermaid", "┌─", "┌──", "## Diagrams",
                "## 15. Diagrams", "### State Machine", "### Memory Layout",
                "```ascii", "│", "├──"
            ]
            diagram_count = sum(1 for ind in diagram_indicators if ind in content)
            if "```mermaid" in content or diagram_count >= 3:
                status.diagrams_status = "✓"
            elif diagram_count >= 1:
                status.diagrams_status = "◐"
            elif "diagram" in content.lower() or "flow" in content.lower():
                status.diagrams_status = "○"

        except Exception as e:
            print(f"Warning: Could not read {path}: {e}")

        return status

    def generate_component_index(self, component: str) -> str:
        """Generate INDEX.md content for a component."""
        status = self.components.get(component)
        if not status:
            return ""

        lines = [
            f"# {component} - Coverage Index",
            "",
            f"**Source:** `gsos-source/{component}/`",
            f"**Files:** {status.total_files}",
            f"**Complete:** {status.complete_files} | **Partial:** {status.partial_files} | **Missing:** {status.missing_files}",
            f"**Coverage:** {status.percentage}%",
            "",
            "---",
            "",
            "## File Coverage",
            "",
            "| File | Lines | How | Why | History | Diagrams | Status |",
            "|------|-------|-----|-----|---------|----------|--------|",
        ]

        # Sort files by path
        for f in sorted(status.files, key=lambda x: x.source_path):
            filename = Path(f.source_path).name
            lines.append(
                f"| {filename} | {f.line_count} | {f.how_status} | {f.why_status} | "
                f"{f.history_status} | {f.diagrams_status} | {f.status_str} |"
            )

        lines.extend([
            "",
            "---",
            "",
            "## Legend",
            "",
            "- ✓ Complete",
            "- ◐ Partial (some content)",
            "- ○ Stub (minimal)",
            "- ✗ Missing",
            "- n/a Not applicable",
        ])

        return "\n".join(lines)

    def generate_master_index(self) -> str:
        """Generate master coverage rollup."""
        lines = [
            "# Definitive Reference - Master Coverage",
            "",
            f"**Total Source Files:** {sum(c.total_files for c in self.components.values())}",
            "",
            "---",
            "",
            "## Coverage by Component",
            "",
            "| Component | Files | 5/5 | 4/5 | 3/5 | <3 | % |",
            "|-----------|-------|-----|-----|-----|-----|---|",
        ]

        total_files = 0
        total_complete = 0

        for name in sorted(self.components.keys()):
            c = self.components[name]
            score_5 = sum(1 for f in c.files if f.score == 5)
            score_4 = sum(1 for f in c.files if f.score == 4)
            score_3 = sum(1 for f in c.files if f.score == 3)
            score_low = sum(1 for f in c.files if f.score < 3)

            lines.append(
                f"| [{name}](./{name}/INDEX.md) | {c.total_files} | "
                f"{score_5} | {score_4} | {score_3} | {score_low} | {c.percentage}% |"
            )

            total_files += c.total_files
            total_complete += score_5

        overall_pct = round(total_complete / total_files * 100) if total_files else 0
        lines.extend([
            f"| **Total** | **{total_files}** | **{total_complete}** | - | - | - | **{overall_pct}%** |",
            "",
            "---",
            "",
            "## Dimension Coverage",
            "",
            "| Dimension | Complete | Partial | Missing |",
            "|-----------|----------|---------|---------|",
        ])

        # Calculate dimension totals
        all_files = [f for c in self.components.values() for f in c.files]
        for dim, attr in [("How", "how_status"), ("Why", "why_status"),
                          ("History", "history_status"), ("Diagrams", "diagrams_status")]:
            complete = sum(1 for f in all_files if getattr(f, attr) == "✓")
            partial = sum(1 for f in all_files if getattr(f, attr) in ["◐", "○"])
            missing = sum(1 for f in all_files if getattr(f, attr) == "✗")
            lines.append(f"| {dim} | {complete} | {partial} | {missing} |")

        return "\n".join(lines)

    def generate_stub(self, source_file: Path) -> str:
        """Generate stub annotation file content."""
        rel_path = source_file.relative_to(self.source_root)

        return f"""# {source_file.name} - Annotation

**Source:** `gsos-source/{rel_path}`
**Status:** 0/5 - Stub

---

## History

| Date | Author | Version | Changes |
|------|--------|---------|---------|
| | | | TODO: Extract from source header |

---

## Overview

TODO: Describe purpose and role

---

## Entry Points

| Address | Label | Description |
|---------|-------|-------------|
| | | TODO |

---

## Routines

TODO: Document each routine

### RoutineName

**Purpose:**

**Why:**

**Algorithm:**

---

## Cross-References

- API Doc:
- Hardware:
- Related:

---

## Diagrams

TODO: Add relevant diagrams
"""

    def write_indexes(self, output_dir: Path) -> None:
        """Write all INDEX.md files."""
        # Master index
        master_path = output_dir / "COVERAGE_INDEX.md"
        master_path.write_text(self.generate_master_index(), encoding='utf-8')
        print(f"Wrote: {master_path}")

        # Component indexes
        for component in self.components:
            comp_dir = output_dir / component
            comp_dir.mkdir(parents=True, exist_ok=True)

            index_path = comp_dir / "INDEX.md"
            index_path.write_text(
                self.generate_component_index(component),
                encoding='utf-8'
            )
            print(f"Wrote: {index_path}")

    def write_stubs(self) -> int:
        """Generate stub files for unannotated sources."""
        count = 0
        for component in self.components.values():
            for file_status in component.files:
                if not file_status.has_annotation:
                    source_path = self.source_root / file_status.source_path
                    stub_path = self.annotated_root / Path(file_status.source_path).with_suffix(".md")

                    stub_path.parent.mkdir(parents=True, exist_ok=True)
                    stub_path.write_text(self.generate_stub(source_path), encoding='utf-8')
                    count += 1
                    print(f"Created stub: {stub_path}")

        return count


def main():
    parser = argparse.ArgumentParser(description='Generate coverage tracking')
    parser.add_argument('--source-dir', type=Path,
                        default=Path(__file__).resolve().parents[2] / "docs" / "source" / "gsos-source",
                        help='Original source directory')
    parser.add_argument('--annotated-dir', type=Path,
                        default=Path(__file__).resolve().parents[2] / "docs" / "source" / "annotated",
                        help='Annotated source directory')
    parser.add_argument('--output-dir', type=Path,
                        default=Path(__file__).resolve().parents[2] / "docs" / "source" / "annotated",
                        help='Output directory for INDEX files')
    parser.add_argument('--generate-stubs', action='store_true',
                        help='Generate stub annotation files')

    args = parser.parse_args()

    generator = CoverageGenerator(args.source_dir, args.annotated_dir)

    print("Scanning source files...")
    generator.scan_sources()

    print(f"\nFound {sum(c.total_files for c in generator.components.values())} source files")
    print(f"Components: {', '.join(sorted(generator.components.keys()))}")

    print("\nGenerating indexes...")
    generator.write_indexes(args.output_dir)

    if args.generate_stubs:
        print("\nGenerating stub files...")
        count = generator.write_stubs()
        print(f"Created {count} stub files")

    print("\nDone!")


if __name__ == '__main__':
    main()
