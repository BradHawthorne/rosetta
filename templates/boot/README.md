# Boot Disk Template

**Last reviewed:** July 14, 2026 (Rosetta 3.0.0)

Place a bootable ProDOS 8 or GS/OS **system** disk image in this directory as:

```
templates/boot/boot.2mg
```

For licensing reasons the repository does not ship a bootable system image — you
supply your own.

## How `runiigs` resolves a boot image

When you launch an executable with `runiigs` (equivalently `rosetta run`), the
boot image is resolved in this order; the first hit wins:

1. `--boot <path>` (short form `-b <path>`) — an explicit image on the command line.
2. `RUNIIGS_BOOT_IMAGE` — an environment variable, used when it points at an
   existing file.
3. `templates/boot/boot.2mg` — this template location, used automatically when the
   file is present.

If none of these resolve, `runiigs` exits with an error listing these options.

## Populating the template

The helper scripts copy a local image, or download a URL, into
`templates/boot/boot.2mg`. Pass an optional second argument (`-OutPath` on
PowerShell) to write elsewhere:

```
scripts/fetch_boot_image.sh  <source path or URL> [out path]
scripts/fetch_boot_image.ps1 -Source <source path or URL> [-OutPath <path>]
```

Both scripts verify the resulting image is non-empty before reporting success.
