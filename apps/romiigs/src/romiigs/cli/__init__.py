"""
ROM CLI tools for Apple IIGS ROM manipulation.

This module provides standalone CLI utilities for:
- main: Unified CLI with ROM inspection helpers and subcommands
- slice_rom: Extract banks and components from ROM images
- compare_bin: Binary file comparison with hex diff output
- check_signatures: Verify ROM Bank $FF signatures
- deploy: Split a ROM image into per-chip flash binaries with deploy asserts
"""

from .main import main
from .slice_rom import main as slice_rom_main
from .compare_bin import main as compare_bin_main
from .check_signatures import main as check_signatures_main
from .deploy import main as deploy_main

__all__ = [
    'main',
    'slice_rom_main',
    'compare_bin_main',
    'check_signatures_main',
    'deploy_main',
]
