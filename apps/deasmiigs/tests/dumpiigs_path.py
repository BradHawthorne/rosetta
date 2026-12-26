"""Locate dumpiigs next to an asmiigs binary, on every generator layout.

Single-config generators (Makefiles, Ninja, MinGW) put both tools straight in
their target directory: <build>/apps/asmiigs/asmiigs and
<build>/apps/dumpiigs/dumpiigs.  Multi-config generators (Visual Studio) add a
configuration directory: <build>/apps/asmiigs/Release/asmiigs.exe and
<build>/apps/dumpiigs/Release/dumpiigs.exe.  Tests that derived the dumpiigs
path from the asmiigs path assumed the first layout and looked in
<build>/apps/asmiigs/dumpiigs/ on MSVC.
"""
import os

_CONFIGS = ("debug", "release", "minsizerel", "relwithdebinfo")
_SPELLINGS = {
    "debug": ("Debug",),
    "release": ("Release",),
    "minsizerel": ("MinSizeRel",),
    "relwithdebinfo": ("RelWithDebInfo",),
}


def find_dumpiigs(asmiigs):
    """Return the dumpiigs built beside *asmiigs* (the first existing candidate,
    or the legacy single-config path when none exists)."""
    asm = os.path.abspath(asmiigs)
    name = os.path.basename(asm).replace("asmiigs", "dumpiigs")
    tool_dir = os.path.dirname(asm)
    cands = []
    if os.path.basename(tool_dir).lower() in _CONFIGS:
        config = os.path.basename(tool_dir)
        apps = os.path.dirname(os.path.dirname(tool_dir))
        cands.append(os.path.join(apps, "dumpiigs", config, name))
    else:
        apps = os.path.dirname(tool_dir)
    cands.append(os.path.join(apps, "dumpiigs", name))
    for c in _CONFIGS:
        for spelling in _SPELLINGS[c]:
            cands.append(os.path.join(apps, "dumpiigs", spelling, name))
    for c in cands:
        if os.path.exists(c):
            return c
    return cands[0]