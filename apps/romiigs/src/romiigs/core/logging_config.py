"""Logging configuration for ROM Explorer.

Provides consistent logging setup across all modules with:
- File logging to ~/.romiigs/logs/
- Console logging (configurable level)
- Module-specific loggers
- Log rotation
"""

import logging
import logging.handlers
import os
import sys
from pathlib import Path
from typing import Optional


# Log directory
LOG_DIR = Path.home() / ".romiigs" / "logs"

# Log format strings
DETAILED_FORMAT = (
    "%(asctime)s | %(levelname)-8s | %(name)-25s | %(message)s"
)
SIMPLE_FORMAT = "%(levelname)-8s | %(name)-20s | %(message)s"
FILE_FORMAT = (
    "%(asctime)s | %(levelname)-8s | %(name)s | "
    "%(filename)s:%(lineno)d | %(message)s"
)

# Default log levels
DEFAULT_FILE_LEVEL = logging.DEBUG
DEFAULT_CONSOLE_LEVEL = logging.INFO

# Logger cache
_loggers: dict[str, logging.Logger] = {}
_initialized = False


def setup_logging(
    console_level: int = DEFAULT_CONSOLE_LEVEL,
    file_level: int = DEFAULT_FILE_LEVEL,
    log_to_file: bool = True,
    log_file: Optional[Path] = None,
    announce: bool = True,
) -> None:
    """Initialize the logging system.

    Args:
        console_level: Logging level for console output.
        file_level: Logging level for file output.
        log_to_file: Whether to log to a file.
        log_file: Custom log file path (default: ~/.romiigs/logs/romiigs.log).
        announce: Whether to emit the startup log line after initialization.
    """
    global _initialized

    if _initialized:
        return

    # Create log directory
    LOG_DIR.mkdir(parents=True, exist_ok=True)

    # Get root logger for romiigs
    root_logger = logging.getLogger("romiigs")
    root_logger.setLevel(logging.DEBUG)  # Capture all, filter at handler level

    # Console handler
    console_handler = logging.StreamHandler(sys.stdout)
    console_handler.setLevel(console_level)
    console_handler.setFormatter(logging.Formatter(SIMPLE_FORMAT))
    root_logger.addHandler(console_handler)

    # File handler with rotation
    if log_to_file:
        log_path = log_file or (LOG_DIR / "romiigs.log")
        file_handler = logging.handlers.RotatingFileHandler(
            log_path,
            maxBytes=5 * 1024 * 1024,  # 5MB
            backupCount=5,
            encoding="utf-8",
        )
        file_handler.setLevel(file_level)
        file_handler.setFormatter(logging.Formatter(FILE_FORMAT))
        root_logger.addHandler(file_handler)

    _initialized = True

    # Log startup
    if announce and os.environ.get("ROMIIGS_SUPPRESS_STARTUP_LOG") != "1":
        root_logger.info("ROM Explorer logging initialized")


def get_logger(name: str) -> logging.Logger:
    """Get a logger for a specific module.

    Args:
        name: Module name (e.g., "romiigs.core.disasm").

    Returns:
        Logger instance for the module.

    Usage:
        from romiigs.core.logging_config import get_logger
        logger = get_logger(__name__)
        logger.info("Loading ROM file")
        logger.debug("ROM size: %d bytes", len(data))
    """
    if name not in _loggers:
        # Ensure logging is initialized
        if not _initialized:
            setup_logging()

        _loggers[name] = logging.getLogger(name)

    return _loggers[name]


def set_level(level: int, handler_type: str = "all") -> None:
    """Change the logging level at runtime.

    Args:
        level: New logging level (e.g., logging.DEBUG).
        handler_type: "console", "file", or "all".
    """
    root_logger = logging.getLogger("romiigs")

    for handler in root_logger.handlers:
        if handler_type == "all":
            handler.setLevel(level)
        elif handler_type == "console" and isinstance(handler, logging.StreamHandler):
            if not isinstance(handler, logging.FileHandler):
                handler.setLevel(level)
        elif handler_type == "file" and isinstance(handler, logging.FileHandler):
            handler.setLevel(level)


def enable_debug() -> None:
    """Enable debug logging for all handlers."""
    set_level(logging.DEBUG, "all")


def disable_debug() -> None:
    """Disable debug logging (set to INFO)."""
    set_level(logging.INFO, "console")


class LoggerMixin:
    """Mixin class that provides a logger property.

    Usage:
        class MyClass(LoggerMixin):
            def do_something(self):
                self.logger.info("Doing something")
    """

    @property
    def logger(self) -> logging.Logger:
        """Get logger for this class."""
        if not hasattr(self, "_logger"):
            self._logger = get_logger(
                f"{self.__class__.__module__}.{self.__class__.__name__}"
            )
        return self._logger


# Convenience function for quick logging without setup
def log_exception(logger: logging.Logger, msg: str, exc: Exception) -> None:
    """Log an exception with traceback.

    Args:
        logger: Logger instance to use.
        msg: Message describing the context.
        exc: Exception that was caught.
    """
    logger.exception("%s: %s", msg, exc)


# Performance logging context manager
class log_timing:
    """Context manager for timing code sections.

    Usage:
        with log_timing(logger, "ROM loading"):
            load_rom(path)
        # Logs: "ROM loading completed in 0.234s"
    """

    def __init__(self, logger: logging.Logger, operation: str):
        self.logger = logger
        self.operation = operation
        self.start_time = 0.0

    def __enter__(self):
        import time
        self.start_time = time.perf_counter()
        self.logger.debug("%s started", self.operation)
        return self

    def __exit__(self, exc_type, exc_val, exc_tb):
        import time
        elapsed = time.perf_counter() - self.start_time
        if exc_type is None:
            self.logger.info("%s completed in %.3fs", self.operation, elapsed)
        else:
            self.logger.error(
                "%s failed after %.3fs: %s", self.operation, elapsed, exc_val
            )
        return False  # Don't suppress exceptions
