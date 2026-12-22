# Records K2XPC's presents with PresentMon 2.5.1 (C:\mgspf_tools\pw\presentmon, used read-only) to
# <captures>\pm\pm-<tag>.csv (<captures> = K2X_CAPTURES, default <workspace>\captures (wpr-common.ps1)). Never starts or stops the game.
# From MediEvil's research/tools (copied 2026-12-22).
# Tracing needs administrator rights: PresentMon relaunches itself elevated in its own console window,
# which takes focus; the delay leaves time to click back into the game before recording starts.
#   powershell -ExecutionPolicy Bypass -File presentmon-capture.ps1 -Tag reflex [-Seconds 30] [-Delay 10] [-Qpc]
# -Qpc: CPU start times as QueryPerformanceCounter ticks, to join each present to the flip trace by time
# (MediEvil's camera_cadence.py did; K2XPC has no such reader yet).
param([string]$Tag = 'run', [int]$Seconds = 30, [int]$Delay = 10, [switch]$Qpc)
$ErrorActionPreference = 'Stop'
$exe = 'C:\mgspf_tools\pw\presentmon\PresentMon-2.5.1-x64.exe'
$root = if ($env:K2X_CAPTURES) { $env:K2X_CAPTURES } else { [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\captures')) }
New-Item -ItemType Directory -Force (Join-Path $root 'pm') | Out-Null
$csv = Join-Path $root "pm\pm-$Tag.csv"
# The package runs as K2XPC.exe, the development build as kz2.exe.
$game = Get-Process K2XPC, kz2 -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $game) { Write-Host 'The game is not running; nothing recorded.'; exit 1 }
$arguments = @('--process_name', "$($game.ProcessName).exe", '--output_file', "`"$csv`"", '--v1_metrics',
               '--stop_existing_session', '--restart_as_admin', '--delay', $Delay, '--timed', $Seconds,
               '--terminate_after_timed')
if ($Qpc) { $arguments += '--qpc_time' }
Start-Process -FilePath $exe -ArgumentList $arguments | Out-Null
Write-Host "PresentMon started for $($game.ProcessName).exe: recording $Seconds s after a $Delay s delay; CSV: $csv"
