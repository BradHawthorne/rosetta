"""ROM Explorer — Apple IIgs ROM archaeology, editing, and validation tool."""

from importlib.metadata import PackageNotFoundError, version as _pkg_version

try:
    __version__ = _pkg_version("romiigs")
except PackageNotFoundError:
    # Fallback when running from a source checkout that was never
    # `pip install`ed (e.g., `python -m romiigs` from the repo root).
    # Keep in sync with pyproject.toml as a last resort.
    __version__ = "2.0.0+src"

# Back-compat shim: older code imported `__rosetta_version__`.  romiigs
# has its own release cycle independent of the C++ toolchain, so both
# names now resolve to the Python package version.
__rosetta_version__ = __version__

__author__ = "Rosetta Team"
