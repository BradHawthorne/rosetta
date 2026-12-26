"""ROM file handling for Apple IIGS ROM images."""

from dataclasses import dataclass, field
from enum import Enum, auto
from pathlib import Path
from typing import Optional
import hashlib

from .component import Component, ComponentId, KNOWN_COMPONENTS, get_component_at_offset
from .logging_config import get_logger

logger = get_logger(__name__)


class RomType(Enum):
    """ROM version identifier."""
    ROM01 = auto()      # Original 128KB ROM
    ROM03 = auto()      # 256KB ROM (1989)
    ROM04 = auto()      # Mark Twain 256KB ROM (1993 source build - JML at serial entry)
    ROM04_PROTO = auto()  # Mark Twain prototype (1991 - JMP at serial entry)
    ROM05 = auto()      # ROM5 hobbyist packed ROM (256KB)
    ROM05_LITE = auto()     # ROM5 Lite - packed into 128KB for ROM00/01 boards
    ROM05_EXTENDED = auto() # ROM5 Extended - 512KB with bank switching
    ROM05_MAX = auto()      # ROM5 Max - 1MB with bank switching
    CUSTOM = auto()     # Unknown/custom ROM
    INVALID = auto()    # Invalid or corrupt


class BankId(Enum):
    """ROM bank identifiers."""
    FC = 0xFC
    FD = 0xFD
    FE = 0xFE
    FF = 0xFF


# Standard ROM sizes
ROM_128K = 128 * 1024
ROM_256K = 256 * 1024
ROM_512K = 512 * 1024
ROM_1M = 1024 * 1024
BANK_SIZE = 64 * 1024

# Bank layout for 256KB ROM (verified against ROM3/ROM4)
BANK_OFFSETS_256K = {
    BankId.FC: 0x00000,  # Toolbox dispatch
    BankId.FD: 0x10000,  # Toolbox code
    BankId.FE: 0x20000,  # Toolbox entry
    BankId.FF: 0x30000,  # Firmware
}

# Bank layout for 128KB ROM
BANK_OFFSETS_128K = {
    BankId.FE: 0x00000,
    BankId.FF: 0x10000,
}

# Bank layout for 512KB ROM (extended - 8 logical banks)
# First 256KB is standard FC-FF, next 256KB is extended banks
BANK_OFFSETS_512K = {
    BankId.FC: 0x00000,  # Standard bank FC
    BankId.FD: 0x10000,  # Standard bank FD
    BankId.FE: 0x20000,  # Standard bank FE
    BankId.FF: 0x30000,  # Standard bank FF (firmware)
    # Extended banks at 0x40000-0x7FFFF accessible via bank switching
}

# Bank layout for 1MB ROM (max - 16 logical banks)
BANK_OFFSETS_1M = {
    BankId.FC: 0x00000,
    BankId.FD: 0x10000,
    BankId.FE: 0x20000,
    BankId.FF: 0x30000,
    # Extended banks at 0x40000-0xFFFFF accessible via bank switching
}

# Known ROM checksums (first 16 chars of MD5)
KNOWN_ROMS = {
    # Production ROMs (128KB)
    "e02c5c9ec72241ab": ("ROM 00", RomType.ROM01),
    "56fa9ed32b6d38e6": ("ROM 01 (chip dump)", RomType.ROM01),  # Banks flipped
    "20a0334c447cb069": ("ROM 01", RomType.ROM01),  # PVT92/GSROM01 standard order

    # Production ROMs (256KB)
    "0b1fb6455a7c0932": ("ROM 3 Tenspeed", RomType.ROM03),
    "9cb9224e2b5d5e95": ("ROM 4 Mark Twain", RomType.ROM04),
    "ba89edf2729a28a1": ("ROM 03", RomType.ROM03),  # GSROM03 combined

    # ROM 03 Chip Dumps (128KB each)
    "b9f94f5d1be27daf": ("ROM 3 FC-FD (341-0728/0737)", RomType.ROM03),
    "e8e632aa592a61ef": ("ROM 3 FE-FF (341-0748)", RomType.ROM03),
    "277b3ea0f12cf550": ("ROM 3 FE-FF (341-0749) INCOMPLETE", RomType.ROM03),

    # Development/Prototype ROMs
    "86d83a5f48418ceb": ("Alpha ROM 2.0 (1986-03-10)", RomType.ROM01),
    "dc18cbaa14009932": ("BT ROM (1986-06-26)", RomType.ROM01),
}

# ROM5 packed ROM signature (appears at start of dispatcher)
ROM5_SIGNATURE = b"; ROM5 Tool Dispatcher"
ROM5_SIGNATURE_OFFSET = 0


@dataclass
class Rom5ToolEntry:
    """Entry in a ROM5 compressed tool directory.

    13-byte on-ROM layout: tool#(2) blob_off(2) comp(2) decomp(2)
    ram_addr(4) algo(1).  `compression_algo` (0=none, 1=RLE, 2=LZ4) was added
    so the on-65816 decompressor can pick the right unpacker per blob; it
    defaults to 0 for backward-compatible construction.
    """
    tool_number: int
    blob_offset: int      # Offset of compressed data relative to blob start
    compressed_size: int
    decompressed_size: int
    target_ram_address: int
    compression_algo: int = 0   # 0=NONE, 1=RLE, 2=LZ4

    @property
    def compression_ratio(self) -> float:
        """Compression ratio (compressed/decompressed)."""
        if self.decompressed_size == 0:
            return 1.0
        return self.compressed_size / self.decompressed_size


@dataclass
class Rom5Metadata:
    """Metadata for a ROM5 packed ROM."""
    dispatcher_size: int = 2048
    decompressor_size: int = 512
    tier1_start: int = 0
    tier1_size: int = 0
    tier2_blob_start: int = 0
    tier2_blob_size: int = 0
    directory_offset: int = 0
    firmware_offset: int = 0
    tool_entries: list[Rom5ToolEntry] = field(default_factory=list)


@dataclass
class Bank:
    """A 64KB ROM bank."""
    bank_id: BankId
    data: bytes
    offset: int  # Offset in ROM file

    def __post_init__(self):
        if len(self.data) != BANK_SIZE:
            raise ValueError(f"Bank must be {BANK_SIZE} bytes, got {len(self.data)}")

    @property
    def address(self) -> int:
        """Return the base address of this bank."""
        return self.bank_id.value << 16

    def read8(self, offset: int) -> int:
        """Read a byte at offset."""
        if not 0 <= offset < BANK_SIZE:
            raise IndexError(f"Offset {offset} out of range")
        return self.data[offset]

    def read16(self, offset: int) -> int:
        """Read a 16-bit word (little-endian) at offset."""
        if not 0 <= offset < BANK_SIZE - 1:
            raise IndexError(f"Offset {offset} out of range for 16-bit read")
        return self.data[offset] | (self.data[offset + 1] << 8)

    def read24(self, offset: int) -> int:
        """Read a 24-bit address (little-endian) at offset."""
        if not 0 <= offset < BANK_SIZE - 2:
            raise IndexError(f"Offset {offset} out of range for 24-bit read")
        return self.data[offset] | (self.data[offset + 1] << 8) | (self.data[offset + 2] << 16)

    def checksum(self) -> str:
        """Return MD5 checksum (first 12 chars) of this bank."""
        return hashlib.md5(self.data).hexdigest()[:12]


@dataclass
class CpuVectors:
    """6502/65816 CPU interrupt vectors."""
    # Native mode vectors ($FFE0-$FFEF)
    native_cop: int = 0
    native_brk: int = 0
    native_abort: int = 0
    native_nmi: int = 0
    native_irq: int = 0
    # Emulation mode vectors ($FFF0-$FFFF)
    emu_cop: int = 0
    emu_abort: int = 0
    emu_nmi: int = 0
    emu_reset: int = 0
    emu_irq: int = 0


@dataclass
class BankOrderInfo:
    """Information about bank ordering in a ROM dump."""
    is_valid: bool = True
    is_flipped: bool = False
    expected_order: list[str] = field(default_factory=list)
    actual_order: list[str] = field(default_factory=list)
    reset_vector: int = 0
    reset_vector_offset: int = 0
    issues: list[str] = field(default_factory=list)
    # Bank fingerprints - MD5 checksums of each 64KB bank
    bank_checksums: dict[str, str] = field(default_factory=dict)  # position -> MD5
    detected_banks: dict[str, str] = field(default_factory=dict)  # position -> identified bank name


# Known bank fingerprints for identification
# Format: MD5 checksum (first 16 chars) -> (ROM version, bank ID, description)
# Auto-generated from comprehensive ROM catalog - see resources/rom_definitions/bank_catalog.json
KNOWN_BANK_FINGERPRINTS = {
    # Bank $FC - Toolbox Dispatch (shared across all 256KB ROMs)
    "dbe41a805acef4f4": ("ROM03/ROM03_CHIP/ROM03_TENSPEED/ROM04", "$FC", "Bank $FC from ROM03/ROM03_CHIP/ROM03_TENSPEED/ROM04"),

    # Bank $FD - Toolbox Code (shared across all 256KB ROMs)
    "528356bdc123a63b": ("ROM03/ROM03_CHIP/ROM03_TENSPEED/ROM04", "$FD", "Bank $FD from ROM03/ROM03_CHIP/ROM03_TENSPEED/ROM04"),

    # Bank $FE - Toolbox Entry (5 unique variants)
    "56269dfed01739d4": ("ALPHA", "$FE", "Bank $FE from ALPHA"),
    "43ebac058a1cdb68": ("BT/ROM01", "$FE", "Bank $FE from BT/ROM01"),
    "bf5adc093be8562f": ("ROM03/ROM03_CHIP/ROM04", "$FE", "Bank $FE from ROM03/ROM03_CHIP/ROM04"),
    "41dfb3c90aa747e3": ("ROM03_TENSPEED", "$FE", "Bank $FE from ROM03_TENSPEED"),

    # Bank $FE - Toolbox Entry (additional variant found in ROM 01/PVT92)
    "8df632b31362c926": ("ROM01/PVT92", "$FE", "Bank $FE from ROM01/PVT92 (no reset vector)"),

    # Bank $FF - Firmware (7 unique variants with varying similarity)
    "22af41422ef9165c": ("ALPHA", "$FF", "Bank $FF from ALPHA"),
    "fe428384ffdd3812": ("BT", "$FF", "Bank $FF from BT"),
    "d7e1242fc086e6ed": ("ROM01/PVT92", "$FF", "Bank $FF from ROM01/PVT92 (reset $FA62)"),
    "6c475f3b12f95bae": ("ROM01", "$FF", "Bank $FF from ROM01"),
    "e39b6fb81cc9efab": ("ROM03/ROM03_CHIP", "$FF", "Bank $FF from ROM03/ROM03_CHIP"),
    "0e5f2c076a37b310": ("ROM03_TENSPEED", "$FF", "Bank $FF from ROM03_TENSPEED"),
    "c75b0c6934d78b31": ("ROM04", "$FF", "Bank $FF from ROM04"),

    # All-zeros bank (incomplete dump indicator)
    "fcd6bcb56c1689fc": ("INCOMPLETE", "ZEROS", "Bank is all zeros (incomplete dump)"),

    # All-0xFF bank (erased EPROM indicator)
    "ecb99e6ffea7be1e": ("INCOMPLETE", "ERASED", "Bank is all 0xFF (erased EPROM)"),
}

# Where to report new ROM versions: a GitHub issue carrying the fingerprint/hash
# metadata only. Never attach or send copyrighted ROM images.
ROM_CONTRIBUTION_ISSUES = "https://github.com/BradHawthorne/rosetta/issues"


@dataclass
class RomFile:
    """Apple IIGS ROM image file."""
    path: Optional[Path] = None
    data: bytearray = field(default_factory=bytearray)
    rom_type: RomType = RomType.INVALID
    rom_name: str = ""
    banks: dict[BankId, Bank] = field(default_factory=dict)
    components: list[Component] = field(default_factory=list)
    modified: bool = False
    rom5_metadata: Optional[Rom5Metadata] = None  # ROM5 packed ROM info
    bank_order_info: Optional[BankOrderInfo] = None  # Bank ordering analysis

    @classmethod
    def load(cls, path: Path | str) -> "RomFile":
        """Load a ROM file from disk."""
        path = Path(path)
        logger.info("Loading ROM file: %s", path)

        if not path.exists():
            logger.error("ROM file not found: %s", path)
            raise FileNotFoundError(f"ROM file not found: {path}")

        data = bytearray(path.read_bytes())
        logger.debug("Read %d bytes from file", len(data))

        rom = cls(path=path, data=data)
        rom._detect_type()
        logger.info("Detected ROM type: %s (%s)", rom.rom_type.name, rom.rom_name)

        rom._detect_bank_order()  # Check bank ordering before parsing
        rom._parse_banks()
        logger.debug("Parsed %d banks", len(rom.banks))

        rom._detect_components()
        logger.debug("Detected %d components", len(rom.components))

        # Parse ROM5 metadata for every packed variant (ROM05, ROM05_LITE,
        # ROM05_EXTENDED, ROM05_MAX). Previously only ROM05/ROM05_LITE were
        # covered, so the 512KB/>=1MB images were detected as packed but left
        # rom5_metadata=None.
        if rom.is_rom5_packed():
            rom._parse_rom5_metadata()
            logger.debug("Parsed ROM5 metadata")

        logger.info("ROM loaded successfully: %s", rom.rom_name)
        return rom

    @classmethod
    def from_banks(cls, banks: dict["BankId", bytes],
                   rom_size: Optional[int] = None) -> "RomFile":
        """Build an in-memory RomFile from raw 64KB bank images.

        The plain-ROM firmware build (core/firmware_build.py) produces flat 64KB
        bank images (bank $FF, optionally $FE/$FC/$FD) and needs a RomFile to
        place them into, validate vectors, and split for deploy -- without a
        round-trip through disk.  This assembles a contiguous image at the
        standard bank offsets, then runs the normal load-time analysis
        (_detect_type / _detect_bank_order / _parse_banks / _detect_components)
        so the returned object behaves exactly like one produced by ``load``.

        Args:
            banks: mapping of BankId -> exactly-64KB bytes.  Banks absent from
                the mapping are filled with $FF (erased EPROM).
            rom_size: total image size in bytes (ROM_128K or ROM_256K).  When
                None it is inferred: any of FC/FD present -> 256K, else 128K.

        Returns:
            A fully-parsed RomFile (path=None, modified=False).

        Raises:
            ValueError: a supplied bank is not exactly BANK_SIZE bytes, or a
                bank does not fit within the chosen size's layout.
        """
        for bank_id, payload in banks.items():
            if len(payload) != BANK_SIZE:
                raise ValueError(
                    f"bank ${bank_id.value:02X} must be {BANK_SIZE} bytes, "
                    f"got {len(payload)}")

        if rom_size is None:
            rom_size = ROM_256K if (BankId.FC in banks or BankId.FD in banks) else ROM_128K

        if rom_size == ROM_256K:
            offsets = BANK_OFFSETS_256K
        elif rom_size == ROM_128K:
            offsets = BANK_OFFSETS_128K
        else:
            raise ValueError(f"unsupported rom_size {rom_size:#x}")

        data = bytearray(b"\xFF" * rom_size)
        for bank_id, payload in banks.items():
            if bank_id not in offsets:
                raise ValueError(
                    f"bank ${bank_id.value:02X} has no slot in a "
                    f"{rom_size // 1024}KB ROM layout")
            off = offsets[bank_id]
            data[off:off + BANK_SIZE] = payload

        rom = cls(path=None, data=data)
        rom._detect_type()
        rom._detect_bank_order()
        rom._parse_banks()
        rom._detect_components()
        rom.modified = False
        logger.debug("Built RomFile from %d bank(s): %s (%dKB)",
                     len(banks), rom.rom_type.name, rom.size_kb)
        return rom

    def save(self, path: Optional[Path | str] = None) -> None:
        """Save ROM file to disk."""
        save_path = Path(path) if path else self.path
        if not save_path:
            logger.error("No path specified for save")
            raise ValueError("No path specified for save")

        logger.info("Saving ROM to: %s", save_path)

        # Rebuild data from banks if modified
        if self.modified:
            logger.debug("Rebuilding data from banks")
            self._rebuild_data()

        save_path.write_bytes(self.data)
        self.path = save_path
        self.modified = False
        logger.info("ROM saved successfully (%d bytes)", len(self.data))

    @property
    def size(self) -> int:
        """Return ROM size in bytes."""
        return len(self.data)

    @property
    def size_kb(self) -> int:
        """Return ROM size in kilobytes."""
        return len(self.data) // 1024

    @property
    def checksum(self) -> str:
        """Return MD5 checksum (first 16 chars) of entire ROM."""
        return hashlib.md5(self.data).hexdigest()[:16]

    def _detect_type(self) -> None:
        """Detect ROM type based on size and content."""
        size = len(self.data)
        md5_prefix = self.checksum

        # Check against known ROMs
        if md5_prefix in KNOWN_ROMS:
            self.rom_name, self.rom_type = KNOWN_ROMS[md5_prefix]
            return

        # Check for ROM5 packed ROM signature
        if self._is_rom5_packed():
            if size == ROM_128K:
                self.rom_type = RomType.ROM05_LITE
                self.rom_name = "ROM5 Lite (128KB)"
            elif size == ROM_256K:
                self.rom_type = RomType.ROM05
                self.rom_name = "ROM5 (256KB)"
            elif size == ROM_512K:
                self.rom_type = RomType.ROM05_EXTENDED
                self.rom_name = "ROM5 Extended (512KB)"
            elif size >= ROM_1M:
                self.rom_type = RomType.ROM05_MAX
                self.rom_name = f"ROM5 Max ({size // 1024}KB)"
            else:
                self.rom_type = RomType.ROM05
                self.rom_name = f"ROM5 ({size // 1024}KB)"
            return

        # Detect by size
        if size == ROM_256K:
            # Check for Mark Twain vs ROM03 by looking at bank FF
            bank_ff_checksum = hashlib.md5(self.data[0x30000:0x40000]).hexdigest()[:12]
            if bank_ff_checksum == "c75b0c6934d7":
                # ROM04 detected - now distinguish prototype from source build
                # by checking serial entry instruction at offset 0x30000:
                # Prototype 12 (1991): JMP = $4C
                # Source build (1993): JML = $5C
                serial_entry_opcode = self.data[0x30000]
                if serial_entry_opcode == 0x4C:  # JMP
                    self.rom_type = RomType.ROM04_PROTO
                    self.rom_name = "ROM 4 Prototype 12 (1991)"
                else:  # JML ($5C) or other
                    self.rom_type = RomType.ROM04
                    self.rom_name = "ROM 4 Mark Twain (1993 Source)"
            elif bank_ff_checksum == "e39b6fb81cc9":
                self.rom_type = RomType.ROM03
                self.rom_name = "ROM 3"
            else:
                self.rom_type = RomType.CUSTOM
                self.rom_name = f"Custom 256KB ROM"
        elif size == ROM_128K:
            self.rom_type = RomType.ROM01
            self.rom_name = "ROM 01 (128KB)"
        else:
            self.rom_type = RomType.CUSTOM
            self.rom_name = f"Custom ({size // 1024}KB)"

    def _is_rom5_packed(self) -> bool:
        """Check if ROM has ROM5 packed format signature."""
        if len(self.data) < len(ROM5_SIGNATURE):
            return False
        return self.data[ROM5_SIGNATURE_OFFSET:ROM5_SIGNATURE_OFFSET + len(ROM5_SIGNATURE)] == ROM5_SIGNATURE

    def _parse_banks(self) -> None:
        """Parse ROM data into banks."""
        self.banks.clear()

        if len(self.data) == ROM_256K:
            offsets = BANK_OFFSETS_256K
        elif len(self.data) == ROM_128K:
            offsets = BANK_OFFSETS_128K
        else:
            # Try 256K layout for non-standard sizes
            offsets = BANK_OFFSETS_256K

        for bank_id, offset in offsets.items():
            if offset + BANK_SIZE <= len(self.data):
                bank_data = bytes(self.data[offset:offset + BANK_SIZE])
                self.banks[bank_id] = Bank(bank_id=bank_id, data=bank_data, offset=offset)

    def _detect_components(self) -> None:
        """Detect components in Bank $FF.

        The component catalog holds fixed offsets for every known
        ROM 03/ROM 04 firmware piece.  For each catalog entry with a
        signature we actually verify the bytes at that offset; for
        entries without a signature we report the nominal position
        from the catalog.  Either way a `Component` is appended, but
        its `signature_matched` field distinguishes "confirmed bytes
        at this offset" from "nominally expected here per the
        catalog" — the pre-fix code computed the comparison and then
        discarded the result, so both cases were indistinguishable
        and callers got false-positive component reports on any
        non-Apple-IIgs ROM.
        """
        from dataclasses import replace

        self.components.clear()

        if BankId.FF not in self.banks:
            return

        bank_ff = self.banks[BankId.FF]

        for comp_def in KNOWN_COMPONENTS:
            matched = False
            if comp_def.signature:
                actual = bank_ff.data[comp_def.offset:comp_def.offset + len(comp_def.signature)]
                matched = actual == comp_def.signature
            else:
                # No signature to check — treat the catalog entry as
                # unverified.  signature_matched=False signals "we
                # have no byte-level confirmation at this offset".
                matched = False
            # Produce a per-instance copy so we don't mutate the
            # shared catalog's own flags on subsequent loads.
            self.components.append(replace(comp_def, signature_matched=matched))

    def _rebuild_data(self) -> None:
        """Rebuild ROM data from banks."""
        for bank in self.banks.values():
            offset = bank.offset
            self.data[offset:offset + BANK_SIZE] = bank.data

    def get_bank(self, bank_id: BankId) -> Optional[Bank]:
        """Get a bank by ID."""
        return self.banks.get(bank_id)

    def get_byte(self, address: int) -> int:
        """Read a byte at absolute address."""
        bank_id = BankId(address >> 16)
        offset = address & 0xFFFF
        bank = self.banks.get(bank_id)
        if bank:
            return bank.read8(offset)
        raise IndexError(f"Address ${address:06X} not in loaded banks")

    def get_bytes(self, address: int, length: int) -> bytes:
        """Read bytes starting at absolute address."""
        result = bytearray()
        for i in range(length):
            result.append(self.get_byte(address + i))
        return bytes(result)

    def set_byte(self, address: int, value: int) -> None:
        """Write a byte at absolute address."""
        bank_num = address >> 16
        offset = address & 0xFFFF
        bank_id = BankId(bank_num)

        if bank_id in self.banks:
            bank = self.banks[bank_id]
            # Banks store bytes, need to make data mutable
            bank_data = bytearray(bank.data)
            bank_data[offset] = value & 0xFF
            self.banks[bank_id] = Bank(bank_id=bank_id, data=bytes(bank_data), offset=bank.offset)
            self.modified = True
        else:
            raise IndexError(f"Address ${address:06X} not in loaded banks")

    def get_vectors(self) -> CpuVectors:
        """Read CPU interrupt vectors from Bank $FF."""
        if BankId.FF not in self.banks:
            return CpuVectors()

        bank_ff = self.banks[BankId.FF]
        # Vectors are at the top of Bank $FF (offsets $FFE0-$FFFF within the 64KB bank)
        return CpuVectors(
            # Native mode vectors ($FFFFE4-$FFFFEF -> offsets $FFE4-$FFEF)
            native_cop=bank_ff.read16(0xFFE4),
            native_brk=bank_ff.read16(0xFFE6),
            native_abort=bank_ff.read16(0xFFE8),
            native_nmi=bank_ff.read16(0xFFEA),
            native_irq=bank_ff.read16(0xFFEE),
            # Emulation mode vectors ($FFFFF4-$FFFFFF -> offsets $FFF4-$FFFF)
            emu_cop=bank_ff.read16(0xFFF4),
            emu_abort=bank_ff.read16(0xFFF8),
            emu_nmi=bank_ff.read16(0xFFFA),
            emu_reset=bank_ff.read16(0xFFFC),
            emu_irq=bank_ff.read16(0xFFFE),
        )

    def extract_component(self, comp_id: ComponentId) -> Optional[bytes]:
        """Extract a component's data from Bank $FF."""
        if BankId.FF not in self.banks:
            return None

        for comp in self.components:
            if comp.id == comp_id:
                bank_ff = self.banks[BankId.FF]
                return bank_ff.data[comp.offset:comp.offset + comp.size]
        return None

    def get_component_at(self, address: int) -> Optional[Component]:
        """Get the component containing an address."""
        if 0xFF0000 <= address <= 0xFFFFFF:
            offset = address - 0xFF0000
            return get_component_at_offset(offset)
        return None

    def __repr__(self) -> str:
        return f"RomFile({self.path}, {self.rom_name}, {self.size_kb}KB)"

    def _parse_rom5_metadata(self) -> None:
        """Parse ROM5 packed ROM metadata and tool directory."""
        self.rom5_metadata = Rom5Metadata()

        # ROM5 layout:
        # [0x0000] Dispatcher (2048 bytes default)
        # [0x0800] Decompressor (512 bytes default)
        # [0x0A00] Tier 1 components (uncompressed)
        # [...] Tier 2 blob (compressed tools)
        # [...] Tool directory
        # [end-firmware] Firmware (32KB at end)

        dispatcher_size = 2048
        decompressor_size = 512

        self.rom5_metadata.dispatcher_size = dispatcher_size
        self.rom5_metadata.decompressor_size = decompressor_size
        self.rom5_metadata.tier1_start = dispatcher_size + decompressor_size

        # Firmware is at the end (typically 32KB)
        firmware_size = 32 * 1024
        if len(self.data) >= firmware_size:
            self.rom5_metadata.firmware_offset = len(self.data) - firmware_size

        # DIAGNOSTIC / KNOWN GAP: this parser assumes a single flat image with
        # the firmware region at the very end. The >256KB ROM5 Extended (512KB)
        # and ROM5 Max (>=1MB) formats use bank switching, so their firmware and
        # tool-directory layout differ from the flat model below. Metadata is
        # still populated best-effort, but callers must treat directory/firmware
        # offsets for these variants as approximate until the bank-switch layout
        # is implemented. Warn loudly so the gap is not silent.
        if self.rom_type in (RomType.ROM05_EXTENDED, RomType.ROM05_MAX):
            logger.warning(
                "ROM5 %s (%d KB) uses a bank-switched layout that the flat "
                "metadata parser does not fully model; firmware/tool-directory "
                "offsets are best-effort approximations.",
                self.rom_type.name, len(self.data) // 1024)

        # Try to find and parse the tool directory
        # Directory format (13 bytes/entry; the trailing algo byte selects the
        # decompressor — RLE vs LZ4 — per blob):
        # - Count (2 bytes)
        # - For each tool: tool_num(2), offset(2), compressed(2),
        #   decompressed(2), ram_addr(4), algo(1) = 13 bytes
        self._find_and_parse_rom5_directory()

    def _find_and_parse_rom5_directory(self) -> None:
        """Find and parse the ROM5 tool directory."""
        if self.rom5_metadata is None:
            return

        # The directory is typically after the tier2 blob and before firmware
        # Search backwards from firmware for a valid directory

        firmware_offset = self.rom5_metadata.firmware_offset
        if firmware_offset < 100:
            return

        # Scan for directory - look for a reasonable tool count (1-64).
        # rom_packer.build_packed_rom writes the directory immediately after the
        # tier-2 blob (i.e. just past tier1_start + the compressed blobs), which
        # for a small ROM lands FAR below the firmware boundary -- so the search
        # floor is tier1_start, not a fixed 4KB window under firmware (the old
        # bound never reached the directory for small images).  Bounded by
        # tier1_start so we never scan into the dispatcher/decompressor code.
        floor = max(2048, self.rom5_metadata.tier1_start)
        for offset in range(firmware_offset - 2, floor, -1):
            count = self.data[offset] | (self.data[offset + 1] << 8)

            # Valid count range
            if not (1 <= count <= 64):
                continue

            # Check if we have enough space for the directory
            dir_size = 2 + (count * 13)  # 2 byte header + 13 bytes per entry
            if offset + dir_size > firmware_offset:
                continue

            # Try to parse entries
            entries = []
            valid = True
            pos = offset + 2

            for _ in range(count):
                if pos + 13 > len(self.data):
                    valid = False
                    break

                tool_num = self.data[pos] | (self.data[pos + 1] << 8)
                blob_offset = self.data[pos + 2] | (self.data[pos + 3] << 8)
                compressed = self.data[pos + 4] | (self.data[pos + 5] << 8)
                decompressed = self.data[pos + 6] | (self.data[pos + 7] << 8)
                ram_addr = (
                    self.data[pos + 8] |
                    (self.data[pos + 9] << 8) |
                    (self.data[pos + 10] << 16) |
                    (self.data[pos + 11] << 24)
                )
                algo = self.data[pos + 12]

                # Sanity checks
                if tool_num > 0x40 or compressed > 65535 or decompressed > 65535:
                    valid = False
                    break
                if algo > 2:
                    valid = False
                    break

                entries.append(Rom5ToolEntry(
                    tool_number=tool_num,
                    blob_offset=blob_offset,
                    compressed_size=compressed,
                    decompressed_size=decompressed,
                    target_ram_address=ram_addr,
                    compression_algo=algo,
                ))
                pos += 13

            if valid and entries:
                self.rom5_metadata.directory_offset = offset
                self.rom5_metadata.tool_entries = entries

                # Calculate tier2 blob location based on directory
                # Blob ends where directory starts
                tier1_end = self.rom5_metadata.tier1_start
                if entries:
                    # Find where tier1 ends by looking at first compressed tool offset
                    first_offset = min(e.blob_offset for e in entries)
                    # Blob starts after tier1
                    self.rom5_metadata.tier2_blob_start = tier1_end
                    self.rom5_metadata.tier2_blob_size = offset - tier1_end

                return

    def get_rom5_tool_data(self, tool_number: int) -> Optional[tuple[bytes, bool]]:
        """Get data for a compressed tool from ROM5.

        Args:
            tool_number: Tool number to retrieve

        Returns:
            Tuple of (data, is_compressed) or None if not found
        """
        if self.rom5_metadata is None:
            return None

        for entry in self.rom5_metadata.tool_entries:
            if entry.tool_number == tool_number:
                # Calculate absolute offset
                abs_offset = self.rom5_metadata.tier2_blob_start + entry.blob_offset
                if abs_offset + entry.compressed_size <= len(self.data):
                    data = bytes(self.data[abs_offset:abs_offset + entry.compressed_size])
                    is_compressed = entry.compressed_size < entry.decompressed_size
                    return (data, is_compressed)

        return None

    def is_rom5_packed(self) -> bool:
        """Check if this is a ROM5 packed ROM."""
        return self.rom_type in (
            RomType.ROM05,
            RomType.ROM05_LITE,
            RomType.ROM05_EXTENDED,
            RomType.ROM05_MAX,
        )

    def _detect_bank_order(self) -> None:
        """Detect and validate bank ordering in ROM dump.

        Bank ordering issues are common in ROM dumps:
        - FE-FF chip dumps have reversed order: $FF at 0x00000, $FE at 0x10000
        - ROM 01 (128KB) has banks flipped compared to standard order
        - Incomplete dumps may have banks filled with zeros

        Detection methods (in priority order):
        1. Reset vector location - valid reset vectors point to $FA00+ area
        2. Serial driver signature (JMP $000C = 4C 0C 00) for ROM 03+
        3. Bank fingerprints (MD5 checksums of known banks)
        """
        size = len(self.data)
        info = BankOrderInfo()

        # Serial driver signature at start of bank $FF: JMP $000C (ROM 03+ only)
        SERIAL_SIG = bytes([0x4C, 0x0C, 0x00])  # JMP $000C

        def _is_valid_reset_vector(vec: int) -> bool:
            """Check if reset vector points to valid firmware code area."""
            # IIGS reset vectors typically point to $FAxx-$FFxx range
            return 0xFA00 <= vec <= 0xFFFF

        def _get_reset_at_offset(offset: int) -> int:
            """Read reset vector at given bank offset."""
            vec_offset = offset + 0xFFFC
            if vec_offset + 2 <= size:
                return self.data[vec_offset] | (self.data[vec_offset + 1] << 8)
            return 0

        def _bank_checksum(offset: int) -> str:
            """Calculate MD5 checksum of 64KB bank at offset."""
            if offset + BANK_SIZE <= size:
                return hashlib.md5(self.data[offset:offset + BANK_SIZE]).hexdigest()
            return ""

        def _is_all_zeros(offset: int) -> bool:
            """Check if 64KB bank at offset is all zeros."""
            if offset + BANK_SIZE <= size:
                return all(b == 0 for b in self.data[offset:offset + BANK_SIZE])
            return True

        if size == ROM_256K:
            # 256KB ROM: Banks FC, FD, FE, FF at offsets 0, 64K, 128K, 192K
            info.expected_order = ["$FC", "$FD", "$FE", "$FF"]
            bank_offsets = [("$FC", 0), ("$FD", 0x10000), ("$FE", 0x20000), ("$FF", 0x30000)]

            # Calculate checksums for all banks
            for name, offset in bank_offsets:
                info.bank_checksums[f"offset_{offset:05X}"] = _bank_checksum(offset)

            # Check for incomplete banks (all zeros)
            for bank_name, offset in bank_offsets:
                if _is_all_zeros(offset):
                    info.issues.append(f"Bank {bank_name} position is all zeros (incomplete dump)")
                    info.is_valid = False

            # Primary detection: reset vector location
            reset_at_ff = _get_reset_at_offset(0x30000)  # Expected $FF position
            reset_at_fe = _get_reset_at_offset(0x20000)  # $FE position

            if _is_valid_reset_vector(reset_at_ff):
                # Reset vector valid at expected position
                info.actual_order = ["$FC", "$FD", "$FE", "$FF"]
                info.reset_vector = reset_at_ff
                info.reset_vector_offset = 0x3FFFC
            elif _is_valid_reset_vector(reset_at_fe):
                # Reset vector found at $FE position - banks swapped
                info.is_flipped = True
                info.actual_order = ["$FC", "$FD", "$FF", "$FE"]
                info.reset_vector = reset_at_fe
                info.reset_vector_offset = 0x2FFFC
                info.issues.append("Banks $FE and $FF are swapped (FE-FF chip dump order)")
            else:
                # Fallback: try Serial signature detection
                if self.data[0x30000:0x30003] == SERIAL_SIG:
                    info.actual_order = ["$FC", "$FD", "$FE", "$FF"]
                elif self.data[0x20000:0x20003] == SERIAL_SIG:
                    info.is_flipped = True
                    info.actual_order = ["$FC", "$FD", "$FF", "$FE"]
                    info.issues.append("Banks $FE and $FF are swapped (detected by Serial signature)")
                else:
                    info.actual_order = ["?", "?", "?", "?"]
                    info.issues.append("Could not determine bank order (no valid reset vector or signature)")

        elif size == ROM_128K:
            # 128KB ROM: Could be full ROM (FE+FF) or chip dump (FC-FD or FE-FF)
            info.expected_order = ["$FE", "$FF"]
            bank_offsets = [("first", 0), ("second", 0x10000)]

            # Calculate checksums for both halves
            info.bank_checksums["offset_00000"] = _bank_checksum(0)
            info.bank_checksums["offset_10000"] = _bank_checksum(0x10000)

            # Check for incomplete banks (all zeros)
            for name, offset in bank_offsets:
                if _is_all_zeros(offset):
                    info.issues.append(f"Bank at offset 0x{offset:05X} ({name}) is all zeros (incomplete dump)")
                    info.is_valid = False

            # Primary detection: reset vector location
            # Valid reset vector indicates which half contains bank $FF
            reset_at_0 = _get_reset_at_offset(0)       # If $FF is at offset 0
            reset_at_64k = _get_reset_at_offset(0x10000)  # If $FF is at offset 64K

            has_serial_at_0 = self.data[0:3] == SERIAL_SIG
            has_serial_at_64k = self.data[0x10000:0x10003] == SERIAL_SIG

            if _is_valid_reset_vector(reset_at_64k):
                # Standard order: $FE at 0, $FF at 64K
                info.actual_order = ["$FE", "$FF"]
                info.reset_vector = reset_at_64k
                info.reset_vector_offset = 0x1FFFC
            elif _is_valid_reset_vector(reset_at_0):
                # Flipped order: $FF at 0, $FE at 64K
                info.is_flipped = True
                info.actual_order = ["$FF", "$FE"]
                info.reset_vector = reset_at_0
                info.reset_vector_offset = 0xFFFC
                info.issues.append("Banks are flipped: $FF at offset 0, $FE at offset 64K")
            elif has_serial_at_64k:
                # Fallback: Serial signature at 64K = standard order
                info.actual_order = ["$FE", "$FF"]
            elif has_serial_at_0:
                # Fallback: Serial signature at 0 = flipped order
                info.is_flipped = True
                info.actual_order = ["$FF", "$FE"]
                info.issues.append("Banks are flipped: $FF at offset 0 (detected by Serial signature)")
            else:
                # Can't determine - might be FC-FD chip dump or unknown format
                info.actual_order = ["?", "?"]
                info.issues.append("Could not determine bank order (no valid reset vector or signature)")
                info.issues.append("This may be a FC-FD chip dump (no bank $FF present)")

        else:
            # Non-standard size
            info.expected_order = [f"{size // 1024}KB custom"]
            info.actual_order = info.expected_order.copy()

            # Calculate checksums for each 64KB chunk
            for offset in range(0, size, BANK_SIZE):
                if offset + BANK_SIZE <= size:
                    info.bank_checksums[f"offset_{offset:05X}"] = _bank_checksum(offset)

            # Scan for Serial signature or valid reset vector
            for offset in range(0, size - BANK_SIZE + 1, BANK_SIZE):
                if self.data[offset:offset + 3] == SERIAL_SIG:
                    info.issues.append(f"Serial driver signature found at offset 0x{offset:05X}")
                reset = _get_reset_at_offset(offset)
                if _is_valid_reset_vector(reset):
                    info.issues.append(f"Valid reset vector ${reset:04X} at offset 0x{offset + 0xFFFC:05X}")

        self.bank_order_info = info

    def fix_bank_order(self) -> bool:
        """Attempt to fix bank ordering issues.

        Returns True if changes were made, False otherwise.

        After swapping bytes physically, ALL cached structures that
        encode pre-swap offsets are stale — `self.banks` (from
        _parse_banks), `self.components` (from _detect_components),
        and `bank_order_info.bank_checksums`.  All three must be
        re-derived from the new byte order; re-running just
        _detect_bank_order would leave the stale banks/components
        dicts pointing at the old offsets, and a subsequent save via
        _rebuild_data would write each cached Bank.data back at its
        cached offset — silently un-swapping the fix on disk.
        """
        if self.bank_order_info is None or not self.bank_order_info.is_flipped:
            return False

        size = len(self.data)
        swapped = False

        if size == ROM_256K and "$FE and $FF are swapped" in str(self.bank_order_info.issues):
            # Swap banks $FE and $FF (at offsets 0x20000 and 0x30000)
            bank_fe = self.data[0x20000:0x30000]
            bank_ff = self.data[0x30000:0x40000]
            self.data[0x20000:0x30000] = bank_ff
            self.data[0x30000:0x40000] = bank_fe
            swapped = True

        elif size == ROM_128K and self.bank_order_info.is_flipped:
            # Swap the two 64K halves
            first_half = self.data[0:0x10000]
            second_half = self.data[0x10000:0x20000]
            self.data[0:0x10000] = second_half
            self.data[0x10000:0x20000] = first_half
            swapped = True

        if not swapped:
            return False

        self.modified = True
        # Refresh EVERY cached structure derived from byte offsets.  Order
        # matters: bank order → banks → components (component detection
        # reads bank bytes via self.banks).
        self._detect_bank_order()
        self._parse_banks()
        self._detect_components()
        return True

    def get_bank_order_report(self) -> str:
        """Generate a human-readable report of bank ordering status."""
        if self.bank_order_info is None:
            return "Bank order not analyzed"

        info = self.bank_order_info
        lines = []
        unknown_banks = []

        lines.append(f"ROM Size: {self.size_kb}KB")
        lines.append(f"Expected bank order: {' '.join(info.expected_order)}")
        lines.append(f"Detected bank order: {' '.join(info.actual_order)}")

        if info.reset_vector:
            lines.append(f"Reset vector: ${info.reset_vector:04X} (at offset 0x{info.reset_vector_offset:05X})")

        if info.is_flipped:
            lines.append("WARNING: Banks are FLIPPED from expected order")

        if not info.is_valid:
            lines.append("WARNING: ROM appears to be incomplete or corrupt")

        if info.issues:
            lines.append("\nIssues detected:")
            for issue in info.issues:
                lines.append(f"  - {issue}")
        else:
            lines.append("\nOK: No bank ordering issues detected")

        # Add bank fingerprints
        if info.bank_checksums:
            lines.append("\nBank Fingerprints (MD5):")
            for position, checksum in sorted(info.bank_checksums.items()):
                # Look up in known fingerprints
                known = KNOWN_BANK_FINGERPRINTS.get(checksum[:16])
                if known:
                    rom_ver, bank_id, desc = known
                    lines.append(f"  {position}: {checksum[:16]} -> {desc}")
                else:
                    lines.append(f"  {position}: {checksum[:16]} -> UNKNOWN BANK VERSION")
                    unknown_banks.append((position, checksum[:16]))

        # Prompt for unknown bank versions
        if unknown_banks:
            lines.append("\n" + "=" * 60)
            lines.append("NEW ROM VERSION DETECTED!")
            lines.append("=" * 60)
            lines.append(f"Found {len(unknown_banks)} unknown bank(s) not in the catalog.")
            lines.append("Please consider contributing this ROM's fingerprint metadata.")
            lines.append(
                "Open a GitHub issue with the ROM fingerprint/hash metadata only "
                f"(never send copyrighted ROM images): {ROM_CONTRIBUTION_ISSUES}"
            )
            lines.append("\nUnknown bank checksums:")
            for pos, cs in unknown_banks:
                lines.append(f"  {pos}: {cs}")

        return "\n".join(lines)

    def has_unknown_banks(self) -> bool:
        """Check if this ROM contains any banks not in the known fingerprint database."""
        if self.bank_order_info is None:
            return False
        for checksum in self.bank_order_info.bank_checksums.values():
            if checksum[:16] not in KNOWN_BANK_FINGERPRINTS:
                return True
        return False

    def get_unknown_bank_checksums(self) -> list[str]:
        """Get list of unknown bank checksums."""
        if self.bank_order_info is None:
            return []
        unknown = []
        for checksum in self.bank_order_info.bank_checksums.values():
            if checksum[:16] not in KNOWN_BANK_FINGERPRINTS:
                unknown.append(checksum[:16])
        return unknown

    def extract_banks_to_files(self, output_dir: Path, fix_order: bool = True,
                                naming: str = "standard") -> list[Path]:
        """
        Extract individual banks to separate files with standardized naming.

        This normalizes ROM dumps by:
        - Fixing bank order issues (if fix_order=True)
        - Creating individual 64KB bank files
        - Using standardized naming for easy identification and sorting

        Naming schemes:
        - "standard": bank_FC_ROM03_dbe41a80.bin (bank, version, short checksum)
        - "checksum": dbe41a805acef4f4.bin (just checksum - for deduplication)
        - "descriptive": ROM03_Bank_FC_Toolbox_Dispatch.bin (human readable)
        - "original": {original_name}_bank_FC.bin (preserves source name)

        Args:
            output_dir: Directory to write bank files
            fix_order: If True, correct bank order before extraction
            naming: Naming scheme to use ("standard", "checksum", "descriptive", "original")

        Returns:
            List of paths to created bank files
        """
        output_dir = Path(output_dir)
        output_dir.mkdir(parents=True, exist_ok=True)

        # Fix order if requested
        if fix_order and self.bank_order_info and self.bank_order_info.is_flipped:
            self.fix_bank_order()

        created_files = []
        rom_name = self.path.stem if self.path else "rom"

        for bank_id, bank in self.banks.items():
            # Calculate checksum
            checksum = hashlib.md5(bank.data).hexdigest()[:16]
            short_cs = checksum[:8]

            # Look up bank info
            known = KNOWN_BANK_FINGERPRINTS.get(checksum)
            if known:
                rom_ver, detected_bank, desc = known
                # Clean up rom_ver for filename (take first version if multiple)
                rom_ver_clean = rom_ver.split("/")[0].replace(" ", "_")
            else:
                rom_ver_clean = "unknown"
                desc = f"Unknown Bank ${bank_id.value:02X}"

            # Build filename based on naming scheme
            if naming == "checksum":
                # Pure checksum - good for deduplication
                filename = f"{checksum}.bin"
            elif naming == "descriptive":
                # Human-readable with description
                desc_clean = desc.replace(" ", "_").replace("/", "-")[:30]
                filename = f"{rom_ver_clean}_Bank_{bank_id.name}_{desc_clean}.bin"
            elif naming == "original":
                # Preserves original ROM filename
                filename = f"{rom_name}_bank_{bank_id.name}.bin"
            else:  # "standard" (default)
                # Balanced: bank ID, version, short checksum
                filename = f"bank_{bank_id.name}_{rom_ver_clean}_{short_cs}.bin"

            output_path = output_dir / filename
            output_path.write_bytes(bank.data)
            created_files.append(output_path)

            logger.info(f"Extracted Bank ${bank_id.value:02X} to {output_path}")

        return created_files

    @staticmethod
    def standardize_bank_filename(checksum: str) -> str:
        """
        Generate a standardized filename for a bank based on its checksum.

        Args:
            checksum: MD5 checksum (at least 16 hex chars)

        Returns:
            Standardized filename like "bank_FC_ROM03_dbe41a80.bin"
        """
        short_cs = checksum[:8]
        full_cs = checksum[:16]

        known = KNOWN_BANK_FINGERPRINTS.get(full_cs)
        if known:
            rom_ver, bank_id, _ = known
            rom_ver_clean = rom_ver.split("/")[0].replace(" ", "_")
            bank_id_clean = bank_id.replace("$", "")
            return f"bank_{bank_id_clean}_{rom_ver_clean}_{short_cs}.bin"
        else:
            return f"bank_unknown_{short_cs}.bin"

    @classmethod
    def process_rom_directory(cls, input_dir: Path | str, output_dir: Path | str,
                               naming: str = "standard", deduplicate: bool = True) -> dict:
        """
        Process all ROM files in a directory and extract banks with standardized naming.

        This creates a normalized bank library by:
        - Loading all valid IIGS ROM files (128KB or 256KB)
        - Fixing bank order issues automatically
        - Extracting individual banks with standardized names
        - Optionally deduplicating identical banks

        Args:
            input_dir: Directory containing ROM files
            output_dir: Directory to write extracted banks
            naming: Naming scheme ("standard", "checksum", "descriptive", "original")
            deduplicate: If True, skip banks that already exist (by checksum)

        Returns:
            Dict with processing summary:
            {
                "roms_processed": int,
                "banks_extracted": int,
                "banks_skipped": int (duplicates),
                "unknown_banks": list[str] (checksums not in database),
                "errors": list[str],
                "files": list[Path]
            }
        """
        input_dir = Path(input_dir)
        output_dir = Path(output_dir)
        output_dir.mkdir(parents=True, exist_ok=True)

        result = {
            "roms_processed": 0,
            "banks_extracted": 0,
            "banks_skipped": 0,
            "unknown_banks": [],
            "errors": [],
            "files": [],
        }

        # Track extracted checksums for deduplication
        extracted_checksums = set()

        # If deduplicating, scan existing files first
        if deduplicate:
            for existing in output_dir.glob("*.bin"):
                if existing.stat().st_size == BANK_SIZE:
                    cs = hashlib.md5(existing.read_bytes()).hexdigest()[:16]
                    extracted_checksums.add(cs)

        # Process all ROM files
        for rom_path in sorted(input_dir.iterdir()):
            if not rom_path.is_file():
                continue

            size = rom_path.stat().st_size
            if size not in (ROM_128K, ROM_256K):
                continue

            if rom_path.suffix.lower() in ('.pdf', '.txt', '.md'):
                continue

            try:
                rom = cls.load(rom_path)
                result["roms_processed"] += 1

                for bank_id, bank in rom.banks.items():
                    checksum = hashlib.md5(bank.data).hexdigest()[:16]

                    # Check for duplicates
                    if deduplicate and checksum in extracted_checksums:
                        result["banks_skipped"] += 1
                        continue

                    # Check if unknown
                    if checksum not in KNOWN_BANK_FINGERPRINTS:
                        if checksum not in result["unknown_banks"]:
                            result["unknown_banks"].append(checksum)

                    # Generate filename
                    filename = cls.standardize_bank_filename(checksum)
                    output_path = output_dir / filename

                    # Write bank file
                    output_path.write_bytes(bank.data)
                    result["files"].append(output_path)
                    result["banks_extracted"] += 1
                    extracted_checksums.add(checksum)

            except Exception as e:
                result["errors"].append(f"{rom_path.name}: {e}")

        return result

    def identify_banks(self) -> dict[str, dict]:
        """
        Identify all banks in the ROM using the fingerprint database.

        Returns:
            Dict mapping bank position to identification info:
            {
                "offset_00000": {
                    "checksum": "abc123...",
                    "identified": True/False,
                    "rom_version": "ROM03",
                    "bank_id": "$FC",
                    "description": "..."
                },
                ...
            }
        """
        result = {}

        if self.bank_order_info is None:
            self._detect_bank_order()

        for position, checksum in self.bank_order_info.bank_checksums.items():
            short_cs = checksum[:16]
            known = KNOWN_BANK_FINGERPRINTS.get(short_cs)

            if known:
                rom_ver, bank_id, desc = known
                result[position] = {
                    "checksum": short_cs,
                    "identified": True,
                    "rom_version": rom_ver,
                    "bank_id": bank_id,
                    "description": desc,
                }
            else:
                result[position] = {
                    "checksum": short_cs,
                    "identified": False,
                    "rom_version": None,
                    "bank_id": None,
                    "description": f"Unknown bank (checksum: {short_cs})",
                }

        return result

    @classmethod
    def load_bank_file(cls, path: Path | str) -> "Bank":
        """
        Load a single 64KB bank file.

        Args:
            path: Path to 64KB bank file

        Returns:
            Bank object

        Raises:
            ValueError: If file is not exactly 64KB
        """
        path = Path(path)
        data = path.read_bytes()

        if len(data) != BANK_SIZE:
            raise ValueError(f"Bank file must be {BANK_SIZE} bytes, got {len(data)}")

        # Try to identify bank from checksum
        checksum = hashlib.md5(data).hexdigest()[:16]
        known = KNOWN_BANK_FINGERPRINTS.get(checksum)

        if known:
            _, bank_id_str, _ = known
            # Parse bank ID from string like "$FC"
            if bank_id_str.startswith("$"):
                bank_num = int(bank_id_str[1:], 16)
                bank_id = BankId(bank_num)
            else:
                bank_id = BankId.FF  # Default
        else:
            # Try to detect from content (reset vector = Bank $FF)
            reset_vec = data[0xFFFC] | (data[0xFFFD] << 8)
            if 0xFA00 <= reset_vec <= 0xFFFF:
                bank_id = BankId.FF
            else:
                bank_id = BankId.FE  # Default for non-firmware

        return Bank(bank_id=bank_id, data=bytes(data), offset=0)
