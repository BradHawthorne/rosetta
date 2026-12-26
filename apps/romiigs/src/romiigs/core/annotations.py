"""Annotation loading from markdown documentation files.

This module provides the bridge between human-readable MD documentation
(the intermediate validation reference) and the ROM Explorer UI.

It parses:
- ROM4_VALIDATION.md for component signatures and checksums
- Annotated source MD files for inline comments
- Entry point definitions from documentation
- Machine-readable JSON annotation blocks (ROMIIGS_ANNOTATIONS, with the
  legacy ROM_EXPLORER_ANNOTATIONS marker accepted for backward compatibility)
"""

import json
import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import Optional, Any, TYPE_CHECKING

from .logging_config import get_logger

if TYPE_CHECKING:
    from .toolbox_md_parser import ToolboxDocumentation

logger = get_logger(__name__)

# Emit the "ROM4_VALIDATION.md absent" notice only once per process so an
# on-demand loader that re-runs per ROM does not spam the log.
_warned_missing_validation = False


# Canonical machine-readable annotation block marker.  Write this one.
ANNOTATION_MARKER = "ROMIIGS_ANNOTATIONS"
# Legacy marker, accepted on read for backward compatibility.  Every
# annotated GS firmware doc shipped to date embeds this name, so it must
# keep parsing even though new docs use ANNOTATION_MARKER.
LEGACY_ANNOTATION_MARKER = "ROM_EXPLORER_ANNOTATIONS"
# Matches an HTML-comment annotation block opened by either marker and
# captures the JSON payload between the marker line and the closing ``-->``.
ANNOTATION_MARKER_RE = re.compile(
    r'<!--\s*(?:' + ANNOTATION_MARKER + r'|' + LEGACY_ANNOTATION_MARKER + r')\s*\n(.*?)\n-->',
    re.DOTALL,
)


@dataclass
class ComponentSignature:
    """Validation signature for a ROM component."""
    name: str
    address: int
    size: int
    entry_signature: bytes = b""
    checksum: str = ""
    doc_ref: str = ""


@dataclass
class EntryPointDef:
    """Entry point definition from documentation."""
    address: int
    name: str
    bytes_pattern: bytes = b""
    instruction: str = ""
    purpose: str = ""


@dataclass
class InlineAnnotation:
    """Inline annotation for a specific address range."""
    address: int
    end_address: int
    label: str = ""
    comment: str = ""
    source_ref: str = ""


@dataclass
class RichEntryPoint:
    """Rich entry point with full metadata from JSON annotations."""
    address: int
    name: str
    convention: str = ""  # jsr, jmp, inline_params, irq_vector, etc.
    purpose: str = ""
    inputs: dict[str, str] = field(default_factory=dict)  # e.g., {"A": "character"}
    outputs: dict[str, str] = field(default_factory=dict)  # e.g., {"C": "error_flag"}
    component: str = ""


@dataclass
class InterruptVector:
    """Interrupt vector definition."""
    address: int
    name: str
    source: str = ""  # e.g., "SCC Ch A", "VGC", "Mega II"
    purpose: str = ""


@dataclass
class DataStructure:
    """Data structure definition from annotations."""
    address: int
    name: str
    size: int = 0
    fields: dict[str, Any] = field(default_factory=dict)
    component: str = ""


@dataclass
class HardwareRegister:
    """Hardware register definition from annotations."""
    address: int
    name: str
    purpose: str = ""
    component: str = ""


@dataclass
class ComponentAnnotations:
    """Rich annotations for a single component from JSON block."""
    name: str
    version: str = ""
    quality_rating: str = ""
    entry_points: list[RichEntryPoint] = field(default_factory=list)
    interrupt_vectors: list[InterruptVector] = field(default_factory=list)
    data_structures: list[DataStructure] = field(default_factory=list)
    hardware_registers: list[HardwareRegister] = field(default_factory=list)
    call_graph_ref: str = ""  # Reference to Mermaid diagram in doc
    validation_signature: str = ""
    raw_json: dict = field(default_factory=dict)


@dataclass
class RomAnnotations:
    """Container for all annotations for a ROM."""
    rom_type: str = ""
    components: list[ComponentSignature] = field(default_factory=list)
    entry_points: list[EntryPointDef] = field(default_factory=list)
    inline_annotations: list[InlineAnnotation] = field(default_factory=list)
    bank_checksums: dict[int, str] = field(default_factory=dict)
    # Rich annotations from JSON blocks
    component_annotations: dict[str, ComponentAnnotations] = field(default_factory=dict)
    rich_entry_points: list[RichEntryPoint] = field(default_factory=list)
    interrupt_vectors: list[InterruptVector] = field(default_factory=list)
    data_structures: list[DataStructure] = field(default_factory=list)
    hardware_registers: list[HardwareRegister] = field(default_factory=list)

    def get_annotation_at(self, address: int) -> Optional[InlineAnnotation]:
        """Get annotation at a specific address."""
        for ann in self.inline_annotations:
            if ann.address <= address < ann.end_address:
                return ann
        return None

    def get_entry_point_at(self, address: int) -> Optional[EntryPointDef]:
        """Get entry point at a specific address."""
        for ep in self.entry_points:
            if ep.address == address:
                return ep
        return None

    def get_rich_entry_point_at(self, address: int) -> Optional[RichEntryPoint]:
        """Get rich entry point with full metadata at address."""
        for ep in self.rich_entry_points:
            if ep.address == address:
                return ep
        return None

    def get_component_at(self, address: int) -> Optional[ComponentSignature]:
        """Get component containing address."""
        for comp in self.components:
            if comp.address <= address < comp.address + comp.size:
                return comp
        return None

    def get_interrupt_vector_at(self, address: int) -> Optional[InterruptVector]:
        """Get interrupt vector at address."""
        for vec in self.interrupt_vectors:
            if vec.address == address:
                return vec
        return None

    def get_data_structure_at(self, address: int) -> Optional[tuple[DataStructure, int]]:
        """Get data structure containing address and offset within it.

        Returns (DataStructure, offset) if found, None otherwise.
        """
        for ds in self.data_structures:
            if ds.size > 0 and ds.address <= address < ds.address + ds.size:
                return (ds, address - ds.address)
        return None

    def get_hardware_register_at(self, address: int) -> Optional[HardwareRegister]:
        """Get hardware register at exact address."""
        for reg in self.hardware_registers:
            if reg.address == address:
                return reg
        return None


class AnnotationLoader:
    """Loads annotations from markdown documentation files."""

    def __init__(self, doc_base: Optional[Path] = None):
        """Initialize with documentation base path."""
        # Resolve the repo-root docs/ tree via the shared marker-based resolver
        # (CWD-independent; not a fragile Path(__file__).parents count).
        from .paths import find_docs_base

        docs_base = find_docs_base()

        if doc_base:
            self.doc_base = doc_base
        else:
            # Firmware annotations live in the live bank-$FF documentation tree.
            self.doc_base = docs_base / "rom" / "bank_ff"
        self.validation_path = docs_base / "components"

    def load_rom4_validation(self) -> RomAnnotations:
        """Load ROM4 validation data from ROM4_VALIDATION.md.

        ``ROM4_VALIDATION.md`` is an OPTIONAL, uncommitted reference file that
        lives at ``docs/components/ROM4_VALIDATION.md`` (repo-root docs tree,
        resolved CWD-independently via :func:`find_docs_base`).  It is not
        shipped with the repository, so when it is absent this method returns an
        empty :class:`RomAnnotations` and logs a one-time notice rather than
        failing silently.  The file is never fabricated.
        """
        global _warned_missing_validation
        annotations = RomAnnotations(rom_type="ROM4")

        validation_file = self.validation_path / "ROM4_VALIDATION.md"
        if not validation_file.exists():
            if not _warned_missing_validation:
                logger.info(
                    "ROM4_VALIDATION.md not present at %s - validation skipped "
                    "(optional/uncommitted reference file; not fabricated)",
                    validation_file,
                )
                _warned_missing_validation = True
            return annotations

        content = validation_file.read_text(encoding='utf-8')

        # Parse bank checksums
        self._parse_bank_checksums(content, annotations)

        # Parse component signatures
        self._parse_component_signatures(content, annotations)

        # Parse entry points
        self._parse_entry_points(content, annotations)

        return annotations

    def _parse_bank_checksums(self, content: str, annotations: RomAnnotations):
        """Parse bank checksum table from validation MD."""
        # Look for bank checksum table
        # | $FC | 0x00000 | dbe41a805ace | Toolbox Dispatch |
        pattern = r'\|\s*\$([A-F0-9]{2})\s*\|\s*0x[0-9a-f]+\s*\|\s*([a-f0-9]+)\s*\|'

        for match in re.finditer(pattern, content, re.IGNORECASE):
            bank_num = int(match.group(1), 16)
            checksum = match.group(2)
            annotations.bank_checksums[bank_num] = checksum

    def _parse_component_signatures(self, content: str, annotations: RomAnnotations):
        """Parse component signature sections from validation MD."""
        # Parse sections like:
        # ### Serial Driver ($FF0000)
        # | Address | $FF0000 - $FF0FFF |
        # | Size | 4,096 bytes |
        # | Entry Signature | `4C 0C 00...` |

        # Find component sections
        section_pattern = r'### ([A-Za-z0-9./\s]+) \(\$([A-F0-9]+)\)'

        for match in re.finditer(section_pattern, content):
            name = match.group(1).strip()
            address = int(match.group(2), 16)

            # Find the section content (until next ### or end)
            section_start = match.end()
            next_section = content.find('###', section_start)
            section_content = content[section_start:next_section if next_section != -1 else None]

            # Extract size
            size = 0
            size_match = re.search(r'\|\s*Size\s*\|\s*([\d,]+)\s*bytes?\s*\|', section_content)
            if size_match:
                size = int(size_match.group(1).replace(',', ''))

            # Extract entry signature
            entry_sig = b""
            sig_match = re.search(r'\|\s*Entry Signature\s*\|\s*`([0-9A-F\s]+)`\s*\|', section_content, re.IGNORECASE)
            if sig_match:
                hex_str = sig_match.group(1).replace(' ', '')
                try:
                    entry_sig = bytes.fromhex(hex_str)
                except ValueError:
                    pass

            # Extract doc reference
            doc_ref = ""
            doc_match = re.search(r'\|\s*Documentation\s*\|\s*`([^`]+)`\s*\|', section_content)
            if doc_match:
                doc_ref = doc_match.group(1)

            comp = ComponentSignature(
                name=name,
                address=address,
                size=size,
                entry_signature=entry_sig,
                doc_ref=doc_ref
            )
            annotations.components.append(comp)

    def _parse_entry_points(self, content: str, annotations: RomAnnotations):
        """Parse entry point tables from validation MD."""
        # Parse tables like:
        # | $0000 | $FF0000 | 4C 0C 00 | JMP $000C | BASIC entry |
        pattern = r'\|\s*\$[0-9A-F]+\s*\|\s*\$([0-9A-F]+)\s*\|\s*([0-9A-F\s]+)\s*\|\s*([A-Z]+[^|]*)\s*\|\s*([^|]+)\s*\|'

        for match in re.finditer(pattern, content, re.IGNORECASE):
            address = int(match.group(1), 16)
            hex_bytes = match.group(2).strip().replace(' ', '')
            instruction = match.group(3).strip()
            purpose = match.group(4).strip()

            try:
                bytes_pattern = bytes.fromhex(hex_bytes)
            except ValueError:
                bytes_pattern = b""

            ep = EntryPointDef(
                address=address,
                name=purpose.replace(' ', '_').upper()[:20],
                bytes_pattern=bytes_pattern,
                instruction=instruction,
                purpose=purpose
            )
            annotations.entry_points.append(ep)

    def _parse_address(self, addr_str: str) -> int:
        """Parse address string like '0xFF0000' or '$FF0000' to int."""
        addr_str = addr_str.strip()
        if addr_str.startswith('0x') or addr_str.startswith('0X'):
            return int(addr_str, 16)
        elif addr_str.startswith('$'):
            return int(addr_str[1:], 16)
        else:
            return int(addr_str, 16)

    def load_json_annotations(self, component_name: str) -> Optional[ComponentAnnotations]:
        """Load machine-readable JSON annotations from component MD file.

        Parses blocks like:
        <!-- ROMIIGS_ANNOTATIONS
        { "component": "Monitor", ... }
        -->

        ``ROMIIGS_ANNOTATIONS`` is the canonical marker. The legacy
        ``ROM_EXPLORER_ANNOTATIONS`` marker (used by every annotated
        firmware doc shipped to date) is still accepted on read so older
        documentation keeps loading unchanged; see ``ANNOTATION_MARKER_RE``.
        """
        doc_files = {
            "Serial": "Serial/Serial.md",
            "SmartPort": "SmartPort/SmartPort.md",
            "Monitor": "Monitor/Monitor.md",
            "AD3.5": "AD3.5Driver/AD3.5Driver.md",
            "Diagnostics": "Diagnostics/Diagnostics.md",
            "Applesoft": "Applesoft/Applesoft.md",
            "ATALK": "ATALK/ATALK.md",
        }

        doc_file = doc_files.get(component_name)
        if not doc_file:
            return None

        doc_path = self.doc_base / doc_file
        if not doc_path.exists():
            return None

        content = doc_path.read_text(encoding='utf-8')

        # Find JSON annotation block (canonical or legacy marker).
        match = ANNOTATION_MARKER_RE.search(content)
        if not match:
            return None

        try:
            json_data = json.loads(match.group(1))
        except json.JSONDecodeError:
            return None

        # Build ComponentAnnotations from JSON
        comp_ann = ComponentAnnotations(
            name=json_data.get('component', component_name),
            version=json_data.get('version', ''),
            quality_rating=json_data.get('quality_rating', ''),
            call_graph_ref=json_data.get('call_graph', ''),
            validation_signature=json_data.get('validation_signature', ''),
            raw_json=json_data
        )

        # Parse entry points
        for ep_data in json_data.get('entry_points', []):
            ep = RichEntryPoint(
                address=self._parse_address(ep_data.get('address', '0')),
                name=ep_data.get('name', ''),
                convention=ep_data.get('convention', ''),
                purpose=ep_data.get('purpose', ''),
                inputs=ep_data.get('inputs', {}),
                outputs=ep_data.get('outputs', {}),
                component=comp_ann.name
            )
            comp_ann.entry_points.append(ep)

        # Parse interrupt vectors if present
        if 'interrupt_vectors' in json_data:
            vec_data = json_data['interrupt_vectors']
            base_addr = self._parse_address(vec_data.get('base', '0'))
            for i, vec_name in enumerate(vec_data.get('vectors', [])):
                vec = InterruptVector(
                    address=base_addr + (i * 4),  # 4 bytes per vector (JML)
                    name=vec_name,
                    source='',
                    purpose=''
                )
                comp_ann.interrupt_vectors.append(vec)

        # Parse RAM vectors if present (for ATALK)
        if 'ram_vectors' in json_data:
            vec_data = json_data['ram_vectors']
            base_addr = self._parse_address(vec_data.get('base', '0'))
            for vec_info in vec_data.get('vectors', []):
                offset = self._parse_address(vec_info.get('offset', '0'))
                vec = InterruptVector(
                    address=base_addr + offset,
                    name=vec_info.get('name', ''),
                    source='RAM',
                    purpose=''
                )
                comp_ann.interrupt_vectors.append(vec)

        # Parse data structures if present
        for ds_data in json_data.get('data_structures', []):
            ds = DataStructure(
                address=self._parse_address(ds_data.get('address', '0')),
                name=ds_data.get('name', ''),
                size=ds_data.get('size', 0),
                fields=ds_data.get('layout', ds_data.get('fields', {})),
                component=comp_ann.name
            )
            comp_ann.data_structures.append(ds)

        # Parse hardware registers if present
        for reg_data in json_data.get('hardware_registers', []):
            reg = HardwareRegister(
                address=self._parse_address(reg_data.get('address', '0')),
                name=reg_data.get('name', ''),
                purpose=reg_data.get('purpose', ''),
                component=comp_ann.name
            )
            comp_ann.hardware_registers.append(reg)

        return comp_ann

    def load_component_annotations(self, component_name: str) -> list[InlineAnnotation]:
        """Load inline annotations from component documentation."""
        annotations = []

        # Map component names to doc files
        doc_files = {
            "Serial": "Serial/Serial.md",
            "SmartPort": "SmartPort/SmartPort.md",
            "Monitor": "Monitor/Monitor.md",
            "AD3.5": "AD3.5Driver/AD3.5Driver.md",
            "Diagnostics": "Diagnostics/Diagnostics.md",
            "Applesoft": "Applesoft/Applesoft.md",
            "ATALK": "ATALK/ATALK.md",
        }

        doc_file = doc_files.get(component_name)
        if not doc_file:
            return annotations

        doc_path = self.doc_base / doc_file
        if not doc_path.exists():
            return annotations

        content = doc_path.read_text(encoding='utf-8')

        # Parse address annotations from code blocks
        # Look for patterns like:
        # ```
        # FF0000: 4C 0C 00    JMP $000C    ; BASIC entry point
        # ```
        code_pattern = r'([A-F0-9]{4,6}):\s*[A-F0-9\s]+\s+[A-Z]{2,4}[^;\n]*;\s*(.+)'

        for match in re.finditer(code_pattern, content, re.IGNORECASE):
            address = int(match.group(1), 16)
            comment = match.group(2).strip()

            # Most annotations span a single instruction (1-4 bytes)
            ann = InlineAnnotation(
                address=address,
                end_address=address + 4,
                comment=comment,
                source_ref=doc_file
            )
            annotations.append(ann)

        # Parse labeled addresses from headers
        # ## $FF0000 - BASIC_ENTRY
        label_pattern = r'##\s*\$([A-F0-9]+)\s*[-:]\s*([A-Z0-9_]+)'

        for match in re.finditer(label_pattern, content, re.IGNORECASE):
            address = int(match.group(1), 16)
            label = match.group(2)

            # Check if we already have an annotation at this address
            existing = next((a for a in annotations if a.address == address), None)
            if existing:
                existing.label = label
            else:
                ann = InlineAnnotation(
                    address=address,
                    end_address=address + 4,
                    label=label,
                    source_ref=doc_file
                )
                annotations.append(ann)

        return annotations

    def load_toolbox_annotations(self, toolbox_docs_path: Optional[Path] = None) -> dict[str, 'ToolboxDocumentation']:
        """Load annotations from toolbox MD documentation files.

        Args:
            toolbox_docs_path: Path to toolbox documentation directory.
                             Defaults to docs/api/toolbox (project root), with legacy fallback.

        Returns:
            Dictionary mapping component names to ToolboxDocumentation.
        """
        from .toolbox_md_parser import ToolboxMdParser

        if toolbox_docs_path is None:
            # Resolve docs/api/toolbox via the shared marker-based resolver
            # (CWD-independent), with a CWD-relative last resort.
            from .paths import find_toolbox_docs

            resolved = find_toolbox_docs()
            if resolved.exists():
                toolbox_docs_path = resolved
            else:
                for rel in (Path("docs/api/toolbox"), Path("docs/toolbox")):
                    if rel.exists():
                        toolbox_docs_path = rel.resolve()
                        break
            if toolbox_docs_path is None:
                toolbox_docs_path = Path("docs/api/toolbox")
        docs_path = toolbox_docs_path
        parser = ToolboxMdParser(docs_path)
        return parser.parse_all()

    def merge_toolbox_documentation(
        self,
        annotations: RomAnnotations,
        toolbox_docs: dict[str, 'ToolboxDocumentation']
    ) -> None:
        """Merge toolbox documentation into RomAnnotations.

        Converts ToolboxDocumentation entry points, functions, and structures
        into RomAnnotations format for use in the annotation overlay.

        Args:
            annotations: RomAnnotations to merge into.
            toolbox_docs: Dictionary of parsed toolbox documentation.
        """
        for comp_name, doc in toolbox_docs.items():
            # Convert entry points to RichEntryPoint
            for ep in doc.entry_points:
                rich_ep = RichEntryPoint(
                    address=ep.address,
                    name=ep.name,
                    convention=ep.entry_type.lower() if ep.entry_type else "code",
                    purpose=ep.purpose,
                    component=comp_name
                )
                annotations.rich_entry_points.append(rich_ep)

            # Convert functions to entry points (functions are callable)
            for func in doc.functions:
                # Map function number to expected address if we have address range
                # Function numbers like $0101 = tool 01, function 01
                if doc.address_range[0] > 0:
                    # Create entry point for the function
                    rich_ep = RichEntryPoint(
                        address=doc.address_range[0],  # Base address for component
                        name=func.name,
                        convention="toolbox_call",
                        purpose=func.purpose,
                        inputs={p.name: p.type for p in func.inputs},
                        outputs={p.name: p.type for p in func.outputs},
                        component=comp_name
                    )
                    annotations.rich_entry_points.append(rich_ep)

            # Convert data structures
            for ds in doc.data_structures:
                if doc.address_range[0] > 0:
                    data_struct = DataStructure(
                        address=doc.address_range[0],  # Base address
                        name=ds.name,
                        size=ds.size,
                        fields={f.name: {"offset": f.offset, "size": f.size, "desc": f.description}
                                for f in ds.fields},
                        component=comp_name
                    )
                    annotations.data_structures.append(data_struct)

    def load_all_annotations(self) -> RomAnnotations:
        """Load all annotations from all documentation sources."""
        # Start with ROM4 validation data
        annotations = self.load_rom4_validation()

        # Component name mapping
        component_names = ["Serial", "SmartPort", "Monitor", "AD3.5",
                          "Diagnostics", "Applesoft", "ATALK"]

        # Add inline annotations and JSON annotations from each component
        for comp_name in component_names:
            # Load inline annotations
            inline = self.load_component_annotations(comp_name)
            annotations.inline_annotations.extend(inline)

            # Load rich JSON annotations
            json_ann = self.load_json_annotations(comp_name)
            if json_ann:
                annotations.component_annotations[comp_name] = json_ann
                # Merge entry points into flat list for quick lookup
                annotations.rich_entry_points.extend(json_ann.entry_points)
                # Merge interrupt vectors
                annotations.interrupt_vectors.extend(json_ann.interrupt_vectors)
                # Merge data structures
                annotations.data_structures.extend(json_ann.data_structures)
                # Merge hardware registers
                annotations.hardware_registers.extend(json_ann.hardware_registers)

        # Load and merge toolbox documentation if available
        try:
            toolbox_docs = self.load_toolbox_annotations()
            if toolbox_docs:
                self.merge_toolbox_documentation(annotations, toolbox_docs)
        except Exception:
            pass  # Toolbox docs are optional enhancement

        return annotations


def validate_rom_against_annotations(rom_data: bytes, annotations: RomAnnotations) -> dict:
    """Validate ROM data against annotation signatures.

    Returns a dict with validation results for each component.
    """
    results = {}

    for comp in annotations.components:
        result = {
            'name': comp.name,
            'address': comp.address,
            'size': comp.size,
            'signature_valid': None,
            'signature_expected': comp.entry_signature.hex() if comp.entry_signature else None,
            'signature_actual': None,
        }

        # Check if address is within ROM data
        # Assume Bank $FF starts at offset 0x30000 for 256KB ROM
        bank_ff_offset = 0x30000
        comp_offset = (comp.address - 0xFF0000) + bank_ff_offset

        if comp.entry_signature:
            sig_len = len(comp.entry_signature)
            if comp_offset + sig_len <= len(rom_data):
                actual = rom_data[comp_offset:comp_offset + sig_len]
                result['signature_actual'] = actual.hex()
                result['signature_valid'] = actual == comp.entry_signature

        results[comp.name] = result

    return results
