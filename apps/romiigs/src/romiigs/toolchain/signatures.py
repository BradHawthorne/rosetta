"""ROM Signature Validation.

Validates known signatures and magic bytes in Apple IIGS ROM files
to verify correct structure and identify ROM versions.
"""

from dataclasses import dataclass
from enum import Enum, auto
from typing import Optional, Callable


class SignatureStatus(Enum):
    """Result of a signature check."""
    PASS = auto()      # Matches expected value
    FAIL = auto()      # Does not match expected value
    INFO = auto()      # Informational (no expected value)
    MISSING = auto()   # Data not present at offset


@dataclass
class SignatureResult:
    """Result of checking a single signature."""
    name: str
    offset: int
    description: str
    status: SignatureStatus
    actual_bytes: bytes
    expected_bytes: Optional[bytes] = None

    @property
    def actual_hex(self) -> str:
        return ' '.join(f'{b:02X}' for b in self.actual_bytes)

    @property
    def expected_hex(self) -> Optional[str]:
        if self.expected_bytes:
            return ' '.join(f'{b:02X}' for b in self.expected_bytes)
        return None


@dataclass
class Signature:
    """Definition of a ROM signature to check."""
    name: str
    offset: int
    description: str
    expected: Optional[bytes] = None
    check_func: Optional[Callable[[bytes], bool]] = None
    length: int = 8  # Default bytes to show for INFO signatures


# Bank $FF Firmware Signatures
BANK_FF_SIGNATURES = [
    # Serial Driver - accepts JML ($5C) or JMP ($4C) depending on ROM version
    Signature(
        name="serial_entry",
        offset=0x0000,
        description="Serial driver entry (JML $5C or JMP $4C)",
        check_func=lambda b: b[0] in (0x4C, 0x5C),  # JMP or JML
        length=1,
    ),

    # AppleTalk
    Signature(
        name="atpatch_jml",
        offset=0x1C06,
        description="AppleTalk patch (JML $FE000C)",
        expected=bytes([0x5C, 0x0C, 0x00, 0xFE]),
    ),

    # AD3.5 Driver
    Signature(
        name="ad35_entry",
        offset=0x3400,
        description="AD3.5 driver entry",
        length=8,
    ),

    # SmartPort
    Signature(
        name="smartport_table",
        offset=0x5600,
        description="SmartPort lookup table start",
        length=8,
    ),

    # Diagnostics
    Signature(
        name="diag_entry",
        offset=0x6400,
        description="Diagnostics entry",
        length=8,
    ),

    # Monitor
    Signature(
        name="monitor_entry",
        offset=0x7600,
        description="Monitor entry",
        length=8,
    ),

    # Slot ROM Pages
    Signature(
        name="c1xx_version",
        offset=0xC1FE,
        description="Slot 1 Serial version",
        expected=bytes([0x20, 0x10]),  # $1020 little-endian
    ),
    Signature(
        name="c2xx_version",
        offset=0xC2FE,
        description="Slot 2 Serial version",
        expected=bytes([0x20, 0x10]),
    ),
    Signature(
        name="c3xx_signature",
        offset=0xC305,
        description="Slot 3 80-col ID bytes",
        expected=bytes([0x38]),  # SEC opcode
    ),
    Signature(
        name="c4xx_signature",
        offset=0xC40C,
        description="Slot 4 Mouse ID byte",
        expected=bytes([0x20]),  # Standard mouse card ID
    ),
    Signature(
        name="c5xx_smartport",
        offset=0xC5FB,
        description="Slot 5 SmartPort signature",
        expected=bytes([0xC0]),
    ),
    Signature(
        name="c6xx_diskii",
        offset=0xC600,
        description="Slot 6 Disk II boot",
        length=8,
    ),
    Signature(
        name="c7xx_version",
        offset=0xC7FE,
        description="Slot 7 AppleTalk version",
        expected=bytes([0x20, 0x10]),
    ),

    # Applesoft BASIC
    Signature(
        name="applesoft_entry",
        offset=0xD000,
        description="Applesoft BASIC entry",
        length=8,
    ),

    # Autostart
    Signature(
        name="autostart_plot",
        offset=0xF800,
        description="Autostart PLOT routine",
        length=8,
    ),

    # Vectors
    Signature(
        name="reset_vector",
        offset=0xFFFC,
        description="Reset vector (emulation mode)",
        length=2,
    ),
    Signature(
        name="irq_vector",
        offset=0xFFFE,
        description="IRQ/BRK vector (emulation mode)",
        length=2,
    ),
]


# ROM Version Detection Signatures
VERSION_SIGNATURES = {
    'ROM01': [
        Signature(
            name="rom01_id",
            offset=0xFBB3,
            description="ROM version ID",
            expected=bytes([0x00]),  # ROM 01
        ),
    ],
    'ROM03': [
        Signature(
            name="rom03_id",
            offset=0xFBB3,
            description="ROM version ID",
            expected=bytes([0x01]),  # ROM 03
        ),
    ],
    'ROM04_TWAIN': [
        Signature(
            name="rom04_id",
            offset=0xFBB3,
            description="ROM version ID (ROM 4 prototype)",
            expected=bytes([0x06]),  # ROM 4 prototype
        ),
    ],
}


class SignatureValidator:
    """Validates ROM signatures and identifies ROM versions."""

    def __init__(self):
        self.signatures = BANK_FF_SIGNATURES

    def check_signature(self, data: bytes, sig: Signature) -> SignatureResult:
        """Check a single signature against ROM data."""
        if sig.offset >= len(data):
            return SignatureResult(
                name=sig.name,
                offset=sig.offset,
                description=sig.description,
                status=SignatureStatus.MISSING,
                actual_bytes=b"",
            )

        if sig.check_func:
            # Custom validation function
            actual = data[sig.offset:sig.offset + sig.length]
            try:
                passed = sig.check_func(actual)
                status = SignatureStatus.PASS if passed else SignatureStatus.FAIL
            except Exception:
                status = SignatureStatus.FAIL
            return SignatureResult(
                name=sig.name,
                offset=sig.offset,
                description=sig.description,
                status=status,
                actual_bytes=actual,
            )
        elif sig.expected:
            actual = data[sig.offset:sig.offset + len(sig.expected)]
            status = SignatureStatus.PASS if actual == sig.expected else SignatureStatus.FAIL
            return SignatureResult(
                name=sig.name,
                offset=sig.offset,
                description=sig.description,
                status=status,
                actual_bytes=actual,
                expected_bytes=sig.expected,
            )
        else:
            # INFO signature - just show bytes
            actual = data[sig.offset:sig.offset + sig.length]
            return SignatureResult(
                name=sig.name,
                offset=sig.offset,
                description=sig.description,
                status=SignatureStatus.INFO,
                actual_bytes=actual,
            )

    def validate_bank_ff(self, data: bytes) -> list[SignatureResult]:
        """Validate all Bank $FF signatures.

        Args:
            data: 64KB Bank $FF data

        Returns:
            List of SignatureResult for each checked signature
        """
        results = []
        for sig in self.signatures:
            results.append(self.check_signature(data, sig))
        return results

    def validate_full_rom(self, data: bytes) -> list[SignatureResult]:
        """Validate signatures in a full ROM image.

        Args:
            data: Full ROM data (128KB or 256KB)

        Returns:
            List of SignatureResult
        """
        # Determine Bank $FF offset based on ROM size
        if len(data) == 256 * 1024:  # 256KB ROM
            bank_ff_offset = 0x30000  # Bank $FF at offset 192KB
        elif len(data) == 128 * 1024:  # 128KB ROM
            bank_ff_offset = 0x10000  # Bank $FF at offset 64KB
        else:
            bank_ff_offset = 0

        bank_ff = data[bank_ff_offset:bank_ff_offset + 0x10000]
        return self.validate_bank_ff(bank_ff)

    def detect_rom_version(self, data: bytes) -> Optional[str]:
        """Detect ROM version from signatures.

        Args:
            data: Bank $FF data or full ROM

        Returns:
            ROM version string if detected, None otherwise
        """
        # Extract Bank $FF if full ROM
        if len(data) == 256 * 1024:
            bank_ff = data[0x30000:0x40000]
        elif len(data) == 128 * 1024:
            bank_ff = data[0x10000:0x20000]
        elif len(data) == 64 * 1024:
            bank_ff = data
        else:
            return None

        # Check version signatures
        for version, sigs in VERSION_SIGNATURES.items():
            all_match = True
            for sig in sigs:
                result = self.check_signature(bank_ff, sig)
                if result.status != SignatureStatus.PASS:
                    all_match = False
                    break
            if all_match:
                return version

        return None

    def get_summary(self, results: list[SignatureResult]) -> dict:
        """Get summary statistics from validation results.

        Args:
            results: List of SignatureResult

        Returns:
            Dictionary with pass/fail/info counts
        """
        passed = sum(1 for r in results if r.status == SignatureStatus.PASS)
        failed = sum(1 for r in results if r.status == SignatureStatus.FAIL)
        info = sum(1 for r in results if r.status == SignatureStatus.INFO)
        missing = sum(1 for r in results if r.status == SignatureStatus.MISSING)

        return {
            'total': len(results),
            'passed': passed,
            'failed': failed,
            'info': info,
            'missing': missing,
            'all_passed': failed == 0 and missing == 0,
        }
