#!/usr/bin/env python3
"""gen_xmasdata.py - generate validation/xmas2026/xmasdata.s (ROS-4).

Writes the constant tables the Rosetta Christmas 2026 demo assembles in (no
runtime file loads): five 256-byte Ensoniq 5503 DOC wavetables (no zero bytes:
a zero sample halts a DOC oscillator), the public-domain "Carol of the Bells"
(Leontovych, 1914) arrangement as per-voice (note, ticks) streams, the DOC
frequency table, an 8x8 font for the 320-mode scroller, sine tables and the
star / tree outlines.  The generated file is committed, so the demo builds
with Rosetta alone; rerun this script only to change the tables.

    python3 gen_xmasdata.py [OUTDIR]    (writes xmasdata.s and xmasequ.s)
"""
import math

out = []
def emit(s=""):
    out.append(s)

def bytes_dc(label, data, per=16):
    emit(label)
    for i in range(0, len(data), per):
        emit("        dc      h'" + "".join("%02X" % b for b in data[i:i + per]) + "'")

def words_dc(label, data, per=8):
    emit(label)
    for i in range(0, len(data), per):
        emit("        dc      i2'" + ",".join(str(w & 0xFFFF) for w in data[i:i + per]) + "'")

def clamp(v):
    return max(1, min(255, int(round(v))))

# --- DOC wavetables (256 bytes each, 1..255, centre 128) -------------------
sine = [clamp(128 + 110 * math.sin(2 * math.pi * i / 256)) for i in range(256)]
bell = [clamp(128 + 70 * math.sin(2 * math.pi * i / 256) + 35 * math.sin(2 * math.pi * 2 * i / 256)
              + 22 * math.sin(2 * math.pi * 5 * i / 256)) for i in range(256)]
pad = [clamp(128 + 60 * (1 - 4 * abs((i / 256.0) - 0.5) - 0) + 40 * math.sin(2 * math.pi * 3 * i / 256) * 0.4)
       for i in range(256)]
bass = [clamp(128 + 80 * math.sin(2 * math.pi * i / 256) + 30 * ((i / 128.0) - 1)) for i in range(256)]
seed = 0x1D2C
noise = []
for i in range(256):
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
    noise.append(clamp(128 + ((seed >> 16) % 160) - 80))
waves = sine + bell + pad + bass + noise

# --- DOC frequency table ---------------------------------------------------
# 32 oscillators enabled: sample rate 7.15909 MHz / 8 / 34 = 26320 Hz.  A
# 256-byte table at resolution 0 steps the address by accumulator bit 9, so
# f = SR * FC / 2^17, FC = f * 131072 / SR.
SR = 7159090 / 8 / 34
def fc(midi):
    f = 440.0 * 2 ** ((midi - 69) / 12.0)
    return int(round(f * 131072 / SR))
freq = [0] + [fc(n) for n in range(1, 128)]

# --- Carol of the Bells (public domain), G minor, 3/4 ----------------------
Q, E = 20, 10      # quarter / eighth in 60 Hz ticks
H3 = 3 * Q
N = {}
names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
for o in range(0, 9):
    for i, nm in enumerate(names):
        N[nm + str(o)] = 12 * (o + 1) + i
N.update({k.replace('A#', 'Bb').replace('D#', 'Eb'): v for k, v in list(N.items())})
R = 0
ost = [(N['Bb4'], Q), (N['A4'], E), (N['Bb4'], E), (N['G4'], Q)]
lead = []
for bar in range(24):
    lead += ost
bassline = []
for bar in range(24):
    if bar < 4:
        bassline.append((R, H3))
    else:
        bassline.append(([N['G2'], N['F2'], N['Eb2'], N['D2']][bar % 4], H3))
pad1, pad2 = [], []
for bar in range(24):
    if bar < 8:
        pad1.append((R, H3)); pad2.append((R, H3))
    else:
        pad1.append(([N['D4'], N['C4'], N['Bb3'], N['A3']][bar % 4], H3))
        pad2.append(([N['G3'], N['A3'], N['G3'], N['F#3']][bar % 4], H3))
hark = ['D5', 'D5', 'D5', 'D5', 'C5', 'Bb4', 'C5', 'C5', 'C5', 'C5', 'Bb4', 'A4',
        'Bb4', 'Bb4', 'Bb4', 'Bb4', 'A4', 'G4', 'A4', 'A4', 'A4', 'A4', 'G4', 'F#4']
bell2 = [(R, H3)] * 16 + [(N[n], Q) for n in hark]
sleigh = []
for bar in range(24):
    if bar < 8:
        sleigh.append((R, H3))
    else:
        sleigh += [(96, Q), (90, Q), (90, Q)]

def stream(label, ev):
    data = []
    for n, d in ev:
        data += [n, d]
    data += [255, 0]
    bytes_dc(label, data)

# --- 8x8 font (5x7 glyphs) -------------------------------------------------
G = {
 ' ': ["     "] * 7,
 'A': [" ### ", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"],
 'B': ["#### ", "#   #", "#   #", "#### ", "#   #", "#   #", "#### "],
 'C': [" ### ", "#   #", "#    ", "#    ", "#    ", "#   #", " ### "],
 'D': ["#### ", "#   #", "#   #", "#   #", "#   #", "#   #", "#### "],
 'E': ["#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#####"],
 'F': ["#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#    "],
 'G': [" ### ", "#   #", "#    ", "# ###", "#   #", "#   #", " ####"],
 'H': ["#   #", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"],
 'I': [" ### ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### "],
 'J': ["  ###", "   # ", "   # ", "   # ", "   # ", "#  # ", " ##  "],
 'K': ["#   #", "#  # ", "# #  ", "##   ", "# #  ", "#  # ", "#   #"],
 'L': ["#    ", "#    ", "#    ", "#    ", "#    ", "#    ", "#####"],
 'M': ["#   #", "## ##", "# # #", "# # #", "#   #", "#   #", "#   #"],
 'N': ["#   #", "##  #", "# # #", "#  ##", "#   #", "#   #", "#   #"],
 'O': [" ### ", "#   #", "#   #", "#   #", "#   #", "#   #", " ### "],
 'P': ["#### ", "#   #", "#   #", "#### ", "#    ", "#    ", "#    "],
 'Q': [" ### ", "#   #", "#   #", "#   #", "# # #", "#  # ", " ## #"],
 'R': ["#### ", "#   #", "#   #", "#### ", "# #  ", "#  # ", "#   #"],
 'S': [" ####", "#    ", "#    ", " ### ", "    #", "    #", "#### "],
 'T': ["#####", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  "],
 'U': ["#   #", "#   #", "#   #", "#   #", "#   #", "#   #", " ### "],
 'V': ["#   #", "#   #", "#   #", "#   #", "#   #", " # # ", "  #  "],
 'W': ["#   #", "#   #", "#   #", "# # #", "# # #", "## ##", "#   #"],
 'X': ["#   #", "#   #", " # # ", "  #  ", " # # ", "#   #", "#   #"],
 'Y': ["#   #", "#   #", " # # ", "  #  ", "  #  ", "  #  ", "  #  "],
 'Z': ["#####", "    #", "   # ", "  #  ", " #   ", "#    ", "#####"],
 '0': [" ### ", "#   #", "#  ##", "# # #", "##  #", "#   #", " ### "],
 '1': ["  #  ", " ##  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### "],
 '2': [" ### ", "#   #", "    #", "   # ", "  #  ", " #   ", "#####"],
 '3': ["#####", "   # ", "  #  ", "   # ", "    #", "#   #", " ### "],
 '4': ["   # ", "  ## ", " # # ", "#  # ", "#####", "   # ", "   # "],
 '5': ["#####", "#    ", "#### ", "    #", "    #", "#   #", " ### "],
 '6': ["  ## ", " #   ", "#    ", "#### ", "#   #", "#   #", " ### "],
 '7': ["#####", "    #", "   # ", "  #  ", " #   ", " #   ", " #   "],
 '8': [" ### ", "#   #", "#   #", " ### ", "#   #", "#   #", " ### "],
 '9': [" ### ", "#   #", "#   #", " ####", "    #", "   # ", " ##  "],
 '.': ["     ", "     ", "     ", "     ", "     ", " ##  ", " ##  "],
 ',': ["     ", "     ", "     ", "     ", " ##  ", "  #  ", " #   "],
 '-': ["     ", "     ", "     ", "#####", "     ", "     ", "     "],
 '*': ["     ", "  #  ", "# # #", " ### ", "# # #", "  #  ", "     "],
 '%': ["##   ", "##  #", "   # ", "  #  ", " #   ", "#  ##", "   ##"],
 '!': ["  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "     ", "  #  "],
 ':': ["     ", " ##  ", " ##  ", "     ", " ##  ", " ##  ", "     "],
 '/': ["    #", "    #", "   # ", "  #  ", " #   ", "#    ", "#    "],
 '+': ["     ", "  #  ", "  #  ", "#####", "  #  ", "  #  ", "     "],
 '$': ["  #  ", " ####", "# #  ", " ### ", "  # #", "#### ", "  #  "],
}
font = []
for c in range(32, 96):
    rows = G.get(chr(c), G[' '])
    for r in range(8):
        if r < 7:
            bits = 0
            for i, ch in enumerate(rows[r]):
                if ch == '#':
                    bits |= 0x80 >> (i + 1)
            font.append(bits)
        else:
            font.append(0)

# --- sine tables ------------------------------------------------------------
sin8 = [int(round(127 * math.sin(2 * math.pi * i / 256))) & 0xFF for i in range(256)]
sin4 = [int(round(7.5 + 7.5 * math.sin(2 * math.pi * i / 256))) for i in range(256)]
# Aurora intensity in quarter steps: s = sin4[a] + sin4[b] (0..30) times the
# line's envelope e (0..15), 0..60; DoPalettes adds DITH[y & 3] and takes
# the top bits, an ordered dither down the lines that hides the 4-bit steps.
mulq = [int(round(s * e / 7.5)) for s in range(31) for e in range(16)]
DITH = [0, 2, 1, 3]

# --- star (10 points, outer 30 inner 12) and tree outlines ------------------
star = []
for k in range(10):
    r = 30 if k % 2 == 0 else 12
    a = -math.pi / 2 + k * math.pi / 5
    star += [int(round(r * math.cos(a))) & 0xFF, int(round(r * math.sin(a))) & 0xFF]
# Three tiers whose edges sit on the 12-line palette bands (tier 1 lines
# 76-95 = palettes 6-7, tier 2 96-119 = 8-9, tier 3 120-155 = 10-12), so
# each band's colour 13 shades its tier light at the top and dark at the
# bottom; the trunk (156-166) is alone in palette 13, whose colour 13 is
# brown.  Mirror-symmetric about x = 160.
tree = [(160, 76), (182, 96), (172, 96), (204, 120), (190, 120), (228, 156),
        (170, 156), (170, 167), (150, 167), (150, 156),
        (92, 156), (130, 120), (116, 120), (148, 96), (138, 96)]
FROST = [95, 119, 155]          # last line of each tier: its span starts white

def raster(pts):
    """The spans RasterPoly makes: crossings in 8.8 fixed point (x0*256+128,
    slope = |dx|*256 // dy), lines y0 <= y < y1, pixels [SL, SR)."""
    cross = {}
    n = len(pts)
    for k in range(n):
        (x0, y0), (x1, y1) = pts[k], pts[(k + 1) % n]
        if y0 == y1:
            continue
        if y1 < y0:
            x0, y0, x1, y1 = x1, y1, x0, y0
        sl = (abs(x1 - x0) * 256) // (y1 - y0)
        if x1 < x0:
            sl = -sl
        ex = (x0 << 8) | 0x80
        for y in range(y0, y1):
            cross.setdefault(y, []).append((ex >> 8) & 0xFF)
            ex = (ex + sl) & 0xFFFF
    return {y: sorted(c)[:2] for y, c in cross.items() if len(c) >= 2}

spans = raster(tree)
# Baubles: 3 px x 2 lines, colour 14 (the band's twinkle colour) or 15
# (white), alternating along a row; bytes $EE,$ED / $FF,$FD = 3 pixels of the
# colour then tree green, which the fill carries on.  Rows stay inside one
# palette band.  The garland: single colour-14 pixels ($ED), a sagging swag
# across each tier.
ORN_ROWS = [88, 102, 113, 126, 138, 149]
orn = []                # (line, byte, value)
used = set()
for i, y in enumerate(ORN_ROWS):
    L = max(spans[y][0], spans[y + 1][0])
    R = min(spans[y][1], spans[y + 1][1])
    x = L + 4 + (i % 2) * 6
    k = 0
    while True:
        b = (x + 1) // 2
        if not (b > L // 2 + 1 and b + 1 < R // 2 - 1):
            if 2 * b > R:
                break
            x += 2
            continue
        col = 0xEE if k % 2 == 0 else 0xFF
        for yy in (y, y + 1):
            orn.append((yy, b, col))
            orn.append((yy, b + 1, (col & 0xF0) | 0x0D))
            for db in (-1, 0, 1, 2):
                used.add((yy, b + db))
        k += 1
        x = 2 * b + 13
TIERS = [(76, 96), (96, 120), (120, 156)]
for (t0, t1) in TIERS:
    h = t1 - t0
    ya, yb = int(t0 + 0.35 * h), int(t0 + 0.60 * h)
    xa, xb = spans[ya][0] + 5, spans[yb][1] - 6
    for x in range(xa, xb + 1, 4):
        tt = (x - xa) / float(xb - xa)
        y = int(round(ya + (yb - ya) * tt + 0.16 * h * math.sin(math.pi * tt)))
        if y not in spans:
            continue
        L, R = spans[y]
        b = x // 2
        if b <= L // 2 + 1 or b >= R // 2 - 1:
            continue
        if any((yy, bb) in used for yy in (y - 1, y, y + 1) for bb in (b - 1, b, b + 1)):
            continue
        orn.append((y, b, 0xED))
        used.add((y, b))
orn.sort()
orn_words = []
for (y, b, v) in orn:
    orn_words += [y * 160 + b, v]

# Colour 13 per palette: the tiers' green shades, then the trunk.
GREEN_L, GREEN_M, GREEN_D = 0x02B4, 0x0293, 0x0172
treecol = [0x0161] * 6 + [GREEN_L, GREEN_D, GREEN_L, GREEN_D, GREEN_L, GREEN_M, 0x0161,
                          0x0742] + [0, 0]
emit("; xmasdata.s - GENERATED by gen_xmasdata.py (ROS-4) -- do not edit.")
emit("; Constant tables for the Rosetta Christmas 2026 demo tool (TOOL061).")
emit("")
bytes_dc("Waves    anop                    ; 5 x 256: sine bell pad bass noise", waves)
words_dc("FreqTab  anop                    ; DOC FC word per MIDI note", freq)
stream("SongLead anop                   ; voice 0: bell ostinato", lead)
stream("SongPad1 anop                   ; voice 1: pad", pad1)
stream("SongPad2 anop                   ; voice 2: pad", pad2)
stream("SongBass anop                   ; voice 3: bass", bassline)
stream("SongSlei anop                   ; voice 4: sleigh-bell noise", sleigh)
stream("SongBel2 anop                   ; voice 5: 'Hark how the bells'", bell2)
bytes_dc("Font8    anop                    ; chars $20-$5F, 8 rows each", font)
bytes_dc("Sin8     anop                    ; signed sin * 127", sin8)
bytes_dc("Sin4     anop                    ; 0..15 sine", sin4)
bytes_dc("StarPts  anop                    ; 10 x (x,y) signed", star)
words_dc("TreePts  anop                    ; x,y words", [v for p in tree for v in p])

# --- Act 4 (320-mode) layout tables ---------------------------------------
# Lines 0-15 title band, 16-167 fill-mode sky (palette y/12, colour y%12+1),
# 168-171 gold rule, 172-187 scroller (palette 14), 188-199 status (15).
SKY = 168
lineoff = [y * 160 for y in range(200)]
ci = [(y % 12) + 1 if y < SKY else 0 for y in range(200)]
paloff = [((y // 12) * 32 + ((y % 12) + 1) * 2) for y in range(SKY)]
scb = []
for y in range(200):
    if y < 16:
        scb.append(0)          # palette 0 only: 1-13 belong to the fill lines
    elif y < SKY:
        scb.append(0x20 | (y // 12))
    elif y < 172 or y >= 188:
        scb.append(15)
    else:
        scb.append(14)
def lerp(a, b, t):
    return a + (b - a) * t
# Night sky to the horizon, then the snow (156-167, the trunk's band).
stops = [(0, (0, 0.6, 2.4)), (16, (0, 1.0, 3.4)), (90, (0.9, 1.9, 5.6)), (130, (2.0, 3.6, 7.6)),
         (155, (4.2, 6.0, 10.0)), (156, (11, 12, 14)), (167, (14, 15, 15))]
BAYER = [0.0, 0.5, 0.25, 0.75]
sky = []
for y in range(SKY):
    for i in range(len(stops) - 1):
        y0, c0 = stops[i]; y1, c1 = stops[i + 1]
        if y0 <= y <= y1:
            t = 0 if y1 == y0 else (y - y0) / float(y1 - y0)
            c = [min(15, int(lerp(c0[k], c1[k], t) + BAYER[y & 3])) for k in range(3)]
            break
    sky.append((c[0] << 8) | (c[1] << 4) | c[2])
aur = []
for y in range(SKY):
    if y < 18 or y > 120:
        aur.append(0)
    elif y < 45:
        aur.append(int(round(15 * (y - 18) / 27.0)))
    elif y < 75:
        aur.append(15)
    else:
        aur.append(int(round(15 * (120 - y) / 45.0)))
gold = [((min(15, 6 + s * 9 // 15)) << 8) | ((min(15, 4 + s * 9 // 15)) << 4) | (s // 5) for s in range(16)]
orncyc = [0x0F22, 0x0FC1, 0x02EF, 0x0FFF, 0x0F33, 0x0FD3, 0x03FF, 0x0EEF]   # red gold cyan white
rainbow = [0x0000, 0x0F22, 0x0F82, 0x0FD2, 0x02E2, 0x02DD, 0x044F, 0x0B4F, 0x0F4C,
           0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0FFF]
msg = ("ROSETTA V3.0.0 * CHRISTMAS 2026 * 100% ROSETTA TOOLCHAIN * ASMIIGS + LINKIIGS + "
       "REZIIGS + DISKIIGS * FILL-MODE KERNEL IN USER TOOL 61 * CAROL OF THE BELLS ON THE "
       "ENSONIQ 5503 * MERRY CHRISTMAS FROM THE APPLE IIGS *   ")
words_dc("LineOff  anop                    ; y*160", lineoff)
bytes_dc("CiTab    anop                    ; sky colour index per line", ci)
words_dc("PalOff   anop                    ; palette-entry offset per sky line", paloff)
bytes_dc("SCBTab   anop                    ; SCB per line", scb)
words_dc("SkyBase  anop                    ; base sky colour per line", sky)
bytes_dc("AurEnv   anop                    ; aurora envelope 0..15 per line", aur)
bytes_dc("MulQ     anop                    ; (s*e)/7.5, s 0..30, e 0..15", mulq)
bytes_dc("Dith4    anop                    ; ordered dither by line & 3", DITH)
words_dc("TreeCol  anop                    ; colour 13 per palette", treecol)
words_dc("FrostY   anop                    ; tiers' last lines, 0-terminated", FROST + [0])
words_dc("OrnTab   anop                    ; (offset, byte) baubles + garland", orn_words + [0xFFFF])
words_dc("GoldTab  anop                    ; star shade by |cos|", gold)
words_dc("OrnCyc   anop                    ; ornament twinkle colours", orncyc)
words_dc("Rainbow  anop                    ; palette 14 (scroller)", rainbow)
emit("Msg      anop")
for i in range(0, len(msg), 40):
    emit("        dc      c'" + msg[i:i + 40] + "'")
import sys, os
here = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(here, 'xmasdata.s'), 'w', newline='\n') as fh:
    fh.write("\n".join(out) + "\n")
with open(os.path.join(here, 'xmasequ.s'), 'w', newline='\n') as fh:
    fh.write("; xmasequ.s - GENERATED by gen_xmasdata.py (ROS-4) -- do not edit.\n")
    fh.write("TreeN    equ     %d\n" % len(tree))
    fh.write("MsgLen   equ     %d\n" % len(msg))
