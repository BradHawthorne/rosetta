"""AI Context Enhancer for ROM Annotation.

Integrates multiple data sources to provide comprehensive context:
- Cross-reference database (call graph)
- Data structure definitions
- User feedback/corrections
- Semantic validation hints

This module bridges the gap between raw disassembly and the rich
context needed for high-quality AI-generated annotations.
"""

import json
import logging
from dataclasses import dataclass, field
from pathlib import Path
from typing import List, Dict, Optional, Set, Tuple, TYPE_CHECKING
from datetime import datetime

if TYPE_CHECKING:
    from .disasm import DisasmLine
    from .xref import XRefDatabase, XRef, XRefType
    from .structure_defs import StructureDef, FieldDef

logger = logging.getLogger(__name__)


# Direct page variable patterns for common tools
DIRECT_PAGE_VARS = {
    # Memory Manager workspace
    0x00: "MM_Workspace",
    0x04: "MM_RequestSize",
    0x08: "MM_Handle",
    0x0C: "MM_Pointer",
    # Tool Locator
    0x10: "TL_ToolNumber",
    0x14: "TL_FunctionPtr",
    # QuickDraw
    0x20: "QD_PortPtr",
    0x24: "QD_PenLoc",
}

# Known global addresses
GLOBAL_ADDRESSES = {
    0xE10000: "ToolDispatch",
    0xE10004: "ToolDispatch2",
    0xE10008: "UserToolDispatch",
    0xE1000C: "InterruptMgr",
    0xE100A8: "ToolPointerTable",
    0xE100B0: "SystemToolTable",
}


@dataclass
class CallGraphContext:
    """Call graph information for a code range."""
    # Who calls functions in this range
    callers: Dict[int, List[Tuple[int, str]]] = field(default_factory=dict)  # target -> [(caller_addr, caller_name)]
    # What this range calls
    callees: Dict[int, List[Tuple[int, str]]] = field(default_factory=dict)  # source -> [(target_addr, target_name)]
    # Call depth (how far from entry point)
    call_depth: int = 0
    # Is this an entry point (no internal callers)
    is_entry_point: bool = False
    # Total references to this range
    reference_count: int = 0


@dataclass
class StructureAccess:
    """Detected access to a known data structure."""
    address: int  # Instruction address
    structure_name: str
    field_name: str
    field_offset: int
    access_type: str  # "read", "write", "pointer"
    description: str = ""


@dataclass
class SemanticHint:
    """Semantic hint for annotation validation."""
    address: int
    hint_type: str  # "register_use", "memory_access", "control_flow"
    expected: str  # What the annotation should mention
    confidence: float = 0.8


@dataclass
class UserFeedback:
    """User feedback on an AI annotation."""
    address: int
    original_annotation: str
    action: str  # "accepted", "rejected", "edited"
    edited_text: Optional[str] = None
    timestamp: str = ""
    reason: str = ""


@dataclass
class EnhancedContext:
    """Fully enhanced context for AI annotation."""
    # Call graph
    call_graph: CallGraphContext = field(default_factory=CallGraphContext)

    # Structure accesses
    structure_accesses: List[StructureAccess] = field(default_factory=list)

    # Direct page variable references
    dp_references: Dict[int, str] = field(default_factory=dict)  # dp_offset -> var_name

    # Global address references
    global_references: Dict[int, str] = field(default_factory=dict)  # addr -> name

    # Semantic hints for validation
    semantic_hints: List[SemanticHint] = field(default_factory=list)

    # Previous user feedback for similar code
    relevant_feedback: List[UserFeedback] = field(default_factory=list)


class CallGraphAnalyzer:
    """Analyzes call graph context from XRef database."""

    def __init__(self, xref_db: Optional["XRefDatabase"] = None, symbols: Optional[Dict[int, str]] = None):
        self.xref_db = xref_db
        self.symbols = symbols or {}

    def analyze_range(self, start: int, end: int) -> CallGraphContext:
        """Analyze call graph for an address range."""
        ctx = CallGraphContext()

        if not self.xref_db:
            logger.debug("XRef database not available - skipping call graph analysis")
            return ctx

        # Find all callers of addresses in this range
        for addr in range(start, end):
            callers = self.xref_db.get_callers(addr)
            if callers:
                caller_info = []
                for caller in callers:
                    name = self.symbols.get(caller, f"sub_{caller:06X}")
                    caller_info.append((caller, name))
                ctx.callers[addr] = caller_info
                ctx.reference_count += len(callers)

        # Find all callees from this range
        for addr in range(start, end):
            callees = self.xref_db.get_callees(addr)
            if callees:
                callee_info = []
                for callee in callees:
                    name = self.symbols.get(callee, f"sub_{callee:06X}")
                    callee_info.append((callee, name))
                ctx.callees[addr] = callee_info

        # Check if this is an entry point
        ctx.is_entry_point = start in self.xref_db.entry_points if self.xref_db else False

        return ctx

    def format_for_prompt(self, ctx: CallGraphContext, limit: int = 10) -> str:
        """Format call graph context for AI prompt."""
        parts = []

        if ctx.is_entry_point:
            parts.append("## Entry Point")
            parts.append("This is a top-level entry point (called from outside ROM or by dispatcher)")
            parts.append("")

        if ctx.callers:
            parts.append("## Called By (who calls this code)")
            count = 0
            for target, callers in sorted(ctx.callers.items()):
                if count >= limit:
                    parts.append(f"... and {len(ctx.callers) - limit} more")
                    break
                for caller_addr, caller_name in callers[:3]:
                    parts.append(f"- ${target:06X} called from ${caller_addr:06X} ({caller_name})")
                    count += 1
            parts.append("")

        if ctx.callees:
            parts.append("## Calls To (what this code calls)")
            count = 0
            for source, callees in sorted(ctx.callees.items()):
                if count >= limit:
                    parts.append(f"... and more calls")
                    break
                for target_addr, target_name in callees[:3]:
                    parts.append(f"- ${source:06X} calls ${target_addr:06X} ({target_name})")
                    count += 1
            parts.append("")

        return "\n".join(parts) if parts else ""


class StructureAccessDetector:
    """Detects access to known data structures."""

    def __init__(self, structures: Optional[Dict[str, "StructureDef"]] = None):
        from .structure_defs import KNOWN_STRUCTURES
        self.structures = structures or KNOWN_STRUCTURES

        # Build address-to-structure mapping for known structure instances
        self.known_instances: Dict[int, Tuple[str, "StructureDef"]] = {}

    def register_instance(self, address: int, struct_name: str):
        """Register a known structure instance at an address."""
        if struct_name in self.structures:
            self.known_instances[address] = (struct_name, self.structures[struct_name])

    def detect_accesses(self, lines: List["DisasmLine"]) -> List[StructureAccess]:
        """Detect structure accesses in disassembly."""
        accesses = []

        for line in lines:
            if not line.operand:
                continue

            # Check for indexed addressing that might be structure access
            # e.g., LDA ($08),Y or LDA [$10],Y
            if ",Y" in line.operand or ",X" in line.operand:
                # Try to identify the base pointer
                access = self._check_indexed_access(line)
                if access:
                    accesses.append(access)

            # Check for direct structure field access
            # e.g., LDA $08 might be accessing a field
            access = self._check_direct_access(line)
            if access:
                accesses.append(access)

        return accesses

    def _check_indexed_access(self, line: "DisasmLine") -> Optional[StructureAccess]:
        """Check if indexed addressing is a structure access."""
        # This is heuristic - look for common patterns
        mnemonic = line.mnemonic.upper()

        if mnemonic.startswith("LD"):
            access_type = "read"
        elif mnemonic.startswith("ST"):
            access_type = "write"
        else:
            access_type = "read"  # Default

        # Check if operand references a known structure base
        for base_addr, (struct_name, struct_def) in self.known_instances.items():
            if f"${base_addr:04X}" in line.operand or f"${base_addr:02X}" in line.operand:
                # This might be accessing this structure
                return StructureAccess(
                    address=line.address,
                    structure_name=struct_name,
                    field_name="(indexed)",
                    field_offset=0,
                    access_type=access_type,
                    description=f"Indexed access to {struct_name}",
                )

        return None

    def _check_direct_access(self, line: "DisasmLine") -> Optional[StructureAccess]:
        """Check for direct structure field access."""
        # Check direct page accesses
        mnemonic = line.mnemonic.upper()
        operand = line.operand

        if not operand:
            return None

        # Try to extract address from operand
        if operand.startswith("$"):
            try:
                # Direct page or absolute
                addr_str = operand[1:].split(",")[0].split(")")[0].split("]")[0]
                addr = int(addr_str, 16)

                # Check if this is a known direct page variable
                if addr < 0x100 and addr in DIRECT_PAGE_VARS:
                    return StructureAccess(
                        address=line.address,
                        structure_name="DirectPage",
                        field_name=DIRECT_PAGE_VARS[addr],
                        field_offset=addr,
                        access_type="read" if mnemonic.startswith("LD") else "write",
                        description=f"Direct page variable {DIRECT_PAGE_VARS[addr]}",
                    )
            except ValueError:
                pass

        return None

    def format_for_prompt(self, accesses: List[StructureAccess]) -> str:
        """Format structure accesses for AI prompt."""
        if not accesses:
            return ""

        parts = ["## Data Structure Accesses"]
        for access in accesses:
            parts.append(
                f"- ${access.address:06X}: {access.access_type.upper()} "
                f"{access.structure_name}.{access.field_name} - {access.description}"
            )
        parts.append("")

        return "\n".join(parts)


class UserFeedbackStore:
    """Stores and retrieves user feedback on AI annotations."""

    def __init__(self, storage_dir: Optional[Path] = None):
        self.storage_dir = storage_dir or Path.home() / ".romiigs" / "ai_feedback"
        self.storage_dir.mkdir(parents=True, exist_ok=True)
        self._cache: Dict[str, List[UserFeedback]] = {}

    def _get_storage_path(self, rom_checksum: str) -> Path:
        """Get storage path for a ROM's feedback."""
        return self.storage_dir / f"{rom_checksum}_feedback.json"

    def store_feedback(self, rom_checksum: str, feedback: UserFeedback):
        """Store user feedback for an annotation."""
        feedback.timestamp = datetime.now().isoformat()

        path = self._get_storage_path(rom_checksum)

        # Load existing
        existing = self.load_all_feedback(rom_checksum)

        # Add new feedback (replace if same address exists)
        existing = [f for f in existing if f.address != feedback.address]
        existing.append(feedback)

        # Save
        data = [self._feedback_to_dict(f) for f in existing]
        with open(path, 'w', encoding='utf-8') as f:
            json.dump(data, f, indent=2)

        # Update cache
        self._cache[rom_checksum] = existing

        logger.info(f"Stored feedback for ${feedback.address:06X}: {feedback.action}")

    def store_feedback_bulk(self, rom_checksum: str, feedbacks: List[UserFeedback]):
        """Store multiple feedbacks efficiently (single load/save cycle)."""
        if not feedbacks:
            return

        timestamp = datetime.now().isoformat()
        for fb in feedbacks:
            fb.timestamp = timestamp

        path = self._get_storage_path(rom_checksum)

        # Load existing once
        existing = self.load_all_feedback(rom_checksum)

        # Build address set for quick lookup
        new_addresses = {fb.address for fb in feedbacks}

        # Remove existing entries for these addresses
        existing = [f for f in existing if f.address not in new_addresses]

        # Add all new feedback
        existing.extend(feedbacks)

        # Save once
        data = [self._feedback_to_dict(f) for f in existing]
        with open(path, 'w', encoding='utf-8') as f:
            json.dump(data, f, indent=2)

        # Update cache
        self._cache[rom_checksum] = existing

        logger.info(f"Bulk stored {len(feedbacks)} feedback entries")

    def load_all_feedback(self, rom_checksum: str) -> List[UserFeedback]:
        """Load all feedback for a ROM."""
        if rom_checksum in self._cache:
            return self._cache[rom_checksum]

        path = self._get_storage_path(rom_checksum)
        if not path.exists():
            return []

        try:
            with open(path, 'r', encoding='utf-8') as f:
                data = json.load(f)
            feedback = [self._dict_to_feedback(d) for d in data]
            self._cache[rom_checksum] = feedback
            return feedback
        except Exception as e:
            logger.warning(f"Failed to load feedback: {e}")
            return []

    def get_feedback_near(self, rom_checksum: str, address: int, radius: int = 0x100) -> List[UserFeedback]:
        """Get feedback for addresses near the given address."""
        all_feedback = self.load_all_feedback(rom_checksum)
        return [f for f in all_feedback if abs(f.address - address) <= radius]

    def get_accepted_patterns(self, rom_checksum: str) -> Dict[str, List[str]]:
        """Get patterns from accepted annotations for few-shot learning."""
        feedback = self.load_all_feedback(rom_checksum)
        accepted = [f for f in feedback if f.action == "accepted"]

        # Group by instruction pattern
        patterns: Dict[str, List[str]] = {}
        for f in accepted:
            # Use first word of annotation as pattern key
            key = f.original_annotation.split()[0] if f.original_annotation else "unknown"
            if key not in patterns:
                patterns[key] = []
            patterns[key].append(f.original_annotation)

        return patterns

    def get_rejected_patterns(self, rom_checksum: str) -> List[Tuple[str, str]]:
        """Get rejected annotations to avoid similar mistakes."""
        feedback = self.load_all_feedback(rom_checksum)
        rejected = [f for f in feedback if f.action == "rejected"]
        return [(f.original_annotation, f.reason) for f in rejected]

    def get_edited_examples(self, rom_checksum: str) -> List[Tuple[str, str]]:
        """Get original->edited pairs for learning corrections."""
        feedback = self.load_all_feedback(rom_checksum)
        edited = [f for f in feedback if f.action == "edited" and f.edited_text]
        return [(f.original_annotation, f.edited_text) for f in edited]

    def format_for_prompt(self, feedback: List[UserFeedback], max_examples: int = 5) -> str:
        """Format relevant feedback for AI prompt."""
        if not feedback:
            return ""

        parts = ["## User Feedback on Similar Code"]
        parts.append("Previous annotations for nearby code that were accepted or corrected:")
        parts.append("")

        for f in feedback[:max_examples]:
            if f.action == "accepted":
                parts.append(f"- GOOD: \"{f.original_annotation}\"")
            elif f.action == "edited" and f.edited_text:
                parts.append(f"- CORRECTED: \"{f.original_annotation}\" → \"{f.edited_text}\"")
            elif f.action == "rejected":
                parts.append(f"- AVOID: \"{f.original_annotation}\" (reason: {f.reason or 'not specified'})")

        parts.append("")
        return "\n".join(parts)

    def _feedback_to_dict(self, feedback: UserFeedback) -> dict:
        return {
            "address": f"${feedback.address:06X}",
            "original": feedback.original_annotation,
            "action": feedback.action,
            "edited": feedback.edited_text,
            "timestamp": feedback.timestamp,
            "reason": feedback.reason,
        }

    def _dict_to_feedback(self, data: dict) -> UserFeedback:
        addr_str = data.get("address", "0")
        if addr_str.startswith("$"):
            addr = int(addr_str[1:], 16)
        else:
            addr = int(addr_str)

        return UserFeedback(
            address=addr,
            original_annotation=data.get("original", ""),
            action=data.get("action", "unknown"),
            edited_text=data.get("edited"),
            timestamp=data.get("timestamp", ""),
            reason=data.get("reason", ""),
        )


class ContextEnhancer:
    """Main class that combines all context enhancement sources."""

    def __init__(
        self,
        xref_db: Optional["XRefDatabase"] = None,
        symbols: Optional[Dict[int, str]] = None,
        rom_checksum: str = "",
    ):
        self.call_graph_analyzer = CallGraphAnalyzer(xref_db, symbols)
        self.structure_detector = StructureAccessDetector()
        self.feedback_store = UserFeedbackStore()
        self.rom_checksum = rom_checksum

    def enhance(self, lines: List["DisasmLine"], start: int, end: int) -> EnhancedContext:
        """Fully enhance context for a code range."""
        ctx = EnhancedContext()

        # Analyze call graph
        ctx.call_graph = self.call_graph_analyzer.analyze_range(start, end)

        # Detect structure accesses
        ctx.structure_accesses = self.structure_detector.detect_accesses(lines)

        # Check for direct page references
        for line in lines:
            if line.operand and line.operand.startswith("$"):
                try:
                    # Extract address
                    addr_str = line.operand[1:].split(",")[0].split(")")[0]
                    if len(addr_str) <= 2:  # Direct page
                        addr = int(addr_str, 16)
                        if addr in DIRECT_PAGE_VARS:
                            ctx.dp_references[addr] = DIRECT_PAGE_VARS[addr]
                except ValueError:
                    pass

        # Check for global address references
        for line in lines:
            if line.operand:
                for global_addr, name in GLOBAL_ADDRESSES.items():
                    if f"${global_addr:06X}" in line.operand or f"${global_addr:04X}" in line.operand:
                        ctx.global_references[global_addr] = name

        # Get relevant user feedback
        if self.rom_checksum:
            ctx.relevant_feedback = self.feedback_store.get_feedback_near(
                self.rom_checksum, start, radius=0x200
            )

        return ctx

    def format_for_prompt(self, ctx: EnhancedContext) -> str:
        """Format all enhanced context for AI prompt."""
        parts = []

        # Call graph
        cg_text = self.call_graph_analyzer.format_for_prompt(ctx.call_graph)
        if cg_text:
            parts.append(cg_text)

        # Structure accesses
        struct_text = self.structure_detector.format_for_prompt(ctx.structure_accesses)
        if struct_text:
            parts.append(struct_text)

        # Direct page references
        if ctx.dp_references:
            parts.append("## Direct Page Variables")
            for offset, name in sorted(ctx.dp_references.items()):
                parts.append(f"- ${offset:02X}: {name}")
            parts.append("")

        # Global references
        if ctx.global_references:
            parts.append("## Global Addresses")
            for addr, name in sorted(ctx.global_references.items()):
                parts.append(f"- ${addr:06X}: {name}")
            parts.append("")

        # User feedback
        feedback_text = self.feedback_store.format_for_prompt(ctx.relevant_feedback)
        if feedback_text:
            parts.append(feedback_text)

        return "\n".join(parts)

    def store_feedback(self, address: int, original: str, action: str,
                       edited: Optional[str] = None, reason: str = ""):
        """Store user feedback on an annotation."""
        if not self.rom_checksum:
            logger.warning("Cannot store feedback: no ROM checksum set")
            return

        feedback = UserFeedback(
            address=address,
            original_annotation=original,
            action=action,
            edited_text=edited,
            reason=reason,
        )
        self.feedback_store.store_feedback(self.rom_checksum, feedback)
