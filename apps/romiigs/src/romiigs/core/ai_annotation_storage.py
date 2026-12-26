"""AI annotation persistence -- save/load per ROM checksum.

Stores AI-generated annotations as JSON files keyed by ROM checksum,
following the same pattern as RegionStorage.

Storage location: ~/.romiigs/ai_annotations/{md5_hex}.json
Session checkpoints: ~/.romiigs/ai_annotations/checkpoints/{session_id}.json
"""

import json
from dataclasses import dataclass, field
from datetime import datetime, timezone
from pathlib import Path
from typing import Optional, TYPE_CHECKING

if TYPE_CHECKING:
    from .ai_annotation import SessionCheckpoint, AnnotationResult

_FORMAT_VERSION = 1


@dataclass
class StoredAnnotationSet:
    """A set of AI-generated annotations for a ROM."""

    rom_checksum: str
    rom_name: str = ""
    annotations: dict[int, str] = field(default_factory=dict)  # address -> comment
    section_headers: dict[int, str] = field(
        default_factory=dict
    )  # address -> section title
    file_headers: dict[str, str] = field(
        default_factory=dict
    )  # component_name -> file-level doc
    block_summaries: dict[int, str] = field(
        default_factory=dict
    )  # start_addr -> summary
    function_descriptions: dict[int, str] = field(
        default_factory=dict
    )  # entry_addr -> desc
    model_used: str = ""
    total_tokens: int = 0
    code_hashes: dict[str, str] = field(
        default_factory=dict
    )  # hash -> annotated_version
    user_accepted: set[int] = field(default_factory=set)  # addresses user has accepted
    user_rejected: set[int] = field(default_factory=set)  # addresses user has rejected
    user_edited: dict[int, str] = field(
        default_factory=dict
    )  # address -> user's edit


class AnnotationStore:
    """Persists AI annotations as JSON, keyed by ROM checksum."""

    def __init__(self, base_dir: Optional[Path] = None):
        if base_dir is None:
            base_dir = Path.home() / ".romiigs" / "ai_annotations"
        self._base_dir = base_dir

    def save(
        self,
        rom_checksum: str,
        annotation_set: StoredAnnotationSet,
    ) -> Path:
        """Save annotations for a ROM.

        Args:
            rom_checksum: MD5 hex digest of the ROM.
            annotation_set: The annotation data to save.

        Returns:
            Path to the saved file.
        """
        self._base_dir.mkdir(parents=True, exist_ok=True)
        path = self._path_for(rom_checksum)

        # Convert to JSON-serializable format
        data = {
            "format_version": _FORMAT_VERSION,
            "rom_checksum": annotation_set.rom_checksum,
            "rom_name": annotation_set.rom_name,
            "created": datetime.now(timezone.utc).isoformat(),
            "modified": datetime.now(timezone.utc).isoformat(),
            "model_used": annotation_set.model_used,
            "total_tokens": annotation_set.total_tokens,
            # Convert int keys to strings for JSON
            "annotations": {
                str(addr): comment
                for addr, comment in annotation_set.annotations.items()
            },
            "section_headers": {
                str(addr): header
                for addr, header in annotation_set.section_headers.items()
            },
            "file_headers": annotation_set.file_headers,
            "block_summaries": {
                str(addr): summary
                for addr, summary in annotation_set.block_summaries.items()
            },
            "function_descriptions": {
                str(addr): desc
                for addr, desc in annotation_set.function_descriptions.items()
            },
            "code_hashes": annotation_set.code_hashes,
            "user_feedback": {
                "accepted": [addr for addr in annotation_set.user_accepted],
                "rejected": [addr for addr in annotation_set.user_rejected],
                "edited": {
                    str(addr): text
                    for addr, text in annotation_set.user_edited.items()
                },
            },
        }

        # Preserve created timestamp if file exists
        if path.exists():
            try:
                with open(path, "r", encoding="utf-8") as f:
                    existing = json.load(f)
                    if "created" in existing:
                        data["created"] = existing["created"]
            except (json.JSONDecodeError, KeyError):
                pass

        with open(path, "w", encoding="utf-8") as f:
            json.dump(data, f, indent=2)

        return path

    def load(self, rom_checksum: str) -> Optional[StoredAnnotationSet]:
        """Load previously saved annotations.

        Args:
            rom_checksum: MD5 hex digest of the ROM.

        Returns:
            StoredAnnotationSet if found, None otherwise.
        """
        path = self._path_for(rom_checksum)
        if not path.exists():
            return None

        try:
            with open(path, "r", encoding="utf-8") as f:
                data = json.load(f)
        except (json.JSONDecodeError, OSError):
            return None

        # Convert string keys back to ints
        annotations = {
            int(addr): comment
            for addr, comment in data.get("annotations", {}).items()
        }
        section_headers = {
            int(addr): header
            for addr, header in data.get("section_headers", {}).items()
        }
        file_headers = data.get("file_headers", {})
        block_summaries = {
            int(addr): summary
            for addr, summary in data.get("block_summaries", {}).items()
        }
        function_descriptions = {
            int(addr): desc
            for addr, desc in data.get("function_descriptions", {}).items()
        }

        # User feedback
        feedback = data.get("user_feedback", {})
        user_accepted = set(feedback.get("accepted", []))
        user_rejected = set(feedback.get("rejected", []))
        user_edited = {
            int(addr): text for addr, text in feedback.get("edited", {}).items()
        }

        return StoredAnnotationSet(
            rom_checksum=data.get("rom_checksum", rom_checksum),
            rom_name=data.get("rom_name", ""),
            annotations=annotations,
            section_headers=section_headers,
            file_headers=file_headers,
            block_summaries=block_summaries,
            function_descriptions=function_descriptions,
            model_used=data.get("model_used", ""),
            total_tokens=data.get("total_tokens", 0),
            code_hashes=data.get("code_hashes", {}),
            user_accepted=user_accepted,
            user_rejected=user_rejected,
            user_edited=user_edited,
        )

    def has_saved(self, rom_checksum: str) -> bool:
        """Check if saved annotations exist.

        Args:
            rom_checksum: MD5 hex digest of the ROM.

        Returns:
            True if annotations file exists.
        """
        return self._path_for(rom_checksum).exists()

    def update_user_feedback(
        self,
        rom_checksum: str,
        accepted: Optional[set[int]] = None,
        rejected: Optional[set[int]] = None,
        edited: Optional[dict[int, str]] = None,
    ) -> bool:
        """Update user feedback on annotations without full resave.

        Args:
            rom_checksum: MD5 hex digest of the ROM.
            accepted: Set of addresses user has accepted.
            rejected: Set of addresses user has rejected.
            edited: Dict of addresses to user-edited comment text.

        Returns:
            True if update succeeded, False if no saved annotations exist.
        """
        annotation_set = self.load(rom_checksum)
        if annotation_set is None:
            return False

        if accepted is not None:
            annotation_set.user_accepted.update(accepted)
        if rejected is not None:
            annotation_set.user_rejected.update(rejected)
        if edited is not None:
            annotation_set.user_edited.update(edited)

        self.save(rom_checksum, annotation_set)
        return True

    def get_code_hash(self, rom_checksum: str, block_hash: str) -> Optional[str]:
        """Check if a code block has already been annotated.

        Args:
            rom_checksum: MD5 hex digest of the ROM.
            block_hash: Hash of the code block bytes.

        Returns:
            Annotation version string if cached, None otherwise.
        """
        annotation_set = self.load(rom_checksum)
        if annotation_set is None:
            return None
        return annotation_set.code_hashes.get(block_hash)

    def get_cached_annotations(
        self,
        rom_checksum: str,
        start_address: int,
        end_address: int,
    ) -> Optional[dict[int, str]]:
        """Get cached annotations for an address range.

        Args:
            rom_checksum: MD5 hex digest of the ROM.
            start_address: Start of range to retrieve.
            end_address: End of range to retrieve.

        Returns:
            Dict of address -> comment if cached, None otherwise.
        """
        annotation_set = self.load(rom_checksum)
        if annotation_set is None:
            return None

        cached = {}
        for addr, comment in annotation_set.annotations.items():
            if start_address <= addr < end_address:
                cached[addr] = comment

        return cached if cached else None

    def cache_block_annotations(
        self,
        rom_checksum: str,
        block_hash: str,
        annotations: dict[int, str],
        model_version: str = "1.0",
    ) -> bool:
        """Cache annotations for a code block by its hash.

        Args:
            rom_checksum: MD5 hex digest of the ROM.
            block_hash: Hash of the code block bytes.
            annotations: Dict of address -> comment to cache.
            model_version: Version string for cache invalidation.

        Returns:
            True if cached successfully.
        """
        annotation_set = self.load(rom_checksum)
        if annotation_set is None:
            annotation_set = StoredAnnotationSet(rom_checksum=rom_checksum)

        # Update annotations
        annotation_set.annotations.update(annotations)

        # Record the block hash with version
        annotation_set.code_hashes[block_hash] = model_version

        self.save(rom_checksum, annotation_set)
        return True

    def is_block_cached(
        self,
        rom_checksum: str,
        block_hash: str,
        model_version: str = "1.0",
    ) -> bool:
        """Check if a code block is already cached with current model version.

        Args:
            rom_checksum: MD5 hex digest of the ROM.
            block_hash: Hash of the code block bytes.
            model_version: Required version (older versions are invalidated).

        Returns:
            True if block is cached with matching or newer version.
        """
        cached_version = self.get_code_hash(rom_checksum, block_hash)
        if cached_version is None:
            return False

        # Simple version comparison (could be made more sophisticated)
        return cached_version >= model_version

    def _path_for(self, rom_checksum: str) -> Path:
        """Get the file path for a ROM checksum."""
        return self._base_dir / f"{rom_checksum}.json"

    # -------------------------------------------------------------------------
    # Bank-Level Annotation Storage
    # -------------------------------------------------------------------------
    # Annotations stored by bank checksum with relative offsets (0x0000-0xFFFF).
    # This allows annotation reuse across ROMs that share identical banks.

    def _bank_dir(self) -> Path:
        """Get directory for bank-level annotations."""
        return self._base_dir / "banks"

    def _bank_path(self, bank_checksum: str) -> Path:
        """Get the file path for a bank checksum."""
        return self._bank_dir() / f"bank_{bank_checksum}.json"

    def save_bank(
        self,
        bank_checksum: str,
        bank_id: int,
        base_address: int,
        annotations: dict[int, str],
        section_headers: Optional[dict[int, str]] = None,
        model_used: str = "",
    ) -> Path:
        """Save annotations for a bank using relative offsets.

        Annotations are stored with bank-relative offsets (0x0000-0xFFFF)
        so they can be applied to any ROM containing this bank.

        Args:
            bank_checksum: MD5 hex digest of the bank data.
            bank_id: Bank ID (e.g., 0xFC, 0xFD, 0xFE, 0xFF).
            base_address: Absolute base address of bank (e.g., 0xFF0000).
            annotations: Dict of absolute address -> comment.
            section_headers: Optional dict of absolute address -> header.
            model_used: Model name for provenance.

        Returns:
            Path to the saved file.
        """
        self._bank_dir().mkdir(parents=True, exist_ok=True)
        path = self._bank_path(bank_checksum)

        # Convert absolute addresses to bank-relative offsets
        relative_annotations = {}
        for addr, comment in annotations.items():
            offset = addr - base_address
            if 0 <= offset < 0x10000:  # Within 64KB bank
                relative_annotations[offset] = comment

        relative_headers = {}
        if section_headers:
            for addr, header in section_headers.items():
                offset = addr - base_address
                if 0 <= offset < 0x10000:
                    relative_headers[offset] = header

        # Load existing if present to merge
        existing_data = {}
        if path.exists():
            try:
                with open(path, "r", encoding="utf-8") as f:
                    existing_data = json.load(f)
            except (json.JSONDecodeError, OSError):
                pass

        # Merge with existing annotations
        existing_annotations = {
            int(k): v for k, v in existing_data.get("annotations", {}).items()
        }
        existing_annotations.update(relative_annotations)

        existing_section_headers = {
            int(k): v for k, v in existing_data.get("section_headers", {}).items()
        }
        existing_section_headers.update(relative_headers)

        data = {
            "format_version": _FORMAT_VERSION,
            "bank_checksum": bank_checksum,
            "bank_id": bank_id,
            "created": existing_data.get("created", datetime.now(timezone.utc).isoformat()),
            "modified": datetime.now(timezone.utc).isoformat(),
            "model_used": model_used or existing_data.get("model_used", ""),
            "annotations": {
                str(offset): comment
                for offset, comment in existing_annotations.items()
            },
            "section_headers": {
                str(offset): header
                for offset, header in existing_section_headers.items()
            },
        }

        with open(path, "w", encoding="utf-8") as f:
            json.dump(data, f, indent=2)

        return path

    def load_bank(
        self,
        bank_checksum: str,
        base_address: int,
    ) -> Optional[dict[int, str]]:
        """Load annotations for a bank, translated to absolute addresses.

        Args:
            bank_checksum: MD5 hex digest of the bank data.
            base_address: Absolute base address to translate offsets to.

        Returns:
            Dict of absolute address -> comment if found, None otherwise.
        """
        path = self._bank_path(bank_checksum)
        if not path.exists():
            return None

        try:
            with open(path, "r", encoding="utf-8") as f:
                data = json.load(f)
        except (json.JSONDecodeError, OSError):
            return None

        # Convert relative offsets to absolute addresses
        annotations = {}
        for offset_str, comment in data.get("annotations", {}).items():
            offset = int(offset_str)
            absolute_addr = base_address + offset
            annotations[absolute_addr] = comment

        return annotations if annotations else None

    def load_bank_headers(
        self,
        bank_checksum: str,
        base_address: int,
    ) -> Optional[dict[int, str]]:
        """Load section headers for a bank, translated to absolute addresses.

        Args:
            bank_checksum: MD5 hex digest of the bank data.
            base_address: Absolute base address to translate offsets to.

        Returns:
            Dict of absolute address -> header if found, None otherwise.
        """
        path = self._bank_path(bank_checksum)
        if not path.exists():
            return None

        try:
            with open(path, "r", encoding="utf-8") as f:
                data = json.load(f)
        except (json.JSONDecodeError, OSError):
            return None

        # Convert relative offsets to absolute addresses
        headers = {}
        for offset_str, header in data.get("section_headers", {}).items():
            offset = int(offset_str)
            absolute_addr = base_address + offset
            headers[absolute_addr] = header

        return headers if headers else None

    def has_bank_saved(self, bank_checksum: str) -> bool:
        """Check if saved annotations exist for a bank.

        Args:
            bank_checksum: MD5 hex digest of the bank data.

        Returns:
            True if bank annotations file exists.
        """
        return self._bank_path(bank_checksum).exists()

    def get_bank_annotation_count(self, bank_checksum: str) -> int:
        """Get the number of annotations saved for a bank.

        Args:
            bank_checksum: MD5 hex digest of the bank data.

        Returns:
            Number of annotations, 0 if not found.
        """
        path = self._bank_path(bank_checksum)
        if not path.exists():
            return 0

        try:
            with open(path, "r", encoding="utf-8") as f:
                data = json.load(f)
            return len(data.get("annotations", {}))
        except (json.JSONDecodeError, OSError):
            return 0

    def list_bank_annotations(self) -> list[dict]:
        """List all saved bank annotations.

        Returns:
            List of dicts with bank_checksum, bank_id, annotation_count, modified.
        """
        bank_dir = self._bank_dir()
        if not bank_dir.exists():
            return []

        results = []
        for path in bank_dir.glob("bank_*.json"):
            try:
                with open(path, "r", encoding="utf-8") as f:
                    data = json.load(f)
                results.append({
                    "bank_checksum": data.get("bank_checksum", path.stem[5:]),
                    "bank_id": data.get("bank_id", 0),
                    "annotation_count": len(data.get("annotations", {})),
                    "modified": data.get("modified", ""),
                    "model_used": data.get("model_used", ""),
                })
            except (json.JSONDecodeError, OSError):
                continue

        return sorted(results, key=lambda x: x.get("modified", ""), reverse=True)

    # -------------------------------------------------------------------------
    # Session Checkpoint Storage
    # -------------------------------------------------------------------------

    def _checkpoint_dir(self) -> Path:
        """Get directory for session checkpoints."""
        return self._base_dir / "checkpoints"

    def _checkpoint_path(self, session_id: str) -> Path:
        """Get the file path for a checkpoint."""
        return self._checkpoint_dir() / f"{session_id}.json"

    def save_checkpoint(self, checkpoint: "SessionCheckpoint") -> Path:
        """Save a session checkpoint.

        Args:
            checkpoint: The checkpoint to save.

        Returns:
            Path to the saved checkpoint file.
        """
        from .ai_annotation import SessionCheckpoint, AnnotationResult

        self._checkpoint_dir().mkdir(parents=True, exist_ok=True)
        path = self._checkpoint_path(checkpoint.session_id)

        # Serialize results
        serialized_results = []
        for result in checkpoint.results:
            serialized_results.append({
                "start_address": result.start_address,
                "end_address": result.end_address,
                "annotations": {str(a): c for a, c in result.annotations.items()},
                "instructions": {str(a): i for a, i in result.instructions.items()},
                "section_headers": {str(a): h for a, h in result.section_headers.items()},
                "file_header": result.file_header,
                "block_summary": result.block_summary,
                "function_desc": result.function_desc,
                "confidence": result.confidence,
                "model_used": result.model_used,
                "tokens_used": result.tokens_used,
                # Serialize validation issues
                "validation_issues": [
                    {
                        "address": issue.address,
                        "issue_type": issue.issue_type,
                        "severity": issue.severity,
                        "message": issue.message,
                        "suggestion": issue.suggestion,
                    }
                    for issue in result.validation_issues
                ],
            })

        data = {
            "format_version": _FORMAT_VERSION,
            "session_id": checkpoint.session_id,
            "rom_checksum": checkpoint.rom_checksum,
            "start_address": checkpoint.start_address,
            "end_address": checkpoint.end_address,
            "component_name": checkpoint.component_name,
            "model": checkpoint.model,
            "chunks": checkpoint.chunks,  # list of [start, end] tuples
            "completed_indices": list(checkpoint.completed_indices),
            "results": serialized_results,
            "timestamp": checkpoint.timestamp or datetime.now(timezone.utc).isoformat(),
            "status": checkpoint.status,
        }

        with open(path, "w", encoding="utf-8") as f:
            json.dump(data, f, indent=2)

        return path

    def load_checkpoint(self, session_id: str) -> "Optional[SessionCheckpoint]":
        """Load a session checkpoint.

        Args:
            session_id: The session ID to load.

        Returns:
            SessionCheckpoint if found, None otherwise.
        """
        from .ai_annotation import SessionCheckpoint, AnnotationResult

        path = self._checkpoint_path(session_id)
        if not path.exists():
            return None

        try:
            with open(path, "r", encoding="utf-8") as f:
                data = json.load(f)
        except (json.JSONDecodeError, OSError):
            return None

        # Deserialize results
        results = []
        for r in data.get("results", []):
            # Deserialize validation issues
            from .ai_semantic_validator import ValidationIssue
            validation_issues = []
            for issue_data in r.get("validation_issues", []):
                validation_issues.append(ValidationIssue(
                    address=issue_data.get("address", 0),
                    issue_type=issue_data.get("issue_type", ""),
                    severity=issue_data.get("severity", "info"),
                    message=issue_data.get("message", ""),
                    suggestion=issue_data.get("suggestion", ""),
                ))

            results.append(AnnotationResult(
                start_address=r["start_address"],
                end_address=r["end_address"],
                annotations={int(a): c for a, c in r.get("annotations", {}).items()},
                instructions={int(a): i for a, i in r.get("instructions", {}).items()},
                section_headers={int(a): h for a, h in r.get("section_headers", {}).items()},
                file_header=r.get("file_header", ""),
                block_summary=r.get("block_summary", ""),
                function_desc=r.get("function_desc", ""),
                confidence=r.get("confidence", 0.0),
                model_used=r.get("model_used", ""),
                tokens_used=r.get("tokens_used", 0),
                validation_issues=validation_issues,
            ))

        return SessionCheckpoint(
            session_id=data["session_id"],
            rom_checksum=data["rom_checksum"],
            start_address=data["start_address"],
            end_address=data["end_address"],
            component_name=data.get("component_name", ""),
            model=data.get("model", ""),
            chunks=[tuple(c) for c in data.get("chunks", [])],
            completed_indices=set(data.get("completed_indices", [])),
            results=results,
            timestamp=data.get("timestamp", ""),
            status=data.get("status", "in_progress"),
        )

    def list_checkpoints(self, rom_checksum: Optional[str] = None) -> list[dict]:
        """List all available checkpoints.

        Args:
            rom_checksum: If provided, filter to only this ROM.

        Returns:
            List of checkpoint info dicts with session_id, rom_checksum,
            progress_percent, status, and timestamp.
        """
        checkpoint_dir = self._checkpoint_dir()
        if not checkpoint_dir.exists():
            return []

        checkpoints = []
        for path in checkpoint_dir.glob("*.json"):
            try:
                with open(path, "r", encoding="utf-8") as f:
                    data = json.load(f)

                if rom_checksum and data.get("rom_checksum") != rom_checksum:
                    continue

                total = len(data.get("chunks", []))
                completed = len(data.get("completed_indices", []))
                progress = 100.0 * completed / total if total > 0 else 0.0

                checkpoints.append({
                    "session_id": data.get("session_id", path.stem),
                    "rom_checksum": data.get("rom_checksum", ""),
                    "start_address": data.get("start_address", 0),
                    "end_address": data.get("end_address", 0),
                    "component_name": data.get("component_name", ""),
                    "progress_percent": progress,
                    "completed_chunks": completed,
                    "total_chunks": total,
                    "status": data.get("status", "unknown"),
                    "timestamp": data.get("timestamp", ""),
                })
            except (json.JSONDecodeError, OSError, KeyError):
                continue

        # Sort by timestamp, most recent first
        checkpoints.sort(key=lambda c: c["timestamp"], reverse=True)
        return checkpoints

    def delete_checkpoint(self, session_id: str) -> bool:
        """Delete a session checkpoint.

        Args:
            session_id: The session ID to delete.

        Returns:
            True if deleted, False if not found.
        """
        path = self._checkpoint_path(session_id)
        if path.exists():
            path.unlink()
            return True
        return False
