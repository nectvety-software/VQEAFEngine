param(
    [int]$Days = 3,
    [switch]$Execute
)

# TEMP cleanup with a firm age floor.
#
# 18 GB lives in TEMP and OpenCode/WorkBuddy are actively running, so the
# directory cannot be deleted wholesale. Only files whose LastWriteTime is older
# than $Days are candidates; anything currently open fails the delete and is
# counted, not forced.

$ErrorActionPreference = 'SilentlyContinue'
$temp = "$env:LOCALAPPDATA\Temp"
$cutoff = (Get-Date).AddDays(-$Days)

function Get-Size($items) {
    $s = ($items | Measure-Object Length -Sum).Sum
    if ($null -eq $s) { return 0 }
    return [math]::Round($s / 1MB, 1)
}

$all = @(Get-ChildItem -LiteralPath $temp -Recurse -Force -File -ErrorAction SilentlyContinue)
$before = Get-Size $all

$candidates = @($all | Where-Object { $_.LastWriteTime -lt $cutoff })
"TEMP            : $temp"
"cutoff          : $cutoff  (> $Days ngay)"
"tong truoc      : $before MB  ($($all.Count) file)"
"ung vien xoa    : $(Get-Size $candidates) MB  ($($candidates.Count) file)"

# What kind of things are these, by top-level folder?
""
"=== ung vien theo thu muc goc ==="
$candidates |
    Group-Object { ($_.FullName.Substring($temp.Length).TrimStart('\') -split '\\')[0] } |
    ForEach-Object {
        [PSCustomObject]@{
            Folder = $_.Name
            MB     = [math]::Round((($_.Group | Measure-Object Length -Sum).Sum)/1MB, 1)
            Files  = $_.Count
        }
    } | Sort-Object MB -Descending | Select-Object -First 20 | Format-Table -AutoSize

if (-not $Execute) {
    ""
    "DRY RUN - chua xoa gi. Them -Execute de xoa that."
    exit 0
}

""
"=== dang xoa ==="
$deleted = 0
$freed = [long]0
$locked = 0
$errors = 0

foreach ($f in $candidates) {
    $len = $f.Length
    try {
        Remove-Item -LiteralPath $f.FullName -Force -ErrorAction Stop
        $deleted++
        $freed += $len
    } catch {
        if ($_.Exception.Message -match 'being used|denied|in use') { $locked++ } else { $errors++ }
    }
}

"da xoa          : $deleted file"
"giai phong      : $([math]::Round($freed/1MB,1)) MB"
"bi khoa (bo qua): $locked"
"loi khac        : $errors"

# Remove now-empty directories, deepest first.
$dirs = @(Get-ChildItem -LiteralPath $temp -Recurse -Force -Directory -ErrorAction SilentlyContinue)
$removed = 0
foreach ($d in ($dirs | Sort-Object { $_.FullName.Length } -Descending)) {
    try {
        if (-not (Get-ChildItem -LiteralPath $d.FullName -Force -ErrorAction SilentlyContinue)) {
            Remove-Item -LiteralPath $d.FullName -Force -ErrorAction Stop
            $removed++
        }
    } catch { }
}
"thu muc rong da xoa : $removed"

$after = Get-Size @(Get-ChildItem -LiteralPath $temp -Recurse -Force -File -ErrorAction SilentlyContinue)
""
"tong sau        : $after MB"
"giam            : $([math]::Round($before - $after,1)) MB"
