"""Emulator driver abstraction.

M0.5 ships with stub implementations + discovery.  Concrete drivers
for GSplus, KEGS, and MAME-apple2gs plug in as they're implemented.

The contract each driver satisfies:
  1. detect() — is this emulator available on the current system?
  2. run_to_prompt(disk_image, timeout) — boot + wait for the shell
     prompt, return a snapshot of emulator state
  3. capture_state(snapshot) — extract comparable fields: screen
     contents, memory ranges, file-system state after boot

Per the methodology's leg 8 (community feedback loop), M0.5
intentionally doesn't bundle a full corpus-running framework.  One
driver's discovery + stub is enough to unblock M1's behavioral-test
scaffolding; concrete run-to-prompt implementations arrive as the
ecosystem + team bandwidth support them.
"""

from __future__ import annotations

import json
import os
import re
import shutil
from abc import ABC, abstractmethod
from dataclasses import dataclass, field
from pathlib import Path
from typing import Optional


def _made_no_progress(m_distinct, m_writes, dispatches: int) -> bool:
    """True when three independent signals all say the guest did nothing.

    Ledger INT-15.  Deliberately conservative -- every available signal must
    agree, so a run that did *anything* is never called truncated.  A missing
    signal is not evidence of absence. An incomplete observation cannot prove
    no progress, but it cannot establish progress either.
    """
    if m_distinct is None or m_writes is None:
        return False
    # distinct<=2 is the untouched cold-boot fill pattern (CC CC 00 00).
    return (int(m_distinct.group(1)) <= 2
            and int(m_writes.group(1)) == 0
            and dispatches == 0)


def _observed_progress(m_distinct, m_writes, dispatches: int) -> bool:
    """Require a changed guest signal, rather than a telemetry field's presence."""
    return ((m_distinct is not None and int(m_distinct.group(1)) > 2)
            or (m_writes is not None and int(m_writes.group(1)) > 0)
            or dispatches > 0)


REQUIRE_ENV = "ROSETTA_REQUIRE_GSSQUARED"


def require_gssquared() -> bool:
    """True when ``ROSETTA_REQUIRE_GSSQUARED`` turns a missing oracle into a failure.

    Ledger LOOPA-09 (audit A36/A47).  One parser for every gssquared gate: the
    scripts used to disagree (one honoured only the exact string "1"), so
    ``=true`` made some gates strict and left another skipping.
    """
    return os.environ.get(REQUIRE_ENV, "").strip().lower() not in ("", "0", "no", "false", "off")


# ---------------------------------------------------------------------------
# Evidence a transcript cannot forge.  Ledger LOOPA-09 / LOOPX-01 / INT-16.
#
# A verdict read from stdout is a verdict any process can print (audit A41: a
# six-line printf fake passed the behavioural boot gate).  These helpers bind a
# run to what the real emulator leaves behind and to the file that was
# launched:
#   * the `A2GSPU PINS:` line's exe= is the house-FNV of the running
#     executable (a2gspu_pins.hpp); recomputing it over the file we launched
#     ties the transcript to that file;
#   * spike_e1.bin and its .meta.json land in A2GSPU_OUT_DIR; their content and
#     file hashes are recomputed here over the documented byte ranges and must
#     agree with the meta, with stdout's `SPIKE E1: ... hash=` and, when the
#     caller has one, with the golden.
# ---------------------------------------------------------------------------

HOUSE_FNV_BASIS = 1469598103934665603   # house_fnv.hpp
HOUSE_FNV_PRIME = 1099511628211
_FNV_MASK = (1 << 64) - 1
E1_SHR_WINDOW = (0x2000, 0xA000)        # "file bytes $2000-$9FFF (the SHR window)"


def house_fnv64(data: bytes, h: int = HOUSE_FNV_BASIS) -> int:
    """FNV-1a-64 exactly as the fork computes it (house_fnv.hpp)."""
    prime, mask = HOUSE_FNV_PRIME, _FNV_MASK
    for b in data:
        h = ((h ^ b) * prime) & mask
    return h


_FNV_FILE_CACHE: dict = {}


def house_fnv64_file(path: Path) -> int:
    path = Path(path).resolve()
    st = path.stat()
    key = (str(path), st.st_size, st.st_mtime_ns)
    if key not in _FNV_FILE_CACHE:
        h = HOUSE_FNV_BASIS
        with open(path, "rb") as fh:
            for chunk in iter(lambda: fh.read(1 << 20), b""):
                h = house_fnv64(chunk, h)
        _FNV_FILE_CACHE[key] = h
    return _FNV_FILE_CACHE[key]


def remember_house_fnv64_file(path: Path, value: int) -> None:
    """Record a house_fnv64_file() result this process already knows.

    For a harness that hashed a file in a parent process and runs the real
    CLI in a child: the child need not re-hash a multi-megabyte file in pure
    Python (external audit 2026-12-17, EXT-05 -- ctest_coverage_gate re-hashed
    the 6.8 MB Python executable in every child and ran 34 s against its 30 s
    TIMEOUT on a 2-core box).  The entry is keyed on the file's resolved path,
    size and mtime_ns exactly as the cache is, so it only answers for the file
    as it was when stat'ed here; any change re-hashes.  In-process only: no
    environment variable or file can seed it.
    """
    path = Path(path).resolve()
    st = path.stat()
    _FNV_FILE_CACHE[(str(path), st.st_size, st.st_mtime_ns)] = int(value)


def parse_pins(text: str) -> Optional[dict]:
    """The emulator's `A2GSPU PINS:` identity line, as a dict (verbatim in 'line')."""
    m = re.search(r"^A2GSPU PINS: (.*)$", text or "", re.M)
    if not m:
        return None
    fields: dict = {"line": m.group(0).strip()}
    for token in m.group(1).split():
        key, sep, value = token.partition("=")
        if sep:
            fields[key] = value
    if "build" in fields:
        fields["build"] = fields["build"].replace("(configure-time)", "")
    return fields


_GSDIAG_INT = {"rc": 10, "brk": 10, "scb": 10, "warnings": 10, "cycles": 10,
               "insns": 10, "stores": 10, "gsos_err": 16}


def parse_gsdiag(text: str) -> Optional[dict]:
    """The LAST `GSDIAG:` verdict line, every key=value field (LOOPX-02 item 4).

    iigs_diag.hpp:334 prints status rc gate gsos_err brk scb hash warnings
    cycles, then insns stores run when the progress taps are armed, then any
    extras.  The old regex stopped at hash= and dropped the rest.  Numeric
    fields become ints; hash and run stay hex strings; 'line' is verbatim.
    """
    lines = re.findall(r"^GSDIAG: .*$", text or "", re.M)
    if not lines:
        return None
    line = lines[-1].strip()
    fields: dict = {"line": line}
    for key, value in re.findall(r"(\w+)=(\S+)", line):
        base = _GSDIAG_INT.get(key)
        if base:
            try:
                fields[key] = int(value.lstrip("$"), base)
                continue
            except ValueError:
                pass
        fields[key] = value
    return fields


def pins_identity_problem(pins: Optional[dict], exe_path: Path) -> Optional[str]:
    """None when the PINS line describes the executable that was launched."""
    if not pins:
        return ("the emulator printed no `A2GSPU PINS:` identity line, so nothing "
                "ties this transcript to a run of the launched executable")
    claimed = pins.get("exe", "")
    if not re.fullmatch(r"[0-9A-Fa-f]{16}", claimed):
        return f"the PINS line carries no executable hash (exe={claimed or '?'})"
    actual = house_fnv64_file(exe_path)
    if int(claimed, 16) != actual:
        return (f"the PINS line says exe={claimed.upper()} but the launched file "
                f"{exe_path} hashes to {actual:016X}: the transcript does not "
                f"describe the executable that was run")
    return None


def read_e1_artifact(out_dir: Path, text: str) -> tuple[Optional[bytes], dict, Optional[str]]:
    """Read and independently verify spike_e1.bin + .meta.json from a private OUT_DIR.

    Returns (blob, meta, problem); problem is None only when the file exists,
    its meta exists, both hashes recompute to the meta's values over the
    documented ranges, and stdout's `SPIKE E1: ... hash=` names the same value.
    """
    import json
    e1 = Path(out_dir) / "spike_e1.bin"
    meta_path = Path(out_dir) / "spike_e1.bin.meta.json"
    if not e1.is_file() or not meta_path.is_file():
        return None, {}, (f"the emulator wrote no spike_e1.bin/.meta.json into its "
                          f"private A2GSPU_OUT_DIR ({out_dir}); no run produced "
                          f"the reported state")
    try:
        blob = e1.read_bytes()
        meta = json.loads(meta_path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        return None, {}, f"cannot read the spike_e1 artifact: {e}"
    if meta.get("schema") != "a2artifact-v1" or meta.get("format") != "megaii-e1-64k-v1":
        return None, meta, (f"spike_e1.bin.meta.json has schema={meta.get('schema')!r} "
                            f"format={meta.get('format')!r}; expected a2artifact-v1 / "
                            f"megaii-e1-64k-v1")
    if len(blob) != 0x10000 or meta.get("bytes") != len(blob):
        return None, meta, (f"spike_e1.bin is {len(blob)} bytes, meta says "
                            f"{meta.get('bytes')}; expected 65536")
    lo, hi = E1_SHR_WINDOW
    if "$2000-$9FFF" not in str(meta.get("content_hash_covers", "")):
        return None, meta, ("spike_e1.bin.meta.json no longer documents its content "
                            f"hash as covering $2000-$9FFF: {meta.get('content_hash_covers')!r}")
    content = house_fnv64(blob[lo:hi])
    whole = house_fnv64(blob)
    try:
        meta_content = int(str(meta.get("content_hash")), 16)
        meta_file = int(str(meta.get("file_hash")), 16)
    except ValueError:
        return None, meta, "spike_e1.bin.meta.json carries no parseable hashes"
    if content != meta_content or whole != meta_file:
        return None, meta, (f"spike_e1.bin does not hash to its meta: content "
                            f"{content:016X} vs {meta_content:016X}, file "
                            f"{whole:016X} vs {meta_file:016X}")
    m = re.search(r"SPIKE E1:.*?hash=([0-9A-Fa-f]{16})", text or "")
    if not m or int(m.group(1), 16) != content:
        return None, meta, (f"stdout's SPIKE E1 hash ({m.group(1) if m else 'absent'}) "
                            f"does not match the artifact's recomputed {content:016X}")
    meta["recomputed_content_hash"] = f"{content:016X}"
    return blob, meta, None


GSOS_QUIT = 0x2029              # QuitGS
SANE_SHUTDOWN = 0x030A          # SANEShutDown, crt0's last call before QuitGS
CRT0_QUIT_DELTA = 5             # `JSL $E10000` (4) + `PLA` (1): stdlib/runtime/crt0.s
LOADER_BANNER = "<-- SYSTEM/LOADER ERROR"


def read_callstream(path: Path) -> Optional[list[dict]]:
    """The fork's A2GSPU_CALLSTREAM NDJSON, or None when absent/unreadable."""
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return None
    records = []
    for line in text.splitlines():
        line = line.strip()
        if not line:
            continue
        try:
            rec = json.loads(line)
        except ValueError:
            return None                  # a torn stream is not evidence
        if isinstance(rec, dict) and rec.get("ev") in ("c", "r"):
            records.append(rec)
    return records


def crt0_exit_explains_fault(records: Optional[list[dict]], out: str,
                             gsdiag_status: str, gsos_err: int, brk: int
                             ) -> tuple[Optional[dict], str]:
    """Do GSDIAG's GS/OS errors all come AFTER the program exited through crt0?

    Ledger LOOPA-12, audit A38.  crt0.s ends main with SANEShutDown and then
    an inline QuitGS (pathname NULL: "return to the launcher").  On an image
    whose SYSTEM/START is that program there is no launcher to return to, and
    the code GS/OS runs next makes stack-entry calls that fail ($0011, $0061,
    $004F).  GSDIAG keeps the last such error for the whole run, so a program
    that computed its result and exited correctly ended status=GSOS_ERROR and
    the driver called it crashed.

    Returns (exit_info, "") when every failing stack-entry return follows the
    program's own crt0 exit and the fork's banners are exactly those returns;
    otherwise (None, reason).  The exit is recognised by its code shape, not
    by "some QuitGS happened": the boot path makes its own QuitGS before the
    program starts, so a program that fails BEFORE exiting must stay crashed.
    """
    if gsdiag_status.upper() != "GSOS_ERROR" or brk:
        return None, "not a GS/OS-error-only verdict"
    if records is None:
        return None, "no A2GSPU_CALLSTREAM evidence"
    exit_at = None
    exit_info = None
    for i, rec in enumerate(records):
        if not (rec["ev"] == "c" and rec.get("kind") == 1 and rec.get("gsos") == GSOS_QUIT):
            continue
        # The previous call at the SAME nesting level must be crt0's
        # SANEShutDown from CRT0_QUIT_DELTA bytes earlier, and have succeeded.
        # (SANEShutDown makes its own nested tool calls, so "the previous
        # call record" is not it; walk back balancing returns against calls.)
        if i == 0 or records[i - 1]["ev"] != "r":
            continue                     # QuitGS must follow a completed call
        sd_ret = records[i - 1]
        depth, prev_call = 0, None
        for j in range(i - 1, -1, -1):
            depth += 1 if records[j]["ev"] == "r" else -1
            if depth == 0:
                prev_call = j
                break
        if prev_call is None:
            continue
        sd = records[prev_call]
        if (sd.get("kind") == 0 and sd.get("word") == SANE_SHUTDOWN
                and sd_ret.get("kind") == 0 and sd_ret.get("word") == SANE_SHUTDOWN
                and rec.get("caller", -1) - sd.get("caller", -1) == CRT0_QUIT_DELTA
                and not sd_ret.get("carry")):
            exit_at = i
            exit_info = {"quit_frame": rec.get("frame"), "quit_cycles": rec.get("cycles"),
                         "quit_caller": f"${rec.get('caller', 0):06X}", "quit_seq": rec.get("seq")}
    if exit_at is None:
        return None, "no crt0 exit (SANEShutDown then QuitGS) in the call stream"
    errors = [(i, r) for i, r in enumerate(records)
              if r["ev"] == "r" and r.get("kind") == 2 and r.get("carry")]
    before = [r for i, r in errors if i < exit_at]
    if before:
        return None, (f"{len(before)} failing GS/OS return(s) before the program "
                      f"exited (first err=${before[0].get('err', 0):04X})")
    after = [r for _i, r in errors]
    banners = out.count(LOADER_BANNER)
    other = len(re.findall(r"LOADER ERROR|SYSTEM ERROR", out)) - banners
    if not after:
        return None, "GSDIAG reports GSOS_ERROR but the call stream has no failing return"
    if banners != len(after) or other:
        return None, (f"{banners} loader banner(s) and {other} other error line(s) "
                      f"for {len(after)} recorded failing return(s)")
    if after[-1].get("err") != gsos_err:
        return None, (f"GSDIAG gsos_err=${gsos_err:04X} is not the last post-exit "
                      f"error ${after[-1].get('err', 0):04X}")
    exit_info["post_exit_gsos_errors"] = [
        {"call": f"${r.get('gsos', 0):04X}", "err": f"${r.get('err', 0):04X}",
         "frame": r.get("frame")} for r in after]
    return exit_info, ""


class EmulatorConfigError(RuntimeError):
    """The emulator is configured wrongly, as opposed to being absent.

    Ledger INT-16.  Absence is a legitimate skip; misconfiguration is not, and
    conflating the two is how a mistyped override silently re-selected a
    different binary while the harness still reported PASS.
    """


@dataclass
class EmulatorState:
    """Snapshot of emulator state after a run."""
    emulator_name: str
    screen_text: str = ""             # Apple II text screen contents
    memory_regions: dict[str, bytes] = field(default_factory=dict)  # {name: bytes}
    # "prompt-reached" / "exited" / "timeout" / "crashed" / "stub" / ...
    # "exited": the program returned through crt0's QuitGS and every GS/OS
    # error in the run came after that (LOOPA-12, telemetry["program_exit"]).
    exit_reason: str = ""
    elapsed_seconds: float = 0.0
    error: str = ""
    telemetry: dict[str, object] = field(default_factory=dict)

    @property
    def success(self) -> bool:
        return self.exit_reason in ("prompt-reached", "exited")


class EmulatorDriver(ABC):
    """Abstract driver for an Apple IIgs emulator.

    Concrete drivers (GSplusDriver, KegsDriver, MameDriver) implement
    the run_to_prompt + capture contracts.  Drivers should be
    side-effect-free at import time so discover_emulators() is cheap.
    """

    name: str = "abstract"

    @classmethod
    @abstractmethod
    def detect(cls) -> Optional[str]:
        """Return the absolute path to the emulator binary if present,
        else None.  Should consult PATH + common install locations."""

    @abstractmethod
    def run_to_prompt(
        self,
        disk_image: str | Path,
        timeout_seconds: int = 60,
        capture_memory: Optional[list[tuple[int, int]]] = None,
    ) -> EmulatorState:
        """Boot the image, wait for the GS/OS Finder or ProDOS prompt,
        then return a state snapshot.

        Args:
            disk_image: Path to a bootable disk image (2IMG/PO/WOZ).
            timeout_seconds: Give up after this many seconds.
            capture_memory: Optional list of (start_addr, length) memory
                regions to capture at prompt-reached time.

        Returns:
            EmulatorState with exit_reason populated.
        """


# ---------------------------------------------------------------------------
# Concrete drivers (stubs for M0.5; real implementations land later)
# ---------------------------------------------------------------------------

class GssquaredDriver(EmulatorDriver):
    """Our fully-instrumented gssquared fork — the PREFERRED driver.

    Unlike the third-party stubs below, this drives the emulator we own and
    instrument (see gssquared/Docs/CLOSED_LOOP_INTEGRATION.md). It boots an
    image headless via the deterministic A2GSPU spike and reads the machine
    state back from the spike's telemetry, so the closed loop actually closes
    on our own tool rather than a foreign emulator we cannot control.

    Launch gotcha (Windows): GSSquared.exe is built with the msys2/ucrt64
    toolchain and dies with 0xC0000135 (STATUS_DLL_NOT_FOUND) unless the
    ucrt64 runtime DLLs are on PATH — detect()/spawn prepend them.
    """

    name = "gssquared"

    # Where to look for the emulator, in order.  Ledger INT-09.
    #
    # This used to be two absolute paths on one machine, so the loop ran
    # "elsewhere" only in the sense that the fallbacks failed cleanly.  A
    # sibling checkout -- the normal layout, since the two repositories are
    # developed together -- now resolves with no configuration at all.  The
    # absolute paths remain last, and are explicitly one machine's layout
    # rather than a contract.
    _REPO_ROOT = Path(__file__).resolve().parents[2]

    @classmethod
    def _candidate_paths(cls):
        exe = "GSSquared.exe" if os.name == "nt" else "GSSquared"
        for rel in ("gssquared-fork", "gssquared", "../gssquared-fork"):
            # resolve() so the path that lands in telemetry is canonical
            yield (cls._REPO_ROOT.parent / rel / "build" / exe).resolve()

    # Pinned frame budget for deterministic (golden-gate) runs.  Fixed — NOT
    # scaled by the wall-clock timeout — so the same guest instant is sampled
    # every run and the captured SHR hash is byte-reproducible.
    _DETERMINISTIC_FRAMES = 600
    # Frozen RTC epoch for deterministic runs (kills GS/OS clock-driven drift).
    _DETERMINISTIC_FAKETIME = 1000000000
    # LOOPX-02 item 3: what every SPIKE run starts from, stated rather than
    # inherited from the cwd.  See run_to_prompt.
    _SPIKE_PINS = {"A2GSPU_BRAM": "default", "A2GSPU_RAMDISK": "1",
                   "A2GSPU_NO_WRITEBACK": "1", "A2GSPU_PACE": "fast"}
    _EXTRA_ENV_ALLOWED = frozenset({"A2GSPU_SYMBOLS", "A2GSPU_SYM_BASE",
                                    "A2GSPU_EXPECT_RUN"})

    # Apple II text-screen row bases are non-linear: rows interleave in groups
    # of 8.  Screen holes ($78-$7F of each 128-byte group) are not screen memory
    # and are never visited.
    @staticmethod
    def _row_offset(row: int) -> int:
        return (row & 7) * 0x80 + (row >> 3) * 0x28

    @staticmethod
    def _decode_char(value: int) -> str:
        """One screen byte -> one printable character.

        Ledger INT-18.  The old `value & 0x7f` silently dropped inverse and
        flashing text: those live at $00-$3F, which masks to control codes and
        rendered as spaces.  A IIgs menu bar and every selected item are
        inverse, so the most interesting text on the screen was the text most
        reliably lost.  $00-$3F maps to $40-$7F (upper case), $40-$7F is
        flashing, $80+ is normal.
        """
        v = value & 0x7F
        if v < 0x20:
            v += 0x40
        return chr(v) if 0x20 <= v < 0x7F else " "

    @classmethod
    def _decode_text_page(cls, blob: bytes) -> tuple[str, str]:
        """Render GSquared's 2KB TEXTDUMP; return (text, mode).

        TEXTDUMP is a memory artifact -- main $0400-$07FF followed by aux --
        not an encoded text file.  Its hash is preserved separately as
        telemetry; this rendering exists to give an agent a compact,
        human-readable view.

        Ledger INT-18: the old renderer read the main half only, so an
        80-column screen decoded to every other character -- measured, a boot
        banner came out as "       ApeIg" instead of "Apple IIgs".  In 80-column
        mode aux holds the even columns and main the odd ones.  Nothing in the
        blob records which mode the machine was in, so both are rendered and the
        one with more printable content wins; the choice is returned so the
        caller can report it rather than leaving it implicit.
        """
        if len(blob) < 0x400:
            return "", "none"

        def render(width: int) -> list[str]:
            rows = []
            for row in range(24):
                off = cls._row_offset(row)
                if width == 40:
                    cells = [cls._decode_char(b) for b in blob[off:off + 40]]
                else:
                    cells = []
                    for i in range(40):
                        # aux = even columns, main = odd columns
                        if off + i < 0x400 and 0x400 + off + i < len(blob):
                            cells.append(cls._decode_char(blob[0x400 + off + i]))
                            cells.append(cls._decode_char(blob[off + i]))
                rows.append("".join(cells).rstrip())
            return rows

        def score(rows: list[str]) -> int:
            return sum(1 for r in rows for c in r if c != " ")

        r40 = render(40)
        r80 = render(80) if len(blob) >= 0x800 else []
        rows, mode = (r80, "80col") if score(r80) > score(r40) else (r40, "40col")
        while rows and not rows[-1]:
            rows.pop()
        return "\n".join(rows), mode

    @classmethod
    def detect(cls) -> Optional[str]:
        """Locate the emulator, distinguishing *absent* from *misconfigured*.

        Ledger INT-16.  Returning None must mean "no emulator on this machine",
        which callers legitimately treat as a skip.  A *set* but unresolvable
        ``ROSETTA_EMULATOR_GSSQUARED`` is a different thing entirely -- an
        operator mistake -- and silently falling through to the hard-coded
        default meant a typo re-selected one specific machine's binary while the
        harness still reported PASS.  So that case raises instead of skipping.
        """
        env = os.environ.get("ROSETTA_EMULATOR_GSSQUARED")
        if env:
            problem = cls._executable_problem(Path(env))
            if problem is None:
                return env
            raise EmulatorConfigError(
                f"ROSETTA_EMULATOR_GSSQUARED is set to {env!r}, which {problem}. "
                f"Refusing to fall back to a default binary: a gate would then be "
                f"measuring an emulator the operator did not choose. "
                f"Unset it to auto-detect, or point it at GSSquared.exe.")
        for candidate in cls._candidate_paths():
            if cls._executable_problem(candidate) is None:
                return str(candidate)
        for exe in ("GSSquared", "GSSquared.exe"):
            path = shutil.which(exe)
            if path:
                return path
        return None

    @staticmethod
    def _executable_problem(path: Path) -> Optional[str]:
        """Validate a candidate without launching it or requiring a boot image."""
        if not path.is_file():
            return "is not a file"
        if os.name == "nt":
            # Windows access(X_OK) does not check whether CreateProcess can
            # load the file. Ask the native loader about the executable header;
            # a text file renamed .exe must not become an optional-input skip.
            import ctypes
            from ctypes import wintypes
            get_type = ctypes.WinDLL("kernel32", use_last_error=True).GetBinaryTypeW
            get_type.argtypes = (wintypes.LPCWSTR, ctypes.POINTER(wintypes.DWORD))
            get_type.restype = wintypes.BOOL
            binary_type = wintypes.DWORD()
            if not get_type(str(path.resolve()), ctypes.byref(binary_type)):
                return ("is not a loadable Windows executable "
                        f"(GetBinaryTypeW error {ctypes.get_last_error()})")
            if binary_type.value not in (0, 6):  # SCS_32BIT_BINARY / SCS_64BIT_BINARY
                return ("is not a native Windows executable "
                        f"(binary type {binary_type.value})")
        elif not os.access(path, os.X_OK):
            return "does not have executable permission"
        return None

    @staticmethod
    def _oracle_identity(exe_path: Path) -> dict:
        """Pinnable identity for the emulator binary (ledger INT-16).

        A gate whose oracle can be rebuilt underneath it changes meaning
        silently.  Recording size/mtime/digest lets a stored golden say which
        emulator produced it, so a mismatch is reported rather than absorbed.
        """
        import hashlib
        try:
            st = exe_path.stat()
            h = hashlib.sha256()
            with open(exe_path, "rb") as fh:
                for chunk in iter(lambda: fh.read(1 << 20), b""):
                    h.update(chunk)
            return {"path": str(exe_path.resolve()), "bytes": st.st_size,
                    "mtime": int(st.st_mtime), "sha256": h.hexdigest()}
        except OSError as e:
            return {"path": str(exe_path), "error": str(e)}

    @staticmethod
    def _image_digest(image: Path) -> Optional[str]:
        """SHA-256 of the booted image, so a golden records what it booted."""
        import hashlib
        try:
            h = hashlib.sha256()
            with open(image, "rb") as fh:
                for chunk in iter(lambda: fh.read(1 << 20), b""):
                    h.update(chunk)
            return h.hexdigest()
        except OSError:
            return None

    # Disk-image geometry, by container.  (min_size, must_be_multiple_of)
    _IMAGE_GEOMETRY = {
        ".po":  (143360, 512), ".hdv": (143360, 512), ".img": (143360, 512),
        ".2mg": (143360 + 64, 1), ".do": (143360, 256), ".dsk": (143360, 256),
        ".nib": (232960, 1), ".woz": (1536, 1),
    }
    _IMAGE_MAGIC = {".2mg": (b"2IMG",), ".woz": (b"WOZ1", b"WOZ2")}

    @classmethod
    def _validate_disk_image(cls, image: Path) -> Optional[str]:
        """Return an error string if this cannot be a bootable image.

        Ledger INT-22.  The emulator validates nothing: ``mount_media``'s return
        value is discarded and ``identify_media`` performs no existence or size
        check, so a zero-byte, truncated, garbage or wrong-format file mounts as
        an empty block device and the guest simply sits there -- reported as
        ``GSDIAG: status=OK``.  Worse, the resulting hash is byte-identical to a
        legitimate short run, so even a golden-hash gate cannot always separate
        them.  Checking existence (which this driver already did) is not enough;
        a build step that emitted a truncated .po propagated into a green test.

        Deliberately conservative: it rejects what cannot possibly work rather
        than trying to prove an image good.  Verified against 74 real ProDOS
        images, all of which pass.
        """
        ext = image.suffix.lower()
        if ext not in cls._IMAGE_GEOMETRY:
            return (f"unsupported disk-image type {ext!r} ({image.name}); "
                    f"expected one of {', '.join(sorted(cls._IMAGE_GEOMETRY))}")
        try:
            size = image.stat().st_size
        except OSError as e:
            return f"cannot stat disk image {image}: {e}"
        if size == 0:
            return f"disk image is empty (0 bytes): {image}"
        min_size, multiple = cls._IMAGE_GEOMETRY[ext]
        if size < min_size:
            return (f"disk image is too small to be a {ext} volume: "
                    f"{size} bytes, minimum {min_size} ({image})")
        if multiple > 1 and size % multiple:
            return (f"disk image size {size} is not a multiple of {multiple} "
                    f"for {ext} ({image}) -- truncated?")
        try:
            with open(image, "rb") as fh:
                head = fh.read(4)
                magic = cls._IMAGE_MAGIC.get(ext)
                if magic and head not in magic:
                    return (f"{ext} image does not carry its magic "
                            f"({head!r}, expected one of {magic}): {image}")
                # ProDOS-order block images: block 2 is the volume directory key
                # block, whose storage_type nibble is $F.  This is what separates
                # a correctly-sized garbage file from a real volume.
                if ext in (".po", ".hdv", ".img") and size >= 0x600:
                    fh.seek(0x404)
                    b = fh.read(1)
                    if not b or (b[0] >> 4) != 0xF:
                        return (f"no ProDOS volume directory at block 2 "
                                f"(byte $404 = ${b.hex() if b else '--'}, expected "
                                f"high nibble $F): {image} is not a bootable "
                                f"ProDOS-order image")
        except OSError as e:
            return f"cannot read disk image {image}: {e}"
        return None

    @classmethod
    def _spawn_env(cls) -> dict:
        """Child env with the ucrt64 runtime DLLs prepended to PATH.

        Ledger LOOP-04 / INT-isolation: strip inherited ``A2GSPU_*`` guest
        knobs so a prior closed-loop session (e.g. LOOP-01 ``A2GSPU_ASSERT`` /
        ``A2GSPU_RUN_BIN`` left in the agent shell) cannot poison an unrelated
        boot or value-harness launch.  Host-only ``A2GSPU_UCRT_BIN`` is kept.
        Callers then set the knobs this run actually needs.

        Ledger TST-25: every launch from the harness is headless.  `-n` only
        makes the fork's window unfocusable and sends it to the back of the
        z-order (videosystem.cpp); the window is still shown, so each test
        boot put an "Apple IIgs" window on the desktop.  SDL's own `offscreen`
        video driver creates no window at all.  The fork then renders with its
        software renderer.  Guest state, telemetry and screenshots come from
        the emulator, not the screen.
        """
        env = dict(os.environ)
        keep_ucrt = env.get("A2GSPU_UCRT_BIN")
        for key in list(env):
            if key.startswith("A2GSPU_"):
                del env[key]
        if keep_ucrt:
            env["A2GSPU_UCRT_BIN"] = keep_ucrt
        if os.name == "nt":
            candidates = []
            if env.get("A2GSPU_UCRT_BIN"):
                candidates.append(Path(env["A2GSPU_UCRT_BIN"]))
            if env.get("MSYS2_ROOT"):
                candidates.append(Path(env["MSYS2_ROOT"]) / "ucrt64" / "bin")
            candidates.append(Path("C:/msys64/ucrt64/bin"))
            runtime = next((p for p in candidates if p.is_dir()), None)
            if runtime:
                env["PATH"] = str(runtime) + os.pathsep + env.get("PATH", "")
        env["SDL_VIDEO_DRIVER"] = "offscreen"   # TST-25: no window, by intent
        return env

    def run_to_prompt(
        self,
        disk_image: str | Path,
        timeout_seconds: int = 60,
        capture_memory: Optional[list[tuple[int, int]]] = None,
        *,
        deterministic: bool = False,
        seed: int = 1,
        frames: Optional[int] = None,
        faketime: Optional[int] = None,
        require_progress: bool = True,
        max_tool_errors: Optional[int] = None,
        expected_shr_hash: Optional[str] = None,
        expected_identities: Optional[list] = None,
        extra_env: Optional[dict] = None,
        strict: bool = True,
        allowed_warnings: Optional[int] = None,
        asserts: Optional[list[str]] = None,
    ) -> EmulatorState:
        """Boot the image headless via the A2GSPU spike and snapshot state.

        Parallel-safe: every invocation gets a UNIQUE working/output directory
        (``tempfile.mkdtemp``) that is both the child's cwd and its
        ``A2GSPU_OUT_DIR``.  The spike writes its fixed-name artifacts
        (``spike_e1.bin`` / ``spike_frame.bmp`` / textdump) into that private
        dir, so N concurrent runs never clobber each other's outputs.  ROMs and
        other resources load relative to the EXE (SDL base path), not cwd, so
        relocating cwd is safe.  Completed runs remove the dir; a wall-clock
        timeout retains it and publishes its path in telemetry["diagnostics"].

        Determinism: with ``deterministic=True`` the run pins ``A2GSPU_SEED``
        (cold-boot SP entropy), a frozen ``A2GSPU_FAKETIME`` (RTC), and a FIXED
        ``A2GSPU_SPIKE_FRAMES`` count that is NOT scaled by ``timeout_seconds``
        — so the same guest instant is sampled every run and the captured
        ``shr_hash`` is byte-reproducible run-to-run (usable as a golden gate).
        The default (``deterministic=False``) keeps the timeout-scaled frame
        budget for boot-to-verdict runs.

        Args:
            deterministic: Pin seed/faketime/frames for a byte-reproducible run.
            seed: A2GSPU_SEED value used when ``deterministic`` (default 1).
            frames: Explicit A2GSPU_SPIKE_FRAMES override; when given it wins in
                either mode.  Otherwise deterministic uses a fixed default and
                boot-to-verdict scales with ``timeout_seconds``.
            faketime: A2GSPU_FAKETIME epoch used when ``deterministic``; defaults
                to a fixed frozen epoch.
            require_progress: Refuse to call a run successful when the guest
                demonstrably did nothing (ledger INT-15).  Pass False only when
                a non-booting run is the point of the test.
            max_tool_errors: When given, a run whose failing toolbox-return count
                exceeds this is ``exit_reason="tool-errors"`` (ledger INT-11).
                A healthy Finder boot measures 62, so this is a pinned baseline,
                not a "must be zero" check.
            expected_shr_hash: Optional golden obligation from the caller. Check
                it before success cleanup so a missing/mismatched observation
                retains the same raw evidence as other failures.  With a golden,
                stdout is not trusted on its own (ledger LOOPA-09, audit A41):
                the run must also print a PINS line whose exe= is the house-FNV
                of the launched file, and write spike_e1.bin + .meta.json into
                its private OUT_DIR whose recomputed SHR-window hash equals the
                golden.  A transcript-only fake fails both.
            expected_identities: Optional list of accepted oracle identities
                stored beside the golden, each a dict of PINS fields
                (``pins_exe``, ``rom``, ``build``).  A run whose PINS match none
                is ``exit_reason="identity-mismatch"`` -- re-bless needed, never
                a pass (INT-16's acceptance criterion).
            extra_env: A2GSPU_* knobs for this run, limited to
                ``_EXTRA_ENV_ALLOWED`` (symbols, EXPECT_RUN); the pins below
                are not caller-overridable.  An empty value is passed through.
            strict: Run under A2GSPU_STRICT=1 (the default): any emulator
                WARNING exits 3, reported as ``exit_reason="strict-warning"``
                with GSDIAG's warnings= count -- never as a crash.
            allowed_warnings: A scenario that expects warnings declares how
                many; STRICT is then unset and GSDIAG's warnings= must not
                exceed this.

        ``asserts`` (LOOPA-12 / A40) is a value obligation: a non-empty list of
        A2GSPU_ASSERT clauses such as ``"peek:E11E00==$EA"``, joined with ``;``.
        Success then also needs the fork's ``IIGS ASSERT: N checks -> ALL PASS``
        with N equal to len(asserts).  A failing clause is
        ``exit_reason="assert-failed"``; fewer checks evaluated than declared
        (the LOOPA-07 truncation) or no summary line is ``"inconclusive"``.  A
        crash or timeout keeps its own reason.  Without ``asserts`` the driver
        sets no A2GSPU_ASSERT and a run is still judged by completion only.

        Pins (LOOPX-02 item 3), set on every run: A2GSPU_BRAM=default (built-in
        battery RAM, no file read or written), A2GSPU_RAMDISK=1 (the image is
        served copy-on-write; the host file is never written),
        A2GSPU_NO_WRITEBACK=1, A2GSPU_PACE=fast.  Before this the BRAM was cold
        only because the cwd was a fresh mkdtemp.

        Why the verdict is not just ``GSDIAG status=OK`` (ledger INT-11/INT-15):
        that line is a **completion** verdict.  It reads ``status=OK rc=0`` for a
        run that mounted nothing, executed one frame, or failed its injection --
        and this repository recorded, on 2026-08-11, that it also read OK for a
        boot with 35,809 failing toolbox returns.  Three independent signals do
        discriminate, and none of them is in that line:

            signal              healthy 600f      truncated 5f
            SHR distinct        32                2   (untouched RAM fill)
            SHR writes          39,710            0
            tool dispatches     1,236             0

        A "distinct" of 2 means the SHR window still holds the deterministic
        cold-boot fill pattern, i.e. nothing was ever drawn.
        """
        import re
        import subprocess
        import tempfile
        import time

        extra_env = dict(extra_env or {})
        refused = sorted(k for k in extra_env if k not in self._EXTRA_ENV_ALLOWED)
        if refused:
            raise ValueError(f"run_to_prompt extra_env may set only "
                             f"{sorted(self._EXTRA_ENV_ALLOWED)}; refused {refused}")

        if asserts is not None:
            if (not isinstance(asserts, (list, tuple)) or not asserts
                    or any(not isinstance(c, str) or not c.strip() or ";" in c
                           or "\n" in c or "\r" in c for c in asserts)):
                raise ValueError(
                    "asserts must be a non-empty list of single A2GSPU_ASSERT "
                    "clauses (no ';' or newline inside a clause)")
            asserts = [c.strip() for c in asserts]

        try:
            exe = self.detect()
        except EmulatorConfigError as e:
            # Misconfiguration is an error, never a skip (ledger INT-16).
            return EmulatorState(
                emulator_name=self.name, exit_reason="error", error=str(e))
        if not exe:
            return EmulatorState(
                emulator_name=self.name, exit_reason="unavailable",
                error="GSSquared.exe not found (set ROSETTA_EMULATOR_GSSQUARED)")

        # Resolved: the child runs in a private cwd, so a relative override
        # would leave the emulator unable to hash itself (PINS exe=unreadable).
        exe_path = Path(exe).resolve()
        image = Path(disk_image).resolve()
        if not image.exists():
            return EmulatorState(
                emulator_name=self.name, exit_reason="error",
                error=f"disk image not found: {image}")
        image_problem = self._validate_disk_image(image)
        if image_problem:
            return EmulatorState(
                emulator_name=self.name, exit_reason="error",
                error=f"refusing to boot: {image_problem}")

        # Frame budget: explicit override wins; else deterministic pins a fixed
        # count while boot-to-verdict scales with the wall-clock budget (~60
        # guest fps, bounded so a hung boot still terminates).
        if frames is not None:
            spike_frames = int(frames)
        elif deterministic:
            spike_frames = self._DETERMINISTIC_FRAMES
        else:
            spike_frames = max(120, min(timeout_seconds * 60, 3600))

        # Per-invocation private working/output dir — the isolation keystone,
        # and LOAD-BEARING FOR DETERMINISM (ledger INT-23).  The emulator writes
        # `gs2-bram.bin` (emulated battery RAM) to its *process working
        # directory* and reads it back on the next start; it is a relative path
        # and is NOT covered by A2GSPU_OUT_DIR.  At 600 frames a warm BRAM
        # yields a different SHR hash from a cold one (measured: 2E304BF0…
        # cold vs 9774CB5F… warm, 6/6).  Because every run gets a fresh empty
        # dir, every run is on the cold-BRAM path and is self-consistent.
        # DO NOT replace this with a fixed directory to save a few ms: goldens
        # would flip after the first run, and flip back when the tree is wiped.
        out_dir = Path(tempfile.mkdtemp(prefix="rosetta_gss_"))
        stale_bram = out_dir / "gs2-bram.bin"
        if stale_bram.exists():          # cannot happen with mkdtemp; assert the
            stale_bram.unlink()          # invariant rather than assume it
        textdump = out_dir / "_rosetta_textdump.txt"
        e1 = out_dir / "spike_e1.bin"

        env = self._spawn_env()
        env["A2GSPU_OUT_DIR"] = str(out_dir)  # gssquared writes fixed-name artifacts here
        env["A2GSPU_SPIKE_FRAMES"] = str(spike_frames)
        env["A2GSPU_STOP_ON_FAULT"] = "1"     # halt on BRK/COP/SysFail
        env["A2GSPU_TBTRACE"] = "1"           # tool/GSOS dispatch + errors
        env["A2GSPU_TEXTDUMP"] = str(textdump)
        # Call/return records with cycle stamps: the evidence that orders a
        # GS/OS error against the program's own exit (LOOPA-12, audit A38).
        callstream = out_dir / "_rosetta_callstream.ndjson"
        env["A2GSPU_CALLSTREAM"] = str(callstream)
        env.update(self._SPIKE_PINS)
        if strict and allowed_warnings is None:
            env["A2GSPU_STRICT"] = "1"
        env.update(extra_env)
        if asserts:
            env["A2GSPU_ASSERT"] = ";".join(asserts)
        if deterministic:
            env["A2GSPU_SEED"] = str(seed)
            env["A2GSPU_FAKETIME"] = str(
                self._DETERMINISTIC_FAKETIME if faketime is None else faketime)

        # Wall-clock budget for the child.  A pinned-frame deterministic run
        # must not be killed mid-flight by a small timeout, so give it a
        # frame-derived floor (~worst-case 20 fps) on top of the requested one.
        proc_timeout = timeout_seconds + 15
        if deterministic or frames is not None:
            proc_timeout = max(proc_timeout, spike_frames // 20 + 60)

        oracle_identity = self._oracle_identity(exe_path)
        image_digest = self._image_digest(image)

        cmd = [str(exe_path), "-p", "5", "-d", f"s7d1={image}", "-n"]
        t0 = time.time()
        timed_out = False
        retain = False
        effective_timeout = proc_timeout
        try:
            try:
                proc = subprocess.run(
                    cmd, cwd=str(out_dir), env=env,
                    capture_output=True, text=True,
                    timeout=proc_timeout)
                raw_stdout, raw_stderr = proc.stdout, proc.stderr
                exit_code = proc.returncode
            except subprocess.TimeoutExpired as e:
                # TimeoutExpired can carry bytes even with text=True.  Keep
                # both streams and pass partial artifacts through the same
                # capture path as a completed run (ledger INT-25).
                timed_out = True
                effective_timeout = e.timeout
                raw_stdout, raw_stderr = e.stdout, e.stderr
                exit_code = None

            def output_text(value):
                return value.decode("utf-8", errors="replace") if isinstance(value, bytes) else (value or "")

            out = output_text(raw_stdout) + output_text(raw_stderr)
            elapsed = time.time() - t0

            # --- classify the run from the spike telemetry -------------------
            booted = "headless mode enabled" in out
            # "STOP ON FAULT" and "BRK at" are printed by no current gssquared build;
            # a fault is GSDIAG's status=CRASH_BRK / brk=N (with or without
            # A2GSPU_STOP_ON_FAULT), so read that, and keep the loader/system error text.
            faulted = bool(re.search(
                r"LOADER ERROR|SYSTEM ERROR|GSDIAG: status=CRASH_BRK|GSDIAG: .*?\bbrk=[1-9]", out))
            # SHR rendered => the machine reached a live desktop/screen.
            m_shr = re.search(r"SPIKE E1:.*?nonzero=(\d+)/\d+.*?hash=([0-9A-Fa-f]+)", out)
            # `distinct` separates "drew something" from "still holds the cold
            # RAM fill"; `nonzero` alone cannot -- on an untouched IIgs it reads
            # 16384/32768 purely from the CC CC 00 00 pattern (ledger INT-15).
            m_distinct = re.search(r"SPIKE E1:.*?distinct=(\d+)", out)
            m_writes = re.search(r"SPIKE TRACE:.*?\((\d+) SHR writes\)", out)
            # Toolbox returns: carry=1 is a failing call.  Count them and keep a
            # per-error histogram -- the signal this driver enabled and discarded.
            tb_rets = re.findall(
                r"IIGS TOOLBOX: ret (.*?) \(\$([0-9A-Fa-f]+)\) carry=(\d) err=\$([0-9A-Fa-f]+)",
                out)
            tb_fail = [r for r in tb_rets if r[2] == "1"]
            tb_errors: dict[str, int] = {}
            for name, call, _carry, err in tb_fail:
                key = f"${call.upper()}:{name}:err=${err.upper()}"
                tb_errors[key] = tb_errors.get(key, 0) + 1
            gsdiag = re.search(
                r"GSDIAG:\s*status=(\S+)\s+rc=(-?\d+)\s+gate=(\S+)"
                r".*?gsos_err=\$?([0-9A-Fa-f]+).*?brk=(\d+)"
                r"(?:.*?scb=(\d+))?(?:.*?hash=([0-9A-Fa-f]+))?",
                out)

            gsd = parse_gsdiag(out)
            warnings = gsd.get("warnings") if gsd else None
            # A40: the fork's value-obligation verdict, and the clause lines
            # that failed.  `-> FAIL` ends a clause; `-> FAILED` is the summary.
            assert_info = None
            assert_problem = None
            if asserts:
                m_as = re.findall(r"^IIGS ASSERT: (\d+) checks -> (ALL PASS|FAILED)\s*$", out, re.M)
                failed = re.findall(r"^IIGS ASSERT: (.*\S)\s+-> FAIL\s*$", out, re.M)
                assert_info = {
                    "declared": len(asserts),
                    "evaluated": int(m_as[-1][0]) if m_as else None,
                    "verdict": m_as[-1][1] if m_as else None,
                    "failed": failed,
                }
                if not m_as:
                    assert_problem = ("assert-not-evaluated",
                                      f"{len(asserts)} assert clause(s) were declared but the "
                                      f"fork printed no 'IIGS ASSERT: N checks' summary")
                elif assert_info["evaluated"] != len(asserts):
                    assert_problem = ("assert-unevaluated",
                                      f"the fork evaluated {assert_info['evaluated']} of the "
                                      f"{len(asserts)} declared assert clauses")
                elif assert_info["verdict"] != "ALL PASS":
                    assert_problem = ("assert-failed",
                                      "value obligation not met: " + "; ".join(failed or ["FAILED"]))
            strict_on = env.get("A2GSPU_STRICT") == "1"
            # LOOPX-02 item 6: the inline run-hash gate's verdict, and where
            # Host FST resolved (unpinned: the fork defaults to Documents).
            m_er = re.search(r"A2GSPU EXPECT_RUN: (MATCH|MISMATCH|UNPARSEABLE)\b"
                             r"(?:.*?cur=([0-9A-Fa-f]+))?(?:.*?want=([0-9A-Fa-f]+))?", out)
            expect_run = ({"verdict": m_er.group(1), "cur": m_er.group(2),
                           "want": m_er.group(3)} if m_er else None)
            m_fst = re.search(r"^Host FST: host directory = (.*?)\s*$", out, re.M)

            # LOOPA-09: evidence that a transcript cannot forge, required when
            # the caller holds a golden or an identity expectation.
            pins = parse_pins(out)
            bound = bool(expected_shr_hash or expected_identities)
            identity_problem = pins_identity_problem(pins, exe_path) if bound else None
            e1_meta: dict = {}
            e1_problem = None
            if expected_shr_hash:
                _e1_blob, e1_meta, e1_problem = read_e1_artifact(out_dir, out)
            identity_match = None
            if expected_identities and pins:
                for want in expected_identities:
                    got = {"pins_exe": pins.get("exe", ""), "rom": pins.get("rom", ""),
                           "build": pins.get("build", "")}
                    if all(str(v).upper() == str(got.get(k, "")).upper()
                           for k, v in want.items()):
                        identity_match = want
                        break

            # LOOPA-12 / A38: a GSOS_ERROR verdict whose every error follows the
            # program's crt0 exit is the launcher failing after the program, not
            # the program crashing.
            program_exit, program_exit_reason = None, ""
            if gsdiag:
                program_exit, program_exit_reason = crt0_exit_explains_fault(
                    read_callstream(callstream), out, gsdiag.group(1),
                    int(gsdiag.group(4), 16), int(gsdiag.group(5)))

            state = EmulatorState(emulator_name=self.name, elapsed_seconds=elapsed)
            failure_detector = None
            state.telemetry.update({
                "schema": "rosetta-emulator-state-v1",
                "driver": self.name,
                "executable": str(exe_path.resolve()),
                "image": str(image),
                "platform": 5,
                "frames": spike_frames,
                "deterministic": deterministic,
                "seed": seed if deterministic else None,
                "faketime": (self._DETERMINISTIC_FAKETIME if faketime is None else faketime)
                            if deterministic else None,
                "exit_code": exit_code,
                # Ledger INT-16 / INT-23: a golden is only meaningful alongside
                # the oracle that produced it and the conditions it was taken
                # under.  Record both so a mismatch is reportable, not absorbed.
                "oracle": oracle_identity,
                "preconditions": {
                    "bram": env.get("A2GSPU_BRAM"),   # pinned, not cwd-derived
                    "frames": spike_frames,  # the hash is a function of this
                    "image_sha256": image_digest,
                },
                # The A2GSPU_* knobs actually passed, and the full verdict line.
                "env": {k: v for k, v in sorted(env.items()) if k.startswith("A2GSPU_")
                        and k not in ("A2GSPU_OUT_DIR", "A2GSPU_TEXTDUMP",
                                      "A2GSPU_CALLSTREAM", "A2GSPU_UCRT_BIN")},
                "strict": strict_on,
                "allowed_warnings": allowed_warnings,
                # Ledger INT-11: the discriminating signal, no longer discarded.
                "tbtrace": {
                    "dispatches": len(tb_rets),
                    "failures": len(tb_fail),
                    "errors": dict(sorted(tb_errors.items(),
                                          key=lambda kv: -kv[1])[:20]),
                },
                "shr_distinct": int(m_distinct.group(1)) if m_distinct else None,
                "shr_writes": int(m_writes.group(1)) if m_writes else None,
                # The emulator's own identity line, verbatim (INT-16).
                "pins": pins,
            })
            if gsd:     # absent, not None, when no verdict was printed (INT-18)
                state.telemetry["gsdiag"] = gsd
            if expect_run:
                state.telemetry["expect_run"] = expect_run
            if assert_info is not None:
                state.telemetry["assert"] = assert_info
            if m_fst:
                state.telemetry["host_fst"] = {"dir": m_fst.group(1), "pinned": False}
            if e1_meta:
                state.telemetry["spike_e1"] = {
                    "content_hash": e1_meta.get("content_hash"),
                    "recomputed_content_hash": e1_meta.get("recomputed_content_hash"),
                    "file_hash": e1_meta.get("file_hash"),
                }
            if expected_identities:
                state.telemetry["identity_match"] = identity_match
            if expected_shr_hash:
                state.telemetry['preconditions']['expected_shr_hash'] = expected_shr_hash
            if timed_out:
                state.exit_reason = "timeout"
                state.error = f"spike did not terminate within {effective_timeout}s"
                state.telemetry["timeout_seconds"] = effective_timeout
                if effective_timeout != proc_timeout:
                    state.telemetry["planned_timeout_seconds"] = proc_timeout
            elif not booted:
                state.exit_reason = "crashed"
                state.error = "spike never entered headless mode (bad ROM/image/DLL path?)"
            elif not gsdiag:
                state.exit_reason = "inconclusive"
                state.error = "GSSquared emitted no GSDIAG completion verdict"
            elif (assert_problem and not faulted
                  and gsdiag.group(1).upper() in ("OK", "GATE_FAIL")):
                failure_detector = assert_problem[0]
                state.exit_reason = ("assert-failed" if assert_problem[0] == "assert-failed"
                                     else "inconclusive")
                state.error = assert_problem[1]
            elif (expect_run and expect_run["verdict"] != "MATCH" and not faulted
                  and gsdiag.group(1).upper() in ("OK", "GATE_FAIL")):
                # The run-hash gate's own failure turns GSDIAG into
                # status=GATE_FAIL gate=FAIL; that is a different run, not a
                # guest fault.  A real fault (BRK/loader/system) still wins.
                state.exit_reason = "expect-run-mismatch"
                failure_detector = "expect-run-mismatch"
                state.error = (f"A2GSPU_EXPECT_RUN {expect_run['verdict']}: run="
                               f"{expect_run['cur']} where {expect_run['want']} was expected")
            elif (faulted or gsdiag.group(1).upper() != "OK") and program_exit is None:
                state.exit_reason = "crashed"
                state.error = f"GS/OS fault: {gsdiag.group(0) if gsdiag else 'BRK/LOADER/SYSTEM error'}"
                if program_exit_reason and gsdiag.group(1).upper() == "GSOS_ERROR":
                    state.telemetry["program_exit"] = {"explained": False,
                                                       "reason": program_exit_reason}
            elif exit_code == 3 and strict_on:
                # A2GSPU_STRICT's exit.  GSDIAG still says status=OK on this
                # path, so the exit code plus warnings= is the classification.
                state.exit_reason = "strict-warning"
                failure_detector = "strict-warning"
                state.error = (f"A2GSPU_STRICT: the run printed WARNING(s), GSDIAG "
                               f"warnings={warnings if warnings is not None else '?'}; "
                               f"declare allowed_warnings= if this run expects them")
            elif exit_code != 0:
                state.exit_reason = "crashed"
                state.error = f"GSSquared exited {exit_code}"
            elif allowed_warnings is not None and (warnings is None
                                                   or warnings > allowed_warnings):
                state.exit_reason = "strict-warning"
                failure_detector = "strict-warning"
                state.error = (f"GSDIAG warnings={warnings if warnings is not None else '?'} "
                               f"exceeds the declared allowance of {allowed_warnings}")
            elif require_progress and _made_no_progress(
                    m_distinct, m_writes, len(tb_rets)):
                # Ledger INT-15.  status=OK plus "the guest never drew anything,
                # never wrote SHR, and never called a tool" is a frame budget
                # that expired before the workload started -- not a success.
                state.exit_reason = "budget-exhausted"
                state.error = (
                    f"spike completed {spike_frames} frames but the guest made no "
                    f"observable progress (SHR distinct="
                    f"{m_distinct.group(1) if m_distinct else '?'}, "
                    f"{m_writes.group(1) if m_writes else '?'} SHR writes, "
                    f"{len(tb_rets)} toolbox dispatches). Raise the frame budget.")
            elif require_progress and not _observed_progress(
                    m_distinct, m_writes, len(tb_rets)):
                state.exit_reason = "inconclusive"
                failure_detector = "missing-progress-evidence"
                state.error = (
                    "missing progress evidence: no observed SHR change, SHR "
                    "write or toolbox dispatch, and progress telemetry is "
                    "incomplete. Check the retained emulator output and "
                    "SPIKE E1 / SPIKE TRACE format.")
            elif identity_problem:
                state.exit_reason = "inconclusive"
                failure_detector = "unbound-transcript"
                state.error = identity_problem
            elif e1_problem:
                state.exit_reason = "inconclusive"
                failure_detector = "missing-artifact"
                state.error = e1_problem
            elif (expected_shr_hash and e1_meta.get("recomputed_content_hash", "").upper()
                    != expected_shr_hash.upper()):
                state.exit_reason = "golden-mismatch"
                failure_detector = "shr-golden-mismatch"
                state.error = (f"spike_e1.bin SHR window hashes to "
                               f"{e1_meta.get('recomputed_content_hash')} "
                               f"!= golden {expected_shr_hash}")
            elif expected_identities and identity_match is None:
                state.exit_reason = "identity-mismatch"
                failure_detector = "oracle-identity-changed"
                state.error = (
                    f"re-bless needed: the emulator's identity (exe="
                    f"{(pins or {}).get('exe')} rom={(pins or {}).get('rom')} build="
                    f"{(pins or {}).get('build')}) is not one the golden was "
                    f"measured with ({expected_identities}). Verify the golden on "
                    f"this binary, then add its identity beside the golden.")
            elif expected_shr_hash and not m_shr:
                state.exit_reason = "inconclusive"
                failure_detector = "missing-shr-hash"
                state.error = ("missing SHR hash required to compare golden "
                               f"{expected_shr_hash}; check SPIKE E1 telemetry")
            elif expected_shr_hash and m_shr.group(2).upper() != expected_shr_hash.upper():
                state.exit_reason = "golden-mismatch"
                failure_detector = "shr-golden-mismatch"
                state.error = (f"SHR hash {m_shr.group(2).upper()} "
                               f"!= golden {expected_shr_hash}")
            elif max_tool_errors is not None and len(tb_fail) > max_tool_errors:
                # Ledger INT-11.  A completed boot can still be a failing one.
                state.exit_reason = "tool-errors"
                state.error = (
                    f"{len(tb_fail)} failing toolbox returns exceeds the pinned "
                    f"baseline of {max_tool_errors}; top offenders: "
                    f"{list(state.telemetry['tbtrace']['errors'])[:3]}")
            elif program_exit is not None:
                state.exit_reason = "exited"
                state.telemetry["program_exit"] = dict(program_exit, explained=True)
            else:
                state.exit_reason = "prompt-reached"

            # --- capture comparable state ------------------------------------
            if m_shr:
                state.memory_regions["shr_hash"] = m_shr.group(2).encode()
                state.memory_regions["shr_nonzero"] = str(m_shr.group(1)).encode()
                state.telemetry["shr_hash"] = m_shr.group(2).upper()
                state.telemetry["shr_nonzero"] = int(m_shr.group(1))
            if gsdiag:
                # Every field (parse_gsdiag), plus the historical keys.
                state.telemetry["gsdiag"] = {
                    **(gsd or {}),
                    "status": gsdiag.group(1),
                    "rc": int(gsdiag.group(2)),
                    "gate": gsdiag.group(3),
                    "gsos_error": int(gsdiag.group(4), 16),
                    "brk": int(gsdiag.group(5)),
                    "scb": int(gsdiag.group(6)) if gsdiag.group(6) else None,
                    "hash": gsdiag.group(7).upper() if gsdiag.group(7) else None,
                }
            # Ledger INT-18: "the screen was blank", "the dump was unreadable"
            # and "the dump was never written" all used to be the same empty
            # string, distinguishable only by the presence of a telemetry key
            # that nothing documented.  Say which one happened.
            if not textdump.exists():
                state.telemetry["screen_capture"] = "absent"
                state.telemetry["textdump"] = None
            else:
                try:
                    text_blob = textdump.read_bytes()
                    text, mode = self._decode_text_page(text_blob)
                    state.screen_text = text
                    state.telemetry["screen_capture"] = ("blank" if not text
                                                         else "decoded")
                    state.telemetry["screen_mode"] = mode
                    state.telemetry["textdump"] = {
                        "bytes": len(text_blob),
                        "sha256": __import__("hashlib").sha256(text_blob).hexdigest(),
                        "format": "apple2-text-page-main-plus-aux",
                    }
                except OSError as e:
                    state.telemetry["screen_capture"] = f"unreadable: {e}"
                    state.telemetry["textdump"] = None
            # The spike dumps bank $E1 only (64KB).  Ledger INT-17: masking the
            # request with & 0xFFFF meant a bank-$E0 or main-bank address quietly
            # returned bank-$E1 bytes, and an over-long slice returned a short
            # one -- both with success=True.  Refuse both rather than answering
            # the wrong question.
            if capture_memory and e1.exists():
                try:
                    blob = e1.read_bytes()
                    for (start, length) in capture_memory:
                        key = f"{start:06X}:{length}"
                        if (start >> 16) != 0xE1:
                            state.telemetry.setdefault("capture_errors", {})[key] = (
                                "only bank $E1 is dumped by the spike; "
                                f"${start:06X} is bank ${start >> 16:02X}")
                            continue
                        off = start & 0xFFFF
                        if off + length > len(blob):
                            state.telemetry.setdefault("capture_errors", {})[key] = (
                                f"region runs past the {len(blob)}-byte bank-$E1 "
                                f"dump (offset ${off:04X} + {length})")
                            continue
                        state.memory_regions[key] = blob[off:off + length]
                except OSError as e:
                    state.telemetry["capture_errors"] = {"*": f"cannot read spike_e1.bin: {e}"}
            # LOOP-02: retain diagnostics for every non-success SPIKE outcome.
            # Timeout was INT-25; crash / tool-errors / budget-exhausted /
            # inconclusive previously deleted the private dir and scored only
            # via exit_reason — missing evidence must not look like a clean miss.
            retain = not state.success
            if retain:
                import json

                detector = failure_detector or {
                    "timeout": "wall-clock-timeout",
                    "crashed": "gsos-fault-or-nonboot",
                    "budget-exhausted": "no-guest-progress",
                    "tool-errors": "toolbox-carry-failures",
                    "inconclusive": "missing-gsdiag",
                    "error": "precondition-or-config",
                }.get(state.exit_reason, state.exit_reason or "unknown")
                state.telemetry["failure_contract"] = {
                    "schema": "rosetta-loop02-failure-v1",
                    "capability": "spike",
                    "detector": detector,
                    "budget": {
                        "planned_timeout_seconds": proc_timeout,
                        "effective_timeout_seconds": (
                            state.telemetry.get("timeout_seconds", proc_timeout)),
                        "frames": spike_frames,
                    },
                    "command": cmd,
                    "last_guest_state": {
                        "exit_reason": state.exit_reason,
                        "screen_capture": state.telemetry.get("screen_capture"),
                        "screen_text_head": (state.screen_text or "")[:120],
                        "gsdiag": state.telemetry.get("gsdiag"),
                        "tbtrace": state.telemetry.get("tbtrace"),
                        "shr_hash": state.telemetry.get("shr_hash"),
                        "memory_region_keys": sorted(state.memory_regions),
                        "capture_errors": state.telemetry.get("capture_errors"),
                    },
                }
                diagnostics = {
                    "directory": str(out_dir),
                    "stdout": str(out_dir / "_rosetta_stdout.log"),
                    "stderr": str(out_dir / "_rosetta_stderr.log"),
                    "manifest": str(out_dir / "_rosetta_failure.json"),
                }
                state.telemetry["diagnostics"] = diagnostics
                for key, raw in (("stdout", raw_stdout), ("stderr", raw_stderr)):
                    try:
                        data = raw if isinstance(raw, bytes) else (raw or "").encode("utf-8")
                        Path(diagnostics[key]).write_bytes(data)
                    except OSError as e:
                        diagnostics.setdefault("errors", []).append(f"{key}: {e}")
                state.error = (state.error or "") + f"\nSPIKE diagnostics retained at {out_dir}"
                tail = out[-4096:].strip()
                if timed_out:
                    state.error += (f"\nEmulator log tail:\n{tail}" if tail else
                                    "\nNo stdout or stderr captured before timeout.")
                elif tail:
                    state.error += f"\nEmulator log tail:\n{tail}"
                try:
                    diagnostics["artifacts"] = sorted(
                        p.name for p in out_dir.iterdir() if p.is_file())
                    # Evidence absence must be explicit in the manifest.
                    evidence = {
                        "stdout_bytes": Path(diagnostics["stdout"]).stat().st_size
                            if Path(diagnostics["stdout"]).is_file() else 0,
                        "stderr_bytes": Path(diagnostics["stderr"]).stat().st_size
                            if Path(diagnostics["stderr"]).is_file() else 0,
                        "screen_capture": state.telemetry.get("screen_capture"),
                        "artifacts": diagnostics["artifacts"],
                    }
                    Path(diagnostics["manifest"]).write_text(json.dumps({
                        "schema": "rosetta-spike-failure-v1",
                        "command": cmd,
                        "exit_reason": state.exit_reason,
                        "error": state.error,
                        "failure_contract": state.telemetry["failure_contract"],
                        "evidence": evidence,
                        "telemetry": state.telemetry,
                    }, indent=2) + "\n", encoding="utf-8")
                except OSError as e:
                    state.error += f"\nFailure manifest unavailable: {e}"
            return state
        finally:
            if not retain:
                shutil.rmtree(out_dir, ignore_errors=True)


class GSplusDriver(EmulatorDriver):
    name = "GSplus"

    @classmethod
    def detect(cls) -> Optional[str]:
        # Environment override first
        env = os.environ.get("ROSETTA_EMULATOR_GSPLUS")
        if env and Path(env).exists():
            return env
        # Common binary names
        for exe in ("GSplus", "GSplus.exe", "gsplus"):
            path = shutil.which(exe)
            if path:
                return path
        return None

    def run_to_prompt(
        self,
        disk_image: str | Path,
        timeout_seconds: int = 60,
        capture_memory: Optional[list[tuple[int, int]]] = None,
    ) -> EmulatorState:
        return EmulatorState(
            emulator_name=self.name,
            exit_reason="stub",
            error="GSplus driver not yet implemented (M0.5 stub); "
                  "see docs/design/DEBUG_ROADMAP.md (Iteration 8) for "
                  "how this will plug into the per-module behavioral gate",
        )


class KegsDriver(EmulatorDriver):
    name = "KEGS"

    @classmethod
    def detect(cls) -> Optional[str]:
        env = os.environ.get("ROSETTA_EMULATOR_KEGS")
        if env and Path(env).exists():
            return env
        for exe in ("xkegs", "kegs", "KEGS", "KEGS.exe"):
            path = shutil.which(exe)
            if path:
                return path
        return None

    def run_to_prompt(
        self,
        disk_image: str | Path,
        timeout_seconds: int = 60,
        capture_memory: Optional[list[tuple[int, int]]] = None,
    ) -> EmulatorState:
        return EmulatorState(
            emulator_name=self.name,
            exit_reason="stub",
            error="KEGS driver not yet implemented (M0.5 stub)",
        )


class MameDriver(EmulatorDriver):
    """MAME with apple2gs driver is the likeliest path to true headless
    + scripted + state-captureable runs.  mame -str N (quit after N
    seconds), -autoboot_command, -state save/load, Lua scripting via
    -plugin are all well-understood.  Implementation pending."""

    name = "MAME (apple2gs)"

    @classmethod
    def detect(cls) -> Optional[str]:
        env = os.environ.get("ROSETTA_EMULATOR_MAME")
        if env and Path(env).exists():
            return env
        for exe in ("mame", "mame.exe", "mame64", "mame64.exe"):
            path = shutil.which(exe)
            if path:
                return path
        return None

    def run_to_prompt(
        self,
        disk_image: str | Path,
        timeout_seconds: int = 60,
        capture_memory: Optional[list[tuple[int, int]]] = None,
    ) -> EmulatorState:
        return EmulatorState(
            emulator_name=self.name,
            exit_reason="stub",
            error="MAME driver not yet implemented (M0.5 stub). "
                  "Target: mame apple2gs -flop1 <image> -str <timeout> "
                  "+ Lua plugin for state capture",
        )


# ---------------------------------------------------------------------------
# Discovery
# ---------------------------------------------------------------------------

# ---------------------------------------------------------------------------
# CTRL rail client.  Ledger INT-21.
# ---------------------------------------------------------------------------


class CtrlError(RuntimeError):
    """The CTRL rail could not be driven (launch, wedge, or timeout)."""

    def __init__(self, message: str, *, diagnostics_dir: Optional[Path] = None):
        super().__init__(message)
        self.diagnostics_dir = diagnostics_dir


class CtrlStop(CtrlError):
    """An execution command stopped somewhere other than where it was asked to.

    ``stop_reason`` is the fork's a2execution-v1 value (budget_exhausted,
    halted, invalid_request, ...) or one of this client's: inconsistent (the
    payload contradicts itself or the text status) and no-execution-payload.
    """

    def __init__(self, message: str, *, stop_reason: str, reply: "CtrlReply"):
        super().__init__(message)
        self.stop_reason = stop_reason
        self.reply = reply


class CtrlReply:
    """One ack, parsed from whichever surface it arrived on, cross-checked.

    A plain command answers text (`status=OK ...`); `json <command>` answers
    the a2ctrl-reply-v2 envelope {"ok", "status", "command", "text", ...}.

    History (ledger GSQ-01, audit A37): the envelope's `ok` used to be
    `strncmp(text, "status=OK", 9) == 0`, so a passing assert (status=PASS)
    read ok:false, and this class ignored the envelope altogether -- which also
    left every `json` reply unparsed (status ''). The fork fixed it
    (a2gspu_ctrl_json.hpp: ok is true for OK, PASS and HALT). Now the status
    comes from the envelope, and the reply is INCONSISTENT -- never ok -- when
    the text's `status=` token or the envelope's `ok` disagrees with it, or the
    envelope does not parse. So a regression to the old inversion fails loudly
    instead of being either trusted or silently ignored.

    `unevaluated` is true for `status=FAIL assert-unevaluated` (GSQ-07, fixed
    fork-side: an unknown field or unreadable peek: is no longer a PASS under
    != / < / <=, it is its own FAIL word).
    """

    __slots__ = ("command", "text", "status", "seq", "envelope", "text_status",
                 "unevaluated")
    _ENVELOPE_OK = ("OK", "PASS", "HALT")   # what the fork's ok:true means

    def __init__(self, command: str, text: str, seq: int):
        import json
        self.command = command
        self.text = text.strip()
        self.seq = seq
        self.envelope = None
        body = self.text
        inconsistent = False
        if self.text.startswith("{"):
            try:
                self.envelope = json.loads(self.text)
                body = str(self.envelope.get("text") or "")
            except ValueError:
                inconsistent = True
        m = re.match(r"status=([A-Za-z_]+)", body)
        self.text_status = m.group(1).upper() if m else ""
        self.unevaluated = "assert-unevaluated" in body
        if self.envelope is not None:
            status = str(self.envelope.get("status") or "").upper()
            claimed_ok = self.envelope.get("ok")
            if (not status or (self.text_status and self.text_status != status)
                    or claimed_ok is not (status in self._ENVELOPE_OK)):
                inconsistent = True
            self.status = "INCONSISTENT" if inconsistent else status
        else:
            self.status = "INCONSISTENT" if inconsistent else self.text_status

    @property
    def data(self) -> Optional[dict]:
        """The envelope's machine payload (`data`), when it is an object."""
        d = self.envelope.get("data") if isinstance(self.envelope, dict) else None
        return d if isinstance(d, dict) else None

    @property
    def execution(self) -> Optional[dict]:
        """The a2execution-v1 payload of `json run|run-until|step`, else None."""
        d = self.data
        return d if d is not None and d.get("schema") == "a2execution-v1" else None

    def _count(self, key: str) -> Optional[int]:
        e = self.execution
        try:
            return int(e[key]) if e is not None and key in e else None
        except (TypeError, ValueError):
            return None

    @property
    def cycles(self) -> Optional[int]:
        """Cycles spent inside THIS command (cycle_model in-command); never a delta to compute."""
        return self._count("cycles")

    @property
    def instructions(self) -> Optional[int]:
        return self._count("instructions")

    @property
    def ok(self) -> bool:
        # OK and PASS are both success; HALT and BUDGET are legitimate outcomes
        # that are not failures, so a caller must branch on `status`, not this.
        return self.status in ("OK", "PASS")

    def __repr__(self) -> str:
        return f"<CtrlReply {self.seq} {self.command!r} -> {self.status}>"


class CtrlSession:
    """Drive a running gssquared through its file-based command rail.

    WHY THIS IS NOT A THIN WRAPPER
    ------------------------------
    The rail's protocol hygiene lives in `tools/a2rail/*.ps1` on the emulator
    side, not in the emulator itself -- so every non-PowerShell consumer, which
    is to say this one, inherits three hazards that must be worked around
    deliberately.  Each workaround below is load-bearing; none is tidiness.

      1. A NEW SESSION REPLAYS LEFTOVER `cmd.N` (ledger GSQ-02).  The command
         loop starts at seq 1 and never unlinks command files, and there is no
         run-id or nonce.  A directory containing a previous session's files
         makes a fresh emulator execute them immediately -- reproduced with a
         `poke` that mutated guest RAM and a `quit` that ended the session
         before the new client sent anything.  Mitigation: a private mkdtemp
         per session, never a shared or reused directory.

      2. THE PARTIAL-WRITE GUARD DOES NOT CLOSE THE RACE (ledger GSQ-06).  The
         loop reads `cmd.N`, sleeps 20 ms, re-reads, and discards if the bytes
         changed -- which covers only writers that finish inside 20 ms.  A
         command written in two parts 300 ms apart produced
         `unknown-cmd 'cp'` for a file that reads `cpu` on disk: a transcript
         that contradicts itself.  Mitigation: write to a temp name and
         `os.replace` it, so the file appears atomically and completely.

      3. A STALE `ack.N` ANSWERS A FRESH COMMAND.  Because (1) leaves acks
         behind too, a client that tests for `ack.N` before issuing `cmd.N` can
         read the *previous* session's reply as the answer to a question it has
         not asked.  Mitigation: (1) makes it impossible, and we additionally
         refuse to start if an ack we are about to await already exists.

    A wedge is also possible and silent: the loop only ever opens
    `cmd.<seq>`, so a sequence gap stalls it with no signal (ledger GSQ-07's
    neighbour).  We therefore keep the sequence strictly contiguous and time
    out loudly rather than waiting forever.

    Since workaround 2 makes every write atomic, the session declares it
    (A2GSPU_CTRL_ATOMIC=1), so the rail drops its 20 ms re-read guard, and the
    `protocol` handshake must confirm version=2, transport=atomic-files and
    cmd_guard=none(client-declares-atomic) or the session refuses to start
    (LOOPX-02).  The ack poll is 1 ms for the first second, then backs off.
    Batch with `step N` / `run-until` rather than looping per instruction.

    Unexpected exit or reply timeout preserves the private directory.  The
    CtrlError exposes it as diagnostics_dir and includes the emulator log tail;
    failure.json identifies the run and unanswered command.  Inspect/remove
    those retained artifacts after diagnosis.  Successful sessions clean up.
    """

    _POLL_SECONDS = 0.02            # after the hot window
    _HOT_POLL_SECONDS = 0.001
    _HOT_WINDOW_SECONDS = 1.0

    @staticmethod
    def protocol_problem(reply: "CtrlReply") -> Optional[str]:
        """None when the `protocol` reply confirms the contract this client relies on."""
        if reply.status != "OK":
            return f"`protocol` answered {reply.status or '?'}: {reply.text[:120]!r}"
        fields = dict(re.findall(r"(\w+)=(\S+)", reply.text))
        want = {"version": "2", "transport": "atomic-files",
                "cmd_guard": "none(client-declares-atomic)"}
        for key, value in want.items():
            if fields.get(key) != value:
                return (f"`protocol` reports {key}={fields.get(key, '<absent>')}, this "
                        f"client needs {key}={value}: {reply.text[:200]!r}")
        return None

    def __init__(self, driver, disk_image, *, timeout_seconds: int = 30,
                 idle_timeout: int = 60, extra_env: Optional[dict] = None):
        self.driver = driver
        self.image = Path(disk_image).resolve()
        self.timeout = timeout_seconds
        self.idle_timeout = idle_timeout
        self.extra_env = dict(extra_env or {})
        self._proc = None
        self._logfh = None
        self._log: Optional[Path] = None
        self._dir: Optional[Path] = None
        self.diagnostics_dir: Optional[Path] = None
        self._executable: Optional[str] = None
        self._seq = 0
        self.replies: list[CtrlReply] = []

    # -- lifecycle ---------------------------------------------------------
    def __enter__(self) -> "CtrlSession":
        import subprocess
        import tempfile

        exe = self.driver.detect()          # raises EmulatorConfigError (INT-16)
        if not exe:
            raise CtrlError("GSSquared.exe not found "
                            "(set ROSETTA_EMULATOR_GSSQUARED)")
        self._executable = str(Path(exe).resolve())
        problem = self.driver._validate_disk_image(self.image)   # INT-22
        if problem:
            raise CtrlError(f"refusing to boot: {problem}")

        # Workaround 1 + 3: a private directory, so no stale cmd.N/ack.N can
        # exist to be replayed or misread.
        self._dir = Path(tempfile.mkdtemp(prefix="rosetta_ctrl_"))

        env = self.driver._spawn_env()
        env["A2GSPU_CTRL"] = str(self._dir)
        env["A2GSPU_CTRL_TIMEOUT"] = str(self.idle_timeout)
        env["A2GSPU_CTRL_ATOMIC"] = "1"     # true: send() renames cmd.N into place
        # Audit A39 / LOOPA-12: a guest BRK/COP/SysFail must stop the run and
        # be reported, as on the SPIKE path (run_to_prompt arms the same rail).
        # Unarmed, `run N` across a BRK acked status=OK with the PC parked in
        # the bank-$E1 BRK handler, and CtrlReply.ok was True for a crashed
        # guest.  Armed, the same run answers status=HALT halt=2.  A caller
        # that wants the old behaviour passes extra_env={"A2GSPU_STOP_ON_FAULT": ""}.
        env["A2GSPU_STOP_ON_FAULT"] = "1"
        env.update(self.extra_env)
        for key in [k for k, v in env.items() if k.startswith("A2GSPU_") and v == ""]:
            del env[key]                    # an explicit "" unsets a default

        # Log to a FILE, not a pipe.  A headless boot writes a few thousand
        # lines; with stdout=PIPE and nobody draining it the child blocks on a
        # full pipe buffer, the CTRL loop never runs, and every command times
        # out -- which reads exactly like a wedged rail and is not one.
        self._log = self._dir / "_ctrl_session.log"
        self._logfh = open(self._log, "wb")
        self._proc = subprocess.Popen(
            [str(exe), "-p", "5", "-d", f"s7d1={self.image}", "-n"],
            cwd=str(self._dir), env=env,
            stdout=self._logfh, stderr=subprocess.STDOUT)

        # Readiness: the rail answers when it answers.  `protocol` is an
        # observe verb with no side effects, so probing with it cannot disturb
        # the guest even if the machine is mid-boot.
        try:
            reply = self.send("protocol", timeout=self.timeout)
            problem = self.protocol_problem(reply)
            if problem:
                raise CtrlError(f"refusing the CTRL rail: {problem}")
        except CtrlError:
            self.close()
            raise
        return self

    def __exit__(self, *exc) -> None:
        self.close()

    def close(self) -> None:
        import shutil
        if self._proc and self._proc.poll() is None:
            try:
                self.send("quit", timeout=5)
            except Exception:
                pass
            try:
                self._proc.wait(timeout=10)
            except Exception:
                self._proc.kill()
        self._proc = None
        if self._logfh:
            try:
                self._logfh.close()
            except OSError:
                pass
            self._logfh = None
        if self._dir:
            # A failed rail needs its log and cmd/ack history after context
            # cleanup.  Successful sessions still leave no private artifacts.
            if self.diagnostics_dir is None:
                shutil.rmtree(self._dir, ignore_errors=True)
            self._dir = None

    def _failure(self, message: str, command: str, timeout_seconds: float) -> CtrlError:
        """Keep the emulator's explanation and the evidence needed to inspect it."""
        import json

        self.diagnostics_dir = self._dir
        detail = f"{message}\nCTRL diagnostics retained at {self.diagnostics_dir}"
        try:
            if self._logfh:
                self._logfh.flush()
            with self._log.open("rb") as log:
                log.seek(0, os.SEEK_END)
                log.seek(max(0, log.tell() - 4096))
                tail = log.read().decode("utf-8", errors="replace").strip()
            if tail:
                detail += f"\nEmulator log tail:\n{tail}"
            else:
                detail += "\nEmulator log is empty."
        except OSError as e:
            detail += f"\nEmulator log unavailable: {e}"
        try:
            last_status = self.replies[-1].status if self.replies else None
            last_text = self.replies[-1].text[:160] if self.replies else None
            manifest = {
                "schema": "rosetta-ctrl-failure-v1",
                "error": message,
                "executable": self._executable,
                "image": str(self.image),
                "platform": 5,
                "command": command,
                "sequence": self._seq,
                "exit_code": self._proc.poll() if self._proc else None,
                "timeout_seconds": timeout_seconds,
                "idle_timeout_seconds": self.idle_timeout,
                "log": "_ctrl_session.log",
                "failure_contract": {
                    "schema": "rosetta-loop02-failure-v1",
                    "capability": "ctrl",
                    "detector": "ctrl-command-failure",
                    "budget": {
                        "command_timeout_seconds": timeout_seconds,
                        "idle_timeout_seconds": self.idle_timeout,
                        "session_timeout_seconds": self.timeout,
                    },
                    "command": command,
                    "last_guest_state": {
                        "sequence": self._seq,
                        "exit_code": self._proc.poll() if self._proc else None,
                        "last_reply_status": last_status,
                        "last_reply_text_head": last_text,
                        "reply_count": len(self.replies),
                    },
                },
            }
            manifest_path = self.diagnostics_dir / "failure.json"
            # A later quit timeout during cleanup must not replace the
            # original unanswered command that caused the session to fail.
            if not manifest_path.exists():
                manifest_path.write_text(
                    json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        except OSError as e:
            detail += f"\nFailure manifest unavailable: {e}"
        return CtrlError(detail, diagnostics_dir=self.diagnostics_dir)

    # -- the rail ----------------------------------------------------------
    def send(self, command: str, *, timeout: Optional[float] = None) -> CtrlReply:
        """Issue one command and wait for its ack.

        The sequence is kept strictly contiguous: the emulator's loop only ever
        opens `cmd.<seq>`, so a gap wedges it silently and a wedged rail is
        indistinguishable from a slow one.
        """
        import time
        if self._dir is None:
            raise CtrlError("session is not open")
        if "\n" in command or "\r" in command:
            raise CtrlError("a CTRL command is a single line")

        self._seq += 1
        seq = self._seq
        cmd_path = self._dir / f"cmd.{seq}"
        ack_path = self._dir / f"ack.{seq}"

        if ack_path.exists():
            # Cannot happen with a private mkdtemp; assert the invariant rather
            # than assume it, because reading a stale ack is silent corruption.
            raise CtrlError(f"ack.{seq} already exists before cmd.{seq} was "
                            f"written -- refusing to read a reply to a "
                            f"question that was not asked")

        # Workaround 2: appear atomically, so the 20 ms re-read guard cannot
        # observe a half-written command.
        tmp = self._dir / f".cmd.{seq}.tmp"
        tmp.write_text(command, encoding="utf-8")
        os.replace(tmp, cmd_path)

        wait_seconds = self.timeout if timeout is None else timeout
        start = time.monotonic()
        deadline = start + wait_seconds

        def pause() -> None:
            hot = time.monotonic() - start < self._HOT_WINDOW_SECONDS
            time.sleep(self._HOT_POLL_SECONDS if hot else self._POLL_SECONDS)

        while time.monotonic() < deadline:
            if ack_path.exists():
                try:
                    text = ack_path.read_text(encoding="utf-8", errors="replace")
                except OSError:             # Windows: the rename can still hold it
                    pause()
                    continue
                if text.strip():
                    reply = CtrlReply(command, text, seq)
                    self.replies.append(reply)
                    return reply
            if self._proc and self._proc.poll() is not None:
                raise self._failure(
                    f"emulator exited (rc={self._proc.returncode}) while "
                    f"awaiting ack.{seq} for {command!r}", command, wait_seconds)
            pause()

        raise self._failure(
            f"no ack.{seq} for {command!r} within "
            f"{wait_seconds}s. "
            f"The rail answers only cmd.<seq> in order, so a gap stalls it "
            f"with no signal; this is a timeout, not a refusal.", command, wait_seconds)

    # -- convenience -------------------------------------------------------
    def run_until(self, target: int, budget: int, *,
                  timeout: Optional[float] = None) -> CtrlReply:
        """Run to the 24-bit `target`, at most `budget` instruction attempts.

        Returns only when the a2execution-v1 payload says target_reached, and
        the text status agrees (OK).  Every other outcome raises CtrlStop with
        the payload's stop_reason -- a breakpoint park reads BUDGET in the text
        and `halted` in the payload, and the payload is the classification.
        Cycle counts are per command (`reply.cycles`); never subtract cycle
        fields across acks.  (LOOPX-02 item 2.)
        """
        target &= 0xFFFFFF
        reply = self.send(f"json run-until {target >> 16:02X}:{target & 0xFFFF:04X} {int(budget)}",
                          timeout=timeout)
        e = reply.execution
        if e is None:
            raise CtrlStop(f"run-until gave no a2execution-v1 payload: {reply.text[:200]!r}",
                           stop_reason="no-execution-payload", reply=reply)
        reason = str(e.get("stop_reason") or "")
        reached = e.get("target_reached") is True
        if reached != (reason == "target_reached") or (reached and reply.status != "OK"):
            raise CtrlStop(f"run-until reply contradicts itself: status={reply.status} "
                           f"stop_reason={reason} target_reached={e.get('target_reached')}",
                           stop_reason="inconsistent", reply=reply)
        if not reached:
            raise CtrlStop(f"run-until stopped short of ${target:06X}: stop_reason={reason} "
                           f"(status={reply.status}, attempts={e.get('attempts')})",
                           stop_reason=reason or "unknown", reply=reply)
        return reply

    def assert_(self, expr: str) -> CtrlReply:
        """Run an `assert`; note it answers status=PASS|FAIL, not OK.

        Ledger GSQ-07 is fixed fork-side: an unknown field name or an
        unreadable `peek:` no longer yields a sentinel that passes `!=`, `<`
        and `<=`; it answers `status=FAIL assert-unevaluated`
        (reply.unevaluated).  A PASS on a clause never seen to fail is still
        weak evidence, so keep a negative control beside each assertion.
        """
        return self.send(f"assert {expr}")

    def read_bytes(self, addr: int, length: int, out: Path) -> CtrlReply:
        return self.send(f"read {addr >> 16:02X}:{addr & 0xFFFF:04X} "
                         f"{length} {out}")


def discover_emulators() -> dict[str, tuple[type[EmulatorDriver], str]]:
    """Return all emulators present on the system.

    Returns:
        Dict of {driver_name: (driver_class, binary_path)} for each
        emulator whose detect() returns a path.  Empty dict means no
        emulators available — scenarios that require an emulator should
        skip gracefully.
    """
    result: dict[str, tuple[type[EmulatorDriver], str]] = {}
    # gssquared (our instrumented fork) is preferred and listed first; the
    # third-party drivers remain as fallbacks for environments without it.
    for driver_cls in (GssquaredDriver, GSplusDriver, KegsDriver, MameDriver):
        path = driver_cls.detect()
        if path:
            result[driver_cls.name] = (driver_cls, path)
    return result


def preferred_driver() -> Optional[tuple[type[EmulatorDriver], str]]:
    """Return the highest-priority available driver (gssquared first), or None."""
    found = discover_emulators()
    for name in ("gssquared", "GSplus", "KEGS", "MAME (apple2gs)"):
        if name in found:
            return found[name]
    return None


def describe_discovery() -> str:
    """Human-readable report of which emulators are present."""
    found = discover_emulators()
    if not found:
        return (
            "No Apple IIgs emulators detected on this system.\n"
            "Set ROSETTA_EMULATOR_GSPLUS, ROSETTA_EMULATOR_KEGS, or\n"
            "ROSETTA_EMULATOR_MAME to point at an emulator binary,\n"
            "or install one of: GSplus, KEGS, MAME (with apple2gs ROMs)."
        )
    lines = ["Detected Apple IIgs emulators:"]
    for name, (_cls, path) in found.items():
        lines.append(f"  {name}: {path}")
    lines.append("")
    if "gssquared" in found:
        lines.append("The preferred gssquared driver supports deterministic runs and state capture.")
    else:
        lines.append("The detected third-party drivers are discovery stubs; set")
        lines.append("ROSETTA_EMULATOR_GSSQUARED for closed-loop execution and capture.")
    return "\n".join(lines)


if __name__ == "__main__":
    print(describe_discovery())
