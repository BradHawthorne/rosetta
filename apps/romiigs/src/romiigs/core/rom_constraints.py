"""ROM Hardware Constraints and Alignment Validation.

Defines hardware-mandated memory regions for Apple IIGS ROMs and validates
that ROM images and edits respect these constraints.

The Apple IIGS has specific memory addresses that MUST contain specific
code/data for the hardware to function. This module:

1. Defines all hardware-constrained regions
2. Validates ROM images on load
3. Warns during editing if changes would violate constraints
4. Prevents building invalid ROMs
"""

from dataclasses import dataclass, field
from enum import Enum, auto
from typing import Optional


class ConstraintType(Enum):
    """Type of hardware constraint."""
    CPU_VECTOR = auto()       # 65816 CPU vectors (reset, IRQ, NMI)
    SLOT_ROM = auto()         # Slot firmware space ($Cn00-$CnFF)
    EXPANSION_ROM = auto()    # Shared expansion ROM ($C800-$CFFF)
    IO_SPACE = auto()         # I/O soft switches (not in ROM but reserved)
    FIRMWARE_ENTRY = auto()   # Known firmware entry points
    SIGNATURE = auto()        # Required signature bytes


class Severity(Enum):
    """Severity of constraint violation."""
    ERROR = auto()      # ROM will not work - must fix
    WARNING = auto()    # ROM may have issues - should review
    INFO = auto()       # Informational - no action needed


@dataclass
class HardwareRegion:
    """A hardware-defined memory region."""
    name: str
    start: int              # Start address (bank-relative for $FF)
    end: int                # End address (inclusive)
    constraint_type: ConstraintType
    description: str
    required: bool = True   # Must contain valid code?
    signature_bytes: Optional[bytes] = None  # Expected bytes at start
    signature_offset: int = 0  # Offset from start for signature


@dataclass
class ConstraintViolation:
    """A detected constraint violation."""
    region: HardwareRegion
    severity: Severity
    message: str
    address: int
    component: str = ""     # Component that caused violation
    expected: bytes = b""
    actual: bytes = b""


# =============================================================================
# Bank $FF Hardware Constraints
# =============================================================================

BANK_FF_REGIONS = [
    # CPU Vectors - absolutely required
    HardwareRegion(
        name="NMI Vector",
        start=0xFFFA,
        end=0xFFFB,
        constraint_type=ConstraintType.CPU_VECTOR,
        description="65816 NMI vector - must point to valid handler",
        required=True,
    ),
    HardwareRegion(
        name="Reset Vector",
        start=0xFFFC,
        end=0xFFFD,
        constraint_type=ConstraintType.CPU_VECTOR,
        description="65816 RESET vector - CPU jumps here on power-on",
        required=True,
    ),
    HardwareRegion(
        name="IRQ/BRK Vector",
        start=0xFFFE,
        end=0xFFFF,
        constraint_type=ConstraintType.CPU_VECTOR,
        description="65816 IRQ/BRK vector - must point to valid handler",
        required=True,
    ),

    # Slot ROM spaces - hardware decoded
    HardwareRegion(
        name="Slot 1 ROM",
        start=0xC100,
        end=0xC1FF,
        constraint_type=ConstraintType.SLOT_ROM,
        description="Slot 1 firmware (Serial port 1)",
        required=True,
    ),
    HardwareRegion(
        name="Slot 2 ROM",
        start=0xC200,
        end=0xC2FF,
        constraint_type=ConstraintType.SLOT_ROM,
        description="Slot 2 firmware (Serial port 2)",
        required=True,
    ),
    HardwareRegion(
        name="Slot 3 ROM",
        start=0xC300,
        end=0xC3FF,
        constraint_type=ConstraintType.SLOT_ROM,
        description="Slot 3 firmware (80-column display)",
        required=True,
    ),
    HardwareRegion(
        name="Slot 4 ROM",
        start=0xC400,
        end=0xC4FF,
        constraint_type=ConstraintType.SLOT_ROM,
        description="Slot 4 firmware (Mouse)",
        required=True,
    ),
    HardwareRegion(
        name="Slot 5 ROM",
        start=0xC500,
        end=0xC5FF,
        constraint_type=ConstraintType.SLOT_ROM,
        description="Slot 5 firmware (SmartPort)",
        required=True,
    ),
    HardwareRegion(
        name="Slot 6 ROM",
        start=0xC600,
        end=0xC6FF,
        constraint_type=ConstraintType.SLOT_ROM,
        description="Slot 6 firmware (Disk II / 5.25\")",
        required=False,  # Not always used in IIgs
    ),
    HardwareRegion(
        name="Slot 7 ROM",
        start=0xC700,
        end=0xC7FF,
        constraint_type=ConstraintType.SLOT_ROM,
        description="Slot 7 firmware (AppleTalk)",
        required=True,
    ),

    # Expansion ROM
    HardwareRegion(
        name="Expansion ROM",
        start=0xC800,
        end=0xCFFF,
        constraint_type=ConstraintType.EXPANSION_ROM,
        description="Shared expansion ROM space (bank-switched by slot access)",
        required=True,
    ),
]

# =============================================================================
# Component Boundaries (software-defined but important)
# =============================================================================

@dataclass
class ComponentBoundary:
    """Expected boundary for a firmware component."""
    name: str
    start: int
    max_end: int            # Must not extend past this
    blocking_region: str    # Name of hardware region it would violate
    description: str


BANK_FF_COMPONENT_BOUNDARIES = [
    ComponentBoundary(
        name="Serial Driver",
        start=0x0000,
        max_end=0x1C05,
        blocking_region="AppleTalk Patch",
        description="Serial driver must end before AppleTalk patch at $1C06",
    ),
    ComponentBoundary(
        name="AppleTalk Patch",
        start=0x1C06,
        max_end=0x33FF,
        blocking_region="AD35 Driver",
        description="AppleTalk patch must end before AD35 driver at $3400",
    ),
    ComponentBoundary(
        name="AD35 Driver",
        start=0x3400,
        max_end=0x55FF,
        blocking_region="SmartPort Driver",
        description="AD35 driver must end before SmartPort at $5600",
    ),
    ComponentBoundary(
        name="SmartPort Driver",
        start=0x5600,
        max_end=0x63FF,
        blocking_region="Diagnostics",
        description="SmartPort must end before Diagnostics at $6400",
    ),
    ComponentBoundary(
        name="Diagnostics",
        start=0x6400,
        max_end=0x75FF,
        blocking_region="Monitor",
        description="Diagnostics must end before Monitor at $7600",
    ),
    ComponentBoundary(
        name="Monitor",
        start=0x7600,
        max_end=0xC0FF,
        blocking_region="Slot 1 ROM",
        description="Monitor must end before slot ROM space at $C100",
    ),
    ComponentBoundary(
        name="Applesoft",
        start=0xD000,
        max_end=0xF7FF,
        blocking_region="Autostart",
        description="Applesoft must end before autostart vectors at $F800",
    ),
]


# =============================================================================
# Validation Functions
# =============================================================================

class ROMConstraintValidator:
    """Validates ROM images against hardware constraints."""

    def __init__(self, rom_data: bytes, base_address: int = 0xFC0000):
        """Initialize validator with ROM data.

        Args:
            rom_data: Complete ROM image (typically 256KB)
            base_address: Base address of ROM (default $FC0000)
        """
        self.rom_data = rom_data
        self.base_address = base_address
        self.violations: list[ConstraintViolation] = []

    def get_bank_data(self, bank: int) -> bytes:
        """Get 64KB of data for a specific bank.

        Args:
            bank: Bank number (0xFC, 0xFD, 0xFE, 0xFF)

        Returns:
            64KB of bank data
        """
        bank_offset = (bank - 0xFC) * 0x10000
        if bank_offset < 0 or bank_offset + 0x10000 > len(self.rom_data):
            return b'\xFF' * 0x10000
        return self.rom_data[bank_offset:bank_offset + 0x10000]

    def validate_bank_ff(self) -> list[ConstraintViolation]:
        """Validate Bank $FF against hardware constraints.

        Returns:
            List of constraint violations found
        """
        self.violations = []
        bank_ff = self.get_bank_data(0xFF)

        # Check CPU vectors
        self._validate_vectors(bank_ff)

        # Check slot ROM regions
        self._validate_slot_roms(bank_ff)

        # Check component boundaries
        self._validate_component_boundaries(bank_ff)

        return self.violations

    def _validate_vectors(self, bank_data: bytes) -> None:
        """Validate CPU vectors point to reasonable addresses."""
        # Reset vector
        reset_addr = int.from_bytes(bank_data[0xFFFC:0xFFFE], 'little')
        if reset_addr == 0x0000 or reset_addr == 0xFFFF:
            self.violations.append(ConstraintViolation(
                region=BANK_FF_REGIONS[1],  # Reset Vector
                severity=Severity.ERROR,
                message=f"Reset vector ${reset_addr:04X} appears invalid",
                address=0xFFFC,
                expected=b"valid address",
                actual=bank_data[0xFFFC:0xFFFE],
            ))

        # IRQ vector
        irq_addr = int.from_bytes(bank_data[0xFFFE:0x10000], 'little')
        if irq_addr == 0x0000 or irq_addr == 0xFFFF:
            self.violations.append(ConstraintViolation(
                region=BANK_FF_REGIONS[2],  # IRQ Vector
                severity=Severity.ERROR,
                message=f"IRQ vector ${irq_addr:04X} appears invalid",
                address=0xFFFE,
                expected=b"valid address",
                actual=bank_data[0xFFFE:0x10000],
            ))

        # NMI vector
        nmi_addr = int.from_bytes(bank_data[0xFFFA:0xFFFC], 'little')
        if nmi_addr == 0x0000 or nmi_addr == 0xFFFF:
            self.violations.append(ConstraintViolation(
                region=BANK_FF_REGIONS[0],  # NMI Vector
                severity=Severity.WARNING,
                message=f"NMI vector ${nmi_addr:04X} may be invalid",
                address=0xFFFA,
                expected=b"valid address",
                actual=bank_data[0xFFFA:0xFFFC],
            ))

    def _validate_slot_roms(self, bank_data: bytes) -> None:
        """Validate slot ROM regions contain plausible firmware."""
        for region in BANK_FF_REGIONS:
            if region.constraint_type != ConstraintType.SLOT_ROM:
                continue

            slot_data = bank_data[region.start:region.end + 1]

            # Check if region is all $FF (empty/erased)
            if all(b == 0xFF for b in slot_data):
                if region.required:
                    self.violations.append(ConstraintViolation(
                        region=region,
                        severity=Severity.WARNING,
                        message=f"{region.name} appears empty (all $FF)",
                        address=region.start,
                    ))
                continue

            # Check if region is all $00 (zeroed)
            if all(b == 0x00 for b in slot_data):
                self.violations.append(ConstraintViolation(
                    region=region,
                    severity=Severity.WARNING,
                    message=f"{region.name} appears zeroed (all $00)",
                    address=region.start,
                ))
                continue

            # Check for slot ROM signature bytes at offset 5 and 7
            # $Cn05 should be $38 (SEC) for ProDOS-compatible devices
            # $Cn07 should be $18 (CLC) for ProDOS-compatible devices
            # This is a convention, not strictly required
            if len(slot_data) > 7:
                byte_05 = slot_data[5]
                byte_07 = slot_data[7]
                if byte_05 != 0x38 or byte_07 != 0x18:
                    # Not necessarily an error, just informational
                    pass

    def _validate_component_boundaries(self, bank_data: bytes) -> None:
        """Check that components don't overflow into hardware regions."""
        # This is a heuristic check - look for code patterns that
        # extend past expected boundaries

        for boundary in BANK_FF_COMPONENT_BOUNDARIES:
            # Simple check: is there non-FF data past the boundary?
            region_after = bank_data[boundary.max_end + 1:boundary.max_end + 17]

            # Find actual end of component by scanning backwards for non-FF
            actual_end = boundary.max_end
            for i in range(boundary.max_end, boundary.start - 1, -1):
                if bank_data[i] != 0xFF:
                    actual_end = i
                    break

            if actual_end > boundary.max_end:
                self.violations.append(ConstraintViolation(
                    region=HardwareRegion(
                        name=boundary.name,
                        start=boundary.start,
                        end=boundary.max_end,
                        constraint_type=ConstraintType.FIRMWARE_ENTRY,
                        description=boundary.description,
                    ),
                    severity=Severity.ERROR,
                    message=f"{boundary.name} extends past ${boundary.max_end:04X} into {boundary.blocking_region}",
                    address=actual_end,
                    component=boundary.name,
                ))

    def validate_all(self) -> list[ConstraintViolation]:
        """Run all validation checks.

        Returns:
            List of all constraint violations
        """
        self.violations = []
        self.validate_bank_ff()
        # Future: validate toolbox banks $FC-$FE
        return self.violations

    def get_summary(self) -> str:
        """Get human-readable validation summary.

        Returns:
            Summary string
        """
        if not self.violations:
            return "ROM validation passed - no constraint violations found"

        errors = [v for v in self.violations if v.severity == Severity.ERROR]
        warnings = [v for v in self.violations if v.severity == Severity.WARNING]
        infos = [v for v in self.violations if v.severity == Severity.INFO]

        lines = [
            "ROM Constraint Validation Results",
            "=" * 50,
            f"Errors:   {len(errors)}",
            f"Warnings: {len(warnings)}",
            f"Info:     {len(infos)}",
            "",
        ]

        if errors:
            lines.append("ERRORS (must fix):")
            lines.append("-" * 40)
            for v in errors:
                lines.append(f"  ${v.address:04X}: {v.message}")
            lines.append("")

        if warnings:
            lines.append("WARNINGS (should review):")
            lines.append("-" * 40)
            for v in warnings:
                lines.append(f"  ${v.address:04X}: {v.message}")
            lines.append("")

        return "\n".join(lines)

    def is_valid(self) -> bool:
        """Check if ROM passes validation (no errors).

        Returns:
            True if no ERROR-level violations
        """
        return not any(v.severity == Severity.ERROR for v in self.violations)


# =============================================================================
# Edit-time Validation
# =============================================================================

class EditValidator:
    """Validates edits against constraints before they're applied."""

    def __init__(self, original_rom: bytes):
        """Initialize with original ROM for comparison.

        Args:
            original_rom: Original ROM data before edits
        """
        self.original_rom = original_rom
        self.base_validator = ROMConstraintValidator(original_rom)

    def check_component_resize(
        self,
        component_name: str,
        new_size: int,
        component_start: int,
    ) -> list[ConstraintViolation]:
        """Check if resizing a component would cause violations.

        Args:
            component_name: Name of component being edited
            new_size: New size in bytes
            component_start: Start address of component

        Returns:
            List of violations that would be caused
        """
        violations = []
        new_end = component_start + new_size - 1

        # Find the boundary for this component
        for boundary in BANK_FF_COMPONENT_BOUNDARIES:
            if boundary.name.lower() == component_name.lower():
                if new_end > boundary.max_end:
                    violations.append(ConstraintViolation(
                        region=HardwareRegion(
                            name=boundary.name,
                            start=boundary.start,
                            end=boundary.max_end,
                            constraint_type=ConstraintType.FIRMWARE_ENTRY,
                            description=boundary.description,
                        ),
                        severity=Severity.ERROR,
                        message=(
                            f"{component_name} would extend to ${new_end:04X}, "
                            f"overflowing into {boundary.blocking_region} "
                            f"(max ${boundary.max_end:04X})"
                        ),
                        address=new_end,
                        component=component_name,
                    ))
                break

        # Check against hardware regions
        for region in BANK_FF_REGIONS:
            if component_start <= region.start <= new_end:
                if region.constraint_type in (
                    ConstraintType.SLOT_ROM,
                    ConstraintType.CPU_VECTOR,
                ):
                    violations.append(ConstraintViolation(
                        region=region,
                        severity=Severity.ERROR,
                        message=(
                            f"{component_name} would overflow into "
                            f"hardware region {region.name} at ${region.start:04X}"
                        ),
                        address=region.start,
                        component=component_name,
                    ))

        return violations

    def get_available_space(self, component_name: str) -> int:
        """Get available space for a component before hitting constraint.

        Args:
            component_name: Name of component

        Returns:
            Available bytes before hitting next constraint
        """
        for boundary in BANK_FF_COMPONENT_BOUNDARIES:
            if boundary.name.lower() == component_name.lower():
                return boundary.max_end - boundary.start + 1
        return 0


# =============================================================================
# Free Space Analysis
# =============================================================================

@dataclass
class FreeSpaceRegion:
    """A region of free (unused) space in ROM."""
    start: int
    end: int
    size: int
    bank: int
    fill_byte: int          # What byte fills this region ($FF, $00, etc.)
    before_component: str   # What component follows this space
    after_component: str    # What component precedes this space


@dataclass
class SpaceAnalysis:
    """Complete space analysis for a ROM."""
    total_size: int
    used_bytes: int
    free_bytes: int
    free_regions: list[FreeSpaceRegion]
    component_sizes: dict[str, int]
    usage_percent: float


class FreeSpaceAnalyzer:
    """Analyzes free space in ROM images."""

    # Fill byte patterns that indicate "empty" space
    FILL_BYTES = {0xFF, 0x00, 0xEA}  # Erased, zeroed, or NOP-filled

    def __init__(self, rom_data: bytes, base_address: int = 0xFC0000):
        """Initialize analyzer.

        Args:
            rom_data: ROM image data
            base_address: Base address of ROM
        """
        self.rom_data = rom_data
        self.base_address = base_address

    def analyze_bank(self, bank: int) -> SpaceAnalysis:
        """Analyze free space in a specific bank.

        Args:
            bank: Bank number (0xFC-0xFF)

        Returns:
            SpaceAnalysis with detailed breakdown
        """
        bank_offset = (bank - 0xFC) * 0x10000
        if bank_offset < 0 or bank_offset + 0x10000 > len(self.rom_data):
            return SpaceAnalysis(
                total_size=0x10000,
                used_bytes=0,
                free_bytes=0x10000,
                free_regions=[],
                component_sizes={},
                usage_percent=0.0,
            )

        bank_data = self.rom_data[bank_offset:bank_offset + 0x10000]
        return self._analyze_data(bank_data, bank)

    def _analyze_data(self, data: bytes, bank: int) -> SpaceAnalysis:
        """Analyze a block of data for free space.

        Args:
            data: Data to analyze
            bank: Bank number for labeling

        Returns:
            SpaceAnalysis result
        """
        free_regions = []
        component_sizes = {}

        # Scan for free regions (runs of fill bytes)
        in_free_region = False
        region_start = 0
        region_fill_byte = 0

        # Minimum run length to consider "free" (avoid false positives)
        MIN_FREE_RUN = 16

        i = 0
        while i < len(data):
            byte = data[i]

            if byte in self.FILL_BYTES:
                # Check if this starts a run of fill bytes
                run_length = 1
                fill_byte = byte
                while i + run_length < len(data) and data[i + run_length] == fill_byte:
                    run_length += 1

                if run_length >= MIN_FREE_RUN:
                    # Found a free region
                    free_regions.append(FreeSpaceRegion(
                        start=i,
                        end=i + run_length - 1,
                        size=run_length,
                        bank=bank,
                        fill_byte=fill_byte,
                        before_component=self._get_component_at(i + run_length, bank),
                        after_component=self._get_component_at(i - 1, bank) if i > 0 else "start",
                    ))
                    i += run_length
                    continue

            i += 1

        # Calculate totals
        free_bytes = sum(r.size for r in free_regions)
        used_bytes = len(data) - free_bytes
        usage_percent = (used_bytes / len(data)) * 100 if len(data) > 0 else 0

        # Get component sizes for Bank $FF
        if bank == 0xFF:
            component_sizes = self._measure_components(data)

        return SpaceAnalysis(
            total_size=len(data),
            used_bytes=used_bytes,
            free_bytes=free_bytes,
            free_regions=free_regions,
            component_sizes=component_sizes,
            usage_percent=usage_percent,
        )

    def _get_component_at(self, address: int, bank: int) -> str:
        """Get component name at address (for Bank $FF)."""
        if bank != 0xFF:
            return "unknown"

        # Map address ranges to component names
        if address < 0x1C06:
            return "Serial"
        elif address < 0x3400:
            return "AppleTalk Patch"
        elif address < 0x5600:
            return "AD35 Driver"
        elif address < 0x6400:
            return "SmartPort"
        elif address < 0x7600:
            return "Diagnostics"
        elif address < 0xC100:
            return "Monitor"
        elif address < 0xC800:
            return "Slot ROMs"
        elif address < 0xD000:
            return "Expansion ROM"
        elif address < 0xF800:
            return "Applesoft"
        else:
            return "Autostart/Vectors"

    def _measure_components(self, bank_ff_data: bytes) -> dict[str, int]:
        """Measure actual size of each component in Bank $FF.

        Args:
            bank_ff_data: 64KB of Bank $FF data

        Returns:
            Dict mapping component name to size in bytes
        """
        components = {}

        # Define component regions
        regions = [
            ("Serial", 0x0000, 0x1C05),
            ("AppleTalk Patch", 0x1C06, 0x33FF),
            ("AD35 Driver", 0x3400, 0x55FF),
            ("SmartPort", 0x5600, 0x63FF),
            ("Diagnostics", 0x6400, 0x75FF),
            ("Monitor", 0x7600, 0xC0FF),
            ("Slot 1 ROM", 0xC100, 0xC1FF),
            ("Slot 2 ROM", 0xC200, 0xC2FF),
            ("Slot 3 ROM", 0xC300, 0xC3FF),
            ("Slot 4 ROM", 0xC400, 0xC4FF),
            ("Slot 5 ROM", 0xC500, 0xC5FF),
            ("Slot 6 ROM", 0xC600, 0xC6FF),
            ("Slot 7 ROM", 0xC700, 0xC7FF),
            ("Expansion ROM", 0xC800, 0xCFFF),
            ("Applesoft", 0xD000, 0xF7FF),
            ("Autostart", 0xF800, 0xFFF9),
            ("Vectors", 0xFFFA, 0xFFFF),
        ]

        for name, start, end in regions:
            region_data = bank_ff_data[start:end + 1]
            # Count non-fill bytes as "used"
            used = sum(1 for b in region_data if b not in self.FILL_BYTES)
            components[name] = used

        return components

    def get_summary(self, bank: int) -> str:
        """Get human-readable summary of bank space usage.

        Args:
            bank: Bank number

        Returns:
            Formatted summary string
        """
        analysis = self.analyze_bank(bank)

        lines = [
            f"Bank ${bank:02X} Space Analysis",
            "=" * 50,
            f"Total size:  {analysis.total_size:,} bytes (64 KB)",
            f"Used:        {analysis.used_bytes:,} bytes ({analysis.usage_percent:.1f}%)",
            f"Free:        {analysis.free_bytes:,} bytes ({100 - analysis.usage_percent:.1f}%)",
            "",
        ]

        if analysis.free_regions:
            lines.append("Free Regions:")
            lines.append("-" * 50)
            for r in sorted(analysis.free_regions, key=lambda x: x.size, reverse=True)[:10]:
                fill_name = {0xFF: "erased", 0x00: "zeroed", 0xEA: "NOP"}.get(
                    r.fill_byte, f"${r.fill_byte:02X}"
                )
                lines.append(
                    f"  ${r.start:04X}-${r.end:04X}: {r.size:,} bytes ({fill_name})"
                )
                lines.append(f"    Between: {r.after_component} -> {r.before_component}")
            if len(analysis.free_regions) > 10:
                lines.append(f"  ... and {len(analysis.free_regions) - 10} more regions")
            lines.append("")

        if analysis.component_sizes:
            lines.append("Component Sizes:")
            lines.append("-" * 50)
            for name, size in sorted(
                analysis.component_sizes.items(),
                key=lambda x: x[1],
                reverse=True
            ):
                if size > 0:
                    lines.append(f"  {name:20} {size:,} bytes")
            lines.append("")

        return "\n".join(lines)

    def analyze_all_banks(self) -> dict[int, SpaceAnalysis]:
        """Analyze all banks in ROM.

        Returns:
            Dict mapping bank number to SpaceAnalysis
        """
        results = {}
        for bank in [0xFC, 0xFD, 0xFE, 0xFF]:
            results[bank] = self.analyze_bank(bank)
        return results

    def get_full_summary(self) -> str:
        """Get summary of all banks.

        Returns:
            Complete space analysis summary
        """
        lines = [
            "ROM Space Analysis",
            "=" * 60,
            "",
        ]

        total_used = 0
        total_free = 0

        for bank in [0xFC, 0xFD, 0xFE, 0xFF]:
            analysis = self.analyze_bank(bank)
            total_used += analysis.used_bytes
            total_free += analysis.free_bytes

            lines.append(
                f"Bank ${bank:02X}: {analysis.used_bytes:,} used / "
                f"{analysis.free_bytes:,} free ({analysis.usage_percent:.1f}% used)"
            )

        lines.append("")
        lines.append("-" * 60)
        total = total_used + total_free
        lines.append(
            f"TOTAL:   {total_used:,} used / {total_free:,} free "
            f"({(total_used/total)*100:.1f}% used)"
        )
        lines.append("")

        # Add detailed Bank $FF breakdown
        lines.append(self.get_summary(0xFF))

        return "\n".join(lines)


# =============================================================================
# ROM5 Compression-Aware Analysis
# =============================================================================

@dataclass
class ROM5SpaceAnalysis:
    """Space analysis for ROM5 packed ROMs with compression tiers."""
    target_size: int                    # Target ROM size (128K, 256K, etc.)
    tier1_used: int                     # Uncompressed boot-essential
    tier1_available: int                # Space available for Tier 1
    tier2_compressed_used: int          # Compressed in ROM
    tier2_decompressed_size: int        # Size when decompressed to RAM
    dispatcher_size: int                # Custom dispatcher overhead
    decompressor_size: int              # LZ4 decompressor
    firmware_size: int                  # Bank $FF firmware
    free_rom_space: int                 # Remaining ROM space
    ram_required: int                   # RAM needed for Tier 2 tools
    compression_ratio: float            # Average compression ratio


class ROM5SpaceAnalyzer:
    """Analyzes space in ROM5-style packed ROMs.

    ROM5 uses tiered loading:
    - Tier 1: Uncompressed in ROM, runs in place
    - Tier 2: Compressed in ROM, decompressed to RAM at boot
    - Tier 3: Loaded from disk on demand

    IMPORTANT: ROM5 compression ONLY applies to toolbox code (Banks $FC-$FE).
    Bank $FF (firmware) MUST still respect all hardware constraints:
    - Reset/IRQ/NMI vectors at $FFFA-$FFFF
    - Slot ROMs at $C100-$C7FF (hardware decoded!)
    - Expansion ROM at $C800-$CFFF
    - Firmware entry points at expected addresses

    The hardware doesn't know about compression - it just reads addresses.
    Compressed tools work because the DISPATCHER intercepts JSL $E10000
    calls and handles decompression transparently.
    """

    # ROM5 signature
    ROM5_SIGNATURE = b"; ROM5 Tool Dispatcher"

    # Standard sizes
    DISPATCHER_SIZE = 2048
    DECOMPRESSOR_SIZE = 512
    FIRMWARE_SIZE = 32 * 1024  # Bank $FF

    # Hardware constraints that CANNOT be changed even in ROM5
    # These addresses are decoded by hardware, not software
    ROM5_HARDWARE_CONSTRAINTS = """
    ROM5 STILL REQUIRES these hardware-defined locations:

    Bank $FF (Firmware) - NO COMPRESSION ALLOWED:
    +-------------------------------------------------------------+
    | $C100-$C1FF  Slot 1 ROM    <- Hardware decoded              |
    | $C200-$C2FF  Slot 2 ROM    <- Hardware decoded              |
    | $C300-$C3FF  Slot 3 ROM    <- Hardware decoded              |
    | $C400-$C4FF  Slot 4 ROM    <- Hardware decoded              |
    | $C500-$C5FF  Slot 5 ROM    <- Hardware decoded              |
    | $C600-$C6FF  Slot 6 ROM    <- Hardware decoded              |
    | $C700-$C7FF  Slot 7 ROM    <- Hardware decoded              |
    | $C800-$CFFF  Expansion ROM <- Hardware bank-switched        |
    | $FFFA-$FFFB  NMI Vector    <- 65816 CPU requirement         |
    | $FFFC-$FFFD  Reset Vector  <- 65816 CPU requirement         |
    | $FFFE-$FFFF  IRQ Vector    <- 65816 CPU requirement         |
    +-------------------------------------------------------------+

    Banks $FC-$FE (Toolbox) - Compression OK:
    +-------------------------------------------------------------+
    | $E10000      Tool Dispatch <- Must be dispatcher entry      |
    | Everything else can be compressed or relocated              |
    | Dispatcher handles decompression transparently              |
    +-------------------------------------------------------------+
    """

    def __init__(self, rom_data: bytes):
        """Initialize analyzer.

        Args:
            rom_data: ROM image data
        """
        self.rom_data = rom_data
        self.is_rom5 = self._detect_rom5()

    def _detect_rom5(self) -> bool:
        """Detect if this is a ROM5 packed ROM."""
        return self.ROM5_SIGNATURE in self.rom_data[:4096]

    def analyze(self) -> Optional[ROM5SpaceAnalysis]:
        """Analyze ROM5 space usage.

        Returns:
            ROM5SpaceAnalysis or None if not a ROM5 ROM
        """
        if not self.is_rom5:
            return None

        target_size = len(self.rom_data)

        # Parse ROM5 header to get tier sizes
        # The dispatcher header contains metadata about the layout
        tier1_used = 0
        tier2_compressed = 0
        tier2_decompressed = 0

        # Look for tier metadata in header comments
        header = self.rom_data[:512].decode('ascii', errors='ignore')

        import re
        tier1_match = re.search(r'Tier1:\s*(\d+)', header)
        tier2_match = re.search(r'Tier2:\s*(\d+)', header)

        if tier1_match:
            tier1_used = int(tier1_match.group(1))
        if tier2_match:
            tier2_compressed = int(tier2_match.group(1))

        # Calculate available space
        overhead = self.DISPATCHER_SIZE + self.DECOMPRESSOR_SIZE
        firmware_offset = target_size - self.FIRMWARE_SIZE
        available_for_tools = firmware_offset - overhead

        tier1_available = available_for_tools - tier2_compressed
        free_rom = available_for_tools - tier1_used - tier2_compressed

        # Estimate compression ratio (typical for code is 30-40% savings)
        if tier2_compressed > 0 and tier2_decompressed > 0:
            ratio = tier2_compressed / tier2_decompressed
        else:
            ratio = 0.65  # Assume 35% compression

        return ROM5SpaceAnalysis(
            target_size=target_size,
            tier1_used=tier1_used,
            tier1_available=tier1_available,
            tier2_compressed_used=tier2_compressed,
            tier2_decompressed_size=tier2_decompressed,
            dispatcher_size=self.DISPATCHER_SIZE,
            decompressor_size=self.DECOMPRESSOR_SIZE,
            firmware_size=self.FIRMWARE_SIZE,
            free_rom_space=free_rom,
            ram_required=tier2_decompressed,
            compression_ratio=ratio,
        )

    def estimate_compressed_size(self, uncompressed_size: int) -> int:
        """Estimate compressed size for planning.

        Args:
            uncompressed_size: Original size in bytes

        Returns:
            Estimated compressed size
        """
        # Typical 65816 code compresses to about 65-70% of original
        return int(uncompressed_size * 0.67)

    def can_fit_component(
        self,
        component_size: int,
        tier: int,
        current_analysis: ROM5SpaceAnalysis,
    ) -> tuple[bool, str]:
        """Check if a component can fit in the specified tier.

        Args:
            component_size: Size in bytes (uncompressed)
            tier: Tier number (1 or 2)
            current_analysis: Current space analysis

        Returns:
            Tuple of (can_fit, message)
        """
        if tier == 1:
            if component_size <= current_analysis.free_rom_space:
                return True, f"Fits in Tier 1 with {current_analysis.free_rom_space - component_size} bytes to spare"
            else:
                shortfall = component_size - current_analysis.free_rom_space
                return False, f"Tier 1 overflow by {shortfall} bytes - consider Tier 2"

        elif tier == 2:
            compressed_est = self.estimate_compressed_size(component_size)
            if compressed_est <= current_analysis.free_rom_space:
                ram_needed = current_analysis.ram_required + component_size
                return True, f"Fits in Tier 2 (~{compressed_est} bytes compressed), needs {ram_needed} bytes RAM"
            else:
                return False, f"Even compressed (~{compressed_est} bytes), won't fit - consider Tier 3 (disk)"

        else:
            return True, "Tier 3 (disk) - no ROM space needed"

    def get_packing_recommendations(self) -> str:
        """Get recommendations for ROM5 packing.

        Returns:
            Formatted recommendations
        """
        analysis = self.analyze()
        if not analysis:
            return "Not a ROM5 ROM - no packing recommendations"

        lines = [
            "ROM5 Packing Recommendations",
            "=" * 50,
            f"Target: {analysis.target_size // 1024}KB ROM",
            "",
            "Current Usage:",
            f"  Tier 1 (uncompressed): {analysis.tier1_used:,} bytes",
            f"  Tier 2 (compressed):   {analysis.tier2_compressed_used:,} bytes",
            f"  Overhead:              {analysis.dispatcher_size + analysis.decompressor_size:,} bytes",
            f"  Firmware:              {analysis.firmware_size:,} bytes",
            f"  FREE:                  {analysis.free_rom_space:,} bytes",
            "",
            "RAM Required for Tier 2: {:,} bytes".format(analysis.ram_required),
            "",
        ]

        # Recommendations based on free space
        if analysis.free_rom_space > 10000:
            lines.append("Status: Good headroom - can add more Tier 1 tools")
        elif analysis.free_rom_space > 2000:
            lines.append("Status: Moderate space - prefer Tier 2 for new tools")
        else:
            lines.append("Status: Tight - new tools should be Tier 2 or 3")

        return "\n".join(lines)


class UnifiedSpaceAnalyzer:
    """Unified analyzer that handles both standard and ROM5 ROMs."""

    def __init__(self, rom_data: bytes):
        """Initialize with ROM data.

        Args:
            rom_data: ROM image data
        """
        self.rom_data = rom_data
        self.rom5_analyzer = ROM5SpaceAnalyzer(rom_data)
        self.standard_analyzer = FreeSpaceAnalyzer(rom_data)

    def analyze(self) -> str:
        """Get complete space analysis.

        Returns:
            Formatted analysis appropriate for ROM type
        """
        if self.rom5_analyzer.is_rom5:
            return self._analyze_rom5()
        else:
            return self._analyze_standard()

    def _analyze_rom5(self) -> str:
        """Analyze ROM5 packed ROM."""
        lines = [
            "ROM5 PACKED ROM DETECTED",
            "=" * 60,
            "",
            self.rom5_analyzer.get_packing_recommendations(),
            "",
            "Standard Bank Analysis (for reference):",
            "-" * 40,
            self.standard_analyzer.get_full_summary(),
        ]
        return "\n".join(lines)

    def _analyze_standard(self) -> str:
        """Analyze standard ROM."""
        return self.standard_analyzer.get_full_summary()

    def get_edit_constraints(self, component: str, new_size: int) -> list[str]:
        """Get constraints for editing a component.

        Args:
            component: Component name
            new_size: Proposed new size

        Returns:
            List of constraint messages
        """
        messages = []

        if self.rom5_analyzer.is_rom5:
            analysis = self.rom5_analyzer.analyze()
            if analysis:
                # Check if resize would fit
                can_fit, msg = self.rom5_analyzer.can_fit_component(
                    new_size, 1, analysis
                )
                if not can_fit:
                    messages.append(f"ROM5 Tier 1: {msg}")

                can_fit2, msg2 = self.rom5_analyzer.can_fit_component(
                    new_size, 2, analysis
                )
                messages.append(f"ROM5 Tier 2: {msg2}")

        # Always check hardware constraints
        validator = ROMConstraintValidator(self.rom_data)
        edit_validator = EditValidator(self.rom_data)

        for boundary in BANK_FF_COMPONENT_BOUNDARIES:
            if boundary.name.lower() == component.lower():
                available = boundary.max_end - boundary.start + 1
                if new_size > available:
                    messages.append(
                        f"Hardware: Would overflow into {boundary.blocking_region} "
                        f"(max {available:,} bytes, need {new_size:,})"
                    )
                else:
                    messages.append(
                        f"Hardware: OK - {available - new_size:,} bytes to spare before {boundary.blocking_region}"
                    )
                break

        return messages


# =============================================================================
# Convenience Functions
# =============================================================================

def analyze_rom_space(rom_path: str) -> str:
    """Analyze free space in a ROM file.

    Args:
        rom_path: Path to ROM file

    Returns:
        Formatted space analysis
    """
    with open(rom_path, 'rb') as f:
        rom_data = f.read()

    analyzer = FreeSpaceAnalyzer(rom_data)
    return analyzer.get_full_summary()


def validate_rom_file(rom_path: str) -> tuple[bool, str]:
    """Validate a ROM file against hardware constraints.

    Args:
        rom_path: Path to ROM file

    Returns:
        Tuple of (is_valid, summary_message)
    """
    with open(rom_path, 'rb') as f:
        rom_data = f.read()

    validator = ROMConstraintValidator(rom_data)
    validator.validate_all()

    return validator.is_valid(), validator.get_summary()


def get_hardware_regions() -> list[HardwareRegion]:
    """Get list of all hardware-defined regions.

    Returns:
        List of HardwareRegion objects
    """
    return BANK_FF_REGIONS.copy()


def get_component_boundaries() -> list[ComponentBoundary]:
    """Get list of component boundaries.

    Returns:
        List of ComponentBoundary objects
    """
    return BANK_FF_COMPONENT_BOUNDARIES.copy()
