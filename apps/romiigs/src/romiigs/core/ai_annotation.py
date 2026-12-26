"""AI-assisted annotation engine for 65816 ROM disassembly.

Orchestrates LLM-based annotation generation: chunking, prompt construction,
API dispatch, response parsing, and persistence.
"""

import asyncio
import hashlib
import uuid
from dataclasses import dataclass, field
from datetime import datetime, timezone
from enum import Enum, auto
from pathlib import Path
from typing import Optional, Callable, TYPE_CHECKING

from .ai_prompt_builder import PromptBuilder, AnnotationContext
from .ai_response_parser import ResponseParser, ParsedResponse
from .ai_annotation_storage import AnnotationStore, StoredAnnotationSet

if TYPE_CHECKING:
    from .disasm import Disassembler, DisasmLine
    from .region_map import RegionMap, RegionType
    from .annotations import RomAnnotations
    from .rom_definitions import ComponentDef
    from .xref import XRefDatabase


class AnnotationScope(Enum):
    """Scope of an annotation request."""

    SELECTION = auto()  # User-selected address range
    FUNCTION = auto()  # Single function (entry point to RTS/RTL)
    COMPONENT = auto()  # Known component boundary
    BANK = auto()  # Entire 64KB bank
    FULL_ROM = auto()  # All code in the ROM


@dataclass
class AnnotationRequest:
    """A request to annotate a range of ROM code."""

    scope: AnnotationScope
    start_address: int
    end_address: int
    component_name: str = ""
    priority: int = 0  # Higher = annotate first


@dataclass
class AnnotationProgress:
    """Progress report for annotation operations."""

    total_chunks: int = 0
    completed_chunks: int = 0
    total_instructions: int = 0
    annotated_instructions: int = 0
    current_address: int = 0
    current_component: str = ""
    estimated_tokens: int = 0
    tokens_used: int = 0  # Actual tokens consumed so far
    status: str = "idle"


@dataclass
class AnnotationResult:
    """Result of a single chunk annotation."""

    start_address: int
    end_address: int
    annotations: dict[int, str] = field(default_factory=dict)  # address -> comment
    instructions: dict[int, str] = field(default_factory=dict)  # address -> instruction text
    section_headers: dict[int, str] = field(default_factory=dict)  # address -> section title
    file_header: str = ""  # Component/file level documentation
    block_summary: str = ""  # Per-block summary
    function_desc: str = ""  # Per-function description
    confidence: float = 0.0  # 0.0-1.0 model confidence
    model_used: str = ""
    tokens_used: int = 0
    validation_issues: list = field(default_factory=list)  # SemanticValidator issues
    # Hallucination metrics forwarded from ParsedResponse.validate_annotations.
    # hallucinated_count / pre_validation_annotation_count gives the ratio
    # of out-of-scope addresses the LLM emitted; UI panels surface a
    # warning badge when this ratio exceeds ~10%.
    hallucinated_count: int = 0
    pre_validation_annotation_count: int = 0


@dataclass
class SessionCheckpoint:
    """Checkpoint for resuming interrupted annotation sessions."""

    session_id: str
    rom_checksum: str
    start_address: int
    end_address: int
    component_name: str = ""
    model: str = ""
    chunks: list[tuple[int, int]] = field(default_factory=list)  # All chunks to process
    completed_indices: set[int] = field(default_factory=set)  # Indices of completed chunks
    results: list[AnnotationResult] = field(default_factory=list)  # Completed results
    timestamp: str = ""
    status: str = "in_progress"  # "in_progress", "completed", "paused", "cancelled"

    @property
    def remaining_chunks(self) -> int:
        """Number of chunks still to process."""
        return len(self.chunks) - len(self.completed_indices)

    @property
    def progress_percent(self) -> float:
        """Completion percentage."""
        if not self.chunks:
            return 0.0
        return 100.0 * len(self.completed_indices) / len(self.chunks)


class AnnotationEngine:
    """Orchestrates AI-assisted annotation of 65816 ROM code."""

    # Chunking parameters
    MAX_INSTRUCTIONS_PER_CHUNK = 64
    CONTEXT_INSTRUCTIONS_BEFORE = 8
    CONTEXT_INSTRUCTIONS_AFTER = 4
    MAX_CONCURRENT_REQUESTS = 3

    # Quality thresholds
    DEFAULT_MIN_CONFIDENCE = 0.5  # Minimum confidence to accept annotation
    LOW_CONFIDENCE_THRESHOLD = 0.7  # Below this, flag for review

    # Return instruction opcodes
    RTS_OPCODE = 0x60
    RTL_OPCODE = 0x6B
    RTI_OPCODE = 0x40

    def __init__(
        self,
        ollama_host: str,
        rom_data: bytes,
        base_address: int,
        disassembler: "Disassembler",
        region_map: Optional["RegionMap"] = None,
        annotations: Optional["RomAnnotations"] = None,
        rom_checksum: str = "",
        model: str = "gemini-3-flash-preview:cloud",
        api_key: Optional[str] = None,
        xref_db: Optional["XRefDatabase"] = None,
        min_confidence: float = 0.5,
        low_confidence_threshold: float = 0.7,
        skip_existing: bool = False,
    ):
        self._ollama_host = ollama_host
        self._rom_data = rom_data
        self._base_address = base_address
        self._disasm = disassembler
        self._region_map = region_map
        self._annotations = annotations
        self._rom_checksum = rom_checksum
        self._model = model
        self._api_key = api_key
        self._xref_db = xref_db
        self._min_confidence = max(0.0, min(1.0, min_confidence))
        self._low_confidence_threshold = max(0.0, min(1.0, low_confidence_threshold))
        self._skip_existing = skip_existing  # Skip addresses with existing comments

        # Create prompt builder with full context for rich annotations
        self._prompt_builder = PromptBuilder(
            xref_db=xref_db,
            rom_checksum=rom_checksum,
        )
        self._response_parser = ResponseParser()
        self._store = AnnotationStore()

        self._progress = AnnotationProgress()
        self._cancel_requested = False
        self._client = None

    @property
    def progress(self) -> AnnotationProgress:
        """Get current progress."""
        return self._progress

    def cancel(self) -> None:
        """Request cancellation of current operation."""
        self._cancel_requested = True

    def _ensure_xref_db(self) -> None:
        """Build XRef database if not already available."""
        if self._xref_db is not None:
            return

        try:
            from .xref import XRefBuilder
            builder = XRefBuilder(self._disasm)
            self._xref_db = builder.build(
                self._rom_data,
                self._base_address,
                component_name="",
            )
            # Update prompt builder with the new xref
            self._prompt_builder.set_xref_db(self._xref_db)
        except Exception as e:
            # XRef is optional - log and continue without it
            import logging
            logging.getLogger(__name__).warning(f"Failed to build XRef database: {e}")

    async def _get_client(self):
        """Get or create Ollama async client."""
        if self._client is None:
            try:
                from ollama import AsyncClient
            except ImportError:
                raise ImportError(
                    "ollama package not installed. Install with: pip install ollama"
                )

            if self._api_key:
                self._client = AsyncClient(
                    host=self._ollama_host,
                    headers={"Authorization": f"Bearer {self._api_key}"},
                )
            else:
                self._client = AsyncClient(host=self._ollama_host)

        return self._client

    async def annotate(
        self,
        request: AnnotationRequest,
        progress_callback: Optional[Callable[[AnnotationProgress], None]] = None,
    ) -> list[AnnotationResult]:
        """Run annotation for a request. Main entry point."""
        return await self.annotate_range(
            request.start_address,
            request.end_address,
            request.component_name,
            progress_callback,
        )

    async def annotate_range(
        self,
        start: int,
        end: int,
        component_name: str = "",
        progress_callback: Optional[Callable[[AnnotationProgress], None]] = None,
        resume_session_id: Optional[str] = None,
        save_checkpoints: bool = True,
    ) -> list[AnnotationResult]:
        """Annotate a specific address range.

        Args:
            start: Start address.
            end: End address.
            component_name: Optional component name for context.
            progress_callback: Called with progress updates.
            resume_session_id: Resume from a previous session checkpoint.
            save_checkpoints: Whether to save progress checkpoints.

        Returns:
            List of annotation results.
        """
        self._cancel_requested = False
        self._progress = AnnotationProgress(status="preparing")

        if progress_callback:
            progress_callback(self._progress)

        # Ensure XRef database is available for call graph context
        self._ensure_xref_db()

        # Check for resume or create new session
        checkpoint: Optional[SessionCheckpoint] = None
        if resume_session_id:
            checkpoint = self._store.load_checkpoint(resume_session_id)
            if checkpoint is None:
                raise ValueError(f"Checkpoint not found: {resume_session_id}")
            if checkpoint.status == "completed":
                # Already complete, just load results
                return checkpoint.results
            # Use chunks from checkpoint
            chunks = checkpoint.chunks
            completed_indices = checkpoint.completed_indices
            results = list(checkpoint.results)
            self._progress.completed_chunks = len(completed_indices)
        else:
            # Build new chunks
            chunks = self._build_chunks(start, end)
            completed_indices = set()
            results = []
            # Create new checkpoint
            if save_checkpoints and self._rom_checksum:
                checkpoint = self._create_checkpoint(
                    start, end, component_name, chunks
                )

        self._progress.total_chunks = len(chunks)
        self._progress.status = "annotating"

        if progress_callback:
            progress_callback(self._progress)

        # Process remaining chunks with limited concurrency
        semaphore = asyncio.Semaphore(self.MAX_CONCURRENT_REQUESTS)

        async def process_chunk(
            index: int, chunk_start: int, chunk_end: int
        ) -> tuple[int, AnnotationResult]:
            async with semaphore:
                if self._cancel_requested:
                    return index, AnnotationResult(
                        start_address=chunk_start, end_address=chunk_end
                    )
                result = await self._annotate_chunk(
                    chunk_start, chunk_end, component_name
                )
                return index, result

        # Build tasks for remaining chunks only
        tasks = []
        for i, (cs, ce) in enumerate(chunks):
            if i not in completed_indices:
                tasks.append(process_chunk(i, cs, ce))

        # Process with checkpoint saves
        checkpoint_interval = max(1, len(chunks) // 10)  # Save every 10% progress
        chunks_since_checkpoint = 0

        for coro in asyncio.as_completed(tasks):
            if self._cancel_requested:
                break

            index, result = await coro
            results.append(result)
            completed_indices.add(index)
            chunks_since_checkpoint += 1

            self._progress.completed_chunks = len(completed_indices)
            self._progress.current_address = result.end_address
            self._progress.annotated_instructions += len(result.annotations)
            self._progress.tokens_used += result.tokens_used

            if progress_callback:
                progress_callback(self._progress)

            # Periodic checkpoint save
            if (
                save_checkpoints
                and checkpoint is not None
                and chunks_since_checkpoint >= checkpoint_interval
            ):
                checkpoint.completed_indices = completed_indices
                checkpoint.results = results
                checkpoint.timestamp = datetime.now(timezone.utc).isoformat()
                self._store.save_checkpoint(checkpoint)
                chunks_since_checkpoint = 0

        # Final status and checkpoint update
        if self._cancel_requested:
            self._progress.status = "cancelled"
            if checkpoint is not None:
                checkpoint.status = "paused"
        else:
            self._progress.status = "complete"
            if checkpoint is not None:
                checkpoint.status = "completed"

        # Save final checkpoint
        if save_checkpoints and checkpoint is not None:
            checkpoint.completed_indices = completed_indices
            checkpoint.results = results
            checkpoint.timestamp = datetime.now(timezone.utc).isoformat()
            self._store.save_checkpoint(checkpoint)

        if progress_callback:
            progress_callback(self._progress)

        return results

    def _create_checkpoint(
        self,
        start: int,
        end: int,
        component_name: str,
        chunks: list[tuple[int, int]],
    ) -> SessionCheckpoint:
        """Create a new session checkpoint."""
        session_id = str(uuid.uuid4())[:8]  # Short ID for convenience
        return SessionCheckpoint(
            session_id=session_id,
            rom_checksum=self._rom_checksum,
            start_address=start,
            end_address=end,
            component_name=component_name,
            model=self._model,
            chunks=chunks,
            completed_indices=set(),
            results=[],
            timestamp=datetime.now(timezone.utc).isoformat(),
            status="in_progress",
        )

    def get_active_checkpoint(self) -> Optional[SessionCheckpoint]:
        """Get the most recent in-progress checkpoint for this ROM."""
        checkpoints = self._store.list_checkpoints(self._rom_checksum)
        for cp in checkpoints:
            if cp["status"] == "in_progress" or cp["status"] == "paused":
                return self._store.load_checkpoint(cp["session_id"])
        return None

    def list_checkpoints(self) -> list[dict]:
        """List all checkpoints for this ROM."""
        return self._store.list_checkpoints(self._rom_checksum)

    def delete_checkpoint(self, session_id: str) -> bool:
        """Delete a checkpoint."""
        return self._store.delete_checkpoint(session_id)

    def _build_chunks(self, start: int, end: int) -> list[tuple[int, int]]:
        """Break a range into annotation chunks.

        Uses function boundaries from disassembly when available.
        """
        # First try function-aware chunking
        chunks = self._chunk_by_functions(start, end)

        if not chunks:
            # Fall back to fixed-size chunks
            chunks = self._chunk_by_size(start, end)

        return chunks

    def _chunk_by_functions(self, start: int, end: int) -> list[tuple[int, int]]:
        """Split at RTS/RTL/RTI boundaries within the range."""
        # Get disassembly for the range
        lines = self._get_disasm_lines(start, end)
        if not lines:
            return []

        chunks = []
        chunk_start = start
        instruction_count = 0

        for line in lines:
            instruction_count += 1

            # Check if this is a return instruction
            is_return = (
                len(line.bytes) > 0
                and line.bytes[0] in (self.RTS_OPCODE, self.RTL_OPCODE, self.RTI_OPCODE)
            )

            # End chunk at return or max size
            if is_return or instruction_count >= self.MAX_INSTRUCTIONS_PER_CHUNK:
                chunk_end = line.address + len(line.bytes)
                if chunk_end > chunk_start:
                    chunks.append((chunk_start, chunk_end))
                chunk_start = chunk_end
                instruction_count = 0

        # Handle remaining instructions
        if instruction_count > 0 and lines:
            last_line = lines[-1]
            chunk_end = last_line.address + len(last_line.bytes)
            if chunk_end > chunk_start:
                chunks.append((chunk_start, chunk_end))

        return chunks

    def _chunk_by_size(self, start: int, end: int) -> list[tuple[int, int]]:
        """Fall back to fixed-size chunks."""
        lines = self._get_disasm_lines(start, end)
        if not lines:
            return []

        chunks = []
        chunk_start = start
        instruction_count = 0

        for line in lines:
            instruction_count += 1

            if instruction_count >= self.MAX_INSTRUCTIONS_PER_CHUNK:
                chunk_end = line.address + len(line.bytes)
                chunks.append((chunk_start, chunk_end))
                chunk_start = chunk_end
                instruction_count = 0

        # Handle remaining
        if instruction_count > 0 and lines:
            last_line = lines[-1]
            chunk_end = last_line.address + len(last_line.bytes)
            if chunk_end > chunk_start:
                chunks.append((chunk_start, chunk_end))

        return chunks

    async def _annotate_chunk(
        self,
        chunk_start: int,
        chunk_end: int,
        component_name: str,
    ) -> AnnotationResult:
        """Annotate a single chunk via the Ollama API."""
        result = AnnotationResult(
            start_address=chunk_start,
            end_address=chunk_end,
            model_used=self._model,
        )

        # Get disassembly lines
        lines = self._get_disasm_lines(chunk_start, chunk_end)
        if not lines:
            return result

        # Check if this chunk is likely data, not code
        if self._detect_likely_data(lines):
            result.block_summary = "(Skipped: detected as likely data, not code)"
            result.confidence = 0.0
            import logging
            logging.getLogger(__name__).debug(
                f"Skipping chunk ${chunk_start:06X}-${chunk_end:06X}: detected as data"
            )
            return result

        # Store instruction text for review dialog display
        for line in lines:
            if line.operand:
                result.instructions[line.address] = f"{line.mnemonic} {line.operand}"
            else:
                result.instructions[line.address] = line.mnemonic

        # Check cache first - avoid redundant API calls
        block_hash = self._build_code_block_hash(chunk_start, chunk_end)
        if self._rom_checksum and self._store.is_block_cached(
            self._rom_checksum, block_hash, self._model
        ):
            cached = self._store.get_cached_annotations(
                self._rom_checksum, chunk_start, chunk_end
            )
            if cached:
                result.annotations = cached
                result.confidence = 1.0  # Cached = previously accepted
                result.block_summary = "(Cached annotation)"
                return result

        # Get context before/after
        context_before = self._get_disasm_lines(
            chunk_start - self.CONTEXT_INSTRUCTIONS_BEFORE * 4,  # Approximate
            chunk_start,
        )[-self.CONTEXT_INSTRUCTIONS_BEFORE:]

        context_after = self._get_disasm_lines(
            chunk_end,
            chunk_end + self.CONTEXT_INSTRUCTIONS_AFTER * 4,
        )[: self.CONTEXT_INSTRUCTIONS_AFTER]

        # Build context
        context = self._prompt_builder.build_context(
            self._disasm,
            lines,
            context_before,
            context_after,
            self._region_map,
            self._annotations,
            None,  # component
        )
        context.component_name = component_name

        # Build prompts
        system_prompt = self._prompt_builder.build_system_prompt()
        user_prompt = self._prompt_builder.build_annotation_prompt(context)

        # Call Ollama
        try:
            client = await self._get_client()
            response = await client.chat(
                model=self._model,
                messages=[
                    {"role": "system", "content": system_prompt},
                    {"role": "user", "content": user_prompt},
                ],
                format="json",
            )

            response_text = response.message.content

            # Track token usage if available
            if hasattr(response, 'prompt_eval_count'):
                result.tokens_used = getattr(response, 'prompt_eval_count', 0)
                result.tokens_used += getattr(response, 'eval_count', 0)
            elif hasattr(response, 'usage'):
                result.tokens_used = getattr(response.usage, 'total_tokens', 0)

            # Parse response
            parsed = self._response_parser.parse(response_text)

            # Validate addresses
            expected_addresses = {line.address for line in lines}
            validated = self._response_parser.validate_annotations(
                parsed, expected_addresses
            )

            # Surface LLM hallucinations — addresses the model invented
            # that weren't in scope.  Pre-Phase-10 this dropped silently.
            # Warn if >10% of the LLM's output was out-of-scope; drop
            # confidence proportionally to the ratio.
            if validated.hallucinated_count > 0 and validated.pre_validation_annotation_count > 0:
                ratio = (validated.hallucinated_count /
                         validated.pre_validation_annotation_count)
                logger.warning(
                    "LLM returned %d hallucinated addresses "
                    "(%d/%d = %.1f%% outside expected scope)",
                    validated.hallucinated_count,
                    validated.hallucinated_count,
                    validated.pre_validation_annotation_count,
                    ratio * 100,
                )
                if ratio > 0.1:
                    # Significant hallucination — scale confidence down.
                    # 10% hallucination → ×0.9, 50% → ×0.5, 100% → ×0.
                    validated.confidence *= max(0.0, 1.0 - ratio)

            result.annotations = validated.annotations
            result.section_headers = validated.section_headers
            result.file_header = validated.file_header
            result.block_summary = validated.block_summary
            result.function_desc = validated.function_description
            result.confidence = validated.confidence
            # Expose hallucination metrics on the AnnotationResult so
            # UI layers can show a badge/warning on the annotation
            # panel when the ratio is high.
            result.hallucinated_count = validated.hallucinated_count
            result.pre_validation_annotation_count = validated.pre_validation_annotation_count

            # Post-process: validate and optionally correct I/O register references
            result.annotations, io_issues = self._validate_io_references(
                result.annotations, lines
            )
            if io_issues:
                # Lower confidence if I/O errors were detected
                result.confidence *= 0.8
                import logging
                for issue_addr, (issue_desc, _) in io_issues.items():
                    logging.getLogger(__name__).warning(
                        f"I/O annotation issue at ${issue_addr:06X}: {issue_desc}"
                    )

            # Run semantic validation to check annotation quality
            try:
                from .ai_semantic_validator import validate_annotations
                validation = validate_annotations(result.annotations, lines)

                # Store validation issues for UI display
                result.validation_issues = validation.issues

                # Adjust confidence based on validation quality score
                if validation.quality_score < 1.0:
                    result.confidence *= validation.quality_score
                    # Log validation issues for debugging
                    import logging
                    for issue in validation.issues:
                        if issue.severity in ("error", "warning"):
                            logging.getLogger(__name__).debug(
                                f"Validation issue at ${issue.address:06X}: {issue.message}"
                            )
            except Exception as ve:
                import logging
                logging.getLogger(__name__).warning(f"Semantic validation failed: {ve}")

            # Cache successful annotations for future reuse
            if result.annotations and self._rom_checksum and result.confidence >= 0.6:
                try:
                    self._store.cache_block_annotations(
                        self._rom_checksum,
                        block_hash,
                        result.annotations,
                        model_version=self._model,
                    )
                except Exception as cache_err:
                    import logging
                    logging.getLogger(__name__).debug(f"Failed to cache annotations: {cache_err}")

        except Exception as e:
            # Log error but don't fail the whole batch
            result.annotations = {}
            result.block_summary = f"Error: {str(e)}"

        return result

    def _get_disasm_lines(self, start: int, end: int) -> list["DisasmLine"]:
        """Get disassembled lines for a range."""
        if start >= end:
            return []

        # Calculate offset into ROM data
        offset_start = start - self._base_address
        offset_end = end - self._base_address

        if offset_start < 0:
            offset_start = 0
        if offset_end > len(self._rom_data):
            offset_end = len(self._rom_data)

        if offset_start >= offset_end:
            return []

        data = self._rom_data[offset_start:offset_end]
        return self._disasm.disassemble_range(data, start)

    def _build_code_block_hash(self, start: int, end: int) -> str:
        """Hash a code block for deduplication/caching."""
        offset_start = start - self._base_address
        offset_end = end - self._base_address

        if offset_start < 0 or offset_end > len(self._rom_data):
            return ""

        data = self._rom_data[offset_start:offset_end]
        return hashlib.md5(data).hexdigest()

    def _validate_io_references(
        self,
        annotations: dict[int, str],
        lines: list["DisasmLine"],
    ) -> tuple[dict[int, str], dict[int, tuple[str, str]]]:
        """Validate and optionally correct I/O register references in annotations.

        Uses the soft_switch_reference module to detect common AI errors
        (e.g., $C036 called "speaker" when it's actually CYAREG).

        Args:
            annotations: Dict of address -> annotation text
            lines: Disassembly lines for context

        Returns:
            Tuple of (corrected_annotations, issues_found)
            where issues_found maps address -> (issue_description, suggestion)
        """
        try:
            from .soft_switch_reference import (
                validate_io_references,
                correct_io_annotation,
                calculate_io_confidence,
            )
        except ImportError:
            # Module not available, return unchanged
            return annotations, {}

        # Find issues in annotations
        issues = validate_io_references(annotations)

        if not issues:
            return annotations, {}

        # Optionally correct annotations
        corrected = dict(annotations)
        import re

        for addr, (issue_desc, suggestion) in issues.items():
            # Extract I/O address from issue description
            io_match = re.search(r'\$C0([0-9A-Fa-f]{2})', issue_desc)
            if io_match:
                io_addr = 0xC000 + int(io_match.group(1), 16)
                # Try to correct the annotation
                original = corrected[addr]
                fixed = correct_io_annotation(original, io_addr)
                if fixed != original:
                    corrected[addr] = fixed
                    import logging
                    logging.getLogger(__name__).info(
                        f"Corrected I/O annotation at ${addr:06X}: '{original[:50]}...' -> '{fixed[:50]}...'"
                    )

        return corrected, issues

    def _detect_likely_data(self, lines: list["DisasmLine"]) -> bool:
        """Heuristic to detect when "code" is actually data.

        Uses the soft_switch_reference module's data detection if available,
        or falls back to basic heuristics.

        Args:
            lines: Disassembly lines to analyze

        Returns:
            True if the bytes are likely data, not code
        """
        if not lines:
            return False

        # Extract opcodes
        opcodes = []
        for line in lines:
            if line.bytes:
                opcodes.append(line.bytes[0])

        if len(opcodes) < 4:
            return False

        try:
            from .soft_switch_reference import detect_likely_data
            return detect_likely_data(opcodes)
        except ImportError:
            pass

        # Basic fallback heuristics
        total = len(opcodes)
        brk_count = opcodes.count(0x00)  # BRK
        cop_count = opcodes.count(0x02)  # COP

        # High density of BRK/COP = likely data
        if (brk_count + cop_count) / total > 0.2:
            return True

        return False

    def _merge_results(self, results: list[AnnotationResult]) -> dict[int, str]:
        """Merge results from multiple chunks, resolving conflicts."""
        merged = {}
        for result in results:
            for addr, comment in result.annotations.items():
                # Later results override earlier ones
                merged[addr] = comment
        return merged

    def apply_results(
        self,
        results: list[AnnotationResult],
        disasm: "Disassembler",
        min_confidence: Optional[float] = None,
    ) -> tuple[int, int]:
        """Apply annotation results to a disassembler instance.

        Args:
            results: List of annotation results to apply.
            disasm: Disassembler to apply comments to.
            min_confidence: Minimum confidence to apply (defaults to engine setting).

        Returns:
            Tuple of (applied_count, skipped_count).
        """
        threshold = min_confidence if min_confidence is not None else self._min_confidence
        applied = 0
        skipped = 0

        for result in results:
            # Skip results below confidence threshold
            if result.confidence < threshold:
                skipped += len(result.annotations)
                continue

            # Apply section headers first
            for addr, header in result.section_headers.items():
                disasm.set_section_header(addr, header)

            for addr, comment in result.annotations.items():
                # Skip if address already has a comment and skip_existing is set
                if self._skip_existing and addr in disasm.comments:
                    skipped += 1
                    continue

                # Flag low-confidence annotations (but still apply if above min)
                if result.confidence < self._low_confidence_threshold:
                    comment = f"[?] {comment}"  # Prefix with uncertainty marker
                    source = "ai_low_confidence"
                else:
                    source = "ai"
                disasm.set_comment(addr, comment, source=source)
                applied += 1

        return applied, skipped

    def save_results(self, results: list[AnnotationResult]) -> Path:
        """Persist results to the annotation store."""
        merged_annotations = self._merge_results(results)

        # Gather all metadata from results
        section_headers = {}
        file_headers = {}
        block_summaries = {}
        function_descriptions = {}
        total_tokens = 0

        for result in results:
            # Merge section headers (later results override earlier)
            section_headers.update(result.section_headers)

            # Store file header keyed by address range for deduplication
            if result.file_header:
                key = f"{result.start_address:06X}-{result.end_address:06X}"
                file_headers[key] = result.file_header

            if result.block_summary:
                block_summaries[result.start_address] = result.block_summary
            if result.function_desc:
                function_descriptions[result.start_address] = result.function_desc
            total_tokens += result.tokens_used

        annotation_set = StoredAnnotationSet(
            rom_checksum=self._rom_checksum,
            annotations=merged_annotations,
            section_headers=section_headers,
            file_headers=file_headers,
            block_summaries=block_summaries,
            function_descriptions=function_descriptions,
            model_used=self._model,
            total_tokens=total_tokens,
        )

        return self._store.save(self._rom_checksum, annotation_set)

    def load_saved_annotations(self) -> Optional[dict[int, str]]:
        """Load previously saved AI annotations for this ROM."""
        annotation_set = self._store.load(self._rom_checksum)
        if annotation_set is None:
            return None
        return annotation_set.annotations
