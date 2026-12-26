# Rosetta quick start

Rosetta is a cross toolchain for the Apple IIgs: an assembler, a linker, a
resource compiler, disk and object tools, and preview C and Pascal compilers,
all running on Windows, macOS and Linux.  This page takes you from a release
download to an Apple IIgs program on a ProDOS disk image.  Which tools are
production and which are preview is in [RELEASE_3.0.md](../RELEASE_3.0.md).

## 1. Install

Download the archive for your platform from the GitHub release, and
`SHA256SUMS.txt` beside it.

| Platform | Archive |
|---|---|
| Windows x64 | `rosetta-windows-x64.zip` |
| macOS Apple silicon | `rosetta-macos-arm64.tar.gz` |
| macOS Intel | `rosetta-macos-x64.tar.gz` |
| Linux x64 | `rosetta-linux-x64.tar.gz` |

Check the download, unpack it, and put its `bin` directory on your PATH.
`ROSETTA_HOME` points the templates' build scripts at the bundled macros,
runtime and Rez includes.

```sh
# Linux / macOS
sha256sum -c SHA256SUMS.txt --ignore-missing     # macOS: shasum -a 256 -c ...
mkdir -p ~/rosetta && tar -xzf rosetta-linux-x64.tar.gz -C ~/rosetta
export PATH="$HOME/rosetta/bin:$PATH"
export ROSETTA_HOME="$HOME/rosetta/share/rosetta"
```

```powershell
# Windows (PowerShell)
Get-FileHash rosetta-windows-x64.zip -Algorithm SHA256   # compare with SHA256SUMS.txt
Expand-Archive rosetta-windows-x64.zip -DestinationPath $HOME\rosetta
$env:PATH = "$HOME\rosetta\bin;$env:PATH"
$env:ROSETTA_HOME = "$HOME\rosetta\share\rosetta"
```

Every tool answers `--version` with the release and the git commit it was
built from; quote both lines in a bug report.

```sh
asmiigs --version
```

## 2. Build a program

`rosetta new` copies a template into a new directory with its own build
script.  The templates are `sys16` (a System 16 desktop application),
`cda`, `nda` and `tool`.

```sh
rosetta new sys16 hello
cd hello
sh build.sh            # Windows: build.cmd
```

`build.sh` runs the two steps you can also run by hand:

```sh
asmiigs main.s -o main.omf -I "$ROSETTA_HOME"   # assemble to an OMF object
linkiigs main.omf -o sys16.out -t S16           # link to a load file (S16)
dumpiigs sys16.out                              # look at the records
```

The toolbox call macros are generated from Rosetta's own signature database.
Since 2026-12-16 the templates and `minimal_app.s` assemble with no warnings,
and the earlier macro faults are fixed (known issue 12 in
[RELEASE_3.0.md](../RELEASE_3.0.md)).

**The `sys16`, `nda` and `tool` templates have been run in the GSSquared
emulator (ROM 3):** `sys16` quits to the Finder, and the template host loads
`tool` and opens and draws the `nda`.  The `cda` template builds, but it has
not been run.  Only the toolbox calls those runs make have been exercised, so
check any other macro against the Toolbox Reference, or make the call directly
as `validation/hwproof/hwproof.s` does.

Give `linkiigs` a file type (`-t S16`, `-t NDA`, `-t CDA`, ...) whenever the
output is a program.  With no `-t` it writes a relinkable object that still
carries its symbol records, and GS/OS refuses to launch that with system error
$110A.  `linkiigs --verify sys16.out` checks a load file.

## 3. Put it on a disk image

```sh
diskiigs create hello.po 1600 HELLO       # an 800K ProDOS volume
diskiigs add hello.po sys16.out HELLO B3  # file type $B3 (S16)
diskiigs list hello.po -l
```

The image is a data disk: open it from GS/OS (the Finder) on an emulator or a
real Apple IIgs, or copy the file to a boot volume.  Making a disk that boots
on its own needs ProDOS or GS/OS system files, which Rosetta does not ship;
[HARDWARE_PROOF.md](HARDWARE_PROOF.md) shows how to use your own system disk.

## 4. Other tools

| Tool | What it does |
|---|---|
| `reziigs` | Rez resource compiler: `.r` source to a resource fork |
| `deasmiigs` | Disassembler and source recovery for OMF and binary files |
| `diskiigs` | ProDOS, DOS 3.3, 2IMG, WOZ and partitioned images |
| `dumpiigs` | OMF record dumper |
| `cciigs`, `pciigs` | C and Pascal compilers (preview) |
| `runiigs` | Runs a program in Rosetta's built-in 65816 simulator |
| `lspiigs` | Language server for editors (stdio JSON-RPC) |
| `fesextract` | Extracts the GS/OS front-end surface from source |

Each tool has `--help`.  The full command-line reference is
[REFERENCE.md](../REFERENCE.md), and [TROUBLESHOOTING.md](TROUBLESHOOTING.md)
covers common problems.

## 5. Build from source

```sh
git clone https://github.com/BradHawthorne/rosetta.git && cd rosetta
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

A C11 compiler and CMake 3.16 or newer build the tools; the test suite also needs Python 3.
A tree with no `.git` reports `commit unknown` unless you configure with
`-DROSETTA_GIT_COMMIT=<hash>`.
