"""Scenario framework for registering differential-test cases.

A Scenario is a named comparison between a baseline artifact and a
candidate artifact, with a specified comparison strategy (binary,
OMF-semantic, disk-filesystem, or emulator-boot).  Scenarios register
into a global registry; CTest invocations load + run them in order.

This gives us the on-ramp the methodology's leg 8 (community feedback
loop) needs: when a user reports a regression, the flow is:
  1. Reproduce their repro (disk image + steps)
  2. Write a Scenario entry: baseline shipped, candidate rebuilt
  3. Commit the scenario + fixture
  4. CI runs it forever; if it ever fails again we know immediately
"""

from __future__ import annotations

from dataclasses import dataclass, field
from enum import Enum
from pathlib import Path
from typing import Callable, Optional


class CompareMethod(Enum):
    BINARY = "binary"          # raw byte comparison
    OMF = "omf"                # OMF-semantic comparison (via deasmiigs)
    DISK = "disk"              # disk-image filesystem comparison
    EMULATOR_BOOT = "boot"     # run both in emulator, compare end state


class ProofLevel(Enum):
    """Proof-level label per `scripts/differential/README.md`.

    Lets the harness distinguish infrastructure / ratchet passes from
    real byte-identity / behavioral proof.  Used by
    `--require-proofs` mode to fail acceptance-grade runs when required
    real scenarios are absent or all-skipped.  Addresses ISSUE-004
    ("differential harness green without real reference-GS/OS behavior")
    from the 2026-04-23 GPT audit.
    """
    INFRASTRUCTURE = "infrastructure"  # harness self-test, plumbing
    RATCHET       = "ratchet"          # within tolerance budget
    BYTE_DIFF     = "byte-diff"        # rebuilt matches shipped bytes
    PROCESS_EQUIV = "process-equiv"    # classified divergence per leg 2
    BEHAVIORAL    = "behavioral"       # emulator-backed runtime proof


@dataclass
class ScenarioResult:
    """Outcome of a single scenario run."""
    scenario_name: str
    method: CompareMethod
    passed: bool
    summary: str = ""
    detail: str = ""
    skipped: bool = False
    skip_reason: str = ""


@dataclass
class Scenario:
    """A named differential-test case."""
    name: str
    description: str
    method: CompareMethod
    baseline: str                              # path to baseline artifact
    candidate: str                             # path to candidate artifact
    # Optional extras keyed by method:
    skip_if_missing: bool = True               # skip gracefully if fixtures absent
    tolerance_expected_improvement: bool = False  # accept semantic-equal + byte-diff
    # Ratchet pattern for in-progress classification work (methodology
    # leg 2): when a module's diffs are known and under per-diff
    # classification, setting allowed_diff_bytes prevents CI from
    # failing on the current known state while catching any *growth*
    # in the diff (which would be a new regression).  Once every diff
    # is classified + justified, drop this to 0 and tighten the gate.
    allowed_diff_bytes: int = 0
    metadata: dict[str, str] = field(default_factory=dict)
    # EMULATOR_BOOT only.  Forwarded to ``run_to_prompt`` verbatim, plus two
    # keys consumed here: ``expected_shr_hash`` (the golden) and ``image_env``
    # (an env var naming the image, so the gate is not pinned to one machine).
    # A behavioural gate is only meaningful alongside the conditions it was
    # taken under, so pin frames/determinism here rather than relying on
    # defaults -- the emitted hash is a function of the frame count.
    emulator_options: dict = field(default_factory=dict)

    # ISSUE-004: Proof-level label.  Defaults to INFRASTRUCTURE for
    # back-compat with scenarios predating the manifest; real reference-GS/OS
    # gates should opt into the appropriate higher level.
    proof_level: ProofLevel = ProofLevel.INFRASTRUCTURE

    def __post_init__(self) -> None:
        if self.allowed_diff_bytes < 0:
            raise ValueError(f"{self.name}: allowed_diff_bytes must be non-negative")
        if self.allowed_diff_bytes > 0 and self.proof_level is not ProofLevel.RATCHET:
            raise ValueError(
                f"{self.name}: scenarios with allowed_diff_bytes must use "
                "ProofLevel.RATCHET"
            )
        if self.proof_level is ProofLevel.BYTE_DIFF and self.allowed_diff_bytes != 0:
            raise ValueError(
                f"{self.name}: byte-diff proof scenarios cannot allow diff bytes"
            )
        if self.proof_level is ProofLevel.BEHAVIORAL and self.method is not CompareMethod.EMULATOR_BOOT:
            raise ValueError(
                f"{self.name}: behavioral proof scenarios must use emulator-boot"
            )

    def run(self) -> ScenarioResult:
        baseline_path = Path(self.baseline)
        candidate_path = Path(self.candidate)

        # Skip gracefully if either artifact is missing — M0.5 scenarios
        # may reference fixtures not present in a given checkout.
        if not baseline_path.exists() or not candidate_path.exists():
            if self.skip_if_missing:
                missing = []
                if not baseline_path.exists():
                    missing.append(f"baseline={self.baseline}")
                if not candidate_path.exists():
                    missing.append(f"candidate={self.candidate}")
                return ScenarioResult(
                    scenario_name=self.name,
                    method=self.method,
                    passed=True,  # skip counts as pass
                    skipped=True,
                    skip_reason="fixtures not present: " + ", ".join(missing),
                )
            return ScenarioResult(
                scenario_name=self.name,
                method=self.method,
                passed=False,
                summary="FAIL: required fixture missing",
                detail=f"baseline={self.baseline}, candidate={self.candidate}",
            )

        if self.method == CompareMethod.BINARY:
            return self._run_binary()
        if self.method == CompareMethod.OMF:
            return self._run_omf()
        if self.method == CompareMethod.DISK:
            return self._run_disk()
        if self.method == CompareMethod.EMULATOR_BOOT:
            return self._run_emulator_boot()
        return ScenarioResult(
            scenario_name=self.name,
            method=self.method,
            passed=False,
            summary=f"Unknown compare method: {self.method}",
        )

    def _run_binary(self) -> ScenarioResult:
        from .binary_compare import compare_binaries, format_region_report
        result = compare_binaries(self.baseline, self.candidate)
        if result.identical:
            passed = True
            summary = result.summary()
        elif self.allowed_diff_bytes > 0 and result.diff_byte_count <= self.allowed_diff_bytes:
            # Within the ratchet budget — pass, but tag so it's visible
            passed = True
            summary = (
                f"PASS (within diff budget): "
                f"{result.diff_byte_count} diff bytes "
                f"<= {self.allowed_diff_bytes} allowed "
                f"(first at 0x{result.first_diff_offset:X})"
            )
        elif self.allowed_diff_bytes > 0:
            # Diff grew beyond budget — regression
            passed = False
            summary = (
                f"FAIL: diff grew past budget — "
                f"{result.diff_byte_count} diff bytes > "
                f"{self.allowed_diff_bytes} allowed"
            )
        else:
            passed = False
            summary = result.summary()
        return ScenarioResult(
            scenario_name=self.name,
            method=self.method,
            passed=passed,
            summary=summary,
            detail=format_region_report(result),
        )

    def _run_omf(self) -> ScenarioResult:
        from .omf_compare import compare_omf_files, format_omf_report
        result = compare_omf_files(self.baseline, self.candidate)
        if result.identical:
            passed = True
        elif self.tolerance_expected_improvement and result.semantic_equal is True:
            passed = True
        else:
            passed = False
        return ScenarioResult(
            scenario_name=self.name,
            method=self.method,
            passed=passed,
            summary=f"OMF Compare: {result.classification()}",
            detail=format_omf_report(result, include_byte_detail=not passed),
        )

    def _run_disk(self) -> ScenarioResult:
        from .disk_compare import compare_disk_images, format_disk_report
        result = compare_disk_images(self.baseline, self.candidate)
        if result.error:
            return ScenarioResult(
                scenario_name=self.name,
                method=self.method,
                passed=False,
                summary=f"ERROR: {result.error}",
                detail=format_disk_report(result),
            )
        passed = (
            result.fully_identical if not self.tolerance_expected_improvement
            else result.filesystem_identical
        )
        return ScenarioResult(
            scenario_name=self.name,
            method=self.method,
            passed=passed,
            summary=result.summary(),
            detail=format_disk_report(result),
        )

    def _run_emulator_boot(self) -> ScenarioResult:
        from .emulator import EmulatorConfigError, GssquaredDriver, discover_emulators
        try:
            found = discover_emulators()
        except EmulatorConfigError as e:
            # A misconfigured override is an error, never a skip (INT-16).
            return ScenarioResult(
                scenario_name=self.name, method=self.method, passed=False,
                summary="emulator misconfigured", detail=str(e))
        if not found:
            return ScenarioResult(
                scenario_name=self.name,
                method=self.method,
                passed=True,  # skip when no emulator present
                skipped=True,
                skip_reason="no emulator detected on this system",
            )
        # Stub drivers report exit_reason='stub', which is neither pass nor
        # fail — a deliberate skip so CI-green does not require emulator
        # integration that has not landed for that particular emulator.
        driver_cls, _path = next(iter(found.values()))
        driver = driver_cls()

        opts = dict(self.emulator_options)
        expected_hash = opts.pop("expected_shr_hash", None)
        expected_identities = opts.pop("expected_identities", None)
        opts.pop("image_env", None)          # consumed by the registrant
        if isinstance(driver, GssquaredDriver):
            # The concrete SPIKE driver must know these obligations before it
            # decides whether to discard its raw output, and it alone can bind
            # them to the run's artifacts and identity line (LOOPA-09). Keep
            # the generic result check below for every other driver.
            if expected_hash:
                opts['expected_shr_hash'] = expected_hash
            if expected_identities:
                opts['expected_identities'] = expected_identities
        state = driver.run_to_prompt(self.candidate, **opts)

        if state.exit_reason == "stub":
            return ScenarioResult(
                scenario_name=self.name,
                method=self.method,
                passed=True,
                skipped=True,
                skip_reason=f"{state.emulator_name} driver is a stub",
            )

        tb = state.telemetry.get("tbtrace") or {}
        got_hash = state.telemetry.get("shr_hash")
        detail = (
            f"{state.error}\n"
            f"  shr_hash={got_hash} distinct={state.telemetry.get('shr_distinct')} "
            f"writes={state.telemetry.get('shr_writes')}\n"
            f"  toolbox: {tb.get('dispatches')} dispatches, "
            f"{tb.get('failures')} failing returns\n"
            f"  oracle: {(state.telemetry.get('oracle') or {}).get('path', '?')} sha256="
            f"{(state.telemetry.get('oracle') or {}).get('sha256', '?')[:16]}... "
            f"frames={(state.telemetry.get('preconditions') or {}).get('frames')}\n"
            f"  pins: {(state.telemetry.get('pins') or {}).get('line', 'absent')}"
        ).strip()
        pins = state.telemetry.get("pins") or {}
        identity = (f"; oracle exe={pins.get('exe')} build={pins.get('build')}"
                    if pins else "")

        if not state.success:
            return ScenarioResult(
                scenario_name=self.name, method=self.method, passed=False,
                summary=f"{state.emulator_name}: {state.exit_reason}", detail=detail)

        # A golden is only a gate if a mismatch is reported rather than
        # absorbed.  Note the hash is a function of the pinned frame count.
        if expected_hash and (not isinstance(got_hash, str) or not got_hash):
            return ScenarioResult(
                scenario_name=self.name, method=self.method, passed=False,
                summary=(f"{state.emulator_name}: missing SHR hash required "
                         f"to compare golden {expected_hash}"),
                detail=detail)
        if expected_hash and got_hash.upper() != expected_hash.upper():
            return ScenarioResult(
                scenario_name=self.name, method=self.method, passed=False,
                summary=(f"{state.emulator_name}: booted, but SHR hash "
                         f"{got_hash} != golden {expected_hash}"),
                detail=detail)

        return ScenarioResult(
            scenario_name=self.name,
            method=self.method,
            passed=True,
            summary=(f"{state.emulator_name}: {state.exit_reason}"
                     + (f", shr_hash={got_hash} matches golden (recomputed from "
                        f"spike_e1.bin)" if expected_hash else "")
                     + identity),
            detail=detail,
        )


# ---------------------------------------------------------------------------
# Registry + runner
# ---------------------------------------------------------------------------

_REGISTRY: list[Scenario] = []


def register(scenario: Scenario) -> Scenario:
    _REGISTRY.append(scenario)
    return scenario


def registered_scenarios() -> list[Scenario]:
    return list(_REGISTRY)


def run_scenario(scenario: Scenario) -> ScenarioResult:
    return scenario.run()


def run_all(verbose: bool = False) -> tuple[int, int, int]:
    """Run every registered scenario.

    Returns:
        (passed, failed, skipped) counts.
    """
    passed = failed = skipped = 0
    for scenario in _REGISTRY:
        result = scenario.run()
        if result.skipped:
            skipped += 1
            status = "SKIP"
        elif result.passed:
            passed += 1
            status = "PASS"
        else:
            failed += 1
            status = "FAIL"
        print(f"[{status}] {scenario.name}: {result.summary or result.skip_reason}")
        if verbose and result.detail:
            for line in result.detail.splitlines():
                print(f"    {line}")
    return passed, failed, skipped


def run_all_with_proof_summary(verbose: bool = False) -> dict:
    """Run every registered scenario and return a proof-level summary.

    Addresses ISSUE-004: the plain pass/fail/skip triple doesn't
    distinguish "2 passed, 1 was infrastructure self-test + 1 was
    ratchet" from "2 passed, 1 byte-diff + 1 behavioral" — both look
    the same at the top level.  Downstream acceptance-grade gates need
    the richer accounting.

    Returns a dict like::

        {
            "passed": 2, "failed": 0, "skipped": 0,
            "by_proof_level": {
                "infrastructure": {"pass": 1, "fail": 0, "skip": 0},
                "byte-diff":      {"pass": 1, "fail": 0, "skip": 0},
                ...
            },
            "scenarios": [ScenarioResult, ...],
        }
    """
    totals = {"passed": 0, "failed": 0, "skipped": 0}
    by_level: dict = {}
    for lvl in ProofLevel:
        by_level[lvl.value] = {"pass": 0, "fail": 0, "skip": 0}
    scenario_results = []

    for scenario in _REGISTRY:
        result = scenario.run()
        lvl = scenario.proof_level.value
        if result.skipped:
            totals["skipped"] += 1
            by_level[lvl]["skip"] += 1
            status = "SKIP"
        elif result.passed:
            totals["passed"] += 1
            by_level[lvl]["pass"] += 1
            status = "PASS"
        else:
            totals["failed"] += 1
            by_level[lvl]["fail"] += 1
            status = "FAIL"
        print(f"[{status}][{lvl}] {scenario.name}: {result.summary or result.skip_reason}")
        if verbose and result.detail:
            for line in result.detail.splitlines():
                print(f"    {line}")
        scenario_results.append(result)

    totals["by_proof_level"] = by_level
    totals["scenarios"] = scenario_results
    return totals
