"""Populate a RegionMap from authoritative sources.

This module bridges the gap between existing metadata (JSON ROM definitions,
listing files, and annotation documents) and the RegionMap data model.
Each loader method adds regions with the appropriate ``RegionSource``
priority so that higher-confidence sources win on overlap.
"""

from typing import Optional

from .annotations import (
    RomAnnotations,
    DataStructure,
    InterruptVector,
    RichEntryPoint,
)
from .lst_parser import LstParseResult
from .region_map import Region, RegionMap, RegionSource, RegionType
from .rom_definitions import BankDefinition, ComponentDef, RomDefinition


class RegionLoader:
    """Populates a RegionMap from authoritative (non-heuristic) sources."""

    # ------------------------------------------------------------------
    # JSON ROM Definitions → RegionMap
    # ------------------------------------------------------------------

    def load_from_rom_definition(
        self,
        rom_def: RomDefinition,
        region_map: RegionMap,
    ) -> int:
        """Add component boundaries from a ``RomDefinition``.

        Each component becomes a ``RegionType.CODE`` region (a safe
        default — detectors may later reclassify interior bytes).
        Entry points become labels on their own 1-byte regions so
        the disassembler can emit labels.

        Returns:
            Number of regions added.
        """
        added = 0

        for comp in rom_def.components:
            added += self._add_component(comp, region_map)

        return added

    def load_from_bank_definition(
        self,
        bank_def: BankDefinition,
        region_map: RegionMap,
    ) -> int:
        """Add component boundaries from a single ``BankDefinition``.

        Returns:
            Number of regions added.
        """
        added = 0

        for comp in bank_def.components:
            added += self._add_component(comp, region_map)

        # Bank-level vectors (e.g. RESET, NMI from bank JSON)
        for vec_name, vec_addr in bank_def.vectors.items():
            ok = region_map.add_region(
                Region(
                    start=vec_addr,
                    end=vec_addr + 2,
                    region_type=RegionType.VECTOR,
                    source=RegionSource.JSON_DEFINITION,
                    label=vec_name,
                ),
                allow_overlap=True,
            )
            if ok:
                added += 1

        return added

    # ------------------------------------------------------------------
    # Listing file → RegionMap
    # ------------------------------------------------------------------

    def load_from_listing(
        self,
        parse_result: LstParseResult,
        base_address: int,
        region_map: RegionMap,
    ) -> int:
        """Add symbols from a parsed listing file.

        Listing-derived symbols are treated as code entry points —
        each symbol address gets a 1-byte ``CODE`` region with a label.
        The actual instruction lengths will be filled in by a code
        detector pass; this gives the detector authoritative entry
        points to begin recursive descent.

        Args:
            parse_result: The output of ``parse_listing()``.
            base_address: Base address of the bank/component the listing
                          covers (e.g. ``0xFF0000``).
            region_map: Target map.

        Returns:
            Number of regions added.
        """
        added = 0

        for addr, label in parse_result.symbols.items():
            absolute = base_address + addr if addr < base_address else addr

            ok = region_map.add_region(
                Region(
                    start=absolute,
                    end=absolute + 1,
                    region_type=RegionType.CODE,
                    source=RegionSource.LISTING_FILE,
                    label=label,
                ),
                allow_overlap=True,
            )
            if ok:
                added += 1

        return added

    # ------------------------------------------------------------------
    # Annotations → RegionMap
    # ------------------------------------------------------------------

    def load_from_annotations(
        self,
        annotations: RomAnnotations,
        region_map: RegionMap,
    ) -> int:
        """Add regions derived from ROM annotation data.

        Handles:
        * Component signatures → HEADER regions (address + size)
        * Rich entry points → 1-byte CODE regions with labels
        * Interrupt vectors → VECTOR regions
        * Data structures → STRUCTURE regions

        Returns:
            Number of regions added.
        """
        added = 0

        # Component signatures → broad component boundaries
        for comp in annotations.components:
            if comp.size > 0:
                ok = region_map.add_region(
                    Region(
                        start=comp.address,
                        end=comp.address + comp.size,
                        region_type=RegionType.CODE,
                        source=RegionSource.ANNOTATION,
                        label=comp.name,
                        metadata={
                            "checksum": comp.checksum,
                            "doc_ref": comp.doc_ref,
                        },
                    ),
                    allow_overlap=True,
                )
                if ok:
                    added += 1

        # Rich entry points → code labels
        for ep in annotations.rich_entry_points:
            ok = region_map.add_region(
                Region(
                    start=ep.address,
                    end=ep.address + 1,
                    region_type=RegionType.CODE,
                    source=RegionSource.ANNOTATION,
                    label=ep.name,
                    metadata={
                        "convention": ep.convention,
                        "purpose": ep.purpose,
                        "component": ep.component,
                    },
                ),
                allow_overlap=True,
            )
            if ok:
                added += 1

        # Legacy entry points
        for ep in annotations.entry_points:
            ok = region_map.add_region(
                Region(
                    start=ep.address,
                    end=ep.address + 1,
                    region_type=RegionType.CODE,
                    source=RegionSource.ANNOTATION,
                    label=ep.name,
                    metadata={"purpose": ep.purpose},
                ),
                allow_overlap=True,
            )
            if ok:
                added += 1

        # Interrupt vectors
        for vec in annotations.interrupt_vectors:
            ok = region_map.add_region(
                Region(
                    start=vec.address,
                    end=vec.address + 2,
                    region_type=RegionType.VECTOR,
                    source=RegionSource.ANNOTATION,
                    label=vec.name,
                    metadata={
                        "source": vec.source,
                        "purpose": vec.purpose,
                    },
                ),
                allow_overlap=True,
            )
            if ok:
                added += 1

        # Data structures
        for ds in annotations.data_structures:
            if ds.size > 0:
                ok = region_map.add_region(
                    Region(
                        start=ds.address,
                        end=ds.address + ds.size,
                        region_type=RegionType.STRUCTURE,
                        source=RegionSource.ANNOTATION,
                        label=ds.name,
                        metadata={
                            "fields": ds.fields,
                            "component": ds.component,
                        },
                    ),
                    allow_overlap=True,
                )
                if ok:
                    added += 1

        # Inline annotations → label/comment regions
        for ann in annotations.inline_annotations:
            ok = region_map.add_region(
                Region(
                    start=ann.address,
                    end=ann.end_address if ann.end_address > ann.address
                    else ann.address + 1,
                    region_type=RegionType.CODE,
                    source=RegionSource.ANNOTATION,
                    label=ann.label,
                    metadata={
                        "comment": ann.comment,
                        "source_ref": ann.source_ref,
                    },
                ),
                allow_overlap=True,
            )
            if ok:
                added += 1

        return added

    # ------------------------------------------------------------------
    # Helpers
    # ------------------------------------------------------------------

    def _add_component(
        self,
        comp: ComponentDef,
        region_map: RegionMap,
    ) -> int:
        """Add regions for a single ComponentDef.

        Returns the number of regions added.
        """
        added = 0

        if comp.size <= 0:
            return 0

        # Component body
        ok = region_map.add_region(
            Region(
                start=comp.address,
                end=comp.end_address,
                region_type=RegionType.CODE,
                source=RegionSource.JSON_DEFINITION,
                label=comp.name,
                metadata={
                    "component_id": comp.id,
                    "tool_number": comp.tool_number,
                    "description": comp.description,
                },
            ),
            allow_overlap=True,
        )
        if ok:
            added += 1

        # Entry points as labelled sub-regions
        for ep in comp.entry_points:
            ok = region_map.add_region(
                Region(
                    start=ep.address,
                    end=ep.address + 1,
                    region_type=RegionType.CODE,
                    source=RegionSource.JSON_DEFINITION,
                    label=ep.name,
                    metadata={
                        "component_id": comp.id,
                        "description": ep.description,
                    },
                ),
                allow_overlap=True,
            )
            if ok:
                added += 1

        return added
