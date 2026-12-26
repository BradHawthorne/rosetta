"""Prompt construction for AI-assisted ROM annotation.

Builds structured prompts that provide the LLM with:
- System context about the Apple IIGS architecture
- Reference examples from toolbox documentation
- Disassembly of the target code block
- Known symbols, entry points, and region context
- Full access to all documentation categories:
  - Toolbox component documentation files (docs/api/toolbox)
  - Firmware documentation (Bank $FF)
  - GS/OS documentation
  - Hardware documentation (I/O registers, undocumented features)
  - Reference materials
"""

import logging
from dataclasses import dataclass, field
from pathlib import Path
from typing import Optional, TYPE_CHECKING

if TYPE_CHECKING:
    from .disasm import DisasmLine, Disassembler
    from .region_map import RegionMap
    from .annotations import RomAnnotations, RichEntryPoint
    from .rom_definitions import ComponentDef, FunctionDef
    from .xref import XRefDatabase

logger = logging.getLogger(__name__)


@dataclass
class AnnotationContext:
    """Context gathered for a single annotation request."""

    # Target code
    disasm_lines: list["DisasmLine"] = field(default_factory=list)
    context_before: list["DisasmLine"] = field(default_factory=list)
    context_after: list["DisasmLine"] = field(default_factory=list)

    # Known metadata
    component_name: str = ""
    component_description: str = ""
    function_name: str = ""
    function_description: str = ""
    entry_points_in_range: list["RichEntryPoint"] = field(default_factory=list)
    known_symbols: dict[int, str] = field(default_factory=dict)

    # Region context
    region_types: dict[int, str] = field(default_factory=dict)  # addr -> type name
    surrounding_regions: list[str] = field(default_factory=list)

    # Toolbox context
    tool_functions: list["FunctionDef"] = field(default_factory=list)

    # Documentation context (from loaded MD files)
    documentation_context: str = ""
    historical_context: str = ""
    architecture_diagrams: list[str] = field(default_factory=list)
    related_entry_points: dict[int, str] = field(default_factory=dict)

    # Analyzed context (processor state, patterns, hardware accesses)
    analyzed_context: str = ""
    processor_state_info: str = ""
    detected_patterns: list[str] = field(default_factory=list)
    toolbox_calls: list[str] = field(default_factory=list)
    hardware_accesses: list[str] = field(default_factory=list)

    # Enhanced context (call graph, structures, feedback)
    call_graph_context: str = ""
    structure_accesses: list[str] = field(default_factory=list)
    direct_page_vars: dict[int, str] = field(default_factory=dict)
    user_feedback_context: str = ""

    # Learning context (from user feedback history)
    accepted_examples: list[str] = field(default_factory=list)  # Good annotations to emulate
    rejected_patterns: list[tuple[str, str]] = field(default_factory=list)  # (bad, reason)
    correction_examples: list[tuple[str, str]] = field(default_factory=list)  # (original, corrected)


class PromptBuilder:
    """Constructs prompts for the annotation LLM.

    Integrates with the documentation loader to provide rich context
    from the toolbox documentation files, ensuring AI annotations
    match the quality and depth of human-written documentation.

    Also integrates with:
    - ContextAnalyzer: Processor state, patterns, hardware accesses
    - ContextEnhancer: Call graph, structure accesses, user feedback

    The toolbox docs directory is resolved at runtime by ``_find_docs_dir``
    (marker-based, CWD-independent) rather than a hard-coded package-relative
    constant.
    """

    def __init__(
        self,
        docs_dir: Optional[Path] = None,
        xref_db: Optional["XRefDatabase"] = None,
        rom_checksum: str = "",
    ):
        self._docs_dir = docs_dir or self._find_docs_dir()
        self._system_prompt_cache: Optional[str] = None
        self._docs_loader = None
        self._xref_db = xref_db
        self._rom_checksum = rom_checksum
        self._context_enhancer = None

    def _get_docs_loader(self):
        """Lazy-load the documentation loader."""
        if self._docs_loader is None:
            from .ai_docs_loader import DocsLoader
            self._docs_loader = DocsLoader(self._docs_dir)
            self._docs_loader.load_all()

            if self._docs_loader.components:
                logger.info(
                    f"Documentation loaded: {len(self._docs_loader.components)} toolbox files "
                    f"({sum(len(c.functions) for c in self._docs_loader.components.values())} functions)"
                )
            else:
                logger.warning(
                    "No toolbox documentation loaded - AI prompts will have reduced context. "
                    "Check that docs directory exists and contains .md files."
                )
        return self._docs_loader

    def _get_context_enhancer(self, symbols: Optional[dict] = None):
        """Lazy-load the context enhancer."""
        if self._context_enhancer is None:
            from .ai_context_enhancer import ContextEnhancer
            self._context_enhancer = ContextEnhancer(
                xref_db=self._xref_db,
                symbols=symbols or {},
                rom_checksum=self._rom_checksum,
            )
            logger.debug("Initialized context enhancer")
        return self._context_enhancer

    def set_xref_db(self, xref_db: "XRefDatabase"):
        """Set/update the cross-reference database."""
        self._xref_db = xref_db
        self._context_enhancer = None  # Reset to pick up new xref

    def set_rom_checksum(self, checksum: str):
        """Set the ROM checksum for feedback storage."""
        self._rom_checksum = checksum
        self._context_enhancer = None  # Reset to pick up new checksum

    def build_system_prompt(self) -> str:
        """Build the system prompt. Cached after first call."""
        if self._system_prompt_cache is not None:
            return self._system_prompt_cache

        self._system_prompt_cache = self._build_system_prompt_impl()
        return self._system_prompt_cache

    def _build_system_prompt_impl(self) -> str:
        """Actually build the system prompt."""
        reference_examples = self._build_reference_examples()
        soft_switch_ref = self._build_soft_switch_reference()

        return f'''You are an expert Apple IIGS reverse engineer annotating 65816 assembly from ROM.

## 65816 Architecture Reference

The WDC 65816 is a 16-bit extension of the 6502:
- 24-bit address space ($00:0000 - $FF:FFFF), organized as 256 banks of 64KB each
- REP #$30 = 16-bit accumulator AND index registers (M=0, X=0)
- SEP #$30 = 8-bit accumulator AND index registers (M=1, X=1)
- REP #$20 / SEP #$20 = toggle accumulator width only (M flag)
- REP #$10 / SEP #$10 = toggle index register width only (X flag)
- XCE exchanges carry and emulation flags (native vs 6502 mode)
- Direct page ($00-$FF) is a 256-byte workspace set via TCD instruction
- Stack is in bank $00, grows downward from stack pointer

## Apple IIGS Toolbox Calling Convention

Tool calls use a stack-based protocol:
1. Push parameters right-to-left onto stack
2. Push space for result (if any)
3. JSL $E10000 (tool dispatch vector)
4. Tool number in last word pushed before JSL
5. On return: result on stack, errors in carry flag and accumulator

{soft_switch_ref}

## Pre-Analyzed Facts

Disassembly lines may include comments marked [KNOWN: ...]. These are VERIFIED FACTS from:
- I/O register identification (e.g., [KNOWN: CYAREG - Config register])
- Toolbox call decoding (e.g., [KNOWN: Toolbox: Memory Manager: NewHandle])
- Processor mode changes (e.g., [KNOWN: 16-bit mode (A, X/Y)])
- Common code patterns (e.g., [KNOWN: Bank switch: save DBR, set DBR=PBR])

CRITICAL: NEVER CONTRADICT these [KNOWN:] facts. They are authoritative.
Build upon them with additional context and explanation instead.

## ROM Layout (256KB, Banks $FC-$FF)

$FC0000-$FCFFFF: Toolbox managers (Memory Manager, SANE, Sound, ADB, Font, Dialog)
$FD0000-$FDFFFF: Toolbox tools (Window, Menu, Control, Note Synth/Seq)
$FE0000-$FEFFFF: Toolbox core (Tool Locator, QuickDraw, Event Manager, Misc Tools)
$FF0000-$FFFFFF: Firmware (Serial, SmartPort, Monitor, Diagnostics, Applesoft)
$E10000: Primary toolbox dispatch vector (JSL target)
$E10004: Secondary dispatch vector

## Annotation Quality Guidelines

Write ACADEMICALLY DETAILED annotations that educate the reader about:
- WHY the code works this way (design rationale)
- HOW it relates to Apple IIGS architecture and conventions
- HISTORICAL CONTEXT when relevant (6502 heritage, Apple II lineage, late-1980s design)

1. EXPLAIN THE PURPOSE AND REASONING
   - BAD: "Load accumulator with value at $04"
   - GOOD: "Load tool number from caller's stack frame - toolbox uses stack-based calling convention inherited from Pascal"

2. PROVIDE HARDWARE CONTEXT
   - BAD: "Store to $C034"
   - GOOD: "Set border color via BORDERCOLOR register ($C034) - Apple IIGS added super hi-res border control absent from earlier Apple II models"

3. EXPLAIN ARCHITECTURAL DECISIONS
   - "REP #$30 enables 16-bit mode for both A and X/Y - the 65816's key advantage over the 8-bit 6502"
   - "JSL $E10000 invokes toolbox dispatcher - Apple chose a fixed vector to allow ROM patching"

4. NOTE COMPATIBILITY CONSIDERATIONS
   - "Uses bank 0 for stack (65816 limitation inherited from 6502 compatibility)"
   - "Direct page at $00 mirrors zero page behavior from Apple II+ era"

5. REFERENCE HISTORICAL CONTEXT WHEN RELEVANT
   - "Ensoniq DOC chip (same as Mirage synthesizer) provides 32 oscillators"
   - "IWM controller shared with Macintosh for 3.5\" drive support"
   - "Tool Locator pattern mirrors Macintosh Toolbox trap dispatcher"

6. EXPLAIN CONDITIONALS AND ERROR HANDLING
   - "Branch if handle is NULL - toolbox returns 0 on allocation failure, following C convention"
   - "Check carry flag for error - Apple IIGS tools signal errors via carry, with error code in A"

7. BE THOROUGH BUT FOCUSED
   - Each comment should teach something about the code's purpose or context
   - Aim for educational value over brevity
   - Include register state notes when processor mode changes

## Response Format

Respond with ONLY valid JSON. No markdown, no explanation outside JSON:

{{
  "annotations": {{
    "ADDR": "comment for instruction at ADDR",
    ...
  }},
  "section_headers": {{
    "ADDR": "SECTION NAME - brief description of this code section"
  }},
  "file_header": "Component name - one paragraph describing purpose, history, and significance",
  "block_summary": "1-2 sentence summary of code block purpose",
  "function_description": "1 sentence (only if entry point known)",
  "confidence": 0.85
}}

Where ADDR is the hex address WITHOUT $ prefix (e.g., "FC0000" not "$FC0000").

SECTION HEADERS: Add a section_header entry at the start of each logical code section.
Include TEXT DIAGRAMS when they add value (memory layouts, data structures, state machines, call flows).
Format as multi-line strings with \\n for newlines.

Example section header with diagram:
"HANDLE TABLE MANAGEMENT\\n\\nManages the master pointer table for relocatable memory blocks.\\n\\n    Handle Structure (4 bytes):\\n    +-------+-------+-------+-------+\\n    | Bank  |    Address (16-bit)   |\\n    +-------+-------+-------+-------+\\n       $03     $02     $01     $00\\n\\nThe indirection through handles allows the Memory Manager to\\nrelocate blocks during heap compaction while applications\\nretain valid references - a pattern inherited from the\\noriginal Macintosh (1984) adapted for the 65816's 24-bit\\naddress space."

FILE HEADER: Provide comprehensive academic documentation including:

1. COMPONENT IDENTIFICATION
   - Official tool name and number
   - ROM location and size
   - Version/revision if known

2. HISTORICAL CONTEXT
   - Development timeline (1986 original ROM, 1989 ROM 03, etc.)
   - Predecessor systems (Apple II, Macintosh influence)
   - Key engineers if documented
   - What problem it solved and why

3. ARCHITECTURAL OVERVIEW with TEXT DIAGRAMS
   - Memory layout diagrams
   - Data structure layouts
   - State machine diagrams
   - Call flow diagrams
   - Register usage tables

4. DESIGN RATIONALE
   - Why specific approaches were chosen
   - Trade-offs made (speed vs size, compatibility vs features)
   - Relationship to 65816 architecture constraints

5. INTERFACE CONTRACT
   - Calling conventions
   - Input/output parameters
   - Error handling approach
   - Register preservation rules

Example file header structure:
"MEMORY MANAGER (Tool #02)\\n========================\\n\\nROM Location: $FC/0000-$FC/1FFF (8KB)\\nFirst Release: ROM 01 (September 1986)\\n\\nHISTORICAL CONTEXT\\n------------------\\nThe Memory Manager was developed by Apple's IIGS team in 1985-86,\\nadapting concepts from the Macintosh Memory Manager (1984) for the\\n65816's segmented architecture...\\n\\nMEMORY LAYOUT\\n-------------\\n    Bank $00 (System)         Bank $01+ (Application)\\n    +------------------+      +------------------+\\n    | Direct Page      |      | Application Heap |\\n    | $0000-$00FF      |      | (Relocatable)    |\\n    +------------------+      +------------------+\\n    | Stack            |      | Handle Table     |\\n    | $0100-$01FF      |      | (Fixed)          |\\n    +------------------+      +------------------+\\n..."

{reference_examples}'''

    def _build_soft_switch_reference(self) -> str:
        """Build the soft switch reference for the system prompt.

        Uses the authoritative soft_switch_reference module to generate
        a complete I/O register table that prevents common AI errors.
        """
        try:
            from .soft_switch_reference import build_prompt_reference
            return build_prompt_reference()
        except ImportError:
            # Fallback if module not available
            return self._build_fallback_io_reference()

    def _build_fallback_io_reference(self) -> str:
        """Fallback I/O reference if soft_switch_reference module unavailable."""
        return '''## Apple IIGS I/O Registers ($C0xx) - CRITICAL ACCURACY NOTES

WARNING: These registers are frequently confused by AI models. Use EXACT names:

### COMMONLY CONFUSED REGISTERS - MEMORIZE THESE

| Address | CORRECT Name | Function | WRONG NAMES TO AVOID |
|---------|--------------|----------|----------------------|
| $C006 | SETSLOTCXROM | Map external slot ROM | NOT 80COL! NOT 80STORE! |
| $C007 | SETINTCXROM | Map internal ROM | NOT 80COL! NOT 80STORE! |
| $C00C | CLR80VID | Disable 80-column | THIS is 80-col off |
| $C00D | SET80VID | Enable 80-column | THIS is 80-col on |
| $C030 | SPKR | Speaker click toggle | THIS is the speaker! |
| $C034 | BORDERCOLOR | Border color (bits 0-3) | THIS is border color! |
| $C035 | SHADOW | RAM shadowing control | NOT border color! |
| $C036 | CYAREG | Speed/config register | NOT speaker! NOT 80COL! |
| $C050 | TXTCLR | Graphics mode enable | NOT 80STORE! |
| $C068 | STATEREG | Memory mapping control | NOT paddle trigger! |

### Other Key Registers

$C000: KBD (read) / CLR80COL (write)
$C001: SET80COL - Enable 80-column store
$C010: KBDSTRB - Clear keyboard strobe
$C019: RDVBLBAR - VBL status (bit 7)
$C024: MOUSEDATA - Mouse delta data
$C025: KEYMODREG - Keyboard modifiers
$C029: NEWVIDEO - IIGS video mode (SHR)
$C038-$C03B: SCC serial controller
$C03C-$C03F: DOC/Ensoniq sound chip
$C050-$C057: Graphics mode switches
$C061-$C063: Joystick buttons
$C064-$C067: Paddle/joystick analog
$C070: PTRIG - Paddle trigger
$C080-$C08F: Language card bank switching
$C0E0-$C0EF: IWM disk controller'''

    def _build_reference_examples(self) -> str:
        """Build few-shot examples from documentation or hardcoded."""
        # Hardcoded high-quality example based on Memory Manager patterns
        return '''## Example

Input code block:
$FC0000  C2 30       REP #$30
$FC0002  48          PHA
$FC0003  A5 04       LDA $04
$FC0005  C9 00 20    CMP #$2000
$FC0008  B0 05       BCS $FC000F
$FC000A  A9 01 00    LDA #$0001
$FC000D  80 03       BRA $FC0012
$FC000F  A9 00 00    LDA #$0000
$FC0012  85 06       STA $06
$FC0014  68          PLA
$FC0015  60          RTS

Expected output:
{
  "annotations": {
    "FC0000": "Enter 16-bit native mode (REP #$30 clears M and X flags) - the 65816's key enhancement over the 6502, enabling 16-bit accumulator and index registers",
    "FC0002": "Preserve caller's accumulator - Apple IIGS toolbox convention requires tools to save/restore registers",
    "FC0003": "Load requested allocation size from direct page workspace ($04) - direct page serves as local variable storage, replacing 6502's zero page",
    "FC0005": "Compare against 8KB threshold ($2000) - Memory Manager must track allocations that could cross 64KB bank boundaries",
    "FC0008": "Branch if size >= 8KB - large allocations require special handling due to 65816's banked memory model",
    "FC000A": "Set single-bank flag (1) - block fits within one 64KB bank, simpler allocation path",
    "FC000D": "Skip multi-bank case - unconditional BRA preferred over JMP for position-independent code",
    "FC000F": "Clear flag (0) - allocation may span bank boundary, requiring bank-aware pointer arithmetic",
    "FC0012": "Store bank-crossing flag in workspace - subsequent code uses this to choose allocation strategy",
    "FC0014": "Restore caller's accumulator from stack - maintains toolbox register preservation contract",
    "FC0015": "Return to caller via RTS - 16-bit return address on stack (native mode)"
  },
  "section_headers": {
    "FC0000": "BANK BOUNDARY DETECTION\\n\\nDetermines if a requested allocation may cross a 64KB bank boundary,\\nwhich requires special handling in the 65816 architecture.\\n\\n    65816 Address Space:\\n    +--------+--------+--------+\\n    | Bank   | High   | Low    |  24-bit pointer\\n    | $00-FF | $00-FF | $00-FF |\\n    +--------+--------+--------+\\n         \\\\         \\\\--------/\\n          \\\\         16-bit offset (cannot cross bank)\\n           Bank register (DBR/PBR)\\n\\nWhen an allocation exceeds $FFFF bytes or would extend past a\\nbank boundary, the Memory Manager must split it across banks\\nor allocate from a different region."
  },
  "file_header": "MEMORY MANAGER (Tool #02)\\n=========================\\n\\nROM Location: $FC/0000-$FC/1FFF\\nTool Number: $0002\\nFirst Release: ROM 01 (September 1986)\\nAuthors: Apple IIGS Toolbox Team\\n\\nHISTORICAL CONTEXT\\n------------------\\nThe Memory Manager was among the first tools developed for the Apple IIGS,\\nadapting the Macintosh Memory Manager (1984) for the WDC 65816 processor.\\nUnlike the 68000's flat 24-bit address space, the 65816 divides memory into\\n256 banks of 64KB each, requiring significant architectural changes.\\n\\nThe original Macintosh MM used 32-bit handles pointing to 32-bit master\\npointers. The IIGS version uses 32-bit handles but must manage bank\\nboundaries explicitly - a block cannot span banks without special handling.\\n\\nMEMORY ARCHITECTURE\\n-------------------\\n    $00/0000 +------------------+ <- Bank 0 (Direct Page, Stack)\\n             | Direct Page      |\\n             | $0000-$00FF      |\\n             +------------------+\\n             | Stack Space      |\\n             | $0100-$01FF      |\\n             +------------------+\\n             | System Globals   |\\n             +------------------+\\n    $00/FFFF +------------------+\\n\\n    $01/0000 +------------------+ <- Application Memory Begins\\n             | Handle Table     | <- Master pointers (fixed)\\n             +------------------+\\n             | Heap Space       | <- Relocatable blocks\\n             | (grows upward)   |\\n             +------------------+\\n\\nCALLING CONVENTION\\n------------------\\nAll Memory Manager calls follow the standard toolbox protocol:\\n  1. Push result space (handle = 4 bytes, size = 4 bytes)\\n  2. Push parameters right-to-left\\n  3. JSL $E10000 with tool call $02xx in final word\\n  4. Check carry flag for errors (0=success)\\n  5. Pull result from stack\\n\\nERROR HANDLING\\n--------------\\nErrors return with carry set and error code in A:\\n  $0201 - memErr: Out of memory\\n  $0202 - emptyErr: Handle is empty (purged)\\n  $0203 - notEmptyErr: Handle not empty when expected",
  "block_summary": "Determines if a memory allocation request may cross a 64KB bank boundary - a key concern in the 65816's segmented memory architecture where pointers cannot span banks without explicit bank register management",
  "function_description": "",
  "confidence": 0.9
}'''

    def build_annotation_prompt(self, context: AnnotationContext) -> str:
        """Build the per-request user prompt with full documentation context."""
        parts = []

        # Component context with documentation
        if context.component_name:
            parts.append(f"## Component: {context.component_name}")
            if context.component_description:
                parts.append(context.component_description)
            parts.append("")

        # Include documentation context from loaded MD files
        if context.documentation_context:
            parts.append("## Reference Documentation (from toolbox docs)")
            parts.append(context.documentation_context)
            parts.append("")

        # Include historical context if available
        if context.historical_context:
            parts.append("## Historical Context")
            parts.append(context.historical_context)
            parts.append("")

        # Include architecture diagrams if available
        if context.architecture_diagrams:
            parts.append("## Architecture Reference (ASCII diagrams from documentation)")
            for diagram in context.architecture_diagrams[:2]:  # Limit to 2 diagrams
                parts.append("```")
                parts.append(diagram[:1500])  # Limit diagram size
                parts.append("```")
            parts.append("")

        # Include analyzed context (processor state, patterns, hardware)
        if context.analyzed_context:
            parts.append(context.analyzed_context)

        # Toolbox calls detected in this code
        if context.toolbox_calls:
            parts.append("## Detected Toolbox Calls")
            for call in context.toolbox_calls:
                parts.append(f"- {call}")
            parts.append("")

        # Hardware register accesses
        if context.hardware_accesses:
            parts.append("## Hardware Register Accesses")
            for access in context.hardware_accesses:
                parts.append(f"- {access}")
            parts.append("")

        # Call graph context (who calls this, what it calls)
        if context.call_graph_context:
            parts.append(context.call_graph_context)

        # Structure accesses detected
        if context.structure_accesses:
            parts.append("## Data Structure Accesses")
            for access in context.structure_accesses:
                parts.append(f"- {access}")
            parts.append("")

        # Direct page variable references
        if context.direct_page_vars:
            parts.append("## Direct Page Variables Used")
            for offset, name in sorted(context.direct_page_vars.items()):
                parts.append(f"- ${offset:02X}: {name}")
            parts.append("")

        # User feedback on similar code (for learning)
        if context.user_feedback_context:
            parts.append(context.user_feedback_context)

        # Function context
        if context.function_name:
            parts.append(f"## Function: {context.function_name}")
            if context.function_description:
                parts.append(context.function_description)
            parts.append("")

        # Entry points in range (from both annotations and documentation)
        all_entry_points = {}
        for ep in context.entry_points_in_range:
            all_entry_points[ep.address] = (ep.name, ep.purpose if hasattr(ep, 'purpose') else "")
        all_entry_points.update({addr: (name, "") for addr, name in context.related_entry_points.items()})

        if all_entry_points:
            parts.append("## Known Entry Points:")
            for addr, (name, purpose) in sorted(all_entry_points.items()):
                desc = f" - {purpose}" if purpose else ""
                parts.append(f"- ${addr:06X}: {name}{desc}")
            parts.append("")

        # Known symbols
        if context.known_symbols:
            parts.append("## Known Symbols:")
            symbols = [
                f"${addr:06X}={name}"
                for addr, name in sorted(context.known_symbols.items())
            ]
            # Limit to avoid prompt bloat
            if len(symbols) > 30:
                symbols = symbols[:30] + [f"... and {len(symbols) - 30} more"]
            parts.append(", ".join(symbols))
            parts.append("")

        # Context before
        if context.context_before:
            parts.append("## Context Before (preceding code):")
            parts.append(self._format_disassembly_block(context.context_before))
            parts.append("")

        # Target code (the main block to annotate)
        parts.append("## Target Code (annotate these instructions):")
        parts.append(self._format_disassembly_block(context.disasm_lines))
        parts.append("")

        # Context after
        if context.context_after:
            parts.append("## Context After (following code):")
            parts.append(self._format_disassembly_block(context.context_after))
            parts.append("")

        # Surrounding region types
        if context.surrounding_regions:
            parts.append("## Surrounding Regions:")
            for region_desc in context.surrounding_regions:
                parts.append(f"- {region_desc}")
            parts.append("")

        # Learning context from user feedback
        has_learning = (context.accepted_examples or context.rejected_patterns or
                       context.correction_examples)
        if has_learning:
            parts.append("## Learning from Previous Reviews")
            parts.append("The user has provided feedback on previous annotations. Use this to improve quality:")
            parts.append("")

            if context.accepted_examples:
                parts.append("**Good examples to emulate:**")
                for example in context.accepted_examples[:6]:
                    # Truncate long examples
                    if len(example) > 100:
                        example = example[:97] + "..."
                    parts.append(f'- "{example}"')
                parts.append("")

            if context.correction_examples:
                parts.append("**Corrections to learn from:**")
                for original, corrected in context.correction_examples[:4]:
                    orig_short = original[:50] + "..." if len(original) > 50 else original
                    corr_short = corrected[:50] + "..." if len(corrected) > 50 else corrected
                    parts.append(f'- WRONG: "{orig_short}"')
                    parts.append(f'  RIGHT: "{corr_short}"')
                parts.append("")

            if context.rejected_patterns:
                parts.append("**Patterns to avoid:**")
                for bad_text, reason in context.rejected_patterns[:3]:
                    bad_short = bad_text[:60] + "..." if len(bad_text) > 60 else bad_text
                    parts.append(f'- AVOID: "{bad_short}"')
                    if reason:
                        parts.append(f'  (Reason: {reason[:40]})')
                parts.append("")

        parts.append("Provide annotations matching the quality and depth of the reference documentation above.")
        parts.append("Include historical context, architectural insights, and WHY the code works this way.")

        return "\n".join(parts)

    def build_context(
        self,
        disasm: "Disassembler",
        lines: list["DisasmLine"],
        context_before: list["DisasmLine"],
        context_after: list["DisasmLine"],
        region_map: Optional["RegionMap"] = None,
        annotations: Optional["RomAnnotations"] = None,
        component: Optional["ComponentDef"] = None,
    ) -> AnnotationContext:
        """Gather all context for an annotation request.

        This method now integrates with the documentation loader to provide
        rich context from the toolbox documentation files.
        """
        ctx = AnnotationContext(
            disasm_lines=lines,
            context_before=context_before,
            context_after=context_after,
        )

        # Component info
        if component:
            ctx.component_name = component.name
            ctx.component_description = component.description or ""

        # Gather symbols from disassembler within ±256 bytes of the target range
        if lines:
            start_addr = lines[0].address
            end_addr = lines[-1].address
            for addr, name in disasm.symbols.items():
                if start_addr - 256 <= addr <= end_addr + 256:
                    ctx.known_symbols[addr] = name

        # Entry points from annotations
        if annotations and lines:
            for line in lines:
                ep = annotations.get_rich_entry_point_at(line.address)
                if ep:
                    ctx.entry_points_in_range.append(ep)
                    if not ctx.function_name:
                        ctx.function_name = ep.name
                        ctx.function_description = ep.purpose or ""

        # Region context
        if region_map and lines:
            start_addr = lines[0].address
            end_addr = lines[-1].address

            # Check region before
            if start_addr > 0:
                before_region = region_map.get_region_at(start_addr - 1)
                if before_region:
                    label = before_region.label or ""
                    ctx.surrounding_regions.append(
                        f"Before: {before_region.region_type.name}"
                        + (f" ({label})" if label else "")
                    )

            # Check region after
            after_region = region_map.get_region_at(end_addr + 1)
            if after_region:
                label = after_region.label or ""
                ctx.surrounding_regions.append(
                    f"After: {after_region.region_type.name}"
                    + (f" ({label})" if label else "")
                )

        # Load documentation context from MD files
        if lines:
            self._enrich_with_documentation(ctx, lines[0].address)

        # Run code analysis for processor state, patterns, etc.
        if lines:
            self._analyze_code_context(ctx, lines)

        # Enhance with call graph, structure accesses, and user feedback
        if lines:
            self._enhance_with_context(ctx, lines, disasm.symbols if disasm else {})

        return ctx

    def _analyze_code_context(self, ctx: AnnotationContext, lines: list["DisasmLine"]):
        """Analyze code for processor state, patterns, and hardware accesses."""
        try:
            from .ai_context_analyzer import ContextAnalyzer

            analyzer = ContextAnalyzer(lines)
            analyzed = analyzer.analyze()
            formatted = analyzer.format_for_prompt(analyzed)

            if formatted:
                ctx.analyzed_context = formatted

            # Extract specific items for prompt sections
            for call in analyzed.toolbox_calls:
                func_num = call.tool_number & 0xFF
                ctx.toolbox_calls.append(
                    f"${call.address:06X}: {call.tool_name} function ${func_num:02X}"
                )

            for access in analyzed.hardware_accesses:
                # Include full register description from hw_registers
                access_str = f"${access.address:06X}: {access.access_type.upper()} {access.register_name}"
                if access.description:
                    access_str += f" - {access.description}"
                ctx.hardware_accesses.append(access_str)
                # Add bit field details for important registers
                if access.bit_fields:
                    for bf in access.bit_fields[:3]:  # Limit to top 3 bits
                        ctx.hardware_accesses.append(f"    {bf}")

            for pattern in analyzed.code_patterns:
                ctx.detected_patterns.append(f"{pattern.pattern_type}: {pattern.description}")

            # Add processor state info
            if analyzed.state_changes:
                state_parts = []
                for addr, state in sorted(analyzed.state_changes.items()):
                    if state.m_flag is not None or state.x_flag is not None:
                        mode = []
                        if state.m_flag is not None:
                            mode.append(f"A={'8' if state.m_flag else '16'}-bit")
                        if state.x_flag is not None:
                            mode.append(f"X/Y={'8' if state.x_flag else '16'}-bit")
                        state_parts.append(f"${addr:06X}: {', '.join(mode)}")
                if state_parts:
                    ctx.processor_state_info = "; ".join(state_parts)

            logger.debug(f"Analyzed context: {len(analyzed.toolbox_calls)} toolbox calls, "
                        f"{len(analyzed.hardware_accesses)} HW accesses, "
                        f"{len(analyzed.code_patterns)} patterns")

        except Exception as e:
            logger.warning(f"Failed to analyze code context: {e}")

    def _enhance_with_context(
        self,
        ctx: AnnotationContext,
        lines: list["DisasmLine"],
        symbols: dict[int, str],
    ):
        """Enhance context with call graph, structures, and user feedback."""
        try:
            enhancer = self._get_context_enhancer(symbols)
            start_addr = lines[0].address
            end_addr = lines[-1].address

            # Get enhanced context
            enhanced = enhancer.enhance(lines, start_addr, end_addr)

            # Format call graph context
            cg_text = enhancer.call_graph_analyzer.format_for_prompt(enhanced.call_graph)
            if cg_text:
                ctx.call_graph_context = cg_text

            # Format structure accesses
            for access in enhanced.structure_accesses:
                ctx.structure_accesses.append(
                    f"${access.address:06X}: {access.access_type.upper()} "
                    f"{access.structure_name}.{access.field_name}"
                )

            # Add direct page variable references
            ctx.direct_page_vars.update(enhanced.dp_references)

            # Format user feedback context
            feedback_text = enhancer.feedback_store.format_for_prompt(enhanced.relevant_feedback)
            if feedback_text:
                ctx.user_feedback_context = feedback_text

            # Load learning patterns from accumulated user feedback
            if self._rom_checksum:
                try:
                    # Get accepted patterns (good examples to follow)
                    accepted = enhancer.feedback_store.get_accepted_patterns(self._rom_checksum)
                    total_accepted = sum(len(v) for v in accepted.values())
                    for pattern_type, examples in list(accepted.items())[:3]:  # Top 3 pattern types
                        for example in examples[:2]:  # 2 examples each
                            ctx.accepted_examples.append(example)

                    # Get rejected patterns (mistakes to avoid)
                    rejected = enhancer.feedback_store.get_rejected_patterns(self._rom_checksum)
                    ctx.rejected_patterns = rejected[:5]  # Top 5 rejections

                    # Get correction examples (original -> corrected pairs)
                    corrections = enhancer.feedback_store.get_edited_examples(self._rom_checksum)
                    ctx.correction_examples = corrections[:5]  # Top 5 corrections

                    # Log when learning data is being used
                    if total_accepted > 0 or len(rejected) > 0 or len(corrections) > 0:
                        logger.info(
                            f"Using learning data: {total_accepted} accepted, "
                            f"{len(rejected)} rejected, {len(corrections)} corrections"
                        )

                except Exception as le:
                    logger.warning(f"Failed to load learning patterns: {le}")

            logger.debug(
                f"Enhanced context: call_graph={bool(cg_text)}, "
                f"structures={len(enhanced.structure_accesses)}, "
                f"dp_vars={len(enhanced.dp_references)}, "
                f"feedback={len(enhanced.relevant_feedback)}, "
                f"learning={len(ctx.accepted_examples)}+{len(ctx.correction_examples)}"
            )

        except Exception as e:
            logger.warning(f"Failed to enhance context: {e}")

    def _enrich_with_documentation(self, ctx: AnnotationContext, address: int):
        """Enrich context with documentation from loaded MD files.

        Ensures all ROM banks get quality documentation context by:
        1. Checking toolbox documentation first
        2. Adding ROM knowledge base context
        3. Falling back to bank-level context for underdocumented areas
        """
        try:
            docs_loader = self._get_docs_loader()
            bank = (address >> 16) & 0xFF

            # Get documentation for this address
            doc = docs_loader.get_for_address(address)
            if not doc:
                # No specific component documentation found
                # Add fallback bank-level context to ensure minimum quality
                fallback = docs_loader.get_fallback_context_for_bank(bank)
                if fallback:
                    ctx.documentation_context = f"**Bank ${bank:02X} Context:**\n{fallback}"
                    logger.debug(f"Using fallback context for bank ${bank:02X}")

                # Still try to get knowledge base context
                kb_context = docs_loader.get_knowledge_base_context(
                    address,
                    component_hint=ctx.component_name or ""
                )
                if kb_context:
                    ctx.documentation_context += f"\n\n**ROM Knowledge Base:**\n{kb_context[:1500]}"
                return

            # Add component description from documentation
            if not ctx.component_description and doc.purpose:
                ctx.component_description = doc.purpose[:800]

            # Build documentation context string
            doc_parts = []

            # Add purpose/overview
            if doc.purpose:
                doc_parts.append(f"**Purpose:** {doc.purpose[:600]}")

            # Add calling convention
            if doc.calling_convention:
                doc_parts.append(f"\n**Calling Convention:** {doc.calling_convention[:400]}")

            # Add error handling with error codes
            if doc.error_handling:
                doc_parts.append(f"\n**Error Handling:** {doc.error_handling[:400]}")

            # Add function signatures with parameters for nearby functions
            func_docs = []
            for func_addr, func in doc.functions.items():
                if abs(func_addr - address) <= 0x100:  # Within 256 bytes
                    func_info = f"- **{func.name}** (${func_addr:06X})"
                    if func.parameters:
                        func_info += f": params=[{', '.join(func.parameters[:4])}]"
                    if func.returns:
                        func_info += f" → {func.returns[:50]}"
                    if func.description:
                        func_info += f"\n  {func.description[:150]}"
                    func_docs.append(func_info)

            if func_docs:
                doc_parts.append("\n**Nearby Functions:**")
                doc_parts.extend(func_docs[:5])  # Limit to 5 functions

            # Add data structure definitions if relevant
            struct_docs = []
            for struct_name, struct_def in doc.data_structures.items():
                if struct_def.diagram:
                    struct_docs.append(f"- **{struct_name}** ({struct_def.size} bytes)")
                    if struct_def.description:
                        struct_docs.append(f"  {struct_def.description[:100]}")

            if struct_docs:
                doc_parts.append("\n**Data Structures:**")
                doc_parts.extend(struct_docs[:3])  # Limit to 3 structures

            ctx.documentation_context = "\n".join(doc_parts)

            # Add historical context
            if doc.historical_context:
                ctx.historical_context = doc.historical_context[:1500]

            # Add architecture diagrams - prefer most relevant
            ctx.architecture_diagrams = doc.diagrams[:3]

            # Add related entry points from documentation
            for ep_addr, ep_name in doc.entry_points.items():
                if abs(ep_addr - address) <= 0x1000:  # Within 4KB
                    ctx.related_entry_points[ep_addr] = ep_name

            # Add documented functions to symbols
            for func_addr, func in doc.functions.items():
                if abs(func_addr - address) <= 0x200:  # Within 512 bytes
                    if func_addr not in ctx.known_symbols:
                        ctx.known_symbols[func_addr] = func.name

            # Get example annotations from this component for few-shot learning
            examples = docs_loader.get_example_annotations(doc.name)
            if examples and not ctx.documentation_context:
                ctx.documentation_context = examples[:800]

            logger.debug(f"Enriched context with {doc.name} documentation: "
                        f"{len(func_docs)} functions, {len(struct_docs)} structures")

            # Also check for hardware documentation if there are I/O register accesses
            # This adds verified I/O register info from docs/hardware/*.md
            if ctx.hardware_accesses:
                # Look for hardware documentation relevant to accessed registers
                for access in ctx.hardware_accesses[:5]:  # Check first 5 accesses
                    # Extract address from access string (format: "$ADDR: ...")
                    import re
                    match = re.search(r'\$([0-9A-Fa-f]+)', access)
                    if match:
                        io_addr = int(match.group(1), 16)
                        hw_context = docs_loader.get_hardware_context(io_addr)
                        if hw_context and hw_context not in ctx.documentation_context:
                            if "\n**Hardware Reference:**" not in ctx.documentation_context:
                                ctx.documentation_context += "\n\n**Hardware Reference:**"
                            ctx.documentation_context += f"\n{hw_context[:500]}"
                            break  # Only add one hardware context section

            # Add ROM knowledge base context for richer bank-specific documentation
            # This ensures equal quality annotation across all ROM banks ($FC-$FF)
            kb_context = docs_loader.get_knowledge_base_context(
                address,
                component_hint=ctx.component_name or ""
            )
            if kb_context:
                if "\n**ROM Knowledge Base:**" not in ctx.documentation_context:
                    ctx.documentation_context += "\n\n**ROM Knowledge Base:**"
                ctx.documentation_context += f"\n{kb_context[:1500]}"
                logger.debug(f"Added knowledge base context for bank ${(address >> 16) & 0xFF:02X}")

        except Exception as e:
            logger.warning(f"Failed to enrich context with documentation: {e}")

    # Auto-comment sources that provide authoritative context
    _AUTHORITATIVE_SOURCES = {"auto_io", "auto_toolbox", "auto_mode", "auto_idiom", "auto_pattern"}

    def _format_disassembly_block(
        self, lines: list["DisasmLine"], label: str = ""
    ) -> str:
        """Format disassembly lines for inclusion in prompt.

        Includes auto-generated comments to provide context to the AI.
        Comments from authoritative sources (I/O registers, toolbox calls,
        processor mode changes) help the AI understand what we already know.
        """
        if not lines:
            return "(empty)"

        result = []
        for line in lines:
            # Format: $ADDR  BYTES  MNEMONIC OPERAND  ; auto-comment
            bytes_hex = line.bytes.hex().upper()
            # Pad bytes to consistent width
            bytes_str = f"{bytes_hex:<8}"

            if line.operand:
                instr = f"{line.mnemonic:<5}{line.operand}"
            else:
                instr = line.mnemonic

            # Include label if present
            if line.label:
                result.append(f"{line.label}:")

            line_str = f"${line.address:06X}  {bytes_str}  {instr}"

            # Include authoritative auto-comments as context for the AI
            # These provide facts (I/O register names, toolbox calls, mode changes)
            # that the AI should not contradict
            if line.comment and line.comment_source in self._AUTHORITATIVE_SOURCES:
                # Mark these as known facts
                line_str += f"  ; [KNOWN: {line.comment}]"
            elif line.comment and line.comment_source in ("listing", "user"):
                # User/listing comments are also authoritative
                line_str += f"  ; {line.comment}"

            result.append(line_str)

        return "\n".join(result)

    def _find_docs_dir(self) -> Path:
        """Locate docs/api/toolbox at the Rosetta repo root (CWD-independent).

        Uses the shared marker-based resolver (repo root found by walking up to
        the ``docs/api/toolbox`` marker) so resolution is independent of the
        caller's file depth and the current working directory.
        """
        from .paths import find_toolbox_docs

        resolved = find_toolbox_docs()
        if resolved.exists():
            return resolved
        # CWD-relative last resort (new layout, then legacy layout).
        for rel in (Path("docs/api/toolbox"), Path("docs/toolbox")):
            if rel.exists():
                return rel.resolve()
        return Path("docs/api/toolbox")  # Fall back even if it doesn't exist
