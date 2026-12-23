# One profiling session of K2XPC: CPU, GPU and the PCIe bus over the same frames (kb work item gpu-half-busy-uneven-frames).
# Written 2026-12-22 after MediEvil's run-game.ps1 (its Nsight Systems flow, which worked on this PC with 2026.5.1);
# not run yet. Starts the game itself, so it needs the user's go; the user runs it (administrator: GPU counters).
#
#   powershell -ExecutionPolicy Bypass -File "<workspace>\kb\tools\capture\profile-session.ps1" -Tag <spot> [options]
#     -Dev                the development build (build\svc\kz2.exe on the update's EBOOT); default: the player build,
#                         build\package\K2XPC\K2XPC.exe (its launcher: PLAY as usual)
#     -NoNsys             no Nsight Systems: K2XPC's own frame times and timeline only (no administrator rights needed)
#     -VulkanTrace        Nsight also records every Vulkan call (copies, submits, waits): heavy, MediEvil's frame rate halved
#     -NoSampling         no CPU sampling in Nsight (context switches only)
#     -TimelineFrames N   frames KZ_TIMELINE records after F7 (default 300, about 2.5 s at 115 fps)
#     -DryRun             print what would be started (program, environment, Nsight commands) and start nothing
#
# Always on for the run: KZ_FRAMES (every flip's time, ns of QPC), KZ_TRANSFERS (one row per frame of every transfer and
# wait, written when the game ends; read with kb/tools/k2xframes.py; kb card frame-transfers) and KZ_LOG_TIME=1
# (milliseconds before each log line, so kb/tools/k2xlog.py's 600-frame periods get a clock). In the game, F7 (K2XPC uses F9 and F11; capture-session.ps1
# F6 and F8) starts the KZ_TIMELINE recording of the next N frames (once per run: the runtime records one stretch) and
# an Nsight capture with GPU metrics at 20 kHz (graphics and SM activity, PCIe throughput [to confirm in the first
# capture]), CPU context switches and CPU samples of the game's process tree; F7 again stops and saves the capture.
# Files: <captures>\nsys\<tag>-<date-time>-N.nsys-rep (+ .times.txt), <captures>\frames\<tag>-<date-time>.ft,
# <captures>\transfers\<tag>-<date-time>.csv; the
# timeline goes to the game's log (player build: build\package\K2XPC\userdata\k2xpc.log; -Dev: <captures>\logs\...).
# <captures> = K2X_CAPTURES, else <workspace>\captures. Nothing is overwritten: every name carries the date and time.
param([string]$Tag = 'session', [switch]$Dev, [switch]$NoNsys, [switch]$VulkanTrace, [switch]$NoSampling,
      [int]$TimelineFrames = 300, [switch]$DryRun)
$ErrorActionPreference = 'Stop'
$work = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
$code = Join-Path $work 'K2XPC-BTD-Collaboration'
$root = if ($env:K2X_CAPTURES) { $env:K2X_CAPTURES } else { Join-Path $work 'captures' }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$name = "$Tag-$stamp"
foreach ($d in 'nsys', 'frames', 'timeline', 'logs', 'transfers') { New-Item -ItemType Directory -Force (Join-Path $root $d) | Out-Null }
if (-not $NoNsys -and -not $DryRun) {
    $principal = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
    if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        $argList = "-NoExit -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Tag `"$Tag`" -TimelineFrames $TimelineFrames" +
                   $(if ($Dev) { ' -Dev' } else { '' }) + $(if ($VulkanTrace) { ' -VulkanTrace' } else { '' }) +
                   $(if ($NoSampling) { ' -NoSampling' } else { '' })
        Start-Process powershell -Verb RunAs -ArgumentList $argList
        return
    }
}
if (-not $DryRun -and (Get-Process K2XPC, kz2 -ErrorAction SilentlyContinue)) { throw 'K2XPC is already running: close it first.' }

# The game's environment. KZ_TIMELINE takes a path only when it holds a '/' (runtime/src/gcm.cpp): forward slashes.
$trigger = (Join-Path $root "timeline\$name.go") -replace '\\', '/'
$frames = Join-Path $root "frames\$name.ft"
$env:KZ_FRAMES = $frames; $env:KZ_TRANSFERS = Join-Path $root "transfers\$name.csv"; $env:KZ_LOG_TIME = '1'; $env:KZ_TIMELINE = $trigger; $env:KZ_TIMELINE_FRAMES = "$TimelineFrames"
if ($Dev) {
    $exe = Join-Path $code 'build\svc\kz2.exe'
    $devLog = Join-Path $root "logs\$name.log"
    # A .cmd keeps kz2's console output in a file and starts it in the code folder (gamedata\shaders, userdata).
    $runCmd = Join-Path $root "logs\$name.cmd"
    @('@echo off', "cd /d `"$code`"", "`"$exe`" ..\BCES00081\USRDIR\EBOOT.elf userdata 2> `"$devLog`"") |
        Set-Content -Encoding ascii $runCmd
    $target = @('cmd.exe', '/c', $runCmd)
} else {
    $exe = Join-Path $code 'build\package\K2XPC\K2XPC.exe'
    $target = @($exe)
}
if (-not (Test-Path $exe)) { throw "No $exe (kb/tools/build.sh, or build.sh package)." }

$nsysExe = 'C:\Program Files\NVIDIA Corporation\Nsight Systems 2026.5.1\target-windows-x64\nsys.exe'
$session = "k2xpc-$stamp"
# Never the WDDM trace: with it 'nsys stop' never finished saving (MediEvil, 2026.5.1, elevated, 2026-10-27).
$traceArgs = if ($VulkanTrace) { @('--trace=vulkan', '--vulkan-gpu-workload=individual') } else { @('--trace=none') }
$startArgs = @('start', "--session=$session", '--gpu-metrics-devices=all', '--gpu-metrics-set=ad10x',
               '--gpu-metrics-frequency=20000', '--gpuctxsw=true', '--cpuctxsw=process-tree',
               $(if ($NoSampling) { '--sample=none' } else { '--sample=process-tree' }),
               '--force-overwrite=false')
$quote = { param($a) if ($a -match '\s') { '"' + $a + '"' } else { $a } }
if ($DryRun) {
    Write-Host "Dry run, nothing started. $(if ($Dev) { 'Development' } else { 'Player' }) build: $exe (exists)"
    Write-Host "Environment: KZ_FRAMES=$env:KZ_FRAMES  KZ_TRANSFERS=$env:KZ_TRANSFERS  KZ_LOG_TIME=1  KZ_TIMELINE=$env:KZ_TIMELINE  KZ_TIMELINE_FRAMES=$TimelineFrames"
    if ($Dev) { Write-Host "Run file ${runCmd}:"; Get-Content $runCmd | ForEach-Object { Write-Host "    $_" } }
    if ($NoNsys) { Write-Host "Would start: $(($target | ForEach-Object { & $quote $_ }) -join ' ')" }
    else {
        Write-Host "Would start: `"$nsysExe`" $(((@('launch', "--session-new=$session") + $traceArgs + $target) | ForEach-Object { & $quote $_ }) -join ' ')"
        Write-Host "F7 would run: `"$nsysExe`" $($startArgs -join ' ') --output $(& $quote (Join-Path $root "nsys\$name-1"))"
        Write-Host "F7 again: `"$nsysExe`" stop --session=$session"
    }
    return
}
"${name}: $(if ($Dev) { 'development' } else { 'player' }) build, $exe; code $(git -C $code rev-parse --short HEAD)" |
    Out-File -Encoding utf8 (Join-Path $root "nsys\$name.times.txt")
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class K2xProfileKey {
    [StructLayout(LayoutKind.Sequential)]
    public struct MSG { public IntPtr hwnd; public uint message; public UIntPtr wParam; public IntPtr lParam;
                        public uint time; public int x; public int y; }
    [DllImport("user32.dll")] public static extern bool RegisterHotKey(IntPtr hwnd, int id, uint mods, uint vk);
    [DllImport("user32.dll")] public static extern bool UnregisterHotKey(IntPtr hwnd, int id);
    [DllImport("user32.dll")] public static extern bool PeekMessage(out MSG msg, IntPtr hwnd, uint min, uint max, uint remove);
}
'@
if (-not [K2xProfileKey]::RegisterHotKey([IntPtr]::Zero, 1, 0x4000, 0x76)) { throw 'F7 is taken by another program.' }   # MOD_NOREPEAT, VK_F7
function Play-Cue([string]$Cue) { try { (New-Object System.Media.SoundPlayer "C:\Windows\Media\$Cue.wav").Play() } catch { } }
function Note([string]$Text) { "$Text $(Get-Date -Format 'HH:mm:ss.fff')" | Out-File -Append -Encoding utf8 (Join-Path $root "nsys\$name.times.txt"); Write-Host "$Text $(Get-Date -Format 'HH:mm:ss.fff')" }

try {
    if ($NoNsys) { $game = Start-Process -FilePath $target[0] -ArgumentList ($target[1..9] | Where-Object { $_ } | ForEach-Object { & $quote $_ }) -PassThru }
    else { $game = Start-Process -FilePath $nsysExe -ArgumentList ((@('launch', "--session-new=$session") + $traceArgs + $target) | ForEach-Object { & $quote $_ }) -NoNewWindow -PassThru }
    Write-Host "Started $name. In the level, at the spot: F7 starts (timeline + capture), F7 again stops. Close the game to end."
    $n = 0; $recording = $false; $msg = New-Object K2xProfileKey+MSG
    while (-not $game.HasExited) {
        if (-not [K2xProfileKey]::PeekMessage([ref]$msg, [IntPtr]::Zero, 0x0312, 0x0312, 1)) { Start-Sleep -Milliseconds 50; continue }
        if (-not $recording) {
            if (-not (Test-Path $trigger)) { New-Item -ItemType File $trigger | Out-Null; Note "timeline: the next $TimelineFrames frames, from" }
            if ($NoNsys) { Play-Cue 'Speech On' }
            else {
                $n++; & $nsysExe @startArgs --output (Join-Path $root "nsys\$name-$n")
                if ($LASTEXITCODE -eq 0) { $recording = $true; Note "capture $n start"; Play-Cue 'Speech On' }
                else { Note "capture ${n}: nsys start failed ($LASTEXITCODE)"; Play-Cue 'Windows Critical Stop' }
            }
        } else {
            Note "capture $n stop"; & $nsysExe stop "--session=$session"; $recording = $false; Play-Cue 'Speech Off'
        }
        while ([K2xProfileKey]::PeekMessage([ref]$msg, [IntPtr]::Zero, 0x0312, 0x0312, 1)) { }   # presses while busy
    }
    if ($recording) { & $nsysExe stop "--session=$session" }
} finally {
    [K2xProfileKey]::UnregisterHotKey([IntPtr]::Zero, 1) | Out-Null
}
Write-Host "Done: $root (frames\$name.ft, transfers\$name.csv, nsys\$name-*.nsys-rep); the timeline is at the end of the game's log."
