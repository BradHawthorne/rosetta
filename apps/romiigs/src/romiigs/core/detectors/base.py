"""Base class for ROM region detectors."""

from abc import ABC, abstractmethod
from ..region_map import Region, RegionMap


class BaseDetector(ABC):
    """Abstract base class for region detectors.

    Each detector analyzes ROM data and returns classified regions.
    Detectors are run in priority order by the DetectionEngine.
    """

    @property
    @abstractmethod
    def name(self) -> str:
        """Unique name for this detector."""
        ...

    @property
    def priority(self) -> int:
        """Execution priority (0=highest, 100=lowest)."""
        return 50

    @abstractmethod
    def detect(self, data: bytes, base_address: int,
               region_map: RegionMap, **kwargs) -> list[Region]:
        """Analyze data and return detected regions.

        Args:
            data: The raw ROM byte data to analyze.
            base_address: The base address of the data in the ROM address space.
            region_map: The current region map (may contain previously
                detected regions from higher-priority detectors).
            **kwargs: Detector-specific configuration.

        Returns:
            List of detected Region objects. The caller is responsible
            for adding them to the region map.
        """
        ...
