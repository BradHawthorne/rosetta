"""Tests for the ROM definitions module."""

import pytest
from pathlib import Path

from romiigs.core.rom_definitions import (
    RomDefinitionLoader, RomDefinition, BankDefinition,
    ComponentDef, EntryPointDef, FunctionDef, SignatureDef, VectorsDef
)


class TestFunctionDef:
    """Tests for FunctionDef dataclass."""

    def test_function_def_creation(self):
        """Test creating a function definition."""
        func = FunctionDef(
            number=0x0902,
            name="NewHandle",
            description="Allocate relocatable block"
        )

        assert func.number == 0x0902
        assert func.name == "NewHandle"
        assert func.description == "Allocate relocatable block"

    def test_tool_number_extraction(self):
        """Test extracting tool number from function number."""
        func = FunctionDef(number=0x0902, name="NewHandle")
        assert func.tool_number == 0x02  # Memory Manager

        func2 = FunctionDef(number=0x1604, name="MoveTo")
        assert func2.tool_number == 0x04  # QuickDraw

    def test_function_index_extraction(self):
        """Test extracting function index from function number."""
        func = FunctionDef(number=0x0902, name="NewHandle")
        assert func.function_index == 0x09

        func2 = FunctionDef(number=0x1604, name="MoveTo")
        assert func2.function_index == 0x16


class TestComponentDef:
    """Tests for ComponentDef dataclass."""

    def test_component_def_creation(self):
        """Test creating a component definition."""
        comp = ComponentDef(
            id="MEMORY_MANAGER",
            name="Memory Manager",
            address=0xFC0000,
            size=8192,
            color="#E91E63",
            tool_number=0x02,
            description="Heap management"
        )

        assert comp.id == "MEMORY_MANAGER"
        assert comp.address == 0xFC0000
        assert comp.size == 8192
        assert comp.tool_number == 0x02

    def test_end_address(self):
        """Test end address calculation."""
        comp = ComponentDef(
            id="TEST",
            name="Test",
            address=0xFC0000,
            size=8192
        )
        assert comp.end_address == 0xFC2000

    def test_contains_address(self):
        """Test address containment check."""
        comp = ComponentDef(
            id="TEST",
            name="Test",
            address=0xFC0000,
            size=8192
        )

        assert comp.contains_address(0xFC0000)  # Start
        assert comp.contains_address(0xFC1000)  # Middle
        assert comp.contains_address(0xFC1FFF)  # End - 1
        assert not comp.contains_address(0xFC2000)  # End (exclusive)
        assert not comp.contains_address(0xFBFFFF)  # Before start


class TestBankDefinition:
    """Tests for BankDefinition dataclass."""

    def test_bank_definition_from_json(self):
        """Test creating bank definition from JSON data."""
        data = {
            "bank_id": "FC",
            "bank_name": "System Managers (Bank $FC)",
            "description": "Test bank",
            "address": "0xFC0000",
            "size_bytes": 65536,
            "components": [
                {
                    "id": "MEMORY_MANAGER",
                    "name": "Memory Manager",
                    "tool_number": "0x02",
                    "address": "0xFC0000",
                    "size": 8192,
                    "color": "#E91E63",
                    "description": "Heap management",
                    "functions": [
                        {"number": "0x0902", "name": "NewHandle", "description": "Allocate block"}
                    ]
                }
            ],
            "vectors": {
                "mm_dispatch": "0xE10200"
            }
        }

        bank = BankDefinition.from_json(data)

        assert bank.bank_id == "FC"
        assert bank.bank_name == "System Managers (Bank $FC)"
        assert bank.address == 0xFC0000
        assert bank.size_bytes == 65536
        assert len(bank.components) == 1

        comp = bank.components[0]
        assert comp.id == "MEMORY_MANAGER"
        assert comp.tool_number == 0x02
        assert len(comp.functions) == 1
        assert comp.functions[0].name == "NewHandle"
        assert comp.functions[0].number == 0x0902

        assert bank.vectors["mm_dispatch"] == 0xE10200


class TestRomDefinitionLoader:
    """Tests for RomDefinitionLoader."""

    @pytest.fixture
    def loader(self):
        """Create a loader with the default definitions directory."""
        return RomDefinitionLoader()

    def test_loader_creation(self, loader):
        """Test creating a loader."""
        assert loader is not None
        assert loader.definitions_dir is not None

    def test_load_rom_definition(self, loader):
        """Test loading a ROM definition by ID."""
        rom_def = loader.load("ROM04")

        # If the ROM04 definition exists, verify it
        if rom_def:
            assert rom_def.rom_id == "ROM04"
            # Catalog may carry a qualifier suffix (e.g. "(1993 Source)")
            assert rom_def.rom_name.startswith("ROM 04")
            assert rom_def.size_bytes == 262144
            assert "FC" in rom_def.banks
            assert "FD" in rom_def.banks
            assert "FE" in rom_def.banks
            assert "FF" in rom_def.banks

    def test_load_bank_definition(self, loader):
        """Test loading a bank-specific definition."""
        bank_fc = loader.load_bank("FC")

        if bank_fc:
            assert bank_fc.bank_id == "FC"
            assert bank_fc.address == 0xFC0000
            assert len(bank_fc.components) > 0

            # Check for Memory Manager
            mm = next((c for c in bank_fc.components if c.id == "MEMORY_MANAGER"), None)
            if mm:
                assert mm.tool_number == 0x02
                assert len(mm.functions) > 0

    def test_load_bank_fe(self, loader):
        """Test loading Bank $FE definition."""
        bank_fe = loader.load_bank("FE")

        if bank_fe:
            assert bank_fe.bank_id == "FE"
            assert bank_fe.address == 0xFE0000

            # Check for Tool Locator — component name may carry a qualifier
            # like "(Alpha)" in alpha-variant JSON files.
            tl = next((c for c in bank_fe.components if c.id == "TOOL_LOCATOR"), None)
            if tl:
                assert tl.tool_number == 0x01
                assert tl.name.startswith("Tool Locator")

    def test_load_bank_fd(self, loader):
        """Test loading Bank $FD definition."""
        bank_fd = loader.load_bank("FD")

        if bank_fd:
            assert bank_fd.bank_id == "FD"
            assert bank_fd.address == 0xFD0000

            # Check for Window Manager
            wm = next((c for c in bank_fd.components if c.id == "WINDOW_MANAGER"), None)
            if wm:
                assert wm.tool_number == 0x0E
                assert wm.name == "Window Manager"

    def test_load_banks_for_rom(self, loader):
        """Test loading all banks for a ROM."""
        banks = loader.load_banks_for_rom("ROM04")

        # Should find at least some banks
        if banks:
            bank_ids = [b.bank_id for b in banks]
            # Bank definitions that exist should be loaded
            assert len(banks) >= 1

    def test_get_all_components(self, loader):
        """Test getting all components across all banks."""
        components = loader.get_all_components("ROM04")

        if components:
            # Should have components from Bank $FF and bank definitions
            assert len(components) > 0

            # Components should be sorted by address
            addresses = [c.address for c in components]
            assert addresses == sorted(addresses)

    def test_get_component_at_address_all_banks(self, loader):
        """Test finding component at address across all banks."""
        # Memory Manager is at $FC0000
        comp = loader.get_component_at_address_all_banks("ROM04", 0xFC0100)

        if comp:
            assert comp.id == "MEMORY_MANAGER"

    def test_get_function_by_number(self, loader):
        """Test finding a function by its toolbox number."""
        result = loader.get_function_by_number("ROM04", 0x0902)  # NewHandle

        if result:
            comp, func = result
            assert comp.tool_number == 0x02
            assert func.name == "NewHandle"

    def test_get_functions_for_tool(self, loader):
        """Test getting all functions for a specific tool."""
        functions = loader.get_functions_for_tool("ROM04", 0x02)  # Memory Manager

        if functions:
            assert len(functions) > 0
            # All functions should be for Memory Manager (tool $02)
            for func in functions:
                assert func.tool_number == 0x02

    def test_caching(self, loader):
        """Test that definitions are cached properly."""
        # Load the same bank twice
        bank1 = loader.load_bank("FC")
        bank2 = loader.load_bank("FC")

        if bank1 and bank2:
            assert bank1 is bank2  # Same object due to caching


class TestEntryPointDef:
    """Tests for EntryPointDef dataclass."""

    def test_entry_point_creation(self):
        """Test creating an entry point definition."""
        ep = EntryPointDef(
            address=0xE10200,
            name="MM_DISPATCH",
            description="Memory Manager dispatch vector"
        )

        assert ep.address == 0xE10200
        assert ep.name == "MM_DISPATCH"
        assert ep.description == "Memory Manager dispatch vector"


class TestSignatureDef:
    """Tests for SignatureDef dataclass."""

    def test_signature_creation(self):
        """Test creating a signature definition."""
        sig = SignatureDef(
            name="Serial Entry",
            offset=0x30000,
            bytes=b'\x4C',
            description="JMP instruction at Serial entry"
        )

        assert sig.name == "Serial Entry"
        assert sig.offset == 0x30000
        assert sig.bytes == b'\x4C'


class TestVectorsDef:
    """Tests for VectorsDef dataclass."""

    def test_vectors_creation(self):
        """Test creating a vectors definition."""
        vectors = VectorsDef(
            reset=0xFFFFFC,
            irq=0xFFFFFE,
            nmi=0xFFFFFA,
            cop=0xFFFFF4,
            brk=0xFFFFF6
        )

        assert vectors.reset == 0xFFFFFC
        assert vectors.irq == 0xFFFFFE
        assert vectors.nmi == 0xFFFFFA

    def test_vectors_defaults(self):
        """Test that vectors default to 0."""
        vectors = VectorsDef()
        assert vectors.reset == 0
        assert vectors.irq == 0


def _rom256(serial_entry: bytes = b"\x4c\x0c\x00", fill: int = 0xEA) -> bytes:
    """Build a 256KB ROM image with a given bank-$FF serial-entry byte string."""
    data = bytearray([fill]) * 0x40000
    data[0x30000:0x30000 + len(serial_entry)] = serial_entry
    return bytes(data)


def _rom128(reset_vec: bytes = b"\x62\xFA", fill: int = 0x00) -> bytes:
    """Build a 128KB ROM image with a given reset vector at $1FFFC."""
    data = bytearray([fill]) * 0x20000
    data[0x1FFFC:0x1FFFC + len(reset_vec)] = reset_vec
    return bytes(data)


class TestRomTypeDetection:
    """detect_rom_type() must prefer the MOST-SPECIFIC definition, not the
    first glob hit -- several definitions can match a single image."""

    @pytest.fixture
    def loader(self):
        return RomDefinitionLoader()

    def test_rom03_beats_prototype_prefix_and_tenspeed(self, loader):
        """A stock ROM03 image (4C 0C 00) also satisfies rom04_proto12's 1-byte
        '4C' prefix and rom03_tenspeed's identical signature; the 3-byte ROM03
        match (Tenspeed demoted by mismatching bank checksums) must win."""
        rom_def = loader.detect_rom_type(_rom256(b"\x4c\x0c\x00"))
        assert rom_def is not None
        assert rom_def.rom_id == "ROM03"

    def test_prototype_detected_by_jmp_only(self, loader):
        """A JMP entry that is NOT JMP $000C matches only rom04_proto12's
        1-byte '4C' signature (rom03/tenspeed require the full 4C 0C 00)."""
        rom_def = loader.detect_rom_type(_rom256(b"\x4c\x99\x99"))
        assert rom_def is not None
        assert rom_def.rom_id == "ROM04_PROTO12"

    def test_rom04_source_detected_by_jml(self, loader):
        """JML ($5C) at the serial entry selects the 1993 source build."""
        rom_def = loader.detect_rom_type(_rom256(b"\x5c\x00\x00"))
        assert rom_def is not None
        assert rom_def.rom_id == "ROM04"

    def test_rom01_beats_empty_signature_alpha_bt(self, loader):
        """alpha/bt declare NO signatures (they'd match any 128KB image); the
        reset-vector-bearing ROM01 (2 matched bytes) must win over them."""
        rom_def = loader.detect_rom_type(_rom128(b"\x62\xFA"))
        assert rom_def is not None
        assert rom_def.rom_id == "ROM01"

    def test_unknown_size_returns_none(self, loader):
        assert loader.detect_rom_type(b"\x00" * 100) is None


class TestBankLoadingDisambiguation:
    """load_bank(bank, rom_id) must resolve by the ROM's declared lineage, not
    by bank_id alone."""

    @pytest.fixture
    def loader(self):
        return RomDefinitionLoader()

    def test_tenspeed_specific_bank_loads(self, loader):
        """Renamed rom03_tenspeed_bank_fe.json is found via the version-specific
        lookup for ROM03_TENSPEED."""
        bank = loader.load_bank("FE", "ROM03_TENSPEED")
        assert bank is not None
        assert bank.bank_id == "FE"

    def test_tenspeed_falls_back_to_rom03_base_banks(self, loader):
        """Tenspeed has no $FC bank of its own -> reuse rom03's (identical)."""
        bank = loader.load_bank("FC", "ROM03_TENSPEED")
        assert bank is not None
        assert bank.bank_id == "FC"

    def test_prototype_folds_to_rom04_banks(self, loader):
        """rom04_proto12 reuses the base rom04 toolbox banks."""
        bank = loader.load_bank("FE", "ROM04_PROTO12")
        assert bank is not None
        assert bank.bank_id == "FE"

    def test_rom5_variant_returns_none_not_foreign_bank(self, loader):
        """Packer-generated ROM5 has no static bank defs; must resolve to None
        rather than borrowing a ROM3/4 bank of the same id."""
        assert loader.load_bank("FC", "rom05") is None
        assert loader.load_bank("FE", "rom05_lite") is None

    def test_rom01_ff_loads_canonical(self, loader):
        """The orphaned rom01_342-0077-A_bank_ff.json is gone; the canonical
        rom01_bank_ff.json resolves for ROM01."""
        bank = loader.load_bank("FF", "ROM01")
        assert bank is not None
        assert bank.bank_id == "FF"
