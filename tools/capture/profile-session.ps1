# One profiling session of K2XPC: CPU, GPU and the PCIe bus over the same frames (kb work item gpu-half-busy-uneven-frames).
# Written 2026-12-22 after MediEvil's run-game.ps1. Starts the game itself, so it needs the user's go; the user runs it
# (administrator: Nsight's GPU counters, CPU samples and context switches need it; the script asks for it).
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File "$env:USERPROFILE\Killzone II PC\kb\tools\capture\profile-session.ps1" -Tag gpu-half-busy
#     -Dev                the development build (build\svc\kz2.exe on the update's EBOOT); default: the player build,
#                         build\package\K2XPC\K2XPC.exe (its launcher: PLAY as usual)
#     -NoNsys             no Nsight Systems: K2XPC's own frame times, transfer table and timeline only (no administrator)
#     -NoSampling         no CPU sampling in Nsight (context switches only)
#     -TimelineFrames N   KZ_TIMELINE records the N frames after the first F7 (default 0: off). Printing it costs: 300
#                         frames made about a million events, and printing them (68 MB into the log) slowed the next
#                         12 s of play to about 19 ms a frame (2026-12-22 21:43). The recorded frames are clean, the
#                         ones after are not. Use it in a run of its own, with -NoNsys (kb/tools/k2xtimeline.py)
#     -Set "K=V,K=V"       K2XPC switches for this run, e.g. -Set "KZ_RING_VRAM=1" (only KZ_ names; one change per launch).
#                         Passed on to the administrator window, which does not inherit the caller's environment; noted
#                         in <tag>-<date-time>.times.txt
#     -Stacks P            what the main thread and the SPU program P (wws04: ray casts) execute, sampled from 60 to 90 s after
#                         the start (upstream's KZ_MAIN_STACKS, KZ_SPU_STACKS; tools\bench\mainstacks.py, spustacks.py in the
#                         code): be at the spot by then. It pauses those threads some 10,000 times a second: not for frame times
#     -DryRun             print what would be started (program, environment, Nsight commands) and start nothing
#     -Exe P -ExeArgs A   start another program in the game's place: to test this script without the game
#
# The game is started directly and watched until it closes. Always on for it: KZ_FRAMES (every flip's time, ns of QPC),
# KZ_TRANSFERS (one row per frame of every transfer and wait, written when the game ends; kb/tools/k2xframes.py; kb card
# frame-transfers) and KZ_LOG_TIME=1 (a clock in the log, for kb/tools/k2xlog.py). In the game, F7 (K2XPC uses F9 and
# F11; capture-session.ps1 F6 and F8) starts the KZ_TIMELINE recording of the next N frames (once per run, only with
# -TimelineFrames) and a
# system-wide Nsight Systems capture (no launch needed): GPU metrics at 20 kHz (graphics and SM activity, PCIe
# throughput [to confirm in the first capture]), CPU context switches and CPU samples of every process; F7 again stops
# and saves it. Each F7 pair is a session of its own. Nsight's messages are printed here.
# 2026-12-22, first try by the user: the earlier version started the game through 'nsys launch' and watched that process;
# it ended at once without a word (nsys hides the launched program's output and its own), so the script quit before the
# game. Now nothing depends on 'nsys launch'. A Vulkan API trace would need it again: not offered here.
# 2026-12-22 21:43, the first real run: 'nsys stop' saved for about 100 s beside the running game (it returned only when
# the game had closed), so the frames after a capture are not clean either: quit the game after the second F7 when
# the frames after it matter. The timeline was on by default then (300 frames) and started 2.5 s before Nsight, whose
# capture then held mostly the 12 s the timeline's printing slowed down: the timeline is now off unless asked for.
# Files: <captures>\nsys\<tag>-<date-time>-N.nsys-rep (+ <tag>-<date-time>.times.txt), <captures>\frames\<tag>-<date-time>.ft,
# <captures>\transfers\<tag>-<date-time>.csv; the timeline goes to the game's log (player build:
# build\package\K2XPC\userdata\k2xpc.log; -Dev: <captures>\logs\<tag>-<date-time>.log).
# <captures> = K2X_CAPTURES, else <workspace>\captures. Nothing is overwritten: every name carries the date and time.
param([string]$Tag = 'session', [switch]$Dev, [switch]$NoNsys, [switch]$NoSampling, [int]$TimelineFrames = 0,
      [string]$Set = '', [string]$Stacks = '', [switch]$DryRun, [string]$Exe = '', [string[]]$ExeArgs = @())
$custom = $Exe   # names are not case-sensitive: $exe below is the same variable as the parameter
$ErrorActionPreference = 'Stop'
$work = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
$code = Join-Path $work 'K2XPC-BTD-Collaboration'
$root = if ($env:K2X_CAPTURES) { $env:K2X_CAPTURES } else { Join-Path $work 'captures' }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$name = "$Tag-$stamp"
foreach ($d in 'nsys', 'frames', 'timeline', 'logs', 'transfers', 'waits') { New-Item -ItemType Directory -Force (Join-Path $root $d) | Out-Null }
if (-not $NoNsys -and -not $DryRun) {
    $principal = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
    if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        $argList = "-NoExit -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Tag `"$Tag`" -TimelineFrames $TimelineFrames" + $(if ($Set) { " -Set `"$Set`"" } else { '' }) + $(if ($Stacks) { " -Stacks $Stacks" } else { '' }) +
                   $(if ($Dev) { ' -Dev' } else { '' }) + $(if ($NoSampling) { ' -NoSampling' } else { '' })
        Start-Process powershell -Verb RunAs -ArgumentList $argList
        return
    }
}
if (-not $DryRun -and (Get-Process K2XPC, kz2 -ErrorAction SilentlyContinue)) { throw 'K2XPC is already running: close it first.' }

# The game's environment. KZ_TIMELINE takes a path only when it holds a '/' (runtime/src/gcm.cpp): forward slashes.
$trigger = (Join-Path $root "timeline\$name.go") -replace '\\', '/'
$env:KZ_FRAMES = Join-Path $root "frames\$name.ft"; $env:KZ_TRANSFERS = Join-Path $root "transfers\$name.csv"
$env:KZ_LOG_TIME = '1'; $env:KZ_LOG_MEMORY = '1'   # nothing is written while the game runs (card log-memory)
$env:KZ_WAITS = Join-Path $root "waits\$name.waits"   # every wait and transfer (card wait-audit; kb/tools/k2xwaits.py)
$env:KZ_WAITS_JOBS = '1'; $env:KZ_WAITS_HASH = '1'   # single SPU jobs in 256 of 1024 frames, vertex hashes in 128 others (kb/tools/k2xjobs.py)
# Names without spaces, in the game's own folder (sscanf in sampler.cpp reads up to a space); copied to <captures>\stacks at the end.
if ($Stacks) { $env:KZ_WAITS_JOBS = '0'; $env:KZ_WAITS_HASH = '0'; $env:KZ_MAIN_STACKS = '60,30,userdata/main-stacks.txt'; $env:KZ_SPU_STACKS = "60,30,$Stacks,userdata/spu-stacks.txt" }
$sets = @(); foreach ($kv in ($Set -split ',' | Where-Object { $_.Trim() })) {
    if ($kv.Trim() -notmatch '^(KZ_[A-Z0-9_]+)=(.*)$') { throw "-Set takes KZ_NAME=value items, not '$kv'" }
    Set-Item -Path "Env:$($Matches[1])" -Value $Matches[2]; $sets += "$($Matches[1])=$($Matches[2])" }
if ($TimelineFrames -gt 0) { $env:KZ_TIMELINE = $trigger; $env:KZ_TIMELINE_FRAMES = "$TimelineFrames" }
else { Remove-Item Env:KZ_TIMELINE, Env:KZ_TIMELINE_FRAMES -ErrorAction SilentlyContinue }
if ($Dev) {
    $exe = Join-Path $code 'build\svc\kz2.exe'
    $devLog = Join-Path $root "logs\$name.log"
    # A .cmd keeps kz2's console output in a file and starts it in the code folder (gamedata\shaders, userdata).
    $runCmd = Join-Path $root "logs\$name.cmd"
    $start = @{ FilePath = 'cmd.exe'; ArgumentList = @('/c', "`"$runCmd`""); WorkingDirectory = $code }
} else {
    $exe = Join-Path $code 'build\package\K2XPC\K2XPC.exe'
    $start = @{ FilePath = $exe; WorkingDirectory = (Split-Path $exe) }
}
if (-not (Test-Path $exe)) { throw "No $exe (kb/tools/build.sh, or build.sh package)." }
if ($custom) { $exe = $custom; $start = @{ FilePath = $custom; WorkingDirectory = $work }; if ($ExeArgs) { $start.ArgumentList = $ExeArgs } }

$nsysExe = 'C:\Program Files\NVIDIA Corporation\Nsight Systems 2026.5.1\target-windows-x64\nsys.exe'
# Never the WDDM trace: with it 'nsys stop' never finished saving (MediEvil, 2026.5.1, elevated, 2026-10-27).
function Get-StartArgs([int]$N) {
    @('start', "--session-new=k2xpc-$stamp-$N", '--gpu-metrics-devices=all', '--gpu-metrics-set=ad10x',
      '--gpu-metrics-frequency=20000', '--gpuctxsw=true', '--cpuctxsw=system-wide',
      $(if ($NoSampling) { '--sample=none' } else { '--sample=system-wide' }), '--force-overwrite=false',
      '--output', (Join-Path $root "nsys\$name-$N"))
}
if ($DryRun) {
    Write-Host "Dry run, nothing started. $(if ($Dev) { 'Development' } else { 'Player' }) build: $exe (exists)"
    Write-Host "Environment: KZ_FRAMES=$env:KZ_FRAMES  KZ_TRANSFERS=$env:KZ_TRANSFERS  KZ_LOG_TIME=1  KZ_LOG_MEMORY=1  KZ_WAITS=$env:KZ_WAITS  KZ_TIMELINE=$env:KZ_TIMELINE  KZ_TIMELINE_FRAMES=$TimelineFrames  KZ_MAIN_STACKS=$env:KZ_MAIN_STACKS KZ_SPU_STACKS=$env:KZ_SPU_STACKS  set: $(if ($sets) { $sets -join ' ' } else { 'nothing' })"
    if ($Dev) { Write-Host "Would start: cmd.exe /c `"$runCmd`" (in $code), which runs: `"$exe`" ..\BCES00081\USRDIR\EBOOT.elf userdata 2> `"$devLog`"" }
    else { Write-Host "Would start: `"$exe`" (in $(Split-Path $exe))" }
    if (-not $NoNsys) {
        Write-Host "F7 would run: `"$nsysExe`" $((Get-StartArgs 1) -join ' ')"
        Write-Host "F7 again: `"$nsysExe`" stop --session=k2xpc-$stamp-1"
    }
    return
}
if ($Dev) { @('@echo off', "cd /d `"$code`"", "`"$exe`" ..\BCES00081\USRDIR\EBOOT.elf userdata 2> `"$devLog`"") | Set-Content -Encoding ascii $runCmd }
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
# Windows PowerShell 5.1 turns a native program's stderr (nsys warnings) into error records: 'Stop' would end the script.
$ErrorActionPreference = 'Continue'
function Invoke-Nsys([string[]]$NsysArgs) { & $nsysExe @NsysArgs 2>&1 | ForEach-Object { Write-Host "  nsys: $_" }; return $LASTEXITCODE }

$n = 0; $recording = $false
try {
    $begun = Get-Date; $game = Start-Process @start -PassThru; $null = $game.Handle   # the handle, read now, keeps the exit code
    Note "switches: $(if ($sets) { $sets -join ' ' } else { 'none' }); started"
    Write-Host "Started $name (pid $($game.Id)). Press PLAY; in the level, at the spot: F7 starts (the capture; the timeline too with -TimelineFrames), F7 again stops."
    Write-Host "Quit the game normally to end; the transfer table is written then."
    $msg = New-Object K2xProfileKey+MSG
    while (-not $game.HasExited) {
        if (-not [K2xProfileKey]::PeekMessage([ref]$msg, [IntPtr]::Zero, 0x0312, 0x0312, 1)) { Start-Sleep -Milliseconds 50; continue }
        if (-not $recording) {
            if ($TimelineFrames -gt 0 -and -not (Test-Path $trigger)) { New-Item -ItemType File $trigger | Out-Null; Note "timeline: the next $TimelineFrames frames, from" }
            if ($NoNsys) { Play-Cue 'Speech On' }
            else {
                $n++; $rc = Invoke-Nsys (Get-StartArgs $n)
                if ($rc -eq 0) { $recording = $true; Note "capture $n start"; Play-Cue 'Speech On' }
                else { Note "capture ${n}: nsys start failed ($rc)"; Play-Cue 'Windows Critical Stop' }
            }
        } else {
            Note "capture $n stop, saving"; $rc = Invoke-Nsys @('stop', "--session=k2xpc-$stamp-$n"); $recording = $false
            Note "capture ${n}: saved (nsys stop $rc)"; Play-Cue 'Speech Off'
        }
        while ([K2xProfileKey]::PeekMessage([ref]$msg, [IntPtr]::Zero, 0x0312, 0x0312, 1)) { }   # presses while busy
    }
    Note "the game ended (exit code $($game.ExitCode))"
    # The player build keeps five logs, one per start: keep this run's own (2026-12-22: a timeline was lost that way).
    if (-not $Dev -and -not $custom) {
        $gameLog = Join-Path $code 'build\package\K2XPC\userdata\k2xpc.log'
        # Right after the end Windows may still hold the file: try again for a few seconds, and say what went wrong.
        $why = 'older than this run'
        for ($try = 0; $try -lt 25; $try++) {
            try {
                if ((Get-Item -LiteralPath $gameLog -ErrorAction Stop).LastWriteTime -lt $begun) { throw 'older than this run' }
                Copy-Item -LiteralPath $gameLog -Destination (Join-Path $root "logs\$name.log") -ErrorAction Stop; $why = ''; break
            } catch { $why = "$_"; Start-Sleep -Milliseconds 200 }
        }
        Note $(if ($why) { "game log NOT copied: $why" } else { 'game log copied' })
    }
    if ($Stacks) { New-Item -ItemType Directory -Force (Join-Path $root 'stacks') | Out-Null; foreach ($x in 'main', 'spu') {
        $from = Join-Path $code "$(if ($Dev) { 'userdata' } else { 'build\package\K2XPC\userdata' })\$x-stacks.txt"
        if ((Test-Path -LiteralPath $from) -and (Get-Item -LiteralPath $from).LastWriteTime -ge $begun) { Move-Item -LiteralPath $from -Destination (Join-Path $root "stacks\$name-$x.txt") -Force; Note "$x stacks kept" } else { Note "$x stacks: none (closed before 95 s?)" } } }
    if ($recording) { Invoke-Nsys @('stop', "--session=k2xpc-$stamp-$n") | Out-Null }
} finally {
    [K2xProfileKey]::UnregisterHotKey([IntPtr]::Zero, 1) | Out-Null
}
Write-Host "Done. Files of this session in $root"
Get-ChildItem $root -Recurse -File | Where-Object Name -like "$name*" | ForEach-Object { Write-Host ("  {0}  ({1:N0} KB)" -f $_.FullName, ($_.Length / 1KB)) }
