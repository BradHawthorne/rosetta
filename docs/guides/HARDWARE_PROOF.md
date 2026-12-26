# Hardware proof: "Hello from Rosetta" on a ROM 3 Apple IIgs

**Status (2026-12-16, 17:40 CST):** **passes in GSSquared, ROM 3 profile.**  A
cold boot of `hwproof.2mg` starts GS/OS 6.0.1, launches the Rosetta app as
SYSTEM/START, and shows the menu bar and the "Rosetta Hardware Proof" window
with "Hello from Rosetta" (captured at 10 s and 20 s of guest time).  Cmd-Q
quits to the GS/OS Finder (captured 5 s and 20 s after the key).  Booting on
the real ROM 3 IIgs is the owner's step below.  The recipe's files are in
`validation/hwproof/`; CTest `hwproof_app_builds` keeps the app building and
`linkiigs_load_file_records` keeps its load file loader-clean.

The first cold boot, 2026-12-16, failed: GS/OS showed "system error $110A
occurred while trying to run the next application" ($110A is the System
Loader's idBadRecordErr).  Two defects, both fixed:

1. **linkiigs** wrote `-t $B3` output as a relinkable OMF with 22 GLOBAL ($E6)
   records; the loader refuses any record a load file may not hold.  A load
   file type given with `-t` now gives the load-file form (ledger ROS-3).
2. **The app** then started and crashed (BRK at $00/0004): it never set the
   data bank, pushed the parameters of NewHandle, QDStartUp and EMStartUp in
   reverse, read results from A/X that the toolbox returns on the stack, and
   used stdlib macros that push wrong arguments.  hwproof.s was rewritten to
   make every call directly, in the Toolbox Reference's parameter order.

## What this proves

A small desktop application, written for this recipe and built only with
Rosetta tools (asmiigs, linkiigs, diskiigs), starts under GS/OS 6.0.1 and shows:

- the menu bar with the Apple menu (About Rosetta) and **File** (Quit, Cmd-Q);
- a window titled "Rosetta Hardware Proof" containing "Hello from Rosetta",
  "Built with asmiigs and linkiigs" and "Quit: Cmd-Q or File > Quit", drawn by
  the window's content procedure;
- File > Quit, Cmd-Q or the close box closes the app, shuts the tools down and
  runs the Finder with QuitGS (or, with no Finder on the disk, returns to GS/OS).

The app is an S16 load file (ProDOS type $B3).  On the primary disk it is
SYSTEM/START (auxtype $DB03, as Apple's START), so GS/OS launches it at boot.
It starts QuickDraw II, the Event, Window, Menu and Control Managers; it does
not start the Desk Manager, so the Apple menu has no desk accessories.

## Prerequisites

- A built Rosetta v3 tree (asmiigs, linkiigs, diskiigs) and Python 3.
- **Your own GS/OS 6.0.1 system disk image** (the "donor").  Its system files
  are Apple's and are not shipped with Rosetta.  The reference build used a
  32 MB image named GSOS601 (GSSquared's `corpus/gsos601.po`); an 800K
  System Disk works too.
- `validation/hwproof/`: hwproof.s (the app), build_hwproof.sh, mkdisk.py.

## Build

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j8
sh validation/hwproof/build_hwproof.sh "$PWD" "$PWD/build" <your GS/OS 6.0.1 image> <out dir>
```

The script does the following (each step can be run by hand):

```sh
asmiigs hwproof.s -o hwproof.omf
linkiigs hwproof.omf -o HWPROOF -t S16 -at '$DB03' -m hwproof.map
linkiigs --verify HWPROOF                              # load-file checks
python3 scripts/omf_load_records.py HWPROOF            # only loader records
diskiigs extract-all <donor image> donor --meta        # keeps resource forks
python3 mkdisk.py donor HWPROOF manifest.json          # SYSTEM/START := HWPROOF
diskiigs build --manifest manifest.json -o hwproof.po  # 1600 blocks, bootable
diskiigs verify --manifest manifest.json hwproof.po
diskiigs convert hwproof.po hwproof.2mg
# second disk: the donor system unchanged plus /HWPROOF, launched from the Finder
python3 mkdisk.py donor HWPROOF manifest_finder.json keep-finder
diskiigs build --manifest manifest_finder.json -o hwproof_finder.po
```

The primary disk keeps the donor's Finder, so Quit has somewhere to go, and
leaves out BASIC.SYSTEM and SYSTEM/P8.  If the Finder does not fit beside the
app on 800K, the script builds it without the Finder (`mkdisk.py ... no-finder`).
SOURCE_DATE_EPOCH is fixed (1765900800), so the images are reproducible.

### Reference build (2026-12-16)

From the 32 MB GS/OS 6.0.1 image `gsos601.po`:

| File | Bytes | SHA-256 |
|---|---|---|
| HWPROOF (S16 app) | 1059 | 2f7fee16b484f37438393f5b3144527f0e3a7e4d828c56022deabe9876734b15 |
| hwproof.po (boots into the app) | 819200 | 972059845569e8b02a542e25eaadee069f9c9eba0adce4ab66c8c8238a9e5075 |
| hwproof.2mg (the image booted) | 819264 | a54336a7f333ad321353c260d98224a47950a12fb998101d471d3c03bb5b7eae |
| hwproof_finder.po | 819200 | bc7c860876b6f3d50ae9e363f032140bd757da05b3763931734cd6241f129789 |
| hwproof_finder.2mg | 819264 | 008eb0072b2cdab1e7b721e9e58ac58529168b07217e9855d19abaa5465b2bca |

The image hashes depend on your donor image; the app's does not.

HWPROOF holds one segment, `Main` (KIND $0000, OMF 2, LABLEN 0, NUMLEN 4,
BANKSIZE $10000): one LCONST, three SUPER records (RELOC2, RELOC3, INTERSEG25)
and END, the same record kinds as Apple's own SYSTEM/START.

## Making it bootable: which Apple files are involved

- **Boot blocks.** diskiigs writes its own ProDOS boot block
  (apps/diskiigs/src/prodos_bootblock.h), an independent implementation that
  loads the first $FF file in the volume directory at $2000; the manifest puts
  PRODOS first.  It boots GS/OS 6.0.1 in GSSquared (ROM 3).  The documented
  fallback, copying blocks 0-1 from the donor, was not needed.
- **PRODOS (the GS/OS boot loader, 1668 bytes)** and everything under SYSTEM
  (START.GS.OS, GS.OS, FSTs, drivers, tools, setup files, fonts, CDEVs, desk
  accessories, the Finder) are Apple's and are copied from your donor image,
  keeping both forks.

## Running it in GSSquared

GSSquared needs the IIgs ROM images (`resources/roms/apple2gs_rom3`).  The
2026-12-16 pass used a headless cold-boot harness around a pinned GSSquared
build: machine config with platform `apple2gs_rom3`, a SmartPort card in
slot 7, the image as `-d s7d1=<image>`, `-n`, run for 10 and 20 guest seconds,
press Cmd-Q at 21 s, capture 5, 10 and 20 s later.  By hand: start GSSquared,
choose the ROM 3 IIgs, mount hwproof.2mg on slot 7 drive 1 (or the 3.5" drive)
and reboot.

Pass: the menu bar and the "Rosetta Hardware Proof" window with "Hello from
Rosetta"; after Cmd-Q, the Finder desktop.

## Booting on the ROM 3 IIgs (SimVU)

Transfer the image to media the IIgs can boot:

1. **FloppyEmu (3.5" mode):** copy hwproof.2mg or hwproof.po to the SD card,
   select it as the 3.5" disk, boot from the 3.5" drive.
2. **CFFA3000 / hard-disk device:** copy hwproof.2mg to the card or USB stick
   and mount it if your firmware supports 800K images.
3. **ADTPro:** send hwproof.po to the IIgs and write it to an 800K disk.
4. **Real 3.5" disk:** write hwproof.po with any 800K ProDOS image writer.

Steps: boot hwproof (AppleSqueezer at normal speed first, then accelerated);
watch GS/OS load; check the list below; quit with Cmd-Q and with File > Quit
(reboot between); optionally boot hwproof_finder and double-click
/HWPROOF/HWPROOF.  The BMOW Wombat drives the mouse and keyboard; CoGS is not
needed.

## Pass/fail checklist

- [x] (GSSquared) The disk boots GS/OS 6.0.1, no "Unable to load ProDOS".
- [x] (GSSquared) The menu bar shows the Apple and File menus.
- [x] (GSSquared) The window "Rosetta Hardware Proof" shows "Hello from Rosetta".
- [x] (GSSquared) Cmd-Q exits the app and the Finder starts.
- [ ] (IIgs) The same four on the ROM 3 IIgs.
- [ ] (IIgs) The window can be dragged by its title bar and redraws.
- [ ] (IIgs) File > Quit and the close box also exit cleanly.

## Evidence to capture

- A photo of the desktop with the window and the menu bar (File menu open in
  one shot), and one of the Finder after Quit.
- The image's SHA-256, `asmiigs --version` and `linkiigs --version` (they name
  the commit), the date, and the machine (ROM 3, AppleSqueezer on/off, boot
  device).

## Known limitations

- The app uses no stdlib/toolbox macros; several of them make wrong calls
  (RELEASE_3.0.md, known issue 12).
- The Apple menu has no desk accessories, because the app does not start the
  Desk Manager (which needs LineEdit, the Dialog and Scrap Managers too).
