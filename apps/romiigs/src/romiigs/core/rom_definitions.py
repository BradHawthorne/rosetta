"""
ROM Definition Loader

Loads ROM component definitions from JSON files for automatic
component detection and documentation linking.

Supports:
- Main ROM definitions (rom04_mark_twain.json)
- Bank-specific definitions (rom04_bank_fc.json, rom04_bank_fd.json, etc.)
- Component definitions with tool numbers and function lists
"""

import hashlib
import json
import re
from dataclasses import dataclass, field
from enum import Enum, auto
from pathlib import Path
from typing import Optional


class RomVariant(Enum):
    """Known Apple IIGS ROM variants."""
    ROM_00 = "rom00"                # 128KB, early prototype
    ROM_01 = "rom01"                # 128KB, original Apple IIGS (1987)
    ROM_03 = "rom03"                # 256KB, enhanced Apple IIGS (1989)
    ROM_03_TENSPEED = "rom03_tenspeed"  # 256KB, Tenspeed prototype variant
    ROM_04_MARK_TWAIN = "rom04"     # 256KB, Mark Twain (1993 source build - JML at serial entry)
    ROM_04_PROTO12 = "rom04_proto12"  # 256KB, Mark Twain Prototype 12 (1991 - JMP at serial entry)
    ROM_04_TWGS = "rom04_twgs"      # 256KB, TransWarp GS variant
    ROM_ALPHA = "alpha"             # 128KB, Alpha ROM 2.0 (1986-03-10)
    ROM_BT = "bt"                   # 128KB, BT ROM development (1986-06-26)
    ROM_PVT92 = "pvt92"             # 128KB, PVT92 variant
    ROM_CUSTOM = "custom"           # Unknown/custom ROM
    ROM_05 = "rom05"                # ROM5 hobbyist packed ROM (256KB)
    ROM_05_LITE = "rom05_lite"      # ROM5 Lite - packed for 128KB ROM00/01 boards
    ROM_05_EXTENDED = "rom05_ext"   # ROM5 Extended - 512KB with bank switching
    ROM_05_MAX = "rom05_max"        # ROM5 Max - 1MB with full bank switching


@dataclass
class EntryPointDef:
    """Definition of a ROM entry point."""
    address: int
    name: str
    description: str = ""


@dataclass
class FunctionDef:
    """Definition of a toolbox function."""
    number: int  # Function number (e.g., 0x0902 for NewHandle)
    name: str
    description: str = ""

    @property
    def tool_number(self) -> int:
        """Extract tool number from function number."""
        return self.number & 0xFF

    @property
    def function_index(self) -> int:
        """Extract function index from function number."""
        return (self.number >> 8) & 0xFF


@dataclass
class ComponentDef:
    """Definition of a ROM component."""
    id: str
    name: str
    address: int
    size: int
    color: str = "#808080"
    description: str = ""
    tool_number: Optional[int] = None  # Tool number if this is a toolbox component
    entry_points: list[EntryPointDef] = field(default_factory=list)
    functions: list[FunctionDef] = field(default_factory=list)
    source_files: list[str] = field(default_factory=list)
    doc_ref: str = ""

    @property
    def end_address(self) -> int:
        """Get end address of component."""
        return self.address + self.size

    def contains_address(self, address: int) -> bool:
        """Check if address is within this component."""
        return self.address <= address < self.end_address


@dataclass
class GenerationInfo:
    """Metadata about how a definition was generated."""
    method: str = "manual"  # "manual", "direct_copy", "signature_scan", "stub_pending_analysis"
    source: Optional[str] = None  # Source file for copies
    confidence: float = 1.0  # 0.0-1.0 confidence score
    verified: bool = False  # Has been manually verified
    verification_method: str = ""
    generated_date: str = ""
    notes: str = ""


@dataclass
class BankDefinition:
    """Definition of a single ROM bank."""
    bank_id: str  # e.g., "FC", "FD", "FE", "FF"
    bank_name: str
    description: str
    address: int  # Base address (e.g., 0xFC0000)
    size_bytes: int
    components: list[ComponentDef]
    vectors: dict[str, int] = field(default_factory=dict)
    generation_info: Optional[GenerationInfo] = None

    @classmethod
    def from_json(cls, data: dict) -> 'BankDefinition':
        """Create BankDefinition from parsed JSON data."""
        components = []
        for comp_data in data.get('components', []):
            # Parse entry points
            entry_points = [
                EntryPointDef(
                    address=_parse_hex(ep['address']),
                    name=ep['name'],
                    description=ep.get('description', '')
                )
                for ep in comp_data.get('entry_points', [])
            ]

            # Parse functions
            functions = [
                FunctionDef(
                    number=_parse_hex(fn['number']),
                    name=fn['name'],
                    description=fn.get('description', '')
                )
                for fn in comp_data.get('functions', [])
            ]

            components.append(ComponentDef(
                id=comp_data['id'],
                name=comp_data['name'],
                address=_parse_hex(comp_data['address']),
                size=comp_data['size'],
                color=comp_data.get('color', '#808080'),
                description=comp_data.get('description', ''),
                tool_number=_parse_hex(comp_data['tool_number']) if comp_data.get('tool_number') else None,
                entry_points=entry_points,
                functions=functions,
                source_files=comp_data.get('source_files', []),
                doc_ref=comp_data.get('doc_ref', '')
            ))

        # Parse vectors
        vectors = {}
        for key, value in data.get('vectors', {}).items():
            vectors[key] = _parse_hex(value)

        # Parse generation info if present
        generation_info = None
        if 'generation_info' in data:
            gen_data = data['generation_info']
            generation_info = GenerationInfo(
                method=gen_data.get('method', 'manual'),
                source=gen_data.get('source'),
                confidence=gen_data.get('confidence', 1.0),
                verified=gen_data.get('verified', False),
                verification_method=gen_data.get('verification_method', ''),
                generated_date=gen_data.get('generated_date', ''),
                notes=gen_data.get('notes', '')
            )

        return cls(
            bank_id=data['bank_id'],
            bank_name=data['bank_name'],
            description=data.get('description', ''),
            address=_parse_hex(data['address']),
            size_bytes=data['size_bytes'],
            components=components,
            vectors=vectors,
            generation_info=generation_info
        )


def _parse_hex(value) -> int:
    """Parse a value that may be a hex string or integer."""
    if isinstance(value, str):
        return int(value, 16)
    return value


@dataclass
class SignatureDef:
    """Definition of a ROM signature for identification."""
    name: str
    offset: int
    bytes: bytes
    description: str = ""


@dataclass
class VectorsDef:
    """Definition of CPU vectors."""
    reset: int = 0
    irq: int = 0
    nmi: int = 0
    cop: int = 0
    brk: int = 0


@dataclass
class RomDefinition:
    """Complete ROM definition loaded from JSON."""
    rom_id: str
    rom_name: str
    description: str
    size_bytes: int
    banks: list[str]
    checksum_offset: int
    components: list[ComponentDef]
    vectors: VectorsDef
    signatures: list[SignatureDef]
    # Per-bank MD5 (first-16-hex) fingerprints declared by the JSON, keyed by
    # bank id ("FE", "FF", ...).  Used by detect_rom_type() to tell apart ROMs
    # that share a byte-signature but differ in bank content (ROM03 vs its
    # Tenspeed prototype).  Empty when the definition declares none.
    bank_checksums: dict[str, str] = field(default_factory=dict)

    @classmethod
    def from_json(cls, data: dict) -> 'RomDefinition':
        """Create RomDefinition from parsed JSON data."""
        # Parse components
        components = []
        for comp_data in data.get('components', []):
            entry_points = [
                EntryPointDef(
                    address=int(ep['address'], 16) if isinstance(ep['address'], str) else ep['address'],
                    name=ep['name'],
                    description=ep.get('description', '')
                )
                for ep in comp_data.get('entry_points', [])
            ]

            components.append(ComponentDef(
                id=comp_data['id'],
                name=comp_data['name'],
                address=int(comp_data['address'], 16) if isinstance(comp_data['address'], str) else comp_data['address'],
                size=comp_data['size'],
                color=comp_data.get('color', '#808080'),
                description=comp_data.get('description', ''),
                entry_points=entry_points,
                doc_ref=comp_data.get('doc_ref', '')
            ))

        # Parse vectors
        vectors_data = data.get('vectors', {})
        vectors = VectorsDef(
            reset=int(vectors_data.get('reset', '0'), 16) if isinstance(vectors_data.get('reset'), str) else vectors_data.get('reset', 0),
            irq=int(vectors_data.get('irq', '0'), 16) if isinstance(vectors_data.get('irq'), str) else vectors_data.get('irq', 0),
            nmi=int(vectors_data.get('nmi', '0'), 16) if isinstance(vectors_data.get('nmi'), str) else vectors_data.get('nmi', 0),
            cop=int(vectors_data.get('cop', '0'), 16) if isinstance(vectors_data.get('cop'), str) else vectors_data.get('cop', 0),
            brk=int(vectors_data.get('brk', '0'), 16) if isinstance(vectors_data.get('brk'), str) else vectors_data.get('brk', 0),
        )

        # Parse signatures
        signatures = []
        for sig_data in data.get('signatures', []):
            # Skip signatures without bytes (e.g., size-only checks with 'length')
            if 'bytes' not in sig_data:
                continue
            sig_bytes = bytes.fromhex(sig_data['bytes'].replace(' ', ''))
            signatures.append(SignatureDef(
                name=sig_data['name'],
                offset=int(sig_data['offset'], 16) if isinstance(sig_data['offset'], str) else sig_data['offset'],
                bytes=sig_bytes,
                description=sig_data.get('description', '')
            ))

        return cls(
            rom_id=data['rom_id'],
            rom_name=data['rom_name'],
            description=data.get('description', ''),
            size_bytes=data['size_bytes'],
            banks=data.get('banks', []),
            checksum_offset=int(data.get('checksum_offset', '0'), 16) if isinstance(data.get('checksum_offset'), str) else data.get('checksum_offset', 0),
            components=components,
            vectors=vectors,
            signatures=signatures,
            bank_checksums={str(k).upper(): str(v).lower()
                            for k, v in (data.get('bank_checksums') or {}).items()},
        )


_ROM_BASE_PREFIX_RE = re.compile(r'^(rom\d+)')


def _canonical_bank_prefix(rom_prefix: str) -> Optional[str]:
    """Base bank-file prefix for a ROM *variant*.

    A variant reuses its base ROM's bank definitions where it has none of its
    own:  ``rom03_tenspeed`` -> ``rom03``, ``rom04_proto12`` -> ``rom04``,
    ``rom05_lite`` -> ``rom05``.  Returns ``None`` when ``rom_prefix`` is already
    the base (nothing to fall back to) or is not a ``romNN`` prefix at all
    (e.g. ``alpha``, ``bt``, ``pvt92`` -- those carry their own bank files).
    """
    m = _ROM_BASE_PREFIX_RE.match(rom_prefix)
    if not m:
        return None
    base = m.group(1)
    return base if base != rom_prefix else None


class RomDefinitionLoader:
    """Loads ROM definitions from JSON files."""

    def __init__(self, definitions_dir: Optional[Path] = None):
        """
        Initialize the loader.

        Args:
            definitions_dir: Directory containing ROM definition JSON files.
                           If None, uses the default resources directory.
        """
        if definitions_dir is None:
            # Default to resources/rom_definitions relative to package
            package_dir = Path(__file__).parent.parent
            definitions_dir = package_dir.parent.parent / 'resources' / 'rom_definitions'

        self.definitions_dir = definitions_dir
        self._cache: dict[str, RomDefinition] = {}
        self._bank_cache: dict[str, BankDefinition] = {}

    def load(self, rom_id: str) -> Optional[RomDefinition]:
        """
        Load a ROM definition by ID.

        Args:
            rom_id: ROM identifier (e.g., "ROM04")

        Returns:
            RomDefinition if found, None otherwise
        """
        if rom_id in self._cache:
            return self._cache[rom_id]

        # Try to find a matching JSON file
        for json_file in self.definitions_dir.glob('*.json'):
            try:
                with open(json_file, 'r', encoding='utf-8') as f:
                    data = json.load(f)

                if data.get('rom_id') == rom_id:
                    definition = RomDefinition.from_json(data)
                    self._cache[rom_id] = definition
                    return definition
            except (json.JSONDecodeError, KeyError):
                continue

        return None

    def load_all(self) -> list[RomDefinition]:
        """Load all ROM definitions from the directory."""
        definitions = []

        if not self.definitions_dir.exists():
            return definitions

        for json_file in self.definitions_dir.glob('*.json'):
            try:
                with open(json_file, 'r', encoding='utf-8') as f:
                    data = json.load(f)

                # Skip bank definition files (they have bank_id, not rom_id)
                if 'bank_id' in data and 'rom_id' not in data:
                    continue

                # Skip files without rom_id
                if 'rom_id' not in data:
                    continue

                definition = RomDefinition.from_json(data)
                self._cache[definition.rom_id] = definition
                definitions.append(definition)
            except (json.JSONDecodeError, KeyError) as e:
                print(f"Warning: Failed to load {json_file}: {e}")
                continue

        return definitions

    def detect_rom_type(self, rom_data: bytes) -> Optional[RomDefinition]:
        """
        Detect ROM type by matching signatures, preferring the MOST-SPECIFIC
        definition.

        A ROM image can satisfy several definitions' signatures at once:
        ``rom04_prototype12``'s 1-byte ``4C`` signature is a *prefix* of
        ``rom03``/``rom03_tenspeed``'s 3-byte ``4C 0C 00``, and the empty-
        signature ``alpha``/``bt`` definitions match any image of their size.
        Returning the first glob hit therefore mis-identifies ROMs.  Instead we
        score every candidate whose size and (all) byte-signatures match and
        return the best, where "best" is, in order:

          1. bank-checksum corroboration state (+1 all declared bank checksums
             match, 0 none declared, -1 declared-but-mismatching) -- this is
             what separates ROM03 from its byte-adjacent Tenspeed prototype,
             whose only reliable difference is bank *content*, not the shared
             ``4C 0C 00`` serial-entry signature;
          2. total number of signature bytes matched (longest wins);
          3. number of signatures matched (most wins).

        A sole candidate is always returned even at state -1, so near-variants
        of a ROM (matching its signature but not its exact banks) still resolve
        to it rather than to nothing.

        Args:
            rom_data: ROM data to identify

        Returns:
            Best-matching RomDefinition if any, None otherwise
        """
        definitions = self.load_all()

        best: Optional[RomDefinition] = None
        best_score = None

        for definition in definitions:
            # Check size first
            if len(rom_data) != definition.size_bytes:
                continue

            # All byte-signatures must match.
            sig_ok = True
            sig_bytes_matched = 0
            for sig in definition.signatures:
                end = sig.offset + len(sig.bytes)
                if end > len(rom_data) or rom_data[sig.offset:end] != sig.bytes:
                    sig_ok = False
                    break
                sig_bytes_matched += len(sig.bytes)
            if not sig_ok:
                continue

            bc_state = self._bank_checksums_state(rom_data, definition)
            score = (bc_state, sig_bytes_matched, len(definition.signatures))

            if best_score is None or score > best_score:
                best_score = score
                best = definition

        return best

    @staticmethod
    def _bank_checksums_state(rom_data: bytes, definition: RomDefinition) -> int:
        """Corroborate a definition's declared per-bank checksums against the
        actual bank MD5s of ``rom_data``.

        Returns +1 when the definition declares bank checksums and ALL of them
        match, -1 when it declares some that do NOT match, and 0 when it
        declares none (neutral) or the layout is unknown (cannot corroborate).
        """
        declared = definition.bank_checksums
        if not declared:
            return 0

        size = len(rom_data)
        if size == 262144:  # 256KB: FC/FD/FE/FF
            offsets = {"FC": 0x00000, "FD": 0x10000, "FE": 0x20000, "FF": 0x30000}
        elif size == 131072:  # 128KB: FE/FF
            offsets = {"FE": 0x00000, "FF": 0x10000}
        else:
            return 0  # unknown layout -> stay neutral

        for bank_id, want in declared.items():
            off = offsets.get(bank_id.upper())
            if off is None or off + 0x10000 > size:
                return -1
            got = hashlib.md5(rom_data[off:off + 0x10000]).hexdigest()[:len(want)]
            if got.lower() != want.lower():
                return -1
        return 1

    def get_component_at_address(self, rom_id: str, address: int) -> Optional[ComponentDef]:
        """
        Get component definition at a given address.

        Args:
            rom_id: ROM identifier
            address: Address to look up

        Returns:
            ComponentDef if found, None otherwise
        """
        definition = self.load(rom_id)
        if not definition:
            return None

        for comp in definition.components:
            if comp.address <= address < comp.address + comp.size:
                return comp

        return None

    def load_bank(self, bank_id: str, rom_id: str = None) -> Optional[BankDefinition]:
        """
        Load a bank-specific definition.

        Args:
            bank_id: Bank identifier (e.g., "FC", "FD", "FE", "FF")
            rom_id: Optional ROM identifier to load version-specific bank (e.g., "ROM03", "ROM04")

        Returns:
            BankDefinition if found, None otherwise
        """
        bank_key = bank_id.upper()
        cache_key = f"{rom_id}_{bank_key}" if rom_id else bank_key

        if cache_key in self._bank_cache:
            return self._bank_cache[cache_key]

        if not self.definitions_dir.exists():
            return None

        if rom_id:
            rom_prefix = rom_id.lower()

            # 1. Exact version-specific bank file (e.g. rom03_bank_fc.json,
            #    rom03_tenspeed_bank_fe.json).
            specific = self.definitions_dir / f"{rom_prefix}_bank_{bank_key.lower()}.json"
            bank_def = self._load_bank_file(specific)
            if bank_def is not None:
                self._bank_cache[cache_key] = bank_def
                return bank_def

            # 2. Canonical base fall-back: a variant reuses its BASE ROM's banks
            #    where it has none of its own (rom03_tenspeed -> rom03,
            #    rom04_proto12 -> rom04).  This resolves by the ROM's *declared*
            #    lineage, NOT by bank_id alone, so a variant never silently
            #    borrows an unrelated ROM's bank.
            base = _canonical_bank_prefix(rom_prefix)
            if base:
                base_file = self.definitions_dir / f"{base}_bank_{bank_key.lower()}.json"
                bank_def = self._load_bank_file(base_file)
                if bank_def is not None:
                    self._bank_cache[cache_key] = bank_def
                    return bank_def

            # 3. A rom_id was supplied but no definition exists for it -> None.
            #    Deliberately do NOT fall through to the bank_id-only glob: that
            #    would hand back some other ROM's bank.  Packer-generated ROM5
            #    (no static bank defs) must resolve to None here, not a ROM3/4
            #    bank of the same id.
            return None

        # No rom_id supplied: legacy generic lookup, disambiguated by bank_id
        # alone (used by callers that only know the bank, e.g. load_bank("FC")).
        for json_file in sorted(self.definitions_dir.glob('*_bank_*.json')):
            bank_def = self._load_bank_file(json_file)
            if bank_def is not None and bank_def.bank_id.upper() == bank_key:
                self._bank_cache[cache_key] = bank_def
                return bank_def

        return None

    def _load_bank_file(self, path: Path) -> Optional[BankDefinition]:
        """Parse a single bank-definition JSON file, or None if absent/invalid."""
        if not path.exists():
            return None
        try:
            with open(path, 'r', encoding='utf-8') as f:
                data = json.load(f)
            return BankDefinition.from_json(data)
        except (json.JSONDecodeError, KeyError):
            return None

    def load_banks_for_rom(self, rom_id: str) -> list[BankDefinition]:
        """
        Load all bank definitions for a specific ROM.

        Looks for ROM-version-specific bank files first (e.g., rom03_bank_fc.json),
        then falls back to generic bank files.

        Args:
            rom_id: ROM identifier (e.g., "ROM03", "ROM04")

        Returns:
            List of BankDefinition objects for this ROM
        """
        rom_def = self.load(rom_id)
        if not rom_def:
            return []

        banks = []
        for bank_id in rom_def.banks:
            # Pass rom_id to get version-specific bank definition
            bank_def = self.load_bank(bank_id, rom_id)
            if bank_def:
                banks.append(bank_def)

        return banks

    def get_all_components(self, rom_id: str) -> list[ComponentDef]:
        """
        Get all components from main ROM definition and all bank definitions.

        Args:
            rom_id: ROM identifier

        Returns:
            Combined list of all ComponentDef objects
        """
        components = []

        # Get components from main ROM definition
        rom_def = self.load(rom_id)
        if rom_def:
            components.extend(rom_def.components)

        # Get components from all bank definitions
        for bank_def in self.load_banks_for_rom(rom_id):
            components.extend(bank_def.components)

        # Sort by address for consistent ordering
        components.sort(key=lambda c: c.address)

        return components

    def get_component_at_address_all_banks(self, rom_id: str, address: int) -> Optional[ComponentDef]:
        """
        Get component definition at a given address, searching all banks.

        Args:
            rom_id: ROM identifier
            address: Address to look up

        Returns:
            ComponentDef if found, None otherwise
        """
        for comp in self.get_all_components(rom_id):
            if comp.contains_address(address):
                return comp
        return None

    def get_function_by_number(self, rom_id: str, func_number: int) -> Optional[tuple[ComponentDef, FunctionDef]]:
        """
        Find a function by its toolbox function number.

        Args:
            rom_id: ROM identifier
            func_number: Function number (e.g., 0x0902 for NewHandle)

        Returns:
            Tuple of (ComponentDef, FunctionDef) if found, None otherwise
        """
        tool_num = func_number & 0xFF

        for comp in self.get_all_components(rom_id):
            if comp.tool_number == tool_num:
                for func in comp.functions:
                    if func.number == func_number:
                        return (comp, func)

        return None

    def get_functions_for_tool(self, rom_id: str, tool_number: int) -> list[FunctionDef]:
        """
        Get all functions for a specific tool number.

        Args:
            rom_id: ROM identifier
            tool_number: Tool number (e.g., 0x02 for Memory Manager)

        Returns:
            List of FunctionDef objects
        """
        for comp in self.get_all_components(rom_id):
            if comp.tool_number == tool_number:
                return comp.functions
        return []


# ---------------------------------------------------------------------------
# RomType <-> RomVariant reconciliation
# ---------------------------------------------------------------------------
#
# The codebase carries two ROM-identity enums for historical reasons:
#
#   * ``rom_file.RomType`` -- the coarse type assigned by RomFile._detect_type
#     (the loader's "what kind of image is this" answer).
#   * ``rom_definitions.RomVariant`` -- the finer-grained catalog key used by
#     the JSON ROM definitions (string ``.value`` like ``"rom04"``).
#
# (Note: ``rom_variant.RomVariant`` is a *third*, unrelated name -- a build
# *configuration* dataclass, not a ROM-identity enum -- and is the symbol
# re-exported as ``romiigs.core.RomVariant``.  It is intentionally NOT part of
# this mapping.)
#
# RomVariant is strictly finer than RomType (e.g. RomType.ROM01 covers the
# ROM_00 / ROM_01 / ROM_ALPHA / ROM_BT / ROM_PVT92 128KB family).  To keep the
# two enums from silently drifting apart we pin the canonical projection
# RomVariant -> RomType here, plus a representative reverse mapping.  The
# accompanying test (test_rom_definitions.TestRomTypeVariantMapping) asserts
# the mapping stays total and self-consistent, so adding a member to either
# enum without updating this table fails CI rather than rotting quietly.
#
# Keyed by the *string* RomVariant.value (not the enum object) so this module
# need not import rom_file at module load -- the resolved-enum accessors below
# do the import lazily, avoiding any future circular-import hazard.
VARIANT_VALUE_TO_ROM_TYPE_NAME: dict[str, str] = {
    "rom00": "ROM01",            # 128KB ROM 00 -> coarse ROM01 family
    "rom01": "ROM01",
    "alpha": "ROM01",            # 128KB Alpha prototype
    "bt": "ROM01",               # 128KB BT development ROM
    "pvt92": "ROM01",            # 128KB PVT92 prototype
    "rom03": "ROM03",
    "rom03_tenspeed": "ROM03",   # 256KB Tenspeed variant
    "rom04": "ROM04",            # Mark Twain 1993 source build (JML serial entry)
    "rom04_proto12": "ROM04_PROTO",  # Mark Twain Prototype 12 (JMP serial entry)
    "rom04_twgs": "ROM04",       # TransWarp GS variant of the Mark Twain ROM
    "rom05": "ROM05",
    "rom05_lite": "ROM05_LITE",
    "rom05_ext": "ROM05_EXTENDED",
    "rom05_max": "ROM05_MAX",
    "custom": "CUSTOM",
}


def rom_type_for_variant(variant: "RomVariant"):
    """Return the coarse ``rom_file.RomType`` for a fine ``RomVariant``.

    The projection is many-to-one (several 128KB variants map to
    ``RomType.ROM01``).  Raises ``KeyError`` if a RomVariant member is missing
    from ``VARIANT_VALUE_TO_ROM_TYPE_NAME`` -- the reconciliation test treats
    that as a hard failure so the two enums cannot drift apart unnoticed.
    """
    from .rom_file import RomType  # lazy import: avoid any import cycle

    return RomType[VARIANT_VALUE_TO_ROM_TYPE_NAME[variant.value]]


# Representative RomType -> RomVariant projection.  RomType is coarser, so this
# picks the canonical "headline" variant for each type (e.g. ROM01 -> ROM_01,
# not the Alpha/BT/PVT92 prototypes).  RomType.INVALID has no catalog variant
# and is intentionally absent.
ROM_TYPE_NAME_TO_CANONICAL_VARIANT_VALUE: dict[str, str] = {
    "ROM01": "rom01",
    "ROM03": "rom03",
    "ROM04": "rom04",
    "ROM04_PROTO": "rom04_proto12",
    "ROM05": "rom05",
    "ROM05_LITE": "rom05_lite",
    "ROM05_EXTENDED": "rom05_ext",
    "ROM05_MAX": "rom05_max",
    "CUSTOM": "custom",
}


def canonical_variant_for_rom_type(rom_type) -> Optional["RomVariant"]:
    """Return the canonical ``RomVariant`` for a ``rom_file.RomType``.

    Returns ``None`` for ``RomType.INVALID`` (no catalog entry).  Raises
    ``KeyError`` for any other RomType member missing from the table, which the
    reconciliation test flags as drift.
    """
    if rom_type.name == "INVALID":
        return None
    return RomVariant(ROM_TYPE_NAME_TO_CANONICAL_VARIANT_VALUE[rom_type.name])
