"""MPW Build Script Parser.

Parses MPW (Macintosh Programmer's Workshop) style build scripts
and makefiles for integration with ROM Explorer's build system.
"""

import re
import logging
from dataclasses import dataclass, field
from pathlib import Path
from typing import List, Dict, Optional, Tuple, Set

logger = logging.getLogger(__name__)


@dataclass
class MpwVariable:
    """An MPW variable definition."""
    name: str
    value: str
    line_number: int


@dataclass
class MpwCommand:
    """An MPW command/tool invocation."""
    tool: str
    arguments: List[str]
    output_file: Optional[str] = None
    input_files: List[str] = field(default_factory=list)
    line_number: int = 0
    raw_line: str = ""


@dataclass
class MpwTarget:
    """An MPW makefile target."""
    name: str
    dependencies: List[str]
    commands: List[MpwCommand]
    line_number: int = 0


@dataclass
class MpwMakefile:
    """Parsed MPW makefile."""
    path: Path
    variables: Dict[str, MpwVariable]
    targets: Dict[str, MpwTarget]
    default_target: Optional[str] = None
    includes: List[Path] = field(default_factory=list)

    def get_variable(self, name: str) -> Optional[str]:
        """Get expanded variable value."""
        var = self.variables.get(name)
        if var:
            return self._expand_variables(var.value)
        return None

    def _expand_variables(self, value: str) -> str:
        """Expand {variable} references in a string."""
        pattern = re.compile(r'\{([^}]+)\}')

        def replace(match):
            var_name = match.group(1)
            var = self.variables.get(var_name)
            if var:
                return self._expand_variables(var.value)
            return match.group(0)  # Leave unexpanded

        return pattern.sub(replace, value)


class MpwParser:
    """Parser for MPW makefiles and build scripts."""

    # MPW variable assignment: VarName = value
    VAR_PATTERN = re.compile(r'^(\w+)\s*[≈=]\s*(.*)$')

    # MPW target: TargetName ƒ Dependency1 Dependency2
    TARGET_PATTERN = re.compile(r'^(\S+)\s*[ƒf]\s*(.*)$')

    # Continuation line (starts with tab or spaces and tool name)
    COMMAND_PATTERN = re.compile(r'^\s+(\S+)\s*(.*)$')

    # Include directive
    INCLUDE_PATTERN = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.IGNORECASE)

    # Known MPW tools
    MPW_TOOLS = {
        'AsmIIGS', 'Asm', 'Rez', 'RezIIGS', 'Link', 'LinkIIGS',
        'C', 'CPlus', 'Pascal', 'TMLPascal', 'MakeLib', 'MakeLibIIGS',
        'SetFile', 'Echo', 'Delete', 'Duplicate', 'Rename',
        'Directory', 'Files', 'Move', 'NewFolder',
    }

    def __init__(self):
        self.variables: Dict[str, MpwVariable] = {}
        self.targets: Dict[str, MpwTarget] = {}
        self.current_target: Optional[MpwTarget] = None

    def parse_file(self, path: Path) -> MpwMakefile:
        """Parse an MPW makefile."""
        self.variables = {}
        self.targets = {}
        self.current_target = None

        with open(path, 'r', encoding='utf-8', errors='replace') as f:
            lines = f.readlines()

        includes = []
        line_number = 0

        for line in lines:
            line_number += 1
            stripped = line.rstrip()

            # Skip empty lines and comments
            if not stripped or stripped.startswith('#'):
                # Check for include directive
                match = self.INCLUDE_PATTERN.match(stripped)
                if match:
                    inc_path = path.parent / match.group(1)
                    includes.append(inc_path)
                continue

            # Try to parse as variable assignment
            var_match = self.VAR_PATTERN.match(stripped)
            if var_match:
                var = MpwVariable(
                    name=var_match.group(1),
                    value=var_match.group(2).strip(),
                    line_number=line_number,
                )
                self.variables[var.name] = var
                continue

            # Try to parse as target
            target_match = self.TARGET_PATTERN.match(stripped)
            if target_match:
                deps = [d.strip() for d in target_match.group(2).split() if d.strip()]
                target = MpwTarget(
                    name=target_match.group(1),
                    dependencies=deps,
                    commands=[],
                    line_number=line_number,
                )
                self.targets[target.name] = target
                self.current_target = target
                continue

            # Try to parse as command (indented line under target)
            cmd_match = self.COMMAND_PATTERN.match(stripped)
            if cmd_match and self.current_target:
                cmd = self._parse_command(
                    cmd_match.group(1),
                    cmd_match.group(2),
                    line_number,
                    stripped,
                )
                self.current_target.commands.append(cmd)

        # Determine default target (first one)
        default = next(iter(self.targets.keys())) if self.targets else None

        return MpwMakefile(
            path=path,
            variables=self.variables,
            targets=self.targets,
            default_target=default,
            includes=includes,
        )

    def _parse_command(self, tool: str, args_str: str,
                       line_number: int, raw_line: str) -> MpwCommand:
        """Parse an MPW command line."""
        args = self._split_args(args_str)
        input_files = []
        output_file = None

        # Parse common flags
        i = 0
        filtered_args = []
        while i < len(args):
            arg = args[i]

            if arg == '-o' and i + 1 < len(args):
                output_file = args[i + 1]
                i += 2
                continue

            # Input files (not starting with -)
            if not arg.startswith('-') and '.' in arg:
                input_files.append(arg)

            filtered_args.append(arg)
            i += 1

        return MpwCommand(
            tool=tool,
            arguments=filtered_args,
            output_file=output_file,
            input_files=input_files,
            line_number=line_number,
            raw_line=raw_line,
        )

    def _split_args(self, args_str: str) -> List[str]:
        """Split argument string respecting quotes."""
        args = []
        current = []
        in_quotes = False
        quote_char = None

        for char in args_str:
            if char in '"\'':
                if in_quotes and char == quote_char:
                    in_quotes = False
                    args.append(''.join(current))
                    current = []
                elif not in_quotes:
                    in_quotes = True
                    quote_char = char
                else:
                    current.append(char)
            elif char in ' \t' and not in_quotes:
                if current:
                    args.append(''.join(current))
                    current = []
            else:
                current.append(char)

        if current:
            args.append(''.join(current))

        return args


@dataclass
class SourceFile:
    """A source file in a build project."""
    path: Path
    file_type: str  # 'asm', 'c', 'pascal', 'resource'
    object_file: Optional[Path] = None
    dependencies: Set[Path] = field(default_factory=set)
    last_modified: float = 0.0

    @property
    def needs_rebuild(self) -> bool:
        """Check if source needs rebuilding."""
        if not self.object_file or not self.object_file.exists():
            return True

        obj_mtime = self.object_file.stat().st_mtime
        if self.path.stat().st_mtime > obj_mtime:
            return True

        # Check dependencies
        for dep in self.dependencies:
            if dep.exists() and dep.stat().st_mtime > obj_mtime:
                return True

        return False


@dataclass
class BuildProject:
    """A complete build project."""
    name: str
    root_dir: Path
    sources: Dict[str, SourceFile] = field(default_factory=dict)
    targets: Dict[str, MpwTarget] = field(default_factory=dict)
    variables: Dict[str, str] = field(default_factory=dict)
    include_dirs: List[Path] = field(default_factory=list)
    makefiles: List[Path] = field(default_factory=list)

    def get_build_order(self, target_name: Optional[str] = None) -> List[str]:
        """Get targets in dependency order for building."""
        if not target_name and self.targets:
            target_name = next(iter(self.targets.keys()))

        if not target_name or target_name not in self.targets:
            return []

        visited = set()
        order = []

        def visit(name: str):
            if name in visited:
                return
            visited.add(name)

            target = self.targets.get(name)
            if target:
                for dep in target.dependencies:
                    if dep in self.targets:
                        visit(dep)
            order.append(name)

        visit(target_name)
        return order

    def get_files_to_rebuild(self) -> List[SourceFile]:
        """Get list of source files that need rebuilding."""
        return [sf for sf in self.sources.values() if sf.needs_rebuild]


class BuildProjectLoader:
    """Loads build projects from directories containing MPW makefiles."""

    # Common makefile names
    MAKEFILE_NAMES = [
        'Makefile', 'makefile', 'Make', 'make',
        'Build', 'build', 'Build.All',
    ]

    # Source file extensions
    SOURCE_EXTENSIONS = {
        '.asm': 'asm',
        '.aii': 'asm',
        '.s': 'asm',
        '.src': 'asm',
        '.c': 'c',
        '.h': 'c',
        '.p': 'pascal',
        '.pii': 'pascal',
        '.r': 'resource',
        '.rez': 'resource',
    }

    def __init__(self):
        self.parser = MpwParser()

    def load_project(self, root_dir: Path, name: Optional[str] = None) -> BuildProject:
        """Load a build project from a directory."""
        project = BuildProject(
            name=name or root_dir.name,
            root_dir=root_dir,
        )

        # Find and parse makefiles
        for mf_name in self.MAKEFILE_NAMES:
            mf_path = root_dir / mf_name
            if mf_path.exists():
                project.makefiles.append(mf_path)
                self._load_makefile(project, mf_path)

        # Scan for source files
        self._scan_sources(project, root_dir)

        # Find include directories
        for subdir in ['include', 'Include', 'macros', 'Macros', 'headers']:
            inc_dir = root_dir / subdir
            if inc_dir.exists() and inc_dir.is_dir():
                project.include_dirs.append(inc_dir)

        return project

    def _load_makefile(self, project: BuildProject, path: Path):
        """Load a makefile into the project."""
        try:
            makefile = self.parser.parse_file(path)

            # Merge variables
            for name, var in makefile.variables.items():
                project.variables[name] = var.value

            # Merge targets
            for name, target in makefile.targets.items():
                project.targets[name] = target

            # Process includes
            for inc_path in makefile.includes:
                if inc_path.exists():
                    self._load_makefile(project, inc_path)

        except Exception as e:
            logger.warning(f"Failed to parse makefile {path}: {e}")

    def _scan_sources(self, project: BuildProject, directory: Path):
        """Recursively scan for source files."""
        try:
            for item in directory.iterdir():
                if item.is_dir():
                    # Skip common non-source directories
                    if item.name.lower() in ['build', 'obj', 'bin', '.git']:
                        continue
                    self._scan_sources(project, item)

                elif item.is_file():
                    ext = item.suffix.lower()
                    if ext in self.SOURCE_EXTENSIONS:
                        sf = SourceFile(
                            path=item,
                            file_type=self.SOURCE_EXTENSIONS[ext],
                            last_modified=item.stat().st_mtime,
                        )

                        # Determine object file path
                        obj_name = item.stem + '.obj'
                        obj_dir = project.root_dir / 'build'
                        if obj_dir.exists():
                            sf.object_file = obj_dir / obj_name
                        else:
                            sf.object_file = item.with_suffix('.obj')

                        project.sources[str(item.relative_to(project.root_dir))] = sf

        except PermissionError:
            pass


@dataclass
class IncrementalBuildState:
    """State for incremental builds."""
    project_path: Path
    file_hashes: Dict[str, str] = field(default_factory=dict)
    last_build_time: float = 0.0
    successful_builds: Set[str] = field(default_factory=set)

    def save(self, path: Path):
        """Save build state to file."""
        import json
        data = {
            'project_path': str(self.project_path),
            'file_hashes': self.file_hashes,
            'last_build_time': self.last_build_time,
            'successful_builds': list(self.successful_builds),
        }
        with open(path, 'w') as f:
            json.dump(data, f, indent=2)

    @classmethod
    def load(cls, path: Path) -> 'IncrementalBuildState':
        """Load build state from file."""
        import json
        with open(path, 'r') as f:
            data = json.load(f)
        return cls(
            project_path=Path(data['project_path']),
            file_hashes=data.get('file_hashes', {}),
            last_build_time=data.get('last_build_time', 0.0),
            successful_builds=set(data.get('successful_builds', [])),
        )
