#!/usr/bin/env python3
"""Assemble, link and execute the stdlib sprite blit macros.

The caller runs with a nonzero DBR and a nonzero caller direct page, at two
different load banks, with source and mask data in other banks. The write log
is checked byte for byte. A second, instrumented build enters _BlitMasked
again from inside an active expansion to prove that each expansion has its
own stack frame.
"""
import argparse
import json
import pathlib
import re
import subprocess
import tempfile

SCREEN = 0xE12000
STRIDE = 160
RESULT = 0x003000
FLAG = 0x003040
COUNT = 0x003042


def run(cmd):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True,
                       encoding="utf-8", errors="replace", timeout=120)
    if r.returncode != 0:
        raise RuntimeError("Command failed (rc=%d): %s\nSTDOUT:\n%s\nSTDERR:\n%s"
                           % (r.returncode, " ".join(str(c) for c in cmd),
                              r.stdout, r.stderr))
    return r


def macro_body(macro_text, name):
    m = re.search(r"^\s+MACRO\s*\n(&lab\s+" + re.escape(name) +
                  r"\b.*?)^\s+MEND\s*$", macro_text, re.M | re.S)
    if not m:
        raise AssertionError("macro %s not found" % name)
    return m


def audit(macro_text):
    for name in ("_CalcSHRAddr", "_BlitRect", "_BlitMasked", "_ClearRect"):
        for line in macro_body(macro_text, name).group(1).splitlines():
            code = line.split(";", 1)[0].strip()
            if re.match(r"(?:[@\w&]+\s+)?(?:ds|dc|db|dw|dcb)(?:\.\w+)?(?:\s|$)",
                        code, re.I):
                raise AssertionError("%s contains inline storage: %s" % (name, line))


# (kind, x, y, width, height, source offset)
CASES = [
    ("masked", 2, 1, 8, 3, 0),
    ("masked", 3, 5, 8, 3, 0),
    ("masked", 4, 9, 8, 3, 1),
    ("masked", 5, 13, 5, 3, 1),
    ("masked", 157, 199, 3, 1, 0),   # last line, right edge
    ("masked", 10, 18, 1, 3, 1),
    ("masked", 11, 22, 2, 2, 0),
    ("rect", 20, 26, 4, 2, 0),
    ("rect", 21, 29, 3, 2, 1),
    ("clear", 30, 32, 4, 2, 0),
    ("clear", 31, 35, 3, 2, 0),
    ("cross", 40, 38, 4, 3, 0),
    ("masked", 50, 42, 0, 2, 0),
    ("masked", 50, 45, 4, 0, 0),
]

MASK_ROW = bytes([0xFF, 0xFF,   # fully opaque word
                  0x00, 0x00,   # fully transparent word
                  0xF0, 0x0F,   # partial nibbles
                  0xFF, 0x00])  # one opaque byte, one transparent byte


def sprite_data(width, height, seed):
    src = bytearray()
    mask = bytearray()
    for row in range(height):
        for col in range(width):
            src.append(((row * 37 + col * 53 + seed * 29) % 254) + 1)
            m = MASK_ROW[col % len(MASK_ROW)]
            if row == 2 and col % 3 == 0:
                m = 0xA5
            mask.append(m)
    return bytes(src), bytes(mask)


def dc(label, data):
    out = [label + " ENTRY"]
    for i in range(0, len(data), 16):
        out.append("        DC.B " + ",".join("$%02X" % b for b in data[i:i + 16]))
    return out


class Program:
    def __init__(self):
        self.expected = {}
        self.patches = []
        self.windows = []
        self.initial = {}

    def apply(self, kind, x, y, w, h, src=b"", mask=b"", color=0):
        for row in range(max(h, 1)):
            yy = y + row
            base = SCREEN + yy * STRIDE
            lo = max(0, x - 1)
            hi = min(STRIDE - 1, x + max(w, 1))
            data = bytearray()
            for xx in range(lo, hi + 1):
                addr = base + xx
                if addr not in self.initial:
                    v = (0xC3 ^ (xx * 7 + yy * 11)) & 0xFF
                    self.initial[addr] = v
                    self.expected[addr] = v
                data.append(self.initial[addr])
            self.patches.append((base + lo, bytes(data)))
            if h > 0 and w > 0:
                self.windows.append((base + x, base + x + w - 1))
        for row in range(h):
            for col in range(w):
                addr = SCREEN + (y + row) * STRIDE + x + col
                i = row * w + col
                d = self.expected[addr]
                if kind in ("masked", "cross"):
                    self.expected[addr] = ((d & ~mask[i]) | (src[i] & mask[i])) & 0xFF
                elif kind == "rect":
                    self.expected[addr] = src[i]
                elif kind == "clear":
                    self.expected[addr] = color


def set_dbr(dbr):
    return ["        PEA $%02X%02X" % (dbr, dbr),
            "        PLB",
            "        PLB"]


def check_state(tag, dbr, dp):
    return [
        "        TDC",
        "        CMP #$%04X" % dp,
        "        BEQ dp_ok_%s" % tag,
        "        BRK #$01",
        "dp_ok_%s PHB" % tag,
        "        PHB",
        "        PLA",
        "        AND #$00FF",
        "        CMP #$%04X" % dbr,
        "        BEQ db_ok_%s" % tag,
        "        BRK #$02",
        "db_ok_%s ANOP" % tag,
    ]


def make_program(dbr, nested, pads):
    p = Program()
    pixels = []
    masks = []
    calls = [[], []]
    for i, (kind, x, y, w, h, off) in enumerate(CASES):
        src, mask = sprite_data(w, h, i + 1)
        p.apply(kind, x, y, w, h, src, mask, color=0x6B)
        suffix = "+%d" % off if off else ""
        sname = "Pix%d%s" % (i, suffix)
        mname = "Msk%d%s" % (i, suffix)
        if kind == "cross":
            p.patches.append((0x05FFFD, src))
            p.patches.append((0x06FFFE, mask))
            sname, mname = "$05FFFD", "$06FFFE"
        elif kind != "clear":
            pad = b"\xEE" * off
            pixels += dc("Pix%d" % i, pad + src or b"\xEE")
            masks += dc("Msk%d" % i, pad + mask or b"\xEE")
        if kind == "rect":
            line = "        _BlitRect %s,%d,%d,%d,%d" % (sname, x, y, w, h)
        elif kind == "clear":
            line = "        _ClearRect %d,%d,%d,%d,$6B" % (x, y, w, h)
        else:
            label = "Labeled " if i == 0 else "        "
            line = "%s_BlitMasked %s,%s,%d,%d,%d,%d" % (label, sname, mname, x, y, w, h)
        calls[i % 2].append(line)

    # The pixel data used by _SpriteInit must start at the segment bases.
    assert pixels[0] == "Pix0 ENTRY" and masks[0] == "Msk0 ENTRY"

    # Drawing the same sprite a second time must leave the same pixels.
    _, x, y, w, h, _ = CASES[0]
    calls[1].append("        _BlitMasked Pix0,Msk0,%d,%d,%d,%d" % (x, y, w, h))

    dp = 0x0420
    dbr2 = dbr + 1
    lines = [
        "        MACHINE 65816",
        "        LONGA   ON",
        "        LONGI   ON",
        "        CASE    ON",
        "        INCLUDE 'graphics/sprites.macros.asm'",
        "MAIN    START",
    ]
    lines += set_dbr(dbr)
    lines += ["        LDA #$%04X" % dp, "        TCD", "        JSL DrawA"]
    lines += check_state("a", dbr, dp)
    lines += set_dbr(dbr2)
    lines += ["        JSL DrawB"]
    lines += check_state("b", dbr2, dp)
    # _SpriteInit addresses the sprite structure through DBR.
    lines += set_dbr(0)
    lines += [
        "        _SpriteInit $3000,8,3,Pix0,Msk0",
        "        LDA #$600D",
        "        STA >$00302A",
        "        STP",
        "        ENDP",
    ]
    # Fill the remainder of each bank so the next segment starts in the next bank.
    lines += ["DrawA   START"] + calls[0] + ["        RTL", "        DS %d,0" % pads[0], "        ENDP"]
    lines += ["DrawB   START"] + calls[1] + ["        RTL", "        DS %d,0" % pads[1], "        ENDP"]
    lines += ["PixData DATA"] + pixels + ["        DS %d,0" % pads[2], "        END"]
    lines += ["MskData DATA"] + masks + ["        END"]

    if nested:
        nsrc = bytes([0x12, 0x34, 0x56, 0x78, 0x9A])
        nmask = bytes([0xF0, 0xFF, 0x00, 0x3C, 0x81])
        p.apply("masked", 70, 50, 5, 1, nsrc, nmask)
        lines += [
            "NestHook START",
            "        LDA >$%06X" % FLAG,
            "        BEQ nest_done",
            "        LDA #0",
            "        STA >$%06X" % FLAG,
            "        LDA >$%06X" % COUNT,
            "        INC A",
            "        STA >$%06X" % COUNT,
            "        _BlitMasked NestPix,NestMask,70,50,5,1",
            "nest_done",
            "        RTL",
            "        ENDP",
            "NestData DATA",
        ]
        lines += dc("NestPix", nsrc) + dc("NestMask", nmask)
        lines += ["        END"]
    lines.append("        END")
    return p, lines


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--as", dest="asm", required=True)
    ap.add_argument("--ln", required=True)
    ap.add_argument("--sim", required=True)
    ap.add_argument("--stdlib", default="")
    args = ap.parse_args()

    root = pathlib.Path(__file__).resolve().parents[3]
    stdlib = pathlib.Path(args.stdlib) if args.stdlib else root / "stdlib"
    macro_text = (stdlib / "graphics" / "sprites.macros.asm").read_text()

    with tempfile.TemporaryDirectory() as td:
        tmp = pathlib.Path(td)
        runs = [
            # load address, DBR, nested
            (0x010000, 0x0A, False),
            (0x080000, 0x0C, True),
        ]
        for n, (load, dbr, nested) in enumerate(runs):
            inc = stdlib
            if nested:
                inc = tmp / "nested"
                (inc / "graphics").mkdir(parents=True)
                m = macro_body(macro_text, "_BlitMasked")
                text = m.group(1)
                anchor = "\n@bm_skip\n"
                if anchor not in text:
                    raise AssertionError("cannot find the loop point to nest into")
                hook = (anchor +
                        "        php\n"
                        "        pha\n"
                        "        phx\n"
                        "        phy\n"
                        "        jsl NestHook\n"
                        "        ply\n"
                        "        plx\n"
                        "        pla\n"
                        "        plp\n")
                text = text.replace(anchor, hook, 1)
                modified = macro_text[:m.start(1)] + text + macro_text[m.end(1):]
                (inc / "graphics" / "sprites.macros.asm").write_text(
                    modified, encoding="ascii", newline="\n")

            src = tmp / ("blit%d.s" % n)
            obj = tmp / ("blit%d.omf" % n)
            exe = tmp / ("blit%d.s16" % n)
            mp = tmp / ("blit%d.map" % n)
            log = tmp / ("blit%d.writes" % n)

            def build(pads):
                prog, text = make_program(dbr, nested, pads)
                src.write_text("\n".join(text) + "\n", encoding="ascii", newline="\n")
                # The unmodified library must fit short branches. The instrumented
                # copy adds a hook inside the loop, so allow branch relaxation.
                relax = [] if nested else ["--no-branch-expand"]
                r = run([args.asm, *relax, "-I", inc, src, "-o", obj])
                if "warning" in (r.stdout + r.stderr).lower():
                    raise AssertionError("assembler warning:\n" + r.stdout + r.stderr)
                run([args.ln, obj, "-o", exe, "-m", mp])
                # The linker inserts filler when a segment would cross a bank
                # boundary at its link address, and the simulator loads the
                # resulting single segment contiguously.
                maptext = mp.read_text(errors="replace")
                found = {}
                pos = load
                for line in maptext.splitlines():
                    mm = re.match(r"(\S+)\s+\$[0-9A-Fa-f]+\s+\$([0-9A-Fa-f]+)\s+"
                                  r"\$[0-9A-Fa-f]+\s+(\d+)\s+", line)
                    if mm and int(mm.group(3)):
                        start = load + int(mm.group(2), 16)
                        size = int(mm.group(3))
                        found[mm.group(1).lower()] = (start, size)
                        pos = max(pos, start + size)
                return prog, found, pos, maptext

            # Subtract the 16 bytes of padding already present in this build.
            pads = []
            for segname in ("drawa", "drawb", "pixdata"):
                _, found, _, maptext = build(pads + [16] * (3 - len(pads)))
                if segname not in found:
                    raise AssertionError("segment %s missing from map:\n%s"
                                         % (segname, maptext))
                start, size = found[segname]
                end = start + size - 16
                pads.append(0x10000 - (end & 0xFFFF))
            p, found, cursor, maptext = build(pads)
            bases = {name: pos for name, (pos, size) in found.items()}
            for name in ("main", "drawa", "drawb", "pixdata", "mskdata"):
                if name not in bases:
                    raise AssertionError("segment %s missing from map:\n%s"
                                         % (name, maptext))
            banks = [bases[name] >> 16 for name in
                     ("main", "drawb", "pixdata", "mskdata")]
            if len(set(banks)) != 4 or dbr in banks or dbr + 1 in banks:
                raise AssertionError("expected separate code, data and DBR banks: %r"
                                     % {k: hex(v) for k, v in bases.items()})

            cmd = [args.sim, "--check-sp", "--check-writes",
                   "--writes=" + str(log)]
            for lo, hi in sorted(set(p.windows)):
                cmd.append("--allow-write=%06X-%06X" % (lo, hi))
            cmd.append("--allow-write=%06X-%06X" % (RESULT, RESULT + 0x4F))
            if len(p.patches) + 1 > 64:
                raise AssertionError("too many patches")
            for addr, blob in p.patches:
                cmd.append("--patch=%06X=%s" % (addr, blob.hex()))
            if nested:
                cmd.append("--patch=%06X=0100" % FLAG)
            cmd += [exe, "%06X" % load, "00302A:16=600D"]
            if nested:
                cmd.append("%06X:16=0001" % COUNT)
            run(cmd)

            memory = dict(p.initial)
            for raw in log.read_text().splitlines():
                rec = json.loads(raw)
                addr = int(rec["addr"].lstrip("$"), 16)
                val = int(rec["val"].lstrip("$"), 16)
                if load <= addr < cursor:
                    raise AssertionError("write into the loaded image at $%06X" % addr)
                if addr >= 0x10000 and not (SCREEN <= addr < SCREEN + STRIDE * 200):
                    raise AssertionError("unexpected write at $%06X" % addr)
                if 0x0420 <= addr < 0x0520:
                    raise AssertionError("write to caller direct page at $%06X" % addr)
                memory[addr] = val

            bad = []
            for addr in sorted(p.expected):
                if memory.get(addr) != p.expected[addr]:
                    bad.append("$%06X: expected $%02X, got $%02X" %
                               (addr, p.expected[addr], memory.get(addr, 0)))
            if bad:
                raise AssertionError("destination mismatch (%d bytes):\n%s" %
                                     (len(bad), "\n".join(bad[:40])))

            def rd(addr, size=4):
                return sum(memory.get(addr + j, 0) << (8 * j) for j in range(size))

            if rd(RESULT + 8) != bases["pixdata"] or rd(RESULT + 12) != bases["mskdata"]:
                raise AssertionError(
                    "_SpriteInit stored pointers $%08X/$%08X, expected $%08X/$%08X"
                    % (rd(RESULT + 8), rd(RESULT + 12),
                       bases["pixdata"], bases["mskdata"]))
            print("  PASS  load $%06X, DBR $%02X/$%02X, banks %s%s: %d screen bytes"
                  % (load, dbr, dbr + 1,
                     ",".join("$%02X" % b for b in banks),
                     ", nested" if nested else "", len(p.expected)))

        audit(macro_text)
    print("PASS: stdlib_blit_masked")


if __name__ == "__main__":
    main()
