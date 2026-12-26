"""Context Analyzer for AI Annotation.

Performs deeper analysis of code context to provide richer information
to the AI annotation system, addressing gaps in pattern recognition,
processor state tracking, and semantic understanding.

Integrates with hw_registers.py for authoritative I/O register information.
"""

import logging
from dataclasses import dataclass, field
from typing import List, Dict, Optional, Tuple, Set, TYPE_CHECKING

from .hw_registers import get_register, get_register_info, HWRegister
from .toolbox_reference import get_tool_name, decode_tool_call, get_function_name

if TYPE_CHECKING:
    from .disasm import DisasmLine

logger = logging.getLogger(__name__)


# 65816 Opcode categories for semantic analysis
BRANCH_OPCODES = {
    0x10, 0x30, 0x50, 0x70, 0x90, 0xB0, 0xD0, 0xF0,  # Bxx
    0x80, 0x82,  # BRA, BRL
}

CALL_OPCODES = {
    0x20,  # JSR abs
    0x22,  # JSL long
    0xFC,  # JSR (abs,X)
}

RETURN_OPCODES = {
    0x60,  # RTS
    0x6B,  # RTL
    0x40,  # RTI
}

STACK_OPCODES = {
    0x48, 0x08, 0x5A, 0xDA, 0x0B, 0x4B, 0x8B,  # PHA, PHP, PHY, PHX, PHD, PHK, PHB
    0x68, 0x28, 0x7A, 0xFA, 0x2B, 0xAB,  # PLA, PLP, PLY, PLX, PLD, PLB
    0xF4, 0xD4, 0x62,  # PEA, PEI, PER
}

# Toolbox dispatch vector
TOOLBOX_VECTOR = 0xE10000

# Note: I/O register definitions are now in hw_registers.py
# Use get_register() and get_register_info() for authoritative data


@dataclass
class ProcessorState:
    """Tracked 65816 processor state."""
    m_flag: Optional[bool] = None  # True = 8-bit A, False = 16-bit A, None = unknown
    x_flag: Optional[bool] = None  # True = 8-bit X/Y, False = 16-bit X/Y
    emulation_mode: bool = False
    direct_page: Optional[int] = None
    data_bank: Optional[int] = None


@dataclass
class StackParameter:
    """A parameter detected on the stack before a toolbox call."""
    address: int           # Address of the push instruction
    instruction: str       # Full instruction text (e.g., "PEA $1234")
    value: Optional[int] = None  # Immediate value if known
    byte_count: int = 2    # Size in bytes (2 or 4)
    param_name: str = ""   # From documentation if available
    push_order: int = 0    # Position in call sequence (0 = first pushed)


@dataclass
class ToolboxCall:
    """Detected toolbox call pattern."""
    address: int
    tool_number: int
    tool_name: str = ""
    function_number: int = 0  # Low byte of tool_number
    parameters: List[StackParameter] = field(default_factory=list)
    result_space: int = 0  # Bytes allocated for result before call
    stack_frame_size: int = 0  # Total bytes pushed before JSL


@dataclass
class HardwareAccess:
    """Detected hardware register access."""
    address: int
    register_addr: int
    register_name: str
    access_type: str  # "read" or "write"
    description: str = ""  # Full register description
    bit_fields: List[str] = field(default_factory=list)  # Bit field descriptions


@dataclass
class CodePattern:
    """Identified code pattern."""
    pattern_type: str  # "prologue", "epilogue", "toolbox_call", "loop", etc.
    start_address: int
    end_address: int
    description: str
    details: Dict = field(default_factory=dict)


@dataclass
class AnalyzedContext:
    """Rich analyzed context for AI annotation."""

    # Processor state at chunk start
    initial_state: ProcessorState = field(default_factory=ProcessorState)

    # State changes within the chunk
    state_changes: Dict[int, ProcessorState] = field(default_factory=dict)

    # Detected patterns
    toolbox_calls: List[ToolboxCall] = field(default_factory=list)
    hardware_accesses: List[HardwareAccess] = field(default_factory=list)
    code_patterns: List[CodePattern] = field(default_factory=list)

    # Call graph info
    calls_to: Set[int] = field(default_factory=set)  # Addresses this code calls
    called_from: Set[int] = field(default_factory=set)  # Addresses that call this code

    # Branch targets within chunk
    branch_targets: Set[int] = field(default_factory=set)

    # Data structure accesses
    structure_accesses: List[Tuple[int, str, int]] = field(default_factory=list)  # (addr, struct_name, offset)


class ContextAnalyzer:
    """Analyzes code context for richer AI prompts.

    Uses centralized toolbox_reference module for tool names/functions
    and hw_registers module for I/O register information.
    """

    def __init__(self, disasm_lines: List["DisasmLine"], base_address: int = 0):
        self.lines = disasm_lines
        self.base_address = base_address
        self._line_by_addr: Dict[int, "DisasmLine"] = {
            line.address: line for line in disasm_lines
        }

    def analyze(self) -> AnalyzedContext:
        """Perform full context analysis."""
        ctx = AnalyzedContext()

        if not self.lines:
            return ctx

        # Track processor state
        self._analyze_processor_state(ctx)

        # Detect toolbox calls
        self._detect_toolbox_calls(ctx)

        # Detect hardware accesses
        self._detect_hardware_accesses(ctx)

        # Detect code patterns
        self._detect_patterns(ctx)

        # Analyze branches and calls
        self._analyze_control_flow(ctx)

        return ctx

    def _analyze_processor_state(self, ctx: AnalyzedContext):
        """Track processor state changes through the code."""
        state = ProcessorState()

        for line in self.lines:
            if len(line.bytes) == 0:
                continue

            opcode = line.bytes[0]

            # REP - Reset Processor Status Bits
            if opcode == 0xC2 and len(line.bytes) >= 2:
                flags = line.bytes[1]
                if flags & 0x20:  # M flag
                    state.m_flag = False  # 16-bit A
                if flags & 0x10:  # X flag
                    state.x_flag = False  # 16-bit X/Y
                ctx.state_changes[line.address] = ProcessorState(
                    m_flag=state.m_flag,
                    x_flag=state.x_flag,
                )

            # SEP - Set Processor Status Bits
            elif opcode == 0xE2 and len(line.bytes) >= 2:
                flags = line.bytes[1]
                if flags & 0x20:  # M flag
                    state.m_flag = True  # 8-bit A
                if flags & 0x10:  # X flag
                    state.x_flag = True  # 8-bit X/Y
                ctx.state_changes[line.address] = ProcessorState(
                    m_flag=state.m_flag,
                    x_flag=state.x_flag,
                )

            # XCE - Exchange Carry and Emulation
            elif opcode == 0xFB:
                state.emulation_mode = not state.emulation_mode
                ctx.state_changes[line.address] = ProcessorState(
                    emulation_mode=state.emulation_mode,
                )

        ctx.initial_state = ProcessorState(
            m_flag=state.m_flag,
            x_flag=state.x_flag,
        )

    def _detect_toolbox_calls(self, ctx: AnalyzedContext):
        """Detect toolbox call patterns (JSL $E10000) with stack parameter analysis."""
        for i, line in enumerate(self.lines):
            if len(line.bytes) < 4:
                continue

            opcode = line.bytes[0]

            # JSL long (0x22) to toolbox vector
            if opcode == 0x22:
                target = (line.bytes[3] << 16) | (line.bytes[2] << 8) | line.bytes[1]
                if target == TOOLBOX_VECTOR:
                    # Analyze the full stack frame before JSL
                    tool_num, params, stack_size = self._analyze_toolbox_stack_frame(i)
                    if tool_num is not None:
                        # Use centralized toolbox_reference for decoding
                        tool_name = decode_tool_call(tool_num)
                        call = ToolboxCall(
                            address=line.address,
                            tool_number=tool_num,
                            tool_name=tool_name,
                            function_number=tool_num & 0xFF,
                            parameters=params,
                            stack_frame_size=stack_size,
                        )
                        ctx.toolbox_calls.append(call)

    def _analyze_toolbox_stack_frame(self, jsl_index: int) -> Tuple[Optional[int], List[StackParameter], int]:
        """Analyze stack frame setup before a JSL $E10000 toolbox call.

        Returns:
            Tuple of (tool_number, parameters_list, total_stack_bytes)
        """
        # Push opcodes and their stack effects
        PUSH_OPCODES = {
            0xF4: (3, 2, "PEA"),   # PEA abs - 3 bytes, pushes 2
            0xD4: (2, 2, "PEI"),   # PEI (dp) - 2 bytes, pushes 2
            0x62: (3, 2, "PER"),   # PER rel - 3 bytes, pushes 2
            0x48: (1, 2, "PHA"),   # PHA - 1 byte, pushes 1 or 2 (M flag)
            0xDA: (1, 2, "PHX"),   # PHX - 1 byte, pushes 1 or 2 (X flag)
            0x5A: (1, 2, "PHY"),   # PHY - 1 byte, pushes 1 or 2 (X flag)
            0x8B: (1, 1, "PHB"),   # PHB - 1 byte, pushes 1
            0x0B: (1, 2, "PHD"),   # PHD - 1 byte, pushes 2
            0x4B: (1, 1, "PHK"),   # PHK - 1 byte, pushes 1
            0x08: (1, 1, "PHP"),   # PHP - 1 byte, pushes 1
        }

        parameters = []
        tool_number = None
        total_stack = 0
        push_order = 0

        # Scan backward from JSL looking for push instructions
        # Stop at: branch, label, JSR/JSL, or 30 instructions back
        # Note: use max(-1, ...) to ensure index 0 is included in the scan
        for i in range(jsl_index - 1, max(-1, jsl_index - 30), -1):
            line = self.lines[i]
            if len(line.bytes) == 0:
                continue

            opcode = line.bytes[0]

            # Stop at control flow instructions (except the pushes we want)
            if opcode in BRANCH_OPCODES or opcode in CALL_OPCODES or opcode in RETURN_OPCODES:
                break

            # Check for push instructions
            if opcode in PUSH_OPCODES:
                instr_len, push_size, mnemonic = PUSH_OPCODES[opcode]

                # Build instruction description
                if opcode == 0xF4 and len(line.bytes) >= 3:  # PEA
                    value = (line.bytes[2] << 8) | line.bytes[1]
                    instr_text = f"PEA ${value:04X}"

                    # First PEA is typically the tool number
                    if tool_number is None and push_order == 0:
                        tool_number = value
                    else:
                        param = StackParameter(
                            address=line.address,
                            instruction=instr_text,
                            value=value,
                            byte_count=2,
                            push_order=push_order,
                        )
                        parameters.append(param)
                elif opcode == 0x48:  # PHA
                    param = StackParameter(
                        address=line.address,
                        instruction="PHA",
                        byte_count=2,  # Assume 16-bit mode
                        push_order=push_order,
                    )
                    parameters.append(param)
                elif opcode == 0xDA:  # PHX
                    param = StackParameter(
                        address=line.address,
                        instruction="PHX",
                        byte_count=2,
                        push_order=push_order,
                    )
                    parameters.append(param)
                elif opcode == 0x5A:  # PHY
                    param = StackParameter(
                        address=line.address,
                        instruction="PHY",
                        byte_count=2,
                        push_order=push_order,
                    )
                    parameters.append(param)

                total_stack += push_size
                push_order += 1

        # Reverse parameters so they're in push order (first pushed = first in list)
        parameters.reverse()

        return tool_number, parameters, total_stack

    def _find_tool_number(self, jsl_index: int) -> Optional[int]:
        """Look backward from JSL to find the pushed tool number."""
        # Tool number is typically pushed just before JSL
        for i in range(jsl_index - 1, max(0, jsl_index - 10), -1):
            line = self.lines[i]
            if len(line.bytes) >= 3:
                opcode = line.bytes[0]
                # PEA immediate
                if opcode == 0xF4:
                    return (line.bytes[2] << 8) | line.bytes[1]
        return None

    def _detect_hardware_accesses(self, ctx: AnalyzedContext):
        """Detect I/O register accesses using authoritative hw_registers data."""
        # Opcodes that access memory (and might hit I/O registers)
        READ_OPCODES = {
            0xAD,  # LDA abs
            0xAE,  # LDX abs
            0xAC,  # LDY abs
            0x2C,  # BIT abs
            0x0C,  # TSB abs
            0x1C,  # TRB abs
        }
        WRITE_OPCODES = {
            0x8D,  # STA abs
            0x8E,  # STX abs
            0x8C,  # STY abs
            0x9C,  # STZ abs
            0x0C,  # TSB abs (read-modify-write)
            0x1C,  # TRB abs (read-modify-write)
        }

        for line in self.lines:
            if len(line.bytes) < 3:
                continue

            opcode = line.bytes[0]

            # Check for absolute addressing modes that access I/O
            if opcode in READ_OPCODES or opcode in WRITE_OPCODES:
                addr = (line.bytes[2] << 8) | line.bytes[1]

                # Only process I/O range
                if not (0xC000 <= addr <= 0xC0FF):
                    continue

                # Use authoritative hw_registers data
                reg = get_register(addr)
                if reg:
                    # Build bit field descriptions
                    bit_fields = []
                    for bf in reg.bits:
                        if bf.end_bit is not None:
                            bit_fields.append(f"Bits {bf.bit}-{bf.end_bit}: {bf.name} - {bf.description}")
                        else:
                            bit_fields.append(f"Bit {bf.bit}: {bf.name} - {bf.description}")

                    # Determine access type
                    if opcode in (0x0C, 0x1C):  # TSB/TRB are read-modify-write
                        access_type = "read-modify-write"
                    elif opcode in READ_OPCODES:
                        access_type = "read"
                    else:
                        access_type = "write"

                    access = HardwareAccess(
                        address=line.address,
                        register_addr=addr,
                        register_name=reg.name,
                        access_type=access_type,
                        description=reg.description,
                        bit_fields=bit_fields,
                    )
                    ctx.hardware_accesses.append(access)
                else:
                    # Unknown register in I/O space
                    access = HardwareAccess(
                        address=line.address,
                        register_addr=addr,
                        register_name=f"Unknown ${addr:04X}",
                        access_type="read" if opcode in READ_OPCODES else "write",
                        description="Unknown I/O register",
                    )
                    ctx.hardware_accesses.append(access)

    def _get_io_register_info(self, addr: int) -> Optional[HWRegister]:
        """Get full register info for an address using hw_registers module."""
        return get_register(addr)

    def _detect_patterns(self, ctx: AnalyzedContext):
        """Detect common code patterns."""
        if not self.lines:
            return

        # Build address set for quick lookup
        addr_set = {line.address for line in self.lines}
        start_addr = self.lines[0].address

        # Check for function prologue
        if len(self.lines) >= 3:
            first_ops = [line.bytes[0] if line.bytes else 0 for line in self.lines[:5]]

            # Common prologue patterns
            prologue_indicators = []
            if 0x8B in first_ops[:3]:  # PHB
                prologue_indicators.append("PHB (save data bank)")
            if 0x0B in first_ops[:3]:  # PHD
                prologue_indicators.append("PHD (save direct page)")
            if 0x48 in first_ops[:3]:  # PHA
                prologue_indicators.append("PHA (save accumulator)")
            if 0xDA in first_ops[:3]:  # PHX
                prologue_indicators.append("PHX (save X)")
            if 0x5A in first_ops[:3]:  # PHY
                prologue_indicators.append("PHY (save Y)")
            if 0x08 in first_ops[:3]:  # PHP
                prologue_indicators.append("PHP (save processor status)")

            if prologue_indicators:
                ctx.code_patterns.append(CodePattern(
                    pattern_type="prologue",
                    start_address=self.lines[0].address,
                    end_address=self.lines[min(4, len(self.lines) - 1)].address,
                    description=f"Function prologue: {', '.join(prologue_indicators[:3])}",
                    details={"indicators": prologue_indicators},
                ))

        # Check for function epilogue
        if len(self.lines) >= 3:
            last_ops = [line.bytes[0] if line.bytes else 0 for line in self.lines[-5:]]

            epilogue_indicators = []
            if 0x2B in last_ops:  # PLD
                epilogue_indicators.append("PLD (restore direct page)")
            if 0xAB in last_ops:  # PLB
                epilogue_indicators.append("PLB (restore data bank)")
            if 0x68 in last_ops:  # PLA
                epilogue_indicators.append("PLA (restore accumulator)")
            if 0xFA in last_ops:  # PLX
                epilogue_indicators.append("PLX (restore X)")
            if 0x7A in last_ops:  # PLY
                epilogue_indicators.append("PLY (restore Y)")
            if 0x28 in last_ops:  # PLP
                epilogue_indicators.append("PLP (restore processor status)")

            return_type = None
            if 0x6B in last_ops:  # RTL
                return_type = "RTL (return long)"
            elif 0x60 in last_ops:  # RTS
                return_type = "RTS (return short)"
            elif 0x40 in last_ops:  # RTI
                return_type = "RTI (return from interrupt)"

            if return_type:
                desc = f"Function epilogue: {return_type}"
                if epilogue_indicators:
                    desc = f"Function epilogue: {', '.join(epilogue_indicators[:2])}, {return_type}"
                ctx.code_patterns.append(CodePattern(
                    pattern_type="epilogue",
                    start_address=self.lines[-min(4, len(self.lines))].address,
                    end_address=self.lines[-1].address,
                    description=desc,
                    details={"indicators": epilogue_indicators, "return_type": return_type},
                ))

        # Detect loops (backward branches)
        self._detect_loops(ctx, addr_set, start_addr)

        # Detect switch/dispatch patterns
        self._detect_dispatch_tables(ctx)

    def _detect_loops(self, ctx: AnalyzedContext, addr_set: set, start_addr: int):
        """Detect loop patterns by finding backward branches."""
        for line in self.lines:
            if len(line.bytes) < 2:
                continue

            opcode = line.bytes[0]

            # Check branch instructions
            if opcode not in BRANCH_OPCODES:
                continue

            # Calculate branch target
            target = None
            if opcode == 0x82 and len(line.bytes) >= 3:  # BRL (16-bit relative)
                offset = (line.bytes[2] << 8) | line.bytes[1]
                if offset > 0x7FFF:
                    offset -= 0x10000
                target = line.address + 3 + offset
            elif len(line.bytes) >= 2:  # 8-bit relative branches
                offset = line.bytes[1]
                if offset > 127:
                    offset -= 256
                target = line.address + 2 + offset

            if target is None:
                continue

            # Backward branch = potential loop
            if target < line.address and target >= start_addr:
                # Determine loop type
                loop_type = "conditional loop"
                if opcode == 0x80:  # BRA
                    loop_type = "unconditional loop (infinite or multi-exit)"
                elif opcode == 0x82:  # BRL
                    loop_type = "long branch loop"
                elif opcode == 0xD0:  # BNE
                    loop_type = "loop while not equal (count down)"
                elif opcode == 0xF0:  # BEQ
                    loop_type = "loop while equal"
                elif opcode == 0x90:  # BCC/BLT
                    loop_type = "loop while less than"
                elif opcode == 0xB0:  # BCS/BGE
                    loop_type = "loop while greater or equal"
                elif opcode == 0x10:  # BPL
                    loop_type = "loop while positive"
                elif opcode == 0x30:  # BMI
                    loop_type = "loop while negative"

                ctx.code_patterns.append(CodePattern(
                    pattern_type="loop",
                    start_address=target,
                    end_address=line.address,
                    description=f"Loop: {loop_type} (branches back to ${target:06X})",
                    details={
                        "branch_address": line.address,
                        "target_address": target,
                        "branch_opcode": opcode,
                    },
                ))

    def _detect_dispatch_tables(self, ctx: AnalyzedContext):
        """Detect switch/dispatch table patterns."""
        for i, line in enumerate(self.lines):
            if len(line.bytes) < 1:
                continue

            opcode = line.bytes[0]

            # Look for JMP (abs,X) pattern - common for dispatch tables
            if opcode == 0x7C and len(line.bytes) >= 3:  # JMP (abs,X)
                table_addr = (line.bytes[2] << 8) | line.bytes[1]
                ctx.code_patterns.append(CodePattern(
                    pattern_type="dispatch",
                    start_address=line.address,
                    end_address=line.address + len(line.bytes),
                    description=f"Dispatch table jump - indexed jump via table at ${table_addr:04X}",
                    details={"table_address": table_addr},
                ))

            # Look for JSR (abs,X) pattern
            elif opcode == 0xFC and len(line.bytes) >= 3:  # JSR (abs,X)
                table_addr = (line.bytes[2] << 8) | line.bytes[1]
                ctx.code_patterns.append(CodePattern(
                    pattern_type="dispatch",
                    start_address=line.address,
                    end_address=line.address + len(line.bytes),
                    description=f"Dispatch table call - indexed call via table at ${table_addr:04X}",
                    details={"table_address": table_addr},
                ))

    def _analyze_control_flow(self, ctx: AnalyzedContext):
        """Analyze branches and calls."""
        for line in self.lines:
            if len(line.bytes) < 2:
                continue

            opcode = line.bytes[0]

            # Branch instructions
            if opcode in BRANCH_OPCODES:
                if opcode in (0x80, 0x82):  # BRA, BRL
                    # Calculate target
                    if opcode == 0x80 and len(line.bytes) >= 2:
                        offset = line.bytes[1]
                        if offset > 127:
                            offset -= 256
                        target = line.address + 2 + offset
                        ctx.branch_targets.add(target)
                elif len(line.bytes) >= 2:
                    offset = line.bytes[1]
                    if offset > 127:
                        offset -= 256
                    target = line.address + 2 + offset
                    ctx.branch_targets.add(target)

            # Call instructions
            elif opcode in CALL_OPCODES:
                if opcode == 0x20 and len(line.bytes) >= 3:  # JSR abs
                    target = (line.bytes[2] << 8) | line.bytes[1]
                    ctx.calls_to.add(target)
                elif opcode == 0x22 and len(line.bytes) >= 4:  # JSL long
                    target = (line.bytes[3] << 16) | (line.bytes[2] << 8) | line.bytes[1]
                    ctx.calls_to.add(target)

    def format_for_prompt(self, ctx: AnalyzedContext) -> str:
        """Format analyzed context for inclusion in AI prompt."""
        parts = []

        # Processor state
        if ctx.state_changes:
            parts.append("## Processor State Changes")
            for addr, state in sorted(ctx.state_changes.items()):
                mode_desc = []
                if state.m_flag is not None:
                    mode_desc.append(f"A={'8-bit' if state.m_flag else '16-bit'}")
                if state.x_flag is not None:
                    mode_desc.append(f"X/Y={'8-bit' if state.x_flag else '16-bit'}")
                if mode_desc:
                    parts.append(f"- ${addr:06X}: {', '.join(mode_desc)}")
            parts.append("")

        # Toolbox calls with stack parameter analysis
        if ctx.toolbox_calls:
            parts.append("## Detected Toolbox Calls")
            for call in ctx.toolbox_calls:
                func_num = call.tool_number & 0xFF
                parts.append(
                    f"- ${call.address:06X}: {call.tool_name} function ${func_num:02X}"
                )
                # Include stack frame details
                if call.stack_frame_size > 0:
                    parts.append(f"  Stack frame: {call.stack_frame_size} bytes")
                if call.parameters:
                    parts.append("  Parameters pushed (in order):")
                    for param in call.parameters[:6]:  # Limit to 6 params
                        if param.value is not None:
                            parts.append(f"    - ${param.address:06X}: {param.instruction} (value=${param.value:04X})")
                        else:
                            parts.append(f"    - ${param.address:06X}: {param.instruction}")
            parts.append("")

        # Hardware accesses
        if ctx.hardware_accesses:
            parts.append("## Hardware Register Accesses")
            for access in ctx.hardware_accesses:
                parts.append(
                    f"- ${access.address:06X}: {access.access_type.upper()} {access.register_name}"
                )
            parts.append("")

        # Code patterns
        if ctx.code_patterns:
            parts.append("## Detected Patterns")
            for pattern in ctx.code_patterns:
                parts.append(f"- {pattern.pattern_type}: {pattern.description}")
            parts.append("")

        # Loop detection - analyze branch targets more thoroughly
        if self.lines and ctx.branch_targets:
            start_addr = self.lines[0].address
            end_addr = self.lines[-1].address

            # Classify branches as loops (backward) or conditionals (forward)
            backward_branches = []  # (branch_addr, target_addr)
            forward_branches = []

            for line in self.lines:
                if len(line.bytes) < 2:
                    continue
                opcode = line.bytes[0]
                if opcode in BRANCH_OPCODES:
                    # Calculate target
                    if opcode == 0x82 and len(line.bytes) >= 3:  # BRL (16-bit)
                        offset = (line.bytes[2] << 8) | line.bytes[1]
                        if offset > 0x7FFF:
                            offset -= 0x10000
                        target = line.address + 3 + offset
                    elif len(line.bytes) >= 2:
                        offset = line.bytes[1]
                        if offset > 127:
                            offset -= 256
                        target = line.address + 2 + offset
                    else:
                        continue

                    # Only consider internal branches
                    if start_addr <= target <= end_addr:
                        if target < line.address:
                            backward_branches.append((line.address, target))
                        else:
                            forward_branches.append((line.address, target))

            # Format loop analysis
            if backward_branches:
                parts.append("## Detected Loops (backward branches)")
                for branch_addr, target_addr in backward_branches:
                    loop_size = branch_addr - target_addr
                    parts.append(
                        f"- Loop at ${target_addr:06X}: {loop_size} bytes, "
                        f"branch from ${branch_addr:06X}"
                    )
                parts.append("")

            if forward_branches:
                parts.append("## Conditional Branches (forward)")
                for branch_addr, target_addr in forward_branches[:5]:  # Limit
                    parts.append(f"- ${branch_addr:06X} → ${target_addr:06X}")
                if len(forward_branches) > 5:
                    parts.append(f"  ... and {len(forward_branches) - 5} more")
                parts.append("")

        return "\n".join(parts) if parts else ""


def analyze_code_context(lines: List["DisasmLine"]) -> Tuple[AnalyzedContext, str]:
    """Convenience function to analyze and format code context."""
    analyzer = ContextAnalyzer(lines)
    ctx = analyzer.analyze()
    formatted = analyzer.format_for_prompt(ctx)
    return ctx, formatted
