"""Rosetta project configuration handling.

Provides loading/saving of rosetta.toml configuration files for
managing build settings, tool paths, and project structure.
"""

from dataclasses import dataclass, field
from pathlib import Path
from typing import Optional
import os

# Handle Python <3.11 where tomllib doesn't exist
try:
    import tomllib
except ImportError:
    import tomli as tomllib  # type: ignore

import tomli_w


@dataclass
class ToolPaths:
    """Paths to Rosetta toolchain executables."""
    bin_dir: Optional[Path] = None
    asmiigs: Optional[Path] = None
    linkiigs: Optional[Path] = None
    reziigs: Optional[Path] = None
    deasmiigs: Optional[Path] = None
    runiigs: Optional[Path] = None
    lspiigs: Optional[Path] = None

    def to_dict(self) -> dict:
        return {
            'bin_dir': str(self.bin_dir) if self.bin_dir else None,
            'asmiigs': str(self.asmiigs) if self.asmiigs else None,
            'linkiigs': str(self.linkiigs) if self.linkiigs else None,
            'reziigs': str(self.reziigs) if self.reziigs else None,
            'deasmiigs': str(self.deasmiigs) if self.deasmiigs else None,
            'runiigs': str(self.runiigs) if self.runiigs else None,
            'lspiigs': str(self.lspiigs) if self.lspiigs else None,
        }

    @classmethod
    def from_dict(cls, data: dict) -> "ToolPaths":
        def _get(name: str) -> Optional[str]:
            if name in data and data.get(name):
                return data.get(name)
            dash = name.replace("_", "-")
            if dash in data and data.get(dash):
                return data.get(dash)
            return None

        return cls(
            bin_dir=Path(_get('bin_dir')) if _get('bin_dir') else None,
            asmiigs=Path(_get('asmiigs')) if _get('asmiigs') else None,
            linkiigs=Path(_get('linkiigs')) if _get('linkiigs') else None,
            reziigs=Path(_get('reziigs')) if _get('reziigs') else None,
            deasmiigs=Path(_get('deasmiigs')) if _get('deasmiigs') else None,
            runiigs=Path(_get('runiigs')) if _get('runiigs') else None,
            lspiigs=Path(_get('lspiigs')) if _get('lspiigs') else None,
        )


@dataclass
class BuildTarget:
    """A build target configuration."""
    name: str
    source: Path                    # Main source file
    output: Path                    # Output binary file
    org_address: int = 0xFF0000     # Origin address for linking
    include_dirs: list[Path] = field(default_factory=list)
    defines: dict[str, str] = field(default_factory=dict)
    description: str = ""

    def to_dict(self) -> dict:
        result = {
            'source': str(self.source),
            'output': str(self.output),
            'org_address': f"0x{self.org_address:06X}",
        }
        if self.include_dirs:
            result['include_dirs'] = [str(p) for p in self.include_dirs]
        if self.defines:
            result['defines'] = self.defines
        if self.description:
            result['description'] = self.description
        return result

    @classmethod
    def from_dict(cls, name: str, data: dict) -> "BuildTarget":
        org = data.get('org_address', '0xFF0000')
        if isinstance(org, str):
            org = int(org, 16) if org.startswith('0x') else int(org)

        return cls(
            name=name,
            source=Path(data['source']),
            output=Path(data['output']),
            org_address=org,
            include_dirs=[Path(p) for p in data.get('include_dirs', [])],
            defines=data.get('defines', {}),
            description=data.get('description', ''),
        )


@dataclass
class RomDefinition:
    """ROM file definition for validation."""
    name: str
    path: Path
    rom_type: str = "ROM04"  # ROM01, ROM03, ROM04

    def to_dict(self) -> dict:
        return {
            'path': str(self.path),
            'rom_type': self.rom_type,
        }

    @classmethod
    def from_dict(cls, name: str, data: dict) -> "RomDefinition":
        return cls(
            name=name,
            path=Path(data['path']),
            rom_type=data.get('rom_type', 'ROM04'),
        )


@dataclass
class RosettaConfig:
    """Complete Rosetta project configuration."""
    project_name: str = "Untitled Project"
    project_dir: Optional[Path] = None

    # Toolchain configuration
    tools: ToolPaths = field(default_factory=ToolPaths)

    # Build targets
    targets: dict[str, BuildTarget] = field(default_factory=dict)
    default_target: Optional[str] = None

    # ROM files for validation
    roms: dict[str, RomDefinition] = field(default_factory=dict)

    # Global include directories
    include_dirs: list[Path] = field(default_factory=list)

    # Global defines
    defines: dict[str, str] = field(default_factory=dict)

    @classmethod
    def load(cls, path: Path) -> "RosettaConfig":
        """Load configuration from a rosetta.toml file."""
        if not path.exists():
            raise FileNotFoundError(f"Config file not found: {path}")

        with open(path, 'rb') as f:
            data = tomllib.load(f)

        config = cls(project_dir=path.parent)

        # Project section
        project = data.get('project', {})
        config.project_name = project.get('name', 'Untitled Project')
        config.default_target = project.get('default_target')

        # Tools/toolchain section (support legacy [toolchain] + current [tools])
        tool_section: dict = {}
        if 'toolchain' in data:
            tool_section.update(data['toolchain'])
        if 'tools' in data:
            tool_section.update(data['tools'])

        if tool_section:
            config.tools = ToolPaths.from_dict(tool_section)

            bin_dir = config.tools.bin_dir
            if bin_dir:

                def _with_ext(tool: str) -> Path:
                    candidate = bin_dir / tool
                    if os.name == 'nt' and candidate.suffix.lower() != '.exe':
                        candidate = candidate.with_suffix('.exe')
                    return candidate

                # Fill missing tool paths from bin_dir
                if config.tools.asmiigs is None:
                    config.tools.asmiigs = _with_ext('asmiigs')
                if config.tools.linkiigs is None:
                    config.tools.linkiigs = _with_ext('linkiigs')
                if config.tools.reziigs is None:
                    config.tools.reziigs = _with_ext('reziigs')
                if config.tools.deasmiigs is None:
                    config.tools.deasmiigs = _with_ext('deasmiigs')
                if config.tools.runiigs is None:
                    config.tools.runiigs = _with_ext('runiigs')
                if config.tools.lspiigs is None:
                    config.tools.lspiigs = _with_ext('lspiigs')

        # Global includes
        config.include_dirs = [
            Path(p) for p in data.get('include_dirs', [])
        ]

        # Global defines
        config.defines = data.get('defines', {})

        # Targets section
        targets_data = data.get('targets', {})
        for name, target_data in targets_data.items():
            config.targets[name] = BuildTarget.from_dict(name, target_data)

        # ROMs section
        roms_data = data.get('roms', {})
        for name, rom_data in roms_data.items():
            config.roms[name] = RomDefinition.from_dict(name, rom_data)

        return config

    def save(self, path: Path) -> None:
        """Save configuration to a rosetta.toml file."""
        data = {
            'project': {
                'name': self.project_name,
            }
        }

        if self.default_target:
            data['project']['default_target'] = self.default_target

        # Tools section
        tools_dict = self.tools.to_dict()
        if any(v is not None for v in tools_dict.values()):
            data['tools'] = {k: v for k, v in tools_dict.items() if v is not None}

        # Global includes
        if self.include_dirs:
            data['include_dirs'] = [str(p) for p in self.include_dirs]

        # Global defines
        if self.defines:
            data['defines'] = self.defines

        # Targets
        if self.targets:
            data['targets'] = {
                name: target.to_dict()
                for name, target in self.targets.items()
            }

        # ROMs
        if self.roms:
            data['roms'] = {
                name: rom.to_dict()
                for name, rom in self.roms.items()
            }

        with open(path, 'wb') as f:
            tomli_w.dump(data, f)

    def get_target(self, name: Optional[str] = None) -> Optional[BuildTarget]:
        """Get a build target by name, or the default target."""
        if name:
            return self.targets.get(name)
        elif self.default_target:
            return self.targets.get(self.default_target)
        elif self.targets:
            return next(iter(self.targets.values()))
        return None

    def resolve_path(self, path: Path) -> Path:
        """Resolve a path relative to the project directory."""
        if path.is_absolute():
            return path
        if self.project_dir:
            return self.project_dir / path
        return path

    def get_effective_includes(self, target: Optional[BuildTarget] = None) -> list[Path]:
        """Get combined include directories (global + target-specific)."""
        includes = [self.resolve_path(p) for p in self.include_dirs]
        if target:
            includes.extend(self.resolve_path(p) for p in target.include_dirs)
        return includes

    def get_effective_defines(self, target: Optional[BuildTarget] = None) -> dict[str, str]:
        """Get combined defines (global + target-specific)."""
        defines = dict(self.defines)
        if target:
            defines.update(target.defines)
        return defines


def create_default_config(project_dir: Path, project_name: str = "ROM Project") -> RosettaConfig:
    """Create a default configuration for a new project."""
    return RosettaConfig(
        project_name=project_name,
        project_dir=project_dir,
        tools=ToolPaths(),
        targets={
            'main': BuildTarget(
                name='main',
                source=Path('src/main.aii'),
                output=Path('build/output.bin'),
                org_address=0xFF0000,
                include_dirs=[Path('src'), Path('include')],
            )
        },
        default_target='main',
        include_dirs=[Path('include')],
    )


# Example rosetta.toml format:
EXAMPLE_CONFIG = """
# Rosetta Project Configuration

[project]
name = "Bank FF Firmware"
default_target = "serial"

[tools]
asmiigs = "C:/Rosetta/bin/asmiigs.exe"
linkiigs = "C:/Rosetta/bin/linkiigs.exe"

# Global include directories
include_dirs = ["include", "macros"]

# Global defines
[defines]
ROM_VERSION = "4"
DEBUG = ""

# Build targets
[targets.serial]
source = "src/serialdrvr.aii"
output = "build/serial.bin"
org_address = "0xFF0000"
description = "Serial driver component"

[targets.monitor]
source = "src/Monitor.aii"
output = "build/monitor.bin"
org_address = "0xFF7600"
include_dirs = ["src/monitor"]
description = "System Monitor"

# ROM files for validation
[roms.rom4]
path = "roms/ROM4.bin"
rom_type = "ROM04"

[roms.rom3]
path = "roms/ROM3.bin"
rom_type = "ROM03"
"""
