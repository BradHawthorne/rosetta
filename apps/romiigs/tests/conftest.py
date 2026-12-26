"""Pytest configuration and fixtures for ROM Explorer tests."""

import os
import re
import pytest
from pathlib import Path


# Force Qt into offscreen mode for the whole test session.  Synthetic
# test ROMs trip modal dialogs (most notably "New ROM Version Detected")
# whose `.exec()` call blocks and, without a platform plugin that can
# dismiss them, can appear to pop repeatedly as each test in a suite
# re-instantiates MainWindow.  Setting QT_QPA_PLATFORM=offscreen before
# PySide6 is imported prevents any visible window from appearing.
os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

import importlib.util as _ilu
collect_ignore: list[str] = []
if _ilu.find_spec("PySide6") is None:
    collect_ignore = [
        "test_build_panel.py", "test_dependency_graph.py", "test_diff_view.py",
        "test_function_browser.py", "test_gui_integration.py", "test_hex_search.py",
        "test_hex_undo.py", "test_hex_view.py", "test_memory_map.py",
        "test_source_correlation.py", "test_theme_subscription.py",
        "test_validation_dialog.py",
    ]


# --- test classification + environment gating -------------------------------
# A test module is "GUI" if it pulls in PySide6 / the romiigs.ui layer; those
# tests instantiate Qt windows and are SLOW (~1s each), vs the sub-second core
# tests. conftest auto-applies the `gui` marker by SCANNING the test file (so
# new UI test modules are picked up automatically — no per-test decoration),
# letting the build gate run the fast core suite with `-m "not gui"` and the
# GUI suite on demand. Separately, `ollama`-marked tests are skipped (not
# errored) when no local Ollama server answers, so the suite is green on a
# plain checkout / CI box without a live LLM.
_GUI_IMPORT_RE = re.compile(r"import PySide6|from PySide6|romiigs\.ui|MainWindow|QApplication")
_gui_file_cache: dict[str, bool] = {}
_ollama_up: "bool | None" = None


def _is_gui_test_file(path) -> bool:
    key = str(path)
    if key not in _gui_file_cache:
        try:
            _gui_file_cache[key] = bool(_GUI_IMPORT_RE.search(Path(key).read_text("utf-8", errors="ignore")))
        except OSError:
            _gui_file_cache[key] = False
    return _gui_file_cache[key]


def _ollama_reachable() -> bool:
    """One-shot, cached: does a local Ollama server answer?"""
    global _ollama_up
    if _ollama_up is None:
        try:
            import ollama
            ollama.list()
            _ollama_up = True
        except Exception:
            _ollama_up = False
    return _ollama_up


def pytest_collection_modifyitems(config, items):
    gui_marker = pytest.mark.gui
    skip_ollama = pytest.mark.skip(reason="no local Ollama server reachable")
    ollama_ok = None
    for item in items:
        if _is_gui_test_file(getattr(item, "path", None) or item.fspath):
            item.add_marker(gui_marker)
        if "ollama" in item.keywords:
            if ollama_ok is None:
                ollama_ok = _ollama_reachable()
            if not ollama_ok:
                item.add_marker(skip_ollama)


@pytest.fixture(autouse=True)
def _suppress_qt_modal_dialogs(monkeypatch):
    """Auto-applied: monkeypatch QMessageBox modal methods to return a
    default value immediately instead of blocking on `.exec()`.  Keeps
    tests that trigger informational popups (like unknown-bank ROMs)
    from stalling or spamming the user.
    """
    try:
        from PySide6.QtWidgets import QMessageBox
    except ImportError:
        return
    monkeypatch.setattr(QMessageBox, "exec", lambda self, *a, **kw: QMessageBox.StandardButton.Ok)
    monkeypatch.setattr(QMessageBox, "exec_", lambda self, *a, **kw: QMessageBox.StandardButton.Ok, raising=False)
    monkeypatch.setattr(QMessageBox, "information", staticmethod(lambda *a, **kw: QMessageBox.StandardButton.Ok))
    monkeypatch.setattr(QMessageBox, "warning", staticmethod(lambda *a, **kw: QMessageBox.StandardButton.Ok))
    monkeypatch.setattr(QMessageBox, "critical", staticmethod(lambda *a, **kw: QMessageBox.StandardButton.Ok))
    monkeypatch.setattr(QMessageBox, "question", staticmethod(lambda *a, **kw: QMessageBox.StandardButton.Yes))


@pytest.fixture
def sample_rom_data() -> bytes:
    """Create a minimal valid 256KB ROM-like structure."""
    # Create 256KB of data
    data = bytearray(256 * 1024)

    # Fill with pattern
    for i in range(len(data)):
        data[i] = i & 0xFF

    # Add Bank $FF reset vector at $FFFC (offset 0x3FFFC)
    # Points to $FA00
    data[0x3FFFC] = 0x00  # Low byte
    data[0x3FFFD] = 0xFA  # High byte

    # Add IRQ vector at $FFFE (offset 0x3FFFE)
    data[0x3FFFE] = 0x00
    data[0x3FFFF] = 0xFB

    # Add Serial driver signature at start of Bank $FF (offset 0x30000)
    # JMP $000C = 4C 0C 00
    data[0x30000] = 0x4C  # JMP opcode
    data[0x30001] = 0x0C  # Low byte of $000C
    data[0x30002] = 0x00  # High byte of $000C

    return bytes(data)


@pytest.fixture
def sample_rom_128k() -> bytes:
    """Create a minimal 128KB ROM structure.

    Standard 128KB layout: Bank $FE at offset 0, Bank $FF at offset 64K.
    """
    data = bytearray(128 * 1024)

    for i in range(len(data)):
        data[i] = (i * 3) & 0xFF

    # Serial driver signature at start of Bank $FF (offset 0x10000)
    # JMP $000C = 4C 0C 00
    data[0x10000] = 0x4C
    data[0x10001] = 0x0C
    data[0x10002] = 0x00

    # Reset vector at offset 0x1FFFC (end of Bank $FF)
    data[0x1FFFC] = 0x00
    data[0x1FFFD] = 0xFA

    return bytes(data)


@pytest.fixture
def sample_rom_128k_flipped() -> bytes:
    """Create a 128KB ROM with flipped bank order (like ROM 01 dumps).

    Flipped layout: Bank $FF at offset 0, Bank $FE at offset 64K.
    """
    data = bytearray(128 * 1024)

    for i in range(len(data)):
        data[i] = (i * 3) & 0xFF

    # Serial driver signature at start of file (Bank $FF at offset 0)
    # JMP $000C = 4C 0C 00
    data[0x0000] = 0x4C
    data[0x0001] = 0x0C
    data[0x0002] = 0x00

    # Reset vector at offset 0xFFFC (Bank $FF is at start)
    data[0xFFFC] = 0x00
    data[0xFFFD] = 0xFA

    return bytes(data)


@pytest.fixture
def sample_rom_256k_fe_ff_swapped() -> bytes:
    """Create a 256KB ROM with FE/FF banks swapped.

    This simulates a FE-FF chip dump order where $FF is at offset 0x20000
    and $FE is at offset 0x30000.
    """
    data = bytearray(256 * 1024)

    for i in range(len(data)):
        data[i] = i & 0xFF

    # Serial driver signature at wrong position (offset 0x20000 instead of 0x30000)
    # This is what you'd see in a raw FE-FF chip dump
    data[0x20000] = 0x4C
    data[0x20001] = 0x0C
    data[0x20002] = 0x00

    # Reset vector at wrong location (0x2FFFC instead of 0x3FFFC)
    data[0x2FFFC] = 0x00
    data[0x2FFFD] = 0xFA

    # Clear the expected reset vector location so it's not valid
    data[0x3FFFC] = 0x00
    data[0x3FFFD] = 0x00

    return bytes(data)


@pytest.fixture
def sample_rom_256k_incomplete() -> bytes:
    """Create a 256KB ROM with an incomplete bank (all zeros)."""
    data = bytearray(256 * 1024)

    for i in range(len(data)):
        data[i] = i & 0xFF

    # Serial driver signature at correct Bank $FF position
    data[0x30000] = 0x4C
    data[0x30001] = 0x0C
    data[0x30002] = 0x00

    # Reset vector
    data[0x3FFFC] = 0x00
    data[0x3FFFD] = 0xFA

    # Zero out bank $FE entirely (simulates incomplete dump like 0749)
    for i in range(0x20000, 0x30000):
        data[i] = 0x00

    return bytes(data)


@pytest.fixture
def temp_rom_file_128k_flipped(tmp_path, sample_rom_128k_flipped) -> Path:
    """Create a temporary 128KB ROM file with flipped banks."""
    rom_path = tmp_path / "test_rom_128k_flipped.bin"
    rom_path.write_bytes(sample_rom_128k_flipped)
    return rom_path


@pytest.fixture
def temp_rom_file_256k_fe_ff_swapped(tmp_path, sample_rom_256k_fe_ff_swapped) -> Path:
    """Create a temporary 256KB ROM file with FE/FF swapped."""
    rom_path = tmp_path / "test_rom_256k_swapped.bin"
    rom_path.write_bytes(sample_rom_256k_fe_ff_swapped)
    return rom_path


@pytest.fixture
def temp_rom_file_256k_incomplete(tmp_path, sample_rom_256k_incomplete) -> Path:
    """Create a temporary 256KB ROM file with incomplete bank."""
    rom_path = tmp_path / "test_rom_256k_incomplete.bin"
    rom_path.write_bytes(sample_rom_256k_incomplete)
    return rom_path


@pytest.fixture
def temp_rom_file(tmp_path, sample_rom_data) -> Path:
    """Create a temporary ROM file."""
    rom_path = tmp_path / "test_rom.bin"
    rom_path.write_bytes(sample_rom_data)
    return rom_path


@pytest.fixture
def temp_rom_file_128k(tmp_path, sample_rom_128k) -> Path:
    """Create a temporary 128KB ROM file."""
    rom_path = tmp_path / "test_rom_128k.bin"
    rom_path.write_bytes(sample_rom_128k)
    return rom_path


@pytest.fixture
def component_rom_data() -> bytes:
    """Create ROM data with recognizable component signatures."""
    data = bytearray(256 * 1024)

    # Bank $FF starts at 0x30000
    base = 0x30000

    # Serial driver signature at $FF0000 (offset 0)
    # JMP $000C
    data[base + 0x0000] = 0x4C  # JMP
    data[base + 0x0001] = 0x0C
    data[base + 0x0002] = 0x00

    # Add "SMARTPORT" string for SmartPort detection
    smartport_str = b'SMARTPORT'
    sp_offset = base + 0x5600  # SmartPort at $FF5600
    for i, b in enumerate(smartport_str):
        data[sp_offset + i] = b

    # Reset vectors
    data[base + 0xFFFC] = 0x00
    data[base + 0xFFFD] = 0xFA
    data[base + 0xFFFE] = 0x00
    data[base + 0xFFFF] = 0xFB

    return bytes(data)
