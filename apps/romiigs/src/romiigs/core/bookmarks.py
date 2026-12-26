"""User bookmarks and annotations for ROM Explorer.

Provides persistent bookmarks and user comments per ROM:
- Bookmarks at specific addresses
- User annotations/comments
- Bookmark categories/colors
- Export/import support

Storage: ~/.romiigs/bookmarks/{rom_checksum}.json
"""

import json
from dataclasses import dataclass, field, asdict
from datetime import datetime
from enum import Enum
from pathlib import Path
from typing import Optional

from .logging_config import get_logger

logger = get_logger(__name__)


class BookmarkColor(Enum):
    """Predefined bookmark colors."""
    RED = "#FF6B6B"
    ORANGE = "#FFA94D"
    YELLOW = "#FFE066"
    GREEN = "#69DB7C"
    BLUE = "#74C0FC"
    PURPLE = "#DA77F2"
    GRAY = "#ADB5BD"


@dataclass
class Bookmark:
    """A user bookmark at a ROM address."""
    address: int
    name: str = ""
    description: str = ""
    color: str = BookmarkColor.BLUE.value
    category: str = ""
    created: str = field(default_factory=lambda: datetime.now().isoformat())

    def to_dict(self) -> dict:
        """Convert to JSON-serializable dict."""
        return asdict(self)

    @classmethod
    def from_dict(cls, data: dict) -> "Bookmark":
        """Create from dict."""
        return cls(**data)


@dataclass
class UserAnnotation:
    """A user-added annotation/comment."""
    address: int
    comment: str
    created: str = field(default_factory=lambda: datetime.now().isoformat())
    modified: str = ""

    def to_dict(self) -> dict:
        """Convert to JSON-serializable dict."""
        return asdict(self)

    @classmethod
    def from_dict(cls, data: dict) -> "UserAnnotation":
        """Create from dict."""
        return cls(**data)


@dataclass
class BookmarkStore:
    """Collection of bookmarks and annotations for a ROM."""
    rom_checksum: str
    rom_name: str = ""
    bookmarks: dict[int, Bookmark] = field(default_factory=dict)
    annotations: dict[int, UserAnnotation] = field(default_factory=dict)
    categories: list[str] = field(default_factory=lambda: ["Default", "Important", "Bug", "Todo"])

    def add_bookmark(
        self,
        address: int,
        name: str = "",
        description: str = "",
        color: str = BookmarkColor.BLUE.value,
        category: str = "",
    ) -> Bookmark:
        """Add or update a bookmark.

        Args:
            address: ROM address to bookmark.
            name: Bookmark name/label.
            description: Optional description.
            color: Color hex code.
            category: Category name.

        Returns:
            The created/updated Bookmark.
        """
        bookmark = Bookmark(
            address=address,
            name=name or f"Bookmark ${address:06X}",
            description=description,
            color=color,
            category=category,
        )
        self.bookmarks[address] = bookmark
        logger.debug("Added bookmark at $%06X: %s", address, name)
        return bookmark

    def remove_bookmark(self, address: int) -> bool:
        """Remove a bookmark.

        Args:
            address: Address of bookmark to remove.

        Returns:
            True if bookmark was removed, False if not found.
        """
        if address in self.bookmarks:
            del self.bookmarks[address]
            logger.debug("Removed bookmark at $%06X", address)
            return True
        return False

    def get_bookmark(self, address: int) -> Optional[Bookmark]:
        """Get bookmark at address."""
        return self.bookmarks.get(address)

    def has_bookmark(self, address: int) -> bool:
        """Check if address has a bookmark."""
        return address in self.bookmarks

    def get_bookmarks_in_range(self, start: int, end: int) -> list[Bookmark]:
        """Get all bookmarks in an address range."""
        return [
            bm for addr, bm in self.bookmarks.items()
            if start <= addr < end
        ]

    def get_bookmarks_by_category(self, category: str) -> list[Bookmark]:
        """Get all bookmarks in a category."""
        return [bm for bm in self.bookmarks.values() if bm.category == category]

    def add_annotation(self, address: int, comment: str) -> UserAnnotation:
        """Add or update a user annotation.

        Args:
            address: ROM address.
            comment: Annotation text.

        Returns:
            The created/updated UserAnnotation.
        """
        if address in self.annotations:
            # Update existing
            ann = self.annotations[address]
            ann.comment = comment
            ann.modified = datetime.now().isoformat()
        else:
            # Create new
            ann = UserAnnotation(address=address, comment=comment)
            self.annotations[address] = ann

        logger.debug("Added annotation at $%06X", address)
        return ann

    def remove_annotation(self, address: int) -> bool:
        """Remove an annotation.

        Args:
            address: Address of annotation to remove.

        Returns:
            True if removed, False if not found.
        """
        if address in self.annotations:
            del self.annotations[address]
            logger.debug("Removed annotation at $%06X", address)
            return True
        return False

    def get_annotation(self, address: int) -> Optional[UserAnnotation]:
        """Get annotation at address."""
        return self.annotations.get(address)

    def has_annotation(self, address: int) -> bool:
        """Check if address has an annotation."""
        return address in self.annotations

    def get_annotations_in_range(self, start: int, end: int) -> list[UserAnnotation]:
        """Get all annotations in an address range."""
        return [
            ann for addr, ann in self.annotations.items()
            if start <= addr < end
        ]

    def add_category(self, category: str) -> None:
        """Add a bookmark category."""
        if category not in self.categories:
            self.categories.append(category)

    def remove_category(self, category: str) -> None:
        """Remove a bookmark category."""
        if category in self.categories:
            self.categories.remove(category)
            # Remove category from bookmarks
            for bm in self.bookmarks.values():
                if bm.category == category:
                    bm.category = ""

    def to_dict(self) -> dict:
        """Convert to JSON-serializable dict."""
        return {
            "rom_checksum": self.rom_checksum,
            "rom_name": self.rom_name,
            "bookmarks": {
                str(addr): bm.to_dict()
                for addr, bm in self.bookmarks.items()
            },
            "annotations": {
                str(addr): ann.to_dict()
                for addr, ann in self.annotations.items()
            },
            "categories": self.categories,
        }

    @classmethod
    def from_dict(cls, data: dict) -> "BookmarkStore":
        """Create from dict."""
        store = cls(
            rom_checksum=data.get("rom_checksum", ""),
            rom_name=data.get("rom_name", ""),
            categories=data.get("categories", ["Default", "Important", "Bug", "Todo"]),
        )

        # Load bookmarks
        for addr_str, bm_data in data.get("bookmarks", {}).items():
            addr = int(addr_str)
            bm_data["address"] = addr  # Ensure address is set
            store.bookmarks[addr] = Bookmark.from_dict(bm_data)

        # Load annotations
        for addr_str, ann_data in data.get("annotations", {}).items():
            addr = int(addr_str)
            ann_data["address"] = addr
            store.annotations[addr] = UserAnnotation.from_dict(ann_data)

        return store


class BookmarkManager:
    """Manages bookmark storage and persistence."""

    # Storage directory
    STORAGE_DIR = Path.home() / ".romiigs" / "bookmarks"

    def __init__(self):
        """Initialize the bookmark manager."""
        self.STORAGE_DIR.mkdir(parents=True, exist_ok=True)
        self._cache: dict[str, BookmarkStore] = {}

    def _get_path(self, rom_checksum: str) -> Path:
        """Get the storage path for a ROM's bookmarks."""
        return self.STORAGE_DIR / f"{rom_checksum}.json"

    def load(self, rom_checksum: str, rom_name: str = "") -> BookmarkStore:
        """Load bookmarks for a ROM.

        Args:
            rom_checksum: ROM MD5 checksum.
            rom_name: ROM name (for display).

        Returns:
            BookmarkStore for the ROM.
        """
        # Check cache
        if rom_checksum in self._cache:
            return self._cache[rom_checksum]

        # Try to load from file
        path = self._get_path(rom_checksum)
        if path.exists():
            try:
                data = json.loads(path.read_text(encoding="utf-8"))
                store = BookmarkStore.from_dict(data)
                logger.info(
                    "Loaded %d bookmarks, %d annotations for ROM %s",
                    len(store.bookmarks), len(store.annotations), rom_checksum[:8]
                )
            except Exception as e:
                logger.error("Failed to load bookmarks: %s", e)
                store = BookmarkStore(rom_checksum=rom_checksum, rom_name=rom_name)
        else:
            store = BookmarkStore(rom_checksum=rom_checksum, rom_name=rom_name)

        self._cache[rom_checksum] = store
        return store

    def save(self, store: BookmarkStore) -> Path:
        """Save bookmarks to disk.

        Args:
            store: BookmarkStore to save.

        Returns:
            Path where bookmarks were saved.
        """
        path = self._get_path(store.rom_checksum)
        try:
            path.write_text(
                json.dumps(store.to_dict(), indent=2),
                encoding="utf-8"
            )
            logger.info(
                "Saved %d bookmarks, %d annotations for ROM %s",
                len(store.bookmarks), len(store.annotations),
                store.rom_checksum[:8]
            )
        except Exception as e:
            logger.error("Failed to save bookmarks: %s", e)
            raise

        return path

    def has_bookmarks(self, rom_checksum: str) -> bool:
        """Check if a ROM has saved bookmarks."""
        return self._get_path(rom_checksum).exists()

    def delete_bookmarks(self, rom_checksum: str) -> bool:
        """Delete all bookmarks for a ROM.

        Args:
            rom_checksum: ROM checksum.

        Returns:
            True if deleted, False if not found.
        """
        path = self._get_path(rom_checksum)
        if path.exists():
            path.unlink()
            self._cache.pop(rom_checksum, None)
            logger.info("Deleted bookmarks for ROM %s", rom_checksum[:8])
            return True
        return False

    def export_bookmarks(self, store: BookmarkStore, path: Path) -> None:
        """Export bookmarks to a standalone JSON file.

        Args:
            store: BookmarkStore to export.
            path: Output file path.
        """
        path.write_text(
            json.dumps(store.to_dict(), indent=2),
            encoding="utf-8"
        )
        logger.info("Exported bookmarks to %s", path)

    def import_bookmarks(self, path: Path, rom_checksum: str) -> BookmarkStore:
        """Import bookmarks from a JSON file.

        Args:
            path: Input file path.
            rom_checksum: ROM to associate bookmarks with.

        Returns:
            Imported BookmarkStore.
        """
        data = json.loads(path.read_text(encoding="utf-8"))

        # Override checksum to match current ROM
        data["rom_checksum"] = rom_checksum

        store = BookmarkStore.from_dict(data)
        self._cache[rom_checksum] = store
        logger.info(
            "Imported %d bookmarks, %d annotations from %s",
            len(store.bookmarks), len(store.annotations), path
        )
        return store


# Global manager instance
_manager: Optional[BookmarkManager] = None


def get_bookmark_manager() -> BookmarkManager:
    """Get the global bookmark manager."""
    global _manager
    if _manager is None:
        _manager = BookmarkManager()
    return _manager
