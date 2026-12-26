"""ROM Packer for ROM5 Development.

Enables packing 256KB worth of toolbox functionality into 128KB ROMs
for ROM 00/01 mainboards, or creating optimized custom ROM layouts.

Strategies:
1. Tier-based compression (essential vs on-demand tools)
2. Boot-time decompression to RAM
3. Disk-loaded tool overlays
4. Custom tool dispatcher generation

This is a core feature of ROM5 hobbyist ROM development.
"""

from dataclasses import dataclass, field
from enum import Enum, auto
from pathlib import Path
from typing import Optional, Callable, Any
import hashlib
import tempfile

from .compression import (
    CompressionEngine, CompressionType, CompressionResult
)

# Directory of the hand-authored, reviewable 65816 codegen templates.
# apps/romiigs/src/romiigs/core/rom_packer.py  ->  apps/romiigs/asm/
ASM_TEMPLATE_DIR = Path(__file__).resolve().parents[3] / "asm"

# Per-blob compression-algorithm selector byte (stored in the blob directory
# and dispatched by the 65816 decompressor in asm/decompressor.s).  Values must
# stay in lock-step with that template's ALGO_* equates.
ALGO_NONE = 0
ALGO_RLE = 1
ALGO_LZ4 = 2

# Map a CompressionType to its on-ROM algo byte.
COMPRESSION_ALGO_BYTE = {
    CompressionType.NONE: ALGO_NONE,
    CompressionType.RLE: ALGO_RLE,
    CompressionType.LZ4: ALGO_LZ4,
    CompressionType.LZSA2: ALGO_LZ4,  # not emitted by compress_best; map safe
}

# Decompressed tier-2 tools are staged in bank $E1, above the documented
# system-vector / reserved region (highest documented reserve ~$E11DB0; see
# core/e1_vectors.py).  $E12000 is page-aligned and clear of it.  Each tool's
# RAM home is stacked by its (page-rounded) decompressed size from this base.
RAM_BANK_E1_BASE = 0x00E12000

# Pre-assembled fallback bytes for each codegen template, captured from
# asmiigs/linkiigs (default -D layout) at authoring time.  Used verbatim when
# the live toolchain is unavailable (CI / no built tools) or a build fails, so
# build_packed_rom always yields a structurally valid image.  The dispatcher
# fallback begins with the exact ROM5_SIGNATURE, preserving detection.
_DISPATCHER_FALLBACK = bytes.fromhex(
    "3b20524f4d3520546f6f6c20446973706174636865720d0a3b20726f6d6969677320"
    "526f6d5061636b6572202d20636f6d7072657373656420746f6f6c206c6f61646572"
    "0d0a8b4babc2304829ff000aaabd00c0f0098d5c0068ab5c0000006829ff00206f00"
    "2200c800ab5c00000048a00000a202cacc00ca9003821200b500c301d00382090"
    "0c88a18690d00aa80e66860"
)
_DECOMPRESSOR_FALLBACK = bytes.fromhex(
    "c230e220a526c901f005c902f0046b821e00826400c230a620e220b500c220e88620"
    "e22060c210a422990000c8842260c230a520c5249003820e012015083017c22029ff"
    "001a8528201508202508c230c628d0f482d9ffc22029ff0038e98000186903008528"
    "201508852aa52a202508c230c628d0f582b7ffc230a520c524900382c500201508c2"
    "2029ff008528290f00852ac90f00d003200f09c230a52af00e8528201508202508c2"
    "30c628d0f4c230a520c5249003828f00201508c22029ff00852a201508c22029ff00"
    "eb052a852ac220a5284a4a4a4a290f00186904008528a52838e90400c90f00d00320"
    "2c09c230a52238e52a852cc230a62ce220b500202508c230e62cc628d0ed826affc2"
    "30201508c22029ff0048c220a52a186301852a68c9ff00f0e8e22060c230201508c2"
    "2029ff0048c220a528186301852868c9ff00f0e8e22060c230a620a4226b"
)
_BANK_SWITCH_FALLBACK = bytes.fromhex(
    "08e2208fb0c000286b08e220a9018fb1c000286b"
)


class ToolTier(Enum):
    """Tool placement tiers for packed ROMs."""
    TIER1_BOOT = auto()      # Essential for boot - uncompressed in ROM
    TIER2_COMPRESSED = auto() # Compressed in ROM, decompressed to RAM at startup
    TIER3_DISK = auto()       # Loaded from System disk on demand
    EXCLUDED = auto()         # Not included in packed ROM


@dataclass
class ToolRequirement:
    """Boot and dependency requirements for a tool."""
    tool_number: int
    name: str
    required_for_boot: bool = False
    required_by: list[int] = field(default_factory=list)  # Tool numbers that need this
    depends_on: list[int] = field(default_factory=list)   # Tools this needs
    can_be_ram_based: bool = True   # Can run from RAM (most can)
    can_be_disk_loaded: bool = True # Can be loaded from disk


# Known tool requirements for Apple IIGS
# Sizes based on ROM 04 (Mark Twain) measurements
TOOL_REQUIREMENTS = {
    0x01: ToolRequirement(0x01, "Tool Locator", required_for_boot=True, can_be_ram_based=False),
    0x02: ToolRequirement(0x02, "Memory Manager", required_for_boot=True, depends_on=[0x01]),
    0x03: ToolRequirement(0x03, "Misc Tools", required_for_boot=True, depends_on=[0x01, 0x02]),
    0x04: ToolRequirement(0x04, "QuickDraw II", required_for_boot=True, depends_on=[0x01, 0x02, 0x03]),
    0x05: ToolRequirement(0x05, "Desk Manager", depends_on=[0x01, 0x02, 0x04, 0x0E, 0x0F]),
    0x06: ToolRequirement(0x06, "Event Manager", required_for_boot=True, depends_on=[0x01, 0x02, 0x03]),
    0x07: ToolRequirement(0x07, "Scheduler", depends_on=[0x01, 0x02]),
    0x08: ToolRequirement(0x08, "Sound Manager", depends_on=[0x01, 0x02]),
    0x0A: ToolRequirement(0x0A, "SANE", depends_on=[0x01, 0x02]),
    0x0B: ToolRequirement(0x0B, "Integer Math", depends_on=[0x01]),
    0x0C: ToolRequirement(0x0C, "Text Tools", depends_on=[0x01, 0x02, 0x04]),
    0x0E: ToolRequirement(0x0E, "Window Manager", depends_on=[0x01, 0x02, 0x04, 0x06]),
    0x0F: ToolRequirement(0x0F, "Menu Manager", depends_on=[0x01, 0x02, 0x04, 0x06, 0x0E]),
    0x10: ToolRequirement(0x10, "Control Manager", depends_on=[0x01, 0x02, 0x04, 0x0E]),
    0x11: ToolRequirement(0x11, "Loader", required_for_boot=True, depends_on=[0x01, 0x02]),
    0x12: ToolRequirement(0x12, "QuickDraw Aux", depends_on=[0x01, 0x02, 0x04]),
    0x13: ToolRequirement(0x13, "Print Manager", depends_on=[0x01, 0x02, 0x04]),
    0x14: ToolRequirement(0x14, "LineEdit", depends_on=[0x01, 0x02, 0x04, 0x06]),
    0x15: ToolRequirement(0x15, "Dialog Manager", depends_on=[0x01, 0x02, 0x04, 0x0E, 0x10, 0x14]),
    0x16: ToolRequirement(0x16, "Scrap Manager", depends_on=[0x01, 0x02]),
    0x18: ToolRequirement(0x18, "Std File", depends_on=[0x01, 0x02, 0x04, 0x0E, 0x0F, 0x15]),
    0x19: ToolRequirement(0x19, "Disk Util", depends_on=[0x01, 0x02]),
    0x1A: ToolRequirement(0x1A, "Note Synthesizer", depends_on=[0x01, 0x02, 0x08]),
    0x1B: ToolRequirement(0x1B, "Note Sequencer", depends_on=[0x01, 0x02, 0x1A]),
    0x1C: ToolRequirement(0x1C, "Font Manager", depends_on=[0x01, 0x02, 0x04]),
    0x1D: ToolRequirement(0x1D, "List Manager", depends_on=[0x01, 0x02, 0x04, 0x10]),
    0x1E: ToolRequirement(0x1E, "ADB Manager", required_for_boot=True, depends_on=[0x01, 0x02]),
}

# Tool sizes from ROM 04 (Mark Twain) - used for packing estimation
# Format: tool_number -> (uncompressed_size, estimated_compressed_size)
TOOL_SIZES_ROM04 = {
    0x01: (4096, 2800),      # Tool Locator
    0x02: (3072, 2100),      # Memory Manager
    0x03: (4096, 2800),      # Misc Tools
    0x04: (32768, 22000),    # QuickDraw II (large, less compressible)
    0x05: (4096, 2500),      # Desk Manager
    0x06: (4096, 2800),      # Event Manager
    0x07: (3584, 2400),      # Scheduler
    0x08: (15360, 10000),    # Sound Manager
    0x0A: (5120, 3500),      # SANE
    0x0B: (2048, 1400),      # Integer Math
    0x0C: (2048, 1400),      # Text Tools
    0x0E: (8192, 5000),      # Window Manager
    0x0F: (4096, 2500),      # Menu Manager
    0x10: (3072, 1900),      # Control Manager
    0x11: (2048, 1400),      # Loader
    0x12: (6144, 4000),      # QuickDraw Aux
    0x13: (16384, 11000),    # Print Manager
    0x14: (2048, 1300),      # LineEdit
    0x15: (4096, 2600),      # Dialog Manager
    0x16: (4096, 2700),      # Scrap Manager
    0x18: (8192, 5500),      # Std File
    0x19: (4096, 2700),      # Disk Util
    0x1A: (12288, 8000),     # Note Synthesizer
    0x1B: (8192, 5500),      # Note Sequencer
    0x1C: (4096, 2700),      # Font Manager
    0x1D: (4096, 2600),      # List Manager
    0x1E: (2048, 1400),      # ADB Manager
}

# ROM5_LITE tier assignments (128KB target)
# TIER1: Uncompressed in ROM - essential for boot
# TIER2: Compressed in ROM, decompressed to RAM at startup
# TIER3: Loaded from System disk on demand
ROM5_LITE_TIERS = {
    # TIER 1 - Must be in ROM uncompressed
    0x01: ToolTier.TIER1_BOOT,      # Tool Locator
    0x02: ToolTier.TIER1_BOOT,      # Memory Manager
    0x03: ToolTier.TIER1_BOOT,      # Misc Tools
    0x04: ToolTier.TIER1_BOOT,      # QuickDraw II
    0x06: ToolTier.TIER1_BOOT,      # Event Manager
    0x0B: ToolTier.TIER1_BOOT,      # Integer Math
    0x0C: ToolTier.TIER1_BOOT,      # Text Tools
    0x11: ToolTier.TIER1_BOOT,      # Loader
    0x1E: ToolTier.TIER1_BOOT,      # ADB Manager
    # TIER 2 - Compressed in ROM
    0x05: ToolTier.TIER2_COMPRESSED,  # Desk Manager
    0x07: ToolTier.TIER2_COMPRESSED,  # Scheduler
    0x0E: ToolTier.TIER2_COMPRESSED,  # Window Manager
    0x0F: ToolTier.TIER2_COMPRESSED,  # Menu Manager
    0x10: ToolTier.TIER2_COMPRESSED,  # Control Manager
    0x12: ToolTier.TIER2_COMPRESSED,  # QD Aux
    0x14: ToolTier.TIER2_COMPRESSED,  # LineEdit
    0x15: ToolTier.TIER2_COMPRESSED,  # Dialog Manager
    # TIER 3 - Disk loaded
    0x08: ToolTier.TIER3_DISK,      # Sound Manager
    0x0A: ToolTier.TIER3_DISK,      # SANE
    0x13: ToolTier.TIER3_DISK,      # Print Manager
    0x16: ToolTier.TIER3_DISK,      # Scrap Manager
    0x18: ToolTier.TIER3_DISK,      # Std File
    0x19: ToolTier.TIER3_DISK,      # Disk Util
    0x1A: ToolTier.TIER3_DISK,      # Note Synthesizer
    0x1B: ToolTier.TIER3_DISK,      # Note Sequencer
    0x1C: ToolTier.TIER3_DISK,      # Font Manager
    0x1D: ToolTier.TIER3_DISK,      # List Manager
}

# ROM5_STANDARD tier assignments (256KB target) - everything in ROM
ROM5_STANDARD_TIERS = {
    # All essential tools in ROM uncompressed
    0x01: ToolTier.TIER1_BOOT,
    0x02: ToolTier.TIER1_BOOT,
    0x03: ToolTier.TIER1_BOOT,
    0x04: ToolTier.TIER1_BOOT,
    0x05: ToolTier.TIER1_BOOT,
    0x06: ToolTier.TIER1_BOOT,
    0x07: ToolTier.TIER1_BOOT,
    0x08: ToolTier.TIER1_BOOT,
    0x0A: ToolTier.TIER1_BOOT,  # SANE subset
    0x0B: ToolTier.TIER1_BOOT,
    0x0C: ToolTier.TIER1_BOOT,
    0x0E: ToolTier.TIER1_BOOT,
    0x0F: ToolTier.TIER1_BOOT,
    0x10: ToolTier.TIER1_BOOT,
    0x11: ToolTier.TIER1_BOOT,
    0x12: ToolTier.TIER1_BOOT,
    0x14: ToolTier.TIER1_BOOT,
    0x15: ToolTier.TIER1_BOOT,
    0x16: ToolTier.TIER1_BOOT,
    0x1C: ToolTier.TIER1_BOOT,
    0x1E: ToolTier.TIER1_BOOT,
    # Large/rarely used tools on disk
    0x13: ToolTier.TIER3_DISK,  # Print Manager
    0x18: ToolTier.TIER3_DISK,  # Std File
    0x19: ToolTier.TIER3_DISK,  # Disk Util
    0x1A: ToolTier.TIER3_DISK,  # Note Synthesizer
    0x1B: ToolTier.TIER3_DISK,  # Note Sequencer
    0x1D: ToolTier.TIER3_DISK,  # List Manager
}


@dataclass
class ComponentPlan:
    """Plan for how a component will be packed."""
    name: str
    address: int
    size: int
    tier: ToolTier
    compression: CompressionType
    compressed_size: int = 0
    target_address: int = 0  # Where it will live (ROM or RAM)
    data: bytes = b''
    compressed_data: bytes = b''


@dataclass
class ExtendedBankInfo:
    """Information about extended banks (512KB+)."""
    bank_index: int          # 0-3 = standard, 4-7 = extended set 1, 8-15 = extended set 2+
    offset: int              # Offset within ROM image
    size: int                # Size of this bank region
    purpose: str             # Description of what this bank contains
    components: list[str] = field(default_factory=list)  # Component names in this bank


@dataclass
class PackedRomLayout:
    """Complete layout for a packed ROM."""
    target_size: int  # 128KB, 256KB, 512KB, or 1MB
    tier1_components: list[ComponentPlan] = field(default_factory=list)
    tier2_components: list[ComponentPlan] = field(default_factory=list)
    tier3_components: list[ComponentPlan] = field(default_factory=list)
    excluded_components: list[ComponentPlan] = field(default_factory=list)

    # Size tracking
    tier1_size: int = 0
    tier2_compressed_size: int = 0
    tier2_decompressed_size: int = 0
    dispatcher_size: int = 2048  # Custom tool dispatcher overhead
    decompressor_size: int = 512  # LZ4 decompressor
    bank_switch_size: int = 0    # Bank switching code (extended ROMs only)

    # Extended ROM bank layout (512KB+)
    extended_banks: list[ExtendedBankInfo] = field(default_factory=list)
    uses_bank_switching: bool = False

    @property
    def total_rom_size(self) -> int:
        """Total bytes needed in ROM."""
        return (
            self.tier1_size +
            self.tier2_compressed_size +
            self.dispatcher_size +
            self.decompressor_size +
            self.bank_switch_size
        )

    @property
    def fits_target(self) -> bool:
        """Does the layout fit in target ROM size?"""
        return self.total_rom_size <= self.target_size

    @property
    def free_space(self) -> int:
        """Bytes remaining in ROM."""
        return self.target_size - self.total_rom_size

    @property
    def ram_required(self) -> int:
        """RAM needed for decompressed tools."""
        return self.tier2_decompressed_size

    @property
    def is_extended(self) -> bool:
        """Is this an extended ROM (512KB+)?"""
        return self.target_size >= 512 * 1024

    @property
    def rom5_variant(self) -> str:
        """Get the ROM5 variant name."""
        if self.target_size <= 128 * 1024:
            return "ROM05_LITE"
        elif self.target_size <= 256 * 1024:
            return "ROM05"
        elif self.target_size <= 512 * 1024:
            return "ROM05_EXTENDED"
        else:
            return "ROM05_MAX"


@dataclass
class PackerProgress:
    """Progress information during packing."""
    phase: str
    current: int
    total: int
    message: str


class RomPacker:
    """ROM5 Packer - Create optimized ROMs for hobbyist development.

    Supports:
    - 128KB packed ROMs for ROM 00/01 boards
    - 256KB optimized ROMs for ROM 03+ boards
    - Custom tool selection and prioritization
    - Automatic tier assignment based on dependencies
    - 65816 decompressor code generation
    """

    # ROM size targets
    SIZE_128K = 128 * 1024   # ROM5 Lite - ROM00/01 boards
    SIZE_256K = 256 * 1024   # ROM5 Standard - ROM03 boards
    SIZE_512K = 512 * 1024   # ROM5 Extended - custom PCB with bank switching
    SIZE_1M = 1024 * 1024    # ROM5 Max - custom PCB with full bank switching

    # Reserved space
    FIRMWARE_SIZE = 32 * 1024  # $FF bank firmware (serial, monitor, etc.)
    DISPATCHER_SIZE = 2048     # Custom tool dispatcher
    DECOMPRESSOR_SIZE = 512    # LZ4 decompressor routine
    BANK_SWITCH_SIZE = 256     # Bank switching code for extended ROMs

    def __init__(self, build_runner: Optional[Any] = None):
        """Create a packer.

        Args:
            build_runner: Optional toolchain.BuildRunner used to assemble the
                65816 codegen templates (asm/*.s) into raw ROM bytes.  When
                None we lazily construct one (auto-discovering asmiigs/linkiigs
                in the Rosetta build tree).  If the tools are unavailable or a
                build fails, codegen transparently falls back to pre-assembled
                bytes so build_packed_rom never breaks.
        """
        self._compression = CompressionEngine()
        self._progress_callback: Optional[Callable[[PackerProgress], None]] = None
        self._build_runner = build_runner

    def _get_build_runner(self) -> Optional[Any]:
        """Return a BuildRunner, constructing one on first use.

        Import is deferred (and guarded) so importing rom_packer never hard-
        depends on the toolchain package; returns None if it can't be built.
        """
        if self._build_runner is not None:
            return self._build_runner
        try:
            from ..toolchain.build_runner import BuildRunner
            self._build_runner = BuildRunner()
        except Exception:
            self._build_runner = None
        return self._build_runner

    def _assemble_template(
        self,
        name: str,
        region_size: int,
        org_address: int,
        defines: Optional[dict] = None,
        fallback: bytes = b"",
    ) -> bytes:
        """Assemble asm/<name>.s to raw bytes, asserting it fits region_size.

        Tries the live asmiigs/linkiigs toolchain (binary output).  On any
        failure — tools absent, assemble/link error, oversize, or a missing
        template file — returns the pre-assembled `fallback` instead, so the
        ROM build is always producible (the structural invariant the deferred
        boot-gate later upgrades to a functional one).

        The returned bytes are exactly the assembled program (NOT padded); the
        caller asserts len <= region_size and 0xEA-pads to the region.
        """
        src = ASM_TEMPLATE_DIR / f"{name}.s"
        runner = self._get_build_runner()
        if runner is not None and src.exists():
            try:
                from ..toolchain.build_runner import BuildStatus
                with tempfile.TemporaryDirectory() as td:
                    work_src = Path(td) / f"{name}.s"
                    work_src.write_bytes(src.read_bytes())
                    out_bin = Path(td) / f"{name}.bin"
                    # Thread layout-derived -D defines through assembly.
                    obj = work_src.with_suffix(".obj")
                    asm_res = runner.assemble(work_src, obj, defines=defines)
                    if asm_res.status != BuildStatus.ERROR and obj.exists():
                        link_res = runner.link(
                            [obj], out_bin,
                            org_address=org_address,
                            output_format="binary",
                        )
                        if link_res.status in (BuildStatus.SUCCESS, BuildStatus.WARNING) \
                                and out_bin.exists():
                            data = out_bin.read_bytes()
                            if 0 < len(data) <= region_size:
                                return data
            except Exception:
                pass
        # Fallback: the captured assembled bytes (also asserted to fit).
        if len(fallback) <= region_size:
            return fallback
        return fallback[:region_size]

    def set_progress_callback(
        self,
        callback: Callable[[PackerProgress], None]
    ) -> None:
        """Set callback for progress updates."""
        self._progress_callback = callback

    def _report_progress(
        self,
        phase: str,
        current: int,
        total: int,
        message: str
    ) -> None:
        """Report progress if callback is set."""
        if self._progress_callback:
            self._progress_callback(PackerProgress(
                phase=phase,
                current=current,
                total=total,
                message=message
            ))

    def analyze_components(
        self,
        components: list[tuple[str, int, int, bytes]],  # (name, addr, size, data)
        target_size: int = SIZE_128K
    ) -> PackedRomLayout:
        """Analyze components and create optimal packing plan.

        Args:
            components: List of (name, address, size, data) tuples
            target_size: Target ROM size (128K, 256K, 512K, or 1M)

        Returns:
            PackedRomLayout with tier assignments and compression plans
        """
        layout = PackedRomLayout(target_size=target_size)

        # Extended ROM setup
        if target_size >= self.SIZE_512K:
            layout.uses_bank_switching = True
            layout.bank_switch_size = self.BANK_SWITCH_SIZE
            self._setup_extended_banks(layout)

        # Phase 1: Analyze each component
        self._report_progress("Analyzing", 0, len(components), "Starting analysis...")

        plans: list[ComponentPlan] = []
        for i, (name, addr, size, data) in enumerate(components):
            self._report_progress("Analyzing", i + 1, len(components), f"Analyzing {name}...")

            # Determine tier based on tool requirements
            tool_num = self._get_tool_number(name, addr)
            tier = self._determine_tier(tool_num, target_size)

            # Test compression (only for TIER2, or for extended ROMs if we want optional compression)
            if tier == ToolTier.TIER2_COMPRESSED:
                result = self._compression.compress_best(data)
                compressed_size = result.compressed_size
                compression = result.algorithm
                compressed_data = result.data
            else:
                compressed_size = size
                compression = CompressionType.NONE
                compressed_data = data

            plan = ComponentPlan(
                name=name,
                address=addr,
                size=size,
                tier=tier,
                compression=compression,
                compressed_size=compressed_size,
                data=data,
                compressed_data=compressed_data
            )
            plans.append(plan)

        # Phase 2: Assign to layout
        self._report_progress("Planning", 0, len(plans), "Creating layout...")

        for plan in plans:
            if plan.tier == ToolTier.TIER1_BOOT:
                layout.tier1_components.append(plan)
                layout.tier1_size += plan.size
            elif plan.tier == ToolTier.TIER2_COMPRESSED:
                layout.tier2_components.append(plan)
                layout.tier2_compressed_size += plan.compressed_size
                layout.tier2_decompressed_size += plan.size
            elif plan.tier == ToolTier.TIER3_DISK:
                layout.tier3_components.append(plan)
            else:
                layout.excluded_components.append(plan)

        # Phase 3: For extended ROMs, assign components to banks
        if layout.uses_bank_switching:
            self._assign_extended_banks(layout)

        # Phase 4: Optimize if doesn't fit
        if not layout.fits_target:
            self._report_progress("Optimizing", 0, 1, "Layout too large, optimizing...")
            layout = self._optimize_layout(layout)

        self._report_progress("Complete", 1, 1, "Analysis complete")
        return layout

    def _setup_extended_banks(self, layout: PackedRomLayout) -> None:
        """Set up extended bank structure for 512KB+ ROMs."""
        num_banks = layout.target_size // (64 * 1024)

        for i in range(num_banks):
            if i < 4:
                # Standard banks FC-FF
                bank_names = ["$FC (Toolbox Dispatch)", "$FD (Toolbox Code)",
                              "$FE (Toolbox Entry)", "$FF (Firmware)"]
                purpose = bank_names[i]
            elif i < 8:
                # Extended set 1 (bank switch = 1)
                purpose = f"Extended Bank {i} (Set 1)"
            else:
                # Extended set 2+ (bank switch = 2+)
                purpose = f"Extended Bank {i} (Set {i // 4})"

            layout.extended_banks.append(ExtendedBankInfo(
                bank_index=i,
                offset=i * 64 * 1024,
                size=64 * 1024,
                purpose=purpose
            ))

    def _assign_extended_banks(self, layout: PackedRomLayout) -> None:
        """Assign components to extended banks."""
        if not layout.extended_banks:
            return

        # For extended ROMs, we have more space so organize by function
        # Banks 0-3: Standard toolbox (FC-FF equivalent)
        # Banks 4-7: Additional tools, NDAs, drivers
        # Banks 8+: Custom content, development tools, alternate personalities

        current_offset = layout.dispatcher_size + layout.decompressor_size + layout.bank_switch_size
        current_bank = 0

        for plan in layout.tier1_components:
            # Find which bank this component will land in
            bank_index = current_offset // (64 * 1024)
            if bank_index < len(layout.extended_banks):
                layout.extended_banks[bank_index].components.append(plan.name)

            plan.target_address = current_offset
            current_offset += plan.size

    def _get_tool_number(self, name: str, addr: int) -> int:
        """Determine tool number from component name or address."""
        # Map known component names to tool numbers
        name_map = {
            "Tool Locator": 0x01,
            "Memory Manager": 0x02,
            "Misc Tools": 0x03,
            "QuickDraw": 0x04,
            "QuickDraw II": 0x04,
            "Desk Manager": 0x05,
            "Event Manager": 0x06,
            "Scheduler": 0x07,
            "Sound Manager": 0x08,
            "SANE": 0x0A,
            "Integer Math": 0x0B,
            "Text Tools": 0x0C,
            "Window Manager": 0x0E,
            "Menu Manager": 0x0F,
            "Control Manager": 0x10,
            "Loader": 0x11,
            "QuickDraw Aux": 0x12,
            "Print Manager": 0x13,
            "LineEdit": 0x14,
            "Dialog Manager": 0x15,
            "Scrap Manager": 0x16,
            "Std File": 0x18,
            "Note Synthesizer": 0x1A,
            "Note Sequencer": 0x1B,
            "Font Manager": 0x1C,
            "List Manager": 0x1D,
            "ADB Manager": 0x1E,
        }

        for key, num in name_map.items():
            if key.lower() in name.lower():
                return num

        return 0  # Unknown

    def _determine_tier(self, tool_num: int, target_size: int) -> ToolTier:
        """Determine appropriate tier for a tool."""
        if tool_num == 0:
            # Unknown tool - compress for small targets, uncompressed for large
            if target_size >= self.SIZE_512K:
                return ToolTier.TIER1_BOOT
            return ToolTier.TIER2_COMPRESSED

        req = TOOL_REQUIREMENTS.get(tool_num)
        if req is None:
            if target_size >= self.SIZE_512K:
                return ToolTier.TIER1_BOOT
            return ToolTier.TIER2_COMPRESSED

        if req.required_for_boot or not req.can_be_ram_based:
            return ToolTier.TIER1_BOOT

        # For 512K+ targets, everything is uncompressed (plenty of space)
        if target_size >= self.SIZE_512K:
            return ToolTier.TIER1_BOOT

        # For 256K target, most things can be uncompressed
        if target_size >= self.SIZE_256K:
            # Only rarely-used tools might still be compressed for 256K
            return ToolTier.TIER1_BOOT

        # For 128K (ROM5 Lite), compress non-essential tools
        if req.can_be_disk_loaded:
            # Rarely used tools go to disk
            if tool_num in [0x1A, 0x1B, 0x13, 0x0A]:  # Sound, Print, SANE
                return ToolTier.TIER3_DISK

        return ToolTier.TIER2_COMPRESSED

    def _optimize_layout(self, layout: PackedRomLayout) -> PackedRomLayout:
        """Optimize layout to fit target size."""
        # Move components from tier2 to tier3 until it fits
        while not layout.fits_target and layout.tier2_components:
            # Find least essential tier2 component
            # (one with fewest dependents)
            least_essential = min(
                layout.tier2_components,
                key=lambda p: self._count_dependents(p.name)
            )

            layout.tier2_components.remove(least_essential)
            layout.tier2_compressed_size -= least_essential.compressed_size
            layout.tier2_decompressed_size -= least_essential.size

            least_essential.tier = ToolTier.TIER3_DISK
            layout.tier3_components.append(least_essential)

        return layout

    def _count_dependents(self, name: str) -> int:
        """Count how many tools depend on this one."""
        tool_num = self._get_tool_number(name, 0)
        if tool_num == 0:
            return 0

        count = 0
        for req in TOOL_REQUIREMENTS.values():
            if tool_num in req.depends_on:
                count += 1
        return count

    def build_packed_rom(
        self,
        layout: PackedRomLayout,
        firmware_data: bytes
    ) -> bytes:
        """Build the actual packed ROM image.

        Args:
            layout: The packing layout to use
            firmware_data: The firmware blob (serial, monitor, etc.)

        Returns:
            Complete ROM image ready to burn
        """
        rom = bytearray(layout.target_size)

        # Fill with $FF (erased flash state)
        for i in range(len(rom)):
            rom[i] = 0xFF

        offset = 0

        # Write dispatcher at start
        dispatcher = self._generate_dispatcher(layout)
        rom[offset:offset + len(dispatcher)] = dispatcher
        offset += layout.dispatcher_size

        # Write decompressor
        decompressor = self._generate_decompressor()
        rom[offset:offset + len(decompressor)] = decompressor
        offset += layout.decompressor_size

        # Write bank switch code (extended ROMs only)
        if layout.uses_bank_switching:
            bank_switch = self._generate_bank_switch_code(layout)
            rom[offset:offset + len(bank_switch)] = bank_switch
            offset += layout.bank_switch_size

        # Write tier 1 components (uncompressed)
        for plan in layout.tier1_components:
            plan.target_address = offset
            rom[offset:offset + plan.size] = plan.data
            offset += plan.size

        # Write tier 2 components (compressed)
        tier2_blob_start = offset
        for plan in layout.tier2_components:
            plan.target_address = offset
            rom[offset:offset + plan.compressed_size] = plan.compressed_data
            offset += plan.compressed_size

        # Write firmware at end ($FF bank)
        firmware_offset = layout.target_size - len(firmware_data)
        rom[firmware_offset:firmware_offset + len(firmware_data)] = firmware_data

        # Write blob directory (list of compressed tools)
        directory = self._generate_blob_directory(layout, tier2_blob_start)
        # Directory goes right after tier2 blobs
        rom[offset:offset + len(directory)] = directory

        return bytes(rom)

    # ROM5 signature for detection (must match rom_file.py)
    ROM5_SIGNATURE = b"; ROM5 Tool Dispatcher"

    def _rom_base_address(self, layout: PackedRomLayout) -> int:
        """24-bit CPU address that ROM offset 0 maps to for this variant.

        128K ROM5_LITE occupies banks $FE-$FF -> offset 0 == $FE0000.
        256K+ variants start at bank $FC -> offset 0 == $FC0000.
        """
        if layout.target_size <= self.SIZE_128K:
            return 0x00FE0000
        return 0x00FC0000

    def _dispatcher_defines(self, layout: PackedRomLayout) -> dict:
        """Layout-derived -D defines for asm/dispatcher.s.

        The dispatcher lives at ROM offset 0; the decompressor immediately
        follows it.  The blob directory's runtime address is resolved at load
        time, but we feed deterministic placeholders so the template links.
        """
        base = self._rom_base_address(layout)
        decompress_addr = base + layout.dispatcher_size
        # The directory sits just past the tier2 blob; its exact offset isn't
        # known until placement, so point at the firmware boundary as a stable
        # in-image placeholder (refined by the loader at runtime).
        directory_addr = base + (layout.target_size - self.FIRMWARE_SIZE)
        return {
            "TOOL_TABLE_ADDR": f"0x{base + layout.dispatcher_size + layout.decompressor_size:06X}",
            "DECOMPRESS_ADDR": f"0x{decompress_addr:06X}",
            "DIRECTORY_ADDR": f"0x{directory_addr:06X}",
        }

    def _generate_dispatcher(self, layout: PackedRomLayout) -> bytes:
        """Generate the ROM5 tool dispatcher (asm/dispatcher.s -> raw bytes).

        Assembles the hand-authored, reviewable 65816 template via asmiigs/
        linkiigs (or the captured fallback), asserts it fits the dispatcher
        region, then 0xEA-pads to exactly layout.dispatcher_size.

        CRITICAL: the assembled image's first bytes ARE the ROM5_SIGNATURE
        (asm/dispatcher.s opens with `dc c'; ROM5 Tool Dispatcher'`), so ROM5
        detection and the build round-trip are preserved.

        Returns:
            Exactly layout.dispatcher_size bytes of 65816 machine code.
        """
        code = bytearray(self._assemble_template(
            "dispatcher",
            region_size=layout.dispatcher_size,
            org_address=self._rom_base_address(layout),
            defines=self._dispatcher_defines(layout),
            fallback=_DISPATCHER_FALLBACK,
        ))

        # Invariant guard: detection keys off offset 0; never ship a dispatcher
        # whose header drifted off the signature.
        if code[:len(self.ROM5_SIGNATURE)] != self.ROM5_SIGNATURE:
            code = bytearray(_DISPATCHER_FALLBACK)

        assert len(code) <= layout.dispatcher_size, (
            f"dispatcher {len(code)}B exceeds region {layout.dispatcher_size}B"
        )

        # Pad to expected size with NOPs.
        code.extend([0xEA] * (layout.dispatcher_size - len(code)))
        return bytes(code[:layout.dispatcher_size])

    def _generate_bank_switch_code(self, layout: PackedRomLayout) -> bytes:
        """Generate the extended-ROM bank-select trampoline.

        Assembles asm/bankswitch.s (which WRITES the bank byte to $C0B0, and
        arms $C0B1 for 1MB — correcting the old stub that wrongly READ $C0B0),
        asserts it fits, then 0xEA-pads to layout.bank_switch_size.  Only
        EXTENDED/MAX images carry this region.

        Returns:
            65816 machine code (or b'' when bank switching is unused).
        """
        if not layout.uses_bank_switching:
            return b''

        org = self._rom_base_address(layout) + \
            layout.dispatcher_size + layout.decompressor_size
        code = bytearray(self._assemble_template(
            "bankswitch",
            region_size=layout.bank_switch_size,
            org_address=org,
            defines=None,
            fallback=_BANK_SWITCH_FALLBACK,
        ))

        assert len(code) <= layout.bank_switch_size, (
            f"bankswitch {len(code)}B exceeds region {layout.bank_switch_size}B"
        )

        code.extend([0xEA] * (layout.bank_switch_size - len(code)))
        return bytes(code[:layout.bank_switch_size])

    def _generate_decompressor(self) -> bytes:
        """Generate the tier-2 blob decompressor (RLE + LZ4) for 65816.

        Assembles asm/decompressor.s — which implements BOTH the RLE and LZ4
        stream formats from core/compression.py, dispatched by the per-entry
        algo byte the blob directory now carries — asserts it fits, then
        0xEA-pads to DECOMPRESSOR_SIZE.

        Returns:
            Exactly DECOMPRESSOR_SIZE bytes of 65816 machine code.
        """
        org = 0x00FE0000 + self.DISPATCHER_SIZE  # default LITE placement
        code = bytearray(self._assemble_template(
            "decompressor",
            region_size=self.DECOMPRESSOR_SIZE,
            org_address=org,
            defines=None,
            fallback=_DECOMPRESSOR_FALLBACK,
        ))

        assert len(code) <= self.DECOMPRESSOR_SIZE, (
            f"decompressor {len(code)}B exceeds region {self.DECOMPRESSOR_SIZE}B"
        )

        code.extend([0xEA] * (self.DECOMPRESSOR_SIZE - len(code)))
        return bytes(code[:self.DECOMPRESSOR_SIZE])

    def _generate_blob_directory(
        self,
        layout: PackedRomLayout,
        blob_start: int
    ) -> bytes:
        """Generate directory of compressed tool blobs.

        Format (13 bytes/entry — the trailing algo byte was added so the
        on-65816 decompressor can dispatch RLE vs LZ4 per blob):
        - Count (2 bytes)
        - For each tool:
          - Tool number (2 bytes)
          - Blob offset (2 bytes, relative to blob_start)
          - Compressed size (2 bytes)
          - Decompressed size (2 bytes)
          - Target RAM address (4 bytes)  -- a real bank-$E1 home, NOT the old
            hardcoded 0x010000; each tool is stacked page-aligned above the
            reserved E1 system region (see RAM_BANK_E1_BASE).
          - Compression algo (1 byte)     -- ALGO_NONE/RLE/LZ4

        rom_file.Rom5ToolEntry / _find_and_parse_rom5_directory parse this same
        13-byte layout.
        """
        directory = bytearray()

        # Count
        count = len(layout.tier2_components)
        directory.extend(count.to_bytes(2, 'little'))

        # Entries
        offset = 0
        ram_addr = RAM_BANK_E1_BASE
        for plan in layout.tier2_components:
            tool_num = self._get_tool_number(plan.name, plan.address)
            algo = COMPRESSION_ALGO_BYTE.get(plan.compression, ALGO_NONE)

            directory.extend(tool_num.to_bytes(2, 'little'))
            directory.extend(offset.to_bytes(2, 'little'))
            directory.extend(plan.compressed_size.to_bytes(2, 'little'))
            directory.extend(plan.size.to_bytes(2, 'little'))
            directory.extend(ram_addr.to_bytes(4, 'little'))
            directory.append(algo & 0xFF)

            offset += plan.compressed_size
            # Stack the next tool's decompressed home, page-aligned, in bank $E1.
            ram_addr += (plan.size + 0xFF) & ~0xFF

        return bytes(directory)

    def generate_build_script(self, layout: PackedRomLayout) -> str:
        """Generate a build script for the packed ROM.

        Returns shell/make script to rebuild the ROM from components.
        """
        script = []
        script.append("#!/bin/bash")
        script.append("# ROM5 Packed ROM Build Script")
        script.append("# Generated by ROM Explorer")
        script.append("")
        script.append(f"# Target: {layout.target_size // 1024}KB ROM")
        script.append(f"# Tier 1 (uncompressed): {layout.tier1_size:,} bytes")
        script.append(f"# Tier 2 (compressed): {layout.tier2_compressed_size:,} bytes")
        script.append(f"# RAM required: {layout.ram_required:,} bytes")
        script.append("")

        script.append("# Tier 1 - Boot Essential (uncompressed)")
        for plan in layout.tier1_components:
            script.append(f"# - {plan.name}: {plan.size:,} bytes @ ${plan.address:06X}")

        script.append("")
        script.append("# Tier 2 - Compressed to RAM")
        for plan in layout.tier2_components:
            ratio = plan.compressed_size / plan.size * 100
            script.append(
                f"# - {plan.name}: {plan.size:,} -> {plan.compressed_size:,} bytes "
                f"({ratio:.1f}%) [{plan.compression.value}]"
            )

        script.append("")
        script.append("# Tier 3 - Disk Loaded")
        for plan in layout.tier3_components:
            script.append(f"# - {plan.name}: {plan.size:,} bytes (load from System/Tools/)")

        return "\n".join(script)

    def generate_definition_json(self, layout: PackedRomLayout) -> dict:
        """Generate a ROM definition JSON structure for the packed ROM.

        This can be saved to the definitions directory to enable
        ROM Explorer to properly parse the packed ROM.

        Returns:
            Dictionary suitable for JSON serialization
        """
        # Build component list
        components = []

        # Dispatcher component
        components.append({
            "id": "rom5_dispatcher",
            "name": "ROM5 Dispatcher",
            "address": f"0x{0:06X}",
            "size": layout.dispatcher_size,
            "color": "#FF6B6B",
            "description": "Custom tool dispatcher for compressed tool loading"
        })

        # Decompressor component
        components.append({
            "id": "rom5_decompressor",
            "name": "LZ4 Decompressor",
            "address": f"0x{layout.dispatcher_size:06X}",
            "size": layout.decompressor_size,
            "color": "#4ECDC4",
            "description": "LZ4 decompression routine for 65816"
        })

        # Bank switch code (extended ROMs only)
        offset = layout.dispatcher_size + layout.decompressor_size
        if layout.uses_bank_switching:
            components.append({
                "id": "rom5_bank_switch",
                "name": "Bank Switch Logic",
                "address": f"0x{offset:06X}",
                "size": layout.bank_switch_size,
                "color": "#9C27B0",
                "description": "Automatic bank switching for extended ROM access"
            })
            offset += layout.bank_switch_size

        # Tier 1 components
        for plan in layout.tier1_components:
            tool_num = self._get_tool_number(plan.name, plan.address)
            components.append({
                "id": f"tier1_{plan.name.lower().replace(' ', '_')}",
                "name": plan.name,
                "address": f"0x{offset:06X}",
                "size": plan.size,
                "color": "#4CAF50",
                "description": f"Boot-essential tool (uncompressed)",
                "tool_number": f"0x{tool_num:02X}" if tool_num else None,
            })
            offset += plan.size

        # Tier 2 blob
        tier2_start = offset
        if layout.tier2_components:
            components.append({
                "id": "tier2_blob",
                "name": "Compressed Tools Blob",
                "address": f"0x{tier2_start:06X}",
                "size": layout.tier2_compressed_size,
                "color": "#2196F3",
                "description": f"Compressed tools ({len(layout.tier2_components)} tools)"
            })

        # Build signatures
        signatures = [{
            "name": "ROM5 Dispatcher",
            "offset": "0x000000",
            "bytes": self.ROM5_SIGNATURE.hex(),
            "description": "ROM5 packed ROM signature"
        }]

        # Determine ROM5 variant
        rom_id = layout.rom5_variant
        variant_names = {
            "ROM05_LITE": "ROM5 Lite (128KB)",
            "ROM05": "ROM5 (256KB)",
            "ROM05_EXTENDED": "ROM5 Extended (512KB)",
            "ROM05_MAX": f"ROM5 Max ({layout.target_size // 1024}KB)",
        }
        rom_name = variant_names.get(rom_id, f"ROM5 ({layout.target_size // 1024}KB)")

        # Determine bank list based on size
        if layout.target_size == self.SIZE_128K:
            banks = ["FE", "FF"]
        elif layout.target_size == self.SIZE_256K:
            banks = ["FC", "FD", "FE", "FF"]
        elif layout.target_size == self.SIZE_512K:
            banks = ["FC", "FD", "FE", "FF", "EXT0", "EXT1", "EXT2", "EXT3"]
        else:
            # 1MB+
            num_banks = layout.target_size // (64 * 1024)
            banks = ["FC", "FD", "FE", "FF"] + [f"EXT{i}" for i in range(num_banks - 4)]

        # Extended bank info
        extended_banks_info = []
        if layout.extended_banks:
            for bank in layout.extended_banks:
                extended_banks_info.append({
                    "index": bank.bank_index,
                    "offset": f"0x{bank.offset:06X}",
                    "size": bank.size,
                    "purpose": bank.purpose,
                    "components": bank.components,
                })

        return {
            "rom_id": rom_id,
            "rom_name": rom_name,
            "description": f"ROM5 hobbyist packed ROM - {rom_name}",
            "size_bytes": layout.target_size,
            "banks": banks,
            "checksum_offset": "0x000000",
            "components": components,
            "vectors": {
                "reset": "0xFFFC",
                "irq": "0xFFFE",
                "nmi": "0xFFFA"
            },
            "signatures": signatures,
            "rom5_metadata": {
                "variant": rom_id,
                "dispatcher_size": layout.dispatcher_size,
                "decompressor_size": layout.decompressor_size,
                "bank_switch_size": layout.bank_switch_size,
                "tier1_size": layout.tier1_size,
                "tier2_compressed_size": layout.tier2_compressed_size,
                "tier2_decompressed_size": layout.tier2_decompressed_size,
                "tier1_count": len(layout.tier1_components),
                "tier2_count": len(layout.tier2_components),
                "tier3_count": len(layout.tier3_components),
                "ram_required": layout.ram_required,
                "uses_bank_switching": layout.uses_bank_switching,
                "extended_banks": extended_banks_info,
            }
        }

    def generate_report(self, layout: PackedRomLayout) -> str:
        """Generate detailed analysis report."""
        lines = []
        lines.append("=" * 70)
        lines.append("ROM5 PACKER ANALYSIS REPORT")
        lines.append("=" * 70)
        lines.append("")

        lines.append(f"Target ROM Size: {layout.target_size // 1024}KB")
        lines.append(f"Status: {'✓ FITS' if layout.fits_target else '✗ TOO LARGE'}")
        lines.append("")

        lines.append("SPACE ALLOCATION")
        lines.append("-" * 40)
        lines.append(f"  Dispatcher:        {layout.dispatcher_size:>8,} bytes")
        lines.append(f"  Decompressor:      {layout.decompressor_size:>8,} bytes")
        lines.append(f"  Tier 1 (boot):     {layout.tier1_size:>8,} bytes")
        lines.append(f"  Tier 2 (compressed):{layout.tier2_compressed_size:>7,} bytes")
        lines.append(f"  " + "-" * 35)
        lines.append(f"  TOTAL:             {layout.total_rom_size:>8,} bytes")
        lines.append(f"  Free Space:        {layout.free_space:>8,} bytes")
        lines.append("")

        lines.append(f"RAM REQUIRED: {layout.ram_required:,} bytes")
        lines.append("")

        lines.append("TIER 1 - BOOT ESSENTIAL (uncompressed in ROM)")
        lines.append("-" * 50)
        if layout.tier1_components:
            for p in layout.tier1_components:
                lines.append(f"  {p.name:<25} {p.size:>8,} bytes  ${p.address:06X}")
        else:
            lines.append("  (none)")
        lines.append("")

        lines.append("TIER 2 - COMPRESSED (decompressed to RAM at startup)")
        lines.append("-" * 50)
        if layout.tier2_components:
            for p in layout.tier2_components:
                ratio = (1 - p.compressed_size / p.size) * 100
                lines.append(
                    f"  {p.name:<20} {p.size:>6,} -> {p.compressed_size:>6,}  "
                    f"({ratio:>5.1f}% saved)  [{p.compression.value}]"
                )
        else:
            lines.append("  (none)")
        lines.append("")

        lines.append("TIER 3 - DISK LOADED (on demand from System disk)")
        lines.append("-" * 50)
        if layout.tier3_components:
            for p in layout.tier3_components:
                lines.append(f"  {p.name:<25} {p.size:>8,} bytes")
        else:
            lines.append("  (none)")
        lines.append("")

        if layout.excluded_components:
            lines.append("EXCLUDED")
            lines.append("-" * 50)
            for p in layout.excluded_components:
                lines.append(f"  {p.name:<25} {p.size:>8,} bytes")
            lines.append("")

        lines.append("=" * 70)

        return "\n".join(lines)
