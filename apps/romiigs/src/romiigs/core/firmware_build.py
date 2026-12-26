"""Plain ROM01/03 firmware build (Phase 2, step 7).

The PRIMARY, lowest-risk ROM-build deliverable: assemble a small future-OS
bank-$FF (optionally bank-$FE) source through the real asmiigs/linkiigs tools,
place the resulting flat bank image into a :class:`RomFile`, validate the CPU
vectors with :class:`ROMConstraintValidator`, and split into per-chip flash
images via :func:`split_to_chips`.

Pipeline (all verified against the built asmiigs.exe/linkiigs.exe, 2026-06-21)::

    asmiigs  -o bank.obj bank.s [-D NAME=0xNNNN ...]
    linkiigs --rom --rom-size 0x10000 --rom-fill 0xFF -f binary \\
             -o bank.bin bank.obj

``--rom --rom-size 0x10000`` makes linkiigs emit a flat 0x10000-byte buffer
(output base 0, fill $FF) with each ORG'd segment copied to offset == its
assigned address -- so a source whose vectors ORG at $FFE0 yields a ready-to-
place bank-$FF image (reset vector at offset $FFFC).  This avoids both the OMF
reader (none exists in Python) and the sparse-placement 16MB allocation that a
high $FF0000 base in non-rom mode would trigger.

The default bank source is ``asm/firmware_min.s`` (a minimal cold-start stub +
the 16 CPU vectors); a real future-OS firmware supplies its own ``.s`` and/or a
prebuilt 64KB bank image.
"""

from __future__ import annotations

import tempfile
from dataclasses import dataclass, field
from pathlib import Path
from typing import Optional

from .logging_config import get_logger
from .rom_file import (
    RomFile, RomType, BankId, BANK_SIZE,
    ROM_128K, ROM_256K,
)
from .rom_constraints import ROMConstraintValidator, ConstraintViolation, Severity

logger = get_logger(__name__)

# The minimal bank-$FF firmware template shipped alongside the package.
#   romiigs/src/romiigs/core/firmware_build.py  ->  apps/romiigs/asm/firmware_min.s
#   parents: core[0] romiigs[1] src[2] romiigs(app)[3]  ; asm/ is a sibling of src/
_PKG_DIR = Path(__file__).resolve().parent              # .../src/romiigs/core
_APP_ROOT = _PKG_DIR.parents[2]                         # .../apps/romiigs
DEFAULT_FIRMWARE_SRC = _APP_ROOT / "asm" / "firmware_min.s"

# linkiigs flags for a flat 64KB bank image.
_BANK_OUTPUT_SIZE = BANK_SIZE          # 0x10000
_ROM_FILL = 0xFF

# Where bank $FF lives in a contiguous validation view (256K layout: FC FD FE FF).
_FF_VIEW_OFFSET = 0x30000


@dataclass
class FirmwareBuildResult:
    """Outcome of a plain-ROM firmware build."""
    rom: Optional[RomFile] = None              # assembled RomFile (None on failure)
    rom_data: bytes = b""                       # full flat image bytes
    bank_images: dict[str, bytes] = field(default_factory=dict)  # "FF"->64KB, etc.
    violations: list[ConstraintViolation] = field(default_factory=list)
    chips: list[bytes] = field(default_factory=list)  # per-chip flash images
    chip_order: str = "native"
    ok: bool = False                            # build + link + validation all passed
    error: str = ""                             # first fatal error, if any

    @property
    def has_errors(self) -> bool:
        """True if any ERROR-severity constraint violation was found."""
        return any(v.severity == Severity.ERROR for v in self.violations)


def _runner():
    """Construct a BuildRunner (auto-discovers the built tools)."""
    from ..toolchain.build_runner import BuildRunner
    return BuildRunner()


def tools_available() -> bool:
    """True iff both asmiigs and linkiigs are discoverable + runnable."""
    avail = _runner().check_tools_available()
    return bool(avail.get("asmiigs") and avail.get("linkiigs"))


def build_bank_image(
    source_file: Path | str,
    *,
    defines: Optional[dict[str, str]] = None,
    include_dirs: Optional[list[Path]] = None,
    fill: int = _ROM_FILL,
    runner=None,
) -> bytes:
    """Assemble + link one bank source into a flat 64KB bank image.

    Args:
        source_file: 65816 ``.s`` whose segments ORG within a single 64KB bank
            (vectors at $FFE0-$FFFF for bank $FF).  See ``asm/firmware_min.s``.
        defines: ``-D`` preprocessor defines.  Values MUST be ``0xNNNN`` or
            decimal -- a ``$``-prefixed value parses to 0 in asmiigs.
        include_dirs: extra ``-I`` include search dirs.
        fill: ROM fill byte for gaps (default $FF, matches an erased EPROM).
        runner: an optional pre-built BuildRunner (else one is auto-discovered).

    Returns:
        Exactly ``BANK_SIZE`` (0x10000) bytes.

    Raises:
        FileNotFoundError: source missing.
        RuntimeError: tools absent, or assemble/link failed, or the linked
            image is not exactly 64KB.
    """
    from ..toolchain.build_runner import BuildStatus

    source_file = Path(source_file)
    if not source_file.exists():
        raise FileNotFoundError(f"firmware source not found: {source_file}")

    runner = runner or _runner()
    avail = runner.check_tools_available()
    if not (avail.get("asmiigs") and avail.get("linkiigs")):
        raise RuntimeError("asmiigs/linkiigs not built (run cmake --build build)")

    with tempfile.TemporaryDirectory(prefix="romiigs_fw_") as td:
        tdp = Path(td)
        # Copy the source in so the tool's cwd-relative temp .obj lands in our
        # scratch dir (assemble() uses source_file.parent as cwd).
        local_src = tdp / source_file.name
        local_src.write_bytes(source_file.read_bytes())
        obj = tdp / (source_file.stem + ".obj")

        asm = runner.assemble(local_src, obj, include_dirs=include_dirs,
                              defines=defines or {})
        if asm.status == BuildStatus.ERROR:
            raise RuntimeError(
                f"assemble failed (rc={asm.return_code}):\n{asm.stderr}\n{asm.stdout}")
        if not obj.exists():
            raise RuntimeError("assemble produced no object file")

        out = tdp / (source_file.stem + ".bin")
        # --rom + --rom-size 0x10000 -> flat 64KB image, fill byte, each ORG'd
        # segment placed at offset == assigned address.
        link = runner.link(
            [obj], out,
            output_format="binary",
            rom_mode=True,
            rom_size=_BANK_OUTPUT_SIZE,
            rom_fill=fill,
        )
        if link.status == BuildStatus.ERROR:
            raise RuntimeError(
                f"link failed (rc={link.return_code}):\n{link.stderr}\n{link.stdout}")
        if not out.exists():
            raise RuntimeError("link produced no binary image")

        data = out.read_bytes()

    if len(data) != BANK_SIZE:
        raise RuntimeError(
            f"linked bank image is {len(data)} bytes, expected {BANK_SIZE} "
            f"(source segments must ORG within one 64KB bank)")
    return data


def make_validation_view(bank_ff: bytes, bank_fe: Optional[bytes] = None) -> bytes:
    """Build a contiguous 256K-layout buffer (FC FD FE FF) for the validator.

    :class:`ROMConstraintValidator` addresses bank $FF as ``(0xFF-0xFC)*0x10000
    == 0x30000`` regardless of the real image size, so a 128K firmware must be
    presented through this 256K view to be validated.  Unused banks are $FF.
    """
    if len(bank_ff) != BANK_SIZE:
        raise ValueError(f"bank $FF must be {BANK_SIZE} bytes, got {len(bank_ff)}")
    view = bytearray(b"\xFF" * ROM_256K)
    view[_FF_VIEW_OFFSET:_FF_VIEW_OFFSET + BANK_SIZE] = bank_ff
    if bank_fe is not None:
        if len(bank_fe) != BANK_SIZE:
            raise ValueError(f"bank $FE must be {BANK_SIZE} bytes, got {len(bank_fe)}")
        view[0x20000:0x20000 + BANK_SIZE] = bank_fe
    return bytes(view)


def validate_firmware_rom(bank_ff: bytes,
                          bank_fe: Optional[bytes] = None) -> list[ConstraintViolation]:
    """Run the hardware-constraint validator over a built bank image.

    Returns the full violation list (errors + warnings).  Callers gate on
    ``not any(v.severity == Severity.ERROR ...)`` (see FirmwareBuildResult).
    """
    view = make_validation_view(bank_ff, bank_fe)
    validator = ROMConstraintValidator(view)
    return validator.validate_all()


def assemble_firmware_rom(
    *,
    bank_ff_source: Path | str = DEFAULT_FIRMWARE_SRC,
    bank_fe_source: Optional[Path | str] = None,
    rom_size: int = ROM_256K,
    defines: Optional[dict[str, str]] = None,
    include_dirs: Optional[list[Path]] = None,
    chip_order: str = "native",
    runner=None,
) -> FirmwareBuildResult:
    """Build a complete plain-ROM firmware image and split it for deploy.

    Steps: build bank $FF (and optional $FE) -> place into a RomFile -> validate
    CPU vectors -> split into per-chip flash images.

    Args:
        bank_ff_source: 65816 ``.s`` for bank $FF (defaults to firmware_min.s).
        bank_fe_source: optional ``.s`` for bank $FE (toolbox entry); when None,
            bank $FE is filled with $FF.
        rom_size: ROM_128K or ROM_256K (the only directly-bootable sizes).
        defines: ``-D`` defines forwarded to BOTH bank assemblies (0xNNNN/dec).
        include_dirs: ``-I`` include dirs.
        chip_order: per-chip split order ("native" | "canonical"), see
            slice_rom.split_to_chips.
        runner: optional pre-built BuildRunner.

    Returns:
        FirmwareBuildResult.  On any fatal error ``ok`` is False and ``error``
        carries the message (no exception escapes -- callers branch on ``ok``).
    """
    if rom_size not in (ROM_128K, ROM_256K):
        return FirmwareBuildResult(
            chip_order=chip_order,
            error=f"unsupported rom_size {rom_size:#x} (use ROM_128K or ROM_256K)")

    runner = runner or _runner()
    try:
        bank_ff = build_bank_image(bank_ff_source, defines=defines,
                                   include_dirs=include_dirs, runner=runner)
        bank_fe = None
        if bank_fe_source is not None:
            bank_fe = build_bank_image(bank_fe_source, defines=defines,
                                       include_dirs=include_dirs, runner=runner)
    except (FileNotFoundError, RuntimeError) as e:
        return FirmwareBuildResult(chip_order=chip_order, error=str(e))

    # Place into a RomFile via its bank model.
    bank_data: dict[BankId, bytes] = {}
    if rom_size == ROM_256K:
        bank_data[BankId.FC] = b"\xFF" * BANK_SIZE
        bank_data[BankId.FD] = b"\xFF" * BANK_SIZE
        bank_data[BankId.FE] = bank_fe if bank_fe is not None else b"\xFF" * BANK_SIZE
        bank_data[BankId.FF] = bank_ff
    else:  # ROM_128K -- banks FE, FF only
        bank_data[BankId.FE] = bank_fe if bank_fe is not None else b"\xFF" * BANK_SIZE
        bank_data[BankId.FF] = bank_ff

    rom = RomFile.from_banks(bank_data, rom_size=rom_size)

    images = {"FF": bank_ff}
    if bank_fe is not None:
        images["FE"] = bank_fe

    # Validate the CPU vectors / hardware regions.
    violations = validate_firmware_rom(bank_ff, bank_fe)

    result = FirmwareBuildResult(
        rom=rom,
        rom_data=bytes(rom.data),
        bank_images=images,
        violations=violations,
        chip_order=chip_order,
    )

    if result.has_errors:
        first = next(v for v in violations if v.severity == Severity.ERROR)
        result.error = f"constraint violation: {first.message}"
        result.ok = False
        return result

    # Split into per-chip deploy images.
    from ..cli.slice_rom import split_to_chips
    try:
        result.chips = split_to_chips(rom.data, chip_order=chip_order)
    except ValueError as e:
        result.error = f"chip split failed: {e}"
        result.ok = False
        return result

    result.ok = True
    logger.info("Built plain-ROM firmware: %d bytes, %d chip(s), vectors valid",
                rom.size, len(result.chips))
    return result
