"""Phase 3 coherence locks.

These tests pin down three reconciliations made during the Phase 3 coherence
pass so they cannot silently regress:

(a) Annotation marker: ``annotations.py`` reads JSON annotation blocks marked by
    the canonical ``ROMIIGS_ANNOTATIONS`` *and* the legacy
    ``ROM_EXPLORER_ANNOTATIONS`` (every shipped firmware doc uses the legacy
    name, so it must keep parsing).

(b) The two ROM-identity enums -- ``rom_file.RomType`` (coarse) and
    ``rom_definitions.RomVariant`` (fine) -- are kept in sync via an explicit
    mapping; adding a member to either enum without updating the table fails
    here instead of rotting quietly.

(d) ``roundtrip_validator`` currently validates instruction SIZE only (its
    ``_encode_instruction`` is a byte-echo placeholder); the documented intent
    is asserted so the gap is acknowledged until steps 4/5 wire a real encoder.
"""

import re

import pytest

from romiigs.core import annotations as ann
from romiigs.core.annotations import (
    AnnotationLoader,
    ANNOTATION_MARKER,
    LEGACY_ANNOTATION_MARKER,
    ANNOTATION_MARKER_RE,
)
from romiigs.core import rom_definitions as romdef
from romiigs.core.rom_definitions import (
    RomVariant,
    VARIANT_VALUE_TO_ROM_TYPE_NAME,
    ROM_TYPE_NAME_TO_CANONICAL_VARIANT_VALUE,
    rom_type_for_variant,
    canonical_variant_for_rom_type,
)
from romiigs.core.rom_file import RomType
from romiigs.core.roundtrip_validator import RoundTripValidator, validate_rom, ValidationStatus


# ---------------------------------------------------------------------------
# (a) Annotation marker reconciliation
# ---------------------------------------------------------------------------

_SAMPLE_JSON = '{"component": "Monitor", "version": "1.0"}'


def _block(marker: str) -> str:
    return f"prose before\n<!-- {marker}\n{_SAMPLE_JSON}\n-->\nprose after\n"


class TestAnnotationMarker:
    def test_canonical_marker_is_romiigs(self):
        # The canonical marker is the brand-aligned ROMIIGS_ANNOTATIONS.
        assert ANNOTATION_MARKER == "ROMIIGS_ANNOTATIONS"
        # The legacy marker is still recognized for backward compatibility.
        assert LEGACY_ANNOTATION_MARKER == "ROM_EXPLORER_ANNOTATIONS"

    def test_canonical_marker_parses(self):
        m = ANNOTATION_MARKER_RE.search(_block(ANNOTATION_MARKER))
        assert m is not None
        assert m.group(1).strip() == _SAMPLE_JSON

    def test_legacy_marker_still_parses(self):
        # Every annotated firmware doc shipped to date uses the legacy marker;
        # it must keep parsing so existing documentation loads unchanged.
        m = ANNOTATION_MARKER_RE.search(_block(LEGACY_ANNOTATION_MARKER))
        assert m is not None
        assert m.group(1).strip() == _SAMPLE_JSON

    def test_unrelated_marker_does_not_parse(self):
        assert ANNOTATION_MARKER_RE.search(_block("SOME_OTHER_MARKER")) is None

    def test_loader_reads_both_markers(self, tmp_path):
        """End-to-end: AnnotationLoader.load_json_annotations() accepts a doc
        written with either marker."""
        for marker in (ANNOTATION_MARKER, LEGACY_ANNOTATION_MARKER):
            base = tmp_path / marker
            comp_dir = base / "Monitor"
            comp_dir.mkdir(parents=True)
            (comp_dir / "Monitor.md").write_text(
                "# Monitor\n\n" + _block(marker), encoding="utf-8"
            )
            loader = AnnotationLoader(doc_base=base)
            comp = loader.load_json_annotations("Monitor")
            assert comp is not None, f"marker {marker} failed to parse"
            assert comp.name == "Monitor"
            assert comp.version == "1.0"


# ---------------------------------------------------------------------------
# (b) RomType <-> RomVariant reconciliation
# ---------------------------------------------------------------------------

class TestRomTypeVariantMapping:
    def test_every_variant_maps_to_a_real_rom_type(self):
        """RomVariant -> RomType projection is TOTAL: every RomVariant member is
        in the table and resolves to a real RomType member."""
        missing = [v.name for v in RomVariant
                   if v.value not in VARIANT_VALUE_TO_ROM_TYPE_NAME]
        assert not missing, (
            f"RomVariant members not mapped to a RomType: {missing}. "
            "Update VARIANT_VALUE_TO_ROM_TYPE_NAME in rom_definitions.py."
        )
        for v in RomVariant:
            rt = rom_type_for_variant(v)
            assert isinstance(rt, RomType)

    def test_mapping_targets_are_valid_rom_type_names(self):
        valid = {rt.name for rt in RomType}
        bad = {name for name in VARIANT_VALUE_TO_ROM_TYPE_NAME.values()
               if name not in valid}
        assert not bad, f"mapping points at non-existent RomType names: {bad}"

    def test_every_rom_type_has_canonical_variant_except_invalid(self):
        """RomType -> RomVariant projection covers every RomType except INVALID,
        which intentionally has no catalog variant."""
        for rt in RomType:
            cv = canonical_variant_for_rom_type(rt)
            if rt.name == "INVALID":
                assert cv is None
            else:
                assert isinstance(cv, RomVariant), rt
                assert rt.name in ROM_TYPE_NAME_TO_CANONICAL_VARIANT_VALUE

    def test_canonical_variant_round_trips_back_to_rom_type(self):
        """The canonical RomType -> RomVariant -> RomType round-trip is stable
        (the headline variant for a type projects back to that same type)."""
        for rt in RomType:
            if rt.name == "INVALID":
                continue
            cv = canonical_variant_for_rom_type(rt)
            assert rom_type_for_variant(cv) == rt, (rt, cv)

    def test_known_specific_pairings(self):
        # A few load-bearing pairings spelled out explicitly.
        assert rom_type_for_variant(RomVariant.ROM_01) == RomType.ROM01
        assert rom_type_for_variant(RomVariant.ROM_03) == RomType.ROM03
        assert rom_type_for_variant(RomVariant.ROM_04_MARK_TWAIN) == RomType.ROM04
        assert rom_type_for_variant(RomVariant.ROM_04_PROTO12) == RomType.ROM04_PROTO
        assert rom_type_for_variant(RomVariant.ROM_05_EXTENDED) == RomType.ROM05_EXTENDED
        # Several 128KB prototypes collapse onto the coarse ROM01 family.
        for v in (RomVariant.ROM_00, RomVariant.ROM_ALPHA,
                  RomVariant.ROM_BT, RomVariant.ROM_PVT92):
            assert rom_type_for_variant(v) == RomType.ROM01


# ---------------------------------------------------------------------------
# (d) roundtrip_validator size-vs-byte intent
# ---------------------------------------------------------------------------

class TestRoundTripValidatorIsSizeOnly:
    def test_encodes_operands_flag_is_false(self):
        """Until _encode_instruction is wired to a real assembler, the
        validator advertises size-only validation."""
        assert RoundTripValidator.ENCODES_OPERANDS is False

    def test_encode_instruction_is_byte_echo_placeholder(self):
        """The placeholder returns its input unchanged -- so the
        reassembled == expected comparison is tautological and only the
        instruction SIZE is actually being checked."""
        v = RoundTripValidator(b"\xEA")  # NOP
        original = b"\xA9\x12"  # LDA #$12
        assert v._encode_instruction(0xA9, "imm", 2, original) == original

    def test_validation_passes_on_arbitrary_bytes_due_to_size_only(self):
        """Because encoding is a no-op, any opcode-table-known stream PASSes;
        this documents that a PASS means 'size/opcode consistent', not
        'reassembles identically'. NOP (1 byte) * N validates clean."""
        data = b"\xEA" * 8  # eight NOPs
        result = validate_rom(data, base_address=0)
        assert result.failed == 0
        assert result.passed == 8
        # No FAIL issues exist (the only possible statuses here are PASS).
        assert all(i.status != ValidationStatus.FAIL for i in result.issues)
