"""ROM Patch Engine.

Supports creating, applying, and managing ROM patches in multiple formats:
- IPS (International Patching System) - classic format, max 16MB
- BPS (Beat Patching System) - modern format with checksums
- Custom JSON format for annotated patches
"""

import logging
import json
import struct
from dataclasses import dataclass, field
from enum import Enum, auto
from pathlib import Path
from typing import List, Dict, Optional, Tuple, BinaryIO
from datetime import datetime
import hashlib

logger = logging.getLogger(__name__)


class PatchFormat(Enum):
    """Supported patch formats."""
    IPS = auto()   # International Patching System
    BPS = auto()   # Beat Patching System
    JSON = auto()  # Custom annotated format


@dataclass
class PatchRecord:
    """A single patch record (one contiguous change)."""
    offset: int
    original_data: bytes = b""
    patched_data: bytes = b""
    description: str = ""

    @property
    def size(self) -> int:
        return len(self.patched_data)

    def to_dict(self) -> dict:
        return {
            "offset": self.offset,
            "offset_hex": f"${self.offset:06X}",
            "size": self.size,
            "original": self.original_data.hex() if self.original_data else "",
            "patched": self.patched_data.hex(),
            "description": self.description,
        }

    @classmethod
    def from_dict(cls, data: dict) -> "PatchRecord":
        return cls(
            offset=data["offset"],
            original_data=bytes.fromhex(data.get("original", "")),
            patched_data=bytes.fromhex(data["patched"]),
            description=data.get("description", ""),
        )


@dataclass
class Patch:
    """A complete ROM patch."""
    name: str = "Untitled Patch"
    description: str = ""
    author: str = ""
    version: str = "1.0"
    created: str = field(default_factory=lambda: datetime.now().isoformat())

    source_rom_name: str = ""
    source_rom_size: int = 0
    source_rom_checksum: str = ""

    target_rom_name: str = ""
    target_rom_size: int = 0
    target_rom_checksum: str = ""

    records: List[PatchRecord] = field(default_factory=list)

    @property
    def total_bytes_changed(self) -> int:
        return sum(r.size for r in self.records)

    @property
    def record_count(self) -> int:
        return len(self.records)

    def add_record(self, offset: int, original: bytes, patched: bytes, description: str = ""):
        """Add a patch record."""
        self.records.append(PatchRecord(
            offset=offset,
            original_data=original,
            patched_data=patched,
            description=description,
        ))

    def to_dict(self) -> dict:
        return {
            "name": self.name,
            "description": self.description,
            "author": self.author,
            "version": self.version,
            "created": self.created,
            "source_rom": {
                "name": self.source_rom_name,
                "size": self.source_rom_size,
                "checksum": self.source_rom_checksum,
            },
            "target_rom": {
                "name": self.target_rom_name,
                "size": self.target_rom_size,
                "checksum": self.target_rom_checksum,
            },
            "statistics": {
                "record_count": self.record_count,
                "total_bytes_changed": self.total_bytes_changed,
            },
            "records": [r.to_dict() for r in self.records],
        }

    @classmethod
    def from_dict(cls, data: dict) -> "Patch":
        patch = cls(
            name=data.get("name", "Untitled"),
            description=data.get("description", ""),
            author=data.get("author", ""),
            version=data.get("version", "1.0"),
            created=data.get("created", ""),
        )

        if "source_rom" in data:
            patch.source_rom_name = data["source_rom"].get("name", "")
            patch.source_rom_size = data["source_rom"].get("size", 0)
            patch.source_rom_checksum = data["source_rom"].get("checksum", "")

        if "target_rom" in data:
            patch.target_rom_name = data["target_rom"].get("name", "")
            patch.target_rom_size = data["target_rom"].get("size", 0)
            patch.target_rom_checksum = data["target_rom"].get("checksum", "")

        for rec_data in data.get("records", []):
            patch.records.append(PatchRecord.from_dict(rec_data))

        return patch


class PatchEngine:
    """Engine for creating and applying ROM patches."""

    # IPS format constants
    IPS_HEADER = b"PATCH"
    IPS_EOF = b"EOF"
    IPS_MAX_SIZE = 16 * 1024 * 1024  # 16MB limit

    def __init__(self):
        pass

    def create_patch(
        self,
        original: bytes,
        modified: bytes,
        name: str = "ROM Patch",
        description: str = "",
        author: str = "",
    ) -> Patch:
        """Create a patch from original and modified ROM data.

        Args:
            original: Original ROM bytes
            modified: Modified ROM bytes
            name: Patch name
            description: Patch description
            author: Patch author

        Returns:
            Patch object with all differences
        """
        patch = Patch(
            name=name,
            description=description,
            author=author,
            source_rom_size=len(original),
            source_rom_checksum=hashlib.md5(original).hexdigest(),
            target_rom_size=len(modified),
            target_rom_checksum=hashlib.md5(modified).hexdigest(),
        )

        # Find all differences using a two-pointer run scan.
        #
        # Algorithm: walk once through the buffers.  When we hit a
        # mismatch, mark `start` and advance `i` past the mismatch.
        # Then keep advancing as long as the next GAP_THRESHOLD bytes
        # also contain at least one mismatch — i.e. coalesce nearby
        # diffs into a single record so we don't emit tiny fragments.
        # When we reach a stretch of GAP_THRESHOLD consecutive equal
        # bytes, close the record and resume scanning.  The previous
        # implementation tried to do this with nested while-loops
        # that desynchronized `i` on each lookahead hit, silently
        # skipping some mismatches near EOF and treating the last
        # `GAP_THRESHOLD` bytes as uncoalesceable.
        GAP_THRESHOLD = 8
        min_len = min(len(original), len(modified))
        i = 0

        while i < min_len:
            if original[i] == modified[i]:
                i += 1
                continue

            start = i
            last_diff = i
            i += 1

            # Extend the record for as long as another mismatch appears
            # within the next GAP_THRESHOLD bytes.
            while i < min_len:
                if original[i] != modified[i]:
                    last_diff = i
                    i += 1
                    continue
                # Peek forward: is there another diff within reach?
                probe_end = min(i + GAP_THRESHOLD, min_len)
                peek = i
                found = False
                while peek < probe_end:
                    if original[peek] != modified[peek]:
                        found = True
                        break
                    peek += 1
                if not found:
                    break
                # Another diff is near — include the intervening equal
                # bytes in this record so patches stay compact.
                i = peek
                last_diff = peek
                i += 1

            patch.add_record(
                offset=start,
                original=original[start:last_diff + 1],
                patched=modified[start:last_diff + 1],
            )

        # Handle size difference (modified is larger)
        if len(modified) > len(original):
            patch.add_record(
                offset=len(original),
                original=b"",
                patched=modified[len(original):],
                description="Extended data",
            )

        logger.info(
            f"Created patch with {patch.record_count} records, "
            f"{patch.total_bytes_changed} bytes changed"
        )

        return patch

    def apply_patch(self, rom_data: bytes, patch: Patch, verify: bool = True) -> bytes:
        """Apply a patch to ROM data.

        Args:
            rom_data: Original ROM bytes
            patch: Patch to apply
            verify: Verify source checksum before applying

        Returns:
            Patched ROM bytes

        Raises:
            ValueError: If verification fails or patch cannot be applied
        """
        if verify and patch.source_rom_checksum:
            actual_checksum = hashlib.md5(rom_data).hexdigest()
            if actual_checksum != patch.source_rom_checksum:
                raise ValueError(
                    f"ROM checksum mismatch. Expected {patch.source_rom_checksum}, "
                    f"got {actual_checksum}"
                )

        # Convert to bytearray for mutation
        result = bytearray(rom_data)

        # Extend if needed
        if patch.target_rom_size > len(result):
            result.extend(b'\x00' * (patch.target_rom_size - len(result)))

        # Apply each record
        for record in patch.records:
            end = record.offset + len(record.patched_data)
            if end > len(result):
                result.extend(b'\x00' * (end - len(result)))
            result[record.offset:end] = record.patched_data

        # Truncate if needed
        if patch.target_rom_size and len(result) > patch.target_rom_size:
            result = result[:patch.target_rom_size]

        logger.info(f"Applied {patch.record_count} patch records")

        return bytes(result)

    def save_ips(self, patch: Patch, path: Path) -> None:
        """Save patch in IPS format.

        IPS Format:
        - Header: "PATCH" (5 bytes)
        - Records: offset (3 bytes) + size (2 bytes) + data
        - RLE: offset (3 bytes) + 0x0000 + count (2 bytes) + byte
        - Footer: "EOF" (3 bytes)
        """
        with open(path, 'wb') as f:
            f.write(self.IPS_HEADER)

            for record in patch.records:
                if record.offset >= self.IPS_MAX_SIZE:
                    logger.warning(
                        f"Skipping record at ${record.offset:06X}: "
                        "exceeds IPS 16MB limit"
                    )
                    continue

                # Write offset (3 bytes, big-endian)
                f.write(struct.pack('>I', record.offset)[1:4])

                # Check for RLE opportunity
                if len(record.patched_data) >= 3:
                    first_byte = record.patched_data[0]
                    if all(b == first_byte for b in record.patched_data):
                        # RLE encoding
                        f.write(b'\x00\x00')  # Size = 0 indicates RLE
                        f.write(struct.pack('>H', len(record.patched_data)))
                        f.write(bytes([first_byte]))
                        continue

                # Regular encoding
                size = len(record.patched_data)
                if size > 0xFFFF:
                    # Split large records
                    for chunk_start in range(0, size, 0xFFFF):
                        chunk = record.patched_data[chunk_start:chunk_start + 0xFFFF]
                        chunk_offset = record.offset + chunk_start

                        if chunk_start > 0:
                            f.write(struct.pack('>I', chunk_offset)[1:4])

                        f.write(struct.pack('>H', len(chunk)))
                        f.write(chunk)
                else:
                    f.write(struct.pack('>H', size))
                    f.write(record.patched_data)

            f.write(self.IPS_EOF)

        logger.info(f"Saved IPS patch to {path}")

    def load_ips(self, path: Path) -> Patch:
        """Load patch from IPS format."""
        patch = Patch(name=path.stem)

        with open(path, 'rb') as f:
            # Verify header
            header = f.read(5)
            if header != self.IPS_HEADER:
                raise ValueError("Invalid IPS file: missing PATCH header")

            while True:
                # Read offset (3 bytes)
                offset_bytes = f.read(3)
                if offset_bytes == self.IPS_EOF or len(offset_bytes) < 3:
                    break

                offset = struct.unpack('>I', b'\x00' + offset_bytes)[0]

                # Read size (2 bytes)
                size_bytes = f.read(2)
                size = struct.unpack('>H', size_bytes)[0]

                if size == 0:
                    # RLE encoded
                    rle_size = struct.unpack('>H', f.read(2))[0]
                    rle_byte = f.read(1)
                    data = rle_byte * rle_size
                else:
                    data = f.read(size)

                patch.add_record(offset=offset, original=b"", patched=data)

        logger.info(f"Loaded IPS patch with {patch.record_count} records")
        return patch

    def save_json(self, patch: Patch, path: Path) -> None:
        """Save patch in annotated JSON format."""
        with open(path, 'w', encoding='utf-8') as f:
            json.dump(patch.to_dict(), f, indent=2)

        logger.info(f"Saved JSON patch to {path}")

    def load_json(self, path: Path) -> Patch:
        """Load patch from JSON format."""
        with open(path, 'r', encoding='utf-8') as f:
            data = json.load(f)

        patch = Patch.from_dict(data)
        logger.info(f"Loaded JSON patch with {patch.record_count} records")
        return patch

    def save_patch(self, patch: Patch, path: Path, format: PatchFormat = None) -> None:
        """Save patch in the specified format.

        Args:
            patch: Patch to save
            path: Output file path
            format: Output format (auto-detected from extension if None)
        """
        if format is None:
            ext = path.suffix.lower()
            if ext == '.ips':
                format = PatchFormat.IPS
            elif ext == '.json':
                format = PatchFormat.JSON
            else:
                format = PatchFormat.JSON  # Default

        if format == PatchFormat.IPS:
            self.save_ips(patch, path)
        elif format == PatchFormat.JSON:
            self.save_json(patch, path)
        else:
            raise ValueError(f"Unsupported format: {format}")

    def load_patch(self, path: Path) -> Patch:
        """Load patch from file (format auto-detected).

        Args:
            path: Patch file path

        Returns:
            Loaded Patch object
        """
        ext = path.suffix.lower()

        if ext == '.ips':
            return self.load_ips(path)
        elif ext == '.json':
            return self.load_json(path)
        else:
            # Try to detect by content
            with open(path, 'rb') as f:
                header = f.read(5)

            if header == self.IPS_HEADER:
                return self.load_ips(path)
            else:
                return self.load_json(path)

    def generate_report(self, patch: Patch) -> str:
        """Generate a human-readable patch report."""
        lines = [
            f"Patch Report: {patch.name}",
            "=" * 60,
            "",
            f"Description: {patch.description or 'None'}",
            f"Author: {patch.author or 'Unknown'}",
            f"Version: {patch.version}",
            f"Created: {patch.created}",
            "",
            "Source ROM:",
            f"  Name: {patch.source_rom_name or 'Unknown'}",
            f"  Size: {patch.source_rom_size:,} bytes",
            f"  Checksum: {patch.source_rom_checksum or 'Not recorded'}",
            "",
            "Target ROM:",
            f"  Name: {patch.target_rom_name or 'Unknown'}",
            f"  Size: {patch.target_rom_size:,} bytes",
            f"  Checksum: {patch.target_rom_checksum or 'Not recorded'}",
            "",
            "Statistics:",
            f"  Records: {patch.record_count}",
            f"  Bytes Changed: {patch.total_bytes_changed:,}",
            "",
            "Records:",
            "-" * 60,
        ]

        for i, record in enumerate(patch.records[:50], 1):
            lines.append(
                f"{i:3}. ${record.offset:06X}: {record.size} bytes"
                + (f" - {record.description}" if record.description else "")
            )
            if len(record.patched_data) <= 16:
                lines.append(f"     Data: {record.patched_data.hex()}")

        if len(patch.records) > 50:
            lines.append(f"     ... and {len(patch.records) - 50} more records")

        return "\n".join(lines)


def create_patch_from_files(
    original_path: Path,
    modified_path: Path,
    name: str = None,
) -> Patch:
    """Convenience function to create a patch from two ROM files."""
    original = original_path.read_bytes()
    modified = modified_path.read_bytes()

    engine = PatchEngine()
    patch = engine.create_patch(
        original,
        modified,
        name=name or f"Patch for {modified_path.name}",
    )
    patch.source_rom_name = original_path.name
    patch.target_rom_name = modified_path.name

    return patch
