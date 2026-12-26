# Non-Destructive Organization Policy

This workspace is currently operating under a strict rule:

- Moves are allowed.
- Deletions are not allowed unless merge coverage is explicitly verified first.

## Pre-Commit Check

Run:

```powershell
pwsh -File scripts/verify_no_staged_deletes.ps1
```

- Exit `0`: safe (no staged deletes)
- Exit `2`: staged deletes found; commit should not proceed

If deletion is intentional and coverage has been reviewed, use:

```powershell
pwsh -File scripts/verify_no_staged_deletes.ps1 -AllowDeletes
```
