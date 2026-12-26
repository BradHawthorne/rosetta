# dosnames.aii

## Purpose

Maps GS/OS (ProDOS 16) call numbers to human-readable names for display in the GSBug debugger. Supports both the older class-0 ProDOS 16 compatibility calls and the newer class-1 GS/OS native calls.

## Structure

### GetDOSName PROC

Performs forward lookup: given a call number, returns a pointer to the corresponding name CString.

- Handles both class-0 (`$00xx`) and class-1 (`$20xx`) calls.
- Class-0 calls are the ProDOS 16 compatibility interface (lower call numbers).
- Class-1 calls are the GS/OS native interface (call numbers starting at `$2000`+).
- Returns a pointer to `UnkStr` for unrecognized call numbers.

### GetDOSNumber PROC

Performs reverse lookup: given a name string, returns the corresponding call number.

- Added 11-Oct-90 by DAL to support the `OB _name` syntax in GSBug (set an OS break by symbolic name).
- Scans both class-0 and class-1 tables comparing strings.

### Call Tables

Pointer arrays indexed by call number within each class. Each entry is a word-size pointer to a CString containing the call name.

### CString Data

Null-terminated call name strings for all known GS/OS and ProDOS 16 calls.

## Calls Covered

### Class-0 (ProDOS 16 Compatibility)

These are the original ProDOS 16 calls, maintained for backward compatibility:

- Create, Destroy, Rename
- SetFileInfo, GetFileInfo
- Volume
- SetPrefix, GetPrefix
- Open, Read, Write, Close, Flush
- SetMark, GetMark
- SetEOF, GetEOF
- And others

### Class-1 (GS/OS Native)

These are the GS/OS native calls with richer parameter blocks (names have "GS" suffix):

- CreateGS, DestroyGS, ChangePathGS
- GetFileInfoGS, SetFileInfoGS
- VolumeGS
- OpenGS, ReadGS, WriteGS, CloseGS, FlushGS
- SetMarkGS, GetMarkGS
- SetEOFGS, GetEOFGS
- DControlGS, DStatusGS
- And others

## Key Revisions

| Date | Author | Change |
|------|--------|--------|
| 29-Aug-90 | DAL | Updated for 5.0.3, removed non-existent ExpandPath class-0 entry |
| 11-Oct-90 | DAL | Added `GetDOSNumber` for OS breaks by name; added "GS" suffix to class-1 names |
| 3-Sep-91 | DAL | Added SetStdRefNum (6.0d47) |
| 26-May-93 | JCM | Noted APW/ORCA shell calls (if'ed out, non-trivial to add) |

## Design Notes

- The naming convention distinguishes class-0 and class-1 calls by appending "GS" to class-1 names (e.g., `Open` vs `OpenGS`). This makes it immediately clear which interface a traced call is using.
- APW/ORCA shell calls were considered but ultimately left out (commented/if'ed out in the source) because integrating them was non-trivial.

## File Statistics

- Original: 574 lines
