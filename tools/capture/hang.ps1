# A hung game: every thread's stack and a small dump, without disturbing it (cdb, non-invasive: it stops the threads for a
# moment, then lets go). Leave the game open, run this, then close the game. Asks for administrator rights, because a game
# started from an administrator's window cannot be read without them (2026-12-23: Win32 error 5).
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File "$env:USERPROFILE\Killzone II PC\kb\tools\capture\hang.ps1"
#
# Files: <captures>\hangs\hang-<date-time>.txt (stacks), .dmp (threads and handles, no game memory). Skill hang-crash-capture.
param([switch]$Elevated)
if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    if ($Elevated) { throw 'no administrator rights' }
    Start-Process powershell -Verb RunAs -ArgumentList "-NoExit -NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Elevated"; return
}
$work = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
$root = Join-Path $(if ($env:K2X_CAPTURES) { $env:K2X_CAPTURES } else { Join-Path $work 'captures' }) 'hangs'
New-Item -ItemType Directory -Force $root | Out-Null
$game = Get-Process K2XPC, kz2 -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $game) { Write-Host 'K2XPC is not running: nothing to capture.'; return }
$out = Join-Path $root "hang-$(Get-Date -Format 'yyyyMMdd-HHmmss')"
$cdb = 'C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\cdb.exe'
$build = Join-Path $work $(if ($game.Name -eq 'kz2') { 'K2XPC-BTD-Collaboration\build\svc' } else { 'K2XPC-BTD-Collaboration\build\pkg' })
$cmds = "$out.cmds.txt"
".sympath $build", '.reload', ".dump /o /mht `"$out.dmp`"", '!runaway 1', '~*k 40', 'qd' | Out-File -Encoding ascii $cmds
Write-Host "Reading $($game.Name) (pid $($game.Id)); a few seconds ..."
& $cdb -pv -p $game.Id -lines -cf $cmds | Out-File -Encoding utf8 "$out.txt"
Remove-Item $cmds
$n = @(Select-String -LiteralPath "$out.txt" -Pattern '\bId: ').Count
if ($n) { Write-Host "Done: $n threads in $out.txt`nThe game can be closed now." } else { Write-Host "It did not work; the last lines:"; Get-Content "$out.txt" -Tail 8 }
