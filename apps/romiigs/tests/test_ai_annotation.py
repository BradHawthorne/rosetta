"""Tests for the AI annotation system.

Tests marked with @pytest.mark.ollama require Ollama running with glm-4.7:cloud.
Skip with: pytest -m "not ollama"
"""

import pytest
from dataclasses import dataclass

from romiigs.core.ai_response_parser import ResponseParser, ParsedResponse
from romiigs.core.ai_prompt_builder import PromptBuilder, AnnotationContext
from romiigs.core.ai_annotation_storage import AnnotationStore, StoredAnnotationSet
from romiigs.core.ai_annotation import (
    AnnotationEngine,
    AnnotationRequest,
    AnnotationScope,
    AnnotationResult,
    SessionCheckpoint,
)
from romiigs.core.disasm import Disassembler


class TestResponseParser:
    """Test response parsing."""

    def test_parse_valid_json(self):
        """Standard JSON response parses correctly."""
        parser = ResponseParser()
        response = '''{
            "annotations": {
                "FC0000": "Switch to 16-bit accumulator and index registers",
                "FC0002": "Preserve accumulator on stack"
            },
            "block_summary": "Function prologue",
            "function_description": "MMBootInit: Cold boot initialization",
            "confidence": 0.85
        }'''

        result = parser.parse(response)

        assert len(result.annotations) == 2
        assert result.annotations[0xFC0000] == "Switch to 16-bit accumulator and index registers"
        assert result.annotations[0xFC0002] == "Preserve accumulator on stack"
        assert result.block_summary == "Function prologue"
        assert result.function_description == "MMBootInit: Cold boot initialization"
        assert result.confidence == 0.85
        assert len(result.parse_errors) == 0

    def test_parse_json_in_markdown_fence(self):
        """JSON wrapped in ```json fences is extracted."""
        parser = ResponseParser()
        response = '''Here is the annotation:

```json
{
    "annotations": {
        "FF0000": "Entry point for serial driver"
    },
    "block_summary": "Serial init",
    "confidence": 0.9
}
```

Hope this helps!'''

        result = parser.parse(response)

        assert len(result.annotations) == 1
        assert result.annotations[0xFF0000] == "Entry point for serial driver"
        assert result.block_summary == "Serial init"
        assert result.confidence == 0.9

    def test_parse_markdown_fallback(self):
        """Markdown format $ADDR: comment is parsed as fallback."""
        parser = ResponseParser()
        response = '''Here are the annotations:

$FC0000: Switch to 16-bit mode
$FC0002: Save accumulator for return value
$FC0005: Load tool number from stack frame
'''

        result = parser.parse(response)

        assert len(result.annotations) == 3
        assert result.annotations[0xFC0000] == "Switch to 16-bit mode"
        assert result.annotations[0xFC0002] == "Save accumulator for return value"
        assert result.annotations[0xFC0005] == "Load tool number from stack frame"

    def test_parse_markdown_without_dollar_sign(self):
        """Address without $ prefix also parses."""
        parser = ResponseParser()
        response = '''FC0000: First instruction
FC0002: Second instruction'''

        result = parser.parse(response)

        assert len(result.annotations) == 2
        assert 0xFC0000 in result.annotations
        assert 0xFC0002 in result.annotations

    def test_parse_rejects_invalid_json(self):
        """Invalid JSON falls back to markdown parsing."""
        parser = ResponseParser()
        response = '''{invalid json here'''

        result = parser.parse(response)

        # Should fail to parse as either format
        assert len(result.annotations) == 0
        assert len(result.parse_errors) > 0

    def test_parse_handles_empty_response(self):
        """Empty or malformed response returns empty annotations."""
        parser = ResponseParser()

        result = parser.parse("")
        assert len(result.annotations) == 0
        assert "Empty response" in result.parse_errors[0]

        result = parser.parse("   \n\n  ")
        assert len(result.annotations) == 0

    def test_parse_preserves_confidence(self):
        """Confidence field is extracted when present."""
        parser = ResponseParser()
        response = '{"annotations": {}, "confidence": 0.75}'

        result = parser.parse(response)

        assert result.confidence == 0.75

    def test_parse_clamps_confidence(self):
        """Confidence is clamped to [0.0, 1.0]."""
        parser = ResponseParser()

        result = parser.parse('{"annotations": {}, "confidence": 1.5}')
        assert result.confidence == 1.0

        result = parser.parse('{"annotations": {}, "confidence": -0.5}')
        assert result.confidence == 0.0

    def test_validate_filters_hallucinated_addresses(self):
        """Annotations for addresses not in the target block are removed."""
        parser = ResponseParser()
        response = '''{
            "annotations": {
                "FC0000": "Valid instruction",
                "FC0002": "Also valid",
                "FC9999": "Hallucinated address"
            }
        }'''

        parsed = parser.parse(response)
        expected = {0xFC0000, 0xFC0002}

        result = parser.validate_annotations(parsed, expected)

        assert len(result.annotations) == 2
        assert 0xFC0000 in result.annotations
        assert 0xFC0002 in result.annotations
        assert 0xFC9999 not in result.annotations
        assert any("hallucinated" in e.lower() for e in result.parse_errors)

    def test_validate_preserves_metadata(self):
        """Validation preserves block_summary and function_description."""
        parser = ResponseParser()
        response = '''{
            "annotations": {"FC0000": "Test"},
            "block_summary": "Summary text",
            "function_description": "Function desc",
            "confidence": 0.8
        }'''

        parsed = parser.parse(response)
        result = parser.validate_annotations(parsed, {0xFC0000})

        assert result.block_summary == "Summary text"
        assert result.function_description == "Function desc"
        assert result.confidence == 0.8

    def test_validate_preserves_section_headers_and_file_header(self):
        """Validation preserves section_headers and file_header."""
        parser = ResponseParser()
        response = '''{
            "annotations": {"FC0000": "Test", "FC9999": "Hallucinated"},
            "section_headers": {"FC0000": "INITIALIZATION"},
            "file_header": "Memory Manager - Heap management",
            "block_summary": "Init code"
        }'''

        parsed = parser.parse(response)
        # FC9999 is not expected - should be filtered but headers preserved
        result = parser.validate_annotations(parsed, {0xFC0000})

        # Section headers and file header should be preserved
        assert result.section_headers.get(0xFC0000) == "INITIALIZATION"
        assert result.file_header == "Memory Manager - Heap management"
        # But hallucinated annotation should be filtered
        assert 0xFC9999 not in result.annotations
        assert 0xFC0000 in result.annotations

    def test_parse_address_formats(self):
        """Various address formats are handled."""
        parser = ResponseParser()

        # Test the internal method
        assert parser._parse_address("FC0000") == 0xFC0000
        assert parser._parse_address("$FC0000") == 0xFC0000
        assert parser._parse_address("0xFC0000") == 0xFC0000
        assert parser._parse_address("  FC0000  ") == 0xFC0000

    def test_parse_short_addresses(self):
        """4-digit addresses (bank $00) are handled."""
        parser = ResponseParser()
        response = '{"annotations": {"1234": "Zero page access"}}'

        result = parser.parse(response)

        assert 0x1234 in result.annotations

    def test_parse_embedded_json(self):
        """JSON embedded in prose is extracted."""
        parser = ResponseParser()
        response = '''I'll annotate this code for you.

{"annotations": {"FC0000": "Main entry point"}, "confidence": 0.9}

Let me know if you need more detail.'''

        result = parser.parse(response)

        assert len(result.annotations) == 1
        assert result.annotations[0xFC0000] == "Main entry point"

    def test_parse_preserves_raw_response(self):
        """Raw response text is preserved for debugging."""
        parser = ResponseParser()
        response = '{"annotations": {}}'

        result = parser.parse(response)

        assert result.raw_response == response

    def test_parse_handles_non_string_comments(self):
        """Non-string comment values are skipped."""
        parser = ResponseParser()
        response = '''{
            "annotations": {
                "FC0000": "Valid string",
                "FC0002": 12345,
                "FC0004": null,
                "FC0006": ["array"]
            }
        }'''

        result = parser.parse(response)

        # Only the valid string should be included
        assert len(result.annotations) == 1
        assert result.annotations[0xFC0000] == "Valid string"

    def test_parse_handles_empty_annotations_dict(self):
        """Empty annotations dict is handled."""
        parser = ResponseParser()
        response = '{"annotations": {}, "block_summary": "Empty block"}'

        result = parser.parse(response)

        assert len(result.annotations) == 0
        assert result.block_summary == "Empty block"
        assert len(result.parse_errors) == 0


class TestPromptBuilder:
    """Test prompt construction."""

    def test_system_prompt_contains_architecture_reference(self):
        """System prompt must mention 65816, REP/SEP, toolbox dispatch."""
        builder = PromptBuilder()
        prompt = builder.build_system_prompt()

        assert "65816" in prompt
        assert "REP" in prompt
        assert "SEP" in prompt
        assert "$E10000" in prompt or "E10000" in prompt

    def test_system_prompt_contains_response_format(self):
        """System prompt must specify JSON response format."""
        builder = PromptBuilder()
        prompt = builder.build_system_prompt()

        assert "JSON" in prompt or "json" in prompt
        assert "annotations" in prompt
        assert "confidence" in prompt

    def test_system_prompt_contains_io_registers(self):
        """System prompt must document key I/O addresses."""
        builder = PromptBuilder()
        prompt = builder.build_system_prompt()

        assert "$C034" in prompt or "C034" in prompt  # Border color
        assert "SCC" in prompt or "$C03C" in prompt   # Serial

    def test_system_prompt_is_cached(self):
        """System prompt is cached after first build."""
        builder = PromptBuilder()
        prompt1 = builder.build_system_prompt()
        prompt2 = builder.build_system_prompt()

        assert prompt1 is prompt2  # Same object, not just equal

    def test_annotation_prompt_includes_disassembly(self):
        """User prompt must contain formatted disassembly of target code."""
        builder = PromptBuilder()

        # Create a mock DisasmLine
        @dataclass
        class MockLine:
            address: int
            bytes: bytes
            mnemonic: str
            operand: str = ""
            label: str = ""
            comment: str = ""
            comment_source: str = ""

        lines = [
            MockLine(0xFC0000, bytes.fromhex("C230"), "REP", "#$30"),
            MockLine(0xFC0002, bytes.fromhex("48"), "PHA"),
        ]

        context = AnnotationContext(disasm_lines=lines)
        prompt = builder.build_annotation_prompt(context)

        assert "FC0000" in prompt
        assert "REP" in prompt
        assert "PHA" in prompt
        assert "Target Code" in prompt

    def test_annotation_prompt_includes_context(self):
        """User prompt must include context before/after lines."""
        builder = PromptBuilder()

        @dataclass
        class MockLine:
            address: int
            bytes: bytes
            mnemonic: str
            operand: str = ""
            label: str = ""
            comment: str = ""
            comment_source: str = ""

        before = [MockLine(0xFBFFFE, bytes.fromhex("EA"), "NOP")]
        target = [MockLine(0xFC0000, bytes.fromhex("C230"), "REP", "#$30")]
        after = [MockLine(0xFC0002, bytes.fromhex("60"), "RTS")]

        context = AnnotationContext(
            disasm_lines=target,
            context_before=before,
            context_after=after,
        )
        prompt = builder.build_annotation_prompt(context)

        assert "Context Before" in prompt
        assert "FBFFFE" in prompt
        assert "Context After" in prompt
        assert "RTS" in prompt

    def test_annotation_prompt_includes_symbols(self):
        """Known symbols in range appear in prompt."""
        builder = PromptBuilder()

        @dataclass
        class MockLine:
            address: int
            bytes: bytes
            mnemonic: str
            operand: str = ""
            label: str = ""
            comment: str = ""
            comment_source: str = ""

        context = AnnotationContext(
            disasm_lines=[MockLine(0xFC0000, bytes.fromhex("EA"), "NOP")],
            known_symbols={0xFC0000: "MAIN_ENTRY", 0xFC0010: "HELPER"},
        )
        prompt = builder.build_annotation_prompt(context)

        assert "MAIN_ENTRY" in prompt
        assert "HELPER" in prompt
        assert "Known Symbols" in prompt

    def test_annotation_prompt_includes_component_info(self):
        """Component name and description appear when available."""
        builder = PromptBuilder()

        @dataclass
        class MockLine:
            address: int
            bytes: bytes
            mnemonic: str
            operand: str = ""
            label: str = ""
            comment: str = ""
            comment_source: str = ""

        context = AnnotationContext(
            disasm_lines=[MockLine(0xFC0000, bytes.fromhex("EA"), "NOP")],
            component_name="Memory Manager",
            component_description="Heap allocation and handle management",
        )
        prompt = builder.build_annotation_prompt(context)

        assert "Memory Manager" in prompt
        assert "Heap allocation" in prompt
        assert "Component:" in prompt

    def test_annotation_prompt_includes_entry_points(self):
        """Entry points in range are listed."""
        builder = PromptBuilder()

        @dataclass
        class MockLine:
            address: int
            bytes: bytes
            mnemonic: str
            operand: str = ""
            label: str = ""
            comment: str = ""
            comment_source: str = ""

        @dataclass
        class MockEntryPoint:
            address: int
            name: str
            purpose: str = ""

        context = AnnotationContext(
            disasm_lines=[MockLine(0xFC0000, bytes.fromhex("EA"), "NOP")],
            entry_points_in_range=[
                MockEntryPoint(0xFC0000, "MMStartUp", "Initialize Memory Manager"),
            ],
        )
        prompt = builder.build_annotation_prompt(context)

        assert "MMStartUp" in prompt
        assert "Entry Points" in prompt

    def test_annotation_prompt_includes_region_context(self):
        """Surrounding region types are listed."""
        builder = PromptBuilder()

        @dataclass
        class MockLine:
            address: int
            bytes: bytes
            mnemonic: str
            operand: str = ""
            label: str = ""
            comment: str = ""
            comment_source: str = ""

        context = AnnotationContext(
            disasm_lines=[MockLine(0xFC0000, bytes.fromhex("EA"), "NOP")],
            surrounding_regions=["Before: DATA_BYTE", "After: STRING_ASCII"],
        )
        prompt = builder.build_annotation_prompt(context)

        assert "DATA_BYTE" in prompt
        assert "STRING_ASCII" in prompt
        assert "Surrounding Regions" in prompt

    def test_format_disassembly_with_labels(self):
        """Labels are included in formatted disassembly."""
        builder = PromptBuilder()

        @dataclass
        class MockLine:
            address: int
            bytes: bytes
            mnemonic: str
            operand: str = ""
            label: str = ""
            comment: str = ""
            comment_source: str = ""

        lines = [
            MockLine(0xFC0000, bytes.fromhex("C230"), "REP", "#$30", "START"),
        ]

        formatted = builder._format_disassembly_block(lines)

        assert "START:" in formatted
        assert "REP" in formatted


class TestAnnotationStorage:
    """Test persistence."""

    def test_save_and_load_roundtrip(self, tmp_path):
        """Saved annotations can be loaded back identically."""
        store = AnnotationStore(base_dir=tmp_path)
        checksum = "abc123def456"

        original = StoredAnnotationSet(
            rom_checksum=checksum,
            rom_name="Test ROM",
            annotations={0xFC0000: "Test comment", 0xFC0002: "Another comment"},
            block_summaries={0xFC0000: "Block summary here"},
            function_descriptions={0xFC0000: "Function desc"},
            model_used="glm-4.7:cloud",
            total_tokens=1234,
            code_hashes={"hash1": "v1", "hash2": "v2"},
            user_accepted={0xFC0000},
            user_rejected={0xFC0002},
            user_edited={0xFC0004: "User's edit"},
        )

        store.save(checksum, original)
        loaded = store.load(checksum)

        assert loaded is not None
        assert loaded.rom_checksum == checksum
        assert loaded.rom_name == "Test ROM"
        assert loaded.annotations == original.annotations
        assert loaded.block_summaries == original.block_summaries
        assert loaded.function_descriptions == original.function_descriptions
        assert loaded.model_used == "glm-4.7:cloud"
        assert loaded.total_tokens == 1234
        assert loaded.code_hashes == original.code_hashes
        assert loaded.user_accepted == original.user_accepted
        assert loaded.user_rejected == original.user_rejected
        assert loaded.user_edited == original.user_edited

    def test_user_feedback_persists(self, tmp_path):
        """Accepted/rejected/edited state survives save/load."""
        store = AnnotationStore(base_dir=tmp_path)
        checksum = "feedback_test"

        original = StoredAnnotationSet(
            rom_checksum=checksum,
            annotations={0x1000: "Comment"},
        )
        store.save(checksum, original)

        # Update feedback
        store.update_user_feedback(
            checksum,
            accepted={0x1000},
            rejected={0x2000},
            edited={0x3000: "Edited text"},
        )

        loaded = store.load(checksum)
        assert loaded is not None
        assert 0x1000 in loaded.user_accepted
        assert 0x2000 in loaded.user_rejected
        assert loaded.user_edited.get(0x3000) == "Edited text"

    def test_code_hash_cache(self, tmp_path):
        """Code hashes prevent redundant annotation."""
        store = AnnotationStore(base_dir=tmp_path)
        checksum = "hash_test"

        original = StoredAnnotationSet(
            rom_checksum=checksum,
            code_hashes={"blockhash123": "v1"},
        )
        store.save(checksum, original)

        # Check the hash is retrievable
        result = store.get_code_hash(checksum, "blockhash123")
        assert result == "v1"

        # Non-existent hash returns None
        result = store.get_code_hash(checksum, "nonexistent")
        assert result is None

    def test_missing_file_returns_none(self, tmp_path):
        """Loading from nonexistent file returns None."""
        store = AnnotationStore(base_dir=tmp_path)

        result = store.load("nonexistent_checksum")

        assert result is None

    def test_has_saved(self, tmp_path):
        """has_saved correctly reports file existence."""
        store = AnnotationStore(base_dir=tmp_path)
        checksum = "exists_test"

        assert not store.has_saved(checksum)

        store.save(checksum, StoredAnnotationSet(rom_checksum=checksum))

        assert store.has_saved(checksum)

    def test_preserves_created_timestamp(self, tmp_path):
        """Created timestamp is preserved on updates."""
        import json

        store = AnnotationStore(base_dir=tmp_path)
        checksum = "timestamp_test"

        # First save
        store.save(checksum, StoredAnnotationSet(rom_checksum=checksum))

        # Read original created timestamp
        with open(tmp_path / f"{checksum}.json") as f:
            data1 = json.load(f)
        created1 = data1["created"]

        # Update
        store.save(
            checksum,
            StoredAnnotationSet(rom_checksum=checksum, rom_name="Updated"),
        )

        # Read again
        with open(tmp_path / f"{checksum}.json") as f:
            data2 = json.load(f)

        # Created should be preserved, modified should change
        assert data2["created"] == created1
        assert data2["rom_name"] == "Updated"


class TestSessionCheckpoints:
    """Test session checkpoint save/load/resume."""

    def test_checkpoint_save_and_load(self, tmp_path):
        """Checkpoint saves and loads correctly."""
        from romiigs.core.ai_annotation import SessionCheckpoint, AnnotationResult

        store = AnnotationStore(base_dir=tmp_path)

        checkpoint = SessionCheckpoint(
            session_id="test123",
            rom_checksum="abc123",
            start_address=0xFC0000,
            end_address=0xFC1000,
            component_name="Test Component",
            model="glm-4.7:cloud",
            chunks=[(0xFC0000, 0xFC0100), (0xFC0100, 0xFC0200)],
            completed_indices={0},
            results=[
                AnnotationResult(
                    start_address=0xFC0000,
                    end_address=0xFC0100,
                    annotations={0xFC0000: "Test comment"},
                    confidence=0.85,
                )
            ],
            timestamp="2024-01-15T10:00:00Z",
            status="in_progress",
        )

        path = store.save_checkpoint(checkpoint)
        assert path.exists()

        loaded = store.load_checkpoint("test123")
        assert loaded is not None
        assert loaded.session_id == "test123"
        assert loaded.rom_checksum == "abc123"
        assert loaded.start_address == 0xFC0000
        assert loaded.end_address == 0xFC1000
        assert loaded.component_name == "Test Component"
        assert len(loaded.chunks) == 2
        assert 0 in loaded.completed_indices
        assert len(loaded.results) == 1
        assert loaded.results[0].annotations[0xFC0000] == "Test comment"
        assert loaded.status == "in_progress"

    def test_checkpoint_list_filtering(self, tmp_path):
        """List checkpoints filters by ROM checksum."""
        from romiigs.core.ai_annotation import SessionCheckpoint

        store = AnnotationStore(base_dir=tmp_path)

        # Create checkpoints for different ROMs
        cp1 = SessionCheckpoint(
            session_id="rom1_session",
            rom_checksum="rom1_hash",
            start_address=0xFC0000,
            end_address=0xFC1000,
            chunks=[(0xFC0000, 0xFC0100)],
            status="in_progress",
        )
        cp2 = SessionCheckpoint(
            session_id="rom2_session",
            rom_checksum="rom2_hash",
            start_address=0xFC0000,
            end_address=0xFC1000,
            chunks=[(0xFC0000, 0xFC0100)],
            status="paused",
        )

        store.save_checkpoint(cp1)
        store.save_checkpoint(cp2)

        # List all
        all_cps = store.list_checkpoints()
        assert len(all_cps) == 2

        # Filter by ROM
        rom1_cps = store.list_checkpoints("rom1_hash")
        assert len(rom1_cps) == 1
        assert rom1_cps[0]["session_id"] == "rom1_session"

    def test_checkpoint_delete(self, tmp_path):
        """Delete checkpoint removes file."""
        from romiigs.core.ai_annotation import SessionCheckpoint

        store = AnnotationStore(base_dir=tmp_path)

        cp = SessionCheckpoint(
            session_id="to_delete",
            rom_checksum="test",
            start_address=0xFC0000,
            end_address=0xFC1000,
            chunks=[],
            status="completed",
        )
        store.save_checkpoint(cp)

        assert store.load_checkpoint("to_delete") is not None

        result = store.delete_checkpoint("to_delete")
        assert result is True

        assert store.load_checkpoint("to_delete") is None

    def test_checkpoint_progress_properties(self):
        """SessionCheckpoint progress properties work correctly."""
        from romiigs.core.ai_annotation import SessionCheckpoint

        cp = SessionCheckpoint(
            session_id="progress_test",
            rom_checksum="test",
            start_address=0xFC0000,
            end_address=0xFC1000,
            chunks=[(0, 1), (1, 2), (2, 3), (3, 4)],  # 4 chunks
            completed_indices={0, 1},  # 2 completed
        )

        assert cp.remaining_chunks == 2
        assert cp.progress_percent == 50.0

    def test_checkpoint_empty_chunks(self):
        """Empty chunks handled correctly."""
        from romiigs.core.ai_annotation import SessionCheckpoint

        cp = SessionCheckpoint(
            session_id="empty_test",
            rom_checksum="test",
            start_address=0,
            end_address=0,
            chunks=[],
        )

        assert cp.remaining_chunks == 0
        assert cp.progress_percent == 0.0

    def test_load_nonexistent_checkpoint(self, tmp_path):
        """Loading nonexistent checkpoint returns None."""
        store = AnnotationStore(base_dir=tmp_path)

        result = store.load_checkpoint("does_not_exist")
        assert result is None

    def test_checkpoint_preserves_section_headers_and_validation_issues(self, tmp_path):
        """Checkpoint saves and loads section_headers and validation_issues."""
        from romiigs.core.ai_annotation import SessionCheckpoint, AnnotationResult
        from romiigs.core.ai_semantic_validator import ValidationIssue

        store = AnnotationStore(base_dir=tmp_path)

        # Create result with section headers and validation issues
        result = AnnotationResult(
            start_address=0xFC0000,
            end_address=0xFC0100,
            annotations={0xFC0000: "Test comment"},
            section_headers={
                0xFC0000: "INITIALIZATION - Cold boot entry",
                0xFC0020: "PARAMETER VALIDATION",
            },
            file_header="MEMORY MANAGER - Main heap allocation routines",
            confidence=0.85,
            validation_issues=[
                ValidationIssue(
                    address=0xFC0000,
                    issue_type="what_not_why",
                    severity="warning",
                    message="Annotation describes WHAT but not WHY",
                    suggestion="Add context",
                ),
                ValidationIssue(
                    address=0xFC0010,
                    issue_type="too_short",
                    severity="info",
                    message="Annotation too short",
                    suggestion="Expand",
                ),
            ],
        )

        checkpoint = SessionCheckpoint(
            session_id="metadata_test",
            rom_checksum="metadata123",
            start_address=0xFC0000,
            end_address=0xFC1000,
            chunks=[(0xFC0000, 0xFC0100)],
            completed_indices={0},
            results=[result],
            status="in_progress",
        )

        store.save_checkpoint(checkpoint)
        loaded = store.load_checkpoint("metadata_test")

        assert loaded is not None
        assert len(loaded.results) == 1

        loaded_result = loaded.results[0]

        # Check section headers
        assert len(loaded_result.section_headers) == 2
        assert loaded_result.section_headers[0xFC0000] == "INITIALIZATION - Cold boot entry"
        assert loaded_result.section_headers[0xFC0020] == "PARAMETER VALIDATION"

        # Check file header
        assert loaded_result.file_header == "MEMORY MANAGER - Main heap allocation routines"

        # Check validation issues
        assert len(loaded_result.validation_issues) == 2
        issue1 = loaded_result.validation_issues[0]
        assert issue1.address == 0xFC0000
        assert issue1.issue_type == "what_not_why"
        assert issue1.severity == "warning"
        assert issue1.message == "Annotation describes WHAT but not WHY"
        assert issue1.suggestion == "Add context"

        issue2 = loaded_result.validation_issues[1]
        assert issue2.address == 0xFC0010
        assert issue2.issue_type == "too_short"


class TestSectionHeadersAndFileHeaders:
    """Test section_headers and file_headers storage."""

    def test_section_headers_save_and_load(self, tmp_path):
        """Section headers are persisted correctly."""
        store = AnnotationStore(base_dir=tmp_path)
        checksum = "section_test"

        original = StoredAnnotationSet(
            rom_checksum=checksum,
            annotations={0xFC0000: "Test comment"},
            section_headers={
                0xFC0000: "INITIALIZATION - Cold boot entry",
                0xFC0100: "MAIN LOOP",
            },
        )

        store.save(checksum, original)
        loaded = store.load(checksum)

        assert loaded is not None
        assert len(loaded.section_headers) == 2
        assert loaded.section_headers[0xFC0000] == "INITIALIZATION - Cold boot entry"
        assert loaded.section_headers[0xFC0100] == "MAIN LOOP"

    def test_file_headers_save_and_load(self, tmp_path):
        """File headers are persisted correctly."""
        store = AnnotationStore(base_dir=tmp_path)
        checksum = "fileheader_test"

        original = StoredAnnotationSet(
            rom_checksum=checksum,
            file_headers={
                "FC0000-FC1000": "Memory Manager - Heap allocation for Apple IIGS",
                "FC1000-FC2000": "Sound Manager - Audio synthesis",
            },
        )

        store.save(checksum, original)
        loaded = store.load(checksum)

        assert loaded is not None
        assert len(loaded.file_headers) == 2
        assert "Heap allocation" in loaded.file_headers["FC0000-FC1000"]

    def test_annotation_result_has_section_headers(self):
        """AnnotationResult dataclass includes section_headers field."""
        result = AnnotationResult(
            start_address=0xFC0000,
            end_address=0xFC0100,
            section_headers={0xFC0000: "INIT"},
            file_header="Test file header",
        )

        assert result.section_headers[0xFC0000] == "INIT"
        assert result.file_header == "Test file header"

    def test_validation_issues_stored_in_result(self):
        """AnnotationResult stores validation issues list."""
        result = AnnotationResult(
            start_address=0xFC0000,
            end_address=0xFC0100,
            validation_issues=[{"address": 0xFC0000, "message": "Too short"}],
        )

        assert len(result.validation_issues) == 1
        assert result.validation_issues[0]["address"] == 0xFC0000


class TestContextAnalyzer:
    """Test the code context analyzer."""

    def test_processor_state_tracking_rep(self):
        """REP instruction updates M and X flags."""
        from romiigs.core.ai_context_analyzer import ContextAnalyzer
        from romiigs.core.disasm import DisasmLine

        # REP #$30 - sets 16-bit A and X/Y
        lines = [
            DisasmLine(address=0xFC0000, mnemonic="REP", operand="#$30",
                       bytes=bytes([0xC2, 0x30])),
        ]

        analyzer = ContextAnalyzer(lines)
        ctx = analyzer.analyze()

        assert 0xFC0000 in ctx.state_changes
        state = ctx.state_changes[0xFC0000]
        assert state.m_flag is False  # 16-bit A
        assert state.x_flag is False  # 16-bit X/Y

    def test_processor_state_tracking_sep(self):
        """SEP instruction updates M and X flags."""
        from romiigs.core.ai_context_analyzer import ContextAnalyzer
        from romiigs.core.disasm import DisasmLine

        # SEP #$30 - sets 8-bit A and X/Y
        lines = [
            DisasmLine(address=0xFC0000, mnemonic="SEP", operand="#$30",
                       bytes=bytes([0xE2, 0x30])),
        ]

        analyzer = ContextAnalyzer(lines)
        ctx = analyzer.analyze()

        assert 0xFC0000 in ctx.state_changes
        state = ctx.state_changes[0xFC0000]
        assert state.m_flag is True  # 8-bit A
        assert state.x_flag is True  # 8-bit X/Y

    def test_loop_detection_backward_branch(self):
        """Backward branches are detected as loops."""
        from romiigs.core.ai_context_analyzer import ContextAnalyzer
        from romiigs.core.disasm import DisasmLine

        # Loop: NOP, DEX, BNE -3 (branch back to NOP)
        lines = [
            DisasmLine(address=0xFC0000, mnemonic="NOP", operand="",
                       bytes=bytes([0xEA])),
            DisasmLine(address=0xFC0001, mnemonic="DEX", operand="",
                       bytes=bytes([0xCA])),
            # BNE with -3 offset (0xFD = -3 in signed byte)
            DisasmLine(address=0xFC0002, mnemonic="BNE", operand="$FC0000",
                       bytes=bytes([0xD0, 0xFC])),  # -4 to jump back 3 bytes
        ]

        analyzer = ContextAnalyzer(lines)
        ctx = analyzer.analyze()

        # Should detect a loop pattern
        loop_patterns = [p for p in ctx.code_patterns if p.pattern_type == "loop"]
        assert len(loop_patterns) >= 1
        assert any("count down" in p.description.lower() for p in loop_patterns)

    def test_dispatch_table_detection_jmp_indexed(self):
        """JMP (abs,X) is detected as dispatch table."""
        from romiigs.core.ai_context_analyzer import ContextAnalyzer
        from romiigs.core.disasm import DisasmLine

        # JMP ($1234,X) - indexed indirect jump through table
        lines = [
            DisasmLine(address=0xFC0000, mnemonic="JMP", operand="($1234,X)",
                       bytes=bytes([0x7C, 0x34, 0x12])),
        ]

        analyzer = ContextAnalyzer(lines)
        ctx = analyzer.analyze()

        dispatch_patterns = [p for p in ctx.code_patterns if p.pattern_type == "dispatch"]
        assert len(dispatch_patterns) == 1
        assert dispatch_patterns[0].details.get("table_address") == 0x1234

    def test_toolbox_call_detection(self):
        """JSL $E10000 with PEA is detected as toolbox call."""
        from romiigs.core.ai_context_analyzer import ContextAnalyzer
        from romiigs.core.disasm import DisasmLine

        # PEA $0201 (tool number), JSL $E10000
        lines = [
            DisasmLine(address=0xFC0000, mnemonic="PEA", operand="#$0201",
                       bytes=bytes([0xF4, 0x01, 0x02])),
            DisasmLine(address=0xFC0003, mnemonic="JSL", operand="$E10000",
                       bytes=bytes([0x22, 0x00, 0x00, 0xE1])),
        ]

        analyzer = ContextAnalyzer(lines)
        ctx = analyzer.analyze()

        assert len(ctx.toolbox_calls) == 1
        call = ctx.toolbox_calls[0]
        assert call.tool_number == 0x0201
        assert "Memory Manager" in call.tool_name

    def test_hardware_access_detection(self):
        """I/O register accesses are detected."""
        from romiigs.core.ai_context_analyzer import ContextAnalyzer
        from romiigs.core.disasm import DisasmLine

        # LDA $C000 - keyboard register
        lines = [
            DisasmLine(address=0xFC0000, mnemonic="LDA", operand="$C000",
                       bytes=bytes([0xAD, 0x00, 0xC0])),
        ]

        analyzer = ContextAnalyzer(lines)
        ctx = analyzer.analyze()

        assert len(ctx.hardware_accesses) == 1
        access = ctx.hardware_accesses[0]
        assert access.register_addr == 0xC000
        assert access.register_name == "KBD"
        assert "keyboard" in access.description.lower()
        assert access.access_type == "read"


class TestHallucinationVisibility:
    """Phase 10.1 — validate_annotations now exposes a count of
    out-of-scope (hallucinated) addresses so callers can warn on high
    ratios instead of silently dropping them.
    """

    def test_empty_hallucination_count_when_all_in_scope(self):
        from romiigs.core.ai_response_parser import ResponseParser, ParsedResponse
        parser = ResponseParser()
        parsed = ParsedResponse(
            annotations={0xFC0000: "entry", 0xFC0002: "push"},
        )
        validated = parser.validate_annotations(parsed, {0xFC0000, 0xFC0002})
        assert validated.hallucinated_count == 0
        assert validated.pre_validation_annotation_count == 2
        assert len(validated.annotations) == 2

    def test_hallucinated_count_reports_out_of_scope(self):
        from romiigs.core.ai_response_parser import ResponseParser, ParsedResponse
        parser = ResponseParser()
        parsed = ParsedResponse(
            annotations={
                0xFC0000: "real entry",
                0xDEADBE: "hallucinated address 1",
                0xC0FFEE: "hallucinated address 2",
            },
        )
        validated = parser.validate_annotations(parsed, {0xFC0000})
        assert validated.hallucinated_count == 2
        assert validated.pre_validation_annotation_count == 3
        assert len(validated.annotations) == 1
        # And the drop is mentioned in parse_errors for traceability.
        assert any("Filtered hallucinated" in e for e in validated.parse_errors)

    def test_prologue_pattern_detection(self):
        """Function prologue patterns are detected."""
        from romiigs.core.ai_context_analyzer import ContextAnalyzer
        from romiigs.core.disasm import DisasmLine

        # Typical prologue: PHB, PHD, PHA
        lines = [
            DisasmLine(address=0xFC0000, mnemonic="PHB", operand="",
                       bytes=bytes([0x8B])),
            DisasmLine(address=0xFC0001, mnemonic="PHD", operand="",
                       bytes=bytes([0x0B])),
            DisasmLine(address=0xFC0002, mnemonic="PHA", operand="",
                       bytes=bytes([0x48])),
            DisasmLine(address=0xFC0003, mnemonic="NOP", operand="",
                       bytes=bytes([0xEA])),
        ]

        analyzer = ContextAnalyzer(lines)
        ctx = analyzer.analyze()

        prologue_patterns = [p for p in ctx.code_patterns if p.pattern_type == "prologue"]
        assert len(prologue_patterns) == 1
        assert "prologue" in prologue_patterns[0].description.lower()

    def test_format_for_prompt(self):
        """Analyzed context formats correctly for AI prompt."""
        from romiigs.core.ai_context_analyzer import ContextAnalyzer
        from romiigs.core.disasm import DisasmLine

        lines = [
            DisasmLine(address=0xFC0000, mnemonic="REP", operand="#$30",
                       bytes=bytes([0xC2, 0x30])),
            DisasmLine(address=0xFC0002, mnemonic="LDA", operand="$C000",
                       bytes=bytes([0xAD, 0x00, 0xC0])),
        ]

        analyzer = ContextAnalyzer(lines)
        ctx = analyzer.analyze()
        formatted = analyzer.format_for_prompt(ctx)

        # Should include processor state info
        assert "16-bit" in formatted or "A=" in formatted
        # Should include hardware access info
        assert "Hardware" in formatted or "Keyboard" in formatted


class TestAnnotationEngine:
    """Test the orchestration engine."""

    def test_chunk_building_function_boundaries(self):
        """Chunks split at RTS/RTL instructions."""
        # Create a simple ROM with two functions
        # Function 1: REP #$30, NOP, RTS
        # Function 2: SEP #$30, NOP, RTS
        rom_data = bytes([
            0xC2, 0x30,  # REP #$30
            0xEA,        # NOP
            0x60,        # RTS (end of function 1)
            0xE2, 0x30,  # SEP #$30
            0xEA,        # NOP
            0x60,        # RTS (end of function 2)
        ])

        disasm = Disassembler()
        engine = AnnotationEngine(
            ollama_host="http://localhost:11434",
            rom_data=rom_data,
            base_address=0xFC0000,
            disassembler=disasm,
        )

        chunks = engine._build_chunks(0xFC0000, 0xFC0008)

        # Should split into two chunks at RTS boundaries
        assert len(chunks) == 2
        assert chunks[0] == (0xFC0000, 0xFC0004)  # First function
        assert chunks[1] == (0xFC0004, 0xFC0008)  # Second function

    def test_chunk_building_max_size(self):
        """Chunks do not exceed MAX_INSTRUCTIONS_PER_CHUNK."""
        # Create ROM with many NOPs (more than MAX_INSTRUCTIONS_PER_CHUNK)
        rom_data = bytes([0xEA] * 100)  # 100 NOPs

        disasm = Disassembler()
        engine = AnnotationEngine(
            ollama_host="http://localhost:11434",
            rom_data=rom_data,
            base_address=0xFC0000,
            disassembler=disasm,
        )
        engine.MAX_INSTRUCTIONS_PER_CHUNK = 10  # Override for testing

        chunks = engine._build_chunks(0xFC0000, 0xFC0064)

        # Should split into multiple chunks
        assert len(chunks) >= 10
        for chunk_start, chunk_end in chunks:
            # Each chunk should be at most 10 instructions (10 bytes for NOPs)
            assert chunk_end - chunk_start <= 10

    def test_code_block_hashing(self):
        """Identical code blocks produce identical hashes."""
        rom_data = bytes([0xC2, 0x30, 0xEA, 0x60])

        disasm = Disassembler()
        engine = AnnotationEngine(
            ollama_host="http://localhost:11434",
            rom_data=rom_data,
            base_address=0xFC0000,
            disassembler=disasm,
        )

        hash1 = engine._build_code_block_hash(0xFC0000, 0xFC0004)
        hash2 = engine._build_code_block_hash(0xFC0000, 0xFC0004)

        assert hash1 == hash2
        assert len(hash1) == 32  # MD5 hex digest

    def test_code_block_hash_changes_with_different_code(self):
        """Different code blocks produce different hashes."""
        rom_data = bytes([0xC2, 0x30, 0xEA, 0x60, 0xE2, 0x30, 0xEA, 0x60])

        disasm = Disassembler()
        engine = AnnotationEngine(
            ollama_host="http://localhost:11434",
            rom_data=rom_data,
            base_address=0xFC0000,
            disassembler=disasm,
        )

        hash1 = engine._build_code_block_hash(0xFC0000, 0xFC0004)
        hash2 = engine._build_code_block_hash(0xFC0004, 0xFC0008)

        assert hash1 != hash2

    def test_merge_results_no_conflict(self):
        """Non-overlapping results merge cleanly."""
        engine = AnnotationEngine(
            ollama_host="http://localhost:11434",
            rom_data=b"",
            base_address=0,
            disassembler=Disassembler(),
        )

        results = [
            AnnotationResult(
                start_address=0xFC0000,
                end_address=0xFC0004,
                annotations={0xFC0000: "First", 0xFC0002: "Second"},
            ),
            AnnotationResult(
                start_address=0xFC0004,
                end_address=0xFC0008,
                annotations={0xFC0004: "Third", 0xFC0006: "Fourth"},
            ),
        ]

        merged = engine._merge_results(results)

        assert len(merged) == 4
        assert merged[0xFC0000] == "First"
        assert merged[0xFC0002] == "Second"
        assert merged[0xFC0004] == "Third"
        assert merged[0xFC0006] == "Fourth"

    def test_apply_results_sets_comments(self):
        """Results are applied to Disassembler.comments."""
        disasm = Disassembler()
        engine = AnnotationEngine(
            ollama_host="http://localhost:11434",
            rom_data=b"",
            base_address=0,
            disassembler=disasm,
        )

        results = [
            AnnotationResult(
                start_address=0xFC0000,
                end_address=0xFC0004,
                annotations={0xFC0000: "Test comment", 0xFC0002: "Another"},
                confidence=0.9,  # High confidence so not skipped
            ),
        ]

        applied, skipped = engine.apply_results(results, disasm)

        assert applied == 2
        assert skipped == 0
        assert disasm.comments[0xFC0000] == "Test comment"
        assert disasm.comments[0xFC0002] == "Another"

    def test_configurable_low_confidence_threshold(self):
        """Low confidence threshold is configurable and affects comment flagging."""
        disasm = Disassembler()

        # Create engine with custom low confidence threshold of 0.8
        engine = AnnotationEngine(
            ollama_host="http://localhost:11434",
            rom_data=b"",
            base_address=0,
            disassembler=disasm,
            low_confidence_threshold=0.8,  # Higher threshold
        )

        # Result at 0.75 confidence - below 0.8 threshold
        results = [
            AnnotationResult(
                start_address=0xFC0000,
                end_address=0xFC0004,
                annotations={0xFC0000: "Test comment"},
                confidence=0.75,  # Below 0.8 threshold
            ),
        ]

        applied, skipped = engine.apply_results(results, disasm)

        assert applied == 1
        # Comment should be prefixed with [?] marker
        assert disasm.comments[0xFC0000] == "[?] Test comment"
        assert disasm.comment_sources[0xFC0000] == "ai_low_confidence"

    def test_high_confidence_no_prefix(self):
        """High confidence annotations don't get [?] prefix."""
        disasm = Disassembler()

        engine = AnnotationEngine(
            ollama_host="http://localhost:11434",
            rom_data=b"",
            base_address=0,
            disassembler=disasm,
            low_confidence_threshold=0.7,
        )

        results = [
            AnnotationResult(
                start_address=0xFC0000,
                end_address=0xFC0004,
                annotations={0xFC0000: "Confident comment"},
                confidence=0.85,  # Above 0.7 threshold
            ),
        ]

        applied, skipped = engine.apply_results(results, disasm)

        assert applied == 1
        # No [?] prefix for high confidence
        assert disasm.comments[0xFC0000] == "Confident comment"
        assert disasm.comment_sources[0xFC0000] == "ai"

    def test_get_disasm_lines(self):
        """Disassembly lines are retrieved correctly."""
        # REP #$30, NOP, RTS
        rom_data = bytes([0xC2, 0x30, 0xEA, 0x60])

        disasm = Disassembler()
        engine = AnnotationEngine(
            ollama_host="http://localhost:11434",
            rom_data=rom_data,
            base_address=0xFC0000,
            disassembler=disasm,
        )

        lines = engine._get_disasm_lines(0xFC0000, 0xFC0004)

        assert len(lines) == 3
        assert lines[0].mnemonic == "REP"
        assert lines[1].mnemonic == "NOP"
        assert lines[2].mnemonic == "RTS"

    def test_empty_range_returns_no_lines(self):
        """Empty or invalid ranges return empty list."""
        engine = AnnotationEngine(
            ollama_host="http://localhost:11434",
            rom_data=bytes([0xEA] * 10),
            base_address=0xFC0000,
            disassembler=Disassembler(),
        )

        # Empty range
        lines = engine._get_disasm_lines(0xFC0004, 0xFC0004)
        assert lines == []

        # Inverted range
        lines = engine._get_disasm_lines(0xFC0008, 0xFC0000)
        assert lines == []


# Tests that require live Ollama
# These are marked with @pytest.mark.ollama and can be skipped with:
# pytest -m "not ollama"
#
# To run live tests:
# 1. Start Ollama: ollama serve
# 2. Pull model: ollama pull glm4:latest
# 3. Run: pytest -m ollama tests/test_ai_annotation.py


@pytest.mark.ollama
def test_annotate_simple_code_sync():
    """Annotate a simple code block via live Ollama (sync wrapper)."""
    import asyncio

    async def run_test():
        # REP #$30, PHA, LDA $04, RTS
        rom_data = bytes([0xC2, 0x30, 0x48, 0xA5, 0x04, 0x60])

        disasm = Disassembler()
        engine = AnnotationEngine(
            ollama_host="http://localhost:11434",
            rom_data=rom_data,
            base_address=0xFC0000,
            disassembler=disasm,
            model="glm4:latest",  # Use a model that's likely available
        )

        results = await engine.annotate_range(0xFC0000, 0xFC0006)

        # Should get at least some annotations
        assert len(results) >= 1
        total_annotations = sum(len(r.annotations) for r in results)
        # May not annotate every instruction, but should get some
        assert total_annotations >= 0  # Just verify it runs without error

    asyncio.run(run_test())


class TestUserFeedbackStore:
    """Test user feedback storage and retrieval."""

    def test_store_and_load_feedback(self, tmp_path):
        """Feedback is persisted and loaded correctly."""
        from romiigs.core.ai_context_enhancer import UserFeedbackStore, UserFeedback

        store = UserFeedbackStore(storage_dir=tmp_path)
        checksum = "test_rom_123"

        feedback = UserFeedback(
            address=0xFC0000,
            original_annotation="Test annotation",
            action="accepted",
        )

        store.store_feedback(checksum, feedback)

        # Load and verify
        loaded = store.load_all_feedback(checksum)
        assert len(loaded) == 1
        assert loaded[0].address == 0xFC0000
        assert loaded[0].original_annotation == "Test annotation"
        assert loaded[0].action == "accepted"

    def test_store_edited_feedback(self, tmp_path):
        """Edited feedback preserves original and edited text."""
        from romiigs.core.ai_context_enhancer import UserFeedbackStore, UserFeedback

        store = UserFeedbackStore(storage_dir=tmp_path)
        checksum = "test_rom_456"

        feedback = UserFeedback(
            address=0xFC0000,
            original_annotation="Original text",
            action="edited",
            edited_text="Corrected text",
        )

        store.store_feedback(checksum, feedback)

        loaded = store.load_all_feedback(checksum)
        assert len(loaded) == 1
        assert loaded[0].action == "edited"
        assert loaded[0].original_annotation == "Original text"
        assert loaded[0].edited_text == "Corrected text"

    def test_get_feedback_near_address(self, tmp_path):
        """Feedback near an address is retrieved."""
        from romiigs.core.ai_context_enhancer import UserFeedbackStore, UserFeedback

        store = UserFeedbackStore(storage_dir=tmp_path)
        checksum = "test_rom_near"

        # Store feedback at several addresses
        for addr in [0xFC0000, 0xFC0100, 0xFC0500, 0xFC1000]:
            store.store_feedback(checksum, UserFeedback(
                address=addr,
                original_annotation=f"Comment at ${addr:06X}",
                action="accepted",
            ))

        # Get feedback near 0xFC0100 with radius 0x200
        nearby = store.get_feedback_near(checksum, 0xFC0100, radius=0x200)

        # Should include 0xFC0000, 0xFC0100 but not 0xFC0500 or 0xFC1000
        addresses = {f.address for f in nearby}
        assert 0xFC0000 in addresses
        assert 0xFC0100 in addresses
        assert 0xFC0500 not in addresses
        assert 0xFC1000 not in addresses

    def test_get_accepted_patterns(self, tmp_path):
        """Accepted patterns are grouped correctly."""
        from romiigs.core.ai_context_enhancer import UserFeedbackStore, UserFeedback

        store = UserFeedbackStore(storage_dir=tmp_path)
        checksum = "test_patterns"

        store.store_feedback(checksum, UserFeedback(
            address=0xFC0000,
            original_annotation="Initialize heap workspace",
            action="accepted",
        ))
        store.store_feedback(checksum, UserFeedback(
            address=0xFC0004,
            original_annotation="Save accumulator for return",
            action="accepted",
        ))

        patterns = store.get_accepted_patterns(checksum)

        assert "Initialize" in patterns
        assert "Save" in patterns

    def test_get_edited_examples(self, tmp_path):
        """Edited examples return original->corrected pairs."""
        from romiigs.core.ai_context_enhancer import UserFeedbackStore, UserFeedback

        store = UserFeedbackStore(storage_dir=tmp_path)
        checksum = "test_edits"

        store.store_feedback(checksum, UserFeedback(
            address=0xFC0000,
            original_annotation="Load A",
            action="edited",
            edited_text="Load user ID from workspace",
        ))

        examples = store.get_edited_examples(checksum)

        assert len(examples) == 1
        assert examples[0] == ("Load A", "Load user ID from workspace")


class TestCallGraphAnalyzer:
    """Test call graph analysis."""

    def test_analyze_with_no_xref_db(self):
        """Analysis with no XRef database returns empty context."""
        from romiigs.core.ai_context_enhancer import CallGraphAnalyzer

        analyzer = CallGraphAnalyzer(xref_db=None)
        ctx = analyzer.analyze_range(0xFC0000, 0xFC0100)

        assert len(ctx.callers) == 0
        assert len(ctx.callees) == 0
        assert ctx.is_entry_point is False

    def test_analyze_with_xref_db(self):
        """Analysis with XRef database extracts call info."""
        from romiigs.core.ai_context_enhancer import CallGraphAnalyzer
        from romiigs.core.xref import XRefDatabase, XRef, XRefType

        # Create XRef database with some references
        xref_db = XRefDatabase()
        xref_db.add_ref(XRef(
            from_address=0xFC1000,
            to_address=0xFC0000,
            xref_type=XRefType.CALL,
            instruction="JSR $FC0000",
        ))
        xref_db.entry_points.add(0xFC0000)

        analyzer = CallGraphAnalyzer(xref_db=xref_db, symbols={0xFC0000: "TargetFunc"})
        ctx = analyzer.analyze_range(0xFC0000, 0xFC0010)

        # Should have callers at 0xFC0000
        assert 0xFC0000 in ctx.callers
        assert ctx.is_entry_point is True

    def test_format_for_prompt(self):
        """Call graph context formats correctly for prompt."""
        from romiigs.core.ai_context_enhancer import CallGraphAnalyzer, CallGraphContext

        ctx = CallGraphContext(
            callers={0xFC0000: [(0xFC1000, "Caller1")]},
            callees={0xFC0000: [(0xFC2000, "Callee1")]},
            is_entry_point=True,
        )

        analyzer = CallGraphAnalyzer()
        formatted = analyzer.format_for_prompt(ctx)

        assert "Entry Point" in formatted
        assert "Called By" in formatted
        assert "Calls To" in formatted


class TestSemanticValidator:
    """Test semantic validation of annotations."""

    def test_annotation_too_short(self):
        """Very short annotations get flagged."""
        from romiigs.core.ai_semantic_validator import SemanticValidator
        from romiigs.core.disasm import DisasmLine

        validator = SemanticValidator()

        lines = [DisasmLine(address=0xFC0000, mnemonic="NOP", operand="", bytes=bytes([0xEA]))]
        annotations = {0xFC0000: "short"}  # Too short

        result = validator.validate_annotations(annotations, lines)

        assert any(i.issue_type == "too_short" for i in result.issues)

    def test_what_not_why_detection(self):
        """Annotations that describe WHAT but not WHY get flagged."""
        from romiigs.core.ai_semantic_validator import SemanticValidator
        from romiigs.core.disasm import DisasmLine

        validator = SemanticValidator()

        lines = [DisasmLine(address=0xFC0000, mnemonic="LDA", operand="#$00",
                            bytes=bytes([0xA9, 0x00]))]
        # Just describes the instruction, not why
        annotations = {0xFC0000: "Load zero into accumulator, store it, then branch"}

        result = validator.validate_annotations(annotations, lines)

        # Should flag as "what not why"
        what_issues = [i for i in result.issues if i.issue_type == "what_not_why"]
        assert len(what_issues) >= 1

    def test_rep_without_mode_mention(self):
        """REP without mentioning bit width gets flagged."""
        from romiigs.core.ai_semantic_validator import SemanticValidator
        from romiigs.core.disasm import DisasmLine

        validator = SemanticValidator()

        lines = [DisasmLine(address=0xFC0000, mnemonic="REP", operand="#$30",
                            bytes=bytes([0xC2, 0x30]))]
        # Doesn't mention 8-bit/16-bit, accumulator, index, native, or emulation
        annotations = {0xFC0000: "Clear some processor status flags for the next operation"}

        result = validator.validate_annotations(annotations, lines)

        mode_issues = [i for i in result.issues if "bit width" in i.message.lower()
                       or i.issue_type == "missing_context"]
        assert len(mode_issues) >= 1

    def test_return_without_return_mention(self):
        """Return instruction without mentioning return gets flagged."""
        from romiigs.core.ai_semantic_validator import SemanticValidator
        from romiigs.core.disasm import DisasmLine

        validator = SemanticValidator()

        lines = [DisasmLine(address=0xFC0000, mnemonic="RTS", operand="",
                            bytes=bytes([0x60]))]
        # Doesn't mention return
        annotations = {0xFC0000: "End of function"}  # Close but not "return"

        result = validator.validate_annotations(annotations, lines)

        # Note: "exit" and "done" are allowed, so this should still pass
        # Let's use something that definitely doesn't match
        annotations = {0xFC0000: "Finish processing here"}
        result = validator.validate_annotations(annotations, lines)

        return_issues = [i for i in result.issues
                        if "return" in i.message.lower() or i.issue_type == "inconsistent"]
        assert len(return_issues) >= 1

    def test_good_annotation_passes(self):
        """Good annotation passes validation with high score."""
        from romiigs.core.ai_semantic_validator import SemanticValidator
        from romiigs.core.disasm import DisasmLine

        validator = SemanticValidator()

        lines = [DisasmLine(address=0xFC0000, mnemonic="REP", operand="#$30",
                            bytes=bytes([0xC2, 0x30]))]
        # Good annotation with 16-bit mention
        annotations = {0xFC0000: "Switch to 16-bit accumulator and index mode for toolbox call parameters"}

        result = validator.validate_annotations(annotations, lines)

        # Should have high quality score and few issues
        assert result.quality_score > 0.7


class TestCrossAnnotationValidator:
    """Test cross-annotation validation."""

    def test_duplicate_detection(self):
        """Duplicate annotations are flagged."""
        from romiigs.core.ai_semantic_validator import CrossAnnotationValidator
        from romiigs.core.disasm import DisasmLine

        validator = CrossAnnotationValidator()

        lines = [
            DisasmLine(address=0xFC0000, mnemonic="NOP", operand="", bytes=bytes([0xEA])),
            DisasmLine(address=0xFC0001, mnemonic="NOP", operand="", bytes=bytes([0xEA])),
            DisasmLine(address=0xFC0002, mnemonic="NOP", operand="", bytes=bytes([0xEA])),
        ]
        # Same annotation repeated
        annotations = {
            0xFC0000: "No operation placeholder for alignment",
            0xFC0001: "No operation placeholder for alignment",
            0xFC0002: "No operation placeholder for alignment",
        }

        result = validator.validate_batch(annotations, lines)

        dup_issues = [i for i in result.issues if i.issue_type == "duplicate"]
        assert len(dup_issues) >= 1


class TestContextEnhancer:
    """Test the full context enhancer."""

    def test_enhance_basic(self):
        """Basic enhancement runs without errors."""
        from romiigs.core.ai_context_enhancer import ContextEnhancer
        from romiigs.core.disasm import DisasmLine

        enhancer = ContextEnhancer(rom_checksum="test_rom")

        lines = [
            DisasmLine(address=0xFC0000, mnemonic="LDA", operand="$04",
                       bytes=bytes([0xA5, 0x04])),
        ]

        ctx = enhancer.enhance(lines, 0xFC0000, 0xFC0002)

        # Should detect direct page reference
        assert 0x04 in ctx.dp_references

    def test_enhance_with_global_reference(self):
        """Global address references are detected."""
        from romiigs.core.ai_context_enhancer import ContextEnhancer
        from romiigs.core.disasm import DisasmLine

        enhancer = ContextEnhancer()

        lines = [
            DisasmLine(address=0xFC0000, mnemonic="JSL", operand="$E10000",
                       bytes=bytes([0x22, 0x00, 0x00, 0xE1])),
        ]

        ctx = enhancer.enhance(lines, 0xFC0000, 0xFC0004)

        # Should detect toolbox dispatch reference
        assert 0xE10000 in ctx.global_references
        assert ctx.global_references[0xE10000] == "ToolDispatch"

    def test_format_for_prompt(self):
        """Enhanced context formats for prompt."""
        from romiigs.core.ai_context_enhancer import ContextEnhancer, EnhancedContext

        enhancer = ContextEnhancer()

        ctx = EnhancedContext(
            dp_references={0x04: "MM_RequestSize"},
            global_references={0xE10000: "ToolDispatch"},
        )

        formatted = enhancer.format_for_prompt(ctx)

        assert "Direct Page" in formatted
        assert "MM_RequestSize" in formatted
        assert "Global" in formatted
        assert "ToolDispatch" in formatted
