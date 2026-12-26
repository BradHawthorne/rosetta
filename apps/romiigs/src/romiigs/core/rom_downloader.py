"""
ROM Downloader - Download Apple IIGS ROM images from mirrors.apple2.org.za

Provides automatic download of ROM images when not available locally.
"""

import hashlib
import os
import tempfile
import urllib.request
import urllib.error
from pathlib import Path
from typing import Optional, Callable, List
from dataclasses import dataclass
from enum import Enum

from .logging_config import get_logger

logger = get_logger(__name__)

# Base URL for ROM downloads
ROM_MIRROR_BASE = "https://mirrors.apple2.org.za/Apple%20II%20Documentation%20Project/Computers/Apple%20II/Apple%20IIGS/ROM%20Images/"


class RomVersion(Enum):
    """Known ROM versions."""
    ROM_00 = "rom00"
    ROM_01 = "rom01"
    ROM_03 = "rom03"
    ROM_03_TENSPEED = "rom03_tenspeed"
    ROM_04 = "rom04"
    ALPHA_ROM = "alpha"
    BT_ROM = "bt"
    PVT92 = "pvt92"


@dataclass
class RomInfo:
    """Information about a downloadable ROM."""
    version: RomVersion
    name: str
    filename: str
    size_kb: int
    description: str
    checksum: str = ""  # MD5 prefix if known

    @property
    def download_url(self) -> str:
        """Get the full download URL."""
        return ROM_MIRROR_BASE + urllib.request.quote(self.filename)


# Known ROM images available for download
AVAILABLE_ROMS: List[RomInfo] = [
    RomInfo(
        version=RomVersion.ROM_00,
        name="ROM 00",
        filename="Apple IIGS ROM 00 - 342-0077-A.bin",
        size_kb=128,
        description="Original Apple IIGS ROM (342-0077-A)",
        checksum="e02c5c9ec72241ab",
    ),
    RomInfo(
        version=RomVersion.ROM_01,
        name="ROM 01",
        filename="Apple IIGS ROM 01 - 342-0077-B.bin",
        size_kb=128,
        description="Apple IIGS ROM 01 (342-0077-B)",
        checksum="56fa9ed32b6d38e6",
    ),
    RomInfo(
        version=RomVersion.ROM_03,
        name="ROM 03",
        filename="Apple IIGS ROM 3.bin",
        size_kb=256,
        description="Apple IIGS ROM 3 (standard)",
        checksum="ba89edf2729a28a1",
    ),
    RomInfo(
        version=RomVersion.ROM_03_TENSPEED,
        name="ROM 03 Tenspeed",
        filename="Apple IIGS ROM 3 Tenspeed Late 1988 Early 1989.bin",
        size_kb=256,
        description="Apple IIGS ROM 3 Tenspeed (late 1988/early 1989)",
        checksum="0b1fb6455a7c0932",
    ),
    RomInfo(
        version=RomVersion.ROM_04,
        name="ROM 04 Mark Twain",
        filename="Apple IIGS ROM 4 Mark Twain.bin",
        size_kb=256,
        description="Apple IIGS ROM 4 Mark Twain (unreleased prototype)",
        checksum="9cb9224e2b5d5e95",
    ),
    RomInfo(
        version=RomVersion.ALPHA_ROM,
        name="Alpha ROM 2.0",
        filename="Apple IIGS Alpha ROM 2.0 19860310.bin",
        size_kb=128,
        description="Apple IIGS Alpha ROM 2.0 (March 10, 1986)",
        checksum="86d83a5f48418ceb",
    ),
    RomInfo(
        version=RomVersion.BT_ROM,
        name="BT ROM",
        filename="Apple IIGS BT ROM 19860626.bin",
        size_kb=128,
        description="Apple IIGS BT ROM (June 26, 1986)",
        checksum="dc18cbaa14009932",
    ),
    RomInfo(
        version=RomVersion.PVT92,
        name="PVT92 ROM",
        filename="Apple IIGS ROM from PVT92.bin",
        size_kb=128,
        description="Apple IIGS ROM from PVT92",
        checksum="20a0334c447cb069",
    ),
]


@dataclass
class DownloadProgress:
    """Progress information for ROM download."""
    bytes_downloaded: int
    total_bytes: int
    percent: float
    status: str


class RomDownloader:
    """Downloads and manages ROM images."""

    def __init__(self, rom_path: Optional[Path] = None):
        """
        Initialize ROM downloader.

        Args:
            rom_path: Path to store downloaded ROMs. Defaults to ~/.romiigs/roms/
        """
        self._rom_path = rom_path or (Path.home() / ".romiigs" / "roms")
        self._download_in_progress = False

    @property
    def rom_directory(self) -> Path:
        """Get the ROM storage directory."""
        return self._rom_path

    def ensure_directory(self) -> None:
        """Ensure the ROM directory exists."""
        self._rom_path.mkdir(parents=True, exist_ok=True)

    def get_available_roms(self) -> List[RomInfo]:
        """Get list of ROMs available for download."""
        return AVAILABLE_ROMS.copy()

    def get_rom_info(self, version: RomVersion) -> Optional[RomInfo]:
        """Get info for a specific ROM version."""
        for rom in AVAILABLE_ROMS:
            if rom.version == version:
                return rom
        return None

    def is_downloaded(self, version: RomVersion) -> bool:
        """Check if a ROM version is already downloaded."""
        rom_info = self.get_rom_info(version)
        if not rom_info:
            return False
        return self.get_rom_path(version).exists()

    def get_rom_path(self, version: RomVersion) -> Path:
        """Get the local path for a ROM version."""
        rom_info = self.get_rom_info(version)
        if rom_info:
            return self._rom_path / rom_info.filename
        return self._rom_path / f"{version.value}.bin"

    def get_downloaded_roms(self) -> List[tuple[RomVersion, Path]]:
        """Get list of ROMs that have been downloaded."""
        downloaded = []
        for rom in AVAILABLE_ROMS:
            path = self.get_rom_path(rom.version)
            if path.exists():
                downloaded.append((rom.version, path))
        return downloaded

    def download_rom(
        self,
        version: RomVersion,
        progress_callback: Optional[Callable[[DownloadProgress], None]] = None
    ) -> Optional[Path]:
        """
        Download a ROM image.

        Args:
            version: ROM version to download
            progress_callback: Optional callback for progress updates

        Returns:
            Path to downloaded ROM, or None if failed
        """
        if self._download_in_progress:
            logger.warning("Download already in progress")
            return None

        rom_info = self.get_rom_info(version)
        if not rom_info:
            logger.error(f"Unknown ROM version: {version}")
            return None

        self.ensure_directory()
        target_path = self.get_rom_path(version)

        self._download_in_progress = True

        try:
            # Report starting
            if progress_callback:
                progress_callback(DownloadProgress(
                    bytes_downloaded=0,
                    total_bytes=rom_info.size_kb * 1024,
                    percent=0.0,
                    status=f"Connecting to mirror..."
                ))

            logger.info(f"Downloading {rom_info.name} from {rom_info.download_url}")

            # Download with progress
            request = urllib.request.Request(
                rom_info.download_url,
                headers={'User-Agent': 'romiigs/2.0 (Apple IIGS ROM Explorer)'}
            )

            # Stream to a `.partial` scratch file so an abort mid-
            # download never leaves a corrupt-but-real-named file at
            # `target_path`.  On success we os.replace() the scratch
            # onto the real path atomically (same-filesystem move).
            partial_path = target_path.with_suffix(target_path.suffix + ".partial")

            with urllib.request.urlopen(request, timeout=60) as response:
                total_size = int(response.headers.get('Content-Length', rom_info.size_kb * 1024))
                bytes_downloaded = 0
                chunk_size = 32 * 1024  # 32KB chunks
                hasher = hashlib.md5()

                with open(partial_path, 'wb') as f:
                    while True:
                        chunk = response.read(chunk_size)
                        if not chunk:
                            break
                        f.write(chunk)
                        hasher.update(chunk)
                        bytes_downloaded += len(chunk)

                        if progress_callback:
                            progress_callback(DownloadProgress(
                                bytes_downloaded=bytes_downloaded,
                                total_bytes=total_size,
                                percent=(bytes_downloaded / total_size) * 100,
                                status=f"Downloading {rom_info.name}... {bytes_downloaded // 1024}KB / {total_size // 1024}KB"
                            ))

            # Verify MD5 prefix if the catalog provides one.  The
            # `checksum` field stores just the leading 16 hex chars
            # (see RomInfo definitions).  An empty string means the
            # catalog has no known hash — download is accepted without
            # verification in that case, but we log it.
            actual_prefix = hasher.hexdigest()[:len(rom_info.checksum)] if rom_info.checksum else ""
            if rom_info.checksum:
                if actual_prefix.lower() != rom_info.checksum.lower():
                    partial_path.unlink(missing_ok=True)
                    logger.error(
                        f"Checksum mismatch for {rom_info.name}: "
                        f"expected {rom_info.checksum}, got {actual_prefix}"
                    )
                    if progress_callback:
                        progress_callback(DownloadProgress(
                            bytes_downloaded=bytes_downloaded,
                            total_bytes=total_size,
                            percent=100.0,
                            status=f"Checksum mismatch — download rejected",
                        ))
                    return None
            else:
                logger.warning(
                    f"No catalog checksum for {rom_info.name}; accepting "
                    f"{rom_info.size_kb}KB download without MD5 verification"
                )

            # Atomic rename onto the final path.  os.replace is atomic
            # on POSIX and on Windows when both paths are on the same
            # volume (which they are — partial is target + ".partial").
            os.replace(partial_path, target_path)

            logger.info(f"Download complete: {target_path}")

            if progress_callback:
                progress_callback(DownloadProgress(
                    bytes_downloaded=total_size,
                    total_bytes=total_size,
                    percent=100.0,
                    status=f"Downloaded {rom_info.name}"
                ))

            return target_path

        except urllib.error.URLError as e:
            logger.error(f"Network error downloading ROM: {e}")
            if progress_callback:
                progress_callback(DownloadProgress(
                    bytes_downloaded=0,
                    total_bytes=0,
                    percent=0.0,
                    status=f"Download failed: {e}"
                ))
            # Clean up partial download (never touches the final path)
            partial_path = target_path.with_suffix(target_path.suffix + ".partial")
            partial_path.unlink(missing_ok=True)
            return None
        except Exception as e:
            logger.error(f"Unexpected error: {e}")
            partial_path = target_path.with_suffix(target_path.suffix + ".partial")
            partial_path.unlink(missing_ok=True)
            return None
        finally:
            self._download_in_progress = False

    def download_all(
        self,
        progress_callback: Optional[Callable[[DownloadProgress], None]] = None
    ) -> List[Path]:
        """
        Download all available ROMs.

        Args:
            progress_callback: Optional callback for progress updates

        Returns:
            List of paths to downloaded ROMs
        """
        downloaded = []
        for rom in AVAILABLE_ROMS:
            if not self.is_downloaded(rom.version):
                path = self.download_rom(rom.version, progress_callback)
                if path:
                    downloaded.append(path)
        return downloaded


# Global singleton instance
_rom_downloader: Optional[RomDownloader] = None


def get_rom_downloader() -> RomDownloader:
    """Get the global ROM downloader instance."""
    global _rom_downloader
    if _rom_downloader is None:
        _rom_downloader = RomDownloader()
    return _rom_downloader
