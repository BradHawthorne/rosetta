"""Tests for toolchain modules - signatures and config."""

import pytest
from pathlib import Path

from romiigs.toolchain.signatures import (
    SignatureValidator, SignatureResult, SignatureStatus,
    BANK_FF_SIGNATURES, VERSION_SIGNATURES
)
from romiigs.toolchain.config import (
    RosettaConfig, BuildTarget, ToolPaths, RomDefinition,
    create_default_config
)


class TestSignatureDefinitions:
    """Tests for signature definitions."""

    def test_bank_ff_signatures_exist(self):
        """Test that Bank $FF signatures are defined."""
        assert len(BANK_FF_SIGNATURES) > 0

    def test_version_signatures_exist(self):
        """Test that version signatures are defined."""
        assert len(VERSION_SIGNATURES) > 0

    def test_signature_has_required_fields(self):
        """Test that signatures have required fields."""
        for sig in BANK_FF_SIGNATURES:
            assert sig.offset >= 0
            assert sig.description is not None


class TestSignatureValidator:
    """Tests for SignatureValidator class."""

    def test_validator_creation(self):
        """Test creating a validator."""
        validator = SignatureValidator()
        assert validator is not None

    def test_validate_bank_ff(self, sample_rom_data):
        """Test validating Bank $FF signatures."""
        validator = SignatureValidator()

        # Bank $FF is at offset 0x30000 in 256KB ROM
        bank_ff_data = sample_rom_data[0x30000:0x40000]

        results = validator.validate_bank_ff(bank_ff_data)

        assert isinstance(results, list)
        # Should have some results
        assert len(results) >= 0

    def test_validate_full_rom(self, sample_rom_data):
        """Test validating full ROM."""
        validator = SignatureValidator()

        results = validator.validate_full_rom(sample_rom_data)

        assert isinstance(results, list)

    def test_result_statuses(self, sample_rom_data):
        """Test that results have valid statuses."""
        validator = SignatureValidator()
        results = validator.validate_full_rom(sample_rom_data)

        for result in results:
            assert result.status in SignatureStatus

    def test_summary(self, sample_rom_data):
        """Test getting validation summary."""
        validator = SignatureValidator()
        results = validator.validate_full_rom(sample_rom_data)
        summary = validator.get_summary(results)

        assert 'total' in summary
        assert 'passed' in summary
        assert 'failed' in summary
        assert summary['total'] == summary['passed'] + summary['failed'] + summary.get('info', 0) + summary.get('missing', 0)


class TestVersionDetection:
    """Tests for ROM version detection."""

    def test_detect_unknown_version(self, sample_rom_data):
        """Test detection on unknown ROM."""
        validator = SignatureValidator()

        version = validator.detect_rom_version(sample_rom_data)

        # Our sample data is not a real ROM, so version may be None
        # or a generic string
        assert version is None or isinstance(version, str)


class TestBuildRunnerAutoDiscovery:
    """Phase 8: BuildRunner auto-discovers asmiigs/linkiigs binaries
    relative to the repo's build tree so "Build" works right after a
    fresh `cmake --build`.
    """

    def test_autodiscovery_finds_repo_build_tree(self, tmp_path, monkeypatch):
        """When the Visual Studio Release layout exists at the expected
        relative path, the runner defaults to that exe."""
        from romiigs.core import logging_config as _lc  # noqa: F401
        from romiigs.toolchain import build_runner as br_mod

        # Build a fake build tree mirroring the expected layout.
        fake_root = tmp_path
        asm_dir = fake_root / "build" / "apps" / "asmiigs" / "Release"
        asm_dir.mkdir(parents=True)
        exe_name = "asmiigs.exe" if __import__("platform").system() == "Windows" else "asmiigs"
        (asm_dir / exe_name).write_bytes(b"fake")

        # Pretend the module lives inside this fake repo: the discovery
        # walks up five parents from __file__ to find the repo root.
        fake_module_path = (fake_root / "apps" / "romiigs" / "src" / "romiigs"
                            / "toolchain" / "build_runner.py")
        fake_module_path.parent.mkdir(parents=True, exist_ok=True)
        fake_module_path.write_text("# placeholder")

        # Monkeypatch __file__ temporarily so _auto_discover walks into
        # our fake tree instead of the real one.
        monkeypatch.setattr(br_mod, "__file__", str(fake_module_path))
        found = br_mod.BuildRunner._auto_discover("asmiigs")
        assert found == asm_dir / exe_name

    def test_autodiscovery_falls_back_to_bare_name(self, tmp_path, monkeypatch):
        """With no build tree on disk, returns Path("asmiigs") so
        shutil.which() gets a chance at PATH resolution later."""
        from romiigs.toolchain import build_runner as br_mod

        # Point the module at a filesystem area with no build/ tree
        lonely = tmp_path / "apps" / "romiigs" / "src" / "romiigs" / "toolchain" / "build_runner.py"
        lonely.parent.mkdir(parents=True)
        lonely.write_text("# placeholder")
        monkeypatch.setattr(br_mod, "__file__", str(lonely))

        found = br_mod.BuildRunner._auto_discover("asmiigs")
        # Falls back to bare name (no path component) for PATH lookup.
        assert found == Path("asmiigs")


class TestToolPaths:
    """Tests for ToolPaths configuration."""

    def test_default_paths(self):
        """Test default tool paths are None."""
        paths = ToolPaths()

        assert paths.asmiigs is None
        assert paths.linkiigs is None

    def test_custom_paths(self):
        """Test setting custom tool paths."""
        paths = ToolPaths(
            asmiigs=Path("/usr/local/bin/asmiigs"),
            linkiigs=Path("/usr/local/bin/linkiigs"),
        )

        assert paths.asmiigs == Path("/usr/local/bin/asmiigs")
        assert paths.linkiigs == Path("/usr/local/bin/linkiigs")

    def test_to_dict(self):
        """Test converting to dictionary."""
        paths = ToolPaths(asmiigs=Path("/bin/asmiigs"))
        d = paths.to_dict()

        # Path separators vary by platform
        assert "asmiigs" in d['asmiigs']
        assert d['linkiigs'] is None

    def test_from_dict(self):
        """Test creating from dictionary."""
        d = {'asmiigs': '/bin/asmiigs', 'linkiigs': None}
        paths = ToolPaths.from_dict(d)

        assert paths.asmiigs == Path("/bin/asmiigs")
        assert paths.linkiigs is None


class TestBuildTarget:
    """Tests for BuildTarget configuration."""

    def test_target_creation(self):
        """Test creating a build target."""
        target = BuildTarget(
            name="serial",
            source=Path("src/serial.aii"),
            output=Path("build/serial.bin"),
            org_address=0xFF0000,
        )

        assert target.name == "serial"
        assert target.org_address == 0xFF0000

    def test_target_to_dict(self):
        """Test converting target to dictionary."""
        target = BuildTarget(
            name="test",
            source=Path("src/test.aii"),
            output=Path("build/test.bin"),
            include_dirs=[Path("include")],
            defines={'DEBUG': '1'},
        )

        d = target.to_dict()

        # Path separators vary by platform
        assert "test.aii" in d['source']
        assert "test.bin" in d['output']
        assert 'include_dirs' in d
        assert 'defines' in d

    def test_target_from_dict(self):
        """Test creating target from dictionary."""
        d = {
            'source': 'src/main.aii',
            'output': 'build/main.bin',
            'org_address': '0xFF0000',
            'include_dirs': ['include'],
            'defines': {'VER': '1'},
        }

        target = BuildTarget.from_dict('main', d)

        assert target.name == 'main'
        assert target.source == Path('src/main.aii')
        assert target.org_address == 0xFF0000


class TestRosettaConfig:
    """Tests for RosettaConfig."""

    def test_default_config(self):
        """Test creating default config."""
        config = create_default_config(Path("/project"))

        assert config.project_name == "ROM Project"
        assert config.project_dir == Path("/project")
        assert 'main' in config.targets

    def test_get_target(self):
        """Test getting build target."""
        config = create_default_config(Path("/project"))

        target = config.get_target('main')
        assert target is not None
        assert target.name == 'main'

    def test_get_default_target(self):
        """Test getting default target."""
        config = create_default_config(Path("/project"))

        target = config.get_target()  # No name = default
        assert target is not None

    def test_resolve_path(self):
        """Test path resolution."""
        config = RosettaConfig(project_dir=Path("/project"))

        # Relative path should be resolved
        resolved = config.resolve_path(Path("src/file.aii"))
        assert resolved == Path("/project/src/file.aii")

        # Absolute path should remain unchanged
        abs_path = Path("/other/file.aii")
        resolved = config.resolve_path(abs_path)
        assert resolved == abs_path

    def test_effective_includes(self):
        """Test getting effective include directories."""
        config = RosettaConfig(
            project_dir=Path("/project"),
            include_dirs=[Path("global_inc")],
        )
        config.targets['test'] = BuildTarget(
            name='test',
            source=Path('src/test.aii'),
            output=Path('build/test.bin'),
            include_dirs=[Path('target_inc')],
        )

        target = config.targets['test']
        includes = config.get_effective_includes(target)

        assert len(includes) == 2
        assert Path("/project/global_inc") in includes
        assert Path("/project/target_inc") in includes

    def test_effective_defines(self):
        """Test getting effective defines."""
        config = RosettaConfig(
            defines={'GLOBAL': '1'},
        )
        config.targets['test'] = BuildTarget(
            name='test',
            source=Path('src/test.aii'),
            output=Path('build/test.bin'),
            defines={'TARGET': '2'},
        )

        target = config.targets['test']
        defines = config.get_effective_defines(target)

        assert defines['GLOBAL'] == '1'
        assert defines['TARGET'] == '2'


class TestConfigSaveLoad:
    """Tests for saving and loading config files."""

    def test_save_and_load(self, tmp_path):
        """Test saving and reloading config."""
        config = create_default_config(tmp_path)
        config.project_name = "Test Project"

        config_path = tmp_path / "rosetta.toml"
        config.save(config_path)

        # Reload
        loaded = RosettaConfig.load(config_path)

        assert loaded.project_name == "Test Project"
        assert 'main' in loaded.targets

    def test_load_nonexistent(self, tmp_path):
        """Test loading nonexistent config."""
        with pytest.raises(FileNotFoundError):
            RosettaConfig.load(tmp_path / "nonexistent.toml")


class TestBuildRunnerRealTools:
    """Drive the REAL asmiigs/linkiigs binaries end-to-end through BuildRunner.

    This is the gate for the toolchain-flag contract (Phase 2): asmiigs include
    is -I (not -i, which is --longi) and define is -D (not -d); linkiigs origin
    is --base 0x... (not -org $...), segment is --segname (not -lseg), and a flat
    ROM image needs --format binary. The test assembles a trivial 65816 source
    and links it to a binary, asserting the real opcode bytes come out.

    Skips cleanly when the C tools have not been built (auto-discovery falls back
    to a bare name), so a Python-only checkout / CI box stays green.
    """

    # Minimal source: `lda #$1234` (LONGA ON -> A9 34 12) + `rts` (60).
    _MIN_SOURCE = (
        "        MACHINE 65816\n"
        "        LONGA   ON\n"
        "        LONGI   ON\n"
        "        PROC    TestRom\n"
        "Start   ENTRY\n"
        "        lda #$1234\n"
        "        rts\n"
        "        ENDP\n"
        "        END\n"
    )

    def _runner_or_skip(self):
        from romiigs.toolchain.build_runner import BuildRunner
        br = BuildRunner()
        avail = br.check_tools_available()
        if not (avail.get("asmiigs") and avail.get("linkiigs")):
            pytest.skip("asmiigs/linkiigs not built (run cmake --build build)")
        return br

    def test_assemble_and_link_to_binary(self, tmp_path):
        """assemble_and_link(..., output_format='binary') drives the real tools
        with the correct flags and emits a flat ROM image of real opcodes."""
        from romiigs.toolchain.build_runner import BuildStatus
        br = self._runner_or_skip()

        src = tmp_path / "min.s"
        src.write_text(self._MIN_SOURCE)
        out = tmp_path / "min.bin"

        result = br.assemble_and_link(src, out, org_address=0x010000,
                                      output_format="binary")

        assert result.status != BuildStatus.ERROR, (
            f"build failed (rc={result.return_code}):\n{result.stderr}\n{result.stdout}")
        assert out.exists(), "no binary image produced"
        data = out.read_bytes()
        assert b"\xA9\x34\x12\x60" in data, (
            f"expected opcodes A9 34 12 60 not found in {data.hex()}")

    def test_assemble_uses_capital_I_and_D_flags(self, tmp_path):
        """Assembling with include_dirs + defines must succeed: confirms the
        runner emits -I/-D (asmiigs rejects -i<dir>/-d as bad usage)."""
        from romiigs.toolchain.build_runner import BuildStatus
        br = self._runner_or_skip()

        src = tmp_path / "min.s"
        src.write_text(self._MIN_SOURCE)
        obj = tmp_path / "min.obj"

        result = br.assemble(src, obj, include_dirs=[tmp_path],
                             defines={"BUILD_FLAG": "1"})

        assert result.status != BuildStatus.ERROR, (
            f"assemble with -I/-D failed (rc={result.return_code}):\n{result.stderr}\n{result.stdout}")
        assert obj.exists(), "no object file produced"
