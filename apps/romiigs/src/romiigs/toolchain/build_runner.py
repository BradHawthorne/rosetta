"""Rosetta Build Runner.

Provides subprocess wrappers for the Rosetta toolchain (asmiigs, linkiigs)
with error parsing and result handling for ROM Explorer integration.
"""

import subprocess
import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import Optional
from enum import Enum, auto


class BuildStatus(Enum):
    """Build operation result status."""
    SUCCESS = auto()
    WARNING = auto()
    ERROR = auto()
    NOT_FOUND = auto()  # Tool not found


@dataclass
class BuildMessage:
    """A single build output message (error, warning, or info)."""
    level: str  # "error", "warning", "info"
    file: Optional[str]
    line: Optional[int]
    column: Optional[int]
    message: str
    raw_line: str

    @property
    def location(self) -> str:
        """Format location string for display."""
        parts = []
        if self.file:
            parts.append(self.file)
        if self.line is not None:
            parts.append(str(self.line))
            if self.column is not None:
                parts.append(str(self.column))
        return ":".join(parts) if parts else "(unknown)"


@dataclass
class BuildResult:
    """Result of a build operation."""
    status: BuildStatus
    command: str
    return_code: int
    stdout: str
    stderr: str
    messages: list[BuildMessage] = field(default_factory=list)
    output_file: Optional[Path] = None

    @property
    def error_count(self) -> int:
        return sum(1 for m in self.messages if m.level == "error")

    @property
    def warning_count(self) -> int:
        return sum(1 for m in self.messages if m.level == "warning")


class BuildRunner:
    """Runs Rosetta toolchain commands and parses results."""

    # Regex patterns for parsing assembler/linker output
    # Matches: "filename.aii:123:45: error: message"
    ERROR_PATTERN = re.compile(
        r'^(?P<file>[^:]+):(?P<line>\d+)(?::(?P<col>\d+))?: '
        r'(?P<level>error|warning|note): (?P<msg>.*)$',
        re.MULTILINE
    )

    # Simpler pattern: "Error: message"
    SIMPLE_ERROR_PATTERN = re.compile(
        r'^(?P<level>Error|Warning|Note): (?P<msg>.*)$',
        re.MULTILINE | re.IGNORECASE
    )

    def __init__(self, asmiigs_path: Optional[Path] = None,
                 linkiigs_path: Optional[Path] = None):
        """Initialize with tool paths.

        If either path is None, we search the Rosetta build tree
        layout relative to this file, falling back to PATH.  That way
        a user who just ran `cmake --build build` can click "Build"
        in the GUI without having to set any path.

        Args:
            asmiigs_path: Explicit path to asmiigs executable, or None to
                auto-discover relative to the romiigs package and then PATH.
            linkiigs_path: Explicit path to linkiigs executable, or None
                for auto-discovery.
        """
        self.asmiigs_path = asmiigs_path or self._auto_discover("asmiigs")
        self.linkiigs_path = linkiigs_path or self._auto_discover("linkiigs")

    @staticmethod
    def _auto_discover(tool_name: str) -> Path:
        """Return the best guess for <tool_name>[.exe] based on the
        current romiigs install location.  Falls back to `Path(tool_name)`
        for PATH resolution when nothing is found on disk."""
        import platform

        exe_suffix = ".exe" if platform.system() == "Windows" else ""
        leaf = tool_name + exe_suffix

        # romiigs/src/romiigs/toolchain/build_runner.py  →  repo root
        # is ../../../../.. (five levels up).
        here = Path(__file__).resolve()
        repo_root = here.parents[5] if len(here.parents) > 5 else None

        candidates: list[Path] = []
        if repo_root is not None:
            candidates += [
                # Visual Studio / multi-config generator layout
                repo_root / "build" / "apps" / tool_name / "Release" / leaf,
                repo_root / "build" / "apps" / tool_name / "Debug" / leaf,
                # Single-config layout (Ninja, MinGW Makefiles, etc.)
                repo_root / "build" / "apps" / tool_name / leaf,
                # Pre-Phase-reorg layout, kept for transitional compat
                repo_root / "build" / tool_name / "Release" / leaf,
                repo_root / "build" / tool_name / leaf,
                # MinGW alternate build dir
                repo_root / "build-mingw" / "apps" / tool_name / leaf,
            ]
        for cand in candidates:
            if cand.exists():
                return cand
        return Path(tool_name)

    def _find_tool(self, tool_path: Path) -> Optional[Path]:
        """Find a tool, checking if it exists."""
        if tool_path.is_absolute() and tool_path.exists():
            return tool_path

        # Try to find in PATH
        import shutil
        found = shutil.which(str(tool_path))
        return Path(found) if found else None

    def _parse_messages(self, output: str) -> list[BuildMessage]:
        """Parse build output for errors and warnings."""
        messages = []

        # Try detailed pattern first
        for match in self.ERROR_PATTERN.finditer(output):
            messages.append(BuildMessage(
                level=match.group('level'),
                file=match.group('file'),
                line=int(match.group('line')),
                column=int(match.group('col')) if match.group('col') else None,
                message=match.group('msg'),
                raw_line=match.group(0),
            ))

        # Also try simple pattern
        for match in self.SIMPLE_ERROR_PATTERN.finditer(output):
            # Skip if already captured by detailed pattern
            if any(m.raw_line == match.group(0) for m in messages):
                continue
            messages.append(BuildMessage(
                level=match.group('level').lower(),
                file=None,
                line=None,
                column=None,
                message=match.group('msg'),
                raw_line=match.group(0),
            ))

        return messages

    def _run_command(self, cmd: list[str], cwd: Optional[Path] = None) -> BuildResult:
        """Run a command and capture output."""
        command_str = ' '.join(cmd)

        try:
            result = subprocess.run(
                cmd,
                capture_output=True,
                text=True,
                cwd=cwd,
                timeout=120  # 2 minute timeout
            )

            combined_output = result.stdout + result.stderr
            messages = self._parse_messages(combined_output)

            # Determine status
            if result.returncode == 0:
                if any(m.level == "warning" for m in messages):
                    status = BuildStatus.WARNING
                else:
                    status = BuildStatus.SUCCESS
            else:
                status = BuildStatus.ERROR

            return BuildResult(
                status=status,
                command=command_str,
                return_code=result.returncode,
                stdout=result.stdout,
                stderr=result.stderr,
                messages=messages,
            )

        except FileNotFoundError:
            return BuildResult(
                status=BuildStatus.NOT_FOUND,
                command=command_str,
                return_code=-1,
                stdout="",
                stderr=f"Tool not found: {cmd[0]}",
                messages=[BuildMessage(
                    level="error",
                    file=None,
                    line=None,
                    column=None,
                    message=f"Tool not found: {cmd[0]}",
                    raw_line="",
                )],
            )

        except subprocess.TimeoutExpired:
            return BuildResult(
                status=BuildStatus.ERROR,
                command=command_str,
                return_code=-1,
                stdout="",
                stderr="Build timed out after 120 seconds",
                messages=[BuildMessage(
                    level="error",
                    file=None,
                    line=None,
                    column=None,
                    message="Build timed out",
                    raw_line="",
                )],
            )

        except OSError as e:
            return BuildResult(
                status=BuildStatus.ERROR,
                command=command_str,
                return_code=-1,
                stdout="",
                stderr=f"OS error running tool: {e}",
                messages=[BuildMessage(
                    level="error",
                    file=None,
                    line=None,
                    column=None,
                    message=f"OS error: {e}",
                    raw_line="",
                )],
            )

    def assemble(self, source_file: Path, output_file: Optional[Path] = None,
                 include_dirs: Optional[list[Path]] = None,
                 defines: Optional[dict[str, str]] = None) -> BuildResult:
        """Assemble a source file.

        Args:
            source_file: Path to .aii or .asm source file
            output_file: Output .obj file (defaults to source with .obj extension)
            include_dirs: Additional include directories
            defines: Preprocessor defines

        Returns:
            BuildResult with status and messages
        """
        cmd = [str(self.asmiigs_path)]

        # Add include directories
        if include_dirs:
            for inc_dir in include_dirs:
                cmd.extend(["-I", str(inc_dir)])   # asmiigs: -I = include ( -i is --longi )

        # Add defines
        if defines:
            for name, value in defines.items():
                if value:
                    cmd.extend(["-D", f"{name}={value}"])  # asmiigs: -D = define (there is no -d)
                else:
                    cmd.extend(["-D", name])

        # Add output file
        if output_file:
            cmd.extend(["-o", str(output_file)])

        cmd.append(str(source_file))

        result = self._run_command(cmd, cwd=source_file.parent)

        if output_file and result.status in (BuildStatus.SUCCESS, BuildStatus.WARNING):
            result.output_file = output_file

        return result

    def link(self, object_files: list[Path], output_file: Path,
             org_address: Optional[int] = None,
             segment_name: Optional[str] = None,
             output_format: Optional[str] = None,
             rom_mode: bool = False,
             rom_size: Optional[int] = None,
             rom_fill: Optional[int] = None,
             script_file: Optional[Path] = None) -> BuildResult:
        """Link object files.

        Args:
            object_files: List of .obj files to link
            output_file: Output file path
            org_address: Origin address (e.g., 0xFF0000); passed as linkiigs --base 0x...
            segment_name: Segment name for output (linkiigs --segname)
            output_format: linkiigs output format ("omf", "binary", "s16", ...).
                None lets linkiigs use its default (OMF); the ROM-build path
                passes "binary" to get flat ROM bytes.
            rom_mode: enable linkiigs ROM-building mode (--rom): sparse segment
                placement, flat output from address 0 filled with rom_fill. The
                plain-ROM bank build pairs this with rom_size=0x10000 to emit a
                ready-to-place 64KB bank image (each ORG'd segment at offset ==
                its assigned address).
            rom_size: --rom-size in bytes (strtol base-0; passed as 0xNNNN). With
                rom_mode this fixes the output buffer size (e.g. 0x10000 for one
                bank); without it linkiigs auto-sizes to the highest address,
                which for a high bank-$FF ORG would allocate ~16MB.
            rom_fill: --rom-fill byte for empty ROM regions (default in linkiigs
                is 0xFF = erased EPROM).
            script_file: -P/--script linker script ("SECTION name AT $BB:OOOO");
                supplying one implies ROM mode + binary output inside linkiigs.

        Returns:
            BuildResult with status and messages
        """
        cmd = [str(self.linkiigs_path)]

        # linkiigs parses --base with strtol base-0, so use a 0x-prefixed hex
        # value (NOT the old `$`-prefixed `-org`, which linkiigs rejects).
        if org_address is not None:
            cmd.extend(["--base", f"0x{org_address:06X}"])

        if segment_name:
            cmd.extend(["--segname", segment_name])

        # When given, force the output format (e.g. "binary" for flat ROM bytes);
        # otherwise linkiigs defaults to OMF.
        if output_format:
            cmd.extend(["--format", output_format])

        # ROM-build placement: --rom enables sparse segment placement; --rom-size
        # and --rom-fill are strtol base-0, so 0x-prefixed hex is accepted.
        if rom_mode:
            cmd.append("--rom")
        if rom_size is not None:
            cmd.extend(["--rom-size", f"0x{rom_size:X}"])
        if rom_fill is not None:
            cmd.extend(["--rom-fill", f"0x{rom_fill:02X}"])
        if script_file is not None:
            cmd.extend(["--script", str(script_file)])

        cmd.extend(["-o", str(output_file)])

        for obj in object_files:
            cmd.append(str(obj))

        result = self._run_command(cmd)

        if result.status in (BuildStatus.SUCCESS, BuildStatus.WARNING):
            result.output_file = output_file

        return result

    def assemble_and_link(self, source_file: Path, output_file: Path,
                          org_address: int = 0xFF0000,
                          include_dirs: Optional[list[Path]] = None,
                          output_format: Optional[str] = None) -> BuildResult:
        """Convenience method to assemble and link in one step.

        Args:
            source_file: Source .aii file
            output_file: Final output .bin file
            org_address: Origin address for linking
            include_dirs: Include directories for assembly
            output_format: linkiigs output format ("binary" for flat ROM bytes,
                None = OMF default). Threaded through to link().

        Returns:
            BuildResult from linking (or assembly if it failed)
        """
        # Create temp object file path
        obj_file = source_file.with_suffix('.obj')

        # Assemble
        asm_result = self.assemble(source_file, obj_file, include_dirs)
        if asm_result.status == BuildStatus.ERROR:
            return asm_result

        # Link
        link_result = self.link([obj_file], output_file, org_address,
                                output_format=output_format)

        # Combine messages
        link_result.messages = asm_result.messages + link_result.messages

        return link_result

    def check_tools_available(self) -> dict[str, bool]:
        """Check which tools are available.

        Returns:
            Dictionary of tool name -> availability
        """
        return {
            'asmiigs': self._find_tool(self.asmiigs_path) is not None,
            'linkiigs': self._find_tool(self.linkiigs_path) is not None,
        }
