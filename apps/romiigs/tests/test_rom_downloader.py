"""Tests for romiigs.core.rom_downloader.

Phase 4.6 regression coverage: the download path now writes to a
`.partial` scratch file and atomically renames on success, verifying
the MD5 prefix against the catalog before accepting the bytes.  A
corrupt mirror, an abort mid-download, or a hostile redirect all
must fail closed — the real target path is never touched with
unverified bytes.
"""

import hashlib
import io
import logging
from pathlib import Path
from unittest.mock import patch

import pytest

from romiigs.core.rom_downloader import RomDownloader, RomInfo, RomVersion


class _FakeResponse:
    """Context-manager wrapper around a BytesIO for urlopen mocking."""

    def __init__(self, body: bytes, content_length: int | None = None):
        self._buf = io.BytesIO(body)
        self.headers = {
            "Content-Length": str(content_length if content_length is not None else len(body))
        }

    def __enter__(self):
        return self

    def __exit__(self, *a):
        self._buf.close()
        return False

    def read(self, n=-1):
        return self._buf.read(n) if n > 0 else self._buf.read()


def _make_fake_rom(size_kb: int = 128) -> bytes:
    data = bytearray(size_kb * 1024)
    for i in range(len(data)):
        data[i] = i & 0xFF
    return bytes(data)


@pytest.fixture
def downloader(tmp_path: Path) -> RomDownloader:
    return RomDownloader(rom_path=tmp_path / "roms")


@pytest.fixture
def fake_rom_info() -> RomInfo:
    """A RomInfo with a checksum set per-test.  Uses ROM_03 as the
    version slot so the test-only record can override catalog lookup
    via monkeypatch without touching real catalog entries."""
    return RomInfo(
        version=RomVersion.ROM_03,
        name="Fake Test ROM",
        filename="fake_test.rom",
        size_kb=128,
        description="unit-test fixture",
    )


class TestAtomicDownload:

    def test_successful_download_places_bytes_at_target(
        self, downloader, fake_rom_info, monkeypatch
    ):
        """Valid bytes + matching catalog checksum → file at target path."""
        body = _make_fake_rom(fake_rom_info.size_kb)
        fake_rom_info.checksum = hashlib.md5(body).hexdigest()[:16]

        monkeypatch.setattr(downloader, "get_rom_info", lambda v: fake_rom_info)
        with patch("urllib.request.urlopen", return_value=_FakeResponse(body)):
            result = downloader.download_rom(RomVersion.ROM_03)

        assert result is not None
        assert result.exists()
        assert result.read_bytes() == body
        assert not result.with_suffix(result.suffix + ".partial").exists()

    def test_checksum_mismatch_rejects_file(
        self, downloader, fake_rom_info, monkeypatch
    ):
        """Bytes don't hash to catalog prefix → no file at target."""
        body = _make_fake_rom(fake_rom_info.size_kb)
        fake_rom_info.checksum = "deadbeefcafe1234"  # wrong on purpose

        monkeypatch.setattr(downloader, "get_rom_info", lambda v: fake_rom_info)
        with patch("urllib.request.urlopen", return_value=_FakeResponse(body)):
            result = downloader.download_rom(RomVersion.ROM_03)

        assert result is None
        target = downloader.get_rom_path(RomVersion.ROM_03)
        assert not target.exists(), "Target must not be written on checksum mismatch"
        assert not target.with_suffix(target.suffix + ".partial").exists()

    def test_no_catalog_checksum_accepts_with_warning(
        self, downloader, fake_rom_info, monkeypatch
    ):
        """Empty `checksum` field → accept but warn.

        Patches the module's `logger` directly rather than using
        caplog, because other tests in the suite may have flipped
        `logger.propagate` off via romiigs.cli.main's `setup_logging`
        singleton (pre-Phase-11) and the pytest capture machinery
        wouldn't see the message then.
        """
        body = _make_fake_rom(fake_rom_info.size_kb)
        fake_rom_info.checksum = ""

        monkeypatch.setattr(downloader, "get_rom_info", lambda v: fake_rom_info)

        warnings_captured: list[str] = []
        from romiigs.core import rom_downloader as rd_mod

        class _Spy:
            def warning(self, msg, *args):
                warnings_captured.append(msg % args if args else msg)

            def __getattr__(self, name):
                return lambda *a, **kw: None

        monkeypatch.setattr(rd_mod, "logger", _Spy())

        with patch("urllib.request.urlopen", return_value=_FakeResponse(body)):
            result = downloader.download_rom(RomVersion.ROM_03)

        assert result is not None
        assert result.read_bytes() == body
        assert any("without MD5 verification" in m for m in warnings_captured), (
            f"Missing MD5-verification warning; got: {warnings_captured}"
        )

    def test_network_error_leaves_no_target_file(
        self, downloader, fake_rom_info, monkeypatch
    ):
        """urllib.error.URLError → return None, no target file, no partial."""
        import urllib.error

        monkeypatch.setattr(downloader, "get_rom_info", lambda v: fake_rom_info)
        with patch("urllib.request.urlopen", side_effect=urllib.error.URLError("mirror down")):
            result = downloader.download_rom(RomVersion.ROM_03)

        assert result is None
        target = downloader.get_rom_path(RomVersion.ROM_03)
        assert not target.exists()
        assert not target.with_suffix(target.suffix + ".partial").exists()
