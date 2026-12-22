# Shared by wpr-capture.ps1, wpr-hotkey.ps1 and capture-session.ps1 (dot-sourced): where captures go, and WPR itself.
# From MediEvil's research/tools (copied 2026-12-22). Captures go under $CaptureRoot: the environment variable
# K2X_CAPTURES, or <workspace>\captures. Where they should go is not decided yet (kb work item
# build-setup); a junction to another drive works, its real path is used.
#
# WPR's -stop rejects a results path that passes through a junction: "Invalid results path passed for
# starting the trace", 0xc5600600, and nothing is saved (MediEvil, 2026-11-15, after its capture folder
# became a junction to D:), so the traces folder is resolved to its real path first.

# The path with every junction or symbolic link along it replaced by its target.
function Get-RealPath([string]$Path) {
    $parts = $Path.TrimEnd('\').Split('\')
    $real = $parts[0] + '\'
    foreach ($part in $parts[1..($parts.Length - 1)]) {
        $real = Join-Path $real $part
        $item = Get-Item -LiteralPath $real -Force -ErrorAction SilentlyContinue
        if ($item -and ($item.LinkType -eq 'Junction' -or $item.LinkType -eq 'SymbolicLink')) {
            $real = [string]($item.Target | Select-Object -First 1)
        }
    }
    $real
}

$CaptureRoot = if ($env:K2X_CAPTURES) { $env:K2X_CAPTURES } else { [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\captures')) }
$TraceDir = Join-Path $CaptureRoot 'wpr'
New-Item -ItemType Directory -Force $TraceDir | Out-Null
$TraceDir = Get-RealPath $TraceDir

# A trace name no earlier capture has: <tag>-<yyyyMMdd-HHmmss>, with -2, -3 ... if that exists too. Captures
# are never overwritten (2026-11-25: a reused tag restarted the numbering at 1 and replaced an earlier session's
# trace). Returns the base name; <base>.etl and <base>.times.txt go into $TraceDir.
function Get-UniqueTraceName([string]$Tag) {
    $base = "$Tag-$(Get-Date -Format 'yyyyMMdd-HHmmss')"
    $name = $base
    $n = 2
    while ((Test-Path (Join-Path $TraceDir "$name.etl")) -or (Test-Path (Join-Path $TraceDir "$name.times.txt"))) {
        $name = "$base-$n"
        $n++
    }
    $name
}

# Free space where the traces go (GB).
function Get-TraceFreeGB { (Get-PSDrive $TraceDir.Substring(0, 1)).Free / 1GB }

# The ADK's WPR (Windows Performance Toolkit, installed 2026-10-18) if present, else Windows' own.
$adk = 'C:\Program Files (x86)\Windows Kits\10\Windows Performance Toolkit\wpr.exe'
$wpr = if (Test-Path $adk) { $adk } else { 'wpr' }
