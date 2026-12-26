"""Shared, CWD-independent filesystem path resolution for romiigs.

The reference / documentation corpus lives at the Rosetta repo root under
``docs/``.  Resolving that root by counting ``Path(__file__).parents[N]`` is
fragile: the package is double-nested (``apps/romiigs/src/romiigs/``) and source
files live at differing depths (``core/*.py`` vs ``ui/widgets/*.py``), so any
fixed parent count is off-by-one for some callers and off-by-two for others.
That systemic miscount made the entire AI reference corpus and the docs tab load
empty in the documented launch (``cd apps/romiigs; python run.py``).

Instead we resolve the root by walking UP from a starting path until we find the
directory that contains the ``docs/api/toolbox`` marker.  This is both depth- and
CWD-independent.  Modeled on the correct app-relative computations in
``rom_definitions.py`` and ``firmware_build.py``.
"""

from pathlib import Path
from typing import Optional

# Marker that uniquely identifies the Rosetta repo root: docs/api/toolbox is the
# canonical toolbox documentation tree and always exists at the root.
_DOCS_MARKER = Path("docs") / "api" / "toolbox"


def find_repo_root(start: Optional[Path] = None) -> Optional[Path]:
    """Walk up from *start* to the directory containing ``docs/api/toolbox``.

    Args:
        start: Path to begin the upward walk from.  Defaults to this module's
            own location, which is inside the package regardless of the caller,
            so resolution never depends on the current working directory.

    Returns:
        The repo root directory, or ``None`` if the marker is not found on the
        way up (e.g. an unusual repackaged install).
    """
    if start is None:
        start = Path(__file__)
    start = start.resolve()

    # Consider *start* itself (if a directory) plus every ancestor.
    candidates = [start] if start.is_dir() else []
    candidates.extend(start.parents)
    for base in candidates:
        if (base / _DOCS_MARKER).is_dir():
            return base
    return None


def find_docs_base(start: Optional[Path] = None) -> Path:
    """Return the repo-root ``docs`` directory (CWD-independent).

    Falls back to ``<CWD>/docs`` as a last resort when the marker-based walk
    fails, so callers always receive a usable Path.
    """
    root = find_repo_root(start)
    if root is not None:
        return root / "docs"
    return (Path.cwd() / "docs").resolve()


def find_toolbox_docs(start: Optional[Path] = None) -> Path:
    """Return the repo-root ``docs/api/toolbox`` directory (CWD-independent).

    Falls back to a CWD-relative path (new or legacy layout) as a last resort.
    """
    root = find_repo_root(start)
    if root is not None:
        return root / "docs" / "api" / "toolbox"
    # CWD-relative last resort (new layout, then legacy layout).
    for rel in (Path("docs/api/toolbox"), Path("docs/toolbox")):
        if rel.exists():
            return rel.resolve()
    return Path("docs/api/toolbox")
