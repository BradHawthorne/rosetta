<#
.SYNOPSIS
  CIDAR / Orchard distillation campaign — Pre-flight Rail 2 (generators):
  the ORACLE-HARNESS TEMPLATE GENERATOR.

.DESCRIPTION
  A new entry should NOT hand-wire its behavioral-differential oracle. Per the
  usable shape §1 (`harness_tmpl`, critic-folded), an entry names a SKELETON ID and
  its `<name>_oracle.s` (vectors + channels + teeth) is GENERATED from its contract
  block — not authored per entry.

  This tool reads ONE entry's `contract:` overlay block and emits an `*_oracle.s`
  skeleton matching the LIVE m0/*_oracle.s shape (the 7 IntMath leaves +
  scheme_diff_validate): a STOCK-vs-OWNED differential over a vector battery, an
  $E1 sentinel verdict ($A55A all-match / $DEAD drift), and a `-D WRONG` teeth
  knob — the structure morphiigs step 4.5/4.6/4.9 wires in.

  Skeleton families (from contract.oracle.harness_tmpl):

    tier-A-output            — single-word output equality vs ROM dispatcher
    tier-A-output+errcode    — output word + carry/errcode-VALUE channel
    tier-A-multiword         — multi-word result (e.g. quotient+remainder, 62B rec)
    record-hash-statediff    — a record word-sum hash (the scheme_diff bridge mode:
                               draw-only wrapper ON==OFF on the record, pixels differ)
    heap-delta-sequence      — pre/post heap-purge-delta channel (system-wide gate)

  The emitted skeleton is a SCAFFOLD (the OWNED routine + the real STOCK dispatch
  call are TODO-marked for the porter): it captures vectors + channels + the verdict
  publish + the teeth knob from the contract, so the porter fills only the algorithm.
  This converts the oracle from "authored per entry" to "generated from contract".

.PARAMETER Entry
  Path to the entry (.spec.md / .macros.asm) carrying the contract: overlay block.

.PARAMETER OutDir
  Where to write <name>_oracle.s. Default: alongside the entry. '-' = stdout only.

.PARAMETER Force
  Overwrite an existing <name>_oracle.s.

.OUTPUTS
  The generated <name>_oracle.s skeleton. Exit 0 on success, 1 if no contract block.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Entry,
    [string]$OutDir,
    [switch]$Force
)
$ErrorActionPreference = 'Stop'
$Entry = (Resolve-Path $Entry).Path
$text  = Get-Content -Raw -LiteralPath $Entry
$stem  = (Split-Path -Leaf $Entry) -replace '\.(macros\.asm|spec\.md)$',''

# ---- pull the contract: block (indentation-aware, same parser shape) -------
function Get-Block {
    param([string]$Text,[string]$Name)
    $lines = $Text -split "`r?`n"; $acc = New-Object System.Collections.Generic.List[string]
    $in = $false; $hdrIndent = -1
    foreach ($raw in $lines) {
        $line = $raw -replace '^\s*;\s?',''
        if ($line -match '^\s*$') { if ($in) { $acc.Add('') }; continue }
        $indent = ($line.Length - $line.TrimStart().Length); $trim = $line.Trim()
        if (-not $in) {
            if ($trim -match "^$Name`:\s*$" -and $indent -le 2) { $in = $true; $hdrIndent = $indent }
            continue
        }
        if ($indent -le $hdrIndent -and $trim -notmatch '^-' -and $trim -match '^[a-zA-Z_]+:') { break }
        $acc.Add($line)
    }
    return ,$acc
}
$contract = Get-Block $text 'contract'
if (-not $contract -or $contract.Count -eq 0) {
    Write-Host "NO contract: block in $stem — cannot generate an oracle skeleton."
    exit 1
}
$ctxt = $contract -join "`n"

function Field { param($Name,$Default='') $m=[regex]::Match($ctxt,"(?im)^\s*$Name\s*:\s*(.+?)\s*$"); if($m.Success){ ($m.Groups[1].Value -replace '\s*#.*$','').Trim() } else { $Default } }

$tmpl   = Field 'harness_tmpl' 'tier-A-output'
$tier   = Field 'tier' 'A'
$dispatcher = Field 'dispatcher' '$E10000 (TODO: ldx #toolcall)'
$harness = Field 'harness' '(generated — wire into morphiigs)'
# channels list (may be "[output, errcode-value]" or a YAML list)
$channels = ''
$cm = [regex]::Match($ctxt,'(?ims)channels\s*:\s*\[([^\]]*)\]'); if ($cm.Success) { $channels = $cm.Groups[1].Value.Trim() }
if (-not $channels) { foreach ($m in [regex]::Matches($ctxt,'(?im)^\s*-\s*(output|errcode-value|side-effect|record-layout|heap-delta|sp-delta|revert-residue)\b')) { $channels += ($m.Groups[1].Value + ', ') } }
if (-not $channels) { $channels = 'output' }

# vectors: collect declared corner cases if present, else seed canonical edges
$vecLines = New-Object System.Collections.Generic.List[string]
$inVec = $false
foreach ($l in $contract) {
    if ($l -match '(?i)^\s*vectors\s*:') { $inVec = $true; continue }
    if ($inVec) {
        if ($l -match '^\s*-\s*(.+)$') { $vecLines.Add($Matches[1].Trim()) }
        elseif ($l -match '^\s*[a-zA-Z_]+:') { $inVec = $false }
    }
}

# per-skeleton verdict slots + a comment describing the channel
switch -Regex ($tmpl) {
    'tier-A-output\+errcode' { $skelDesc='single output word + carry/errcode-VALUE'; $cmpComment='compare output word AND the errcode value (NOT just "carry set")' }
    'tier-A-multiword'       { $skelDesc='multi-word result record (quotient+remainder / N-word)'; $cmpComment='compare EVERY result word (loop the out_shape extent)' }
    'record-hash-statediff'  { $skelDesc='record word-sum hash, bridge ON==OFF (pixels differ)'; $cmpComment='hash the record both ways: wrapper-ON hash == wrapper-OFF (stock) hash' }
    'heap-delta-sequence'    { $skelDesc='pre/post heap-purge-delta sequence (system-wide gate)'; $cmpComment='capture heap free before/after; OWNED delta == STOCK delta' }
    default                  { $skelDesc='single output word equality vs ROM'; $cmpComment='compare the single output word'; $tmpl='tier-A-output' }
}

# build the vector emit (use declared corners, else canonical zero/sign/overflow)
if ($vecLines.Count -gt 0) {
    $vecEmit = ($vecLines | ForEach-Object { "        dc i2'$_'  ; (from contract.vectors)" }) -join "`n"
    $nvec = $vecLines.Count
} else {
    $vecEmit = @"
        dc i2'`$0000,`$0000'    ; zero corner
        dc i2'`$0001,`$0001'    ; identity
        dc i2'`$FFFF,`$FFFF'    ; saturation/overflow corner (MANDATORY — the FixRound bug class)
        dc i2'`$8000,`$7FFF'    ; sign boundary
"@
    $nvec = 4
}

$now = Get-Date -Format o
$skel = @"
;-----------------------------------------------------------
; ${stem}_oracle.s - GENERATED behavioral-differential oracle skeleton.
;
;   *** GENERATED by stdlib/primitives/tools/cidar_oracle_gen.ps1 from the
;       contract: block of ${stem} — DO NOT hand-author; re-generate on contract
;       change. The porter fills only the two TODO bodies (STOCK dispatch +
;       OWNED algorithm). Generated: $now ***
;
; Skeleton family : $tmpl  ($skelDesc)
; Oracle tier     : $tier
; Dispatcher      : $dispatcher
; Channels        : $channels
; Wires into      : $harness
;
; ADR-0009 Strangler-Membrane spine: prove an OWNED re-impl is contract-identical
; to the genuine ROM across the vector battery — the differential the name/number
; (front-door) gate and the status=OK gate are BLIND to. The verdict is one `$E1
; sentinel; a `-D WRONG` teeth knob mutates OWNED so the gate goes RED (non-vacuous).
;
; Build/gate (pattern): pwsh m0/${stem}_oracle_validate.ps1   (gate + teeth)
;-----------------------------------------------------------
        MACHINE 65816
        LONGA   ON
        LONGI   ON
        INCLUDE 'rosetta.macros.asm'

NVEC     equ $nvec               ; vector-battery length (from contract.vectors)

; --- $E1 publish slots (LONG stores; DBR stays = program bank) ---
E1SENT   equ `$E11F80            ; verdict: `$A55A all-match / `$DEAD drift
E1CNT    equ `$E11F82            ; entries processed (= NVEC)
E1BAD    equ `$E11F84            ; first mismatch index (`$FFFF none)

        PROC Main
Start   ENTRY
        _Native16
        phk
        plb                      ; DBR = program bank

        lda #`$A55A
        sta Sentinel             ; optimistic; a mismatch flips it to `$DEAD
        lda #`$FFFF
        sta FirstBad
        stz Cnt

@loop
        ; --- fetch this entry's inputs (VVEC stride = 4 bytes) ---
        lda Cnt
        asl a
        asl a                    ; *4 (TODO: widen stride if out_shape > 1 input pair)
        tax
        lda VVEC,x
        sta CurA
        lda VVEC+2,x
        sta CurB

        ; ================= STOCK: the genuine ROM surface =================
        ; TODO(porter): invoke the real surface via the dispatcher.
        ;   $dispatcher
        ; Channel mode: $cmpComment
        ;   For tier-A-output  : push args, jsl `$E10000, pull -> StockLo[/StockHi]
        ;   For record-statediff: install the draw-only wrapper OFF, capture record hash -> StockLo
        ;   For heap-delta     : capture heap-free, run, recapture -> StockLo = delta
        ; (left as a scaffold marker so the skeleton assembles as a stub:)
        stz StockLo
        stz StockHi

        ; ================= OWNED: the re-implementation =================
        lda CurA
        sta OA
        lda CurB
        sta OB
        jsr OwnedImpl            ; -> OResLo (, OResHi)

        ; --- differential compare ($cmpComment) ---
        lda StockLo
        cmp OResLo
        bne @bad
"@

# multiword/record skeletons also compare the high word
if ($tmpl -match 'multiword|record-hash-statediff|heap-delta') {
    $skel += @"

        lda StockHi
        cmp OResHi
        bne @bad
"@
}

$skel += @"

        bra @ok
@bad
        lda Sentinel
        cmp #`$A55A              ; record only the FIRST mismatch
        bne @ok
        lda #`$DEAD
        sta Sentinel
        lda Cnt
        sta FirstBad
@ok
        inc Cnt
        lda Cnt
        cmp #NVEC
        bcc @loop

        ; --- publish the verdict (LONG stores) ---
        lda Sentinel
        sta >E1SENT
        lda Cnt
        sta >E1CNT
        lda FirstBad
        sta >E1BAD
@hold   bra @hold

;-----------------------------------------------------------
; OwnedImpl - TODO(porter): the faithful re-implementation distilled from the
; entry's CANONICAL SPEC (the understood algorithm, re-authored — never byte-copied).
; A correct impl => contract-identical to the ROM by construction (Tier-$tier).
; In:  OA, OB.   Out: OResLo (, OResHi for multi-word/record skeletons).
;-----------------------------------------------------------
OwnedImpl
        if WRONG
        ; TEETH: a deliberate corruption so the gate goes RED under -D WRONG,
        ;        proving the oracle is non-vacuous. TODO(porter): make this a
        ;        plausible-but-wrong variant of the real algorithm.
        lda #`$0000
        sta OResLo
        sta OResHi
        else
        ; TODO(porter): the real re-authored algorithm here.
        lda OA
        sta OResLo
        lda OB
        sta OResHi
        endif
        rts

; --- state ---
Cnt      ds 2
CurA     ds 2
CurB     ds 2
StockLo  ds 2
StockHi  ds 2
OA       ds 2
OB       ds 2
OResLo   ds 2
OResHi   ds 2
Sentinel ds 2
FirstBad ds 2

; --- the vector battery (channels: $channels) ---
; saturation/overflow corner is MANDATORY (the green-but-wrong class the
; 12-entry vector missed — usable shape §1).
VVEC
$vecEmit
        ENDP
        END
"@

# ---- write -----------------------------------------------------------------
if (-not $OutDir) { $OutDir = Split-Path -Parent $Entry }
if ($OutDir -ne '-') {
    if (-not (Test-Path $OutDir)) { New-Item -ItemType Directory -Force $OutDir | Out-Null }
    $out = Join-Path $OutDir ($stem + '_oracle.s')
    if ((Test-Path $out) -and -not $Force) {
        Write-Host "exists (use -Force): $out"
    } else {
        Set-Content -LiteralPath $out -Value $skel -Encoding UTF8
        Write-Host "generated oracle skeleton: $out  (family=$tmpl, NVEC=$nvec, tier=$tier)"
    }
}
if ($OutDir -eq '-') { Write-Host $skel }
exit 0
