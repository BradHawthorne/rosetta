"""Rosetta toolchain integration.

Provides wrappers for the Rosetta toolchain (asmiigs, linkiigs),
ROM signature validation, and project configuration handling.
"""

from .signatures import (
    SignatureValidator,
    SignatureResult,
    SignatureStatus,
    Signature,
    BANK_FF_SIGNATURES,
    VERSION_SIGNATURES,
)

from .build_runner import (
    BuildRunner,
    BuildResult,
    BuildMessage,
    BuildStatus,
)

from .config import (
    RosettaConfig,
    BuildTarget,
    ToolPaths,
    RomDefinition,
    create_default_config,
)

from .mpw_parser import (
    MpwParser,
    MpwMakefile,
    MpwTarget,
    MpwCommand,
    MpwVariable,
    BuildProject,
    BuildProjectLoader,
    SourceFile,
    IncrementalBuildState,
)

__all__ = [
    # Signature validation
    'SignatureValidator',
    'SignatureResult',
    'SignatureStatus',
    'Signature',
    'BANK_FF_SIGNATURES',
    'VERSION_SIGNATURES',
    # Build runner
    'BuildRunner',
    'BuildResult',
    'BuildMessage',
    'BuildStatus',
    # Configuration
    'RosettaConfig',
    'BuildTarget',
    'ToolPaths',
    'RomDefinition',
    'create_default_config',
    # MPW Parser
    'MpwParser',
    'MpwMakefile',
    'MpwTarget',
    'MpwCommand',
    'MpwVariable',
    'BuildProject',
    'BuildProjectLoader',
    'SourceFile',
    'IncrementalBuildState',
]
