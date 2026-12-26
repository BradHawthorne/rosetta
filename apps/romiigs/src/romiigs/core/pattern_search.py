"""Instruction Pattern Search for 65816 disassembly.

Allows searching disassembly by instruction patterns like:
- "JSL $E1xxxx" - Toolbox calls
- "LDA #$xx" - Any immediate load
- "STA $00xx" - Direct page stores
- "JSR ?????" - Any JSR

Pattern syntax:
- Uppercase mnemonic (LDA, STA, JSR, etc.)
- # prefix for immediate mode
- $ prefix for addresses
- x or ? as wildcard nibble
- * as full operand wildcard
"""

import re
from dataclasses import dataclass
from typing import Iterator, Optional, TYPE_CHECKING

if TYPE_CHECKING:
    from .disasm import Disassembler, DisasmLine


@dataclass
class PatternMatch:
    """A pattern match result."""
    address: int
    line: "DisasmLine"
    matched_pattern: str


@dataclass
class InstructionPattern:
    """Compiled instruction pattern for searching."""
    original: str
    mnemonic_pattern: re.Pattern
    operand_pattern: Optional[re.Pattern]
    mode: Optional[str] = None  # "imm", "abs", "dp", etc.

    def matches(self, line: "DisasmLine") -> bool:
        """Check if a disasm line matches this pattern."""
        # Check mnemonic
        if not self.mnemonic_pattern.match(line.mnemonic.upper()):
            return False

        # If no operand pattern, mnemonic-only match
        if self.operand_pattern is None:
            return True

        # Check operand
        return bool(self.operand_pattern.match(line.operand.upper()))


def compile_pattern(pattern: str) -> InstructionPattern:
    """Compile a search pattern string into a matcher.

    Pattern syntax:
        "JSL"           - Match mnemonic only
        "JSL *"         - Match JSL with any operand
        "JSL $E1xxxx"   - Match JSL with address E1xxxx (x=wildcard)
        "LDA #$xx"      - Match LDA immediate with any byte
        "STA $00??"     - Match STA with DP address (? = wildcard)
        "??? $xxxx"     - Match any mnemonic with 16-bit address
        "BEQ *"         - Match BEQ with any target

    Args:
        pattern: Pattern string to compile.

    Returns:
        Compiled InstructionPattern.

    Raises:
        ValueError: If pattern syntax is invalid.
    """
    pattern = pattern.strip()
    if not pattern:
        raise ValueError("Empty pattern")

    # Split into mnemonic and operand
    parts = pattern.split(None, 1)
    mnemonic_str = parts[0].upper()
    operand_str = parts[1].upper() if len(parts) > 1 else None

    # Compile mnemonic pattern
    # Replace ? with . for single-char wildcard
    mnemonic_re = mnemonic_str.replace("?", ".").replace("*", ".*")
    try:
        mnemonic_pattern = re.compile(f"^{mnemonic_re}$", re.IGNORECASE)
    except re.error as e:
        raise ValueError(f"Invalid mnemonic pattern: {e}")

    # Compile operand pattern
    operand_pattern = None
    mode = None

    if operand_str:
        if operand_str == "*":
            # Match any operand
            operand_pattern = re.compile(r".*")
        else:
            # Detect addressing mode
            if operand_str.startswith("#"):
                mode = "imm"
                operand_str = operand_str[1:]  # Remove #

            # Convert pattern to regex
            # Replace x and ? with [0-9A-F] for hex wildcard
            operand_re = ""
            i = 0
            while i < len(operand_str):
                ch = operand_str[i]
                if ch == "$":
                    operand_re += r"\$"
                elif ch.upper() in "X?":
                    operand_re += "[0-9A-Fa-f]"
                elif ch == "*":
                    operand_re += ".*"
                elif ch == "(":
                    operand_re += r"\("
                elif ch == ")":
                    operand_re += r"\)"
                elif ch == ",":
                    operand_re += r"\s*,\s*"
                elif ch == " ":
                    operand_re += r"\s*"
                else:
                    operand_re += re.escape(ch)
                i += 1

            # Add immediate mode prefix back if needed
            if mode == "imm":
                operand_re = r"#\s*" + operand_re

            try:
                operand_pattern = re.compile(f"^{operand_re}$", re.IGNORECASE)
            except re.error as e:
                raise ValueError(f"Invalid operand pattern: {e}")

    return InstructionPattern(
        original=pattern,
        mnemonic_pattern=mnemonic_pattern,
        operand_pattern=operand_pattern,
        mode=mode,
    )


def search_instructions(
    disasm: "Disassembler",
    data: bytes,
    base_address: int,
    pattern: str,
    max_results: int = 1000,
) -> list[PatternMatch]:
    """Search disassembly for instructions matching a pattern.

    Args:
        disasm: Disassembler instance to use.
        data: ROM data bytes.
        base_address: Base address for disassembly.
        pattern: Pattern string to search for.
        max_results: Maximum number of results to return.

    Returns:
        List of PatternMatch objects.
    """
    compiled = compile_pattern(pattern)
    results = []

    # Disassemble and search
    lines = disasm.disassemble_range(data, base_address)

    for line in lines:
        if compiled.matches(line):
            results.append(PatternMatch(
                address=line.address,
                line=line,
                matched_pattern=pattern,
            ))
            if len(results) >= max_results:
                break

    return results


def search_instructions_iter(
    disasm: "Disassembler",
    data: bytes,
    base_address: int,
    pattern: str,
) -> Iterator[PatternMatch]:
    """Search disassembly for instructions matching a pattern (iterator).

    Args:
        disasm: Disassembler instance to use.
        data: ROM data bytes.
        base_address: Base address for disassembly.
        pattern: Pattern string to search for.

    Yields:
        PatternMatch objects as found.
    """
    compiled = compile_pattern(pattern)

    # Disassemble and search
    lines = disasm.disassemble_range(data, base_address)

    for line in lines:
        if compiled.matches(line):
            yield PatternMatch(
                address=line.address,
                line=line,
                matched_pattern=pattern,
            )


# Predefined patterns for common searches
TOOLBOX_CALL = "JSL $E10000"  # Toolbox dispatcher
PRODOS_CALL = "JSL $E100A8"  # ProDOS 16 call
GSOS_CALL = "JSL $E100A8"    # GS/OS call (same as ProDOS 16)
ANY_JSL = "JSL *"
ANY_JSR = "JSR *"
ANY_JMP = "JMP *"
ANY_BRANCH = "B?? *"
IMMEDIATE_LOAD = "LDA #*"
DIRECT_PAGE_STORE = "STA $00??"


def find_toolbox_calls(
    disasm: "Disassembler",
    data: bytes,
    base_address: int,
) -> list[PatternMatch]:
    """Find all toolbox calls (JSL $E10000).

    Args:
        disasm: Disassembler instance.
        data: ROM data bytes.
        base_address: Base address.

    Returns:
        List of toolbox call matches.
    """
    return search_instructions(disasm, data, base_address, TOOLBOX_CALL)


def find_all_calls(
    disasm: "Disassembler",
    data: bytes,
    base_address: int,
) -> list[PatternMatch]:
    """Find all JSR and JSL instructions.

    Args:
        disasm: Disassembler instance.
        data: ROM data bytes.
        base_address: Base address.

    Returns:
        List of call matches.
    """
    jsr_matches = search_instructions(disasm, data, base_address, ANY_JSR)
    jsl_matches = search_instructions(disasm, data, base_address, ANY_JSL)

    # Combine and sort by address
    all_matches = jsr_matches + jsl_matches
    all_matches.sort(key=lambda m: m.address)
    return all_matches


def find_all_branches(
    disasm: "Disassembler",
    data: bytes,
    base_address: int,
) -> list[PatternMatch]:
    """Find all branch instructions (BEQ, BNE, BCC, BCS, etc.).

    Args:
        disasm: Disassembler instance.
        data: ROM data bytes.
        base_address: Base address.

    Returns:
        List of branch matches.
    """
    branch_mnemonics = [
        "BEQ", "BNE", "BCC", "BCS", "BMI", "BPL", "BVS", "BVC",
        "BRA", "BRL",
    ]
    all_matches = []

    for mnem in branch_mnemonics:
        matches = search_instructions(disasm, data, base_address, f"{mnem} *")
        all_matches.extend(matches)

    all_matches.sort(key=lambda m: m.address)
    return all_matches
