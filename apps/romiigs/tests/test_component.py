"""Tests for component.py - ROM component definitions."""

import pytest

from romiigs.core.component import (
    Component, ComponentId, KNOWN_COMPONENTS,
    get_component_at_offset, get_component_by_id
)


class TestComponentDefinitions:
    """Tests for component definitions."""

    def test_known_components_exist(self):
        """Test that known components list is populated."""
        assert len(KNOWN_COMPONENTS) > 0

    def test_serial_component(self):
        """Test Serial driver component definition."""
        serial = get_component_by_id(ComponentId.SERIAL)

        assert serial is not None
        assert serial.name == "Serial"
        assert serial.offset == 0x0000
        assert serial.address == 0xFF0000

    def test_component_has_required_fields(self):
        """Test that all components have required fields."""
        for comp in KNOWN_COMPONENTS:
            assert comp.id is not None
            assert comp.name is not None
            assert comp.offset >= 0
            assert comp.size > 0
            assert comp.address >= 0xFF0000

    def test_component_colors(self):
        """Test that components have valid color codes."""
        for comp in KNOWN_COMPONENTS:
            assert comp.color is not None
            # Should be a valid hex color
            assert comp.color.startswith('#')
            assert len(comp.color) == 7

    def test_component_non_overlapping(self):
        """Test that components don't overlap (basic check)."""
        # Get slot IDs for special handling
        slot_ids = {ComponentId.SLOT_C1, ComponentId.SLOT_C2, ComponentId.SLOT_C3,
                    ComponentId.SLOT_C4, ComponentId.SLOT_C5, ComponentId.SLOT_C6,
                    ComponentId.SLOT_C7}

        sorted_comps = sorted(KNOWN_COMPONENTS, key=lambda c: c.offset)

        for i in range(len(sorted_comps) - 1):
            current = sorted_comps[i]
            next_comp = sorted_comps[i + 1]

            current_end = current.offset + current.size
            # Allow some overlap for slot code regions
            # but main components shouldn't overlap significantly
            if current.id not in slot_ids and next_comp.id not in slot_ids:
                assert current_end <= next_comp.offset + 0x100, \
                    f"{current.name} overlaps with {next_comp.name}"


class TestComponentLookup:
    """Tests for component lookup functions."""

    def test_get_component_at_offset_serial(self):
        """Test finding Serial component at offset 0."""
        comp = get_component_at_offset(0x0000)

        assert comp is not None
        assert comp.id == ComponentId.SERIAL

    def test_get_component_at_offset_monitor(self):
        """Test finding Monitor component at offset $7600."""
        comp = get_component_at_offset(0x7600)

        assert comp is not None
        assert comp.id == ComponentId.MONITOR

    def test_get_component_at_offset_inside_component(self):
        """Test finding component when offset is inside the component."""
        # Middle of Serial driver (assuming it's at least 0x100 bytes)
        comp = get_component_at_offset(0x0050)

        assert comp is not None
        assert comp.id == ComponentId.SERIAL

    def test_get_component_by_id(self):
        """Test getting component by ID.

        UNKNOWN and CUSTOM are sentinels that do not have static
        registry entries: UNKNOWN is the detection fallback, CUSTOM is
        supplied at runtime by bank definitions / user input.
        """
        skip_ids = {ComponentId.UNKNOWN, ComponentId.CUSTOM}

        for comp_id in ComponentId:
            if comp_id in skip_ids:
                continue
            comp = get_component_by_id(comp_id)
            assert comp is not None, f"No component for {comp_id}"
            assert comp.id == comp_id


class TestComponentAddress:
    """Tests for component address calculations."""

    def test_address_from_offset(self):
        """Test that address = 0xFF0000 + offset."""
        for comp in KNOWN_COMPONENTS:
            assert comp.address == 0xFF0000 + comp.offset

    def test_serial_address(self):
        """Test Serial driver address."""
        serial = get_component_by_id(ComponentId.SERIAL)
        assert serial.address == 0xFF0000

    def test_applesoft_address(self):
        """Test Applesoft BASIC address."""
        applesoft = get_component_by_id(ComponentId.APPLESOFT)
        assert applesoft is not None
        # Applesoft is typically at $FFD000
        assert applesoft.address >= 0xFFD000
