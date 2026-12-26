"""Known data structure definitions for Apple IIGS ROM analysis.

Provides typed field definitions for common ROM and Toolbox structures,
enabling the Structure Inspector widget to overlay human-readable field
names and decoded values on raw byte data.
"""

from dataclasses import dataclass, field
from typing import Optional


@dataclass
class FieldDef:
    """Definition of a single field in a data structure."""
    name: str
    offset: int          # byte offset from structure start
    size: int            # field size in bytes (1, 2, 3, or 4)
    field_type: str      # "byte", "word", "long", "pointer", "string", "flags"
    description: str = ""
    bit_fields: dict[str, tuple[int, int]] = field(default_factory=dict)
    # bit_fields: name → (start_bit, width)  e.g. {"enable": (0, 1), "mode": (1, 3)}


@dataclass
class StructureDef:
    """Definition of a data structure."""
    name: str
    total_size: int          # total structure size in bytes
    fields: list[FieldDef]
    description: str = ""
    source: str = ""         # documentation reference

    def get_field_at(self, offset: int) -> Optional[FieldDef]:
        """Return the field that covers *offset*, or None."""
        for f in self.fields:
            if f.offset <= offset < f.offset + f.size:
                return f
        return None

    def validate(self) -> list[str]:
        """Check for definition errors (overlapping fields, etc.)."""
        errors: list[str] = []
        sorted_fields = sorted(self.fields, key=lambda f: f.offset)
        for i, f in enumerate(sorted_fields):
            if f.offset + f.size > self.total_size:
                errors.append(
                    f"Field '{f.name}' at +{f.offset} extends beyond "
                    f"structure size ({self.total_size})"
                )
            if i > 0:
                prev = sorted_fields[i - 1]
                if f.offset < prev.offset + prev.size:
                    errors.append(
                        f"Field '{f.name}' at +{f.offset} overlaps with "
                        f"'{prev.name}' at +{prev.offset}"
                    )
        return errors


# ---------------------------------------------------------------------------
# Built-in structure definitions for Apple IIGS Toolbox / ROM
# ---------------------------------------------------------------------------

KNOWN_STRUCTURES: dict[str, StructureDef] = {}


def _register(s: StructureDef) -> StructureDef:
    KNOWN_STRUCTURES[s.name] = s
    return s


# -- Tool Dispatch Table Entry (4 bytes per entry) --------------------------
_register(StructureDef(
    name="ToolDispatchEntry",
    total_size=4,
    description="Entry in the tool dispatch table. Maps a function number to a ROM address.",
    source="Apple IIGS Toolbox Reference, Volume 1",
    fields=[
        FieldDef("addr_low", 0, 2, "word",
                 "Low 16 bits of dispatch address"),
        FieldDef("addr_high", 2, 1, "byte",
                 "High byte (bank) of dispatch address"),
        FieldDef("flags", 3, 1, "byte",
                 "Entry flags",
                 bit_fields={"active": (7, 1), "reserved": (0, 7)}),
    ],
))

# -- Interrupt Vector Table Entry (3 bytes, 24-bit address) -----------------
_register(StructureDef(
    name="InterruptVectorEntry",
    total_size=3,
    description="24-bit interrupt vector pointer.",
    source="65816 Architecture Reference",
    fields=[
        FieldDef("addr_low", 0, 2, "word", "Low 16 bits of handler address"),
        FieldDef("addr_high", 2, 1, "byte", "Bank byte of handler address"),
    ],
))

# -- Event Record (GS/OS) --------------------------------------------------
_register(StructureDef(
    name="EventRecord",
    total_size=16,
    description="GS/OS event record passed to application event handlers.",
    source="Apple IIGS Toolbox Reference, Volume 1 (Event Manager)",
    fields=[
        FieldDef("what", 0, 2, "word", "Event type code"),
        FieldDef("message", 2, 4, "long", "Event-specific message"),
        FieldDef("when", 6, 4, "long", "Tick count when event occurred"),
        FieldDef("where_v", 10, 2, "word", "Mouse vertical position"),
        FieldDef("where_h", 12, 2, "word", "Mouse horizontal position"),
        FieldDef("modifiers", 14, 2, "word",
                 "Modifier key state",
                 bit_fields={
                     "activeFlag": (0, 1),
                     "btnState": (6, 1),
                     "appleKey": (8, 1),
                     "shiftKey": (9, 1),
                     "capsLock": (10, 1),
                     "optionKey": (11, 1),
                     "controlKey": (12, 1),
                 }),
    ],
))

# -- Window Record (partial — key fields for identification) ----------------
_register(StructureDef(
    name="WindowRecord",
    total_size=32,
    description="Partial GS/OS window record (first 32 bytes).",
    source="Apple IIGS Toolbox Reference, Volume 3 (Window Manager)",
    fields=[
        FieldDef("port", 0, 4, "long", "GrafPort pointer"),
        FieldDef("wDefProc", 4, 4, "long", "Window definition procedure pointer"),
        FieldDef("wRefCon", 8, 4, "long", "Application-defined reference constant"),
        FieldDef("wContDraw", 12, 4, "long", "Content draw routine pointer"),
        FieldDef("wNext", 16, 4, "long", "Next window in chain"),
        FieldDef("wTitle", 20, 4, "long", "Pointer to title string"),
        FieldDef("wStrucRgn", 24, 4, "long", "Structure region handle"),
        FieldDef("wContRgn", 28, 4, "long", "Content region handle"),
    ],
))

# -- Control Record (partial) -----------------------------------------------
_register(StructureDef(
    name="ControlRecord",
    total_size=24,
    description="Partial GS/OS control record (first 24 bytes).",
    source="Apple IIGS Toolbox Reference, Volume 3 (Control Manager)",
    fields=[
        FieldDef("ctlNext", 0, 4, "long", "Next control in chain"),
        FieldDef("ctlOwner", 4, 4, "long", "Owning window pointer"),
        FieldDef("ctlRect", 8, 8, "long", "Bounding rectangle (4 words)"),
        FieldDef("ctlFlag", 16, 1, "byte", "Control visibility/active flags"),
        FieldDef("ctlHilite", 17, 1, "byte", "Highlight state"),
        FieldDef("ctlValue", 18, 2, "word", "Current value"),
        FieldDef("ctlProc", 20, 4, "long", "Control definition procedure"),
    ],
))

# -- SmartPort Device Info Block (DIB) — 25 bytes ---------------------------
_register(StructureDef(
    name="SmartPortDIB",
    total_size=25,
    description="SmartPort Device Information Block.",
    source="Apple IIGS Firmware Reference",
    fields=[
        FieldDef("status_byte", 0, 1, "byte",
                 "Device status",
                 bit_fields={
                     "block_device": (7, 1),
                     "write_allowed": (6, 1),
                     "read_allowed": (5, 1),
                     "online": (4, 1),
                     "format_allowed": (3, 1),
                     "removable": (2, 1),
                     "interruptable": (1, 1),
                 }),
        FieldDef("block_size_low", 1, 2, "word", "Block size (low word)"),
        FieldDef("block_size_high", 3, 1, "byte", "Block size (high byte)"),
        FieldDef("id_string_length", 4, 1, "byte", "Length of ID string"),
        FieldDef("id_string", 5, 16, "string", "ASCII device identifier"),
        FieldDef("device_type", 21, 2, "word", "Device type code"),
        FieldDef("device_subtype", 23, 2, "word", "Device subtype code"),
    ],
))

# -- Memory Block Header (simplified) ---------------------------------------
_register(StructureDef(
    name="MemoryBlock",
    total_size=16,
    description="GS/OS Memory Manager block header.",
    source="Apple IIGS Toolbox Reference, Volume 1 (Memory Manager)",
    fields=[
        FieldDef("size", 0, 4, "long", "Block size including header"),
        FieldDef("owner", 4, 2, "word", "Owner ID (user ID)"),
        FieldDef("attr", 6, 2, "word",
                 "Attributes",
                 bit_fields={
                     "locked": (15, 1),
                     "fixed": (14, 1),
                     "purge_level": (8, 3),
                 }),
        FieldDef("handle", 8, 4, "long", "Master pointer handle"),
        FieldDef("prev", 12, 4, "long", "Previous block pointer"),
    ],
))
