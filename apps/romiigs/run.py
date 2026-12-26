#!/usr/bin/env python3
"""
romiigs Launcher

Simple launcher script for the romiigs application.
Run directly with: python run.py [rom_file]
"""

import sys
from pathlib import Path

# Add src to path for development
src_path = Path(__file__).parent / "src"
if src_path.exists():
    sys.path.insert(0, str(src_path))

from romiigs.app import main

if __name__ == "__main__":
    sys.exit(main())
