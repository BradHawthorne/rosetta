"""Semantic Validator for AI-generated annotations.

Validates that annotations are:
- Semantically consistent with the instruction
- Following quality guidelines (explaining WHY not just WHAT)
- Mentioning relevant context (processor modes, hardware registers)
- Not contradictory or obviously wrong
- Using correct I/O register names (via soft_switch_reference)
"""

import re
import logging
from dataclasses import dataclass, field
from typing import List, Dict, Optional, Tuple, TYPE_CHECKING

if TYPE_CHECKING:
    from .disasm import DisasmLine
    from .ai_context_analyzer import AnalyzedContext

logger = logging.getLogger(__name__)


@dataclass
class ValidationIssue:
    """A single validation issue found in an annotation."""
    address: int
    issue_type: str  # "missing_context", "what_not_why", "inconsistent", "too_short"
    severity: str  # "error", "warning", "info"
    message: str
    suggestion: str = ""


@dataclass
class ValidationResult:
    """Result of validating a set of annotations."""
    issues: List[ValidationIssue] = field(default_factory=list)
    quality_score: float = 1.0  # 0.0-1.0, higher is better
    passed: bool = True

    def add_issue(self, issue: ValidationIssue):
        self.issues.append(issue)
        # Adjust score based on severity
        if issue.severity == "error":
            self.quality_score -= 0.2
            self.passed = False
        elif issue.severity == "warning":
            self.quality_score -= 0.1
        else:
            self.quality_score -= 0.02
        self.quality_score = max(0.0, self.quality_score)


class SemanticValidator:
    """Validates semantic quality of AI-generated annotations."""

    # Minimum annotation length (very short = suspicious)
    MIN_ANNOTATION_LENGTH = 15

    # Maximum annotation length (too long = rambling)
    MAX_ANNOTATION_LENGTH = 300

    # Words that indicate "what" not "why" (should be avoided as primary content)
    WHAT_WORDS = {
        "load", "store", "branch", "jump", "push", "pull", "increment",
        "decrement", "compare", "add", "subtract", "shift", "rotate",
    }

    # Words that indicate good "why" explanations
    WHY_WORDS = {
        "because", "since", "for", "to", "allows", "enables", "ensures",
        "prevents", "handles", "manages", "maintains", "preserves",
        "convention", "protocol", "pattern", "required", "necessary",
    }

    # Processor mode keywords that should be mentioned with REP/SEP
    MODE_KEYWORDS = {"8-bit", "16-bit", "accumulator", "index", "native", "emulation"}

    # Hardware register patterns that should trigger explanations
    HARDWARE_PATTERNS = {
        r"\$C0[0-9A-F]{2}": "I/O register",
        r"\$E1[0-9A-F]{4}": "toolbox vector",
    }

    def __init__(self, analyzed_context: Optional["AnalyzedContext"] = None):
        """Initialize validator with optional analysis context."""
        self.context = analyzed_context
        self._soft_switch_module = None

    def _get_soft_switch_module(self):
        """Lazy-load soft switch reference module."""
        if self._soft_switch_module is None:
            try:
                from . import soft_switch_reference
                self._soft_switch_module = soft_switch_reference
            except ImportError:
                logger.warning("soft_switch_reference module not available")
                self._soft_switch_module = False  # Mark as unavailable
        return self._soft_switch_module if self._soft_switch_module else None

    def validate_annotations(
        self,
        annotations: Dict[int, str],
        lines: List["DisasmLine"],
    ) -> ValidationResult:
        """Validate a set of annotations against their instructions.

        Args:
            annotations: Dict of address -> annotation text
            lines: Disassembly lines for context

        Returns:
            ValidationResult with issues and quality score
        """
        result = ValidationResult()
        line_map = {line.address: line for line in lines}

        for addr, annotation in annotations.items():
            line = line_map.get(addr)
            if not line:
                continue

            # Check annotation length
            self._check_length(result, addr, annotation)

            # Check for "what" vs "why" quality
            self._check_what_vs_why(result, addr, annotation, line)

            # Check processor mode consistency
            self._check_processor_mode(result, addr, annotation, line)

            # Check hardware register explanations
            self._check_hardware_context(result, addr, annotation, line)

            # Check for instruction-annotation consistency
            self._check_instruction_consistency(result, addr, annotation, line)

            # Check for soft switch / I/O register accuracy
            self._check_soft_switch_accuracy(result, addr, annotation, line)

        return result

    def _check_length(self, result: ValidationResult, addr: int, annotation: str):
        """Check if annotation length is appropriate."""
        length = len(annotation)

        if length < self.MIN_ANNOTATION_LENGTH:
            result.add_issue(ValidationIssue(
                address=addr,
                issue_type="too_short",
                severity="warning",
                message=f"Annotation too short ({length} chars)",
                suggestion="Expand with context about why this instruction matters",
            ))
        elif length > self.MAX_ANNOTATION_LENGTH:
            result.add_issue(ValidationIssue(
                address=addr,
                issue_type="too_long",
                severity="info",
                message=f"Annotation may be too verbose ({length} chars)",
                suggestion="Consider splitting into instruction comment + block summary",
            ))

    def _check_what_vs_why(
        self,
        result: ValidationResult,
        addr: int,
        annotation: str,
        line: "DisasmLine",
    ):
        """Check if annotation explains 'why' not just 'what'."""
        lower = annotation.lower()
        words = set(lower.split())

        # Count "what" words vs "why" words
        what_count = len(words & self.WHAT_WORDS)
        why_count = len(words & self.WHY_WORDS)

        # If annotation is mostly "what" words with no "why" words
        if what_count > 2 and why_count == 0:
            result.add_issue(ValidationIssue(
                address=addr,
                issue_type="what_not_why",
                severity="warning",
                message="Annotation describes WHAT but not WHY",
                suggestion="Add context: purpose, convention, or architectural reason",
            ))

    def _check_processor_mode(
        self,
        result: ValidationResult,
        addr: int,
        annotation: str,
        line: "DisasmLine",
    ):
        """Check if processor mode changes are properly explained."""
        mnemonic = line.mnemonic.upper()
        lower_annotation = annotation.lower()

        # REP/SEP should mention bit width changes
        if mnemonic in ("REP", "SEP"):
            has_mode_mention = any(kw in lower_annotation for kw in self.MODE_KEYWORDS)
            if not has_mode_mention:
                result.add_issue(ValidationIssue(
                    address=addr,
                    issue_type="missing_context",
                    severity="warning",
                    message=f"{mnemonic} instruction should explain bit width change",
                    suggestion="Mention 8-bit/16-bit mode change for A or X/Y",
                ))

    def _check_hardware_context(
        self,
        result: ValidationResult,
        addr: int,
        annotation: str,
        line: "DisasmLine",
    ):
        """Check if hardware register accesses are explained."""
        operand = line.operand or ""

        for pattern, context_type in self.HARDWARE_PATTERNS.items():
            if re.search(pattern, operand, re.IGNORECASE):
                # Check if annotation mentions the hardware context
                if context_type.lower() not in annotation.lower():
                    # Check for specific register names
                    has_register_name = any(
                        name in annotation.lower()
                        for name in ["keyboard", "speaker", "border", "shadow",
                                    "disk", "serial", "toolbox", "dispatch"]
                    )
                    if not has_register_name:
                        result.add_issue(ValidationIssue(
                            address=addr,
                            issue_type="missing_context",
                            severity="info",
                            message=f"Accessing {context_type} but context not explained",
                            suggestion=f"Mention the {context_type} name/purpose",
                        ))

    def _check_instruction_consistency(
        self,
        result: ValidationResult,
        addr: int,
        annotation: str,
        line: "DisasmLine",
    ):
        """Check for obvious inconsistencies between instruction and annotation."""
        mnemonic = line.mnemonic.upper()
        lower = annotation.lower()

        # RTS/RTL should mention "return" somewhere
        if mnemonic in ("RTS", "RTL", "RTI"):
            if "return" not in lower and "exit" not in lower and "done" not in lower:
                result.add_issue(ValidationIssue(
                    address=addr,
                    issue_type="inconsistent",
                    severity="info",
                    message="Return instruction should mention returning",
                    suggestion="Mention what is being returned to (caller, interrupt)",
                ))

        # JSR/JSL should mention what is being called
        if mnemonic in ("JSR", "JSL"):
            if "call" not in lower and "invoke" not in lower and "dispatch" not in lower:
                # Check for function name mention
                if not any(word.isupper() and len(word) > 3 for word in annotation.split()):
                    result.add_issue(ValidationIssue(
                        address=addr,
                        issue_type="missing_context",
                        severity="info",
                        message="Call instruction should mention target function",
                        suggestion="Name the function or describe what it does",
                    ))

    def _check_soft_switch_accuracy(
        self,
        result: ValidationResult,
        addr: int,
        annotation: str,
        line: "DisasmLine",
    ):
        """Check for I/O register accuracy using soft_switch_reference module.

        This catches common AI errors like:
        - $C006/$C007 confused with 80COL
        - $C036 confused with speaker
        - $C035 confused with border color
        """
        ss_module = self._get_soft_switch_module()
        if not ss_module:
            return

        operand = line.operand or ""

        # Check if instruction accesses I/O space
        io_match = re.search(r'\$C0([0-9A-Fa-f]{2})\b', operand)
        if not io_match:
            return

        io_addr = 0xC000 + int(io_match.group(1), 16)

        # Get authoritative soft switch info
        info = ss_module.get_soft_switch(io_addr)
        if not info:
            return

        # Use the module's validation to check for common errors in annotation text
        issues = ss_module.validate_io_references({addr: annotation})
        if addr in issues:
            issue_desc, correction = issues[addr]
            result.add_issue(ValidationIssue(
                address=addr,
                issue_type="io_register_error",
                severity="error",
                message=issue_desc,
                suggestion=correction,
            ))
            return

        # Check for semantic mismatch: instruction accesses register X but
        # annotation describes behavior of different register Y
        annotation_lower = annotation.lower()
        mismatch = self._check_io_semantic_mismatch(io_addr, annotation_lower, info)
        if mismatch:
            issue_desc, correction = mismatch
            result.add_issue(ValidationIssue(
                address=addr,
                issue_type="io_register_error",
                severity="error",
                message=issue_desc,
                suggestion=correction,
            ))
            return

        # Calculate confidence for this I/O annotation
        confidence = ss_module.calculate_io_confidence(annotation, io_addr)
        if confidence < 0.5:
            result.add_issue(ValidationIssue(
                address=addr,
                issue_type="low_io_confidence",
                severity="warning",
                message=f"Low confidence I/O annotation for ${io_addr:04X} ({info.name})",
                suggestion=f"Use correct name: {info.name} - {info.description}",
            ))
        elif confidence < 0.8:
            # Info-level for moderate confidence issues
            if info.name.lower() not in annotation.lower():
                result.add_issue(ValidationIssue(
                    address=addr,
                    issue_type="missing_register_name",
                    severity="info",
                    message=f"I/O access at ${io_addr:04X} should mention register name",
                    suggestion=f"Include: {info.name} - {info.description}",
                ))

    def _check_io_semantic_mismatch(
        self,
        io_addr: int,
        annotation_lower: str,
        info,
    ) -> Optional[Tuple[str, str]]:
        """Check if annotation describes wrong register behavior.

        For example, accessing $C006 but describing 80-column behavior
        (which is actually $C00C/$C00D).
        """
        # Semantic mismatch patterns: (io_addr, wrong_terms, correct_info)
        MISMATCH_CHECKS = [
            # $C006 is SETSLOTCXROM, not 80-column
            (0xC006, ["80col", "80-col", "80 col", "80column", "80-column", "eighty column"],
             ("$C006 is SETSLOTCXROM (slot ROM), not 80-column control",
              "80-column is $C00C (off) / $C00D (on)")),
            # $C007 is SETINTCXROM, not 80-column
            (0xC007, ["80col", "80-col", "80 col", "80column", "80-column", "eighty column"],
             ("$C007 is SETINTCXROM (internal ROM), not 80-column control",
              "80-column is $C00C (off) / $C00D (on)")),
            # $C036 is CYAREG, not speaker
            (0xC036, ["speaker", "click", "sound", "beep", "audio"],
             ("$C036 is CYAREG (speed/config), not speaker",
              "Speaker is $C030")),
            # $C035 is SHADOW, not border color
            (0xC035, ["border", "border color", "screen border"],
             ("$C035 is SHADOW (RAM shadowing), not border color",
              "Border color is $C034 bits 0-3")),
            # $C050 is TXTCLR, not 80STORE
            (0xC050, ["80store", "80-store", "80 store"],
             ("$C050 is TXTCLR (graphics mode), not 80STORE",
              "80STORE is $C000 write / $C001")),
            # $C068 is STATEREG, not paddle
            (0xC068, ["paddle", "joystick", "game port", "trigger"],
             ("$C068 is STATEREG (memory mapping), not paddle/joystick",
              "Paddle trigger is $C070")),
            # $C029 is NEWVIDEO, not cassette
            (0xC029, ["cassette", "tape"],
             ("$C029 is NEWVIDEO (SHR mode), not cassette",
              "Cassette input is $C060")),
        ]

        for check_addr, wrong_terms, error_info in MISMATCH_CHECKS:
            if io_addr == check_addr:
                for term in wrong_terms:
                    if term in annotation_lower:
                        return error_info

        return None


class CrossAnnotationValidator:
    """Validates consistency across multiple annotations."""

    # Similar annotation threshold (Jaccard similarity)
    DUPLICATE_THRESHOLD = 0.8

    def validate_batch(
        self,
        annotations: Dict[int, str],
        lines: List["DisasmLine"],
    ) -> ValidationResult:
        """Validate consistency across all annotations in a batch.

        Args:
            annotations: Dict of address -> annotation text
            lines: Disassembly lines for context

        Returns:
            ValidationResult with cross-annotation issues
        """
        result = ValidationResult()
        line_map = {line.address: line for line in lines}

        # Check for duplicate/very similar annotations
        self._check_duplicates(result, annotations)

        # Check register mode consistency
        self._check_mode_consistency(result, annotations, line_map)

        # Check for contradictory claims
        self._check_contradictions(result, annotations)

        return result

    def _check_duplicates(
        self,
        result: ValidationResult,
        annotations: Dict[int, str],
    ):
        """Check for duplicate or overly similar annotations."""
        # Group annotations by normalized text
        normalized = {}
        for addr, text in annotations.items():
            # Normalize: lowercase, remove addresses, collapse whitespace
            norm = re.sub(r'\$[0-9A-Fa-f]+', '', text.lower())
            norm = ' '.join(norm.split())
            if norm not in normalized:
                normalized[norm] = []
            normalized[norm].append((addr, text))

        # Report duplicates
        for norm_text, instances in normalized.items():
            if len(instances) > 1 and len(norm_text) > 20:  # Only flag substantial duplicates
                addresses = [addr for addr, _ in instances]
                result.add_issue(ValidationIssue(
                    address=addresses[0],
                    issue_type="duplicate",
                    severity="info",
                    message=f"Same annotation at {len(instances)} addresses: "
                           f"${', $'.join(f'{a:06X}' for a in addresses[:3])}",
                    suggestion="Annotations should be specific to each instruction's context",
                ))

    def _check_mode_consistency(
        self,
        result: ValidationResult,
        annotations: Dict[int, str],
        line_map: Dict[int, "DisasmLine"],
    ):
        """Check that register mode references are consistent."""
        # Track claimed modes
        mode_claims = []  # (addr, claimed_a_mode, claimed_xy_mode)

        for addr, text in sorted(annotations.items()):
            lower = text.lower()
            a_mode = None
            xy_mode = None

            # Check for A mode claims
            if "8-bit a" in lower or "8-bit accumulator" in lower:
                a_mode = 8
            elif "16-bit a" in lower or "16-bit accumulator" in lower:
                a_mode = 16

            # Check for X/Y mode claims
            if "8-bit x" in lower or "8-bit index" in lower:
                xy_mode = 8
            elif "16-bit x" in lower or "16-bit index" in lower:
                xy_mode = 16

            if a_mode or xy_mode:
                mode_claims.append((addr, a_mode, xy_mode))

        # Check for inconsistencies without intervening REP/SEP
        for i, (addr1, a1, xy1) in enumerate(mode_claims):
            for addr2, a2, xy2 in mode_claims[i+1:]:
                # Check if there's a REP/SEP between them
                has_mode_change = False
                for check_addr in range(addr1, addr2):
                    line = line_map.get(check_addr)
                    if line and line.mnemonic.upper() in ("REP", "SEP"):
                        has_mode_change = True
                        break

                if not has_mode_change:
                    # Check A mode consistency
                    if a1 and a2 and a1 != a2:
                        result.add_issue(ValidationIssue(
                            address=addr2,
                            issue_type="inconsistent",
                            severity="warning",
                            message=f"Contradictory A mode: {a1}-bit at ${addr1:06X} vs {a2}-bit here",
                            suggestion="Check for missing REP/SEP or incorrect mode claim",
                        ))

                    # Check X/Y mode consistency
                    if xy1 and xy2 and xy1 != xy2:
                        result.add_issue(ValidationIssue(
                            address=addr2,
                            issue_type="inconsistent",
                            severity="warning",
                            message=f"Contradictory X/Y mode: {xy1}-bit at ${addr1:06X} vs {xy2}-bit here",
                            suggestion="Check for missing REP/SEP or incorrect mode claim",
                        ))

    def _check_contradictions(
        self,
        result: ValidationResult,
        annotations: Dict[int, str],
    ):
        """Check for directly contradictory statements."""
        # Track specific claims that could contradict
        claims = []

        for addr, text in annotations.items():
            lower = text.lower()

            # Check for "first" vs "last" claims
            if "first" in lower and "call" in lower:
                claims.append((addr, "first_call", text))
            if "last" in lower and "call" in lower:
                claims.append((addr, "last_call", text))

            # Check for "entry point" vs "internal" claims
            if "entry point" in lower or "entry-point" in lower:
                claims.append((addr, "entry_point", text))
            if "internal" in lower and "function" in lower:
                claims.append((addr, "internal", text))

        # Check for multiple "first" or "last" claims
        first_calls = [c for c in claims if c[1] == "first_call"]
        if len(first_calls) > 1:
            result.add_issue(ValidationIssue(
                address=first_calls[1][0],
                issue_type="inconsistent",
                severity="info",
                message="Multiple 'first call' claims in the same block",
                suggestion="Only one instruction can be the 'first' of something",
            ))


def validate_annotations(
    annotations: Dict[int, str],
    lines: List["DisasmLine"],
    context: Optional["AnalyzedContext"] = None,
) -> ValidationResult:
    """Convenience function to validate annotations.

    Args:
        annotations: Dict of address -> annotation text
        lines: Disassembly lines for context
        context: Optional analyzed context for richer validation

    Returns:
        ValidationResult with issues and quality score
    """
    # Run semantic validation
    validator = SemanticValidator(context)
    result = validator.validate_annotations(annotations, lines)

    # Also run cross-annotation validation
    cross_validator = CrossAnnotationValidator()
    cross_result = cross_validator.validate_batch(annotations, lines)

    # Merge results
    for issue in cross_result.issues:
        result.add_issue(issue)

    return result
