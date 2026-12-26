"""Parse structured annotation responses from the LLM.

Expected response format:
{
  "annotations": {
    "FC0000": "Switch to 16-bit accumulator and index registers",
    "FC0002": "Save accumulator on stack (caller's return value space)",
    "FC0003": "Load user ID from direct page workspace"
  },
  "section_headers": {
    "FC0000": "INITIALIZATION - Cold boot entry point",
    "FC0020": "PARAMETER VALIDATION"
  },
  "file_header": "Memory Manager - Heap allocation and handle management for Apple IIGS",
  "block_summary": "Initialization prologue: sets 16-bit mode, saves registers",
  "function_description": "MMBootInit: Initializes heap data structures during cold boot",
  "confidence": 0.85
}
"""

import json
import re
from dataclasses import dataclass, field
from typing import Optional


@dataclass
class ParsedResponse:
    """Fully parsed LLM response."""

    annotations: dict[int, str] = field(default_factory=dict)
    section_headers: dict[int, str] = field(default_factory=dict)  # addr -> section title
    file_header: str = ""  # Component/file level documentation
    block_summary: str = ""
    function_description: str = ""
    confidence: float = 0.0
    parse_errors: list[str] = field(default_factory=list)
    raw_response: str = ""
    # Number of annotations the LLM produced at addresses outside the
    # expected scope, i.e. hallucinated addresses that `validate_annotations`
    # filtered out.  Callers inspect this to warn or refuse if the
    # ratio against `len(annotations)` is suspiciously high — the
    # pre-Phase-10 code silently dropped them with only a log line.
    hallucinated_count: int = 0
    # Original annotation count before validation filtering — retained
    # so callers can compute the hallucination ratio without reparsing.
    pre_validation_annotation_count: int = 0


class ResponseParser:
    """Parses annotation responses from the LLM."""

    # Pattern for markdown-style address comments: $FC0000: comment text
    _MARKDOWN_PATTERN = re.compile(
        r'^\s*\$?([0-9A-Fa-f]{4,6})\s*:\s*(.+?)\s*$',
        re.MULTILINE
    )

    # Pattern to extract JSON from markdown fences
    _JSON_FENCE_PATTERN = re.compile(
        r'```(?:json)?\s*\n([\s\S]*?)\n```',
        re.IGNORECASE
    )

    def parse(self, response_text: str, base_address: int = 0) -> ParsedResponse:
        """Parse an LLM response into structured annotations.

        Tries JSON parsing first, falls back to line-by-line extraction.

        Args:
            response_text: Raw text response from the LLM.
            base_address: Base address offset (usually 0).

        Returns:
            ParsedResponse with extracted annotations.
        """
        result = ParsedResponse(raw_response=response_text)

        if not response_text or not response_text.strip():
            result.parse_errors.append("Empty response")
            return result

        # Try JSON first
        json_result = self._parse_json_response(response_text)
        if json_result is not None:
            return json_result

        # Fall back to markdown format
        md_result = self._parse_markdown_response(response_text)
        if md_result is not None:
            return md_result

        # Neither worked
        result.parse_errors.append(
            "Could not parse response as JSON or markdown format"
        )
        return result

    def _parse_json_response(
        self, response_text: str
    ) -> Optional[ParsedResponse]:
        """Try to parse as JSON response."""
        result = ParsedResponse(raw_response=response_text)

        # First try to extract JSON from markdown fences
        json_text = self._extract_json_block(response_text)
        if json_text is None:
            json_text = response_text.strip()

        try:
            data = json.loads(json_text)
        except json.JSONDecodeError:
            return None

        if not isinstance(data, dict):
            return None

        # Extract annotations
        annotations_raw = data.get("annotations", {})
        if isinstance(annotations_raw, dict):
            for addr_str, comment in annotations_raw.items():
                try:
                    addr = self._parse_address(str(addr_str))
                    if isinstance(comment, str) and comment.strip():
                        result.annotations[addr] = comment.strip()
                except ValueError:
                    result.parse_errors.append(
                        f"Invalid address format: {addr_str}"
                    )

        # Extract section headers
        section_headers_raw = data.get("section_headers", {})
        if isinstance(section_headers_raw, dict):
            for addr_str, header in section_headers_raw.items():
                try:
                    addr = self._parse_address(str(addr_str))
                    if isinstance(header, str) and header.strip():
                        result.section_headers[addr] = header.strip()
                except ValueError:
                    result.parse_errors.append(
                        f"Invalid section header address: {addr_str}"
                    )

        # Extract file header
        if "file_header" in data and isinstance(data["file_header"], str):
            result.file_header = data["file_header"].strip()

        # Extract optional fields
        if "block_summary" in data and isinstance(data["block_summary"], str):
            result.block_summary = data["block_summary"].strip()

        if "function_description" in data and isinstance(
            data["function_description"], str
        ):
            result.function_description = data["function_description"].strip()

        if "confidence" in data:
            try:
                conf = float(data["confidence"])
                result.confidence = max(0.0, min(1.0, conf))
            except (TypeError, ValueError):
                pass

        return result

    def _parse_markdown_response(
        self, response_text: str
    ) -> Optional[ParsedResponse]:
        """Fall back: parse as markdown with address prefixes.

        Handles responses like:
        $FC0000: Switch to 16-bit mode
        $FC0002: Save accumulator for return value
        """
        result = ParsedResponse(raw_response=response_text)

        matches = self._MARKDOWN_PATTERN.findall(response_text)
        if not matches:
            return None

        for addr_str, comment in matches:
            try:
                addr = self._parse_address(addr_str)
                result.annotations[addr] = comment.strip()
            except ValueError:
                result.parse_errors.append(
                    f"Invalid address format: {addr_str}"
                )

        return result

    def _extract_json_block(self, text: str) -> Optional[str]:
        """Extract JSON from a response that may contain markdown fences."""
        match = self._JSON_FENCE_PATTERN.search(text)
        if match:
            return match.group(1).strip()

        # Try to find raw JSON object
        text = text.strip()
        if text.startswith('{') and text.endswith('}'):
            return text

        # Look for JSON object anywhere in text
        start = text.find('{')
        if start >= 0:
            # Find matching closing brace
            depth = 0
            for i, char in enumerate(text[start:], start):
                if char == '{':
                    depth += 1
                elif char == '}':
                    depth -= 1
                    if depth == 0:
                        return text[start:i + 1]

        return None

    def _parse_address(self, addr_str: str) -> int:
        """Parse address string like 'FC0000' or '$FC0000' or '0xFC0000'."""
        addr_str = addr_str.strip()

        # Remove common prefixes
        if addr_str.startswith('$'):
            addr_str = addr_str[1:]
        elif addr_str.lower().startswith('0x'):
            addr_str = addr_str[2:]

        return int(addr_str, 16)

    def validate_annotations(
        self,
        parsed: ParsedResponse,
        expected_addresses: set[int],
    ) -> ParsedResponse:
        """Validate that annotation addresses match expected targets.

        Removes any hallucinated addresses (annotations for addresses
        that were not in the target code block).

        Args:
            parsed: The parsed response to validate.
            expected_addresses: Set of addresses that should be annotated.

        Returns:
            A new ParsedResponse with invalid addresses filtered out.
        """
        result = ParsedResponse(
            section_headers=dict(parsed.section_headers),  # Preserve section headers
            file_header=parsed.file_header,  # Preserve file header
            block_summary=parsed.block_summary,
            function_description=parsed.function_description,
            confidence=parsed.confidence,
            parse_errors=list(parsed.parse_errors),
            raw_response=parsed.raw_response,
            pre_validation_annotation_count=len(parsed.annotations),
        )

        hallucinated = 0
        for addr, comment in parsed.annotations.items():
            if addr in expected_addresses:
                result.annotations[addr] = comment
            else:
                result.parse_errors.append(
                    f"Filtered hallucinated address: ${addr:06X}"
                )
                hallucinated += 1
        result.hallucinated_count = hallucinated

        return result
