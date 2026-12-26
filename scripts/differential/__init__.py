"""Differential testing harness for Rosetta → reference GS/OS 6.0.1.

This package implements the M0.5 infrastructure described in
`docs/design/DEBUG_ROADMAP.md` and `ROADMAP.md`:
comparing a Rosetta-built candidate artifact against a shipped
baseline to detect regressions before commit.

Scope (intentionally narrow per methodology leg 8):
  - Static comparison of disk images, OMF files, raw binaries
  - Emulator driver abstraction (stub for now; concrete drivers later)
  - Community-reported regression fixtures add on demand, not ahead

Out of scope for M0.5:
  - Exhaustive pre-release testing against thousands of titles
    (that's the community feedback loop's job)
  - UI automation frameworks, pixel-perfect screen diffing
  - Network / multi-machine test orchestration
"""

from .disk_compare import compare_disk_images
from .omf_compare import compare_omf_files
from .binary_compare import compare_binaries
from .emulator import EmulatorDriver, discover_emulators
from .scenario import Scenario, ScenarioResult, run_scenario

__all__ = [
    "compare_disk_images",
    "compare_omf_files",
    "compare_binaries",
    "EmulatorDriver",
    "discover_emulators",
    "Scenario",
    "ScenarioResult",
    "run_scenario",
]
