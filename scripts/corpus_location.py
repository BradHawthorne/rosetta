#!/usr/bin/env python3
"""Where the GS/OS corpus lives, and what to say when it does not.

Five gates need Apple's GS/OS 6.0.1 source: the assembler's only external
oracle (`asmiigs_gsos_corpus`, `..._masters`) and every round-trip quality
number the project quotes (`deasmiigs_corpus_roundtrip`, `..._linked_roundtrip`,
`..._reloc_fidelity`).

That source is **not vendored**. It is Apple's, this repository does not
redistribute it, and `external/` is git-ignored. The decision (ledger DOC-07)
is that the dependency should be *self-service* rather than silent: a missing
corpus must tell you exactly where to get it and where to put it, instead of
printing "SKIP" and leaving a green run that covered far less than it appears
to (ledger TST-14).

Resolution order:

  1. ``GSOS_SRC`` if set -- an explicit path always wins.
  2. ``<repo>/external/GSOS_6.0.1_source`` -- the default location, so a
     developer who unpacks the archive in the obvious place needs no
     configuration at all.

The same applies to ORCA's includes via ``ORCA_AINCLUDE``, defaulting to
``<repo>/external/ORCA/Libraries``. Two differences worth knowing: since ledger
ORCA-01 the tree ships `stdlib/orca-compat/`, a generated layer that assembles
181 of 223 corpus modules to byte-identical objects with ORCA absent entirely,
so ORCA is needed for far less than it used to be; and ORCA's includes are NOT
fetchable -- ByteWorks publish the libraries and compilers at
``https://github.com/orgs/byteworksinc/repositories``, but ``AInclude/`` and
``AppleUtil/`` ship with the product, which is precisely why the compatibility
layer exists.
"""
from __future__ import annotations

import os

ARCHIVE_URL = "https://archive.org/details/GSOS_6.0.1_source"
ORCA_URL = "https://github.com/orgs/byteworksinc/repositories"
DEFAULT_SUBDIR = os.path.join("external", "GSOS_6.0.1_source")


def repo_root():
    return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def default_path():
    return os.path.join(repo_root(), DEFAULT_SUBDIR)


def find_corpus():
    """The GS/OS source root (the directory containing `GSToolbox/`), or None."""
    env = os.environ.get("GSOS_SRC", "").strip()
    if env and os.path.isdir(env):
        return env
    d = default_path()
    if os.path.isdir(d):
        return d
    return None


def find_orca():
    """ORCA's Libraries directory (containing `AInclude/`), or None."""
    env = os.environ.get("ORCA_AINCLUDE", "").strip()
    if env and os.path.isdir(env):
        return env
    d = os.path.join(repo_root(), "external", "ORCA", "Libraries")
    if os.path.isdir(d):
        return d
    return None


def orca_utility_argument_flags(libraries):
    """Explicit argument grammar for this corpus's original ORCA utilities.

    The GS/OS translation units also contain MPW macros, so a whole-unit
    dialect switch is wrong. Only these two known reference include files
    receive a policy, by exact opened path. Other includes keep their defaults.
    Owned compatibility profiles declare their own policy when implemented.
    """
    directory = os.path.join(libraries, "AppleUtil")
    if not os.path.isdir(directory):
        return []
    names = {"m16.util", "m16.util2"}
    found = {}
    for entry in sorted(os.scandir(directory), key=lambda item: item.name):
        name = entry.name.lower()
        if name not in names or not entry.is_file():
            continue
        if name in found:
            raise ValueError("Ambiguous ORCA utility include: " + name)
        found[name] = os.path.abspath(entry.path)
    return ["--macro-args=orca:" + found[name] for name in sorted(found)]


# Command-line defines the Apple makefiles pass (`ASMIIGS -d NAME=VALUE ...`), keyed by the path below the corpus
# root.  Without them `If NAME = n goto .x` cannot be evaluated: asmiigs reports the undefined symbol instead of the
# old silent "false" that assembled both alternatives of every such guard (unit 18).  Only files whose OWN makefile
# line names the define are listed, with that line.
MAKEFILE_DEFINES = {
    # GSToolbox/PrinterDrivers/IW/makefile:22  `ASMIIGS -d lq=0 iw.asm`  (line 30 builds the LQ variant with lq=1)
    "gstoolbox/printerdrivers/iw/iw.asm": ["-D", "lq=0"],
    # Debugger/makefile:38  `AsmIIGS -t -d ThisIsRam=1 -d SpongeBoy={System6Stuff} -d SpongeMan={System61Stuff} {default}.aii`
    # (the SpongeBoy/SpongeMan values are MPW variables that are not in the tree; ThisIsRam is what the guards test)
    "debugger/debug.aii": ["-D", "ThisIsRam=1"],
    # GSOS61-69.  A.U.G/CtlPanel/AppleShareCDEV/MakeFile:65-74  `AsmIIGS -d DebugSymbols=0{ASCDEVSymFlag} ...`
    # ({ASCDEVSymFlag} is empty unless a developer sets 1) and A.U.G/Finder/EasyMount/EasyMount.make:20
    # `asmiigs {Default}.aii ... -d DebugSymbols=0`.  Apple's procname macro emits a debugger name only
    # `if DebugSymbols<>0`; the shipped AppleShare CDEV has none.
    "a.u.g/ctlpanel/applesharecdev/appleshare.aii": ["-D", "DebugSymbols=0"],
    "a.u.g/ctlpanel/applesharecdev/autologon.aii": ["-D", "DebugSymbols=0"],
    "a.u.g/ctlpanel/applesharecdev/globals.aii": ["-D", "DebugSymbols=0"],
    "a.u.g/ctlpanel/applesharecdev/des.aii": ["-D", "DebugSymbols=0"],
    "a.u.g/finder/easymount/easymount.aii": ["-D", "DebugSymbols=0"],
    "a.u.g/finder/easymount/des.aii": ["-D", "DebugSymbols=0"],
    # GSOS61-80.  GS.OS/MakeFiles/Make.DOS3.3.FST:7, make.pascal.fst:4, make.hfs.fst:4 and
    # make.pro.fst:5 set `AOPTIONS = -D DEBUGSYMBOLS=0` and pass {AOptions} on each AsmIIGS line.
    # The sources include 'm16.debug' and use PROCNAME; Apple's shipped FSTs hold no name block.
    "gs.os/fsts/dos3.3/dos3.3.fst": ["-D", "DebugSymbols=0"],
    "gs.os/fsts/pascal/pascal.fst.aii": ["-D", "DebugSymbols=0"],
    "gs.os/fsts/hfs/hfs.fst.main": ["-D", "DebugSymbols=0"],
    "gs.os/fsts/hfs/hfs.fst.btree": ["-D", "DebugSymbols=0"],
    "gs.os/fsts/prodos/prodos.fst": ["-D", "DebugSymbols=0"],
    # GSOS61-81.  A.U.G/Finder/Finder.make:29  `AOPTIONS = -D DEBUGSYMBOLS=0 -D AllowServerCopies=0
    # -D AllowSmartDesktop=0`, passed to every source it assembles (line 153; `icons.obj` is built
    # from icons2.aii, line 136).  KeyboardNav is not listed: Finder.make (line 131, InitVersion=0)
    # and KeyboardNav/makefile (DebugSymbols=1, InitVersion=1) assemble it two ways.
    **{"a.u.g/finder/" + f: ["-D", "DEBUGSYMBOLS=0", "-D", "AllowServerCopies=0",
                             "-D", "AllowSmartDesktop=0"]
       for f in ("main.aii", "request.aii", "icons2.aii", "menu.aii", "drives.aii", "util.aii",
                 "data.aii", "misc.aii", "verify.aii", "match.aii", "getinfo.aii", "common.aii",
                 "alert.aii", "buffers.aii", "gsos.aii", "utility.aii", "file.aii",
                 "fififitwo.aii", "strings.aii", "help.aii", "fififione.aii", "about.aii")},
    # GSOS61-81.  GSToolbox/TextEdit/MakeFile:74-78  `.aii.obj` sets DebugSymbols 0 and runs
    # `AsmIIGS -d DebugSymbols=0 -wi -unsafe` for each of ToolObjects (lines 17-35).
    **{"gstoolbox/textedit/" + f: ["-D", "DebugSymbols=0"]
       for f in ("highlevel.aii", "block.aii", "defproc.aii", "draw.aii", "entry.aii",
                 "fastdraw.aii", "format.aii", "idle.aii", "key.aii", "measure.aii",
                 "memory.aii", "record.aii", "scrap.aii", "scroll.aii", "selection.aii",
                 "super.aii", "text.aii", "width.aii", "wrap.aii")},
}


def makefile_defines(path):
    """The `-D` arguments the Apple makefile passes when it assembles `path` ([] when it passes none)."""
    norm = os.path.abspath(path).replace(os.sep, "/").lower()
    for suffix, args in MAKEFILE_DEFINES.items():
        if norm.endswith("/" + suffix):
            return list(args)
    return []


def missing_message(need_orca=True):
    """What to print when the corpus is absent.  Actionable, not just 'SKIP'."""
    lines = [
        "SKIP: the GS/OS 6.0.1 source corpus is not present, so this gate did "
        "not run.",
        "",
        "  This gate is one of five that need Apple's GS/OS source. They are the",
        "  assembler's only EXTERNAL oracle and every round-trip quality number",
        "  this project quotes -- a green run without them covers materially less",
        "  than it appears to (ledger TST-14).",
        "",
        "  The source is Apple's and is deliberately NOT redistributed here.",
        "  To enable these gates, fetch it and put it in place:",
        "",
        "    python scripts/fetch_prereqs.py --fetch",
        "",
        "  That downloads it from archive.org and unpacks it into place.  Or do",
        "  it by hand:",
        "    1. %s" % ARCHIVE_URL,
        "    2. Unpack so that this path exists:",
        "         %s" % os.path.join(DEFAULT_SUBDIR, "GSToolbox"),
        "",
        "  `external/` is git-ignored, so nothing you unpack there is committed.",
        "  Alternatively set GSOS_SRC to the directory containing GSToolbox/.",
    ]
    if need_orca:
        lines += [
            "",
            "  ORCA's includes are OPTIONAL since ledger ORCA-01: the tree ships",
            "  `stdlib/orca-compat/`, a generated layer that assembles 181 of",
            "  223 corpus modules to byte-identical objects with ORCA absent",
            "  entirely -- gated by `asmiigs_corpus_orca_absent` and its masters",
            "  twin, which need this corpus but NOT ORCA.  You need ORCA for the",
            "  remaining 42, whose includes ship only with the ORCA product.",
            "",
            "  ORCA cannot be fetched automatically: ByteWorks publish the",
            "  libraries and compilers at",
            "    %s" % ORCA_URL,
            "  but the AInclude/ and AppleUtil/ macro files ship with the ORCA",
            "  PRODUCT and are not in those repositories -- checked, only",
            "  `m16.int64` appears, in ORCALib.  If you have an ORCA install,",
            "  set ORCA_AINCLUDE to the directory containing AInclude/, or",
            "  unpack it to external/ORCA/Libraries.",
        ]
    return "\n".join(lines)


if __name__ == "__main__":
    c = find_corpus()
    print("corpus : %s" % (c or "NOT FOUND"))
    print("orca   : %s" % (find_orca() or "not found (optional)"))
    if not c:
        print()
        print(missing_message())
