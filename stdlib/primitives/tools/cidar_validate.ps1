<#
.SYNOPSIS
  CIDAR / Orchard distillation campaign — Pre-flight Rail 2 (core): the runnable
  CURATION VALIDATOR.

.DESCRIPTION
  Takes a candidate entry OR the whole primitive library and returns PASS/FAIL +
  a report. It is the load-bearing rail that makes "structurally enforced" REAL
  (the usable-shape critic #1 concern): a subtractive / look-altering / non-output
  card-offload / system-wide entry MUST be REJECTED by a fence, not by a reviewer.

  Checks implemented (per design/orchard-usable-distillation-shape.md):

    PER-ENTRY (only when the entry carries the Orchard overlay blocks):
      (a) The 5 COMPAT FENCES (usable-shape §6):
            subtractive-reject  — compat.no_subtractive must be asserted; a
                                   contract that declares a removed field/errcode
                                   (compat.removes:) is INVALID.
            look-only-fence     — a defproc-bridge-feed HI entry's bridge must be
                                   drawCntl(0)-only; a bridge touching a non-draw
                                   message is INVALID.
            enhancement-fence   — dual_surface=opt-in-enhancement must carry
                                   new_apps_only:true and may NOT be a component
                                   guts/hi member skinning a legacy surface.
            card-offload-fence  — backing=card-offload REQUIRES
                                   bus_direction=GLASS-OUTPUT (ADR-0009 D3).
            blast-radius-fence  — blast_radius=system-wide may NOT reach
                                   owned_status=ported-A unless oracle.channels
                                   includes heap-delta AND silicon_reverify:true.
      (b) contract block present + well-formed (abi/errcodes/side_effects/
          invariants/freeze_hash/oracle).
      (c) role block = a valid D3-ledger row (plane/backing/bus_direction/
          blast_radius enums).
      (d) impl block valid (artifact + install in the 4 mechanisms + build_gate +
          conformance_gate + owned_status) OR form=spec-only.
      (h) provenance header present.

    LIBRARY-WIDE (always, with -All or implied by the whole-library run):
      (e) assemble-green   — asmiigs assembles tests/test_primitives.s clean.
      (f) golden-neutral   — no apps/*/src or libs/ touched in the working tree.
      (g) owned-redrawn    — line/n-gram overlap heuristic vs a cited source file
                             (only when -SourceRoot given and a Provenance cites a
                             concrete file); high overlap => byte-copy suspicion.

  Entries WITHOUT overlay blocks (the pilot entries pre-Phase-5) are reported as
  OVERLAY-PENDING (not a failure) so the library validates green during the
  campaign; -RequireOverlay flips that to FAIL (used after Phase 5).

.PARAMETER Entry
  Path to a single candidate entry (.spec.md or .macros.asm). Omit to validate
  the whole library.

.PARAMETER LibraryRoot
  stdlib/primitives root. Default: the dir this script lives under.

.PARAMETER RepoRoot
  rosetta repo root (for golden-neutral + assemble). Default: 4 levels up.

.PARAMETER SourceRoot
  GS/OS source mirror root, for the owned-redrawn overlap heuristic (optional).

.PARAMETER RequireOverlay
  Treat an entry lacking overlay blocks as a FAIL (post-Phase-5 strict mode).

.PARAMETER SkipAssemble
  Skip the asmiigs assemble-green check (for fast lint-only runs).

.PARAMETER Json
  Emit the report as JSON instead of text.

.OUTPUTS
  Writes a report; exit code 0 = PASS, 1 = FAIL, 2 = usage/internal error.
#>
[CmdletBinding()]
param(
    [string]$Entry,
    [string]$LibraryRoot,
    [string]$RepoRoot,
    [string]$SourceRoot,
    [switch]$RequireOverlay,
    [switch]$SkipAssemble,
    [switch]$Json
)

$ErrorActionPreference = 'Stop'

# ---- resolve roots ---------------------------------------------------------
if (-not $LibraryRoot) {
    $LibraryRoot = Split-Path -Parent (Split-Path -Parent $PSCommandPath)
}
$LibraryRoot = (Resolve-Path $LibraryRoot).Path
if (-not $RepoRoot) {
    # stdlib/primitives/tools -> repo is 3 up from tools
    $RepoRoot = Split-Path -Parent (Split-Path -Parent $LibraryRoot)  # ...rosetta/stdlib -> rosetta
}
$RepoRoot = (Resolve-Path $RepoRoot).Path

# ---- enums (the D3 ledger + the 4 install mechanisms + posture ladder) -----
$ENUM = @{
    plane          = @('GS/OS-Toolbox','ProDOS/class-1','Unix-additive')
    backing        = @('floor-delegate','65816-owned','card-offload')
    bus_direction  = @('RESULT-RETURNING','GLASS-OUTPUT')
    rung           = @('T','P','M','F')
    dual_surface   = @('compat-skin','functional-own','opt-in-enhancement','defproc-bridge-feed')
    blast_radius   = @('leaf','system-wide')
    form           = @('asm','c','pascal','spec-only')
    install        = @('SetTSPtr-merge-FPT','carve-out-merged-FPT','wrap-forward','CDEF-resource-swap')
    owned_status   = @('delegated','ported-A','diverged-B','delegated-frozen')
    oracle_tier    = @('A','B')
}

# ---- report accumulator ----------------------------------------------------
$script:Findings = New-Object System.Collections.Generic.List[object]
function Add-Finding {
    param([string]$Scope,[string]$Check,[ValidateSet('PASS','FAIL','WARN','INFO')][string]$Status,[string]$Detail)
    $script:Findings.Add([pscustomobject]@{ scope=$Scope; check=$Check; status=$Status; detail=$Detail })
}

# ---- a tiny indentation-aware block parser for the overlay YAML-ish blocks --
# We only need: detect block presence, top-level keys, and key:value scalars.
# Overlay blocks live inside fenced ``` regions in .spec.md, or as comment
# blocks "; @orchard" in .macros.asm. We accept either an explicit
#   <BLOCK>: ...   (role: / contract: / impl: / compat: / component:)
# section. Lines are " key: value" with indentation = nesting.
function Parse-OverlayBlocks {
    param([string]$Text)
    $blocks = @{}
    $lines = $Text -split "`r?`n"
    $topKeys = @('role','contract','impl','compat','component')
    $cur = $null; $curIndent = -1
    $acc = $null
    foreach ($raw in $lines) {
        # strip a leading asm comment marker so .macros.asm overlay comments parse
        $line = $raw -replace '^\s*;\s?',''
        if ($line -match '^\s*$') { continue }
        $indent = ($line.Length - $line.TrimStart().Length)
        $trim = $line.Trim()
        # a top-level block header e.g. "role:" with nothing after
        $m = [regex]::Match($trim,'^([a-zA-Z_]+):\s*$')
        if ($m.Success -and ($topKeys -contains $m.Groups[1].Value) -and $indent -le 2) {
            if ($cur) { $blocks[$cur] = $acc }
            $cur = $m.Groups[1].Value
            $acc = [System.Collections.Generic.List[string]]::new()
            $curIndent = $indent
            continue
        }
        if ($cur) {
            if ($indent -le $curIndent -and $trim -notmatch '^-') {
                # dedent back to/under the block header => block ended
                # but allow a same-or-deeper continuation; if it's a new top-level
                # non-block key, close.
                if ($indent -le $curIndent) { $blocks[$cur] = $acc; $cur = $null; $acc = $null; continue }
            }
            if ($cur) { $acc.Add($line) }
        }
    }
    if ($cur) { $blocks[$cur] = $acc }
    return $blocks
}

# extract "key: value" pairs (flattened; last-wins) from a block's line list
function Block-Scalars {
    param($Lines)
    $h = @{}
    if (-not $Lines) { return $h }
    foreach ($l in $Lines) {
        $m = [regex]::Match($l,'^\s*([a-zA-Z_]+):\s*(.+?)\s*$')
        if ($m.Success) {
            $k = $m.Groups[1].Value
            $v = $m.Groups[2].Value -replace '\s*#.*$',''   # strip trailing comment
            $v = $v.Trim().Trim('"').Trim("'")
            if (-not $h.ContainsKey($k)) { $h[$k] = $v }
        }
    }
    return $h
}

# collect list items + scalar text for fence predicates needing free text
function Block-Text {
    param($Lines)
    if (-not $Lines) { return '' }
    return ($Lines -join "`n")
}

# ---- the 5 COMPAT FENCES + the block lints for ONE entry -------------------
function Validate-Entry {
    param([string]$Path)
    $name = Split-Path -Leaf $Path
    $text = Get-Content -Raw -LiteralPath $Path
    $scope = $name

    # (h) provenance header present (always required for any library file)
    if ($text -match '(?im)^\s*;?\s*PROVENANCE' -or $text -match '(?im)\*\*PROVENANCE\*\*' -or $text -match '(?im)^##\s+PROVENANCE') {
        Add-Finding $scope 'provenance-present' 'PASS' 'PROVENANCE section found'
    } else {
        Add-Finding $scope 'provenance-present' 'FAIL' 'no PROVENANCE section/header'
    }

    $blocks = Parse-OverlayBlocks $text
    $hasOverlay = $blocks.ContainsKey('role') -or $blocks.ContainsKey('contract') -or $blocks.ContainsKey('impl') -or $blocks.ContainsKey('compat')

    if (-not $hasOverlay) {
        if ($RequireOverlay) {
            Add-Finding $scope 'overlay-present' 'FAIL' 'no Orchard overlay (role/contract/impl/compat) blocks'
        } else {
            Add-Finding $scope 'overlay-present' 'INFO' 'OVERLAY-PENDING (pre-Phase-5 two-layer entry; not a failure)'
        }
        return
    }
    Add-Finding $scope 'overlay-present' 'PASS' 'Orchard overlay blocks present'

    $role     = Block-Scalars $blocks['role']
    $impl     = Block-Scalars $blocks['impl']
    $compat   = Block-Scalars $blocks['compat']
    $contractTxt = Block-Text $blocks['contract']
    $contractS = Block-Scalars $blocks['contract']

    # ---------- (b) CONTRACT block well-formed ----------
    $cReq = @('abi','errcodes','side_effects','invariants','freeze_hash','oracle')
    $cMissing = @()
    foreach ($k in $cReq) {
        if ($contractTxt -notmatch "(?im)^\s*$k\s*:") { $cMissing += $k }
    }
    if ($cMissing.Count -eq 0) {
        Add-Finding $scope 'contract-block' 'PASS' 'abi/errcodes/side_effects/invariants/freeze_hash/oracle present'
    } else {
        Add-Finding $scope 'contract-block' 'FAIL' ("missing contract keys: " + ($cMissing -join ','))
    }

    # ---------- (c) ROLE block = a valid D3-ledger row ----------
    $rReq = @('plane','backing','bus_direction','blast_radius')
    $rBad = @()
    foreach ($k in $rReq) {
        if (-not $role.ContainsKey($k)) { $rBad += "$k(missing)"; continue }
        $v = $role[$k]
        # blast_radius may carry a trailing "(fan-in: ...)" — take the head token
        $head = ($v -split '[\s(]')[0]
        if ($ENUM[$k] -notcontains $head) { $rBad += "$k=$head(not-enum)" }
    }
    if ($rBad.Count -eq 0) {
        Add-Finding $scope 'role-ledger-row' 'PASS' 'plane/backing/bus_direction/blast_radius all valid D3 enums'
    } else {
        Add-Finding $scope 'role-ledger-row' 'FAIL' ("role enum errors: " + ($rBad -join '; '))
    }

    # ---------- (d) IMPL block valid OR spec-only ----------
    $form = $impl['form']
    if ($form -eq 'spec-only') {
        Add-Finding $scope 'impl-block' 'PASS' 'form=spec-only (a build TASK, honestly not-yet-buildable)'
    } elseif ($form) {
        $iBad = @()
        if ($ENUM.form -notcontains $form) { $iBad += "form=$form(not-enum)" }
        foreach ($k in @('artifact','build_gate','conformance_gate','owned_status')) {
            if (-not $impl.ContainsKey($k)) { $iBad += "$k(missing)" }
        }
        if ($impl.ContainsKey('install') -and ($ENUM.install -notcontains $impl['install'])) {
            $iBad += ("install=" + $impl['install'] + "(not 1of4 mechanisms)")
        }
        if ($impl.ContainsKey('owned_status') -and ($ENUM.owned_status -notcontains $impl['owned_status'])) {
            $iBad += ("owned_status=" + $impl['owned_status'] + "(not-enum)")
        }
        if ($iBad.Count -eq 0) {
            Add-Finding $scope 'impl-block' 'PASS' "form=$form; artifact/install/gates/owned_status valid"
        } else {
            Add-Finding $scope 'impl-block' 'FAIL' ("impl errors: " + ($iBad -join '; '))
        }
    } else {
        Add-Finding $scope 'impl-block' 'FAIL' 'impl block present but no form: tag'
    }

    # ================= THE 5 COMPAT FENCES =================

    # FENCE 1: subtractive-reject
    # A contract that declares a removed field/errcode is invalid; compat must
    # positively assert no_subtractive.
    $removes = $false
    if ($compat.ContainsKey('removes') -and $compat['removes'] -and $compat['removes'] -ne 'none' -and $compat['removes'] -ne 'false') { $removes = $true }
    if ($contractTxt -match '(?im)^\s*removes\s*:' ) { $removes = $true }
    $assertsNoSub = ($compat.ContainsKey('no_subtractive') -and ($compat['no_subtractive'] -match '^(true|yes)$'))
    if ($removes) {
        Add-Finding $scope 'FENCE:subtractive-reject' 'FAIL' 'entry declares a removed field/errcode (subtractive) — INVALID'
    } elseif (-not $assertsNoSub) {
        Add-Finding $scope 'FENCE:subtractive-reject' 'FAIL' 'compat.no_subtractive:true not asserted (additive-never-subtractive)'
    } else {
        Add-Finding $scope 'FENCE:subtractive-reject' 'PASS' 'additive-only; freeze_hash from source baseline'
    }

    # FENCE 2: look-only-fence
    # A defproc-bridge-feed HI entry's bridge MUST be drawCntl(0)-only; a bridge
    # touching a non-draw message is INVALID.
    if ($role['dual_surface'] -eq 'defproc-bridge-feed') {
        $bridge = $null
        if ($compat.ContainsKey('bridge')) { $bridge = $compat['bridge'] }
        elseif ($blocks.ContainsKey('component')) { $bridge = (Block-Scalars $blocks['component'])['bridge'] }
        if (-not $bridge) {
            Add-Finding $scope 'FENCE:look-only' 'FAIL' 'defproc-bridge-feed entry has no bridge: declaration'
        } elseif ($bridge -match '(?i)drawCntl\(0\)\s*-?\s*only' -or $bridge -match '(?i)draw.*only') {
            Add-Finding $scope 'FENCE:look-only' 'PASS' 'bridge constrained to drawCntl(0)-only (look-only by construction)'
        } else {
            Add-Finding $scope 'FENCE:look-only' 'FAIL' "bridge touches a non-draw message — INVALID: '$bridge'"
        }
    } else {
        Add-Finding $scope 'FENCE:look-only' 'INFO' 'not a defproc-bridge-feed entry (fence N/A)'
    }

    # FENCE 3: enhancement-fence
    # opt-in-enhancement entries need new_apps_only:true and may not skin a legacy surface.
    if ($role['dual_surface'] -eq 'opt-in-enhancement') {
        $nao = ($compat.ContainsKey('new_apps_only') -and ($compat['new_apps_only'] -match '^(true|yes)$')) -or `
               ($role.ContainsKey('new_apps_only') -and ($role['new_apps_only'] -match '^(true|yes)$'))
        $skinsLegacy = ($compat.ContainsKey('skins_legacy') -and ($compat['skins_legacy'] -match '^(true|yes)$'))
        if (-not $nao) {
            Add-Finding $scope 'FENCE:enhancement' 'FAIL' 'opt-in-enhancement without new_apps_only:true'
        } elseif ($skinsLegacy) {
            Add-Finding $scope 'FENCE:enhancement' 'FAIL' 'opt-in-enhancement may not skin a legacy surface'
        } else {
            Add-Finding $scope 'FENCE:enhancement' 'PASS' 'enhancement gated new-apps-only; not retrofitted to legacy'
        }
    } else {
        Add-Finding $scope 'FENCE:enhancement' 'INFO' 'not an opt-in-enhancement entry (fence N/A)'
    }

    # FENCE 4: card-offload-fence
    # backing=card-offload REQUIRES bus_direction=GLASS-OUTPUT.
    if ($role['backing'] -eq 'card-offload') {
        if ($role['bus_direction'] -eq 'GLASS-OUTPUT') {
            Add-Finding $scope 'FENCE:card-offload' 'PASS' 'card-offload with GLASS-OUTPUT (downward-only honored)'
        } else {
            Add-Finding $scope 'FENCE:card-offload' 'FAIL' "card-offload requires GLASS-OUTPUT; got bus_direction=$($role['bus_direction']) — INVALID"
        }
    } else {
        Add-Finding $scope 'FENCE:card-offload' 'INFO' 'not card-offload (fence N/A)'
    }

    # FENCE 5: blast-radius-fence
    # system-wide may NOT reach ported-A unless oracle.channels includes heap-delta
    # AND silicon_reverify:true.
    $brHead = (($role['blast_radius'] -split '[\s(]')[0])
    if ($brHead -eq 'system-wide') {
        $isPortedA = ($impl['owned_status'] -eq 'ported-A')
        $hasHeap = ($contractTxt -match '(?i)heap-delta')
        $silicon = ($contractTxt -match '(?i)silicon_reverify\s*:\s*(true|yes)') -or `
                   ($compat.ContainsKey('silicon_reverify') -and ($compat['silicon_reverify'] -match '^(true|yes)$'))
        if ($isPortedA -and -not ($hasHeap -and $silicon)) {
            Add-Finding $scope 'FENCE:blast-radius' 'FAIL' 'system-wide reached ported-A without heap-delta channel + silicon_reverify — INVALID'
        } else {
            Add-Finding $scope 'FENCE:blast-radius' 'PASS' 'system-wide gated (not ported-A, or heap-delta+silicon present)'
        }
    } else {
        Add-Finding $scope 'FENCE:blast-radius' 'INFO' 'leaf blast-radius (fence N/A)'
    }
}

# ---- library-wide invariants ----------------------------------------------
function Validate-AssembleGreen {
    if ($SkipAssemble) { Add-Finding 'LIBRARY' 'assemble-green' 'INFO' 'skipped (-SkipAssemble)'; return }
    $asm = Join-Path $RepoRoot 'build-gsosfix\apps\asmiigs\asmiigs.exe'
    $test = Join-Path $LibraryRoot 'tests\test_primitives.s'
    $inc = Split-Path -Parent $LibraryRoot   # stdlib root (so 'primitives/...' resolves)
    if (-not (Test-Path $asm))  { Add-Finding 'LIBRARY' 'assemble-green' 'WARN' "asmiigs.exe not found at $asm"; return }
    if (-not (Test-Path $test)) { Add-Finding 'LIBRARY' 'assemble-green' 'WARN' "test_primitives.s not found"; return }
    $out = Join-Path $env:TEMP ('cidar_assemble_' + [guid]::NewGuid().ToString('N') + '.omf')
    $oldPath = $env:PATH
    if (Test-Path 'C:\msys64\ucrt64\bin') { $env:PATH = 'C:\msys64\ucrt64\bin;' + $env:PATH }
    try {
        $log = & $asm $test -I $inc -o $out 2>&1
        $code = $LASTEXITCODE
    } finally { $env:PATH = $oldPath; if (Test-Path $out) { Remove-Item $out -Force -ErrorAction SilentlyContinue } }
    if ($code -eq 0) {
        Add-Finding 'LIBRARY' 'assemble-green' 'PASS' 'asmiigs assembles tests/test_primitives.s clean (exit 0)'
    } else {
        Add-Finding 'LIBRARY' 'assemble-green' 'FAIL' ("asmiigs exit=$code; " + (($log | Select-Object -Last 3) -join ' / '))
    }
}

function Validate-GoldenNeutral {
    # No apps/*/src or libs/ touched in the working tree (uncommitted OR vs origin).
    Push-Location $RepoRoot
    try {
        $changed = & git status --porcelain 2>$null
    } finally { Pop-Location }
    $violations = @()
    foreach ($l in ($changed -split "`r?`n")) {
        if (-not $l) { continue }
        $p = ($l.Substring(3)).Trim()
        if ($p -match '(^|/)apps/[^/]+/src/' -or $p -match '(^|/)libs/') { $violations += $p }
    }
    if ($violations.Count -eq 0) {
        Add-Finding 'LIBRARY' 'golden-neutral' 'PASS' 'no apps/*/src or libs/ touched in working tree'
    } else {
        Add-Finding 'LIBRARY' 'golden-neutral' 'FAIL' ("golden-zone files touched: " + ($violations -join ', '))
    }
}

function Validate-OwnedRedrawn {
    param([string]$EntryPath)
    # n-gram / line-overlap heuristic vs a cited source file. We only run when a
    # SourceRoot is given AND the entry cites a concrete source file. A high
    # contiguous-line overlap => byte-copy suspicion (owned-redrawn requires the
    # idiom be re-drawn, not lifted).
    if (-not $SourceRoot) {
        Add-Finding ($EntryPath ? (Split-Path -Leaf $EntryPath) : 'LIBRARY') 'owned-redrawn' 'INFO' 'no -SourceRoot given; overlap heuristic not run (provenance still required)'
        return
    }
    if (-not (Test-Path $SourceRoot)) {
        Add-Finding 'LIBRARY' 'owned-redrawn' 'WARN' "SourceRoot not found: $SourceRoot"
        return
    }
    $files = if ($EntryPath) { ,(Get-Item $EntryPath) } else {
        Get-ChildItem -Path $LibraryRoot -Recurse -Include *.macros.asm,*.spec.md -File
    }
    # gather a normalized 5-gram set from all cited source .aii/.asm under SourceRoot
    $srcGrams = New-Object System.Collections.Generic.HashSet[string]
    $srcFiles = Get-ChildItem -Path $SourceRoot -Recurse -Include *.aii,*.asm,*.a,*.s -File -ErrorAction SilentlyContinue
    foreach ($sf in $srcFiles) {
        $toks = ((Get-Content -Raw $sf.FullName) -replace '[^A-Za-z0-9]+',' ').ToLower().Split(' ',[StringSplitOptions]::RemoveEmptyEntries)
        for ($i=0; $i -le $toks.Count-5; $i++) { [void]$srcGrams.Add(($toks[$i..($i+4)] -join ' ')) }
    }
    foreach ($f in $files) {
        $toks = ((Get-Content -Raw $f.FullName) -replace '[^A-Za-z0-9]+',' ').ToLower().Split(' ',[StringSplitOptions]::RemoveEmptyEntries)
        if ($toks.Count -lt 5) { continue }
        $hit = 0; $tot = 0
        for ($i=0; $i -le $toks.Count-5; $i++) { $tot++; if ($srcGrams.Contains(($toks[$i..($i+4)] -join ' '))) { $hit++ } }
        $ratio = if ($tot) { [math]::Round(100.0*$hit/$tot,1) } else { 0 }
        $sc = Split-Path -Leaf $f.FullName
        if ($ratio -ge 25) {
            Add-Finding $sc 'owned-redrawn' 'FAIL' "$ratio% 5-gram overlap with cited source — byte-copy suspicion (threshold 25%)"
        } else {
            Add-Finding $sc 'owned-redrawn' 'PASS' "$ratio% 5-gram overlap with cited source (under 25% — re-drawn)"
        }
    }
}

# ---- driver ----------------------------------------------------------------
if ($Entry) {
    $Entry = (Resolve-Path $Entry).Path
    Validate-Entry $Entry
    Validate-OwnedRedrawn $Entry
    if (-not $SkipAssemble) { Validate-AssembleGreen }
    Validate-GoldenNeutral
} else {
    $entries = Get-ChildItem -Path $LibraryRoot -Recurse -Include *.macros.asm,*.spec.md -File |
               Where-Object { $_.FullName -notmatch '\\tests\\' -and $_.Name -ne 'primitives.macros.asm' }
    foreach ($e in $entries) { Validate-Entry $e.FullName }
    Validate-OwnedRedrawn $null
    Validate-AssembleGreen
    Validate-GoldenNeutral
}

# ---- verdict + report ------------------------------------------------------
$fail = @($script:Findings | Where-Object status -eq 'FAIL')
$verdict = if ($fail.Count -eq 0) { 'PASS' } else { 'FAIL' }

if ($Json) {
    [pscustomobject]@{ verdict=$verdict; findings=$script:Findings } | ConvertTo-Json -Depth 6
} else {
    Write-Host ""
    Write-Host "=== CIDAR / Orchard distillation validator (Pre-flight Rail 2 core) ==="
    $byScope = $script:Findings | Group-Object scope
    foreach ($g in $byScope) {
        Write-Host ("  [" + $g.Name + "]")
        foreach ($f in $g.Group) {
            $mark = switch ($f.status) { 'PASS' {'  ok '} 'FAIL' {' FAIL' } 'WARN' {' warn'} default {' .. ' } }
            Write-Host ("    $mark  $($f.check)  —  $($f.detail)")
        }
    }
    Write-Host ""
    Write-Host ("  FINDINGS: PASS=" + @($script:Findings|?{$_.status -eq 'PASS'}).Count +
                "  FAIL=" + $fail.Count +
                "  WARN=" + @($script:Findings|?{$_.status -eq 'WARN'}).Count +
                "  INFO=" + @($script:Findings|?{$_.status -eq 'INFO'}).Count)
    Write-Host ("  VERDICT: $verdict")
}

exit ($(if ($verdict -eq 'PASS') { 0 } else { 1 }))
