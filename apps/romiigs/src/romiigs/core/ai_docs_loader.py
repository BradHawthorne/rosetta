"""Documentation Loader for AI Annotation.

Loads and indexes all documentation files to provide high-quality
reference context for AI-generated annotations:
- Toolbox component documentation (docs/api/toolbox/*.md)
- Firmware documentation (annotated GSFirmware docs)
- GS/OS documentation (annotated GS.OS docs)
- ROM reference materials (docs/rom/**/*.md)
- Hardware documentation (docs/hardware/**/*.md) - I/O registers, undocumented features

The documentation files serve as exemplars of the annotation quality
we want the AI to produce - academic, historically-informed, with
diagrams and architectural context.
"""

import re
import logging
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, List, Optional, Tuple, Set

logger = logging.getLogger(__name__)


@dataclass
class DocumentedFunction:
    """A function documented in the toolbox markdown."""
    name: str
    address: int
    tool_number: Optional[int] = None
    description: str = ""
    parameters: List[str] = field(default_factory=list)
    returns: str = ""
    notes: str = ""
    example_code: str = ""


@dataclass
class DocumentedDataStructure:
    """A data structure documented in the markdown."""
    name: str
    size: int = 0
    description: str = ""
    diagram: str = ""  # ASCII art diagram
    fields: List[Tuple[str, int, str]] = field(default_factory=list)  # (name, offset, description)


@dataclass
class ToolboxDocumentation:
    """Parsed documentation for a single toolbox component."""
    name: str
    tool_number: int
    bank: int
    address_start: int
    address_end: int
    size: int

    # Content sections
    purpose: str = ""
    historical_context: str = ""
    architecture_overview: str = ""
    calling_convention: str = ""
    error_handling: str = ""

    # Diagrams (ASCII art extracted from docs)
    diagrams: List[str] = field(default_factory=list)

    # Indexed content
    functions: Dict[int, DocumentedFunction] = field(default_factory=dict)  # by address
    data_structures: Dict[str, DocumentedDataStructure] = field(default_factory=dict)  # by name
    entry_points: Dict[int, str] = field(default_factory=dict)  # address -> name

    # Raw sections for context
    sections: Dict[str, str] = field(default_factory=dict)  # heading -> content

    # Full text for searching
    full_text: str = ""

    def get_context_for_address(self, address: int, radius: int = 0x100) -> str:
        """Get relevant documentation context for an address."""
        parts = []

        # Check if address is in this component's range
        if not (self.address_start <= address <= self.address_end):
            return ""

        # Add component overview
        parts.append(f"## {self.name} (Tool #{self.tool_number:02X})")
        parts.append(f"Location: ${self.address_start:06X}-${self.address_end:06X}")
        parts.append("")

        if self.purpose:
            parts.append("### Purpose")
            parts.append(self.purpose[:500])  # Limit size
            parts.append("")

        # Find relevant functions
        for func_addr, func in self.functions.items():
            if abs(func_addr - address) <= radius:
                parts.append(f"### {func.name} (${func_addr:06X})")
                if func.description:
                    parts.append(func.description[:300])
                parts.append("")

        # Find relevant entry points
        for ep_addr, ep_name in self.entry_points.items():
            if abs(ep_addr - address) <= radius:
                parts.append(f"- ${ep_addr:06X}: {ep_name}")

        return "\n".join(parts)


class DocsLoader:
    """Loads and indexes toolbox documentation files."""

    # Mapping of component names to tool numbers
    # Complete list of all 30+ documented tools
    TOOL_NUMBERS = {
        "TOOL_LOCATOR": 0x01,
        "MEMORY_MANAGER": 0x02,
        "MISC_TOOLS": 0x03,
        "QUICKDRAW": 0x04,
        "DESK_MANAGER": 0x05,
        "EVENT_MANAGER": 0x06,
        "SCHEDULER": 0x07,
        "SOUND_MANAGER": 0x08,
        "ADB_MANAGER": 0x09,
        "SANE": 0x0A,
        "INTEGER_MATH": 0x0B,
        "TEXT_TOOLS": 0x0C,
        "WINDOW_MANAGER": 0x0E,
        "MENU_MANAGER": 0x0F,
        "CONTROL_MANAGER": 0x10,
        "QDAUX": 0x12,
        "QD_AUXILIARY": 0x12,
        "PRINT_MANAGER": 0x13,
        "LINEEDIT": 0x14,
        "DIALOG_MANAGER": 0x15,
        "SCRAP_MANAGER": 0x16,
        "STANDARD_FILE": 0x17,
        "NOTE_SYNTHESIZER": 0x19,
        "NOTE_SEQUENCER": 0x1A,
        "FONT_MANAGER": 0x1B,
        "LIST_MANAGER": 0x1C,
        "ACE_TOOLS": 0x1D,
        "RESOURCE_MANAGER": 0x1E,
        "MIDI_TOOLS": 0x20,
        "VIDEO_OVERLAY": 0x21,
        "TEXTEDIT": 0x22,
        "MIDI_SYNTH": 0x23,
        "ANIMATION_TOOLKIT": 0x25,
        "MEDIA_CONTROL": 0x26,
    }

    # Bank assignments - where each tool's code resides in ROM
    TOOL_BANKS = {
        0x01: 0xFE,  # Tool Locator
        0x02: 0xFC,  # Memory Manager
        0x03: 0xFE,  # Misc Tools
        0x04: 0xFE,  # QuickDraw
        0x05: 0xFE,  # Desk Manager
        0x06: 0xFE,  # Event Manager
        0x07: 0xFC,  # Scheduler
        0x08: 0xFC,  # Sound Manager
        0x09: 0xFC,  # ADB Manager
        0x0A: 0xFC,  # SANE
        0x0B: 0xFE,  # Integer Math
        0x0C: 0xFE,  # Text Tools
        0x0E: 0xFD,  # Window Manager
        0x0F: 0xFD,  # Menu Manager
        0x10: 0xFD,  # Control Manager
        0x12: 0x00,  # QD Auxiliary (loadable)
        0x13: 0x00,  # Print Manager (loadable)
        0x14: 0xFC,  # LineEdit
        0x15: 0xFC,  # Dialog Manager
        0x16: 0xFC,  # Scrap Manager
        0x17: 0x00,  # Standard File (loadable)
        0x19: 0xFD,  # Note Synthesizer
        0x1A: 0xFD,  # Note Sequencer
        0x1B: 0xFC,  # Font Manager
        0x1C: 0xFC,  # List Manager
        0x1D: 0x00,  # ACE Tools (loadable)
        0x1E: 0x00,  # Resource Manager (loadable)
        0x20: 0x00,  # MIDI Tools (loadable)
        0x21: 0x00,  # Video Overlay (loadable)
        0x22: 0x00,  # TextEdit (loadable)
        0x23: 0x00,  # MIDI Synth (loadable)
        0x25: 0x00,  # Animation Toolkit (loadable)
        0x26: 0x00,  # Media Control (loadable)
    }

    # Firmware address ranges (Bank $FF) - maps address ranges to documentation
    FIRMWARE_RANGES = {
        # (start, end): (component_name, doc_subdir)
        (0xFF7600, 0xFF7B6F): ("Monitor Dispatcher", "Monitor"),
        (0xFF7B70, 0xFFC2FF): ("Control Panel", "Monitor"),
        (0xFFC300, 0xFFC3FF): ("Slot 3 Firmware", "Monitor"),
        (0xFFC400, 0xFFC4FF): ("Slot 4 Firmware", "Monitor"),
        (0xFFC500, 0xFFC5FF): ("SmartPort Slot 5", "SmartPort"),
        (0xFFC600, 0xFFC6FF): ("SmartPort Slot 6", "SmartPort"),
        (0xFFC800, 0xFFCFFF): ("Shared Expansion ROM", "Monitor"),
        (0xFFD000, 0xFFF7FF): ("Applesoft BASIC", "Applesoft"),
        (0xFFF800, 0xFFFFFD): ("AUTOSTART ROM", "Monitor"),
        (0xFFFFFE, 0xFFFFFF): ("CPU Vectors", "Monitor"),
    }

    # Serial/AppleTalk firmware (typically at slot 1/2/7 addresses)
    SERIAL_RANGES = {
        (0xFFC100, 0xFFC1FF): ("Serial Port 1", "Serial"),
        (0xFFC200, 0xFFC2FF): ("Serial Port 2", "Serial"),
        (0xFFC700, 0xFFC7FF): ("AppleTalk Port", "ATALK"),
    }

    def __init__(self, docs_dir: Optional[Path] = None):
        self.docs_dir = docs_dir or self._find_docs_dir()
        self.docs_base = self._resolve_docs_root(self.docs_dir)
        self.components: Dict[str, ToolboxDocumentation] = {}
        self.by_tool_number: Dict[int, ToolboxDocumentation] = {}
        self.by_address_range: List[Tuple[int, int, ToolboxDocumentation]] = []
        # Extended documentation storage
        self.firmware_docs: Dict[str, str] = {}  # component -> full text
        self.gsos_docs: Dict[str, str] = {}      # component -> full text
        self.reference_docs: Dict[str, str] = {} # topic -> full text
        self.hardware_docs: Dict[str, str] = {}  # topic -> full text (I/O registers, undocumented features)
        self.knowledge_base: Dict[str, Dict[str, str]] = {}  # bank -> {component -> full text}
        self._loaded = False
        self._extended_loaded = False

    def load_all(self) -> Dict[str, ToolboxDocumentation]:
        """Load all toolbox documentation files."""
        if self._loaded:
            return self.components

        if not self.docs_dir.exists():
            logger.warning(f"Docs directory not found: {self.docs_dir}")
            return {}

        # Find all markdown files
        md_files = list(self.docs_dir.glob("*.md"))
        logger.info(f"Found {len(md_files)} documentation files in {self.docs_dir}")

        for md_file in md_files:
            if md_file.name == "INDEX.md":
                continue  # Skip index file

            try:
                doc = self._parse_documentation(md_file)
                if doc:
                    self.components[doc.name] = doc
                    self.by_tool_number[doc.tool_number] = doc
                    self.by_address_range.append((doc.address_start, doc.address_end, doc))
                    logger.debug(f"Loaded documentation for {doc.name}")
            except Exception as e:
                logger.warning(f"Failed to parse {md_file}: {e}")

        # Sort by address for efficient lookup
        self.by_address_range.sort(key=lambda x: x[0])
        self._loaded = True

        logger.info(f"Loaded {len(self.components)} toolbox component documents")

        # Also load extended documentation
        self._load_extended_docs()

        return self.components

    def _load_extended_docs(self):
        """Load firmware, GS/OS, and reference documentation."""
        if self._extended_loaded:
            return

        # Load firmware docs from the live bank-$FF documentation tree.
        firmware_dir = self.docs_base / "rom" / "bank_ff"
        if firmware_dir.exists():
            for md_file in firmware_dir.rglob("*.md"):
                try:
                    content = md_file.read_text(encoding="utf-8")
                    rel_path = md_file.relative_to(firmware_dir)
                    key = str(rel_path.with_suffix(""))
                    self.firmware_docs[key] = content
                except Exception as e:
                    logger.debug(f"Failed to load {md_file}: {e}")
            logger.info(f"Loaded {len(self.firmware_docs)} firmware documentation files")

        # Load GS/OS docs (annotated source path, with owned api/gsos fallback)
        gsos_dir = self.docs_base / "source" / "annotated" / "GS.OS"
        if not gsos_dir.exists():
            gsos_dir = self.docs_base / "api" / "gsos"
        if gsos_dir.exists():
            for md_file in gsos_dir.rglob("*.md"):
                try:
                    content = md_file.read_text(encoding="utf-8")
                    rel_path = md_file.relative_to(gsos_dir)
                    key = str(rel_path.with_suffix(""))
                    self.gsos_docs[key] = content
                except Exception as e:
                    logger.debug(f"Failed to load {md_file}: {e}")
            logger.info(f"Loaded {len(self.gsos_docs)} GS/OS documentation files")

        # Load reference docs from BOTH docs/rom and docs/reference (different
        # content, so append rather than either/or).  docs/rom is scoped to its
        # top-level *.md (glob, not rglob) so the bank_* trees already captured
        # in the ROM knowledge base below are not double-loaded here.
        reference_sources = [
            (self.docs_base / "rom", False),        # top-level *.md only
            (self.docs_base / "reference", True),   # full legacy tree
        ]
        for ref_dir, recursive in reference_sources:
            if not ref_dir.exists():
                continue
            md_iter = ref_dir.rglob("*.md") if recursive else ref_dir.glob("*.md")
            for md_file in md_iter:
                try:
                    content = md_file.read_text(encoding="utf-8")
                    rel_path = md_file.relative_to(ref_dir)
                    key = str(rel_path.with_suffix(""))
                    self.reference_docs[key] = content
                except Exception as e:
                    logger.debug(f"Failed to load {md_file}: {e}")
        logger.info(f"Loaded {len(self.reference_docs)} reference documentation files")

        # Load hardware docs (I/O registers, undocumented features, edge cases)
        hw_dir = self.docs_base / "hardware"
        if hw_dir.exists():
            for md_file in hw_dir.rglob("*.md"):
                try:
                    content = md_file.read_text(encoding="utf-8")
                    rel_path = md_file.relative_to(hw_dir)
                    key = str(rel_path.with_suffix(""))
                    self.hardware_docs[key] = content
                except Exception as e:
                    logger.debug(f"Failed to load {md_file}: {e}")
            logger.info(f"Loaded {len(self.hardware_docs)} hardware documentation files")

        # Load ROM knowledge base (bank-organized detailed documentation)
        # This ensures equal documentation coverage across all ROM banks
        kb_dir = self.docs_base / "rom"
        if kb_dir.exists():
            total_kb_files = 0
            for bank_dir in kb_dir.iterdir():
                if bank_dir.is_dir() and bank_dir.name.startswith("bank_"):
                    bank_name = bank_dir.name  # e.g., "bank_fc", "bank_fd", "bank_fe", "bank_ff"
                    self.knowledge_base[bank_name] = {}
                    for component_dir in bank_dir.iterdir():
                        if component_dir.is_dir():
                            # Concatenate all MD files in the component directory
                            component_content = []
                            for md_file in sorted(component_dir.rglob("*.md")):
                                try:
                                    content = md_file.read_text(encoding="utf-8")
                                    component_content.append(f"# {md_file.stem}\n\n{content}")
                                    total_kb_files += 1
                                except Exception as e:
                                    logger.debug(f"Failed to load {md_file}: {e}")
                            if component_content:
                                self.knowledge_base[bank_name][component_dir.name] = "\n\n---\n\n".join(component_content)
            logger.info(f"Loaded {total_kb_files} ROM knowledge base files across {len(self.knowledge_base)} banks")

        self._extended_loaded = True

    def get_firmware_context(self, address: int) -> Optional[str]:
        """Get firmware documentation context for a Bank $FF address."""
        if not self._extended_loaded:
            self._load_extended_docs()

        # Check firmware ranges
        for (start, end), (name, subdir) in self.FIRMWARE_RANGES.items():
            if start <= address <= end:
                # Find matching docs in that subdir
                for key, content in self.firmware_docs.items():
                    if key.startswith(subdir + "/"):
                        return f"**{name} ({subdir}):**\n{content[:2000]}"
                return f"**{name}** (Bank $FF, ${address:06X})"

        # Check serial/AppleTalk ranges
        for (start, end), (name, subdir) in self.SERIAL_RANGES.items():
            if start <= address <= end:
                for key, content in self.firmware_docs.items():
                    if key.startswith(subdir + "/"):
                        return f"**{name} ({subdir}):**\n{content[:2000]}"

        return None

    def get_knowledge_base_context(self, address: int, component_hint: str = "") -> Optional[str]:
        """Get ROM knowledge base documentation for an address.

        The knowledge base is organized by ROM bank ($FC, $FD, $FE, $FF) with
        detailed per-component documentation. This ensures equal annotation
        quality across all banks.

        Note: Due to historical organization, some components may be in incorrect
        bank directories. This method searches ALL banks by component name first,
        then falls back to address-based lookup.

        Args:
            address: The ROM address to get context for.
            component_hint: Optional hint for which component (e.g., "memory_manager").

        Returns:
            Documentation text if found, None otherwise.
        """
        if not self._extended_loaded:
            self._load_extended_docs()

        # If component hint provided, search ALL banks for matching component
        # This handles cases where docs are organized in wrong bank directory
        if component_hint:
            hint_lower = component_hint.lower().replace(" ", "_").replace("-", "_")
            for bank_key, bank_docs in self.knowledge_base.items():
                for comp_name, content in bank_docs.items():
                    if hint_lower in comp_name.lower() or comp_name.lower() in hint_lower:
                        return content[:4000]  # Limit size

        # Try address-matched bank first
        bank = (address >> 16) & 0xFF
        bank_key = f"bank_{bank:02x}"

        # Search specific bank first, then all banks for address references
        banks_to_search = []
        if bank_key in self.knowledge_base:
            banks_to_search.append(bank_key)
        # Add other banks as fallback
        for other_key in self.knowledge_base:
            if other_key not in banks_to_search:
                banks_to_search.append(other_key)

        addr_str = f"${address:06X}".upper()
        addr_short = f"${address & 0xFFFF:04X}".upper()

        for search_bank in banks_to_search:
            bank_docs = self.knowledge_base.get(search_bank, {})
            for comp_name, content in bank_docs.items():
                if addr_str in content.upper() or addr_short in content.upper():
                    # Extract relevant section around the address reference
                    idx = content.upper().find(addr_str)
                    if idx == -1:
                        idx = content.upper().find(addr_short)
                    if idx >= 0:
                        # Find section boundaries
                        start = max(0, content.rfind('\n##', 0, idx))
                        end = content.find('\n##', idx + 1)
                        if end == -1:
                            end = min(len(content), idx + 2000)
                        return content[start:end].strip()[:3000]

        # If no specific match, try to infer component from address using TOOL_BANKS
        # Map bank to expected components
        bank_components = {
            0xFC: ["memory_manager", "scheduler", "sound_manager", "adb_manager",
                   "sane", "lineedit", "dialog_manager", "scrap_manager",
                   "font_manager", "list_manager"],
            0xFD: ["window_manager", "menu_manager", "control_manager",
                   "note_synth", "note_seq"],
            0xFE: ["tool_locator", "misc_tools", "quickdraw", "desk_manager",
                   "event_manager", "integer_math", "text_tools"],
            0xFF: ["monitor", "applesoft", "smartport", "serial", "diagnostics",
                   "ad3.5driver"],
        }

        expected_components = bank_components.get(bank, [])
        for exp_comp in expected_components:
            # Search all banks for this component
            for bank_key, bank_docs in self.knowledge_base.items():
                for comp_name, content in bank_docs.items():
                    if exp_comp in comp_name.lower():
                        # Return first section as overview
                        end_section = content.find('\n##', 10)
                        if end_section > 0:
                            return content[:end_section].strip()[:2000]
                        return content[:2000]

        return None

    def get_hardware_context(self, address: int) -> Optional[str]:
        """Get hardware documentation context for I/O register addresses ($C000-$C0FF).

        This is especially useful for annotating code that accesses soft switches
        and I/O registers.
        """
        if not self._extended_loaded:
            self._load_extended_docs()

        # Only provide hardware context for I/O addresses
        if not (0xC000 <= (address & 0xFFFF) <= 0xC0FF):
            return None

        io_addr = address & 0xFFFF
        parts = []

        # Search hardware docs for relevant I/O register info
        for key, content in self.hardware_docs.items():
            # Check if this doc covers I/O registers
            if "io_register" in key.lower() or "register" in key.lower():
                # Look for the specific address in the content
                addr_patterns = [
                    f"${io_addr:04X}",
                    f"${io_addr:02X}",  # Short form like $C030
                    f"\\${io_addr & 0xFF:02X}",  # Offset form
                ]
                for pattern in addr_patterns:
                    if pattern.upper() in content.upper():
                        # Extract relevant section
                        idx = content.upper().find(pattern.upper())
                        start = max(0, content.rfind('\n###', 0, idx))
                        end = content.find('\n###', idx + 1)
                        if end == -1:
                            end = min(len(content), idx + 500)
                        snippet = content[start:end].strip()
                        if snippet and snippet not in parts:
                            parts.append(snippet)
                        break

            # Also check undocumented features for edge cases
            if "undocumented" in key.lower():
                if f"${io_addr:04X}".upper() in content.upper():
                    parts.append(f"\n**Undocumented behavior notes available for ${io_addr:04X}**")

        if parts:
            return "\n\n".join(parts[:3])  # Limit to 3 sections
        return None

    def get_extended_context(self, topic: str) -> Optional[str]:
        """Get documentation on any topic (firmware, GS/OS, reference, hardware)."""
        if not self._extended_loaded:
            self._load_extended_docs()

        topic_lower = topic.lower()

        # Search firmware docs
        for key, content in self.firmware_docs.items():
            if topic_lower in key.lower():
                return content

        # Search GS/OS docs
        for key, content in self.gsos_docs.items():
            if topic_lower in key.lower():
                return content

        # Search reference docs
        for key, content in self.reference_docs.items():
            if topic_lower in key.lower():
                return content

        # Search hardware docs (I/O registers, undocumented features)
        for key, content in self.hardware_docs.items():
            if topic_lower in key.lower():
                return content

        return None

    def get_for_address(self, address: int) -> Optional[ToolboxDocumentation]:
        """Get documentation for an address.

        Prefers more specific (smaller) address ranges over broader ones.
        Also checks firmware docs for Bank $FF addresses.
        """
        if not self._loaded:
            self.load_all()

        # Find all matching components
        matches = []
        for start, end, doc in self.by_address_range:
            if start <= address <= end:
                range_size = end - start
                matches.append((range_size, doc))

        if not matches:
            # Check if this is a firmware address (Bank $FF)
            bank = (address >> 16) & 0xFF
            if bank == 0xFF:
                # Create a synthetic ToolboxDocumentation with firmware context
                fw_context = self.get_firmware_context(address)
                if fw_context:
                    # Return a minimal doc object with firmware info
                    return ToolboxDocumentation(
                        name="Firmware",
                        tool_number=0,
                        bank=0xFF,
                        address_start=address & 0xFFFF00,
                        address_end=(address & 0xFFFF00) + 0xFF,
                        size=256,
                        purpose=fw_context,
                    )
            return None

        # Sort by range size (smallest first) to get most specific match
        matches.sort(key=lambda x: x[0])
        return matches[0][1]

    def get_for_tool(self, tool_number: int) -> Optional[ToolboxDocumentation]:
        """Get documentation for a tool number."""
        if not self._loaded:
            self.load_all()
        return self.by_tool_number.get(tool_number)

    def get_context_for_annotation(
        self,
        address: int,
        component_name: Optional[str] = None
    ) -> str:
        """Get documentation context suitable for AI annotation prompts."""
        if not self._loaded:
            self.load_all()

        # Find by address or component name
        doc = None
        if component_name:
            # Normalize name to match keys
            normalized = component_name.upper().replace(" ", "_")
            doc = self.components.get(normalized)

        if not doc:
            doc = self.get_for_address(address)

        if not doc:
            return ""

        return doc.get_context_for_address(address)

    def get_example_annotations(self, component_name: Optional[str] = None) -> str:
        """Get example annotations from documentation for few-shot learning."""
        if not self._loaded:
            self.load_all()

        examples = []

        # Use specific component if provided
        if component_name:
            normalized = component_name.upper().replace(" ", "_")
            doc = self.components.get(normalized)
            if doc and doc.diagrams:
                examples.append(f"## Example from {doc.name}")
                examples.append(doc.diagrams[0][:1000])  # First diagram

        # Add generic examples from key components
        for key_component in ["MEMORY_MANAGER", "TOOL_LOCATOR", "QUICKDRAW"]:
            doc = self.components.get(key_component)
            if doc:
                if doc.historical_context:
                    examples.append(f"\n## Historical Context ({doc.name})")
                    examples.append(doc.historical_context[:800])
                    break

        return "\n".join(examples) if examples else ""

    def get_all_entry_points(self) -> Dict[int, str]:
        """Get all documented entry points across all components."""
        if not self._loaded:
            self.load_all()

        all_eps = {}
        for doc in self.components.values():
            all_eps.update(doc.entry_points)
        return all_eps

    def search_documentation(self, query: str, max_results: int = 5) -> List[Tuple[str, str]]:
        """Search ALL documentation for a query string (toolbox, firmware, GS/OS, reference)."""
        if not self._loaded:
            self.load_all()

        results = []
        query_lower = query.lower()

        # Search toolbox docs
        for name, doc in self.components.items():
            if query_lower in doc.full_text.lower():
                for section_name, content in doc.sections.items():
                    if query_lower in content.lower():
                        idx = content.lower().find(query_lower)
                        start = max(0, idx - 100)
                        end = min(len(content), idx + len(query) + 200)
                        snippet = content[start:end]
                        results.append((f"Toolbox/{doc.name}/{section_name}", snippet))
                        if len(results) >= max_results:
                            return results

        # Search firmware docs
        for key, content in self.firmware_docs.items():
            if query_lower in content.lower():
                idx = content.lower().find(query_lower)
                start = max(0, idx - 100)
                end = min(len(content), idx + len(query) + 200)
                snippet = content[start:end]
                results.append((f"Firmware/{key}", snippet))
                if len(results) >= max_results:
                    return results

        # Search GS/OS docs
        for key, content in self.gsos_docs.items():
            if query_lower in content.lower():
                idx = content.lower().find(query_lower)
                start = max(0, idx - 100)
                end = min(len(content), idx + len(query) + 200)
                snippet = content[start:end]
                results.append((f"GS.OS/{key}", snippet))
                if len(results) >= max_results:
                    return results

        # Search reference docs
        for key, content in self.reference_docs.items():
            if query_lower in content.lower():
                idx = content.lower().find(query_lower)
                start = max(0, idx - 100)
                end = min(len(content), idx + len(query) + 200)
                snippet = content[start:end]
                results.append((f"Reference/{key}", snippet))
                if len(results) >= max_results:
                    return results

        # Search hardware docs (I/O registers, undocumented features)
        for key, content in self.hardware_docs.items():
            if query_lower in content.lower():
                idx = content.lower().find(query_lower)
                start = max(0, idx - 100)
                end = min(len(content), idx + len(query) + 200)
                snippet = content[start:end]
                results.append((f"Hardware/{key}", snippet))
                if len(results) >= max_results:
                    return results

        # Search ROM knowledge base (bank-organized detailed docs)
        for bank_name, components in self.knowledge_base.items():
            for comp_name, content in components.items():
                if query_lower in content.lower():
                    idx = content.lower().find(query_lower)
                    start = max(0, idx - 100)
                    end = min(len(content), idx + len(query) + 200)
                    snippet = content[start:end]
                    results.append((f"ROM-KB/{bank_name}/{comp_name}", snippet))
                    if len(results) >= max_results:
                        return results

        return results

    def get_bank_coverage(self) -> Dict[int, Dict[str, any]]:
        """Get documentation coverage statistics for each ROM bank.

        This helps identify banks that need more documentation for
        equal annotation quality.

        Returns:
            Dict mapping bank number to coverage info:
            {
                0xFC: {"toolbox": 5, "knowledge_base": 10, "total": 15, "coverage": "good"},
                0xFD: {"toolbox": 3, "knowledge_base": 8, "total": 11, "coverage": "good"},
                0xFE: {"toolbox": 4, "knowledge_base": 3, "total": 7, "coverage": "medium"},
                0xFF: {"toolbox": 0, "knowledge_base": 7, "firmware": 10, "total": 17, "coverage": "good"},
            }
        """
        if not self._loaded:
            self.load_all()

        coverage = {}

        # ROM banks in Apple IIGS
        for bank in [0xFC, 0xFD, 0xFE, 0xFF]:
            bank_key = f"bank_{bank:02x}"
            info = {
                "toolbox": 0,
                "knowledge_base": 0,
                "firmware": 0,
                "total": 0,
            }

            # Count toolbox docs for this bank
            for tool_num, tool_bank in self.TOOL_BANKS.items():
                if tool_bank == bank:
                    if tool_num in self.by_tool_number:
                        info["toolbox"] += 1

            # Count knowledge base docs
            if bank_key in self.knowledge_base:
                info["knowledge_base"] = len(self.knowledge_base[bank_key])

            # Count firmware docs (mainly for bank $FF)
            if bank == 0xFF:
                info["firmware"] = len(self.firmware_docs)

            info["total"] = info["toolbox"] + info["knowledge_base"] + info["firmware"]

            # Assess coverage quality
            if info["total"] >= 10:
                info["coverage"] = "good"
            elif info["total"] >= 5:
                info["coverage"] = "medium"
            elif info["total"] >= 1:
                info["coverage"] = "low"
            else:
                info["coverage"] = "none"

            coverage[bank] = info

        return coverage

    def get_fallback_context_for_bank(self, bank: int) -> str:
        """Get general context for a bank when no specific component is matched.

        This provides baseline context for under-documented areas to ensure
        minimum annotation quality across all banks.
        """
        if not self._extended_loaded:
            self._load_extended_docs()

        bank_info = {
            0xFC: """Bank $FC contains foundational toolbox managers:
- Memory Manager (Tool #02): Handle-based memory allocation, heap management
- Scheduler (Tool #07): Background task scheduling, heartbeat interrupts
- Sound Manager (Tool #08): Ensoniq DOC chip control, waveform synthesis
- ADB Manager (Tool #09): Apple Desktop Bus communication (keyboard, mouse)
- SANE (Tool #0A): Standard Apple Numeric Environment for floating-point
- LineEdit (Tool #14): Single-line text editing
- Dialog Manager (Tool #15): Modal/modeless dialog boxes
- Scrap Manager (Tool #16): Clipboard/cut-paste support
- Font Manager (Tool #1B): Font loading and rendering
- List Manager (Tool #1C): Scrollable list controls

These managers provide core system services used by applications and other tools.""",

            0xFD: """Bank $FD contains UI and audio toolbox components:
- Window Manager (Tool #0E): Window creation, management, and events
- Menu Manager (Tool #0F): Menu bar, pull-down menus, keyboard equivalents
- Control Manager (Tool #10): Buttons, checkboxes, scroll bars, custom controls
- Note Synthesizer (Tool #19): Simple sound generation
- Note Sequencer (Tool #1A): MIDI-like note sequencing

These tools implement the Apple IIGS desktop user interface, following
patterns established by the Macintosh Toolbox but adapted for the 65816.""",

            0xFE: """Bank $FE contains core toolbox and system services:
- Tool Locator (Tool #01): Tool loading, dispatch, version management
- Misc Tools (Tool #03): Utility functions, string handling
- QuickDraw (Tool #04): 2D graphics, drawing primitives, regions
- Desk Manager (Tool #05): Desk accessories, system menu handling
- Event Manager (Tool #06): Mouse, keyboard, and update event dispatch
- Integer Math (Tool #0B): Fast 16/32-bit integer arithmetic
- Text Tools (Tool #0C): Character classification, string utilities

This bank contains the most frequently called toolbox routines.""",

            0xFF: """Bank $FF contains Apple IIGS firmware:
- Monitor ($FF/6000-$FF/7FFF): Built-in machine language monitor
- Applesoft BASIC ($FF/D000-$FF/F7FF): BASIC interpreter from Apple II heritage
- SmartPort ($FF/C500-$FF/C5FF): Block device protocol for drives
- Serial firmware: Z8530 SCC chip control for serial/AppleTalk
- Diagnostics: Power-on self-test and hardware verification
- Disk 3.5 driver: 3.5" floppy disk controller support

The firmware bank provides Apple II compatibility and low-level hardware
access, bridging the 6502 heritage with 65816 native mode.""",
        }

        return bank_info.get(bank, f"ROM Bank ${bank:02X} - No detailed context available")

    def get_all_docs_summary(self) -> Dict[str, int]:
        """Get summary of all loaded documentation."""
        if not self._loaded:
            self.load_all()

        # Count knowledge base entries
        kb_count = sum(len(components) for components in self.knowledge_base.values())

        return {
            "toolbox": len(self.components),
            "firmware": len(self.firmware_docs),
            "gsos": len(self.gsos_docs),
            "reference": len(self.reference_docs),
            "hardware": len(self.hardware_docs),
            "knowledge_base": kb_count,
            "knowledge_base_banks": len(self.knowledge_base),
            "total": len(self.components) + len(self.firmware_docs) +
                     len(self.gsos_docs) + len(self.reference_docs) +
                     len(self.hardware_docs) + kb_count,
        }

    def _parse_documentation(self, path: Path) -> Optional[ToolboxDocumentation]:
        """Parse a single documentation file."""
        content = path.read_text(encoding='utf-8', errors='replace')

        # Extract component name from filename
        name = path.stem.upper()
        tool_number = self.TOOL_NUMBERS.get(name, 0)
        bank = self.TOOL_BANKS.get(tool_number, 0xFC)

        # Parse metadata table at top
        address_start, address_end, size = self._extract_address_info(content)
        if address_start == 0:
            # Default based on bank
            address_start = bank << 16
            address_end = address_start + 0xFFFF
            size = 0x10000

        doc = ToolboxDocumentation(
            name=name.replace("_", " ").title(),
            tool_number=tool_number,
            bank=bank,
            address_start=address_start,
            address_end=address_end,
            size=size,
            full_text=content,
        )

        # Parse sections
        sections = self._split_into_sections(content)
        doc.sections = sections

        # Extract key content - prioritize longer, richer content
        for section_name, section_content in sections.items():
            section_lower = section_name.lower()

            if section_name == "Purpose" or section_lower == "purpose":
                # Exact match for "Purpose" section - always use this (highest priority)
                lines = section_content.split('\n')
                prose_lines = []
                skip_until_blank = False
                for line in lines:
                    stripped = line.strip()
                    # Skip markdown tables (start with |)
                    if stripped.startswith('|'):
                        skip_until_blank = True
                        continue
                    # Skip table separator lines
                    if stripped.startswith('|-') or stripped.startswith('|:'):
                        continue
                    # Reset after blank line
                    if not stripped:
                        skip_until_blank = False
                        continue
                    # Add prose content
                    if not skip_until_blank and stripped:
                        prose_lines.append(line)
                prose = '\n'.join(prose_lines).strip()
                # Always use Purpose section content (highest priority)
                doc.purpose = prose[:2000] if prose else section_content.strip()[:2000]
            elif "overview" in section_lower:
                # Use Overview only as fallback if no Purpose found
                if not doc.purpose:
                    doc.purpose = section_content[:2000]
            elif "historical context" in section_lower:
                # Prefer "Historical Context" over just "history"
                doc.historical_context = section_content[:4000]
            elif "history" in section_lower and not doc.historical_context:
                # Only use "history" if no "Historical Context" found
                if "revision" not in section_lower and "change" not in section_lower:
                    doc.historical_context = section_content[:3000]
            elif "architecture" in section_lower or "memory layout" in section_lower:
                if len(section_content) > len(doc.architecture_overview):
                    doc.architecture_overview = section_content[:3000]
            elif "design" in section_lower and "rationale" in section_lower:
                if not doc.architecture_overview:
                    doc.architecture_overview = section_content[:3000]
            elif "calling" in section_lower or "convention" in section_lower:
                doc.calling_convention = section_content[:1500]
            elif "error" in section_lower and "handling" in section_lower:
                doc.error_handling = section_content[:1500]

        # If no historical context found in sections, look for "Why" subsections
        if not doc.historical_context:
            for section_name, section_content in sections.items():
                if section_name.lower().startswith("why"):
                    doc.historical_context = f"### {section_name}\n\n{section_content[:3000]}"
                    break

        # Extract diagrams (ASCII art in code blocks)
        doc.diagrams = self._extract_diagrams(content)

        # Extract entry points
        doc.entry_points = self._extract_entry_points(content)

        # Extract function definitions
        doc.functions = self._extract_functions(content, address_start)

        return doc

    def _extract_address_info(self, content: str) -> Tuple[int, int, int]:
        """Extract address range from documentation."""
        # Look for table with Address Range
        range_match = re.search(
            r'Address Range\s*\|\s*\$([0-9A-Fa-f]+)\s*-\s*\$([0-9A-Fa-f]+)',
            content
        )
        if range_match:
            start = int(range_match.group(1), 16)
            end = int(range_match.group(2), 16)
            return start, end, end - start + 1

        # Alternative: Location | Bank $XX, Offset $XXXX
        loc_match = re.search(
            r'Location\s*\|\s*Bank\s*\$([0-9A-Fa-f]+),?\s*Offset\s*\$([0-9A-Fa-f]+)',
            content
        )
        if loc_match:
            bank = int(loc_match.group(1), 16)
            offset = int(loc_match.group(2), 16)
            start = (bank << 16) | offset
            # Look for size
            size_match = re.search(r'Size\s*\|\s*([\d,]+)\s*bytes', content)
            if size_match:
                size = int(size_match.group(1).replace(",", ""))
                return start, start + size - 1, size
            return start, start + 0x1FFF, 0x2000  # Default 8KB

        return 0, 0, 0

    def _split_into_sections(self, content: str) -> Dict[str, str]:
        """Split markdown into sections by ## headings only.

        Preserves ### subsections within their parent section.
        """
        sections = {}
        current_heading = "Introduction"
        current_content = []

        for line in content.split('\n'):
            # Only split on ## headings (not ###)
            heading_match = re.match(r'^##\s+(.+)$', line)
            if heading_match:
                # Save previous section
                if current_content:
                    sections[current_heading] = '\n'.join(current_content)
                current_heading = heading_match.group(1)
                current_content = []
            else:
                current_content.append(line)

        # Save last section
        if current_content:
            sections[current_heading] = '\n'.join(current_content)

        return sections

    def _extract_diagrams(self, content: str) -> List[str]:
        """Extract ASCII art diagrams from code blocks."""
        diagrams = []

        # Find fenced code blocks that look like diagrams
        code_blocks = re.findall(r'```[^\n]*\n(.*?)```', content, re.DOTALL)

        for block in code_blocks:
            # Check if it looks like ASCII art (has box-drawing chars or alignment)
            if any(c in block for c in ['┌', '│', '├', '└', '─', '═', '+', '|', '-']):
                diagrams.append(block.strip())
            # Or has clear diagram structure
            elif block.count('\n') > 3 and ('  ' in block or '\t' in block):
                diagrams.append(block.strip())

        return diagrams[:10]  # Limit to 10 diagrams

    def _extract_entry_points(self, content: str) -> Dict[int, str]:
        """Extract entry point addresses and names."""
        entry_points = {}

        # Look for patterns like: $FC0000: FunctionName or FunctionName ($FC0000)
        patterns = [
            r'\$([0-9A-Fa-f]{6})[:\s]+([A-Za-z_][A-Za-z0-9_]*)',
            r'([A-Za-z_][A-Za-z0-9_]*)\s*\(\$([0-9A-Fa-f]{6})\)',
            r'\|\s*\$([0-9A-Fa-f]{6})\s*\|\s*([A-Za-z_][A-Za-z0-9_]*)',
        ]

        for pattern in patterns:
            for match in re.finditer(pattern, content):
                if pattern.startswith(r'([A-Za-z'):
                    name, addr = match.groups()
                else:
                    addr, name = match.groups()

                try:
                    address = int(addr, 16)
                    if 0xFC0000 <= address <= 0xFFFFFF:
                        entry_points[address] = name
                except ValueError:
                    pass

        return entry_points

    def _extract_functions(self, content: str, base_address: int) -> Dict[int, DocumentedFunction]:
        """Extract function documentation."""
        functions = {}

        # Look for function documentation patterns
        # ### FunctionName ($ADDR) or ### FunctionName
        func_pattern = re.compile(
            r'^###\s+([A-Za-z_][A-Za-z0-9_]*)\s*(?:\(\$([0-9A-Fa-f]+)\))?',
            re.MULTILINE
        )

        for match in func_pattern.finditer(content):
            name = match.group(1)
            addr_str = match.group(2)

            if addr_str:
                try:
                    address = int(addr_str, 16)
                except ValueError:
                    continue
            else:
                continue  # Skip functions without addresses

            # Extract description (text after the heading until next heading)
            start = match.end()
            end_match = re.search(r'\n#{2,3}\s+', content[start:])
            if end_match:
                description = content[start:start + end_match.start()].strip()
            else:
                description = content[start:start + 500].strip()

            functions[address] = DocumentedFunction(
                name=name,
                address=address,
                description=description[:500],
            )

        return functions

    def _find_docs_dir(self) -> Path:
        """Locate docs/api/toolbox at the Rosetta repo root (CWD-independent).

        Uses the shared marker-based resolver so resolution never depends on the
        caller's file depth or the current working directory.
        """
        from .paths import find_toolbox_docs

        resolved = find_toolbox_docs()
        if resolved.exists():
            return resolved
        # CWD-relative last resort (new layout, then legacy layout).
        for rel in (Path("docs/api/toolbox"), Path("docs/toolbox")):
            if rel.exists():
                return rel.resolve()
        return Path("docs/api/toolbox")

    def _resolve_docs_root(self, docs_dir: Path) -> Path:
        """Resolve docs root from a toolbox docs directory."""
        docs_dir = docs_dir.resolve()
        if docs_dir.parts[-2:] == ("api", "toolbox"):
            return docs_dir.parent.parent
        if docs_dir.name == "toolbox":
            return docs_dir.parent
        return docs_dir


# Global instance for convenience
_default_loader: Optional[DocsLoader] = None


def get_docs_loader() -> DocsLoader:
    """Get the default documentation loader."""
    global _default_loader
    if _default_loader is None:
        _default_loader = DocsLoader()
        _default_loader.load_all()
    return _default_loader
