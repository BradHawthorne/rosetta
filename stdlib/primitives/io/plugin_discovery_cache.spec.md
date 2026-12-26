# prim.io.plugin_discovery_cache — CANONICAL SPEC (scan-folder -> build manifest cache -> mtime-validate -> rebuild-or-read)

**CANONICAL PRIMITIVE:** `prim.io.plugin_discovery_cache`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn study of the GS/OS 6.0.1 Control Panel CDEV manager (CDEVMgr.pii
> GetAndUpdateCDEVS, Michael V. Stein 05/10/90). The host-side technique by which a control
> panel (or any plugin host) turns a FOLDER OF SELF-DESCRIBING PLUGINS into a single cached manifest it can
> read cheaply, rebuilding only when the folder changed. Sibling-by-contrast of `prim.io.fst_module` /
> `prim.io.driver_module` (those are STATIC modules; this is a DISCOVERED set).

## ALGORITHM (language-neutral, owned-redrawn)

The host maintains a flat **manifest-cache file** in the plugin folder (here `*/SYSTEM/CDEVS/CDEV.DATA`) that
summarizes every plugin found in that folder. On startup it does a **validate-or-rebuild**:

1. **Folder probe.** GetFileInfo the plugin directory. If it does not exist, return the empty result (no
   plugins). Capture the directory's (modDate, modTime).
2. **Cache freshness test.** GetFileInfo the manifest-cache file. The cache is FRESH iff it exists AND
   `(cacheModDate + cacheModTime) == (dirModDate + dirModTime)` — i.e. the cache was last written at exactly
   the moment the directory last changed (the build re-stamps the cache to the directory's timestamp; see
   invariant). If FRESH: open the cache, read it whole (size = EOF), and additionally VALIDATE its header
   (a magic identifier + a version word); a trashed magic/version forces a rebuild.
3. **Rebuild (cache stale/missing/trashed).** Destroy any old cache. Save the caller's working prefix and
   point the work-prefix at the plugin folder. Open the directory and walk its entries (GetDirEntry by
   index, count = entryNum). For EACH directory entry, apply the **keep/drop test** (the plugin-capability
   probe, a separate primitive): load the entry's metadata resources (icon, flags), gate by machine/version,
   optionally load+probe its CODE resource, and either APPEND a manifest record (filled from the plugin's
   resources) or DROP it (decrement the running count). Size the manifest handle for the worst case
   (header + entryNum * recordSize) up front, then shrink to the actual kept count at the end.
4. **Persist.** Sort the kept records by a stable key (case-insensitive name). Create the cache file (a
   fixed file/aux type, storageType seedling/sapling), write the manifest, then RE-STAMP the cache's file
   info so the cache's (modDate, modTime) equals the directory's — this is what makes the freshness test in
   step 2 work next time. Set the cache read-only.
5. **Restore** the saved prefix on every exit path (fresh, rebuilt, or error). Return the manifest handle
   (nil on any unrecoverable failure — missing folder, OOM, create/write failure).

## DATA MODEL

- **manifest-cache file** = {header, record[]}. header = {identifier (magic, e.g. 'DL'=$444C), version,
  lastMachine, count, reserved[]}; record = one fixed-size per-plugin summary {path, flags-block,
  icon-block, reserved[]} (the manifest record; see prim.hi.control_template DATA MODEL for the FlagsRec
  manifest facet).
- **freshness key** = (dirModDate + dirModTime) carried as a single additive comparison value.
- **work prefix** = a scratch prefix number (here 7) saved/restored around the directory walk so relative
  paths resolve inside the plugin folder without disturbing the caller's prefixes.

## INVARIANTS

- The cache is re-stamped to the directory's (modDate,modTime) AFTER a rebuild, so the freshness test is an
  EQUALITY, not a `cache newer than dir` inequality — a directory touched backwards in time still invalidates
  the cache (more robust than a one-sided compare).
- The cache header MUST validate (magic + version) before it is trusted; a trashed or wrong-version cache is
  treated as missing and rebuilt (never read as records).
- The worst-case handle is sized BEFORE the walk (header + entryNum*recordSize) and SHRUNK to the kept count
  AFTER — dropped plugins leave no holes; the count in the header is the authoritative kept count.
- The caller's prefix is ALWAYS restored (every goto/early-exit path restores prefix 7) — the discovery walk
  is prefix-transparent to the caller.
- A missing folder returns the EMPTY result (nil handle), not an error — "no plugins" is a valid state.
- OOM at any allocation (manifest handle, per-record resource load) degrades gracefully: restore prefix,
  return what was built (or nil), never leave a half-written cache (a failed write Destroys the partial cache).

## EVIDENCE

GetAndUpdateCDEVS: the two GetFileInfo probes (dir then CDEV.DATA), the `(dirDate+dirTime) = (p.ModDate+p.ModTime)`
freshness equality, the `identifier <> $444C`/`version <> 1` header validate-or-rebuild, the prefix-7 save/set/
restore bracket (`p16GetPrefix`/`p16SetPrefix`), the GetDirEntry index walk (`p.entrynum`), the up-front
`NewHandle(sizeof(cdevheader) + entrynum*sizeof(CDEV))` then `SetHandleSize(newSize)` shrink, the QuickSort-by-name,
the create/write/Destroy-on-write-failure, and the final `access := $C1; SetFileInfo` read-only re-stamp.

## PROVENANCE

GS/OS 6.0.1 Control Panel CDEV Manager — Michael V. Stein, 05/10/90 (CDEVMgr.pii). (C) Apple 1990. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only first; a C or Pascal manager on demand. A plugin host's scheme/theme discovery (a folder of
theme files or of Extras/CDEV plugins) is exactly this pattern — the manifest record + the validity
predicate are the parameters.
