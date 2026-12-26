"""Tests for structure definitions and the Structure Inspector widget."""

import pytest

from romiigs.core.structure_defs import (
    FieldDef, StructureDef, KNOWN_STRUCTURES,
)


# ---------------------------------------------------------------------------
# FieldDef tests
# ---------------------------------------------------------------------------

class TestFieldDef:
    """Basic FieldDef construction."""

    def test_create_byte_field(self):
        f = FieldDef("status", 0, 1, "byte")
        assert f.name == "status"
        assert f.offset == 0
        assert f.size == 1
        assert f.field_type == "byte"

    def test_bit_fields(self):
        f = FieldDef("flags", 0, 1, "flags",
                      bit_fields={"enable": (7, 1), "mode": (0, 3)})
        assert "enable" in f.bit_fields
        assert f.bit_fields["enable"] == (7, 1)


# ---------------------------------------------------------------------------
# StructureDef tests
# ---------------------------------------------------------------------------

class TestStructureDef:
    """StructureDef validation and field lookup."""

    def _make_struct(self):
        return StructureDef(
            name="TestStruct",
            total_size=8,
            fields=[
                FieldDef("field_a", 0, 2, "word"),
                FieldDef("field_b", 2, 2, "word"),
                FieldDef("field_c", 4, 4, "long"),
            ],
        )

    def test_get_field_at(self):
        s = self._make_struct()
        assert s.get_field_at(0).name == "field_a"
        assert s.get_field_at(1).name == "field_a"  # still within field_a
        assert s.get_field_at(2).name == "field_b"
        assert s.get_field_at(4).name == "field_c"

    def test_get_field_at_miss(self):
        s = StructureDef("X", 10, [
            FieldDef("a", 0, 2, "word"),
            FieldDef("b", 4, 2, "word"),
        ])
        assert s.get_field_at(3) is None  # gap

    def test_validate_clean(self):
        s = self._make_struct()
        assert s.validate() == []

    def test_validate_overflow(self):
        s = StructureDef("X", 4, [
            FieldDef("big", 2, 4, "long"),  # extends to offset 6, struct is 4
        ])
        errors = s.validate()
        assert len(errors) == 1
        assert "extends beyond" in errors[0]

    def test_validate_overlap(self):
        s = StructureDef("X", 8, [
            FieldDef("a", 0, 4, "long"),
            FieldDef("b", 2, 4, "long"),  # overlaps a
        ])
        errors = s.validate()
        assert len(errors) == 1
        assert "overlaps" in errors[0]


# ---------------------------------------------------------------------------
# Built-in structure registry tests
# ---------------------------------------------------------------------------

class TestKnownStructures:
    """Verify the built-in KNOWN_STRUCTURES registry."""

    def test_registry_not_empty(self):
        assert len(KNOWN_STRUCTURES) >= 5

    def test_tool_dispatch_entry(self):
        s = KNOWN_STRUCTURES["ToolDispatchEntry"]
        assert s.total_size == 4
        assert len(s.fields) == 3

    def test_event_record(self):
        s = KNOWN_STRUCTURES["EventRecord"]
        assert s.total_size == 16
        # All fields should validate
        assert s.validate() == []

    def test_window_record(self):
        s = KNOWN_STRUCTURES["WindowRecord"]
        assert s.total_size == 32
        assert s.validate() == []

    def test_all_structures_valid(self):
        for name, s in KNOWN_STRUCTURES.items():
            errors = s.validate()
            assert errors == [], f"Structure '{name}' has errors: {errors}"

    def test_all_structures_have_fields(self):
        for name, s in KNOWN_STRUCTURES.items():
            assert len(s.fields) > 0, f"Structure '{name}' has no fields"

    def test_smartport_dib(self):
        s = KNOWN_STRUCTURES["SmartPortDIB"]
        assert s.total_size == 25
        # Has a string field
        string_fields = [f for f in s.fields if f.field_type == "string"]
        assert len(string_fields) >= 1

    def test_memory_block(self):
        s = KNOWN_STRUCTURES["MemoryBlock"]
        assert s.total_size == 16
        assert s.validate() == []
