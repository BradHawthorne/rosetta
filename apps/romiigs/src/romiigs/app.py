"""ROM Explorer application entry point."""

import argparse
import logging
import sys
from pathlib import Path

from PySide6.QtWidgets import QApplication
from PySide6.QtCore import Qt
from PySide6.QtGui import QFont

from . import __version__
from .core.logging_config import setup_logging, get_logger
from .ui.main_window import MainWindow
from .ui.themes import ThemeManager, ThemeMode

logger = get_logger(__name__)


def parse_args():
    """Parse command-line arguments."""
    parser = argparse.ArgumentParser(
        description="ROM Explorer - Apple IIGS ROM analysis tool"
    )
    parser.add_argument(
        "rom_file",
        nargs="?",
        type=Path,
        help="ROM file to open on startup",
    )
    parser.add_argument(
        "--debug",
        action="store_true",
        help="Enable debug logging",
    )
    parser.add_argument(
        "--no-log-file",
        action="store_true",
        help="Disable logging to file",
    )
    return parser.parse_args()


def main():
    """Main entry point for ROM Explorer."""
    args = parse_args()

    # Initialize logging
    console_level = logging.DEBUG if args.debug else logging.INFO
    setup_logging(
        console_level=console_level,
        log_to_file=not args.no_log_file,
    )

    logger.info("ROM Explorer starting")
    logger.debug("Arguments: %s", args)

    # Enable high DPI scaling
    QApplication.setHighDpiScaleFactorRoundingPolicy(
        Qt.HighDpiScaleFactorRoundingPolicy.PassThrough
    )

    app = QApplication(sys.argv)
    app.setApplicationName("ROM Explorer")
    app.setApplicationVersion(__version__)
    app.setOrganizationName("Rosetta")
    app.setOrganizationDomain("rosetta.dev")

    # Set default font
    font = QFont("Consolas", 10)
    if not font.exactMatch():
        font = QFont("Courier New", 10)
    app.setFont(font)
    logger.debug("Font set to %s", font.family())

    # Apply default theme (dark)
    ThemeManager.instance().set_theme(ThemeMode.DARK, app)
    logger.debug("Theme applied: DARK")

    # Create and show main window
    window = MainWindow()
    window.show()
    logger.info("Main window displayed")

    # Load ROM file if passed as argument
    if args.rom_file and args.rom_file.exists():
        logger.info("Loading ROM from command line: %s", args.rom_file)
        window.load_rom(args.rom_file)
    elif args.rom_file:
        logger.warning("ROM file not found: %s", args.rom_file)

    logger.info("Entering main event loop")
    result = app.exec()
    logger.info("ROM Explorer exiting with code %d", result)
    return result


if __name__ == "__main__":
    sys.exit(main())
