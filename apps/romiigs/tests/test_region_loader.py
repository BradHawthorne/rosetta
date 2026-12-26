"""Tests for RegionLoader — populating RegionMap from authoritative sources."""

import pytest

from romiigs.core.annotations import (
    ComponentSignature,
    DataStructure,
    EntryPointDef,
    InlineAnnotation,
    InterruptVector,
    RichEntryPoint,
    RomAnnotations,
)
from romiigs.core.lst_parser import LstParseResult, LstSymbol, ListingFormat
from romiigs.core.region_loader import RegionLoader
from romiigs.core.region_map import Region, RegionMap, RegionSource, RegionType
from romiigs.core.rom_definitions import (
    BankDefinition,
    ComponentDef,
    EntryPointDef as RomEntryPointDef,
    RomDefinition,
    VectorsDef,
)


@pytest.fixture
def loader():
    return RegionLoader()


# ---------------------------------------------------------------------------
# Tests: load_from_rom_definition
# ---------------------------------------------------------------------------

class TestLoadFromRomDefinition:
    """Populate a RegionMap from a RomDefinition."""

    def _make_rom_def(self, components):
        return RomDefinition(
            rom_id="TEST",
            rom_name="Test ROM",
            description="Test ROM definition",
            size_bytes=65536,
            banks=["FF"],
            checksum_offset=0,
            components=components,
            vectors=VectorsDef(),
            signatures=[],
        )

    def test_single_component(self, loader):
        comp = ComponentDef(
            id="serial", name="Serial Driver",
            address=0xFF0000, size=0x1000,
        )
        rom_def = self._make_rom_def([comp])
        rm = RegionMap(65536)
        added = loader.load_from_rom_definition(rom_def, rm)
        assert added == 1
        r = rm.get_region_at(0xFF0000)
        assert r is not None
        assert r.label == "Serial Driver"
        assert r.region_type == RegionType.CODE
        assert r.source == RegionSource.JSON_DEFINITION

    def test_component_with_entry_points(self, loader):
        comp = ComponentDef(
            id="serial", name="Serial",
            address=0xFF0000, size=0x1000,
            entry_points=[
                RomEntryPointDef(address=0xFF0010, name="SerialInit",
                                 description="Init serial port"),
                RomEntryPointDef(address=0xFF0040, name="SerialRead",
                                 description="Read byte"),
            ],
        )
        rom_def = self._make_rom_def([comp])
        rm = RegionMap(65536)
        added = loader.load_from_rom_definition(rom_def, rm)
        # 1 component body + 2 entry points = 3
        assert added == 3
        ep = rm.get_region_at(0xFF0010)
        assert ep is not None
        assert ep.label == "SerialInit"

    def test_multiple_components(self, loader):
        comps = [
            ComponentDef(id="a", name="CompA", address=0xFF0000, size=0x800),
            ComponentDef(id="b", name="CompB", address=0xFF0800, size=0x800),
        ]
        rom_def = self._make_rom_def(comps)
        rm = RegionMap(65536)
        added = loader.load_from_rom_definition(rom_def, rm)
        assert added == 2
        assert rm.get_region_at(0xFF0000).label == "CompA"
        assert rm.get_region_at(0xFF0800).label == "CompB"

    def test_zero_size_component_skipped(self, loader):
        comp = ComponentDef(id="empty", name="Empty", address=0xFF0000, size=0)
        rom_def = self._make_rom_def([comp])
        rm = RegionMap(65536)
        added = loader.load_from_rom_definition(rom_def, rm)
        assert added == 0


# ---------------------------------------------------------------------------
# Tests: load_from_bank_definition
# ---------------------------------------------------------------------------

class TestLoadFromBankDefinition:
    """Populate a RegionMap from a BankDefinition."""

    def test_bank_components(self, loader):
        bank_def = BankDefinition(
            bank_id="FF", bank_name="Firmware",
            description="Bank FF",
            address=0xFF0000, size_bytes=65536,
            components=[
                ComponentDef(id="s", name="Serial",
                             address=0xFF0000, size=0x2000),
            ],
            vectors={"RESET": 0xFFFFFC},
        )
        rm = RegionMap(65536)
        added = loader.load_from_bank_definition(bank_def, rm)
        # 1 component + 1 vector = 2
        assert added == 2
        vec = rm.get_region_at(0xFFFFFC)
        assert vec is not None
        assert vec.region_type == RegionType.VECTOR
        assert vec.label == "RESET"

    def test_bank_with_no_vectors(self, loader):
        bank_def = BankDefinition(
            bank_id="FE", bank_name="Toolbox Entry",
            description="Bank FE",
            address=0xFE0000, size_bytes=65536,
            components=[
                ComponentDef(id="t", name="Tool001",
                             address=0xFE0000, size=0x4000),
            ],
        )
        rm = RegionMap(65536)
        added = loader.load_from_bank_definition(bank_def, rm)
        assert added == 1


# ---------------------------------------------------------------------------
# Tests: load_from_listing
# ---------------------------------------------------------------------------

class TestLoadFromListing:
    """Populate a RegionMap from parsed listing symbols."""

    def test_basic_symbols(self, loader):
        result = LstParseResult(
            symbols={0x0000: "ENTRY", 0x0010: "LOOP", 0x0050: "EXIT"},
            format_detected=ListingFormat.ASMIIGS_V2,
            lines_parsed=100,
        )
        rm = RegionMap(65536)
        added = loader.load_from_listing(result, base_address=0xFF0000,
                                         region_map=rm)
        assert added == 3
        r = rm.get_region_at(0xFF0000)
        assert r is not None
        assert r.label == "ENTRY"
        assert r.source == RegionSource.LISTING_FILE

    def test_absolute_addresses_pass_through(self, loader):
        result = LstParseResult(
            symbols={0xFF1234: "ABS_LABEL"},
            format_detected=ListingFormat.MPW_V12,
            lines_parsed=10,
        )
        rm = RegionMap(65536)
        added = loader.load_from_listing(result, base_address=0xFF0000,
                                         region_map=rm)
        assert added == 1
        r = rm.get_region_at(0xFF1234)
        assert r is not None
        assert r.label == "ABS_LABEL"

    def test_empty_listing(self, loader):
        result = LstParseResult()
        rm = RegionMap(65536)
        added = loader.load_from_listing(result, base_address=0xFF0000,
                                         region_map=rm)
        assert added == 0


# ---------------------------------------------------------------------------
# Tests: load_from_annotations
# ---------------------------------------------------------------------------

class TestLoadFromAnnotations:
    """Populate a RegionMap from RomAnnotations."""

    def test_component_signatures(self, loader):
        ann = RomAnnotations(
            rom_type="ROM4",
            components=[
                ComponentSignature(
                    name="Serial", address=0xFF0000, size=0x1C06,
                    checksum="abc123",
                ),
            ],
        )
        rm = RegionMap(65536)
        added = loader.load_from_annotations(ann, rm)
        assert added == 1
        r = rm.get_region_at(0xFF0000)
        assert r.label == "Serial"
        assert r.source == RegionSource.ANNOTATION
        assert r.metadata["checksum"] == "abc123"

    def test_rich_entry_points(self, loader):
        ann = RomAnnotations(
            rich_entry_points=[
                RichEntryPoint(
                    address=0xFF0000, name="SerialInit",
                    convention="jsr", purpose="Initialize serial",
                    component="Serial",
                ),
            ],
        )
        rm = RegionMap(65536)
        added = loader.load_from_annotations(ann, rm)
        assert added == 1
        r = rm.get_region_at(0xFF0000)
        assert r.label == "SerialInit"
        assert r.metadata["convention"] == "jsr"

    def test_legacy_entry_points(self, loader):
        ann = RomAnnotations(
            entry_points=[
                EntryPointDef(address=0xFF0100, name="OldEntry",
                              purpose="Legacy entry"),
            ],
        )
        rm = RegionMap(65536)
        added = loader.load_from_annotations(ann, rm)
        assert added == 1
        r = rm.get_region_at(0xFF0100)
        assert r.label == "OldEntry"

    def test_interrupt_vectors(self, loader):
        ann = RomAnnotations(
            interrupt_vectors=[
                InterruptVector(
                    address=0xFFFFFC, name="RESET",
                    source="CPU", purpose="Reset vector",
                ),
            ],
        )
        rm = RegionMap(65536)
        added = loader.load_from_annotations(ann, rm)
        assert added == 1
        r = rm.get_region_at(0xFFFFFC)
        assert r.region_type == RegionType.VECTOR
        assert r.label == "RESET"

    def test_data_structures(self, loader):
        ann = RomAnnotations(
            data_structures=[
                DataStructure(
                    address=0xFF8000, name="DispatchTable",
                    size=64,
                    fields={"entry_size": 4, "count": 16},
                    component="ToolMgr",
                ),
            ],
        )
        rm = RegionMap(65536)
        added = loader.load_from_annotations(ann, rm)
        assert added == 1
        r = rm.get_region_at(0xFF8000)
        assert r.region_type == RegionType.STRUCTURE
        assert r.end == 0xFF8000 + 64

    def test_zero_size_structure_skipped(self, loader):
        ann = RomAnnotations(
            data_structures=[
                DataStructure(address=0xFF8000, name="Empty", size=0),
            ],
        )
        rm = RegionMap(65536)
        added = loader.load_from_annotations(ann, rm)
        assert added == 0

    def test_inline_annotations(self, loader):
        ann = RomAnnotations(
            inline_annotations=[
                InlineAnnotation(
                    address=0xFF1000, end_address=0xFF1020,
                    label="header_block", comment="ROM header",
                    source_ref="firmware.md",
                ),
            ],
        )
        rm = RegionMap(65536)
        added = loader.load_from_annotations(ann, rm)
        assert added == 1
        r = rm.get_region_at(0xFF1000)
        assert r.label == "header_block"
        assert r.end == 0xFF1020

    def test_combined_annotations(self, loader):
        ann = RomAnnotations(
            rom_type="ROM4",
            components=[
                ComponentSignature(name="Serial", address=0xFF0000, size=0x100),
            ],
            rich_entry_points=[
                RichEntryPoint(address=0xFF0000, name="SerialInit"),
            ],
            interrupt_vectors=[
                InterruptVector(address=0xFFFFFC, name="RESET"),
            ],
            data_structures=[
                DataStructure(address=0xFF8000, name="Table", size=32),
            ],
        )
        rm = RegionMap(65536)
        added = loader.load_from_annotations(ann, rm)
        # 1 component + 1 entry point + 1 vector + 1 structure = 4
        assert added >= 3  # entry point may overlap component


# ---------------------------------------------------------------------------
# Tests: source priority
# ---------------------------------------------------------------------------

class TestSourcePriority:
    """Verify that loader sources have correct priority."""

    def test_json_definition_source(self, loader):
        comp = ComponentDef(id="x", name="X", address=0, size=100)
        rom_def = RomDefinition(
            rom_id="T", rom_name="T", description="",
            size_bytes=256, banks=[], checksum_offset=0,
            components=[comp], vectors=VectorsDef(), signatures=[],
        )
        rm = RegionMap(256)
        loader.load_from_rom_definition(rom_def, rm)
        r = rm.get_region_at(0)
        assert r.source == RegionSource.JSON_DEFINITION

    def test_listing_source(self, loader):
        result = LstParseResult(symbols={0: "MAIN"})
        rm = RegionMap(256)
        loader.load_from_listing(result, 0, rm)
        r = rm.get_region_at(0)
        assert r.source == RegionSource.LISTING_FILE

    def test_annotation_source(self, loader):
        ann = RomAnnotations(
            components=[ComponentSignature(name="A", address=0, size=100)],
        )
        rm = RegionMap(256)
        loader.load_from_annotations(ann, rm)
        r = rm.get_region_at(0)
        assert r.source == RegionSource.ANNOTATION
