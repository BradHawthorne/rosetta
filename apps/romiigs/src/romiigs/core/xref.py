"""Cross-Reference Builder for ROM Explorer.

Builds and queries cross-reference information:
- Call references (JSR/JSL)
- Jump references (JMP/JML)
- Data references (LDA/STA)
- Branch targets
- Hardware register accesses
- System vector accesses
- Toolbox calls
- Call graph generation

Supports both forward (what does this address call?) and
backward (who calls this address?) lookups.
"""

from dataclasses import dataclass, field
from enum import Enum, auto
from typing import Optional, Iterator, TYPE_CHECKING
from collections import defaultdict

from .logging_config import get_logger, log_timing

if TYPE_CHECKING:
    from .disasm import Disassembler, DisasmLine

logger = get_logger(__name__)


class XRefType(Enum):
    """Type of cross-reference."""
    # Code references
    CALL = auto()       # JSR, JSL
    JUMP = auto()       # JMP, JML
    BRANCH = auto()     # BEQ, BNE, BRA, BRL, etc.
    VECTOR = auto()     # Interrupt/reset vector

    # Data references
    DATA_READ = auto()  # LDA, LDX, LDY
    DATA_WRITE = auto() # STA, STX, STY
    DATA_RW = auto()    # INC, DEC, ASL, etc. (read-modify-write)
    POINTER = auto()    # Data pointer reference

    # Special references (Apple IIGS specific)
    HARDWARE = auto()   # Hardware register access ($C0xx)
    SYSTEM = auto()     # System vector access (Bank $E1)
    TOOLBOX = auto()    # Toolbox call ($E10000, etc.)


@dataclass
class XRef:
    """A single cross-reference."""
    from_address: int      # Address of the referencing instruction
    to_address: int        # Address being referenced
    xref_type: XRefType
    instruction: str = ""  # The instruction text
    component: str = ""    # Component containing the reference
    bank: int = 0          # Bank of from_address (for 65816)

    def __hash__(self):
        return hash((self.from_address, self.to_address, self.xref_type))

    def __eq__(self, other):
        if not isinstance(other, XRef):
            return False
        return (self.from_address == other.from_address and
                self.to_address == other.to_address and
                self.xref_type == other.xref_type)


@dataclass
class XRefEntry:
    """All references for a single address."""
    address: int
    refs_to: list[XRef] = field(default_factory=list)    # References TO this address
    refs_from: list[XRef] = field(default_factory=list)  # References FROM this address

    @property
    def total_refs(self) -> int:
        """Total number of references."""
        return len(self.refs_to) + len(self.refs_from)

    def get_callers(self) -> list[int]:
        """Get all addresses that call/jump to this address."""
        return [ref.from_address for ref in self.refs_to
                if ref.xref_type in (XRefType.CALL, XRefType.JUMP, XRefType.BRANCH)]

    def get_callees(self) -> list[int]:
        """Get all addresses called/jumped to from this address."""
        return [ref.to_address for ref in self.refs_from
                if ref.xref_type in (XRefType.CALL, XRefType.JUMP)]


@dataclass
class XRefDatabase:
    """Database of cross-references."""
    # Forward refs: from_address -> list of XRefs
    forward: dict[int, list[XRef]] = field(default_factory=dict)
    # Backward refs: to_address -> list of XRefs
    backward: dict[int, list[XRef]] = field(default_factory=dict)
    # Entry points (addresses with no callers within ROM)
    entry_points: set[int] = field(default_factory=set)
    # All refs for deduplication and iteration
    _all_refs: set[XRef] = field(default_factory=set)
    # Statistics
    total_refs: int = 0

    def add_ref(self, xref: XRef) -> None:
        """Add a cross-reference."""
        # Deduplicate
        if xref in self._all_refs:
            return

        self._all_refs.add(xref)

        # Forward
        if xref.from_address not in self.forward:
            self.forward[xref.from_address] = []
        self.forward[xref.from_address].append(xref)

        # Backward
        if xref.to_address not in self.backward:
            self.backward[xref.to_address] = []
        self.backward[xref.to_address].append(xref)

        self.total_refs += 1

    def add(self, from_addr: int, to_addr: int, xref_type: XRefType,
            instruction: str = "", component: str = "") -> None:
        """Add a cross-reference (convenience method).

        Args:
            from_addr: Address where reference originates.
            to_addr: Address being referenced.
            xref_type: Type of reference.
            instruction: Instruction text.
            component: Component name.
        """
        xref = XRef(
            from_address=from_addr,
            to_address=to_addr,
            xref_type=xref_type,
            instruction=instruction,
            component=component,
            bank=(from_addr >> 16) & 0xFF,
        )
        self.add_ref(xref)

    def get_refs_from(self, address: int) -> list[XRef]:
        """Get all references FROM an address (what does it call?)."""
        return list(self.forward.get(address, []))

    def get_refs_to(self, address: int) -> list[XRef]:
        """Get all references TO an address (who calls it?)."""
        return list(self.backward.get(address, []))

    def get_entry(self, address: int) -> XRefEntry:
        """Get complete XRef entry for an address.

        Args:
            address: Address to look up.

        Returns:
            XRefEntry with all references.
        """
        return XRefEntry(
            address=address,
            refs_to=self.get_refs_to(address),
            refs_from=self.get_refs_from(address),
        )

    def get_callers(self, address: int) -> list[int]:
        """Get addresses that call/jump to this address."""
        refs = self.backward.get(address, [])
        return [r.from_address for r in refs
                if r.xref_type in (XRefType.CALL, XRefType.JUMP)]

    def get_callees(self, address: int) -> list[int]:
        """Get addresses that this address calls/jumps to."""
        refs = self.forward.get(address, [])
        return [r.to_address for r in refs
                if r.xref_type in (XRefType.CALL, XRefType.JUMP)]

    def get_data_refs_to(self, address: int) -> list[XRef]:
        """Get data references to an address."""
        refs = self.backward.get(address, [])
        return [r for r in refs
                if r.xref_type in (XRefType.DATA_READ, XRefType.DATA_WRITE, XRefType.DATA_RW)]

    def get_hardware_refs(self) -> dict[int, list[XRef]]:
        """Get all hardware register references.

        Returns:
            Dict mapping register address to list of XRefs.
        """
        result = {}
        for addr, refs in self.backward.items():
            hw_refs = [ref for ref in refs if ref.xref_type == XRefType.HARDWARE]
            if hw_refs:
                result[addr] = hw_refs
        return result

    def get_toolbox_refs(self) -> list[XRef]:
        """Get all toolbox call references."""
        return [ref for ref in self._all_refs if ref.xref_type == XRefType.TOOLBOX]

    def get_system_refs(self) -> dict[int, list[XRef]]:
        """Get all system vector references (Bank $E1).

        Returns:
            Dict mapping vector address to list of XRefs.
        """
        result = {}
        for addr, refs in self.backward.items():
            sys_refs = [ref for ref in refs if ref.xref_type == XRefType.SYSTEM]
            if sys_refs:
                result[addr] = sys_refs
        return result

    def has_refs_to(self, address: int) -> bool:
        """Check if any references point to this address."""
        return address in self.backward and len(self.backward[address]) > 0

    def has_refs_from(self, address: int) -> bool:
        """Check if this address makes any references."""
        return address in self.forward and len(self.forward[address]) > 0

    def count_refs_to(self, address: int) -> int:
        """Count references to an address."""
        return len(self.backward.get(address, []))

    def count_refs_from(self, address: int) -> int:
        """Count references from an address."""
        return len(self.forward.get(address, []))

    def all_referenced_addresses(self) -> set[int]:
        """Get all addresses that are referenced."""
        return set(self.backward.keys())

    def all_referencing_addresses(self) -> set[int]:
        """Get all addresses that make references."""
        return set(self.forward.keys())

    def clear(self) -> None:
        """Clear all cross-references."""
        self.forward.clear()
        self.backward.clear()
        self.entry_points.clear()
        self._all_refs.clear()
        self.total_refs = 0

    def __len__(self) -> int:
        return len(self._all_refs)

    def __iter__(self) -> Iterator[XRef]:
        return iter(self._all_refs)


class XRefBuilder:
    """Builds cross-reference database from disassembly."""

    # Instructions that make call references
    CALL_INSTRUCTIONS = {"JSR", "JSL"}

    # Instructions that make jump references
    JUMP_INSTRUCTIONS = {"JMP", "JML"}

    # Branch instructions
    BRANCH_INSTRUCTIONS = {
        "BEQ", "BNE", "BCC", "BCS", "BMI", "BPL", "BVS", "BVC",
        "BRA", "BRL",
    }

    # Data read instructions
    READ_INSTRUCTIONS = {"LDA", "LDX", "LDY", "CMP", "CPX", "CPY", "BIT", "AND", "ORA", "EOR", "ADC", "SBC"}

    # Data write instructions
    WRITE_INSTRUCTIONS = {"STA", "STX", "STY", "STZ"}

    # Read-modify-write instructions
    RMW_INSTRUCTIONS = {"INC", "DEC", "ASL", "LSR", "ROL", "ROR", "TRB", "TSB"}

    # Toolbox dispatch vectors
    TOOLBOX_VECTORS = {0xE10000, 0xE10004, 0xE10008, 0xE1000C}

    def __init__(self, disasm: "Disassembler"):
        """Initialize the builder.

        Args:
            disasm: Disassembler to use for analysis.
        """
        self.disasm = disasm
        self.database = XRefDatabase()

    def build(
        self,
        data: bytes,
        base_address: int,
        component_name: str = "",
    ) -> XRefDatabase:
        """Build cross-reference database from ROM data.

        Args:
            data: ROM data bytes.
            base_address: Base address for the data.
            component_name: Name of component being analyzed.

        Returns:
            XRefDatabase with all references.
        """
        logger.info(
            "Building cross-references for %d bytes at $%06X",
            len(data), base_address
        )

        with log_timing(logger, "XRef build"):
            # Disassemble
            lines = self.disasm.disassemble_range(data, base_address)

            # Analyze each instruction
            for line in lines:
                self._analyze_line(line, component_name)

            # Find entry points (addresses called but have no callers)
            self._find_entry_points(base_address, base_address + len(data))

        logger.info(
            "Built %d cross-references, %d entry points, %d hardware refs",
            self.database.total_refs,
            len(self.database.entry_points),
            len(self.database.get_hardware_refs())
        )

        return self.database

    def add_vector_ref(self, vector_addr: int, target_addr: int, component: str = "") -> None:
        """Add a vector reference (interrupt/reset vector).

        Args:
            vector_addr: Address of vector.
            target_addr: Target address the vector points to.
            component: Component name.
        """
        xref = XRef(
            from_address=vector_addr,
            to_address=target_addr,
            xref_type=XRefType.VECTOR,
            instruction="VECTOR",
            component=component,
            bank=(vector_addr >> 16) & 0xFF,
        )
        self.database.add_ref(xref)

    def _analyze_line(self, line: "DisasmLine", component: str) -> None:
        """Analyze a single disassembly line for references."""
        mnemonic = line.mnemonic.upper()

        # Skip data directives
        if mnemonic.startswith("DC.") or mnemonic.startswith("DS."):
            return

        # Get target address if this is a branch/call/jump
        target = line.branch_target
        if target is None:
            target = self._parse_operand_address(line.operand)

        if target is None:
            return

        # Determine reference type with Apple IIGS-specific classification
        xref_type = self._classify_reference(mnemonic, target)

        if xref_type:
            xref = XRef(
                from_address=line.address,
                to_address=target,
                xref_type=xref_type,
                instruction=f"{line.mnemonic} {line.operand}",
                component=component,
                bank=(line.address >> 16) & 0xFF,
            )
            self.database.add_ref(xref)

    def _classify_reference(self, mnemonic: str, target: int) -> Optional[XRefType]:
        """Classify a reference with Apple IIGS-specific types.

        Args:
            mnemonic: Instruction mnemonic.
            target: Target address.

        Returns:
            XRefType or None if not a reference.
        """
        if mnemonic in self.CALL_INSTRUCTIONS:
            # Check for toolbox calls
            if target in self.TOOLBOX_VECTORS:
                return XRefType.TOOLBOX
            return XRefType.CALL

        elif mnemonic in self.JUMP_INSTRUCTIONS:
            return XRefType.JUMP

        elif mnemonic in self.BRANCH_INSTRUCTIONS:
            return XRefType.BRANCH

        elif mnemonic in self.READ_INSTRUCTIONS:
            return self._classify_data_ref(target, is_write=False)

        elif mnemonic in self.WRITE_INSTRUCTIONS:
            return self._classify_data_ref(target, is_write=True)

        elif mnemonic in self.RMW_INSTRUCTIONS:
            if self._is_hardware_addr(target):
                return XRefType.HARDWARE
            return XRefType.DATA_RW

        return None

    def _classify_data_ref(self, addr: int, is_write: bool) -> XRefType:
        """Classify a data reference with Apple IIGS-specific types.

        Args:
            addr: Address being accessed.
            is_write: True if this is a write operation.

        Returns:
            XRefType for this access.
        """
        # Hardware registers ($C0xx in any bank)
        if self._is_hardware_addr(addr):
            return XRefType.HARDWARE

        # System vectors (Bank $E1)
        if 0xE10000 <= addr <= 0xE1FFFF:
            return XRefType.SYSTEM

        return XRefType.DATA_WRITE if is_write else XRefType.DATA_READ

    def _is_hardware_addr(self, addr: int) -> bool:
        """Check if address is a hardware register ($C0xx)."""
        low = addr & 0xFFFF
        return 0xC000 <= low <= 0xC0FF

    def _parse_operand_address(self, operand: str) -> Optional[int]:
        """Parse an address from an operand string.

        Args:
            operand: Operand string like "$1234", "$123456", etc.

        Returns:
            Address if parseable, None otherwise.
        """
        if not operand:
            return None

        # Skip immediate mode
        if operand.startswith("#"):
            return None

        # Skip indirect modes for now (could be enhanced)
        if "(" in operand:
            return None

        # Extract hex address
        import re
        match = re.search(r'\$([0-9A-Fa-f]+)', operand)
        if match:
            try:
                return int(match.group(1), 16)
            except ValueError:
                pass

        return None

    def _find_entry_points(self, start: int, end: int) -> None:
        """Find entry points in the analyzed range.

        Entry points are addresses that are jumped/called to
        but have no callers within the ROM (likely API entry points).
        """
        # Get all call/jump targets
        for addr in self.database.all_referenced_addresses():
            if start <= addr < end:
                refs = self.database.get_refs_to(addr)
                # Check if any ref is a call/jump from within ROM
                has_internal_caller = any(
                    r.xref_type in (XRefType.CALL, XRefType.JUMP) and
                    start <= r.from_address < end
                    for r in refs
                )
                if not has_internal_caller and any(
                    r.xref_type in (XRefType.CALL, XRefType.JUMP)
                    for r in refs
                ):
                    self.database.entry_points.add(addr)


# ============================================================================
# Call Graph Generation
# ============================================================================

@dataclass
class CallGraphNode:
    """A node in the call graph."""
    address: int
    name: str = ""
    callers: set[int] = field(default_factory=set)
    callees: set[int] = field(default_factory=set)

    @property
    def is_leaf(self) -> bool:
        """Check if this is a leaf node (no callees)."""
        return len(self.callees) == 0

    @property
    def is_root(self) -> bool:
        """Check if this is a root node (no callers)."""
        return len(self.callers) == 0


class CallGraph:
    """Call graph built from cross-references."""

    def __init__(self, xref_db: XRefDatabase):
        self.nodes: dict[int, CallGraphNode] = {}
        self._build_from_xrefs(xref_db)

    def _build_from_xrefs(self, xref_db: XRefDatabase) -> None:
        """Build call graph from cross-reference database."""
        for xref in xref_db:
            if xref.xref_type not in (XRefType.CALL, XRefType.JUMP):
                continue

            # Ensure nodes exist
            if xref.from_address not in self.nodes:
                self.nodes[xref.from_address] = CallGraphNode(xref.from_address)
            if xref.to_address not in self.nodes:
                self.nodes[xref.to_address] = CallGraphNode(xref.to_address)

            # Add edges
            self.nodes[xref.from_address].callees.add(xref.to_address)
            self.nodes[xref.to_address].callers.add(xref.from_address)

    def get_node(self, address: int) -> Optional[CallGraphNode]:
        """Get a node by address."""
        return self.nodes.get(address)

    def get_roots(self) -> list[CallGraphNode]:
        """Get all root nodes (functions with no callers)."""
        return [node for node in self.nodes.values() if node.is_root]

    def get_leaves(self) -> list[CallGraphNode]:
        """Get all leaf nodes (functions with no callees)."""
        return [node for node in self.nodes.values() if node.is_leaf]

    def get_call_depth(self, address: int, visited: Optional[set] = None) -> int:
        """Get maximum call depth from a function.

        Args:
            address: Starting address.
            visited: Set of visited addresses (for cycle detection).

        Returns:
            Maximum depth (0 for leaf nodes).
        """
        if visited is None:
            visited = set()

        node = self.nodes.get(address)
        if not node or address in visited:
            return 0

        visited.add(address)
        if not node.callees:
            return 0

        max_depth = 0
        for callee in node.callees:
            depth = self.get_call_depth(callee, visited.copy())
            max_depth = max(max_depth, depth + 1)

        return max_depth

    def get_call_chain(self, from_addr: int, to_addr: int,
                       max_depth: int = 10) -> list[list[int]]:
        """Find all call chains from one address to another.

        Args:
            from_addr: Starting address.
            to_addr: Target address.
            max_depth: Maximum chain length.

        Returns:
            List of address chains (each chain is a list of addresses).
        """
        chains = []
        self._find_chains(from_addr, to_addr, [], chains, set(), max_depth)
        return chains

    def _find_chains(self, current: int, target: int, path: list[int],
                     chains: list[list[int]], visited: set, max_depth: int) -> None:
        """Recursive helper for finding call chains."""
        if len(path) > max_depth:
            return

        path = path + [current]

        if current == target:
            chains.append(path)
            return

        if current in visited:
            return

        visited = visited | {current}
        node = self.nodes.get(current)
        if node:
            for callee in node.callees:
                self._find_chains(callee, target, path, chains, visited, max_depth)

    def __len__(self) -> int:
        return len(self.nodes)


# ============================================================================
# Convenience Functions
# ============================================================================

def build_xrefs(
    disasm: "Disassembler",
    data: bytes,
    base_address: int,
    component_name: str = "",
) -> XRefDatabase:
    """Convenience function to build cross-references.

    Args:
        disasm: Disassembler instance.
        data: ROM data bytes.
        base_address: Base address.
        component_name: Optional component name.

    Returns:
        XRefDatabase with all references.
    """
    builder = XRefBuilder(disasm)
    return builder.build(data, base_address, component_name)


def format_xref(xref: XRef) -> str:
    """Format a cross-reference for display.

    Args:
        xref: XRef to format.

    Returns:
        Formatted string.
    """
    type_str = {
        XRefType.CALL: "CALL",
        XRefType.JUMP: "JUMP",
        XRefType.BRANCH: "BRANCH",
        XRefType.VECTOR: "VECTOR",
        XRefType.DATA_READ: "READ",
        XRefType.DATA_WRITE: "WRITE",
        XRefType.DATA_RW: "RMW",
        XRefType.POINTER: "PTR",
        XRefType.HARDWARE: "HW",
        XRefType.SYSTEM: "SYS",
        XRefType.TOOLBOX: "TOOL",
    }.get(xref.xref_type, "?")

    return f"${xref.from_address:06X} -> ${xref.to_address:06X} [{type_str}] {xref.instruction}"


def format_refs_to(db: XRefDatabase, address: int) -> list[str]:
    """Format all references TO an address.

    Args:
        db: XRefDatabase to query.
        address: Target address.

    Returns:
        List of formatted reference strings.
    """
    refs = db.get_refs_to(address)
    return [format_xref(r) for r in refs]


def format_refs_from(db: XRefDatabase, address: int) -> list[str]:
    """Format all references FROM an address.

    Args:
        db: XRefDatabase to query.
        address: Source address.

    Returns:
        List of formatted reference strings.
    """
    refs = db.get_refs_from(address)
    return [format_xref(r) for r in refs]


def format_xref_list(xrefs: list[XRef], max_items: int = 20) -> str:
    """Format list of cross-references as text.

    Args:
        xrefs: List of XRef objects.
        max_items: Maximum number to show.

    Returns:
        Formatted string.
    """
    if not xrefs:
        return "No references"

    lines = []
    for i, xref in enumerate(xrefs[:max_items]):
        lines.append(format_xref(xref))

    if len(xrefs) > max_items:
        lines.append(f"  ... and {len(xrefs) - max_items} more")

    return "\n".join(lines)
