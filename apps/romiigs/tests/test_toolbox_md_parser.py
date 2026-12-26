"""Unit tests for toolbox MD parser."""

import pytest
from pathlib import Path
from textwrap import dedent

from romiigs.core.toolbox_md_parser import (
    ToolboxMdParser,
    ToolboxDocumentation,
    ToolboxEntryPoint,
    FunctionSignature,
    FunctionParameter,
    DataStructureDef,
    DataStructureField,
    ErrorCode,
    SourceMapping,
    MemoryRegion,
    load_toolbox_annotations,
)


@pytest.fixture
def sample_md_content():
    """Sample markdown content mimicking TOOL_LOCATOR.md format."""
    return dedent("""\
        # Tool Locator Component Documentation

        ## Overview

        | Property | Value |
        |----------|-------|
        | Component | Tool Locator |
        | Tool Number | $01 |
        | Location | Bank $FE, Offset $0000 |
        | Address Range | $FE0000 - $FE0FFF |
        | Size | 4,096 bytes (4KB) |
        | ROM Versions | ROM01, ROM3, ROM4 |
        | Source Files | `GSToolbox/tl/tl.asm`, `GSToolbox/tl/loading.asm` |
        | Dependencies | Memory Manager ($02), System Loader ($11) |
        | Dependents | All other toolbox components |

        ## Purpose

        The Tool Locator is the master dispatcher for all toolbox calls.

        ## Entry Points

        | Address | Name | Type | Purpose |
        |---------|------|------|---------|
        | $E10000 | DISPATCH1 | Vector | Primary tool dispatch |
        | $E10004 | DISPATCH2 | Vector | Secondary dispatch |
        | $FE0000 | TL_Entry | Code | Tool Locator code entry |

        ## Function Reference

        ### Boot and Initialization Functions

        #### TLBootInit ($0101)

        **ROM-only initialization called during system boot.**

        ```
        ┌─────────────────────────────────────────────────────────────────────────────┐
        │ Function: TLBootInit                                                         │
        │ Number:   $0101                                                              │
        │ Purpose:  Initialize Tool Locator data structures at boot time              │
        ├─────────────────────────────────────────────────────────────────────────────┤
        │ Input:    None                                                               │
        │ Output:   A = Error code (0 = success)                                       │
        │           C = Clear on success, Set on error                                 │
        ├─────────────────────────────────────────────────────────────────────────────┤
        │ Registers Modified: A, X, Y, P                                               │
        └─────────────────────────────────────────────────────────────────────────────┘
        ```

        #### TLStartUp ($0201)

        **Starts the Tool Locator for application use.**

        ```
        ┌─────────────────────────────────────────────────────────────────────────────┐
        │ Function: TLStartUp                                                          │
        │ Number:   $0201                                                              │
        │ Purpose:  Initialize Tool Locator for application use                        │
        ├─────────────────────────────────────────────────────────────────────────────┤
        │ Input:    Stack - User ID (word)                                             │
        │ Output:   A = Error code (0 = success)                                       │
        ├─────────────────────────────────────────────────────────────────────────────┤
        │ Errors:                                                                      │
        │   $0001 (tlDupStartUp) - Tool Locator already started                       │
        ├─────────────────────────────────────────────────────────────────────────────┤
        │ Registers Modified: A, P                                                     │
        └─────────────────────────────────────────────────────────────────────────────┘
        ```

        ## Data Structures

        ### Tool Set Entry (12 bytes)

        ```
        Offset  Size  Name          Description
        ──────────────────────────────────────────────────────────────
        $00     4     TSE_FUNCPTR   Pointer to function table
        $04     2     TSE_FLAGS     Tool status flags
        $06     2     TSE_VERSION   Current tool version
        $08     2     TSE_MINVER    Minimum version required
        $0A     2     TSE_USERCOUNT Usage count
        ```

        ## Error Codes

        | Code | Name | Description |
        |------|------|-------------|
        | $0000 | noError | No error occurred |
        | $0001 | tlDupStartUp | Tool Locator already started |
        | $0101 | invalidTSNum | Invalid tool set number |
        | $0102 | tsTooOld | Tool version too old |

        ## Source Correlation

        ### Source File Mapping

        | Address Range | Source File | Description |
        |---------------|-------------|-------------|
        | $FE0000-$FE01FF | `GSToolbox/tl/tl.asm` | Main dispatcher |
        | $FE0200-$FE05FF | `GSToolbox/tl/loading.asm` | Tool loading |

        ## JSON Annotation

        ```json
        {
          "component_id": "TOOL_LOCATOR",
          "tool_number": "0x01",
          "quality_level": 5,
          "coverage": {
            "entry_points": "complete",
            "functions": "complete"
          }
        }
        ```
    """)


@pytest.fixture
def temp_md_file(tmp_path, sample_md_content):
    """Create a temporary MD file for testing."""
    md_file = tmp_path / "TOOL_LOCATOR.md"
    md_file.write_text(sample_md_content, encoding='utf-8')
    return md_file


class TestToolboxMdParser:
    """Tests for ToolboxMdParser class."""

    def test_parse_file_returns_documentation(self, temp_md_file):
        """Test that parse_file returns ToolboxDocumentation."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert doc is not None
        assert isinstance(doc, ToolboxDocumentation)

    def test_parse_extracts_component_name(self, temp_md_file):
        """Test component name extraction from title."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert doc.component_name == "Tool Locator"

    def test_parse_extracts_tool_number(self, temp_md_file):
        """Test tool number extraction from overview."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert doc.tool_number == 0x01

    def test_parse_extracts_address_range(self, temp_md_file):
        """Test address range extraction from overview."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert doc.address_range == (0xFE0000, 0xFE0FFF)

    def test_parse_extracts_size(self, temp_md_file):
        """Test size extraction from overview."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert doc.size == 4096

    def test_parse_extracts_bank(self, temp_md_file):
        """Test bank extraction from overview."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert doc.bank == "$FE"

    def test_parse_extracts_source_files(self, temp_md_file):
        """Test source files extraction from overview."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert len(doc.source_files) == 2
        assert "GSToolbox/tl/tl.asm" in doc.source_files
        assert "GSToolbox/tl/loading.asm" in doc.source_files

    def test_parse_extracts_dependencies(self, temp_md_file):
        """Test dependencies extraction from overview."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert len(doc.dependencies) == 2
        assert "Memory Manager" in doc.dependencies
        assert "System Loader" in doc.dependencies


class TestEntryPointParsing:
    """Tests for entry point parsing."""

    def test_parse_entry_points_count(self, temp_md_file):
        """Test correct number of entry points parsed."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert len(doc.entry_points) == 3

    def test_parse_entry_point_address(self, temp_md_file):
        """Test entry point address parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        dispatch1 = next(ep for ep in doc.entry_points if ep.name == "DISPATCH1")
        assert dispatch1.address == 0xE10000

    def test_parse_entry_point_type(self, temp_md_file):
        """Test entry point type parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        dispatch1 = next(ep for ep in doc.entry_points if ep.name == "DISPATCH1")
        assert dispatch1.entry_type == "Vector"

    def test_parse_entry_point_purpose(self, temp_md_file):
        """Test entry point purpose parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        dispatch1 = next(ep for ep in doc.entry_points if ep.name == "DISPATCH1")
        assert "Primary tool dispatch" in dispatch1.purpose

    def test_get_entry_point_at(self, temp_md_file):
        """Test get_entry_point_at lookup method."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        ep = doc.get_entry_point_at(0xE10000)
        assert ep is not None
        assert ep.name == "DISPATCH1"

        # Non-existent address
        assert doc.get_entry_point_at(0xFFFFFF) is None


class TestFunctionParsing:
    """Tests for function signature parsing."""

    def test_parse_functions_count(self, temp_md_file):
        """Test correct number of functions parsed."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert len(doc.functions) == 2

    def test_parse_function_number(self, temp_md_file):
        """Test function number parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        boot_init = next(f for f in doc.functions if f.name == "TLBootInit")
        assert boot_init.number == 0x0101

    def test_parse_function_name(self, temp_md_file):
        """Test function name parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        startup = next(f for f in doc.functions if f.number == 0x0201)
        assert startup.name == "TLStartUp"

    def test_parse_function_purpose(self, temp_md_file):
        """Test function purpose parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        boot_init = next(f for f in doc.functions if f.name == "TLBootInit")
        assert "Initialize" in boot_init.purpose or "boot" in boot_init.purpose.lower()

    def test_parse_function_registers(self, temp_md_file):
        """Test registers modified parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        boot_init = next(f for f in doc.functions if f.name == "TLBootInit")
        assert "A" in boot_init.registers_modified

    def test_get_function_at(self, temp_md_file):
        """Test get_function_at lookup method."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        func = doc.get_function_at(0x0101)
        assert func is not None
        assert func.name == "TLBootInit"

        # Non-existent function
        assert doc.get_function_at(0xFFFF) is None


class TestDataStructureParsing:
    """Tests for data structure parsing."""

    def test_parse_data_structures_count(self, temp_md_file):
        """Test correct number of data structures parsed."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert len(doc.data_structures) >= 1

    def test_parse_data_structure_name(self, temp_md_file):
        """Test data structure name parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        if doc.data_structures:
            tse = doc.data_structures[0]
            assert "Tool Set Entry" in tse.name

    def test_parse_data_structure_size(self, temp_md_file):
        """Test data structure size parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        if doc.data_structures:
            tse = doc.data_structures[0]
            assert tse.size == 12

    def test_parse_data_structure_fields(self, temp_md_file):
        """Test data structure fields parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        if doc.data_structures:
            tse = doc.data_structures[0]
            assert len(tse.fields) >= 1

            # Check first field
            if tse.fields:
                first_field = tse.fields[0]
                assert first_field.offset == 0x00
                assert first_field.size == 4
                assert "FUNCPTR" in first_field.name or "Pointer" in first_field.description


class TestErrorCodeParsing:
    """Tests for error code parsing."""

    def test_parse_error_codes_count(self, temp_md_file):
        """Test correct number of error codes parsed."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert len(doc.error_codes) == 4

    def test_parse_error_code_value(self, temp_md_file):
        """Test error code value parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        no_error = next(ec for ec in doc.error_codes if ec.name == "noError")
        assert no_error.code == 0x0000

    def test_parse_error_code_name(self, temp_md_file):
        """Test error code name parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        dup_startup = next(ec for ec in doc.error_codes if ec.code == 0x0001)
        assert dup_startup.name == "tlDupStartUp"

    def test_parse_error_code_description(self, temp_md_file):
        """Test error code description parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        dup_startup = next(ec for ec in doc.error_codes if ec.code == 0x0001)
        assert "already started" in dup_startup.description.lower()


class TestSourceMappingParsing:
    """Tests for source file mapping parsing."""

    def test_parse_source_mappings_count(self, temp_md_file):
        """Test correct number of source mappings parsed."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert len(doc.source_mappings) == 2

    def test_parse_source_mapping_range(self, temp_md_file):
        """Test source mapping address range parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        main = next(sm for sm in doc.source_mappings if "tl.asm" in sm.source_file)
        assert main.start_address == 0xFE0000
        assert main.end_address == 0xFE01FF

    def test_parse_source_mapping_file(self, temp_md_file):
        """Test source mapping file path parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        loading = next(sm for sm in doc.source_mappings if "loading.asm" in sm.source_file)
        assert loading.source_file == "GSToolbox/tl/loading.asm"


class TestJsonAnnotationParsing:
    """Tests for JSON annotation block parsing."""

    def test_parse_json_annotation(self, temp_md_file):
        """Test JSON annotation block parsing."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert doc.json_annotation is not None
        assert doc.json_annotation.get("component_id") == "TOOL_LOCATOR"

    def test_parse_quality_level(self, temp_md_file):
        """Test quality level extraction from JSON."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        assert doc.quality_level == 5

    def test_parse_coverage_info(self, temp_md_file):
        """Test coverage info extraction from JSON."""
        parser = ToolboxMdParser()
        doc = parser.parse_file(temp_md_file)

        coverage = doc.json_annotation.get("coverage", {})
        assert coverage.get("entry_points") == "complete"
        assert coverage.get("functions") == "complete"


class TestParseAllFiles:
    """Tests for parsing all documentation files."""

    def test_parse_all_creates_directory(self, tmp_path):
        """Test parse_all handles missing directory gracefully."""
        parser = ToolboxMdParser(tmp_path / "nonexistent")
        results = parser.parse_all()

        assert results == {}

    def test_parse_all_parses_multiple_files(self, tmp_path, sample_md_content):
        """Test parse_all parses multiple MD files."""
        # Create multiple test files
        (tmp_path / "TOOL_A.md").write_text(
            sample_md_content.replace("Tool Locator", "Tool A"),
            encoding='utf-8'
        )
        (tmp_path / "TOOL_B.md").write_text(
            sample_md_content.replace("Tool Locator", "Tool B"),
            encoding='utf-8'
        )
        # INDEX.md should be skipped
        (tmp_path / "INDEX.md").write_text("# Index\n\nThis is the index.", encoding='utf-8')

        parser = ToolboxMdParser(tmp_path)
        results = parser.parse_all()

        assert len(results) == 2
        assert "Tool A" in results
        assert "Tool B" in results


class TestEdgeCases:
    """Tests for edge cases and error handling."""

    def test_parse_nonexistent_file(self, tmp_path):
        """Test parsing non-existent file returns None."""
        parser = ToolboxMdParser()
        result = parser.parse_file(tmp_path / "nonexistent.md")

        assert result is None

    def test_parse_empty_file(self, tmp_path):
        """Test parsing empty file."""
        empty_file = tmp_path / "empty.md"
        empty_file.write_text("", encoding='utf-8')

        parser = ToolboxMdParser()
        doc = parser.parse_file(empty_file)

        assert doc is not None
        assert doc.component_name == "Unknown"

    def test_parse_minimal_file(self, tmp_path):
        """Test parsing file with only title."""
        minimal_file = tmp_path / "minimal.md"
        # Use format that matches the expected title pattern
        minimal_file.write_text("# Test Component Documentation\n\nSome text.", encoding='utf-8')

        parser = ToolboxMdParser()
        doc = parser.parse_file(minimal_file)

        assert doc is not None
        # Parser extracts title - may not have "Component" if format doesn't match
        assert "Test" in doc.component_name
        assert len(doc.entry_points) == 0
        assert len(doc.functions) == 0

    def test_parse_malformed_json(self, tmp_path):
        """Test parsing file with malformed JSON block."""
        content = dedent("""\
            # Test Component

            ## JSON Annotation

            ```json
            { invalid json }
            ```
        """)
        md_file = tmp_path / "malformed.md"
        md_file.write_text(content, encoding='utf-8')

        parser = ToolboxMdParser()
        doc = parser.parse_file(md_file)

        assert doc is not None
        assert doc.json_annotation == {}

    def test_parse_handles_header_row_in_tables(self, tmp_path):
        """Test that header rows in tables are skipped."""
        content = dedent("""\
            # Test Component

            ## Entry Points

            | Address | Name | Type | Purpose |
            |---------|------|------|---------|
            | Address | Name | Type | Purpose |
            | $E10000 | TEST | Code | Test entry |
        """)
        md_file = tmp_path / "headers.md"
        md_file.write_text(content, encoding='utf-8')

        parser = ToolboxMdParser()
        doc = parser.parse_file(md_file)

        # Should only have one entry point, not the header row
        assert len(doc.entry_points) == 1
        assert doc.entry_points[0].name == "TEST"


class TestConvenienceFunction:
    """Tests for the load_toolbox_annotations convenience function."""

    def test_load_toolbox_annotations(self, tmp_path, sample_md_content):
        """Test load_toolbox_annotations convenience function."""
        md_file = tmp_path / "TOOL.md"
        md_file.write_text(sample_md_content, encoding='utf-8')

        results = load_toolbox_annotations(tmp_path)

        assert len(results) == 1
        assert "Tool Locator" in results


class TestRealDocumentation:
    """Tests against the real repo-root toolbox documentation corpus.

    The corpus lives at ``docs/api/toolbox`` at the REPO ROOT (above the
    double-nested ``apps/romiigs/src/romiigs`` package), so it is resolved
    CWD- and depth-independently via the shared ``core.paths`` resolver rather
    than a fragile ``Path(__file__).parents[N]`` count.  The earlier count was
    off-by-one (it landed on ``apps/docs``, which does not exist), so both tests
    below silently skipped.  They now run against the shipped corpus.
    """

    @pytest.fixture
    def real_docs_path(self):
        """Repo-root ``docs/api/toolbox`` directory (CWD-independent)."""
        from romiigs.core.paths import find_toolbox_docs
        return find_toolbox_docs()

    def test_parse_real_tool_locator(self, real_docs_path):
        """Test parsing the real TOOL_LOCATOR.md file."""
        md_file = real_docs_path / "TOOL_LOCATOR.md"
        if not md_file.exists():
            pytest.skip("Real documentation not available")

        parser = ToolboxMdParser(real_docs_path)
        doc = parser.parse_file(md_file)

        assert doc is not None
        assert doc.component_name == "Tool Locator"
        assert doc.tool_number == 0x01
        # The shipped corpus carries rich extractable structure. NOTE: these
        # docs use a "Documentation Version" footer, not the machine-readable
        # ``## JSON Annotation`` block the synthetic fixture above uses, so
        # ``quality_level`` (populated only from that JSON block) is not
        # asserted here — we validate on the structure that is actually present.
        assert len(doc.entry_points) >= 3
        assert len(doc.functions) >= 5

    def test_parse_all_real_docs(self, real_docs_path):
        """Test parsing all real documentation files."""
        if not real_docs_path.exists():
            pytest.skip("Real documentation not available")

        parser = ToolboxMdParser(real_docs_path)
        results = parser.parse_all()

        # Should find the full toolbox corpus (many tool docs).
        assert len(results) >= 20

        # Every parsed doc must yield a real, non-placeholder component name.
        for name, doc in results.items():
            assert doc.component_name, f"{name} parsed with an empty component name"
            assert doc.component_name != "Unknown", (
                f"{name} did not parse a real component name"
            )
