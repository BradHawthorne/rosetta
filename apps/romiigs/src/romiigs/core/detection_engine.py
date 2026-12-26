"""Detection engine that orchestrates all region detectors.

Runs detectors in priority order and builds a comprehensive
RegionMap from their combined output.
"""

from typing import Callable, Optional

from .region_map import RegionMap, RegionSource, RegionType
from .detectors.base import BaseDetector
from .detectors.fill_detector import FillDetector
from .detectors.string_detector import StringDetector
from .detectors.code_detector import CodeDetector
from .detectors.table_detector import TableDetector
from .detectors.pointer_detector import PointerDetector
from .detectors.vector_detector import VectorDetector
from .logging_config import get_logger, log_timing

logger = get_logger(__name__)


class DetectionEngine:
    """Orchestrates all region detectors.

    Runs detectors in priority order (lowest priority number first)
    and accumulates results into a single RegionMap.
    """

    def __init__(self, rom_data: bytes, base_address: int = 0,
                 region_map: Optional[RegionMap] = None):
        """Initialize the detection engine.

        Args:
            rom_data: The raw ROM byte data.
            base_address: Base address of the data in the ROM address space.
            region_map: Optional existing RegionMap. If None, a new one
                is created sized to the data length.
        """
        self.rom_data = rom_data
        self.base_address = base_address
        self.region_map = region_map or RegionMap(len(rom_data))

        self.detectors: list[BaseDetector] = [
            VectorDetector(),
            FillDetector(),
            StringDetector(),
            CodeDetector(),
            TableDetector(),
            PointerDetector(),
        ]
        # Sort by priority
        self.detectors.sort(key=lambda d: d.priority)

    def run_all(self, progress_callback: Optional[Callable[[str, float], None]] = None,
                **kwargs) -> RegionMap:
        """Run all detectors in priority order.

        If ``entry_points`` is not in *kwargs*, the engine automatically
        extracts entry point addresses from any pre-populated CODE regions
        in the region map and passes them to detectors that need them
        (e.g. CodeDetector).

        Args:
            progress_callback: Optional callback(detector_name, fraction_complete).
            **kwargs: Additional arguments passed to each detector.

        Returns:
            The populated RegionMap.
        """
        logger.info(
            "Starting detection on %d bytes at base $%06X",
            len(self.rom_data), self.base_address
        )

        # Auto-extract entry points from pre-populated CODE regions
        if "entry_points" not in kwargs:
            end_addr = self.base_address + len(self.rom_data)
            entry_points = []
            for region in self.region_map.get_regions_in_range(
                self.base_address, end_addr
            ):
                if region.region_type == RegionType.CODE:
                    entry_points.append(region.start)
            if entry_points:
                kwargs["entry_points"] = entry_points
                logger.debug("Auto-extracted %d entry points", len(entry_points))

        total = len(self.detectors)
        total_regions = 0

        for i, detector in enumerate(self.detectors):
            if progress_callback:
                progress_callback(detector.name, i / total)

            logger.debug("Running detector: %s (priority %d)", detector.name, detector.priority)

            with log_timing(logger, f"Detector {detector.name}"):
                regions = detector.detect(
                    self.rom_data, self.base_address,
                    self.region_map, **kwargs
                )

            region_count = 0
            for region in regions:
                self.region_map.add_region(region, allow_overlap=True)
                region_count += 1

            total_regions += region_count
            logger.debug("Detector %s found %d regions", detector.name, region_count)

        if progress_callback:
            progress_callback("complete", 1.0)

        logger.info("Detection complete: %d total regions detected", total_regions)
        return self.region_map

    def run_single(self, detector_name: str, **kwargs) -> RegionMap:
        """Run a single named detector.

        Args:
            detector_name: Name of the detector to run.
            **kwargs: Additional arguments passed to the detector.

        Returns:
            The updated RegionMap.

        Raises:
            ValueError: If no detector with that name exists.
        """
        detector = self.get_detector(detector_name)
        if detector is None:
            raise ValueError(f"Unknown detector: {detector_name}")

        regions = detector.detect(
            self.rom_data, self.base_address,
            self.region_map, **kwargs
        )

        for region in regions:
            self.region_map.add_region(region, allow_overlap=True)

        return self.region_map

    def get_detector(self, name: str) -> Optional[BaseDetector]:
        """Get a detector by name."""
        for d in self.detectors:
            if d.name == name:
                return d
        return None

    def get_detector_names(self) -> list[str]:
        """Get list of all detector names in priority order."""
        return [d.name for d in self.detectors]

    def clear_auto_detected(self) -> int:
        """Remove all auto-detected regions, preserving manual overrides."""
        return self.region_map.clear_source(RegionSource.AUTO_DETECTED)
