# Validation Assets

This directory holds the fixtures that back Rosetta's validation gates. It contains two
kinds of asset:

1. **Checked-in public fixtures** consumed by the CTest suite — small, self-authored
   inputs and their expected outputs (e.g. `scenarios/asmiigs_self_determinism.yaml`,
   `references/linker_minimal/exec_linked.expected.omf`), plus `wizardry_port/` — a
   checked-in, real-world Pascal round-trip fixture (the Wizardry I OPTIONS port and its
   C parallel, driven through `pciigs`/`cciigs` → `asmiigs` → `linkiigs`). A test whose
   fixture is not present **skips gracefully**, so a clean public checkout still reports
   the full **201/201** serial pass.
2. **A private reference source tree** used by the `scripts/run_validation*.sh` scripts
   for broad assembler round-trip coverage. This tree is **not shipped** — it is a private
   fixture (git-ignored) that you supply locally.

## Reference source tree (private fixture)

The `scripts/run_validation*.sh` scripts assemble every *root* source file in a reference
source tree with `asmiigs` and report the pass/fail count. The tree is not part of the
repository; place it at the default path, or point the scripts at it with an env var.

All paths and commands in this document are relative to the **repository root** (the
directory that contains `scripts/`, `validation/`, and `build/`); run the scripts from
there.

### Default layout

The scripts look for the tree at `validation/source/` by default:

```
validation/
└── source/
    ├── GS.OS/          # kernel, boot, loaders, FSTs, drivers
    ├── GSToolbox/      # QuickDraw, Window/Control/Dialog mgrs, SANE, TextEdit, ...
    ├── A.U.G/          # Finder, Control Panel, Installer
    ├── BASIC.SYSTEM/
    ├── Debugger/
    └── GSFirmware/
```

`validation/source/` is git-ignored, so the private tree never enters version control.

### Pointing elsewhere

```
ROSETTA_MPW_DIR=/path/to/reference-source scripts/run_validation.sh
```

## Running the suite

```bash
scripts/run_validation.sh          # pass/fail summary + success rate
scripts/run_validation_verbose.sh  # same, but prints each failure with its log tail
```

Both scripts:

- locate `asmiigs` automatically under the local `build/` tree, or use the path in
  `TESTIIGS_ASMIIGS` when it is set;
- assemble only *root* sources — files that `INCLUDE` a `.macros` / `M16.*` header —
  reaching fragment files transitively through the include path;
- exit non-zero when any assembly fails, or `2` when no targets are found.

### Environment variables

| Variable | Purpose | Default |
|----------|---------|---------|
| `TESTIIGS_ASMIIGS` | Path to the `asmiigs` binary | auto-probed under `build/` |
| `ROSETTA_MPW_DIR` | Root of the reference source tree | `validation/source/` |
| `ROSETTA_VALIDATION_TMP` | Scratch work directory | `/tmp/rosetta_validation` |
