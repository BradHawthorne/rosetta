"""
GS/OS Source Code Manager - Auto-download and manage Apple IIGS System 6 source.

Downloads from Internet Archive if source is not found locally.
"""

import os
import tarfile
import tempfile
import urllib.request
import urllib.error
from pathlib import Path
from typing import Optional, Callable
from dataclasses import dataclass

from .logging_config import get_logger

logger = get_logger(__name__)

# Source archive download URL. Override with the ROMIIGS_SOURCE_URL env var;
# the default points to a generic GS/OS source tarball location.
ARCHIVE_URL = os.environ.get(
    "ROMIIGS_SOURCE_URL",
    "https://archive.org/download/gsos601_source/gsos601_source.tar",
)
ARCHIVE_SIZE_MB = 42.5  # Approximate size for progress reporting

# Default locations to search for source
# Note: Project-relative path is computed at runtime in SourceManager
DEFAULT_SOURCE_LOCATIONS = [
    Path.home() / ".romiigs" / "source" / "GSOS_601",
    Path.home() / "GSOS_601_Source",
]

# Key directories that should exist if source is properly extracted
VALIDATION_DIRS = [
    "GSFirmware",
    "GSToolbox",
    "GS.OS",
]


@dataclass
class DownloadProgress:
    """Progress information for source download."""
    bytes_downloaded: int
    total_bytes: int
    percent: float
    status: str


class SourceManager:
    """Manages GS/OS source code location and auto-download."""

    def __init__(self, source_path: Optional[Path] = None):
        """
        Initialize source manager.

        Args:
            source_path: Explicit path to source. If None, searches default locations.
        """
        self._explicit_path = source_path
        self._cached_path: Optional[Path] = None
        self._download_in_progress = False

    @property
    def source_path(self) -> Optional[Path]:
        """Get the path to the source code, or None if not found."""
        if self._cached_path and self._cached_path.exists():
            return self._cached_path

        # Check explicit path first
        if self._explicit_path and self._validate_source_path(self._explicit_path):
            self._cached_path = self._explicit_path
            return self._cached_path

        # Search default locations, starting with project-relative path.
        # Resolve the repo root via the shared marker-based resolver
        # (CWD-independent); fall back to the parent-count only if unfound.
        from .paths import find_repo_root

        here = Path(__file__).parent
        project_root = find_repo_root() or here.parent.parent.parent.parent
        search_locations = [
            project_root / "reference" / "original_601",  # Project-local reference
            *DEFAULT_SOURCE_LOCATIONS,
        ]

        for location in search_locations:
            if self._validate_source_path(location):
                self._cached_path = location
                logger.info(f"Found GS/OS source at: {location}")
                return self._cached_path

        return None

    @property
    def is_available(self) -> bool:
        """Check if source code is available."""
        return self.source_path is not None

    @property
    def default_install_path(self) -> Path:
        """Get the default installation path for downloaded source."""
        return Path.home() / ".romiigs" / "source" / "GSOS_601"

    def _validate_source_path(self, path: Path) -> bool:
        """Validate that a path contains the GS/OS source structure."""
        if not path.exists() or not path.is_dir():
            return False

        # Check for key directories
        for subdir in VALIDATION_DIRS:
            if not (path / subdir).exists():
                return False

        return True

    def get_firmware_path(self) -> Optional[Path]:
        """Get path to GSFirmware directory."""
        if self.source_path:
            return self.source_path / "GSFirmware"
        return None

    def get_toolbox_path(self) -> Optional[Path]:
        """Get path to GSToolbox directory."""
        if self.source_path:
            return self.source_path / "GSToolbox"
        return None

    def get_os_path(self) -> Optional[Path]:
        """Get path to GS.OS directory."""
        if self.source_path:
            return self.source_path / "GS.OS"
        return None

    def download_source(
        self,
        target_path: Optional[Path] = None,
        progress_callback: Optional[Callable[[DownloadProgress], None]] = None
    ) -> bool:
        """
        Download GS/OS source from Internet Archive.

        Args:
            target_path: Where to extract the source. Defaults to ~/.romiigs/source/GSOS_601
            progress_callback: Optional callback for progress updates

        Returns:
            True if download and extraction succeeded
        """
        if self._download_in_progress:
            logger.warning("Download already in progress")
            return False

        target = target_path or self.default_install_path
        target.mkdir(parents=True, exist_ok=True)

        self._download_in_progress = True
        temp_file = None

        try:
            # Report starting
            if progress_callback:
                progress_callback(DownloadProgress(
                    bytes_downloaded=0,
                    total_bytes=int(ARCHIVE_SIZE_MB * 1024 * 1024),
                    percent=0.0,
                    status="Connecting to Internet Archive..."
                ))

            logger.info(f"Downloading GS/OS source from {ARCHIVE_URL}")

            # Create temp file for download
            temp_fd, temp_path = tempfile.mkstemp(suffix='.tar')
            temp_file = Path(temp_path)
            os.close(temp_fd)

            # Download with progress
            request = urllib.request.Request(
                ARCHIVE_URL,
                headers={'User-Agent': 'romiigs/2.0 (Apple IIGS ROM Explorer)'}
            )

            with urllib.request.urlopen(request, timeout=60) as response:
                total_size = int(response.headers.get('Content-Length', ARCHIVE_SIZE_MB * 1024 * 1024))
                bytes_downloaded = 0
                chunk_size = 64 * 1024  # 64KB chunks

                with open(temp_file, 'wb') as f:
                    while True:
                        chunk = response.read(chunk_size)
                        if not chunk:
                            break
                        f.write(chunk)
                        bytes_downloaded += len(chunk)

                        if progress_callback:
                            progress_callback(DownloadProgress(
                                bytes_downloaded=bytes_downloaded,
                                total_bytes=total_size,
                                percent=(bytes_downloaded / total_size) * 100,
                                status=f"Downloading... {bytes_downloaded // (1024*1024)}MB / {total_size // (1024*1024)}MB"
                            ))

            logger.info(f"Download complete: {bytes_downloaded} bytes")

            # Extract tar
            if progress_callback:
                progress_callback(DownloadProgress(
                    bytes_downloaded=bytes_downloaded,
                    total_bytes=total_size,
                    percent=100.0,
                    status="Extracting archive..."
                ))

            logger.info(f"Extracting to {target}")

            with tarfile.open(temp_file, 'r') as tar:
                # Get the top-level directory name from the tar
                members = tar.getmembers()
                if members:
                    # Extract to target (Python 3.11+ supports filter=)
                    try:
                        tar.extractall(path=target, filter='data')
                    except TypeError:
                        tar.extractall(path=target)

            # Check if extraction created a subdirectory
            # The tar might have a single top-level directory
            subdirs = list(target.iterdir())
            if len(subdirs) == 1 and subdirs[0].is_dir():
                # Move contents up one level
                extracted_dir = subdirs[0]
                for item in extracted_dir.iterdir():
                    item.rename(target / item.name)
                extracted_dir.rmdir()

            # Validate extraction
            if self._validate_source_path(target):
                self._cached_path = target
                logger.info(f"GS/OS source successfully installed to {target}")

                if progress_callback:
                    progress_callback(DownloadProgress(
                        bytes_downloaded=bytes_downloaded,
                        total_bytes=total_size,
                        percent=100.0,
                        status="Installation complete!"
                    ))
                return True
            else:
                logger.error(f"Extraction succeeded but validation failed at {target}")
                return False

        except urllib.error.URLError as e:
            logger.error(f"Network error downloading source: {e}")
            if progress_callback:
                progress_callback(DownloadProgress(
                    bytes_downloaded=0,
                    total_bytes=0,
                    percent=0.0,
                    status=f"Download failed: {e}"
                ))
            return False
        except tarfile.TarError as e:
            logger.error(f"Error extracting archive: {e}")
            return False
        except Exception as e:
            logger.error(f"Unexpected error: {e}")
            return False
        finally:
            self._download_in_progress = False
            # Clean up temp file
            if temp_file and temp_file.exists():
                try:
                    temp_file.unlink()
                except:
                    pass

    def resolve_source_file(self, relative_path: str) -> Optional[Path]:
        """
        Resolve a relative source file path to absolute path.

        Args:
            relative_path: Path like "GSFirmware/Firmware.Equates.aii"

        Returns:
            Absolute path if found, None otherwise
        """
        if not self.source_path:
            return None

        # Try exact path
        full_path = self.source_path / relative_path
        if full_path.exists():
            return full_path

        # Try with different directory prefixes
        for prefix in ["", "GSFirmware/", "GSToolbox/", "GS.OS/"]:
            # Remove prefix if it's already there
            clean_path = relative_path
            for p in ["GSFirmware/", "GSToolbox/", "GS.OS/"]:
                if clean_path.startswith(p):
                    clean_path = clean_path[len(p):]
                    break

            test_path = self.source_path / prefix / clean_path
            if test_path.exists():
                return test_path

        return None


# Global singleton instance
_source_manager: Optional[SourceManager] = None


def get_source_manager() -> SourceManager:
    """Get the global source manager instance."""
    global _source_manager
    if _source_manager is None:
        _source_manager = SourceManager()
    return _source_manager


def ensure_source_available(
    progress_callback: Optional[Callable[[DownloadProgress], None]] = None
) -> bool:
    """
    Ensure GS/OS source is available, downloading if necessary.

    Args:
        progress_callback: Optional callback for download progress

    Returns:
        True if source is available (was found or successfully downloaded)
    """
    manager = get_source_manager()

    if manager.is_available:
        logger.info(f"GS/OS source available at: {manager.source_path}")
        return True

    logger.info("GS/OS source not found, downloading from Internet Archive...")
    return manager.download_source(progress_callback=progress_callback)
