"""Region map persistence — save/load per ROM checksum.

Stores serialized RegionMap objects as JSON files keyed by the ROM's
MD5 checksum prefix, enabling region analysis to persist between sessions.

Storage location: ~/.romiigs/region_maps/{md5_hex}.json
"""

import json
from datetime import datetime, timezone
from pathlib import Path
from typing import Optional

from .region_map import RegionMap


# Schema version for forward-compatibility
_FORMAT_VERSION = 1


class RegionStorage:
    """Persists RegionMap objects as JSON, keyed by ROM checksum."""

    def __init__(self, base_dir: Optional[Path] = None):
        """Initialise storage.

        Args:
            base_dir: Root directory for stored maps.
                      Defaults to ``~/.romiigs/region_maps/``.
        """
        if base_dir is None:
            base_dir = Path.home() / ".romiigs" / "region_maps"
        self._base_dir = base_dir

    @property
    def base_dir(self) -> Path:
        """Return the storage directory."""
        return self._base_dir

    # ------------------------------------------------------------------
    # Public API
    # ------------------------------------------------------------------

    def save(self, rom_checksum: str, region_map: RegionMap,
             rom_name: str = "", rom_size: int = 0) -> Path:
        """Save a region map for a ROM.

        Args:
            rom_checksum: MD5 prefix from ``RomFile.checksum``.
            region_map: The map to persist.
            rom_name: Human-readable ROM name (informational).
            rom_size: ROM size in bytes (informational).

        Returns:
            Path to the written JSON file.
        """
        self._base_dir.mkdir(parents=True, exist_ok=True)

        now = datetime.now(timezone.utc).isoformat()
        file_path = self._path_for(rom_checksum)

        # Preserve original creation timestamp on update
        created = now
        if file_path.exists():
            try:
                existing = self._read_json(file_path)
                created = existing.get("created", now)
            except (json.JSONDecodeError, OSError):
                pass

        payload = {
            "format_version": _FORMAT_VERSION,
            "rom_checksum": rom_checksum,
            "rom_name": rom_name,
            "rom_size": rom_size,
            "created": created,
            "modified": now,
            "region_map": region_map.to_dict(),
        }

        with open(file_path, "w", encoding="utf-8") as fh:
            json.dump(payload, fh, indent=2)

        return file_path

    def load(self, rom_checksum: str) -> Optional[RegionMap]:
        """Load a previously saved region map.

        Args:
            rom_checksum: MD5 prefix from ``RomFile.checksum``.

        Returns:
            The deserialised RegionMap, or ``None`` if no saved map exists.
        """
        file_path = self._path_for(rom_checksum)
        if not file_path.exists():
            return None

        try:
            data = self._read_json(file_path)
        except (json.JSONDecodeError, OSError):
            return None

        rm_data = data.get("region_map")
        if rm_data is None:
            return None

        return RegionMap.from_dict(rm_data)

    def load_metadata(self, rom_checksum: str) -> Optional[dict]:
        """Load only the envelope metadata (without deserialising the map).

        Returns a dict with keys ``rom_checksum``, ``rom_name``,
        ``rom_size``, ``created``, ``modified``, ``format_version``,
        and ``region_count``.
        """
        file_path = self._path_for(rom_checksum)
        if not file_path.exists():
            return None

        try:
            data = self._read_json(file_path)
        except (json.JSONDecodeError, OSError):
            return None

        region_count = len(data.get("region_map", {}).get("regions", []))

        return {
            "rom_checksum": data.get("rom_checksum", ""),
            "rom_name": data.get("rom_name", ""),
            "rom_size": data.get("rom_size", 0),
            "created": data.get("created", ""),
            "modified": data.get("modified", ""),
            "format_version": data.get("format_version", 0),
            "region_count": region_count,
        }

    def has_saved_map(self, rom_checksum: str) -> bool:
        """Return ``True`` if a region map exists on disk for this ROM."""
        return self._path_for(rom_checksum).exists()

    def list_saved(self) -> list[dict]:
        """List metadata for every saved region map.

        Returns:
            A list of metadata dicts (same shape as ``load_metadata``).
        """
        results: list[dict] = []
        if not self._base_dir.exists():
            return results

        for json_file in sorted(self._base_dir.glob("*.json")):
            try:
                data = self._read_json(json_file)
                region_count = len(
                    data.get("region_map", {}).get("regions", [])
                )
                results.append({
                    "rom_checksum": data.get("rom_checksum", ""),
                    "rom_name": data.get("rom_name", ""),
                    "rom_size": data.get("rom_size", 0),
                    "created": data.get("created", ""),
                    "modified": data.get("modified", ""),
                    "format_version": data.get("format_version", 0),
                    "region_count": region_count,
                })
            except (json.JSONDecodeError, OSError):
                continue

        return results

    def delete(self, rom_checksum: str) -> bool:
        """Delete a saved region map.

        Returns:
            ``True`` if the file was deleted, ``False`` if it didn't exist.
        """
        file_path = self._path_for(rom_checksum)
        if file_path.exists():
            file_path.unlink()
            return True
        return False

    # ------------------------------------------------------------------
    # Internal helpers
    # ------------------------------------------------------------------

    def _path_for(self, rom_checksum: str) -> Path:
        """Return the JSON file path for a given checksum."""
        return self._base_dir / f"{rom_checksum}.json"

    @staticmethod
    def _read_json(path: Path) -> dict:
        """Read and parse a JSON file."""
        with open(path, "r", encoding="utf-8") as fh:
            return json.load(fh)
