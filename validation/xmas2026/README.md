# Rosetta Christmas 2026 showcase (ROS-4)

One bootable 800K GS/OS disk built only with the Rosetta v3 tools (asmiigs,
linkiigs, reziigs, diskiigs).  It is the 3.0.0 showcase and a production check
of the toolchain on a real toolbox application, a new desk accessory, a user
tool set, a resource fork and a Finder icon file.

| Act | What runs | Made of |
|---|---|---|
| 1 | The Finder: the `XMAS2026` tree icon, and the floating **Rosetta Telemetry** NDA (Open-Apple-T) | `gen_xmasicon.py` -> `xmasicons.s` ($CA icon file) and rIcon; `xmasnda.s` (NDA) |
| 2 | 640-mode **Telemetry Dashboard**: ROM version, GS/OS version, clock, timed CPU speed, TOOL061 calls, volumes, Memory Manager bar, DOC meters and sparkline, self-test (7 checks) | `xmas.s` (S16), menus and alert from `xmas.r` (reziigs resource fork) |
| 3 | **QuickDraw II vs bare metal**: the same snowfall drawn with `PaintRect` per flake and with stack-fed 16-bit stores into bank $01 (shadowed to $E1) | `xmas.s` |
| 4 | 320-mode **demoscene** (aurora, star, tree, snow, rainbow scroller), per-scanline SCBs and fill mode, then a clean return to 640 mode | `xmastool.s` (TOOL061), data from `gen_xmasdata.py` |
| all | Ensoniq DOC: Carol of the Bells | `xmastool.s` (TOOL061 music, driven from the heartbeat) |

With no input, Autoplay runs Act 2, Act 3, Act 4, then quits straight to the
Finder (no second Act 2).  The NDA is not opened over the dashboard, where it
covered the DOC meters; it is shown in the Finder (Act 1, Open-Apple-T).
Keys: 2/3/4 pick an act, Open-Apple-S self-test,
Open-Apple-M music, Open-Apple-A autoplay, Open-Apple-Q quit (all from the
resource-fork menus).

## Build

```
validation/xmas2026/build_xmas2026.sh ROSETTA_ROOT BUILD_DIR DONOR OUT_DIR
```

The build steps are in the portable driver `build_xmas2026.py` (same four
arguments, plus optional `--asmiigs`, `--linkiigs`, `--reziigs` and
`--diskiigs` naming the executables); `build_xmas2026.sh` forwards to it.
Without the tool options the tools are looked up under BUILD_DIR, including
the MSVC `Release/` and `Debug/` folders.  CTest `xmas2026_demo_builds`
runs the driver directly with the exact tool paths.

DONOR is **your own** GS/OS 6.0.1 system disk (or `none` for a blank,
non-bootable volume with the same layout).  Output: `xmas2026.po`,
`xmas2026.2mg` and SHA-256 sums.  Every assembly, link and Rez step must be
free of diagnostics; the script fails otherwise.  CTest
`xmas2026_demo_builds` builds the disk twice (byte-identical), checks the
resource map ($8008 rMenuBar, $8015 rAlertString) and the file types and forks
on the volume; it uses `ROSETTA_GSOS_DONOR` when set.

## Capture (GSSquared ROM 3)

Captured with the wiz5-indep harness (`tools/cold_boot_capture.py`), e.g.
`--capture 9,9.25,...,59 --press-at 63 --press "4F 2 o" --press "54 2 o"
--capture-after 0.5,...,10.25 --pace fast` (Open-Apple-O opens the volume
window, Open-Apple-T the NDA).  Then:

```
validation/xmas2026/make_preview.py PNG_DIR OUT_DIR --fps 4 --press-at 55 \\
    --segments after:2.5-7,boot:11-20.5,boot:21-32,boot:32.75-45.75,boot:50.5-54.75 \\
    --stills act1_finder_nda=after:3.5,act2_telemetry_dashboard=boot:18,\\
act3_qd_vs_baremetal=boot:28,act4_demoscene_320=boot:39
```

resolves fill mode (below), scales to 1280x800 and writes
`rosetta_xmas2026_preview.mp4` with ffmpeg.  `--segments` plays pieces of the
capture in the order given (`boot:` or `after:` window, guest seconds within
it), so the video runs Act 1 (the Finder frames captured after the demo
quits) -> Act 2 -> Act 3 -> Act 4 -> the Finder again.  Text-mode frames (the
blue 80-column screen while GS/OS reloads the Finder, grabbed with the
emulator window border at 1288x903) are dropped, and at most one frame of
each run of blank frames is kept; `--keep-blanks` turns that off.
`--stills` writes named 1280x800 stills.

## Limits found while capturing

* **Fill mode in the PNG verb.**  GSSquared's display honours SCB bit 5 (fill
  mode), but its CTRL `shr` PNG verb (`a2gspu_ctrl_cmds.cpp`) decodes every
  pixel linearly.  The Act 4 fill palettes therefore carry a sentinel in colour
  0 (`$0F0F`, magenta in a raw PNG; on the machine colour 0 is never shown in
  a fill-mode line), and `fill_resolve.py` / `make_preview.py` replace a
  sentinel pixel with its left neighbour, which is what the hardware does.
* **No audio capture.**  The harness runs GSSquared with
  `SDL_AUDIODRIVER=dummy`; the DOC music is shown by the dashboard's live DOC
  meters and the NDA, not recorded.  A DOC-to-WAV tap in the harness would be
  needed for an audible preview.
* The first Open-Apple-O press right after Autoplay reaches the Finder (60 s)
  can be lost while the Finder is still drawing; 63 s is reliable.

## Toolchain defects this demo found (each with a CTest)

* reziigs `Types.r`: wrong resource type codes (rMenuBar was not $8008, so the
  boot died with "Could not load resource Type=8008 ID=1 Error=1E06"); now
  generated from the type table, with the APW reference-kind, ref-shift and
  menu flag names (`itemRefShift` is $1000, measured: $0200 built menus with
  no items).  Test `rez_types_r_codes`.
* diskiigs manifest builds: a full volume said only "cannot add"; it now says
  "volume full (needs N blocks, M free of T)" with the right fork block counts.
  Test `diskiigs_manifest_volume_full`.
* Toolbox macros for multi-result calls (`data/sigdb_multi.tsv`:
  ReadTimeHex, FWEntry, UDivide, ...).  Test `stdlib_toolbox_macros`.
* `stdlib/gsos`: equates defined in two files warned when both were included;
  `_GetROMVersion` read $FBB3 instead of calling the ID routine ($FE1F through
  FWEntry).  Test `stdlib_toolbox_macros` checks 7 and 8.
