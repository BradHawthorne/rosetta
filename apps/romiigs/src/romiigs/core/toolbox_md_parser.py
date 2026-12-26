"""Enhanced Markdown Parser for Toolbox Documentation.

Parses comprehensive toolbox documentation files to extract:
- Entry points and function signatures
- Data structure definitions
- Memory layouts
- Error codes
- Source file correlations
- Machine-readable JSON annotations
"""

import json
import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import Optional, Any

from .logging_config import get_logger

logger = get_logger(__name__)


@dataclass
class FunctionParameter:
    """Parameter definition for a toolbox function."""
    name: str
    type: str  # "word", "long", etc.
    description: str = ""
    stack_offset: int = 0


@dataclass
class FunctionSignature:
    """Complete function signature from documentation."""
    number: int  # Function number (e.g., $0101)
    name: str
    purpose: str = ""
    inputs: list[FunctionParameter] = field(default_factory=list)
    outputs: list[FunctionParameter] = field(default_factory=list)
    errors: dict[int, str] = field(default_factory=dict)  # code -> description
    notes: list[str] = field(default_factory=list)
    registers_modified: str = ""


@dataclass
class MemoryRegion:
    """Memory region definition from layout diagram."""
    start_address: int
    end_address: int
    name: str
    description: str = ""


@dataclass
class SourceMapping:
    """Source file mapping for an address range."""
    start_address: int
    end_address: int
    source_file: str
    description: str = ""


@dataclass
class ToolboxEntryPoint:
    """Entry point from toolbox documentation."""
    address: int
    name: str
    entry_type: str = ""  # "Vector", "Code", "Table"
    purpose: str = ""


@dataclass
class ErrorCode:
    """Error code definition."""
    code: int
    name: str
    description: str = ""


@dataclass
class DataStructureField:
    """Field within a data structure."""
    offset: int
    size: int
    name: str
    description: str = ""


@dataclass
class DataStructureDef:
    """Data structure definition from documentation."""
    name: str
    size: int = 0
    fields: list[DataStructureField] = field(default_factory=list)
    description: str = ""


@dataclass
class ToolboxDocumentation:
    """Complete parsed documentation for a toolbox component."""
    component_name: str
    tool_number: int = 0
    address_range: tuple[int, int] = (0, 0)
    size: int = 0
    bank: str = ""
    source_files: list[str] = field(default_factory=list)
    dependencies: list[str] = field(default_factory=list)

    # Parsed content
    entry_points: list[ToolboxEntryPoint] = field(default_factory=list)
    functions: list[FunctionSignature] = field(default_factory=list)
    memory_regions: list[MemoryRegion] = field(default_factory=list)
    data_structures: list[DataStructureDef] = field(default_factory=list)
    error_codes: list[ErrorCode] = field(default_factory=list)
    source_mappings: list[SourceMapping] = field(default_factory=list)

    # Metadata
    quality_level: int = 0
    json_annotation: dict = field(default_factory=dict)

    def get_function_at(self, func_num: int) -> Optional[FunctionSignature]:
        """Get function signature by function number."""
        for func in self.functions:
            if func.number == func_num:
                return func
        return None

    def get_entry_point_at(self, address: int) -> Optional[ToolboxEntryPoint]:
        """Get entry point at address."""
        for ep in self.entry_points:
            if ep.address == address:
                return ep
        return None


class ToolboxMdParser:
    """Parser for toolbox documentation markdown files."""

    def __init__(self, docs_base: Optional[Path] = None):
        """Initialize parser with documentation base path."""
        if docs_base is None:
            # Find project root docs/api/toolbox with legacy fallback
            here = Path(__file__).parent
            candidates = [
                here.parent.parent.parent.parent / "docs" / "api" / "toolbox",
                here.parent.parent.parent.parent / "docs" / "toolbox",
                Path("docs/api/toolbox"),
                Path("docs/toolbox"),
            ]
            for candidate in candidates:
                resolved = candidate.resolve()
                if resolved.exists():
                    docs_base = resolved
                    break
            if docs_base is None:
                docs_base = Path("docs/api/toolbox")
        self.docs_base = docs_base

    def parse_file(self, file_path: Path) -> Optional[ToolboxDocumentation]:
        """Parse a single toolbox documentation file.

        Args:
            file_path: Path to the markdown file.

        Returns:
            ToolboxDocumentation with parsed content, or None on error.
        """
        if not file_path.exists():
            logger.warning("Documentation file not found: %s", file_path)
            return None

        try:
            content = file_path.read_text(encoding='utf-8')
        except Exception as e:
            logger.error("Error reading %s: %s", file_path, e)
            return None

        # Extract component name from title
        component_name = self._extract_title(content)
        doc = ToolboxDocumentation(component_name=component_name)

        # Parse overview table
        self._parse_overview(content, doc)

        # Parse entry points table
        self._parse_entry_points(content, doc)

        # Parse function signatures
        self._parse_functions(content, doc)

        # Parse memory layout
        self._parse_memory_layout(content, doc)

        # Parse data structures
        self._parse_data_structures(content, doc)

        # Parse error codes
        self._parse_error_codes(content, doc)

        # Parse source correlations
        self._parse_source_mappings(content, doc)

        # Parse JSON annotation block
        self._parse_json_annotation(content, doc)

        logger.info(
            "Parsed %s: %d entry points, %d functions, %d data structures",
            component_name, len(doc.entry_points), len(doc.functions),
            len(doc.data_structures)
        )

        return doc

    def parse_all(self) -> dict[str, ToolboxDocumentation]:
        """Parse all toolbox documentation files.

        Returns:
            Dictionary mapping component names to documentation.
        """
        results = {}

        if not self.docs_base.exists():
            logger.warning("Docs directory not found: %s", self.docs_base)
            return results

        for md_file in self.docs_base.glob("*.md"):
            if md_file.name == "INDEX.md":
                continue

            doc = self.parse_file(md_file)
            if doc:
                results[doc.component_name] = doc

        logger.info("Parsed %d toolbox documentation files", len(results))
        return results

    def _extract_title(self, content: str) -> str:
        """Extract component name from markdown title."""
        match = re.search(r'^#\s+(.+?)\s+Component', content, re.MULTILINE)
        if match:
            return match.group(1).strip()

        # Fallback: first heading
        match = re.search(r'^#\s+(.+)$', content, re.MULTILINE)
        if match:
            return match.group(1).strip()

        return "Unknown"

    def _parse_overview(self, content: str, doc: ToolboxDocumentation) -> None:
        """Parse the overview table for component metadata."""
        # Find overview section
        overview_match = re.search(
            r'##\s*Overview.*?\n(.*?)(?=\n##|\Z)',
            content, re.DOTALL | re.IGNORECASE
        )
        if not overview_match:
            return

        overview = overview_match.group(1)

        # Parse table rows
        # | Property | Value |
        for match in re.finditer(
            r'\|\s*([^|]+?)\s*\|\s*([^|]+?)\s*\|',
            overview
        ):
            prop = match.group(1).strip()
            value = match.group(2).strip()

            if prop.lower() == "tool number":
                # $01 -> 1
                num_match = re.search(r'\$([0-9A-Fa-f]+)', value)
                if num_match:
                    doc.tool_number = int(num_match.group(1), 16)

            elif "address range" in prop.lower():
                # $FE0000 - $FE0FFF
                range_match = re.search(
                    r'\$([0-9A-Fa-f]+)\s*-\s*\$([0-9A-Fa-f]+)', value
                )
                if range_match:
                    doc.address_range = (
                        int(range_match.group(1), 16),
                        int(range_match.group(2), 16)
                    )

            elif prop.lower() == "size":
                # 4,096 bytes
                size_match = re.search(r'([\d,]+)\s*bytes?', value)
                if size_match:
                    doc.size = int(size_match.group(1).replace(',', ''))

            elif prop.lower() == "location":
                # Bank $FE, Offset $0000
                bank_match = re.search(r'Bank\s*\$([0-9A-Fa-f]+)', value)
                if bank_match:
                    doc.bank = f"${bank_match.group(1)}"

            elif "source" in prop.lower():
                # `GSToolbox/tl/tl.asm`, `GSToolbox/tl/loading.asm`
                for src_match in re.finditer(r'`([^`]+)`', value):
                    doc.source_files.append(src_match.group(1))

            elif "dependencies" in prop.lower():
                # Memory Manager ($02), System Loader ($11)
                for dep_match in re.finditer(r'([A-Za-z\s]+)\s*\(\$[0-9A-Fa-f]+\)', value):
                    doc.dependencies.append(dep_match.group(1).strip())

    def _parse_entry_points(self, content: str, doc: ToolboxDocumentation) -> None:
        """Parse entry points table."""
        # Find Entry Points section
        ep_match = re.search(
            r'##\s*Entry Points.*?\n(.*?)(?=\n##|\Z)',
            content, re.DOTALL | re.IGNORECASE
        )
        if not ep_match:
            return

        section = ep_match.group(1)

        # Parse table: | Address | Name | Type | Purpose |
        for match in re.finditer(
            r'\|\s*\$([0-9A-Fa-f]+)\s*\|\s*([^|]+?)\s*\|\s*([^|]+?)\s*\|\s*([^|]+?)\s*\|',
            section
        ):
            try:
                address = int(match.group(1), 16)
                name = match.group(2).strip()
                ep_type = match.group(3).strip()
                purpose = match.group(4).strip()

                # Skip header row
                if name.lower() == "name" or address == 0:
                    continue

                ep = ToolboxEntryPoint(
                    address=address,
                    name=name,
                    entry_type=ep_type,
                    purpose=purpose
                )
                doc.entry_points.append(ep)
            except ValueError:
                continue

    def _parse_functions(self, content: str, doc: ToolboxDocumentation) -> None:
        """Parse function signatures from documentation."""
        seen_numbers: set[int] = set()
        # Find function sections: #### FunctionName ($XXXX)
        for func_match in re.finditer(
            r'####\s+([A-Za-z_][A-Za-z0-9_]*)\s*\(\$([0-9A-Fa-f]+)\)\s*\n(.*?)(?=\n####|\n##[^#]|\Z)',
            content, re.DOTALL
        ):
            name = func_match.group(1)
            number = int(func_match.group(2), 16)
            body = func_match.group(3)

            func = FunctionSignature(number=number, name=name)

            # Extract purpose from the text box
            purpose_match = re.search(
                r'│\s*Purpose:\s*(.+?)\s*│', body
            )
            if purpose_match:
                func.purpose = purpose_match.group(1).strip()

            # Extract input parameters
            input_match = re.search(
                r'│\s*Input:\s*(.*?)\s*│', body, re.DOTALL
            )
            if input_match:
                input_text = input_match.group(1)
                # Parse "Stack - param (type)"
                for param_match in re.finditer(
                    r'(?:Stack\s*-\s*)?([A-Za-z][A-Za-z0-9\s]*?)\s*\((\w+)\)',
                    input_text
                ):
                    param = FunctionParameter(
                        name=param_match.group(1).strip(),
                        type=param_match.group(2).strip()
                    )
                    func.inputs.append(param)

            # Extract output parameters
            output_match = re.search(
                r'│\s*Output:\s*(.*?)\s*│', body, re.DOTALL
            )
            if output_match:
                output_text = output_match.group(1)
                # Parse "A = result", "Stack - result (type)"
                for param_match in re.finditer(
                    r'([AXY]|Stack)\s*[=-]\s*([^(]+?)\s*(?:\((\w+)\))?',
                    output_text
                ):
                    param = FunctionParameter(
                        name=param_match.group(2).strip(),
                        type=param_match.group(3) or param_match.group(1)
                    )
                    func.outputs.append(param)

            # Extract errors
            errors_match = re.search(
                r'│\s*Errors:\s*(.*?)(?:├|└)', body, re.DOTALL
            )
            if errors_match:
                for err_match in re.finditer(
                    r'\$([0-9A-Fa-f]+)\s*\(([^)]+)\)\s*-\s*(.+?)(?:\n|$)',
                    errors_match.group(1)
                ):
                    code = int(err_match.group(1), 16)
                    func.errors[code] = err_match.group(3).strip()

            # Extract notes
            notes_match = re.search(
                r'│\s*Notes:\s*(.*?)(?:├|└)', body, re.DOTALL
            )
            if notes_match:
                for note_match in re.finditer(r'-\s*(.+?)(?:\n|$)', notes_match.group(1)):
                    func.notes.append(note_match.group(1).strip())

            # Extract registers modified
            reg_match = re.search(
                r'│\s*Registers Modified:\s*([^│]+)│', body
            )
            if reg_match:
                func.registers_modified = reg_match.group(1).strip()

            doc.functions.append(func)
            seen_numbers.add(number)

        # ROS-014: also support Markdown summary tables:
        #   | FuncName | $0101 | params | result |
        for row_match in re.finditer(
            r'^\|\s*([A-Za-z_][A-Za-z0-9_]*)\s*\|\s*\$([0-9A-Fa-f]{4})\s*\|'
            r'\s*([^|]*?)\s*\|\s*([^|]*?)\s*\|\s*$',
            content, re.MULTILINE
        ):
            name = row_match.group(1).strip()
            number = int(row_match.group(2), 16)
            if number in seen_numbers:
                continue
            params_text = row_match.group(3).strip()
            result_text = row_match.group(4).strip()
            func = FunctionSignature(number=number, name=name)
            if params_text and params_text.lower() not in ('none', '-', ''):
                for part in [pt.strip() for pt in params_text.split(',') if pt.strip()]:
                    m = re.match(r'^(.*?)\s+(word|long|byte|ptr|pointer|handle)$', part, re.IGNORECASE)
                    if m:
                        func.inputs.append(FunctionParameter(name=m.group(1).strip(), type=m.group(2).strip()))
                    else:
                        func.inputs.append(FunctionParameter(name=part, type=''))
            if result_text and result_text.lower() not in ('none', '-', ''):
                func.outputs.append(FunctionParameter(name=result_text, type=''))
            doc.functions.append(func)
            seen_numbers.add(number)

    def _parse_memory_layout(self, content: str, doc: ToolboxDocumentation) -> None:
        """Parse memory layout from ASCII diagrams."""
        # Find Memory Layout section
        layout_match = re.search(
            r'##\s*Memory Layout.*?\n(.*?)(?=\n##[^#]|\Z)',
            content, re.DOTALL | re.IGNORECASE
        )
        if not layout_match:
            return

        section = layout_match.group(1)

        # Parse address lines like: $FE0000 ┌───...
        # Or: $FE0200 ├───...
        for line_match in re.finditer(
            r'\$([0-9A-Fa-f]+)\s*[┌├│]\s*(.+?)(?:\n|$)',
            section
        ):
            try:
                address = int(line_match.group(1), 16)
                desc = line_match.group(1)
                # Clean up description
                desc = re.sub(r'[┌├─│┘┐└┤┴┬]', '', desc).strip()

                if desc:
                    region = MemoryRegion(
                        start_address=address,
                        end_address=address + 0x100,  # Estimate
                        name=desc,
                        description=""
                    )
                    doc.memory_regions.append(region)
            except ValueError:
                continue

    def _parse_data_structures(self, content: str, doc: ToolboxDocumentation) -> None:
        """Parse data structure definitions."""
        # Find Data Structures section
        ds_match = re.search(
            r'##\s*Data Structures.*?\n(.*?)(?=\n##[^#]|\Z)',
            content, re.DOTALL | re.IGNORECASE
        )
        if not ds_match:
            return

        section = ds_match.group(1)

        # Find structure definitions: ### Structure Name (X bytes) or just ### Structure Name
        for struct_match in re.finditer(
            r'###\s+([A-Za-z][A-Za-z0-9_\s]+?)\s*(?:\((\d+)\s*bytes?\))?\s*\n(.*?)(?=\n###|\n##|\Z)',
            section, re.DOTALL
        ):
            name = struct_match.group(1).strip()
            size = int(struct_match.group(2)) if struct_match.group(2) else 0
            body = struct_match.group(3)

            structure = DataStructureDef(name=name, size=size)

            # Parse field table first
            # Offset  Size  Name          Description
            for field_match in re.finditer(
                r'\$([0-9A-Fa-f]+)\s+(\d+)\s+([A-Za-z_][A-Za-z0-9_]*)\s+(.+?)(?:\n|$)',
                body
            ):
                try:
                    fld = DataStructureField(
                        offset=int(field_match.group(1), 16),
                        size=int(field_match.group(2)),
                        name=field_match.group(3),
                        description=field_match.group(4).strip()
                    )
                    structure.fields.append(fld)
                except ValueError:
                    continue

            # Calculate size from fields (most reliable method)
            if structure.fields:
                max_end = 0
                for fld in structure.fields:
                    end = fld.offset + fld.size
                    if end > max_end:
                        max_end = end
                structure.size = max_end
            elif size == 0:
                # Fallback: try to extract from body text (only if no fields found)
                # Look for patterns near the structure name, not in examples
                # Patterns like "Structure Name (8 bytes..." or "8 bytes at start"
                first_lines = body[:200]  # Only check first ~200 chars
                size_patterns = [
                    r'(\d+)\s*bytes?\s+(?:at|in|per|each|total)',  # 8 bytes at start
                    r'\((\d+)\s*bytes?\)',  # (8 bytes)
                ]
                for pattern in size_patterns:
                    size_match = re.search(pattern, first_lines, re.IGNORECASE)
                    if size_match:
                        structure.size = int(size_match.group(1))
                        break

            if structure.fields:
                doc.data_structures.append(structure)

    def _parse_error_codes(self, content: str, doc: ToolboxDocumentation) -> None:
        """Parse error code definitions."""
        # Find Error Codes section
        err_match = re.search(
            r'##\s*Error Codes.*?\n(.*?)(?=\n##[^#]|\Z)',
            content, re.DOTALL | re.IGNORECASE
        )
        if not err_match:
            return

        section = err_match.group(1)

        # Parse table: | Code | Name | Description |
        for code_match in re.finditer(
            r'\|\s*\$([0-9A-Fa-f]+)\s*\|\s*([^|]+?)\s*\|\s*([^|]+?)\s*\|',
            section
        ):
            try:
                code = int(code_match.group(1), 16)
                name = code_match.group(2).strip()
                description = code_match.group(3).strip()

                # Skip header row
                if name.lower() == "name":
                    continue

                err = ErrorCode(code=code, name=name, description=description)
                doc.error_codes.append(err)
            except ValueError:
                continue

    def _parse_source_mappings(self, content: str, doc: ToolboxDocumentation) -> None:
        """Parse source file mappings."""
        # Find Source Correlation or Source File Mapping section
        src_match = re.search(
            r'###?\s*Source (?:File )?Mapping.*?\n(.*?)(?=\n###|\n##[^#]|\Z)',
            content, re.DOTALL | re.IGNORECASE
        )
        if not src_match:
            return

        section = src_match.group(1)

        # Parse table: | Address Range | Source File | Description |
        for map_match in re.finditer(
            r'\|\s*\$([0-9A-Fa-f]+)-\$([0-9A-Fa-f]+)\s*\|\s*`?([^|`]+?)`?\s*\|\s*([^|]+?)\s*\|',
            section
        ):
            try:
                start = int(map_match.group(1), 16)
                end = int(map_match.group(2), 16)
                source = map_match.group(3).strip()
                desc = map_match.group(4).strip()

                mapping = SourceMapping(
                    start_address=start,
                    end_address=end,
                    source_file=source,
                    description=desc
                )
                doc.source_mappings.append(mapping)
            except ValueError:
                continue

    def _parse_json_annotation(self, content: str, doc: ToolboxDocumentation) -> None:
        """Parse JSON annotation block at end of file."""
        # Find ```json ... ``` block
        json_match = re.search(
            r'```json\s*\n(.*?)\n```',
            content, re.DOTALL
        )
        if not json_match:
            return

        try:
            doc.json_annotation = json.loads(json_match.group(1))

            # Extract quality level
            if 'quality_level' in doc.json_annotation:
                doc.quality_level = doc.json_annotation['quality_level']
        except json.JSONDecodeError as e:
            logger.warning("Failed to parse JSON annotation: %s", e)


def load_toolbox_annotations(docs_base: Optional[Path] = None) -> dict[str, ToolboxDocumentation]:
    """Convenience function to load all toolbox documentation.

    Args:
        docs_base: Base path for documentation files.

    Returns:
        Dictionary mapping component names to documentation.
    """
    parser = ToolboxMdParser(docs_base)
    return parser.parse_all()
