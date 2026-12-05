#Requires -Version 5.1
<#
.SYNOPSIS
    Blocks a push from this repo when the remote does not belong to this project.

.DESCRIPTION
    VQEAFEngine and VXPEngine are two different products that share only a UI shell.
    On 05/12/2026 an agent pushed VQEAFEngine code into the VXPEngine repo because
    `git remote -v` said VXPEngine and that was taken as the truth about which
    project this is. It is not: the remote is leftover configuration.

    This script decides from the working tree, not from the remote. Exit code 1
    means STOP - do not push.

    Run:  powershell -NoProfile -ExecutionPolicy Bypass -File ai/agents/check-repo-identity.ps1
#>

$ErrorActionPreference = 'Stop'
$failed = 0

function Fail($msg)  { Write-Host "  [STOP] $msg" -ForegroundColor Red;    $script:failed++ }
function Ok($msg)    { Write-Host "  [ ok ] $msg" -ForegroundColor Green }
function Warn($msg)  { Write-Host "  [warn] $msg" -ForegroundColor Yellow }

function Get-RepoRoot {
    $d = $PSScriptRoot
    while ($d -and -not (Test-Path -LiteralPath (Join-Path $d '.git'))) {
        $parent = Split-Path -Parent $d
        if ($parent -eq $d) { return $null }
        $d = $parent
    }
    return $d
}

$root = Get-RepoRoot
if (-not $root) { Write-Host "[STOP] Khong tim thay .git" -ForegroundColor Red; exit 1 }
Set-Location $root

Write-Host "== 1. Thu muc co dung la VQEAFEngine? =="
$leaf = Split-Path -Leaf $root
if ($leaf -eq 'VQEAFEngine') { Ok "thu muc: $leaf" }
else { Warn "thu muc la '$leaf', khong phai 'VQEAFEngine' - kiem tra lai ngu canh" }

# The README states the product identity; the remote does not.
$readme = Join-Path $root 'README.md'
if (Test-Path -LiteralPath $readme) {
    $head = (Get-Content -LiteralPath $readme -TotalCount 12) -join "`n"
    if ($head -match 'VQEAFEngine') { Ok "README mo dau bang VQEAFEngine" }
    else { Fail "README khong mo dau bang VQEAFEngine" }
    if ($head -match 'hai dự án khác nhau|hai du an khac nhau') {
        Ok "README tu khai bao VQEAFEngine != VXPEngine"
    }
} else { Warn "khong thay README.md" }

Write-Host ""
Write-Host "== 2. Remote co tro VXPEngine khong? =="
$remotes = @(& git remote -v 2>$null)
if ($remotes.Count -eq 0) {
    Warn "repo khong co remote nao - push se khong di dau"
} else {
    $vxp = $remotes | Where-Object { $_ -match 'VXPEngine' }
    if ($vxp) {
        Fail "remote tro ve VXPEngine - day la repo cua DU AN KHAC:"
        $vxp | ForEach-Object { Write-Host "         $_" -ForegroundColor Red }
        Write-Host "         => Dung lai. Tao repo VQEAFEngine roi:" -ForegroundColor Yellow
        Write-Host "            git remote set-url origin <repo-moi>" -ForegroundColor Yellow
    } else {
        $remotes | ForEach-Object { Ok "remote: $_" }
    }
}

Write-Host ""
Write-Host "== 3. Stage co file xoa (D) nao khong? =="
# Deleting 5.288 files is normal for this QEAPP-only tree, but committing the
# deletion would strip engine/ etc. from the shared repo.
$staged = @(& git diff --cached --name-status 2>$null)
$deleted = @($staged | Where-Object { $_ -match '^D\s' })
if ($deleted.Count -gt 0) {
    Fail "$($deleted.Count) file D dang duoc stage - se xoa chuoi khoi repo"
    $deleted | Select-Object -First 5 | ForEach-Object { Write-Host "         $_" -ForegroundColor Red }
} else {
    $mod = @($staged | Where-Object { $_ -match '^M\s' })
    Ok "khong co file D; $($mod.Count) file M"
}

Write-Host ""
Write-Host "== 4. Stage co file vuot 100 MB (gioi han GitHub)? =="
$big = @()
foreach ($line in ($staged | Where-Object { $_ -match '^[AM]\s' })) {
    $p = ($line -split "`t")[-1]
    if (Test-Path -LiteralPath $p) {
        $len = (Get-Item -LiteralPath $p).Length
        if ($len -gt 100MB) { $big += "$([math]::Round($len/1MB,1)) MB  $p" }
    }
}
if ($big.Count -gt 0) {
    Fail "$($big.Count) file > 100 MB - GitHub se tu choi"
    $big | ForEach-Object { Write-Host "         $_" -ForegroundColor Red }
} else { Ok "khong co file > 100 MB trong stage" }

Write-Host ""
Write-Host "== 5. Co file rac chua ignore dang bi stage? =="
$junk = @($staged | Where-Object { $_ -match '(^|\s)(tmp/|reports/.*\.log|dist-|fonts/|stagetest/)' })
if ($junk.Count -gt 0) {
    Fail "$($junk.Count) file trong tmp/ reports/ dist-*/ fonts/ bi stage"
    $junk | Select-Object -First 5 | ForEach-Object { Write-Host "         $_" -ForegroundColor Red }
} else { Ok "khong co file rac build trong stage" }

Write-Host ""
Write-Host ("=" * 58)
if ($failed -gt 0) {
    Write-Host " KET QUA: $failed loi - KHONG DUOC PUSH" -ForegroundColor Red
    Write-Host " Doc ai/agents/README.md truoc khi lam tiep." -ForegroundColor Yellow
    exit 1
}
Write-Host " KET QUA: qua het kiem tra - co the push" -ForegroundColor Green
exit 0
