# prim.io.fork_emulation_subdir — CANONICAL SPEC (forked-file emulation on a flat file system)

**CANONICAL PRIMITIVE:** `prim.io.fork_emulation_subdir`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 MS-DOS FST resource-fork support (Greg Branche, DAL,
> 10-Oct-92). Owned-redrawn. GS/OS files are forked (data + resource); FAT files are flat. This primitive
> PROJECTS the two-fork model onto a one-fork FS by a CONVENTION: the resource fork of `FILE` lives as
> `RESOURCE.FRK:FILE` — a same-named entry inside a reserved sibling subdirectory. Compatible with the same
> scheme PC Exchange used on the Mac, so the disks interchange. The name-space complement of
> `prim.io.resource_store` (the fork CONTENT format). No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The FST reserves one directory name, `RESOURCE.FRK`, in any directory that holds forked files. A request for
the RESOURCE fork of `FILE` is rewritten to a path into that subdirectory: build_rfork_name allocates a
buffer, copies the reserved subdir name (`ResForkName`, a length-prefixed `'RESOURCE.FRK:'`), then the
original filename, then a NUL — yielding `RESOURCE.FRK:FILE`. The data fork keeps the plain name `FILE`.
GetFileInfo/GetDirEntry/Open therefore each do TWO locates: one for the data entry (the plain name) and one
for the resource entry (the rewritten name) — `one_entry` holds the data dir-entry, `rfork_entry` holds the
resource dir-entry. A file with no resource fork simply has no `RESOURCE.FRK:FILE` entry (rfork_entry stays
zero, resource EOF/blocks report 0). The resource fork's own metadata (storage/key/blocks/EOF) is kept in a
small HEADER prepended inside the resource file (update_resource patches that header), because the FAT
directory entry can't carry the extra GS/OS fields.

The FST presents this as a NORMAL forked file to GS/OS: the reserved subdirectory is HIDDEN from ordinary
directory enumeration (it is FST machinery, not a user folder), and the resource-fork EOF/blocks-used are
reported in the standard class-1 result slots (send_info fills pblk_s_res_eof / pblk_s_res_blk from
rfork_entry). The convention is additive: a disk written by another system without it just has no resource
forks (graceful absence), and a disk we write stays readable by PC Exchange.

## DATA MODEL

- `ResForkName`: a length-prefixed pstring `'RESOURCE.FRK:'` (the reserved subdir + delimiter).
- the rewrite buffer: `ResForkName-text || filename.text || NUL` (alloc'd per request, deref'd to namebuf_ptr).
- `one_entry` (data dir-entry) + `rfork_entry` (resource dir-entry) — parallel 32-byte FAT dir entries.
- the resource header (inside the resource file): {storage, key_block, blocks_used, EOF} the FAT entry can't hold.

## INVARIANTS

- the reserved name `RESOURCE.FRK` is FST machinery — it must be hidden from user directory enumeration and
  never collide with a user file (the convention reserves it).
- absence is the empty resource fork (rfork_entry zero -> res EOF/blocks = 0); never an error.
- the convention is INTEROP-FIXED to PC Exchange's (`RESOURCE.FRK:FILE` same-name-in-sibling-subdir) so disks
  round-trip between GS/OS and Mac PC Exchange — changing the convention breaks interchange.
- the GS/OS-only fork metadata (storage type, key block, blocks, EOF) lives in a header PREPENDED in the
  resource file, since the FAT dir entry has no room (the data fork's FAT entry stays a normal MS-DOS entry).
- a forked operation does TWO independent FAT locates (data name + rewritten resource name).

## EVIDENCE

MSDos.Data.aii `ResForkName` = `String AsIs` length word + `'RESOURCE.FRK:'`. MSDos.Calls.aii
`build_rfork_name`: alloc (ResForkName.len + filename.len + 1+1), `@copy2` copies the subdir name then
`@copy3` the filename then a NUL. `send_info`: `rfork_entry.file_size`/`count_blks_used` filling
pblk_s_res_eof/pblk_s_res_blk; `update_resource` (in flush_file) patches the in-file resource header
{storage,key,blks,eof}. The 10-Oct-92 GAB change-log: "Add resource fork support (as also supported by PC
Exchange on the Mac)."

## PROVENANCE

GS/OS 6.0.1 MS-DOS FST (`ResForkName`/`build_rfork_name`/`update_resource`/`rfork_entry`) — Greg Branche
(GAB, 10-Oct-92), David A. Lyons (DAL). (C) Apple 1987-1992. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: a fork-name-rewrite + dual-locate + side-header model parameterized by {reserved-subdir-name,
header layout}. Any flat-FS fork support (FAT/exFAT mounts) reuses it; the same shape covers the AppleDouble
`._FILE` convention (a different reserved-name rule).
