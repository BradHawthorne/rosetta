<#
.SYNOPSIS
  CIDAR / Orchard distillation campaign — Pre-flight Rail 2 (generators):
  the WAVE-ROADMAP GENERATOR.

.DESCRIPTION
  Emits the §4 "executable ownership plan" of design/orchard-usable-distillation-shape.md
  from the primitive library's Orchard-overlay entries + the recovery CALL GRAPH
  (deasmiigs --export-analysis), wave-ordered.

  Row format (one row per entry/surface; GENERATED, not hand-authored):

    | WAVE | surface | backing | bus_dir | rung | dual_surface | build (form)
      | gated_by (oracle.harness) | depends_on | mark | status |

  Generation discipline (per the usable shape §4 + orchard-from-archaeology
  roadmap generator):

    * WAVE ordering from the recovery call-graph (export_analysis call_graph +
      _Macro/_call targets), **SCC-CONDENSED** — call graphs are NOT DAGs
      (manager re-entrancy / dispatcher fan-in). Each strongly-connected cluster
      collapses to one node; its members ship together in the same wave. Wave 0 =
      leaves (sources with no outgoing edge — e.g. IntMath; owned first because
      the DRAW cluster consumes it, ADR-0009 cont.6).

    * depends_on — within-leg edges fall out of the export (MECHANICAL). Cross-leg
      edges (the 7.1-WDEF-spec × GS/OS-WindMgr-guts edge) are AUTHORED at the
      merge and marked "(authored)" so the roadmap stays honest about free vs
      assisted. Authored edges are read from each entry's `depends_on:` overlay
      line carrying "(authored)".

    * gated_by — the entry's contract.oracle.harness (or harness_tmpl skeleton id
      when the harness is generated, not yet named). No row "ships" without it.

    * mark — DISTILLED (specified by the corpus) | ORIGINAL (must be designed; in
      no source). Read from the entry's `mark:` overlay tag; default DISTILLED for
      a real artifact, ORIGINAL for an explicitly-tagged undesigned slot.

    * status — spec-only | ported-A | diverged-B | delegated-frozen (from
      impl.owned_status / impl.form).

  COMPLETENESS METRIC (footer) — makes three-goal "complete ALL upgrades" a NUMBER:
    DISTILLED{ported-A | diverged-B | spec-only} vs ORIGINAL{designed | undesigned},
    with the FINDER layer weighted as a single large block (per orchard-from-archaeology).
    "Orchard spec complete" = every DISTILLED row ported-A/diverged-B AND every
    ORIGINAL row designed.

.PARAMETER LibraryRoot
  stdlib/primitives root. Default: the dir two up from this script.

.PARAMETER SourceRoot
  GS/OS source mirror root. When given (and deasmiigs is present), the call graph
  is harvested via --export-analysis to derive the within-leg edges + SCC waves.
  Omit to fall back to the entries' own `depends_on:` lines (still SCC-condensed).

.PARAMETER Deasmiigs
  Path to deasmiigs.exe (for --export-analysis). Auto-located if omitted.

.PARAMETER FinderWeight
  How many ORIGINAL rows the Finder layer block counts as in the completeness
  metric (it is the largest single ORIGINAL block, not a seam). Default 8.

.PARAMETER OutFile
  Write the roadmap markdown here. Default: docs/cidar/orchard-roadmap.generated.md
  under the repo. Use '-' for stdout only.

.PARAMETER Json
  Also emit the structured roadmap (rows + waves + metric) as JSON to stdout.

.OUTPUTS
  The generated wave-roadmap markdown (+ optional JSON). Exit 0 on success.
#>
[CmdletBinding()]
param(
    [string]$LibraryRoot,
    [string]$SourceRoot,
    [string]$Deasmiigs,
    [int]$FinderWeight = 8,
    [string]$OutFile,
    [switch]$Json
)

$ErrorActionPreference = 'Stop'

# ---- roots -----------------------------------------------------------------
if (-not $LibraryRoot) { $LibraryRoot = Split-Path -Parent (Split-Path -Parent $PSCommandPath) }
$LibraryRoot = (Resolve-Path $LibraryRoot).Path
$RepoRoot = Split-Path -Parent (Split-Path -Parent $LibraryRoot)
if (-not $OutFile) { $OutFile = Join-Path $RepoRoot 'docs\cidar\orchard-roadmap.generated.md' }

# ---- minimal overlay-block reader (shared shape with cidar_validate.ps1) ----
function Read-Overlay {
    param([string]$Text)
    $blocks = @{}
    $lines = $Text -split "`r?`n"
    $topKeys = @('role','contract','impl','compat','component')
    $cur = $null; $curIndent = -1; $acc = $null
    foreach ($raw in $lines) {
        $line = $raw -replace '^\s*;\s?',''
        if ($line -match '^\s*$') { continue }
        $indent = ($line.Length - $line.TrimStart().Length)
        $trim = $line.Trim()
        $m = [regex]::Match($trim,'^([a-zA-Z_]+):\s*$')
        if ($m.Success -and ($topKeys -contains $m.Groups[1].Value) -and $indent -le 2) {
            if ($cur) { $blocks[$cur] = $acc }
            $cur = $m.Groups[1].Value; $acc = [System.Collections.Generic.List[string]]::new(); $curIndent = $indent
            continue
        }
        if ($cur) {
            if ($indent -le $curIndent -and $trim -notmatch '^-') { $blocks[$cur] = $acc; $cur = $null; $acc = $null; continue }
            if ($cur) { $acc.Add($line) }
        }
    }
    if ($cur) { $blocks[$cur] = $acc }
    return $blocks
}
function Scalars {
    param($Lines)
    $h = @{}
    if (-not $Lines) { return $h }
    foreach ($l in $Lines) {
        $m = [regex]::Match($l,'^\s*([a-zA-Z_]+):\s*(.+?)\s*$')
        if ($m.Success) {
            $k = $m.Groups[1].Value
            $v = ($m.Groups[2].Value -replace '\s*#.*$','').Trim().Trim('"').Trim("'")
            if (-not $h.ContainsKey($k)) { $h[$k] = $v }
        }
    }
    return $h
}

# ---- collect entries -------------------------------------------------------
$entryFiles = Get-ChildItem -Path $LibraryRoot -Recurse -Include *.macros.asm,*.spec.md -File |
    Where-Object { $_.FullName -notmatch '\\tests\\' -and $_.Name -ne 'primitives.macros.asm' }

# node = a surface/entry. We key by 'surface' (from role) falling back to file stem.
$nodes = @{}        # id -> @{ surface; backing; bus_dir; rung; dual; form; status; gated; mark; depends=@(); authored=@(); file }
$bySurface = @{}    # surface-name -> id

foreach ($f in $entryFiles) {
    $text = Get-Content -Raw -LiteralPath $f.FullName
    $b = Read-Overlay $text
    $hasOverlay = $b.ContainsKey('role') -or $b.ContainsKey('contract') -or $b.ContainsKey('impl')
    $stem = ($f.Name -replace '\.(macros\.asm|spec\.md)$','')
    $id = $stem
    $role = Scalars $b['role']; $impl = Scalars $b['impl']; $contractTxt = if ($b['contract']) { $b['contract'] -join "`n" } else { '' }

    $surface = if ($role['surface']) { $role['surface'] } else { $stem }
    $backing = if ($role['backing']) { $role['backing'] } else { '-' }
    $busdir  = if ($role['bus_direction']) { $role['bus_direction'] } else { '-' }
    $rung    = if ($role['rung']) { $role['rung'] } else { '-' }
    $dual    = if ($role['dual_surface']) { $role['dual_surface'] } else { '-' }
    $form    = if ($impl['form']) { $impl['form'] } else { 'spec-only' }
    $owned   = if ($impl['owned_status']) { $impl['owned_status'] } else { 'delegated' }
    $status  = if ($form -eq 'spec-only') { 'spec-only' } else { $owned }

    # gated_by: prefer the explicit harness, else the harness_tmpl skeleton id
    $gated = '-'
    $hm = [regex]::Match($contractTxt,'(?im)^\s*harness\s*:\s*(.+?)\s*$')
    if ($hm.Success) { $gated = ($hm.Groups[1].Value -replace '\s*#.*$','').Trim() }
    else {
        $tm = [regex]::Match($contractTxt,'(?im)^\s*harness_tmpl\s*:\s*([A-Za-z0-9\-\+]+)')
        if ($tm.Success) { $gated = '(tmpl) ' + $tm.Groups[1].Value }
    }

    # mark: explicit overlay tag wins; otherwise a real artifact => DISTILLED,
    # an explicit ORIGINAL slot must be tagged.
    $mark = 'DISTILLED'
    $mm = [regex]::Match($text,'(?im)^\s*;?\s*mark\s*:\s*(DISTILLED|ORIGINAL)')
    if ($mm.Success) { $mark = $mm.Groups[1].Value.ToUpper() }
    elseif (-not $hasOverlay) { $mark = 'DISTILLED' }   # pilot two-layer entries are distilled work

    # depends_on: from a 'depends_on:' line anywhere in role/contract/compat or a
    # top-level "; depends_on:" comment. Authored edges carry "(authored)".
    $deps = @(); $authored = @()
    foreach ($dm in [regex]::Matches($text,'(?im)^\s*;?\s*depends_on\s*:\s*(.+?)\s*$')) {
        $list = $dm.Groups[1].Value -split ','
        foreach ($d in $list) {
            $d = $d.Trim()
            if (-not $d -or $d -eq 'none') { continue }
            $isAuth = $d -match '\(authored\)'
            $dd = ($d -replace '\(authored\)','').Trim()
            $deps += $dd
            if ($isAuth) { $authored += $dd }
        }
    }

    $nodes[$id] = [ordered]@{
        id=$id; surface=$surface; backing=$backing; bus_dir=$busdir; rung=$rung; dual=$dual;
        form=$form; status=$status; gated=$gated; mark=$mark; depends=$deps; authored=$authored;
        file=$f.FullName; hasOverlay=$hasOverlay
    }
    $bySurface[$surface] = $id
    $bySurface[$id] = $id
}

# ---- harvest the within-leg call graph from deasmiigs --export-analysis -----
# Each export_analysis JSON carries a call_graph (caller -> [callees]) + symbols.
# We map called symbols back to entry surfaces by name token match. This augments
# the entries' own depends_on with mechanical within-leg edges.
$callEdges = @{}    # id -> set(id)
function Add-Edge { param($from,$to) if ($from -and $to -and $from -ne $to) { if (-not $callEdges.ContainsKey($from)) { $callEdges[$from] = New-Object System.Collections.Generic.HashSet[string] }; [void]$callEdges[$from].Add($to) } }

if (-not $Deasmiigs) {
    $cand = @(
        "$RepoRoot\build-gsosfix\apps\deasmiigs\deasmiigs.exe",
        "$RepoRoot\build\apps\deasmiigs\Release\deasmiigs.exe",
        "$RepoRoot\build-fes\apps\deasmiigs\deasmiigs.exe"
    ) | Where-Object { Test-Path $_ }
    if ($cand) { $Deasmiigs = $cand[0] }
}

$graphSourced = $false
if ($SourceRoot -and $Deasmiigs -and (Test-Path $SourceRoot) -and (Test-Path $Deasmiigs)) {
    # Build a symbol->surface token index so call-graph callee names route to entries.
    # (Heuristic, intentional: the roadmap generator is a planning instrument, not a
    #  byte-exact disassembler — its edges are advisory and SCC-condensed.)
    $tmp = Join-Path $env:TEMP ('cidar_xa_' + [guid]::NewGuid().ToString('N') + '.json')
    $srcFiles = Get-ChildItem -Path $SourceRoot -Recurse -Include *.aii,*.asm,*.a -File -ErrorAction SilentlyContinue | Select-Object -First 40
    $oldPath = $env:PATH
    if (Test-Path 'C:\msys64\ucrt64\bin') { $env:PATH = 'C:\msys64\ucrt64\bin;' + $env:PATH }
    try {
        foreach ($sf in $srcFiles) {
            try { & $Deasmiigs $sf.FullName --export-analysis $tmp 2>$null | Out-Null } catch { continue }
            if (-not (Test-Path $tmp)) { continue }
            try { $xa = Get-Content -Raw $tmp | ConvertFrom-Json } catch { Remove-Item $tmp -Force -EA SilentlyContinue; continue }
            Remove-Item $tmp -Force -EA SilentlyContinue
            $cg = $null
            if ($xa.PSObject.Properties.Name -contains 'call_graph') { $cg = $xa.call_graph }
            elseif ($xa.PSObject.Properties.Name -contains 'callGraph') { $cg = $xa.callGraph }
            if (-not $cg) { continue }
            $graphSourced = $true
            foreach ($p in $cg.PSObject.Properties) {
                $fromId = $bySurface[$p.Name]
                foreach ($callee in @($p.Value)) {
                    $toId = $bySurface["$callee"]
                    if ($fromId -and $toId) { Add-Edge $fromId $toId }
                }
            }
        }
    } finally { $env:PATH = $oldPath }
}

# Always fold each entry's declared depends_on into the edge set (authored + within-leg).
foreach ($id in $nodes.Keys) {
    foreach ($d in $nodes[$id].depends) {
        $toId = if ($bySurface.ContainsKey($d)) { $bySurface[$d] } else { $d }
        Add-Edge $id $toId
    }
}

# ---- SCC condensation (Tarjan) over the edge set ---------------------------
# Nodes that are not in $nodes but appear as edge targets (e.g. an external
# dependency like "IntMath") are kept as phantom nodes so cycles + waves are honest.
$allIds = New-Object System.Collections.Generic.HashSet[string]
foreach ($id in $nodes.Keys) { [void]$allIds.Add($id) }
foreach ($id in $callEdges.Keys) { [void]$allIds.Add($id); foreach ($t in $callEdges[$id]) { [void]$allIds.Add($t) } }

$index = @{}; $low = @{}; $onStack = @{}; $stack = New-Object System.Collections.Generic.Stack[string]
$sccOf = @{}; $sccs = New-Object System.Collections.Generic.List[object]
$counter = 0
function Succ { param($v) if ($callEdges.ContainsKey($v)) { return @($callEdges[$v]) } else { return @() } }

# iterative Tarjan (avoid deep recursion)
foreach ($start in $allIds) {
    if ($index.ContainsKey($start)) { continue }
    $work = New-Object System.Collections.Generic.Stack[object]
    $work.Push(@{ v=$start; it=0 })
    while ($work.Count -gt 0) {
        $frame = $work.Peek()
        $v = $frame.v
        if ($frame.it -eq 0) {
            $index[$v] = $counter; $low[$v] = $counter; $counter++
            $stack.Push($v); $onStack[$v] = $true
        }
        $succ = @(Succ $v)
        $advanced = $false
        while ($frame.it -lt $succ.Count) {
            $w = $succ[$frame.it]; $frame.it++
            if (-not $index.ContainsKey($w)) {
                $work.Push(@{ v=$w; it=0 }); $advanced = $true; break
            } elseif ($onStack.ContainsKey($w) -and $onStack[$w]) {
                if ($low[$w] -lt $low[$v]) { $low[$v] = $low[$w] }
            }
        }
        if ($advanced) { continue }
        # all successors processed: on return, relax parent low-link
        if ($low[$v] -eq $index[$v]) {
            $members = New-Object System.Collections.Generic.List[string]
            do { $w = $stack.Pop(); $onStack[$w] = $false; $members.Add($w) } while ($w -ne $v)
            $sccId = 'scc' + $sccs.Count
            foreach ($m in $members) { $sccOf[$m] = $sccId }
            $sccs.Add([pscustomobject]@{ id=$sccId; members=@($members) })
        }
        [void]$work.Pop()
        if ($work.Count -gt 0) {
            $parent = $work.Peek().v
            if ($low[$v] -lt $low[$parent]) { $low[$parent] = $low[$v] }
        }
    }
}

# ---- condensed DAG + wave (longest-path-from-leaf) -------------------------
# Build condensation edges; a wave = the longest dependency depth (leaves = wave 0).
$condEdges = @{}   # sccId -> set(sccId) : "A depends_on B" => edge A->B (A waits for B)
foreach ($from in $callEdges.Keys) {
    foreach ($to in $callEdges[$from]) {
        $a = $sccOf[$from]; $bb = $sccOf[$to]
        if ($a -and $bb -and $a -ne $bb) {
            if (-not $condEdges.ContainsKey($a)) { $condEdges[$a] = New-Object System.Collections.Generic.HashSet[string] }
            [void]$condEdges[$a].Add($bb)
        }
    }
}
# wave(scc) = 0 if it depends on nothing; else 1 + max wave of deps. (memoized DFS;
# condensation is a DAG so this terminates.)
$wave = @{}
function Wave-Of {
    param($scc)
    if ($wave.ContainsKey($scc)) { return $wave[$scc] }
    $wave[$scc] = 0   # guard (DAG, no cycles after condensation)
    $mx = -1
    if ($condEdges.ContainsKey($scc)) {
        foreach ($d in $condEdges[$scc]) { $w = Wave-Of $d; if ($w -gt $mx) { $mx = $w } }
    }
    $wave[$scc] = $mx + 1
    return $wave[$scc]
}
foreach ($s in $sccs) { [void](Wave-Of $s.id) }

# ---- assemble rows (only real entries; phantoms inform waves/cycles only) ---
$rows = New-Object System.Collections.Generic.List[object]
foreach ($id in $nodes.Keys) {
    $n = $nodes[$id]
    $w = $wave[$sccOf[$id]]
    # render depends_on with (authored) marks + flag SCC co-members (cycle)
    $depRender = @()
    foreach ($d in $n.depends) {
        $tag = if ($n.authored -contains $d) { "$d (authored)" } else { $d }
        $depRender += $tag
    }
    $sccMembers = ($sccs | Where-Object id -eq $sccOf[$id]).members
    $inCycle = ($sccMembers.Count -gt 1)
    if ($inCycle) {
        $others = @($sccMembers | Where-Object { $_ -ne $id })
        $depRender += ("SCC[" + ($others -join ',') + "]")
    }
    $rows.Add([pscustomobject]@{
        wave=$w; surface=$n.surface; backing=$n.backing; bus_dir=$n.bus_dir; rung=$n.rung;
        dual_surface=$n.dual; build=$n.form; gated_by=$n.gated;
        depends_on=(($depRender -join '; ')); mark=$n.mark; status=$n.status;
        scc=$sccOf[$id]; in_cycle=$inCycle
    })
}
$rows = @($rows | Sort-Object wave, mark, surface)

# ---- completeness metric (footer) ------------------------------------------
$dist = @($rows | Where-Object mark -eq 'DISTILLED')
$orig = @($rows | Where-Object mark -eq 'ORIGINAL')
$d_portedA  = @($dist | Where-Object status -eq 'ported-A').Count
$d_diverged = @($dist | Where-Object status -eq 'diverged-B').Count
$d_frozen   = @($dist | Where-Object status -eq 'delegated-frozen').Count
$d_speconly = @($dist | Where-Object { $_.status -eq 'spec-only' -or $_.status -eq 'delegated' }).Count
$o_designed   = @($orig | Where-Object { $_.status -ne 'spec-only' -and $_.status -ne 'delegated' -and $_.status -ne 'undesigned' }).Count
$o_undesigned = @($orig | Where-Object { $_.status -eq 'spec-only' -or $_.status -eq 'delegated' -or $_.status -eq 'undesigned' }).Count
# Finder layer weighted as one big ORIGINAL block (largest single ORIGINAL block).
$o_undesigned_weighted = $o_undesigned + $FinderWeight
$distDone = $d_portedA + $d_diverged
$specComplete = ($d_speconly -eq 0) -and ($o_undesigned -eq 0)

# ---- render markdown -------------------------------------------------------
$sb = New-Object System.Text.StringBuilder
$null = $sb.AppendLine("# Orchard wave-roadmap (GENERATED — do not hand-edit)")
$null = $sb.AppendLine("")
$null = $sb.AppendLine("> Emitted by ``stdlib/primitives/tools/cidar_roadmap.ps1`` from the library's")
$null = $sb.AppendLine("> Orchard-overlay entries + the recovery call-graph, **SCC-condensed**")
$null = $sb.AppendLine("> (call graphs are not DAGs). Per design/orchard-usable-distillation-shape.md §4.")
$null = $sb.AppendLine("> Generated: $(Get-Date -Format o)")
$srcNote = if ($graphSourced) { "deasmiigs --export-analysis (within-leg) + entry depends_on (authored)" } else { "entry depends_on lines only (no SourceRoot/deasmiigs graph this run)" }
$null = $sb.AppendLine("> Edge source: $srcNote")
$null = $sb.AppendLine("")
$null = $sb.AppendLine("| WAVE | surface | backing | bus_dir | rung | dual_surface | build (form) | gated_by | depends_on | mark | status |")
$null = $sb.AppendLine("|------|---------|---------|---------|------|--------------|--------------|----------|------------|------|--------|")
foreach ($r in $rows) {
    $dep = if ($r.depends_on) { $r.depends_on } else { '—' }
    $null = $sb.AppendLine("| $($r.wave) | $($r.surface) | $($r.backing) | $($r.bus_dir) | $($r.rung) | $($r.dual_surface) | $($r.build) | $($r.gated_by) | $dep | $($r.mark) | $($r.status) |")
}
$null = $sb.AppendLine("")
$cycleRows = @($rows | Where-Object in_cycle)
if ($cycleRows.Count -gt 0) {
    $null = $sb.AppendLine("**SCC cycles (shipped together within their wave):**")
    foreach ($g in ($cycleRows | Group-Object scc)) {
        $null = $sb.AppendLine("- $($g.Name): " + (($g.Group.surface) -join ', '))
    }
    $null = $sb.AppendLine("")
} else {
    $null = $sb.AppendLine("**SCC cycles:** none detected (the current corpus condenses to a DAG; the SCC pass still ran).")
    $null = $sb.AppendLine("")
}
$null = $sb.AppendLine("## Completeness metric (Finder-weighted)")
$null = $sb.AppendLine("")
$bt = [char]0x60
$null = $sb.AppendLine("${bt}DISTILLED{ported-A=$d_portedA, diverged-B=$d_diverged, delegated-frozen=$d_frozen, spec-only/delegated=$d_speconly}${bt}  ")
$null = $sb.AppendLine("${bt}ORIGINAL{designed=$o_designed, undesigned=$o_undesigned (+Finder block weight $FinderWeight = $o_undesigned_weighted)}${bt}")
$null = $sb.AppendLine("")
$totalDist = [math]::Max(1, $dist.Count)
$pct = [math]::Round(100.0 * $distDone / $totalDist, 1)
$null = $sb.AppendLine("- DISTILLED owned (ported-A + diverged-B): **$distDone / $($dist.Count)**  (= $pct% of the distilled surface)")
$null = $sb.AppendLine("- ORIGINAL still-undesigned (Finder-weighted): **$o_undesigned_weighted**")
$null = $sb.AppendLine("- Orchard-spec-complete: **$specComplete**  (every DISTILLED row ported-A/diverged-B AND every ORIGINAL row designed)")
$null = $sb.AppendLine("")
$null = $sb.AppendLine("> Leg-gating note: today GS/OS-guts rows are reachable; Mac-HI rows stay spec-only")
$null = $sb.AppendLine("> until the 7.1 leg lands; ORIGINAL rows (the ~8 draw seams + the card-render")
$null = $sb.AppendLine("> bridge + the Finder layer) are slotted, depended-on, and undesigned.")

$md = $sb.ToString()
if ($OutFile -ne '-') {
    $dir = Split-Path -Parent $OutFile
    if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force $dir | Out-Null }
    Set-Content -LiteralPath $OutFile -Value $md -Encoding UTF8
    Write-Host "wrote roadmap: $OutFile  ($($rows.Count) rows, $($sccs.Count) SCC nodes, max wave $(@($wave.Values | Measure-Object -Maximum).Maximum))"
}
Write-Host $md

if ($Json) {
    [pscustomobject]@{
        rows = $rows
        sccs = @($sccs | ForEach-Object { [pscustomobject]@{ id=$_.id; members=$_.members; wave=$wave[$_.id] } })
        metric = [pscustomobject]@{
            distilled = [pscustomobject]@{ portedA=$d_portedA; divergedB=$d_diverged; delegatedFrozen=$d_frozen; specOnly=$d_speconly; done=$distDone; total=$dist.Count; pct=$pct }
            original  = [pscustomobject]@{ designed=$o_designed; undesigned=$o_undesigned; finderWeight=$FinderWeight; undesignedWeighted=$o_undesigned_weighted }
            specComplete = $specComplete
        }
        graphSourced = $graphSourced
    } | ConvertTo-Json -Depth 6
}
exit 0
