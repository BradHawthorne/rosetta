# prim.io.plugin_registry_cache - CANONICAL SPEC (GS/OS-leg, discover+cache a plug-in population)

TAGS: {level: manager, form: spec-only}  DOMAIN: io/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Build (and persist) a sorted, filtered REGISTRY of the plug-ins found in a well-known folder, cheaply skipping the scan when nothing changed:
  1. CACHE-CHECK: GetFileInfo the source FOLDER (capture its modDate+modTime). GetFileInfo the cache file. If the cache exists AND (folder modDate+modTime == cache modDate+modTime) AND the cache header signature+version are valid -> READ the cache and return it (no scan).
  2. else REBUILD: destroy the stale cache; save the current prefix and re-point a scratch prefix at the folder; open the directory; GetDirEntry to count entries; allocate the registry (header + N item slots).
  3. PER ENTRY: GetDirEntry; build the entry's pathname; if its filetype == the plug-in type (and the right aux/visibility), open its resource fork and LoadResource its metadata (icon + flags record); apply ADMISSION (machine/ROM filter + an optional self-veto callback via the loaded code) - on reject, decrement the count and skip; on accept, copy the metadata into the next registry slot.
  4. SORT the registry by display name (case-folded).
  5. SHRINK the registry to the accepted count; PERSIST it to the cache file stamped with the FOLDER's mtime (so step 1 will hit next time); set the cache file read-only/invisible.
  6. always RESTORE the saved prefix, even on every error exit.
The persisted stamp = the SOURCE folder's mtime (not the cache's own) is the validation key: any add/remove/edit in the folder changes its mtime, invalidating the cache exactly when needed.

## DATA MODEL
- registry = { header{signature, version, lastMachine, count, reserved}, item[count] } where item = the harvested metadata (path, flags/capability mask, icon, name/author/version, rect).
- the cache file = the serialized registry, filetype CDEVDATA, stamped with the source folder's modDate+modTime.
- a scratch prefix (here ProDOS prefix 7) is borrowed for the scan and restored.

## INVARIANTS
1. MTIME IS THE CACHE KEY: rebuild iff folder.mtime != cache.mtime OR the cache signature/version is invalid. A matching mtime + valid header is TRUSTED without re-scanning. [the cache must be stamped with the SOURCE mtime, not its own creation time.]
2. A TRASHED CACHE IS NEVER TRUSTED: bad signature ('DL'/$444C wrong) or bad version => rebuild, never read garbage. [the 17-Apr-91 'invalid signature propagated to new file' fix.]
3. ADMISSION FILTERS DURING HARVEST: an entry rejected by the machine/ROM filter or the self-veto callback is NOT placed in the registry; the count is decremented so the final size is exact (the registry is shrunk to the accepted count before persist).
4. PREFIX/STATE IS RESTORED ON EVERY EXIT: the borrowed prefix (and any opened directory) is restored/closed on the success path AND every error path (out-of-memory, create-fail, write-fail) - a leaked prefix corrupts later path resolution.
5. SORT IS STABLE BY CASE-FOLDED NAME so the presented order is deterministic regardless of directory order.
6. PERSIST IS BEST-EFFORT, READ STILL WORKS: if the cache cannot be created/written (disk full), the in-memory registry is still returned (the file is destroyed, not left half-written). [the disk-full-destroys-file fix.]

## EVIDENCE
- CDEVMgr.pii GetAndUpdateCDEVS: GetFileInfo(dir) capturing dirDate/dirTime; GetFileInfo(CDEV.DATA) and `if (not toolError) and ((dirDate+dirTime)=(p.ModDate+p.ModTime))` -> read+validate-header-or-rebuild; the Destroy/SetPrefix(7)/Open-dir/GetDirEntry-count/NewHandle loop; per-entry filetype==CDEV_FileType + aux bit-15 check; the MachineCDEV self-veto (`if wantmachine: ResConverter login; LoadRes; Disp(machineCDEV); if scr=0 dec count`); the case-folded QuickSort; SetHandleSize to the final count; create CDEV.DATA stamped + SetFileInfo access $C1 (read-only).
- the dated header-validation + disk-full fixes (CtlPanel.aii revision history) -> invariants 2,6.

## PROVENANCE
- Source: GS/OS 6.0.1 - A.U.G/CtlPanel/CtlPanelIntfs/CDEVMgr.pii (GetAndUpdateCDEVS), CtlPanelNDA/CtlPanel.aii (ScanForCDevs).
- Authors: Michael V. Stein (GetAndUpdateCDEVS), David A. Lyons (the NDA-host scan). (c) Apple 1990-1993.
- Leg / piece: GS/OS leg . aug.ctlpanel.core . occ.1
- Owned-redrawn: re-authored; no Apple code copied.
