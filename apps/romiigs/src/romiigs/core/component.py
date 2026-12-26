"""ROM component definitions for Apple IIGS firmware."""

from dataclasses import dataclass, field
from enum import Enum, auto
from typing import Optional


class ComponentId(Enum):
    """Identifiers for known ROM components."""
    SERIAL = auto()
    ATALK_PATCH = auto()
    AD35_DRIVER = auto()
    SMARTPORT = auto()
    DIAGNOSTICS = auto()
    MONITOR = auto()
    SLOT_C1 = auto()
    SLOT_C2 = auto()
    SLOT_C3 = auto()
    SLOT_C4 = auto()
    SLOT_C5 = auto()
    SLOT_C6 = auto()
    SLOT_C7 = auto()
    APPLESOFT = auto()
    AUTOSTART = auto()
    UNKNOWN = auto()
    CUSTOM = auto()  # User-defined or from bank definitions


@dataclass
class Component:
    """Definition of a ROM component."""
    id: ComponentId
    name: str
    offset: int  # Offset within bank (0x0000-0xFFFF)
    size: int
    description: str
    signature: Optional[bytes] = None
    entry_points: list[int] = field(default_factory=list)
    color: str = "#808080"  # Default gray for visualization
    bank: int = 0xFF  # Bank number ($FC, $FD, $FE, $FF)
    # True when the component's `signature` was verified against the
    # loaded ROM bytes; False when absent, mismatched, or unreadable.
    # Callers that need to distinguish "confirmed at this offset" from
    # "nominally expected here based on the catalog" check this flag.
    signature_matched: bool = False

    @property
    def end_offset(self) -> int:
        """Return the end offset (exclusive) of this component."""
        return self.offset + self.size

    @property
    def address(self) -> int:
        """Return the absolute 24-bit address."""
        return (self.bank << 16) + self.offset

    def contains_offset(self, offset: int) -> bool:
        """Check if an offset falls within this component."""
        return self.offset <= offset < self.end_offset


# Known components in Bank $FF (firmware bank)
# Offsets and sizes verified against ROM3/ROM4
KNOWN_COMPONENTS: list[Component] = [
    Component(
        id=ComponentId.SERIAL,
        name="Serial",
        offset=0x0000,
        size=0x1000,  # 4KB (actual code ~0x0F14)
        description="Serial driver (PR#1/PR#2 firmware)",
        signature=bytes([0x4C, 0x0C, 0x00, 0x4C]),  # JMP $000C, JMP...
        entry_points=[0x0000, 0x0003, 0x0006, 0x0009],  # BASIC, PASCAL, EXT, ATDEQ
        color="#4CAF50",  # Green
    ),
    Component(
        id=ComponentId.ATALK_PATCH,
        name="ATalk Patch",
        offset=0x1000,
        size=0x2400,
        description="AppleTalk ROM patches",
        color="#9C27B0",  # Purple
    ),
    Component(
        id=ComponentId.AD35_DRIVER,
        name="AD3.5 Driver",
        offset=0x3400,
        size=0x2200,
        description="Apple 3.5\" disk driver",
        color="#2196F3",  # Blue
    ),
    Component(
        id=ComponentId.SMARTPORT,
        name="SmartPort",
        offset=0x5600,
        size=0x0E00,
        description="SmartPort driver",
        signature=bytes([0x4C]),  # JMP dispatch
        entry_points=[0x5600, 0x5603, 0x5606],
        color="#FF9800",  # Orange
    ),
    Component(
        id=ComponentId.DIAGNOSTICS,
        name="Diagnostics",
        offset=0x6400,
        size=0x1200,
        description="Power-on self test (POST)",
        color="#F44336",  # Red
    ),
    Component(
        id=ComponentId.MONITOR,
        name="Monitor",
        offset=0x7600,
        size=0x4A00,
        description="System monitor and control panel",
        color="#3F51B5",  # Indigo
    ),
    Component(
        id=ComponentId.SLOT_C1,
        name="C1XX",
        offset=0xC100,
        size=0x0100,
        description="Serial Port 1 slot ROM",
        color="#4CAF50",  # Green (matches Serial)
    ),
    Component(
        id=ComponentId.SLOT_C2,
        name="C2XX",
        offset=0xC200,
        size=0x0100,
        description="Serial Port 2 slot ROM",
        color="#4CAF50",  # Green (matches Serial)
    ),
    Component(
        id=ComponentId.SLOT_C3,
        name="C3XX",
        offset=0xC300,
        size=0x0100,
        description="80-column slot ROM",
        color="#607D8B",  # Blue Gray
    ),
    Component(
        id=ComponentId.SLOT_C4,
        name="C4XX",
        offset=0xC400,
        size=0x0100,
        description="Mouse slot ROM",
        color="#795548",  # Brown
    ),
    Component(
        id=ComponentId.SLOT_C5,
        name="C5XX",
        offset=0xC500,
        size=0x0100,
        description="SmartPort slot ROM",
        color="#FF9800",  # Orange (matches SmartPort)
    ),
    Component(
        id=ComponentId.SLOT_C6,
        name="C6XX",
        offset=0xC600,
        size=0x0100,
        description="Disk II slot ROM",
        color="#009688",  # Teal
    ),
    Component(
        id=ComponentId.SLOT_C7,
        name="C7XX",
        offset=0xC700,
        size=0x0100,
        description="AppleTalk slot ROM",
        color="#9C27B0",  # Purple (matches ATalk)
    ),
    Component(
        id=ComponentId.APPLESOFT,
        name="Applesoft",
        offset=0xD000,
        size=0x2800,
        description="Applesoft BASIC interpreter",
        color="#E91E63",  # Pink
    ),
    Component(
        id=ComponentId.AUTOSTART,
        name="Autostart",
        offset=0xF800,
        size=0x0800,
        description="Autostart ROM and vectors",
        signature=bytes([0x4A]),  # LSR A
        entry_points=[0xFA62],  # Reset vector target
        color="#FF5722",  # Deep Orange
    ),
]


def get_component_by_id(comp_id: ComponentId) -> Optional[Component]:
    """Get a component definition by its ID."""
    for comp in KNOWN_COMPONENTS:
        if comp.id == comp_id:
            return comp
    return None


def get_component_at_offset(offset: int) -> Optional[Component]:
    """Get the component containing a given offset within Bank $FF."""
    for comp in KNOWN_COMPONENTS:
        if comp.contains_offset(offset):
            return comp
    return None


def get_component_at_address(address: int) -> Optional[Component]:
    """Get the component containing a given absolute address."""
    if 0xFF0000 <= address <= 0xFFFFFF:
        return get_component_at_offset(address - 0xFF0000)
    return None
