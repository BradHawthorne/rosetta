# prim.io.versioned_association_cache - CANONICAL SPEC (io, self-updating per-app version-keyed association DB)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/
OWNED - NO APPLE CODE COPIED. Algorithm re-stated in our own words.

## ROLE
Maintain a persistent, self-updating cache of file<->app associations (icon bundles per application) keyed by APP IDENTITY+VERSION, so the shell knows each known app's icons without re-scanning, and AUTOMATICALLY refreshes (and evicts stale entries) when it encounters a NEWER version of an app on a volume - the on-disk backing of the in-RAM type matcher.

## ALGORITHM (language-neutral)
The cache is a list of records, each = { appResourceHandle, appResourceID, bundleHandle, oneDocOffset, versionHandle, versionID, volumeHandle }.
  QUERY(appVersionResource, [updatePath]):
    walk the list; for each entry compare the queried app's version string against the cached version:
      - exact match -> return EXACT (use the cached bundle).
      - cached is OLDER than the queried -> mark NEWER-found; if update is requested (a flag), UPDATE the cached path to the new location AND EVICT the out-of-date bundle from its volume's persistent Desktop file (so the old icons stop being used).
      - no match -> return NO-MATCH (the app is unknown; its bundle will be added).
  ADD(bundle, volume): write the bundle into the volume's Desktop file (in the /Icons folder) so it persists across boots; insert the cache record.

## DATA MODEL
- the in-RAM rFinderPath list (a resizable handle of fixed records).
- the per-volume on-disk DESKTOP file (filetype $C9, in /Icons) = the persistent store (-> prim.io.resource_store).
- the version key = the app's rVersion resource (identity + version number).

## INVARIANTS
1. The cache is a CONVENIENCE over the authoritative on-disk Desktop files; losing it costs a rescan, never data. [channel: unchecked - cache]
2. A newer-version find both UPDATES the path AND EVICTS the stale bundle - never leaves two bundles for the same app (the version key is unique). [channel: side-effect (eviction)]
3. Eviction touches the volume's Desktop file only WHEN possible (volume writable/online); on a read-only/offline volume the stale entry is tolerated, not an error. [channel: unchecked - best-effort]
4. The record field order is FROZEN (offsets are externally depended on - the match-engine globals comment). [channel: record-layout]

## EVIDENCE
match.aii QueryDatabase: the 7-field rFinderPath record layout (handle/id/bundleHandle/oneDocOffset/rVersionHandle/rVersionID/volumeHandle); the OUT = 0/no-match, $FFFF/exact, $8000/newer; 'if an entry is updated, the Desktop file in the Icons folder on the volume is used; any out-of-date rBundles are removed from their volumes if possible'; @markOutOfDate / MarkAsNewer ($8000); the matchHow bit-15 'allows removing outdated rBundle or updating the rFinderPath'; DesktopName/IconsName imports; AddBundles2Desktop.

## PROVENANCE
GS Finder (C) Apple 1988-93: Don J. Brady & Dan Oliver (orig), David A. Lyons (TellFinder/EasyMount/KeyboardNav), Andy Nicholas (match engine), John C. Murphy, J.A. Mensch, Tim Harrington. MODE-S owned-redrawn. occ. 1.
