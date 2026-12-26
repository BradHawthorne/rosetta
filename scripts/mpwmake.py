#!/usr/bin/env python3
"""Run one target from an MPW Make description.

The constructs GS/OS makefiles actually use: variable assignment, suffix
rules (``.obj ƒ .s``), directory rules (``obj: ƒ src:``), AsmIIGS ``-d``
and ``-i``, LinkIIGS (including ``-org``), Catenate ``>`` / ``>>``,
Duplicate (file bytes and the file-type sidecar), DuplicateIIGS (the same,
``-y`` and ``-m``/``-mac`` in any order and case, a ``:`` target is the current
directory, a copy onto itself is a no-op), the double dependency
``target ƒƒ deps`` (each such rule keeps its own dependencies and commands
and runs in file order), SetFile, recipe
``If`` / ``Else`` / ``Else If`` / ``End``, and the Rez type stamp
``rez -o FILE -m -c pdos -t $70f90007``.  MakeBinIIGS is this tree's
``makebiniigs.py``.  A bare ``nowarn`` on an AsmIIGS line is dropped.
A colon path keeps its leading parents (``:::Desk:file`` is two
directories up).  ``CDEV`` is file type ``$C7``, the same code as ``CDV``.

Lines may end in CR.  A trailing ``∂`` continues the line.  ``#`` outside
quotes is a comment.  ``{Name}`` expands an assignment.  ``{default}``,
``{targdir}`` and ``{depdir}`` are the suffix-rule built-ins.  A file
that is not valid UTF-8 is read as Mac Roman, which is where MPW stores
``ƒ`` and ``∂``.

SetFile and the Rez stamp record creator, type and aux type in
``<file>.rosetta-meta`` (JSON).  The Rez form is not a resource compile:
eight hex digits ``$70f90007`` set type ``$F9`` and aux type ``$0007``.
This driver does not invoke reziigs for that line.

RezIIGS (``reziigs`` given by ``--reziigs``) is the resource compile.  It
writes the resource fork of its ``-o`` file, ``<file>.rsrc`` (the name
``diskiigs extract --rsrc`` writes), creates an empty data fork if there is
none and leaves an existing one alone.  ``-t "C7  "`` (two hex digits) is
type ``$C7`` aux 0, ``-t $70505445`` type ``$50`` aux ``$5445``; ``-c``
sets the creator.  ``-d NAME[=VALUE]`` defines NAME for the compile, ``-i``
and ``-s`` add include directories, ``-rd`` is accepted.  Includes are
searched in the source's directory, the make root, ``-i``/``-s``, then
``{RIIGSIncludes}`` and ``{RIncludes}``.  Duplicate and DuplicateIIGS copy
``<file>.rsrc`` with the data fork.

MPW ``CIIgs`` and ``PascalIIgs`` (GSOS61-106; owner decision: the GS/OS C and
Pascal deliverables are built with Rosetta's compilers) run through one path:
cciigs (``--cciigs``) or pciigs (``--pciigs``) writes ``<object>.s`` beside the
object, and asmiigs assembles it to the object.  The object is the ``-o`` file,
the ``-o`` folder (``objs:``) plus ``<source leaf>.obj``, or ``<source>.obj``.
``-d NAME[=VALUE]`` defines NAME (C), ``-i DIR`` adds an include or unit folder;
PascalIIgs also searches the source's and the object's folders for unit
symbol files.  ``-r`` and ``-saddr`` (PascalIIgs) are dropped with a note:
their meaning is not yet measured.  Any other option stops the make.

An unknown tool exits 1 (``MISSING-TOOL``).  The private-repo ``make.os``
replay is a separate acceptance and is not claimed here.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

DEP = "\u0192"
CONT = "\u2202"

FILE_TYPES = {
    "TOL": 0xBA, "CDA": 0xB9, "NDA": 0xB8, "DVR": 0xBB,
    "FST": 0xBD, "LDF": 0xBC, "PIF": 0xB6, "TIF": 0xB7,
    "S16": 0xB3, "EXE": 0xB5, "RTL": 0xB4, "CDV": 0xC7, "CDEV": 0xC7,
    "PSYS": 0xFF, "SYS": 0xFF, "BIN": 0x06, "OBJ": 0xB1, "LIB": 0xB2,
}

ASM_TOOLS = {"asmiigs", "asmiigs.exe"}
# Ledger GSOS61-104: AD35Driver.make's `LinkIIgs020` is LinkIIGS.  Linked so, AD35Driver equals
# Apple's ROM 4 "Mark Twain" dump at $FF3400 byte for byte.
LINK_TOOLS = {"linkiigs", "linkiigs.exe", "linkiigs020"}
MAKEBIN_TOOLS = {"makebiniigs", "makebiniigs.exe"}
# Ledger GSOS61-106.  Apple's MPW-hosted compilers, run by Rosetta's: one table, one path.
#   name: (Driver attribute, fixed compiler flags, define flag or None, options dropped with a note)
COMPILERS = {
    "ciigs": ("cciigs", ["-S", "--std=c89", "--shape=mpw"], "-D", set()),
    "pascaliigs": ("pciigs", [], None, {"-r", "-saddr"}),
}


class MakeError(Exception):
    pass


def decode_text(raw: bytes) -> str:
    try:
        return raw.decode("utf-8")
    except UnicodeDecodeError:
        return raw.decode("mac_roman")


def join_continuations(text: str) -> list[str]:
    text = text.replace("\r\n", "\n").replace("\r", "\n")
    joined: list[str] = []
    pending = ""
    for line in text.split("\n"):
        stripped = line.rstrip()
        if stripped.endswith(CONT) or stripped.endswith("\\"):
            # GSOS61-70: a comment ends at its own physical line.  A commented-out line inside a
            # continued one drops only itself, and its trailing ∂ still continues (Apple's
            # All.Macros.Make; its catenation A.U.G/Finder/all.macros goes on past the comment).
            pending += strip_comment(stripped[:-1])
            continue
        joined.append(pending + line)
        pending = ""
    if pending:
        joined.append(pending)
    return joined


def strip_comment(line: str) -> str:
    out: list[str] = []
    quote = ""
    for char in line:
        if quote:
            out.append(char)
            if char == quote:
                quote = ""
            continue
        if char in "\"'":
            quote = char
            out.append(char)
            continue
        if char == "#":
            break
        out.append(char)
    return "".join(out)


def tokenize(text: str) -> list[str]:
    tokens: list[str] = []
    current: list[str] = []
    quote = ""
    for char in text:
        if quote:
            if char == quote:
                quote = ""
            else:
                current.append(char)
            continue
        if char in "\"'":
            quote = char
            continue
        if char.isspace():
            if current:
                tokens.append("".join(current))
                current = []
            continue
        current.append(char)
    if quote:
        raise MakeError(f"unclosed quote in: {text}")
    if current:
        tokens.append("".join(current))
    return tokens


def split_pipes(text: str) -> list[str]:
    parts: list[str] = []
    current: list[str] = []
    quote = ""
    for char in text:
        if quote:
            current.append(char)
            if char == quote:
                quote = ""
            continue
        if char in "\"'":
            quote = char
            current.append(char)
            continue
        if char == "|":
            parts.append("".join(current))
            current = []
            continue
        current.append(char)
    parts.append("".join(current))
    return [part.strip() for part in parts if part.strip()]


# Ledger GSOS61-100.  An MPW shell variable name may hold `.` and `( )`:
# GS.OS/Scripts/GSOSvariables sets `SCSI.Manager(1meg)`, which make.SCSImanager
# spells `{SCSI.Manager(1meg)}SCSIM.Header`.
_VAR_NAME = r"[A-Za-z_][A-Za-z0-9_.()]*"


def expand_names(text: str, variables: dict[str, str]) -> str:
    """Ledger GSOS61-55: MPW shell variable names are case-insensitive
    (`AOPTIONS =` is `{AOptions}` in the GS/OS FST makefiles)."""
    pattern = re.compile(r"\{(" + _VAR_NAME + r")\}")
    folded = {name.lower(): value for name, value in variables.items()}
    for _ in range(6):
        def replace(match: re.Match[str]) -> str:
            return folded.get(match.group(1).lower(), match.group(0))
        updated = pattern.sub(replace, text)
        if updated == text:
            break
        text = updated
    return text


def load_vars_script(raw: bytes, variables: dict[str, str]) -> None:
    """Ledger GSOS61-93.  The GS/OS makefiles name their inputs through
    variables that GS.OS/Scripts/GSOSvariables sets, each from {GSOS} or an
    earlier one (`set Drivers {GSOS}Drivers: ;export Drivers`); MPW expands a
    Set's value when it runs.  Only `set` is taken (`export` and comment lines
    change nothing here).  Names are stored lower-case, as expand_names folds."""
    for line in decode_text(raw).splitlines():
        if line.lstrip().startswith("#"):
            continue
        for part in _split_semicolons(line):
            setting = _SET_RE.match(part)
            if setting and setting.group(2):
                variables[setting.group(1).lower()] = expand_names(
                    _unquote(setting.group(2)), variables)


def expand_target(target: str, variables: dict[str, str]) -> str:
    """Ledger GSOS61-93: the MPW shell expands `{NAME}` on the command line
    before Make sees it (`make "{SDdrivers}"RAM5`)."""
    return expand_names(target, variables).replace('"', "")


def tool_of(token: str) -> str:
    base = token.replace("\\", "/").split(":")[-1].split("/")[-1]
    return base.lower()


def parse_int(text: str) -> int:
    token = text.strip()
    if token.startswith("$"):
        return int(token[1:], 16)
    if token.lower().startswith("0x"):
        return int(token, 16)
    return int(token, 10)


def parse_file_type(text: str) -> int:
    named = FILE_TYPES.get(text.upper())
    if named is not None:
        return named
    # Ledger GSOS61-95: MPW's four-character OSType spelling, hex or a ProDOS
    # name padded with blanks (make.p8 `setfile -t "FF  "`, make.atinit
    # `setfile -t 'E2  '`).  The digits are hex, as linkiigs reads them (LNK-53).
    if len(text) == 4 and text.endswith(" ") and text.strip():
        word = text.rstrip(" ")
        named = FILE_TYPES.get(word.upper())
        if named is not None:
            return named
        if re.fullmatch(r"[0-9A-Fa-f]{1,2}", word):
            return int(word, 16)
        raise MakeError(f"unknown file type {text}")
    try:
        return parse_int(text)
    except ValueError as exc:
        raise MakeError(f"unknown file type {text}") from exc


def match_case(path: Path) -> Path:
    """PATH with each component respelled as it is on disk, ignoring case.

    Ledger GSOS61-73: MPW runs on HFS, whose file names are case-insensitive,
    so `Duplicate lower.obj` reads the `Lower.obj` a rule wrote and
    `{SrcDir}main.aii` is `Main.aii`.  On a case-insensitive host the exact
    path already opens; on a case-sensitive one (Linux CI) each missing
    component is looked up in its directory by casefold.  A component with no
    match is kept as written, so output names are created as spelled."""
    if path.exists():
        return path
    parts = path.parts
    if not parts:
        return path
    current = Path(parts[0])
    for part in parts[1:]:
        candidate = current / part
        if not candidate.exists():
            try:
                names = os.listdir(current)
            except OSError:
                names = []
            low = part.lower()
            hits = sorted(n for n in names if n.lower() == low)
            if hits:
                part = hits[0]
        current = current / part
    return current


def to_host(token: str, root: Path) -> str:
    """An MPW path (`:dir:file`, `dir:file`, `file`) as a host path under ROOT.

    Ledger GSOS61-99.  `/` is an ordinary character in an HFS name; the GS/OS
    archive spells it `_` on disk (GS.OS/Drivers/SCSI.Drivers `SCSI Get
    Vol_Disk`, which SCSIHD.Driver.make names 'SCSI Get Vol/Disk').  A name
    that does not exist as written, whose `_` spelling does, is that file."""
    host = _to_host_raw(token, root)
    if "/" in token and not os.path.exists(host) and not os.path.isabs(token) and \
            not re.match(r"^[A-Za-z]:[\\/]", token):
        alt = _to_host_raw(token.replace("/", "_"), root)
        if os.path.exists(alt):
            return str(match_case(Path(alt)))
    return str(match_case(Path(host)))


def _to_host_raw(token: str, root: Path) -> str:
    if (token.startswith("$") or token.startswith("ORG=") or "=" in token
            or re.match(r"^[A-Za-z]:[\\/]", token)):
        return token
    if os.path.isabs(token):
        return token
    if ":" in token:
        # MPW: n leading colons are n-1 parent directories.  `Desk:file`
        # has none.  `:file` is the current directory.  `:::Desk:file`
        # is `../../Desk/file`.
        pieces = token.split(":")
        lead = 0
        while lead < len(pieces) and pieces[lead] == "":
            lead += 1
        if lead == len(pieces):
            # Only colons: `:` is the current directory, `::` its parent (n colons, n-1 parents).
            # split(":") yields one more empty piece than there are colons.
            lead = len(token)
        parents = max(lead - 1, 0)
        rest = [part for part in pieces[lead:] if part]
        parts = [".."] * parents + rest
        if not parts:
            return str(root)
        return str(root.joinpath(*parts))
    return str(root / token)


def _first_words(line: str) -> list[str]:
    try:
        return tokenize(line)
    except MakeError:
        return []


def _is_if(line: str) -> bool:
    words = _first_words(line)
    return bool(words) and words[0].lower() == "if"


def _is_else(line: str) -> bool:
    words = _first_words(line)
    return bool(words) and words[0].lower() == "else" and not (
        len(words) > 1 and words[1].lower() == "if")


def _is_else_if(line: str) -> bool:
    words = _first_words(line)
    return (len(words) > 1 and words[0].lower() == "else"
            and words[1].lower() == "if")


def _is_end(line: str) -> bool:
    words = _first_words(line)
    return bool(words) and words[0].lower() == "end"


def _condition_text(line: str) -> str:
    text = line.strip()
    low = text.lower()
    if low.startswith("else if"):
        return text[7:].strip()
    if low.startswith("if"):
        return text[2:].strip()
    return text


def _split_top(expr: str, op: str) -> list[str]:
    parts: list[str] = []
    buf: list[str] = []
    quote = ""
    index = 0
    while index < len(expr):
        char = expr[index]
        if quote:
            buf.append(char)
            if char == quote:
                quote = ""
            index += 1
            continue
        if char in "\"'":
            quote = char
            buf.append(char)
            index += 1
            continue
        if expr.startswith(op, index):
            parts.append("".join(buf))
            buf = []
            index += len(op)
            continue
        buf.append(char)
        index += 1
    parts.append("".join(buf))
    return parts


def _unquote(text: str) -> str:
    token = text.strip()
    if len(token) >= 2 and token[0] == token[-1] and token[0] in "\"'":
        return token[1:-1]
    return token


def _blank_name(text: str) -> str:
    if re.fullmatch(r"\{" + _VAR_NAME + r"\}", text):
        return ""
    return text


def _as_int(text: str) -> int | None:
    try:
        return int(text, 10)
    except ValueError:
        return None


def _truthy(text: str) -> bool:
    value = _blank_name(_unquote(text))
    if value == "" or value == "0":
        return False
    number = _as_int(value)
    if number is not None:
        return number != 0
    return True


def eval_condition(expr: str) -> bool:
    """Recipe If.  ``||`` and ``&&`` combine comparisons.  An empty string,
    ``0``, and a leftover ``{Name}`` are false."""
    pieces = _split_top(expr, "||")
    if len(pieces) > 1:
        return any(eval_condition(piece) for piece in pieces)
    pieces = _split_top(expr, "&&")
    if len(pieces) > 1:
        return all(eval_condition(piece) for piece in pieces)
    for op in ("==", "!="):
        pieces = _split_top(expr, op)
        if len(pieces) == 2:
            left = _blank_name(_unquote(pieces[0]))
            right = _blank_name(_unquote(pieces[1]))
            left_num = _as_int(left)
            right_num = _as_int(right)
            equal = (left_num == right_num if left_num is not None
                     and right_num is not None else left == right)
            return equal if op == "==" else not equal
    return _truthy(expr)


def _parse_block(commands: list[str], index: int,
                 stop_at_else: bool) -> tuple[list, int]:
    body: list = []
    while index < len(commands):
        line = commands[index]
        if _is_end(line) or (stop_at_else and (_is_else(line) or _is_else_if(line))):
            return body, index
        if _is_if(line):
            node, index = _parse_if(commands, index)
            body.append(node)
            continue
        body.append(line)
        index += 1
    return body, index


def _parse_if(commands: list[str], index: int) -> tuple[tuple, int]:
    branches: list[tuple[str | None, list]] = []
    cond = _condition_text(commands[index])
    index += 1
    body, index = _parse_block(commands, index, True)
    branches.append((cond, body))
    while index < len(commands) and not _is_end(commands[index]):
        if _is_else_if(commands[index]):
            cond = _condition_text(commands[index])
            index += 1
            body, index = _parse_block(commands, index, True)
            branches.append((cond, body))
            continue
        if _is_else(commands[index]):
            index += 1
            body, index = _parse_block(commands, index, False)
            branches.append((None, body))
            continue
        raise MakeError(f"If block broken at: {commands[index]}")
    if index >= len(commands) or not _is_end(commands[index]):
        raise MakeError("If without End")
    return ("if", branches), index + 1


_SET_RE = re.compile(r"^\s*set\s+(?:-e\s+)?(" + _VAR_NAME + r")(?:\s+(.*?))?\s*$", re.I)


def _split_semicolons(text: str) -> list[str]:
    parts, current, quote = [], [], None
    escaped = False
    for char in text:
        if escaped:                      # GSOS61-94: `∂"` is a quote, not a delimiter
            current.append(char)
            escaped = False
            continue
        if char == "∂" and quote != "'":
            current.append(char)
            escaped = True
            continue
        if quote:
            current.append(char)
            if char == quote:
                quote = None
            continue
        if char in "'\"":
            quote = char
        elif char == ";":
            parts.append("".join(current))
            current = []
            continue
        current.append(char)
    parts.append("".join(current))
    return [p.strip() for p in parts if p.strip()]


def eval_backtick(script: str, directory: "Path | None" = None) -> str:
    """Ledger GSOS61-82.  The commands of one MPW backtick, names already
    expanded: `If`/`Else`/`Else If`/`End`, `Echo`, `Date` and `Directory`
    (GSOS61-61: the working folder with a trailing separator, as MPW prints
    `HD:Folder:`).  GSToolbox/TextEdit/MakeFile: ``-d DebugSymbols=`if
    {DebugSymbols};echo '1';else;echo '0';end` `` and ``Echo "# `date -t` ..."``.
    Any other command is refused.  `Date` gives a fixed text so a make's output
    does not depend on the clock."""
    out: list[str] = []
    stack: list[list[bool]] = []          # [active, taken] per open If

    def active() -> bool:
        return all(level[0] for level in stack)

    for stmt in _split_semicolons(script):
        words = stmt.split(None, 1)
        word = words[0].lower()
        rest = words[1] if len(words) > 1 else ""
        if word == "if":
            outer = active()
            took = outer and eval_condition(rest)
            stack.append([took, took])
            continue
        if word == "else":
            if not stack:
                raise MakeError(f"command substitution: Else outside If in `{script}`")
            level = stack.pop()
            outer = active()
            sub = rest.split(None, 1)
            if sub and sub[0].lower() == "if":
                take = outer and not level[1] and eval_condition(sub[1] if len(sub) > 1 else "")
            else:
                take = outer and not level[1]
            stack.append([take, level[1] or take])
            continue
        if word == "end":
            if not stack:
                raise MakeError(f"command substitution: End outside If in `{script}`")
            stack.pop()
            continue
        if not active():
            continue
        if word == "echo":
            out.append(" ".join(_unquote(t) for t in tokenize(rest)))
        elif word == "date":
            out.append("12:00:00 AM")
        elif word == "directory" and not rest and directory is not None:
            out.append(str(directory.resolve()) + os.sep)
        else:
            raise MakeError(f"command substitution: {words[0]} is not run by mpwmake (`{script}`)")
    if stack:
        raise MakeError(f"command substitution: If without End in `{script}`")
    return " ".join(out)


def run_backticks(text: str, directory: "Path | None" = None) -> str:
    """Replace each `...` outside single quotes with what its commands echo."""
    out: list[str] = []
    index, single = 0, False
    while index < len(text):
        char = text[index]
        if char == "'" and not single:
            single = True
        elif char == "'" and single:
            single = False
        elif char == "`" and not single:
            close = text.find("`", index + 1)
            if close < 0:
                raise MakeError(f"command substitution: unclosed backtick in {text}")
            out.append(eval_backtick(text[index + 1:close], directory))
            index = close + 1
            continue
        out.append(char)
        index += 1
    return "".join(out)


def _eval_nodes(nodes: list, mapping: dict[str, str],
                variables: dict[str, str], directory: "Path | None" = None) -> list[str]:
    chosen: list[str] = []
    for node in nodes:
        if isinstance(node, str):
            line = substitute(node, mapping, variables)
            # GSOS61-82.  MPW `Set NAME VALUE`: one shell runs the whole make, so
            # the commands after it (in this rule and later ones) see NAME.  The
            # recipe is substituted in order before it runs, so a Set takes effect
            # here.  Backticks elsewhere run when their command runs (execute).
            setting = _SET_RE.match(line)
            if setting:
                # Ledger GSOS61-98.  make.as.fst's equates.dump rule says
                # `Set YeOldeDirectory "`Directory`"` / `Directory {ASFST}` / ... /
                # `Directory "{YeOldeDirectory}"`: the backtick prints the folder
                # the shell is in when the recipe starts (substituted just before
                # it runs, so its own Directory commands have not run yet).
                value = run_backticks((setting.group(2) or "").strip(), directory)
                variables[setting.group(1).lower()] = _unquote(value)
                continue
            # Ledger GSOS61-96.  MPW `Unset NAME...` removes shell variables;
            # an unset name then expands to nothing (GSOS61-58).  GS.OS/MakeFiles
            # make.os ends each rule `unset AsmOptions`, make.MSDos
            # `unset tmpAsmOptions`.  A name that was never set is no error.
            words = line.split()
            if words and words[0].lower() == "unset":
                for name in words[1:]:
                    variables.pop(_unquote(name).lower(), None)
                continue
            chosen.append(line)
            continue
        _kind, branches = node
        for cond, body in branches:
            if cond is None or eval_condition(substitute(cond, mapping, variables)):
                chosen.extend(_eval_nodes(body, mapping, variables, directory))
                break
    return chosen


def select_recipe(commands: list[str], mapping: dict[str, str],
                  variables: dict[str, str], directory: "Path | None" = None) -> list[str]:
    """Run the taken arm of each recipe If.  End closes the block.

    Ledger GSOS61-94: the MPW shell separates commands with `;`, so
    `if "{ListFlag}"; set AsmOptions "..."; end` on one line (GS.OS/MakeFiles
    make.os, make.p8, make.console, make.QuickConsole) is an If block.  A line
    that starts with If, Else or End is split at its top-level semicolons;
    other lines are left whole."""
    split: list[str] = []
    for command in commands:
        words = _first_words(command)
        if words and words[0].lower() in ("if", "else", "end") and ";" in command:
            split.extend(_split_semicolons(command))
        else:
            split.append(command)
    commands = split
    body, index = _parse_block(commands, 0, True)
    if index != len(commands):
        raise MakeError(f"Else or End outside If: {commands[index]}")
    return _eval_nodes(body, mapping, variables, directory)


def reduce_iwem(text: str) -> str:
    """The BuildIWEm editor script: comments, tabs, duplicate spaces,
    spaces and returns beside PostScript specials, then the three
    identifier inserts.  Owned text only; this does not read IWEm.src."""
    out: list[str] = []
    index = 0
    while index < len(text):
        if text[index] == "%":
            newline = text.find("\n", index)
            out.append(" ")
            index = len(text) if newline < 0 else newline + 1
            continue
        out.append(text[index])
        index += 1
    text = "".join(out).replace("\t", " ")
    while "  " in text:
        text = text.replace("  ", " ")
    while "\n " in text:
        text = text.replace("\n ", " ")
    while " \n" in text:
        text = text.replace(" \n", "\n")
    for pair, repl in (
        (" (", "("), (") ", ")"),
        (" <", "<"), ("< ", "<"),
        (" >", ">"), ("> ", ">"),
        (" [", "["), ("[ ", "["),
        (" ]", "]"), ("] ", "]"),
        (" {", "{"), ("{ ", "{"),
        (" }", "}"), ("} ", "}"),
        (" /", "/"),
    ):
        while pair in text:
            text = text.replace(pair, repl)
    for pair, repl in (
        (")\n", ")"), ("\n)", ")"), ("\n(", "("),
        (">\n", ">"), ("\n>", ">"), ("<\n", "<"), ("\n<", "<"),
        ("[\n", "["), ("\n[", "["), ("]\n", "]"), ("\n]", "]"),
        ("}\n", "}"), ("\n}", "}"), ("{\n", "{"), ("\n{", "{"),
    ):
        while pair in text:
            text = text.replace(pair, repl)
    while "\n\n" in text:
        text = text.replace("\n\n", "\n")
    text = '%!PS-Adobe-2.0\n%%BeginProcSet "IWEM"\n' + text
    needle = "setfont "
    at = text.find(needle)
    if at >= 0:
        text = (text[:at] + "setfont\n%%Begin ExitServer\n"
                + text[at + len(needle):])
    return text + "\n\n%%End ExitServer\n%%EndProcSet \n"


def _library_members(members: list[bytes]) -> list[tuple[int, bytes, list[tuple[str, bool]]]]:
    """[(file number, segment bytes, [(GLOBAL name, private)])] of every member segment, in order."""
    from corpus_roundtrip import omf_stride
    out: list[tuple[int, bytes, list[tuple[str, bool]]]] = []
    for file_num, data in enumerate(members, 1):
        pos = 0
        while pos + 44 <= len(data):
            bytecnt = struct.unpack_from("<I", data, pos)[0]
            if data[pos + 15] != 2 or data[pos + 14] != 4:
                raise MakeError("MakeLibIIGS wants an OMF v2 object")
            if bytecnt < 44 or pos + bytecnt > len(data):
                raise MakeError("MakeLibIIGS object segment is truncated")
            dispdata = struct.unpack_from("<H", data, pos + 0x2A)[0]
            end = pos + bytecnt
            cursor = pos + dispdata
            names: list[tuple[str, bool]] = []
            # The segment name is the module's entry and comes first (Apple's GSOString.lib:
            # GSTRCOMPARENOCASE, then its GLOBAL GSTRCOMPARENOCASE1); private with KIND $4000.
            dispname = struct.unpack_from("<H", data, pos + 0x28)[0]
            seg_at = pos + dispname + 10
            if seg_at < end and data[seg_at]:
                segname = data[seg_at + 1:seg_at + 1 + data[seg_at]].decode("latin1")
                kind = struct.unpack_from("<H", data, pos + 0x14)[0]
                names.append((segname, (kind & 0x4000) != 0))
            while cursor < end:
                stride = omf_stride(data, cursor, end, 4)
                if not stride:
                    break
                op = data[cursor]
                if op == 0xE6 and cursor + 2 <= end:
                    # GLOBAL: name, LENGTH (2), TYPE (1), PRIVATE (1)
                    length = data[cursor + 1]
                    name = data[cursor + 2:cursor + 2 + length].decode("latin1")
                    flag_at = cursor + 2 + length + 3
                    if all(name.upper() != known.upper() for known, _ in names):
                        names.append((name, flag_at < end and data[flag_at] != 0))
                cursor += stride
            out.append((file_num, data[pos:end], names))
            pos += bytecnt
        if pos != len(data):
            raise MakeError("MakeLibIIGS object has bytes after its last segment")
    return out


def _libdict_segment(files: list[str], entries: list[tuple[str, int, bool, int]]) -> bytes:
    """Apple's ~LIBDICT (GSOS61-79), as A.U.G/Installer/Objects/GSOString.lib has it: three LCONST
    tables -- the files (number, name), one 12-byte entry per GLOBAL (name offset, file number,
    private flag, file offset of the defining segment), the names -- then END.  The header has
    LENGTH 0, load name `XXXXXXXXXX` and no segment name."""
    t0 = b""
    for number, name in enumerate(files, 1):
        encoded = name.encode("latin1")
        t0 += struct.pack("<H", number) + bytes([len(encoded)]) + encoded
    t1, t2 = b"", b""
    for name, file_num, private, offset in entries:
        encoded = name.encode("latin1")
        if len(encoded) > 255:
            raise MakeError(f"library symbol name is too long: {name}")
        t1 += struct.pack("<IHHI", len(t2), file_num, 1 if private else 0, offset)
        t2 += bytes([len(encoded)]) + encoded
    body = b"".join(b"\xF2" + struct.pack("<I", len(t)) + t for t in (t0, t1, t2)) + b"\x00"
    name_field = b"X" * 10 + b"\x00"
    header = bytearray(0x2C)
    struct.pack_into("<I", header, 0, 0x2C + len(name_field) + len(body))
    header[14], header[15] = 4, 2
    struct.pack_into("<H", header, 0x14, 0x0008)
    struct.pack_into("<H", header, 0x22, 1)
    struct.pack_into("<HH", header, 0x28, 0x2C, 0x2C + len(name_field))
    return bytes(header) + name_field + body


def _renumber_intersegs(seg: bytearray, file_num: int, remap: dict[tuple[int, int], int]) -> None:
    from corpus_roundtrip import omf_stride
    end = len(seg)
    cursor = struct.unpack_from("<H", seg, 0x2A)[0]
    while cursor < end:
        stride = omf_stride(bytes(seg), cursor, end, 4)
        if not stride:
            break
        op = seg[cursor]
        if op == 0xE3:      # size, shift, offset(4), file(2), segment(2), segment offset(4)
            target = struct.unpack_from("<H", seg, cursor + 9)[0]
            struct.pack_into("<H", seg, cursor + 9, remap.get((file_num, target), target))
        elif op == 0xF6:    # size, shift, offset(2), segment(1), segment offset(2)
            new = remap.get((file_num, seg[cursor + 5]), seg[cursor + 5])
            if new > 255:
                raise MakeError("MakeLibIIGS: a cINTERSEG target is past library segment 255")
            seg[cursor + 5] = new
        elif op == 0xF7 and seg[cursor + 5] >= 2:
            raise MakeError("MakeLibIIGS: a member holds a SUPER INTERSEG record")
        cursor += stride


def _make_library(objects: list[str], members: list[bytes]) -> bytes:
    """LIBDICT + member segments numbered from 2; every GLOBAL indexed, names uppercase (MPW folds
    case, so Apple's objects carry them uppercase)."""
    segs = _library_members(members)
    # GSOS61-97: the leaf after the last `:`, `/` or `\`.  `::Object:x.obj` made `//Object/x.obj`, a UNC share on Windows whose Path.name is empty (make.MSDos's MSDos.lib).
    files = [re.split(r"[:/\\]", name)[-1].upper() for name in objects]
    raw = [(f, n.upper(), p) for f, _, names in segs for n, p in names]
    if not raw:
        raise MakeError("MakeLibIIGS found no GLOBAL symbols")
    # The dictionary's size does not depend on the offsets it holds.
    size = len(_libdict_segment(files, [(n, f, p, 0) for f, n, p in raw]))
    # A member's segments keep their order; segment t of file f becomes library segment n, and
    # its INTERSEG targets ($E3, $F6) move with it (Rosetta objects name a same-file target by
    # number; Apple's name it by label).
    remap: dict[tuple[int, int], int] = {}
    for number, (file_num, seg, _names) in enumerate(segs, 2):
        remap[(file_num, struct.unpack_from("<H", seg, 0x22)[0])] = number
    entries: list[tuple[str, int, bool, int]] = []
    body = bytearray()
    for number, (file_num, seg, names) in enumerate(segs, 2):
        offset = size + len(body)
        seg = bytearray(seg)
        struct.pack_into("<H", seg, 0x22, number)
        _renumber_intersegs(seg, file_num, remap)
        body += seg
        entries += [(n.upper(), file_num, p, offset) for n, p in names]
    return _libdict_segment(files, entries) + bytes(body)


def meta_path(path: Path) -> Path:
    return Path(str(path) + ".rosetta-meta")


def read_meta(path: Path) -> dict:
    side = meta_path(path)
    if not side.is_file():
        return {"creator": "", "type": 0, "aux": 0}
    return json.loads(side.read_text(encoding="utf-8"))


def write_meta(path: Path, info: dict) -> None:
    meta_path(path).write_text(json.dumps({
        "creator": info.get("creator", ""),
        "type": int(info.get("type", 0)) & 0xFF,
        "aux": int(info.get("aux", 0)) & 0xFFFF,
    }), encoding="utf-8")


def rsrc_path(path: Path) -> Path:
    """A file's resource fork (GSOS61-63), named as ``diskiigs extract --rsrc`` names it."""
    return Path(str(path) + ".rsrc")


def copy_rsrc(source: Path, dest: Path) -> None:
    """The copy has the source's resource fork, or none."""
    if rsrc_path(source).is_file():
        shutil.copyfile(rsrc_path(source), rsrc_path(dest))
    elif rsrc_path(dest).is_file():
        rsrc_path(dest).unlink()


def rez_file_type(text: str) -> tuple[int, int]:
    """RezIIGS ``-t``: ``$70TTAAAA`` (type TT, aux AAAA) or ``"TT  "`` (type TT, aux 0)."""
    digits = text[1:] if text.startswith("$") else text
    if len(digits) == 8 and all(c in "0123456789abcdefABCDEF" for c in digits):
        return int(digits[2:4], 16), int(digits[4:8], 16)
    short = text.rstrip(" ")
    if len(text) == 4 and len(short) == 2 and all(c in "0123456789abcdefABCDEF" for c in short):
        return int(short, 16), 0
    raise MakeError(f"RezIIGS -t {text!r} is neither $70TTAAAA nor a two-digit ProDOS type")


def is_suffix(left: list[str], right: list[str]) -> bool:
    # Ledger GSOS61-89: the source suffix may be followed by files every target
    # of the rule also depends on (A.U.G/Finder/Finder.make:
    # `.obj ƒ .aii DP.equ Finder.equ IconObj.equ WindowBlk.equ`).
    if len(left) != 1 or len(right) < 1:
        return False
    target, source = left[0], right[0]
    return (target.startswith(".") and source.startswith(".")
            and ":" not in target and ":" not in source
            and "/" not in target and "/" not in source)


def is_directory(left: list[str], right: list[str]) -> bool:
    return (len(left) == 1 and len(right) == 1
            and left[0].endswith(":") and right[0].endswith(":"))


class Makefile:
    def __init__(self) -> None:
        self.variables: dict[str, str] = {}
        self.suffixes: dict[str, tuple[str, list[str]]] = {}
        # GSOS61-89: a default rule's dependencies after its source suffix.
        self.suffix_extra: dict[str, list[str]] = {}
        self.directories: dict[str, str] = {}
        self.rules: dict[str, tuple[list[str], list[str]]] = {}
        # `target \u0192\u0192 deps`: every such rule keeps its own dependencies and commands.
        self.multi: dict[str, list[tuple[list[str], list[str]]]] = {}
        # GSOS61-57: every single-ƒ line naming a target, merged after parsing.
        self.lines: dict[str, list[tuple[list[str], list[str]]]] = {}

    def parse(self, text: str) -> None:
        current: list[str] | None = None
        for raw in join_continuations(text):
            line = strip_comment(raw).rstrip()
            if not line.strip():
                continue
            if line[0] in " \t":
                if current is None:
                    raise MakeError(f"recipe outside a rule: {line.strip()}")
                current.append(expand_names(line.strip(), self.variables))
                continue
            current = None
            stripped = expand_names(line.strip(), self.variables)
            if DEP in stripped:
                double = DEP + DEP in stripped
                left, right = stripped.split(DEP + DEP if double else DEP, 1)
                targets, deps = tokenize(left), tokenize(right)    # a quoted name may hold blanks
                if not targets:
                    raise MakeError(f"rule has no target: {stripped}")
                commands: list[str] = []
                if double:
                    for target in targets:
                        self.multi.setdefault(target, []).append((deps, commands))
                        self.rules.setdefault(target, (deps, commands))
                    current = commands
                elif is_suffix(targets, deps):
                    self.suffixes[targets[0]] = (deps[0], commands)
                    self.suffix_extra[targets[0]] = deps[1:]
                    current = commands
                elif is_directory(targets, deps):
                    self.directories[targets[0]] = deps[0]
                else:
                    for target in targets:
                        self.lines.setdefault(target, []).append((deps, commands))
                        self.rules.setdefault(target, (deps, commands))   # keeps file order
                    current = commands
                continue
            assignment = re.match(r"^([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(.*)$", stripped)
            if assignment:
                # One variable whatever its case (GSOS61-55).
                self.variables[assignment.group(1).lower()] = expand_names(
                    assignment.group(2).strip(), self.variables)
                continue
            raise MakeError(f"unrecognized makefile line: {stripped}")
        # Ledger GSOS61-57.  MPW Make merges the single-ƒ lines of a target:
        # their dependencies add up and at most one carries commands
        # (ATRam: `{Objects} ƒ MakeFile ...` adds to eighteen `.oii` objects).
        # Keeping only the last line dropped an earlier line's commands.
        for target, lines in self.lines.items():
            deps: list[str] = []
            for line_deps, _ in lines:
                deps.extend(d for d in line_deps if d not in deps)
            with_commands = [c for _, c in lines if c]
            self.rules[target] = (deps, with_commands[0] if with_commands else [])


def substitute(text: str, built_in: dict[str, str], variables: dict[str, str]) -> str:
    text = expand_names(text, variables)

    def replace(match: re.Match[str]) -> str:
        # `{Default}`, `{TargDir}`, `{DepDir}`: built-ins are case-insensitive
        # too (GSOS61-55), and are stored lowercase.  Ledger GSOS61-58: a name
        # that is neither a variable nor a built-in is unset, and MPW expands
        # an unset variable to nothing (`asmiigs {aiigsoptions} ...` in ATRam,
        # `{AsmOptions}`/`{LnkOptions}` in some thirty makefiles each).
        return built_in.get(match.group(1).lower(), "")

    return re.sub(r"\{(" + _VAR_NAME + r")\}", replace, text)


class Driver:
    def __init__(self, makefile: Makefile, root: Path, asmiigs: Path | None,
                 linkiigs: Path | None, makebin: Path, reziigs: Path | None = None,
                 cciigs: Path | None = None, pciigs: Path | None = None) -> None:
        self.make = makefile
        self.root = root
        # GSOS61-76.  The MPW shell's current folder.  Make resolves targets
        # and dependencies against the makefile's folder (self.root); the
        # shell runs the commands, and `Directory` moves this for the
        # commands that follow.
        self.cwd = root
        self.asmiigs = asmiigs
        self.linkiigs = linkiigs
        self.makebin = makebin
        self.reziigs = reziigs
        self.cciigs = cciigs     # GSOS61-106
        self.pciigs = pciigs
        self.asm_flags: list[str] = []   # GSOS61-103: --asm-flag, added to each AsmIIGS command
        self.stack: list[str] = []

    def canon(self, name: str) -> str:
        """The rule's own spelling of `name`.  Ledger GSOS61-73: MPW runs on
        HFS, whose names are case-insensitive, and Make finds a target's rule the
        same way (ControlMgr: `Tool016` depends on `stattextproc.asm.obj`, built
        by the rule `StatTextProc.asm.obj`)."""
        if name in self.make.multi or name in self.make.rules:
            return name
        low = name.lower()
        for key in (*self.make.multi, *self.make.rules):
            if key.lower() == low:
                return key
        return name

    def has_rule(self, name: str) -> bool:
        return self.canon(name) in self.make.rules

    def build(self, target: str) -> None:
        target = self.canon(target)
        if target in self.stack:
            raise MakeError("cycle involving " + " -> ".join(self.stack + [target]))
        self.stack.append(target)
        if target in self.make.multi:
            any_commands = False
            for deps, commands in self.make.multi[target]:
                for dep in deps:
                    if self.has_rule(dep) or self.suffix_for(dep) is not None:
                        self.build(dep)
                    elif not Path(to_host(dep, self.root)).is_file():
                        raise MakeError(f"missing dependency {dep}")
                if commands:   # GSOS61-57: an aggregate ƒƒ line has none
                    any_commands = True
                    self.run_recipe(commands, {"targ": target, "deps": " ".join(deps),
                                               "default": "", "targdir": "", "depdir": ""})
            if not any_commands:
                # Ledger GSOS61-101.  No ƒƒ line gives commands, so the default
                # rule builds it, as for a commandless ƒ rule (GSOS61-57).
                # SetupFiles/ATInit: `{Objects} ƒƒ MakeFile` and
                # `atstart.oii ƒƒ ::ASP:...` name the objects that
                # `.oii ƒ .aii` assembles; atinit.oii was never built.
                matched = self.suffix_for(target)
                if matched is not None:
                    self.build_by_suffix(matched)
        elif target in self.make.rules:
            deps, commands = self.make.rules[target]
            for dep in deps:
                if self.has_rule(dep) or self.suffix_for(dep) is not None:
                    self.build(dep)
                elif not Path(to_host(dep, self.root)).is_file():
                    raise MakeError(f"missing dependency {dep}")
            mapping = {"targ": target, "deps": " ".join(deps),
                       "default": "", "targdir": "", "depdir": ""}
            if commands:
                self.run_recipe(commands, mapping)
            else:
                # GSOS61-57: no commands of its own.  A matching suffix rule
                # builds it; otherwise it is up to date once its dependencies are.
                matched = self.suffix_for(target)
                if matched is not None:
                    self.build_by_suffix(matched)
        else:
            matched = self.suffix_for(target)
            if matched is None:
                raise MakeError(f"no rule for {target}")
            self.build_by_suffix(matched)
        self.stack.pop()

    def build_by_suffix(self, matched) -> None:
        """Build a target by its default rule: the source, then the rule's other
        dependencies (GSOS61-89), then the commands."""
        dep, commands, mapping = matched
        for d in [dep] + mapping.get("extra deps", "").split():
            if self.has_rule(d) or self.suffix_for(d) is not None:
                self.build(d)
            elif not Path(to_host(d, self.root)).is_file():
                raise MakeError(f"missing dependency {d}")
        self.run_recipe(commands, mapping)

    def suffix_for(self, target: str):
        best_dir = ""
        dep_dir = ""
        name = target
        for key, source in self.make.directories.items():
            if target.startswith(key) and len(key) >= len(best_dir):
                best_dir = key
                dep_dir = source
                name = target[len(key):]
        for target_suffix, (dep_suffix, commands) in self.make.suffixes.items():
            # Ledger GSOS61-102.  A lone `.` is the empty suffix: `. ƒ .r` makes
            # Ahh from Ahh.r (A.U.G/CtlPanel/SoundCDEV/Sounds/Makefile).  It
            # matches a name whose last path part has no `.`, and only when the
            # source is there or has a rule: `Sounds ƒƒ Ahh ...` is an aggregate
            # with no Sounds.r, and a dependency like `MakeFile` is a file.
            if target_suffix == ".":
                leaf = re.split(r"[:/\\]", name)[-1]
                if not leaf or "." in leaf:
                    continue
                stem = name
                source = f"{dep_dir}{stem}{dep_suffix}"
                if not (self.has_rule(source) or Path(to_host(source, self.root)).is_file()):
                    continue
            elif name.endswith(target_suffix) and name != target_suffix:
                stem = name[:-len(target_suffix)]
            else:
                continue
            dependency = f"{dep_dir}{stem}{dep_suffix}"
            extra = " ".join(self.make.suffix_extra.get(target_suffix, []))
            mapping = {
                "default": stem,
                "targdir": best_dir,
                "depdir": dep_dir,
                "targ": target,
                "deps": (dependency + " " + extra).strip(),
                "extra deps": extra,   # a key no {Name} can spell
            }
            return dependency, commands, mapping
        return None

    def run_recipe(self, commands: list[str], mapping: dict[str, str]) -> None:
        if not commands:
            raise MakeError(f"rule for {mapping.get('targ', '?')} has no commands")
        for command in select_recipe(commands, mapping, self.make.variables, self.cwd):
            self.execute(command)

    def execute(self, line: str) -> None:
        # GSOS61-76.  Every command resolves its paths against self.root and
        # runs there, so a command runs with self.root at the shell's folder.
        saved = self.root
        self.root = self.cwd
        try:
            self._execute(line)
        finally:
            self.cwd = self.root
            self.root = saved

    def _execute(self, line: str) -> None:
        # GSOS61-82: backticks run as their command runs (Echo/Quote do their own,
        # word by word, in do_echo).
        first = tokenize(line)[:1]
        if first and tool_of(first[0]) not in ("echo", "quote") and "`" in line:
            line = run_backticks(line, self.root)
        stages = split_pipes(line)
        for stage in stages:
            tokens = tokenize(stage)
            if tokens and tool_of(tokens[0]) == "rez":
                self.do_rez(tokens)
                return
        if len(stages) != 1:
            raise MakeError(f"unsupported pipeline: {line}")
        tokens = tokenize(stages[0])
        if not tokens:
            return
        name = tool_of(tokens[0])
        if name in ASM_TOOLS and "-c" in tokens[1:]:
            self.run_asm_syntax_check(tokens)
        elif name in ASM_TOOLS:
            self.run_tool(self.asmiigs, "asmiigs", self.translate_asm(tokens))
        elif name in LINK_TOOLS:
            self.run_tool(self.linkiigs, "linkiigs", self.translate_link(tokens))
        elif name in MAKEBIN_TOOLS:
            self.run_makebin(tokens)
        elif name in COMPILERS and getattr(self, COMPILERS[name][0]) is not None:
            self.run_compile(name, tokens)
        elif name == "reziigs":
            self.do_reziigs(tokens[1:])
        elif name == "catenate":
            self.do_catenate(tokens[1:])
        elif name in ("echo", "quote"):
            self.do_echo(name, stages[0])
        elif name in ("duplicate", "dup"):
            # `dup` is Apple's alias for Duplicate: the GSFirmware makes end with
            # `dup Applesoft ::bin:Applesoft.bin` (logged in Applesoft.makeout).
            self.do_duplicate(tokens[1:])
        elif name == "duplicateiigs":
            self.do_duplicateiigs(tokens[1:])
        elif name == "setfile":
            self.do_setfile(tokens[1:])
        elif name == "overlayiigs":
            self.do_overlay(tokens)
        elif name == "makelibiigs":
            self.do_makelib(tokens)
        elif name == "filliigs":
            self.do_fill(tokens)
        elif name == "buildiwem":
            self.do_buildiwem(tokens)
        elif name == "directory":
            self.do_directory(tokens[1:])
        elif name == "delete":
            self.do_delete(tokens[1:])
        elif name == "rename":
            self.do_rename(tokens[1:])
        else:
            raise MakeError(f"MISSING-TOOL {tokens[0]}")

    def do_directory(self, args: list[str]) -> None:
        """GSOS61-76.  MPW `Directory FOLDER`: the folder the following commands
        run in (Patch2: `directory :::tl` / `asmiigs loading.asm` /
        `directory ::patch:patch2`)."""
        if len(args) != 1:
            raise MakeError(f"Directory: expected one folder, got {args}")
        folder = Path(to_host(args[0], self.root)).resolve()
        if not folder.is_dir():
            raise MakeError(f"Directory: no folder {args[0]}")
        self.root = folder

    def do_delete(self, args: list[str]) -> None:
        """GSOS61-76.  MPW `Delete [-i] [-y] [-p] NAME...`.  `-i` ignores a name
        that does not exist; `-y` answers yes; `-p` only reports."""
        ignore = False
        names = []
        for arg in args:
            low = arg.lower()
            if low == "-i":
                ignore = True
            elif low in ("-y", "-p", "-c"):
                continue
            elif low.startswith("-"):
                raise MakeError(f"Delete: unknown option {arg}")
            else:
                names.append(arg)
        for name in names:
            path = Path(to_host(name, self.root))
            if path.is_dir():
                shutil.rmtree(path)
            elif path.exists():
                path.unlink()
            elif not ignore:
                raise MakeError(f"Delete: {name} does not exist")

    def do_rename(self, args: list[str]) -> None:
        """GSOS61-76.  MPW `Rename [-y] OLD NEW` (GSToolbox/ROM: `rename -y rom.bin
        ROM.FE`).  Without `-y` an existing NEW is an error."""
        replace = False
        names = []
        for arg in args:
            if arg.lower() == "-y":
                replace = True
            elif arg.lower() in ("-n", "-c"):
                continue
            elif arg.startswith("-"):
                raise MakeError(f"Rename: unknown option {arg}")
            else:
                names.append(arg)
        if len(names) != 2:
            raise MakeError(f"Rename: expected OLD NEW, got {names}")
        old, new = (Path(to_host(n, self.root)) for n in names)
        if not old.exists():
            raise MakeError(f"Rename: {names[0]} does not exist")
        if new.exists() and not replace:
            raise MakeError(f"Rename: {names[1]} exists")
        os.replace(old, new)

    def run_asm_syntax_check(self, tokens: list[str]) -> None:
        """Ledger GSOS61-83.  MPW `AsmIIGS -c`: assemble for the side effects
        (GSToolbox/TextEdit/MakeFile: `AsmIIGS -c GenerateDump`, whose DUMP
        writes Include.Symbols) and keep no object.  asmiigs's own `-c` is
        case-sensitivity, so the option is not passed; the object goes to a
        scratch folder that is removed."""
        args = self.translate_asm([t for t in tokens if t != "-c"])
        kept: list[str] = []
        index = 0
        while index < len(args):
            if args[index] in ("-o", "--output") and index + 1 < len(args):
                index += 2
                continue
            kept.append(args[index])
            index += 1
        scratch = Path(tempfile.mkdtemp(prefix="mpwmake-c-"))
        try:
            self.run_tool(self.asmiigs, "asmiigs", kept + ["-o", str(scratch / "syntax.obj")])
        finally:
            shutil.rmtree(scratch, ignore_errors=True)

    def run_compile(self, name: str, tokens: list[str]) -> None:
        """Ledger GSOS61-106.  MPW `CIIgs` / `PascalIIgs SOURCE [options]`: the
        compiler writes `<object>.s`, asmiigs assembles it to the object."""
        tool, fixed, define_flag, dropped = COMPILERS[name]
        source = output = None
        extra: list[str] = []
        includes: list[str] = []
        index = 1
        while index < len(tokens):
            token, low = tokens[index], tokens[index].lower()
            nxt = tokens[index + 1] if index + 1 < len(tokens) else None
            if low == "-o" and nxt is not None:
                output, index = nxt, index + 2
            elif low == "-d" and define_flag and nxt is not None:
                extra.append(define_flag + nxt)
                index += 2
            elif low == "-i" and nxt is not None:
                includes.append(to_host(nxt, self.root))
                index += 2
            elif low in dropped:
                print(f"mpwmake: {tokens[0]} {token} dropped: its meaning is not yet measured "
                      f"(GSOS61-106)", file=sys.stderr)
                index += 1
            elif token.startswith("-"):
                raise MakeError(f"{tokens[0]} option {token} is not supported (GSOS61-106)")
            elif source is not None:
                raise MakeError(f"{tokens[0]}: more than one source ({source}, {token})")
            else:
                source, index = token, index + 1
        if source is None:
            raise MakeError(f"{tokens[0]}: no source file")
        src = Path(to_host(source, self.root))
        if output is None:
            obj = Path(str(src) + ".obj")
        else:
            host = Path(to_host(output, self.root))
            obj = host / (src.name + ".obj") if output.endswith(":") or host.is_dir() else host
        obj.parent.mkdir(parents=True, exist_ok=True)
        asm = Path(str(obj) + ".s")
        args = list(fixed) + extra
        for folder in includes + ([str(src.parent), str(obj.parent)] if tool == "pciigs" else []):
            args += ["-I", folder]
        self.run_tool(getattr(self, tool), tool, args + [str(src), "-o", str(asm)])
        self.run_tool(self.asmiigs, "asmiigs", [str(asm), "-o", str(obj)])

    def run_tool(self, program: Path | None, label: str, args: list[str]) -> None:
        if program is None:
            raise MakeError(f"{label} was not given on the mpwmake command line")
        for arg in args:
            if arg.startswith("-"):
                continue
            parent = Path(arg).parent
            if parent and str(parent) not in ("", "."):
                parent.mkdir(parents=True, exist_ok=True)
        outputs = [Path(args[i + 1]) for i in range(len(args) - 1) if args[i] in ("-o", "--output")]
        outputs = [o if o.is_absolute() else self.root / o for o in outputs]
        outputs = [o for o in outputs if not o.is_dir() and not str(o).endswith(("/", "\\", ":"))]

        def stamp(path: Path):
            try:
                st = path.stat()
                return (st.st_mtime_ns, st.st_size, st.st_ino)
            except OSError:
                return None
        before = {o: stamp(o) for o in outputs}
        result = subprocess.run([str(program), *args], cwd=self.root,
                                capture_output=True, text=True)
        if result.returncode != 0:
            detail = (result.stderr or result.stdout).strip()
            raise MakeError(f"{label} exited {result.returncode}: {detail}")
        # GSOS61-62.  Exit 0 is not success unless the named output was
        # written by this run: a stale file of that name is not a product.
        for output in outputs:
            now = stamp(output)
            if now is None or now == before[output]:
                raise MakeError(f"{label} exited 0 but did not write {output}")

    def run_makebin(self, tokens: list[str]) -> None:
        args = self.translate_makebin(tokens)
        for arg in args:
            if arg.startswith("-") or arg.startswith("ORG=") or arg.startswith("$"):
                continue
            Path(arg).parent.mkdir(parents=True, exist_ok=True)
        result = subprocess.run([sys.executable, str(self.makebin), *args],
                                cwd=self.root, capture_output=True, text=True)
        if result.returncode != 0:
            detail = (result.stderr or result.stdout).strip()
            raise MakeError(f"makebiniigs exited {result.returncode}: {detail}")

    def translate_asm(self, tokens: list[str]) -> list[str]:
        out: list[str] = []
        sources: list[str] = []
        out_dir: Path | None = None
        listing: str | None = None
        index = 1
        while index < len(tokens):
            token = tokens[index]
            # Ledger GSOS61-59.  MPW AsmIIGS's `-l` is a bare switch and
            # `-lo FILE` names the listing (ATResponder: `-l -lo
            # {Default}.lst`); `-font N,S`, `-pagesize N` and `-print WHAT`
            # only format a printed listing and are dropped with their value.
            # A bare `-l` with no `-lo` makes no build product and is dropped.
            if token.lower() == "-l":
                index += 1
                continue
            if token.lower() == "-lo" and index + 1 < len(tokens):
                listing = to_host(tokens[index + 1], self.root)
                index += 2
                continue
            # GSOS61-67.  GSFirmware's `AsmIIgs -h X.aii -wt -o X.obj`.  With
            # both dropped, Applesoft.make gives Applesoft.rel, Applesoft and
            # Applesoft.bin byte-identical to Apple's, so neither changes an
            # output byte.  GSOS61-92: -f neither -- with it dropped,
            # GS.OS/FSTs/AppleShare/MakeFile (plus the judgename.o its object
            # list omits) builds AppleShare.FST byte-identical to Apple's
            # Disk_4 SYSTEM/FSTS/APPLESHARE.FST.
            # GSOS61-71.  -unsafe passes unresolved references to the linker
            # (GSToolbox/TextEdit/*.aii), which asmiigs already does; -wi and
            # -w only quiet warnings.  StdFile's `-unsafe -w` without them:
            # SYSTEM/TOOLS/TOOL023 rebuilds byte-identical.
            # GSOS61-84.  Debugger/makefile's `AsmIIGS -t ...`: without it the
            # make links debug.init whose memory image equals the Apple-built
            # debug.init in the same folder.
            if token.lower() in ("-h", "-wt", "-unsafe", "-wi", "-w", "-t", "-f"):
                index += 1
                continue
            if token.lower() in ("-font", "-pagesize", "-print") and index + 1 < len(tokens):
                index += 2
                continue
            # GSOS61-62: `-define NAME=VALUE` is the long form of `-d`
            # (Sys.Resources: `asmiigs time.date.ctl -define seconds=1`).
            if token.lower() == "-define" or token == "-d" or (
                    token.startswith("-d") and len(token) > 2 and token[2] != "-"):
                bare = token == "-d" or token.lower() == "-define"
                if bare and index + 1 >= len(tokens):
                    raise MakeError(f"AsmIIGS {token} needs a value")
                spec = tokens[index + 1] if bare else token[2:]
                if bare:
                    index += 1
                for piece in spec.split(","):
                    piece = piece.strip()
                    if not piece or piece.startswith("&") or piece.split("=", 1)[0].startswith("&"):
                        continue
                    out.extend(["-D", piece])
                index += 1
                continue
            if token == "-i" or (token.startswith("-i") and len(token) > 2 and token[2] != "-"):
                include = tokens[index + 1] if token == "-i" else token[2:]
                if token == "-i":
                    index += 1
                out.extend(["-I", to_host(include, self.root)])
                index += 1
                continue
            # GSOS61-75.  An MPW path ending in `:` is a folder: `ASMIIGS -o
            # :obj: x.aii` (NoteSynth, NoteSeq, the MIDI drivers, Patch) writes
            # :obj:x.aii.obj.  The object name is set once the source is known.
            if token == "-o" and index + 1 < len(tokens) and tokens[index + 1].endswith(":"):
                out_dir = Path(to_host(tokens[index + 1], self.root))
                index += 2
                continue
            if token in ("-o", "-I", "-D"):
                out.append(token)
                index += 1
                if index < len(tokens):
                    out.append(to_host(tokens[index], self.root))
                    index += 1
                continue
            # GSOS61-62.  A Rosetta option (`--name`) passes through.  An MPW
            # option with no translation is refused: passed through, `-h`
            # (GSFirmware: `AsmIIgs -h Applesoft.aii -wt ...`) is asmiigs's
            # --help, which exits 0 and writes no object.
            if token.startswith("--"):
                out.append(token)
                index += 1
                continue
            if token.startswith("-") and len(token) > 1:
                raise MakeError(f"asmiigs: unknown option {token} (MPW AsmIIGS option not translated)")
            # GS/OS AsmIIGS lines end in the bare word `nowarn`.  It is not
            # an input file.
            if token.lower() == "nowarn":
                index += 1
                continue
            out.append(to_host(token, self.root))
            sources.append(out[-1])
            index += 1
        # Ledger GSOS61-54.  APW AsmIIGS with no -o writes <source>.obj
        # beside the source: the GS/OS makefiles name the object that way
        # (`atinit.aii.obj ƒ atinit.aii` / `asmiigs atinit.aii`, 235
        # rules).  asmiigs's own default is <stem>.omf.
        if out_dir is not None and "-o" not in out and len(sources) == 1:
            out_dir.mkdir(parents=True, exist_ok=True)
            out.extend(["-o", str(out_dir / (Path(sources[0]).name + ".obj"))])
        if "-o" not in out and len(sources) == 1:
            out.extend(["-o", sources[0] + ".obj"])
        if listing is not None:
            out.extend(["-l", listing])
        # Ledger GSOS61-56.  AsmIIGS searches the MPW shell variable
        # {AIIGSIncludes} (the APW macro directory) after its -i
        # directories: 218 GS/OS sources say `INCLUDE 'all.macros'` with no
        # path, and All.Macros.Make builds it as "{AIIGSIncludes}All.Macros".
        default_inc = self.make.variables.get("aiigsincludes", "").strip().strip('"')
        if default_inc:
            out.extend(["-I", to_host(default_inc, self.root)])
        # GSOS61-68.  MPW AsmIIGS never grows a branch (ASM-105).  With the
        # rule, listmgr.asm's code image is Apple's TOOL028 length ($1BD4, 10
        # bytes differ); asmiigs's default expansion gave $1BD7, 2416 differ.
        if "--no-branch-expand" not in out:
            out.insert(0, "--no-branch-expand")
        # Ledger ASM-112.  MPW AsmIIGS takes a size-less DS as DS.W: with the
        # rule, NetPrinterCDEV's `udfa ds namelen+5` reserves Apple's 74 bytes.
        if "--ds-words" not in out:
            out.insert(0, "--ds-words")
        # Ledger ASM-113.  MPW AsmIIGS encodes bits 16-23 of every MVN/MVP
        # operand: MidiTools' `mvp $FF,$FF` is `44 00 00` in Apple's TOOL032.
        if "--mv-long-banks" not in out:
            out.insert(0, "--mv-long-banks")
        # GSOS61-103: --asm-flag, ahead of the makefile's own arguments.
        for flag in reversed(self.asm_flags):
            if flag not in out:
                out.insert(0, flag)
        return out

    def translate_link(self, tokens: list[str]) -> list[str]:
        """Pass LinkIIGS arguments through.  ``-org`` stays an address."""
        out: list[str] = []
        file_flags = {"-o", "-m", "--map", "--orgmap", "-L", "--library", "--output"}
        raw_flags = {"-lseg", "-org", "--lseg-org", "-t", "--filetype", "-at",
                     "--auxtype", "--base", "--format", "--segname", "-l", "--lib",
                     "--cpu", "--tool", "--expect-segs"}
        # GSOS61-72.  MPW LinkIIGS `-l` is a bare switch: the link map goes to
        # standard output, which the GS/OS makefiles always redirect
        # (MenuMgr/ControlMgr `-l >map`, NoteSeq `-l > {LstDir}link.lst`,
        # MonitorCDEV `-l -s >Monitor.map`).  `-l` followed by a redirection,
        # another option or nothing is that switch, and an `-s` right after it
        # belongs to the listing.  The redirection target gets linkiigs's map.
        # `-l NAME` still links a library (linkiigs's own spelling).
        kept: list[str] = [tokens[0]] if tokens else []
        listing = False
        redirect = ""
        index = 1
        while index < len(tokens):
            token = tokens[index]
            nxt = tokens[index + 1] if index + 1 < len(tokens) else None
            if token in (">", ">>"):
                redirect = nxt or ""
                index += 2
                continue
            if token.startswith(">") and not token.startswith(">="):
                redirect = token.lstrip(">")
                index += 1
                continue
            if token == "-l" and (nxt is None or nxt.startswith("-") or nxt.startswith(">")):
                listing = True
                index += 1
                if nxt == "-s":
                    index += 1
                continue
            # Ledger M-link-opts.  `-w` / `-wN` is MPW LinkIIGS's warning switch
            # (FolderPriv, Logon `-w -x`; SetStart, Apple.Bowl `-w2 -x`): it changes
            # what is printed, not the file.  Dropped; an unresolved symbol stays an
            # error (LogonCDEV's makefile: "-w masks out missing-symbol errors!").
            if re.fullmatch(r"-w\d*", token):
                index += 1
                continue
            # `-a NAME=VALUE` (FindFileGS `-a period=20 -a mask=$0FF7`, the only use):
            # Apple's shipped FINDFILE keeps DAInterface.asm's own period/Mask equates
            # (10 00 FF 0F), so the option left those bytes alone; its meaning is not
            # otherwise recorded.  Dropped, said on stderr, nothing defined.
            if token == "-a" and nxt is not None and "=" in nxt:
                print(f"mpwmake: LinkIIGS -a {nxt} not applied (no recorded effect)", file=sys.stderr)
                index += 2
                continue
            kept.append(token)
            index += 1
        tokens = kept
        if listing and redirect:
            out.extend(["-m", to_host(redirect, self.root)])
        index = 1
        while index < len(tokens):
            token = tokens[index]
            # GSOS61-78.  MPW LinkIIGS `-lib FILE` searches a library (MakeLibIIGS
            # output): only the members the link needs are linked.  linkiigs
            # spells it `-L DIR -l NAME` (a bare name is tried last, LNK-13).
            # Passed through, getopt read `-l ib` and FILE became an object.
            if token.lower() == "-lib" and index + 1 < len(tokens):
                lib = Path(to_host(tokens[index + 1], self.root))
                out.extend(["-L", str(lib.parent), "-l", lib.name])
                index += 2
                continue
            if token in file_flags:
                out.append(token)
                index += 1
                if index < len(tokens):
                    out.append(to_host(tokens[index], self.root))
                    index += 1
                continue
            # GSOS61-64: `-lseg:KIND NAME` (NetworkCDEV) takes NAME raw, as
            # `-lseg NAME` does; it used to be translated as a host path.
            if token in raw_flags or token.lower().startswith("-lseg:"):
                out.append(token)
                index += 1
                if index < len(tokens) and not tokens[index].startswith("-"):
                    out.append(tokens[index])
                    index += 1
                continue
            if token.startswith("-"):
                out.append(token)
                index += 1
                continue
            out.append(to_host(token, self.root))
            index += 1
        # LNK-77: linkiigs --mpw is MPW LinkIIGS mode, so the MPW defaults live
        # in the linker instead of being composed here:
        #   GSOS61-65  a final GS/OS load file (no $E6/$F4/$EB records);
        #   GSOS61-66  ExpressLoad unless the line says -x (Applesoft.make
        #              `LinkIIgs Applesoft.obj` and Installer.Load start with
        #              ~ExpressLoad; NetworkCDEV's `-x` link has none);
        #   LNK-38     with no -lseg, one load segment per LOADNAME;
        #   LNK-41     library segments pulled in MPW's hash-table order.
        # An `-apw` line is an APW link, not LinkIIGS, and gets none of these.
        if "-apw" not in out:
            out.insert(0, "--mpw")
        return out

    def translate_makebin(self, tokens: list[str]) -> list[str]:
        out: list[str] = []
        index = 1
        while index < len(tokens):
            token = tokens[index]
            if token in ("-o", "--output", "--orgmap"):
                out.extend([token, to_host(tokens[index + 1], self.root)])
                index += 2
                continue
            if token == "--expect-segs":
                out.extend([token, tokens[index + 1]])
                index += 2
                continue
            if token.startswith("-"):
                out.append(token)
                index += 1
                continue
            if token.startswith("ORG=") or token.startswith("$"):
                out.append(token)
                index += 1
                continue
            out.append(to_host(token, self.root))
            index += 1
        return out

    def do_catenate(self, tokens: list[str]) -> None:
        files: list[str] = []
        mode = ""
        destination = ""
        index = 0
        while index < len(tokens):
            token = tokens[index]
            if token in (">", ">>"):
                mode = token
                destination = tokens[index + 1]
                index += 2
                continue
            if token.startswith(">>"):
                mode = ">>"
                destination = token[2:]
                index += 1
                continue
            if token.startswith(">") and not token.startswith(">="):
                mode = ">"
                destination = token[1:]
                index += 1
                continue
            files.append(token)
            index += 1
        if not mode or not destination:
            raise MakeError("Catenate needs > or >>")
        payload = b"".join(Path(to_host(name, self.root)).read_bytes() for name in files)
        dest = Path(to_host(destination, self.root))
        dest.parent.mkdir(parents=True, exist_ok=True)
        if mode == ">>":
            with dest.open("ab") as handle:
                handle.write(payload)
        else:
            dest.write_bytes(payload)

    def substitute_commands(self, text: str) -> str:
        """MPW command substitution (GSOS61-61 `Directory`; GSOS61-82 the rest
        of eval_backtick).  The words reach here with their quotes removed."""
        return re.sub(r"`([^`]*)`",
                      lambda match: eval_backtick(match.group(1).strip(), self.root), text)

    def do_echo(self, name: str, stage: str) -> None:
        """Ledger GSOS61-61.  ``Echo [-n] word...`` and ``Quote [-n] word...``.

        Console notes for the person running the build (GS.OS/Drivers/ATalk:
        ``echo "FileType = $BB  AuxType = $0110" >> {Worksheet}`` then
        ``quote `directory`atalk``).  The words go to stdout joined by one space;
        Quote wraps a word that holds a space or a shell special in '...'.
        ``> file`` / ``>> file`` writes or appends instead.  A redirection with no
        file is ``{Worksheet}`` unset: the console.  Host files end lines in LF.
        """
        words: list[tuple[str, bool]] = []
        current: list[str] = []
        quoted = False
        started = False
        quote = ""
        for char in stage:
            if quote:
                if char == quote:
                    quote = ""
                else:
                    current.append(char)
                continue
            if char in "\"'":
                quote = char
                quoted = started = True
                continue
            if char.isspace():
                if started:
                    words.append(("".join(current), quoted))
                    current, quoted, started = [], False, False
                continue
            current.append(char)
            started = True
        if quote:
            raise MakeError(f"unclosed quote in: {stage}")
        if started:
            words.append(("".join(current), quoted))
        words = [(self.substitute_commands(word), was) for word, was in words[1:]]
        newline = True
        if words and not words[0][1] and words[0][0].lower() == "-n":
            newline = False
            words = words[1:]
        mode = ""
        target = ""
        kept: list[str] = []
        index = 0
        while index < len(words):
            word, was = words[index]
            if not was and word in (">", ">>"):
                mode = word
                if index + 1 < len(words):
                    target = words[index + 1][0]
                index += 2
                continue
            if not was and (word.startswith(">>") or word.startswith(">")) and len(word) > 1:
                mode = ">>" if word.startswith(">>") else ">"
                target = word[len(mode):]
                index += 1
                continue
            kept.append(word)
            index += 1
        if name == "quote":
            special = set(" \t\"'{}[]()<>|&;#`∂Ä≤≥")
            kept = ["'" + word.replace("'", "'∂''") + "'"
                    if word == "" or any(c in special for c in word) else word
                    for word in kept]
        text = " ".join(kept) + ("\n" if newline else "")
        if mode and target:
            dest = Path(to_host(target, self.root))
            dest.parent.mkdir(parents=True, exist_ok=True)
            with dest.open("a" if mode == ">>" else "w", encoding="utf-8", newline="\n") as handle:
                handle.write(text)
            return
        sys.stdout.write(text)
        sys.stdout.flush()

    def do_duplicate(self, tokens: list[str]) -> None:
        # GSOS61-77.  `-d` copies only the data fork and `-r` only the resource
        # fork (EasyMount.make: `duplicate -y -d EasyMount.DataFork EasyMount` /
        # `duplicate -y -r EasyMount.RezFork EasyMount`).
        flags = {token.lower() for token in tokens if token.startswith("-")}
        args = [token for token in tokens if not token.startswith("-")]
        unknown = flags - {"-y", "-d", "-r", "-n", "-p"}
        if unknown:
            raise MakeError(f"Duplicate: unknown option {sorted(unknown)[0]}")
        if len(args) != 2:
            raise MakeError("Duplicate expects a source and a destination")
        data = "-d" in flags or "-r" not in flags
        rsrc = "-r" in flags or "-d" not in flags
        source = Path(to_host(args[0], self.root))
        dest = Path(to_host(args[1], self.root))
        dest.parent.mkdir(parents=True, exist_ok=True)
        if data:
            shutil.copyfile(source, dest)
            if meta_path(source).is_file():
                shutil.copyfile(meta_path(source), meta_path(dest))
        elif not dest.exists():
            dest.write_bytes(b"")
        if rsrc and data:
            copy_rsrc(source, dest)
        elif rsrc:
            if not rsrc_path(source).is_file():
                raise MakeError(f"Duplicate -r: {args[0]} has no resource fork")
            shutil.copyfile(rsrc_path(source), rsrc_path(dest))

    def do_duplicateiigs(self, tokens: list[str]) -> None:
        """``DuplicateIIGS [-y] [-m | -mac] source target``: MPW Duplicate for IIgs files.

        The scripts call it after a link as ``DuplicateIIGS -y -mac Debug.Init :`` (into the current
        directory), ``duplicateiigs -y -m SCSICD.Driver SCSICD.Driver`` (onto itself) and
        ``DuplicateIIGS BASIC.SYSTEM -Mac -Y BASIC.SYSTEM`` (flags in any order and case).  Here a
        file's bytes and its type sidecar are its whole IIgs identity, so the Mac-compatible form
        (-m / -mac) changes nothing and a copy onto the same file is a no-op.  A target that exists
        and is a different file is replaced only with -y (MPW would prompt).  A target that is a
        directory, or ``:``, receives the source under its own name.
        """
        overwrite = False
        args: list[str] = []
        for token in tokens:
            flag = token.lower()
            if flag == "-y":
                overwrite = True
            elif flag in ("-m", "-mac"):
                continue
            elif token.startswith("-") and len(token) > 1:
                raise MakeError(f"DuplicateIIGS: unsupported flag {token}")
            else:
                args.append(token)
        if len(args) != 2:
            raise MakeError("DuplicateIIGS expects a source and a target")
        source = Path(to_host(args[0], self.root))
        dest = Path(to_host(args[1], self.root))
        if not source.is_file():
            raise MakeError(f"DuplicateIIGS: {args[0]} does not exist")
        if dest.is_dir():
            dest = dest / source.name
        if dest.exists() and os.path.samefile(source, dest):
            return
        if dest.exists() and not overwrite:
            raise MakeError(f"DuplicateIIGS: {args[1]} exists; -y is needed to overwrite it")
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, dest)
        if meta_path(source).is_file():
            shutil.copyfile(meta_path(source), meta_path(dest))
        elif meta_path(dest).is_file():
            meta_path(dest).unlink()
        copy_rsrc(source, dest)

    def do_setfile(self, tokens: list[str]) -> None:
        path: Path | None = None
        file_type: int | None = None
        creator: str | None = None
        aux: int | None = None
        index = 0
        while index < len(tokens):
            token = tokens[index]
            if token in ("-t", "-c", "-a") and index + 1 >= len(tokens):
                raise MakeError(f"SetFile {token} needs a value")
            if token == "-t":
                file_type = parse_file_type(tokens[index + 1])
                index += 2
                continue
            if token == "-c":
                creator = tokens[index + 1]
                index += 2
                continue
            if token == "-a":
                aux = parse_int(tokens[index + 1])
                index += 2
                continue
            # Ledger GSOS61-95: `-m DATE` and `-d DATE` set the modification and
            # creation dates (`.` is now: make.p8 `setfile ... -m .`, make.MSDos).
            # Dates change no product byte and mpwmake keeps none; the value is
            # taken and dropped.
            if token in ("-m", "-d"):
                if index + 1 >= len(tokens):
                    raise MakeError(f"SetFile {token} needs a value")
                index += 2
                continue
            if token.startswith("-"):
                raise MakeError(f"unsupported SetFile flag {token}")
            if path is not None:
                raise MakeError("SetFile given more than one file")
            path = Path(to_host(token, self.root))
            index += 1
        if path is None:
            raise MakeError("SetFile needs a file")
        if not path.is_file():
            raise MakeError(f"SetFile target does not exist: {path}")
        info = read_meta(path)
        if file_type is not None:
            info["type"] = file_type
        if creator is not None:
            info["creator"] = creator
        if aux is not None:
            info["aux"] = aux
        write_meta(path, info)

    def do_rez(self, tokens: list[str]) -> None:
        """The linkOS ``echo | rez -m -t $70f9....`` line stamps a file type."""
        if "-m" not in tokens:
            raise MakeError("rez without -m is a resource compile, not a type stamp")
        path: Path | None = None
        creator = ""
        packed = ""
        index = 1
        while index < len(tokens):
            token = tokens[index]
            if token in ("-o", "-c", "-t") and index + 1 >= len(tokens):
                raise MakeError(f"rez {token} needs a value")
            if token == "-o":
                path = Path(to_host(tokens[index + 1], self.root))
                index += 2
                continue
            if token == "-c":
                creator = tokens[index + 1]
                index += 2
                continue
            if token == "-t":
                packed = tokens[index + 1]
                index += 2
                continue
            if token == "-m":
                index += 1
                continue
            if token.startswith("-"):
                raise MakeError(f"unsupported rez flag {token}")
            index += 1
        if path is None or not packed:
            raise MakeError("rez type stamp needs -o and -t")
        digits = packed[1:] if packed.startswith("$") else packed
        if len(digits) != 8 or any(char not in "0123456789abcdefABCDEF" for char in digits):
            raise MakeError(f"rez -t wants eight hex digits, got {packed}")
        if not path.is_file():
            raise MakeError(f"rez -o target does not exist: {path}")
        info = read_meta(path)
        info["creator"] = creator
        info["type"] = int(digits[2:4], 16)
        info["aux"] = int(digits[4:8], 16)
        write_meta(path, info)

    def do_reziigs(self, tokens: list[str]) -> None:
        """``RezIIGS [options] source.r -o FILE``: compile FILE's resource fork (GSOS61-63)."""
        out: str | None = None
        file_type: tuple[int, int] | None = None
        creator: str | None = None
        defines: list[tuple[str, str | None]] = []
        incs: list[str] = []
        sources: list[str] = []
        index = 0
        while index < len(tokens):
            token = tokens[index]
            flag = token.lower()
            if flag in ("-o", "-t", "-c", "-d", "-define", "-i", "-s") and index + 1 >= len(tokens):
                raise MakeError(f"RezIIGS {token} needs a value")
            if flag == "-o":
                out = tokens[index + 1]
            elif flag == "-t":
                file_type = rez_file_type(tokens[index + 1])
            elif flag == "-c":
                creator = tokens[index + 1]
            elif flag in ("-d", "-define"):
                name, sep, value = tokens[index + 1].partition("=")
                if not re.match(r"^[A-Za-z_][A-Za-z0-9_]*$", name):
                    raise MakeError(f"RezIIGS {token} wants NAME[=VALUE], got {tokens[index + 1]}")
                defines.append((name, value if sep else None))
            elif flag in ("-i", "-s"):
                incs.append(to_host(tokens[index + 1], self.root))
            elif flag == "-rd":
                # Suppress redeclaration warnings: nothing to translate.
                index += 1
                continue
            elif token.startswith("-") and len(token) > 1:
                raise MakeError(f"RezIIGS: unsupported option {token}")
            else:
                sources.append(token)
                index += 1
                continue
            index += 2
        if self.reziigs is None:
            raise MakeError("reziigs was not given on the mpwmake command line (--reziigs)")
        if out is None:
            raise MakeError("RezIIGS needs -o")
        if len(sources) != 1:
            raise MakeError(f"RezIIGS expects one source file, got {len(sources)}")
        source = Path(to_host(sources[0], self.root))
        if not source.is_file():
            raise MakeError(f"RezIIGS: {sources[0]} does not exist")
        target = Path(to_host(out, self.root))
        search = [str(source.parent), str(self.root), *incs]
        for var in ("riigsincludes", "rincludes"):
            value = self.make.variables.get(var, "")
            if value:
                search.append(to_host(value, self.root))
        target.parent.mkdir(parents=True, exist_ok=True)
        fork = rsrc_path(target)
        fork.unlink(missing_ok=True)   # a failed compile leaves no stale fork
        with tempfile.TemporaryDirectory(prefix="mpwmake-rez-") as tmp:
            compile_src = source
            if defines:
                # reziigs has no command-line define: a prelude that defines,
                # then includes the source from its own directory (first in search).
                lines = [f"#define {n} {v}" if v is not None else f"#define {n}" for n, v in defines]
                compile_src = Path(tmp) / "prelude.r"
                compile_src.write_text("\n".join(lines) + f'\n#include "{source.name}"\n',
                                       encoding="mac_roman", newline="\n")
            args: list[str] = []
            for directory in search:
                args += ["-I", directory]
            args += ["-o", str(fork), str(compile_src)]
            self.run_tool(self.reziigs, "reziigs", args)
        if not target.exists():
            target.write_bytes(b"")
        if file_type is not None or creator is not None:
            info = read_meta(target)
            if file_type is not None:
                info["type"], info["aux"] = file_type
            if creator is not None:
                info["creator"] = creator
            write_meta(target, info)

    def do_overlay(self, tokens: list[str]) -> None:
        """Copy source bytes onto a base image at ``-a``.  Extend with zeros."""
        files: list[str] = []
        address: int | None = None
        index = 1
        while index < len(tokens):
            token = tokens[index]
            if token == "-a":
                if index + 1 >= len(tokens):
                    raise MakeError("OverlayIIGS -a needs an address")
                address = parse_int(tokens[index + 1])
                index += 2
                continue
            if token.startswith("-"):
                raise MakeError(f"unsupported OverlayIIGS flag {token}")
            files.append(token)
            index += 1
        if len(files) != 2 or address is None or address < 0:
            raise MakeError("OverlayIIGS wants a source, a destination and -a")
        source = Path(to_host(files[0], self.root)).read_bytes()
        dest_path = Path(to_host(files[1], self.root))
        dest = bytearray(dest_path.read_bytes() if dest_path.is_file() else b"")
        end = address + len(source)
        if len(dest) < end:
            dest.extend(bytes(end - len(dest)))
        dest[address:end] = source
        dest_path.parent.mkdir(parents=True, exist_ok=True)
        dest_path.write_bytes(dest)

    def do_fill(self, tokens: list[str]) -> None:
        """Pad a file with zeros.  ``-s`` sets the size.  ``-c`` creates it.
        A bare name is one ROM bank, ``$10000`` bytes."""
        path: str | None = None
        size = 0x10000
        create = False
        index = 1
        while index < len(tokens):
            token = tokens[index]
            if token == "-s":
                if index + 1 >= len(tokens):
                    raise MakeError("FillIIGS -s needs a size")
                size = parse_int(tokens[index + 1])
                index += 2
                continue
            if token == "-c":
                create = True
                index += 1
                continue
            if token.startswith("-"):
                raise MakeError(f"unsupported FillIIGS flag {token}")
            if path is not None:
                raise MakeError("FillIIGS given more than one file")
            path = token
            index += 1
        if path is None or size < 0:
            raise MakeError("FillIIGS needs a file")
        dest = Path(to_host(path, self.root))
        dest.parent.mkdir(parents=True, exist_ok=True)
        if create or not dest.is_file():
            dest.write_bytes(bytes(size))
            return
        data = dest.read_bytes()
        if len(data) < size:
            dest.write_bytes(data + bytes(size - len(data)))

    def do_makelib(self, tokens: list[str]) -> None:
        """Write a LIBDICT plus the member objects, in the order given."""
        output = ""
        objects: list[str] = []
        index = 1
        while index < len(tokens):
            token = tokens[index]
            if token == "-l":
                if index + 1 >= len(tokens):
                    raise MakeError("MakeLibIIGS -l needs a library path")
                output = tokens[index + 1]
                index += 2
                continue
            if token == "-r":
                index += 1
                continue
            if token.startswith("-"):
                raise MakeError(f"unsupported MakeLibIIGS flag {token}")
            objects.append(token)
            index += 1
        if not output or not objects:
            raise MakeError("MakeLibIIGS wants -l and at least one object")
        members = [Path(to_host(name, self.root)).read_bytes() for name in objects]
        library = _make_library(objects, members)   # GSOS61-79: Apple's LIBDICT
        dest = Path(to_host(output, self.root))
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(library)

    def do_buildiwem(self, tokens: list[str]) -> None:
        """Reduce a PostScript source the way BuildIWEm's editor script does.

        No argument reads ``IWEm.src`` and writes ``IWEm``.  One argument
        is the source; a trailing ``.src`` is removed for the output name.
        """
        args = [token for token in tokens[1:] if not token.startswith("-")]
        if len(args) > 1:
            raise MakeError("BuildIWEm accepts one file")
        source_name = args[0] if args else "IWEm.src"
        if source_name.lower().endswith(".src"):
            dest_name = source_name[:-4]
        else:
            dest_name = "IWEm"
        source = Path(to_host(source_name, self.root))
        if not source.is_file():
            raise MakeError(f"BuildIWEm cannot read {source_name}")
        raw = source.read_bytes()
        try:
            text = raw.decode("utf-8")
        except UnicodeDecodeError:
            text = raw.decode("mac_roman")
        text = text.replace("\r\n", "\n").replace("\r", "\n")
        dest = Path(to_host(dest_name, self.root))
        dest.parent.mkdir(parents=True, exist_ok=True)
        # GSOS61-74.  The MPW editor saves Mac returns: Apple's shipped
        # SYSTEM/DRIVERS/IWEM ends every line with CR, and with CR this
        # output is byte-identical to it.
        dest.write_bytes(reduce_iwem(text).replace("\n", "\r").encode("mac_roman"))


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Build one target from an MPW makefile")
    parser.add_argument("--file", type=Path, required=True, help="MPW makefile")
    parser.add_argument("--target", required=True, help="target to build")
    parser.add_argument("--root", type=Path, default=Path("."), help="directory of relative paths")
    parser.add_argument("--asmiigs", type=Path, help="asmiigs executable")
    parser.add_argument("--linkiigs", type=Path, help="linkiigs executable")
    parser.add_argument("--reziigs", type=Path, help="reziigs executable (RezIIGS)")
    parser.add_argument("--cciigs", type=Path, help="cciigs executable (MPW CIIgs; GSOS61-106)")
    parser.add_argument("--pciigs", type=Path, help="pciigs executable (MPW PascalIIgs; GSOS61-106)")
    parser.add_argument("--makebin", type=Path,
                        help="makebiniigs.py (default: beside this script)")
    parser.add_argument("--var", action="append", default=[], metavar="NAME=VALUE",
                        help="an MPW shell variable, e.g. AIIGSIncludes=DIR (repeatable; "
                             "a makefile assignment of the same name overrides it)")
    parser.add_argument("--vars-script", action="append", default=[], type=Path, metavar="FILE",
                        help="an MPW script of `set NAME VALUE ;export NAME` lines, run after "
                             "--var (GS.OS/Scripts/GSOSvariables); repeatable")
    # Ledger GSOS61-103: the gsos61 make sweep passes --asm-flag=-MD to learn which
    # sources (and includes) each product was assembled from.
    parser.add_argument("--asm-flag", action="append", default=[], metavar="FLAG",
                        help="a flag added to every AsmIIGS command the makefile runs, e.g. "
                             "--asm-flag=-MD (repeatable)")
    args = parser.parse_args(argv)
    makebin = args.makebin or Path(__file__).with_name("makebiniigs.py")
    try:
        text = decode_text(args.file.read_bytes())
        makefile = Makefile()
        # GSOS61-56: the shell's exported variables come first, so the
        # makefile's own assignments override them, as in MPW Make.
        for item in args.var:
            name, sep, value = item.partition("=")
            if not sep or not re.match(r"^[A-Za-z_][A-Za-z0-9_]*$", name):
                raise MakeError(f"--var wants NAME=VALUE, got {item}")
            makefile.variables[name.lower()] = value
        for script in args.vars_script:
            load_vars_script(script.read_bytes(), makefile.variables)
        makefile.parse(text)
        driver = Driver(makefile, args.root.resolve(), args.asmiigs, args.linkiigs, makebin,
                        args.reziigs, args.cciigs, args.pciigs)
        driver.asm_flags = list(args.asm_flag)   # GSOS61-103
        driver.build(expand_target(args.target, makefile.variables))
    except MakeError as exc:
        print(f"mpwmake: {exc}", file=sys.stderr)
        return 1
    except OSError as exc:
        print(f"mpwmake: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
