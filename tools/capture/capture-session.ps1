# One capture session for K2XPC frame pacing (MediEvil's, P20, 2026-11-28; copied 2026-12-22): PresentMon and WPR started from hotkeys while the
# game keeps focus. Start it before the game (or any time); it asks for administrator rights once, at start (both
# tools need them), so no prompt pops up over the game later.
#   powershell -ExecutionPolicy Bypass -File "<workspace>\kb\tools\capture\capture-session.ps1"
#   ... -Process kz2.exe     the development build (default K2XPC.exe, the package's)
#   ... -Tag sv-fight        the name's start (default 'session'); the date and time follow it
#   ... -PmSeconds 120       PresentMon recording length (default 60; 0 = until F6 again)
#   ... -Gpu                 WPR's JitterGpu profile (GPU queue packets); default Jitter
#   ... -Pmc                 WPR's JitterPmc profile: JitterGpu plus CPU counters (cycles, instructions, cache misses)
#                            at every context switch (per-thread effective clock and IPC per frame)
#   ... -NoWpr               PresentMon only (no WPR ring running at all)
#   ... -PmKey F6 -WprKey F8 the keys (not F9 or F11: K2XPC uses them)
# Keys, in the game:
#   F6  PresentMon: starts a recording (one high beep), F6 again stops it early; two beeps = saved,
#       a low beep = failed. CSV: <captures>\pm\<tag>-<date-time>.csv, with QPC times (--qpc_time) so rows can be lined
#       up with a frame trace that has QPC times (MediEvil's flip trace had; K2XPC's KZ_FRAMES: not checked); <name>.times.txt holds the start / stop times and the QPC frequency.
#   F8  WPR: saves the ring buffer (the seconds before the press) as <captures>\wpr\<tag>-<date-time>.etl
#       (wpr-hotkey.ps1's ring mode); one beep saving, two beeps saved, a low beep failed. Restarting the ring
#       stalls the game briefly, so during a PresentMon recording it waits for the recording's end.
# The frame-jitter-capture skill's rules hold: ~60 s with no WPR first (run with -NoWpr, or start this script only
# after that stretch), wait ~1 min after alt-tab, never overwrite a capture (every name is new). Ctrl+C ends it.
param([string]$Tag = 'session', [string]$PmKey = 'F6', [int]$PmSeconds = 60, [string]$WprKey = 'F8',
      [switch]$Gpu, [switch]$Pmc, [switch]$NoWpr, [string]$Process = 'K2XPC.exe', [int]$MinFreeGB = 10)
$principal = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    $argList = "-NoExit -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Tag `"$Tag`" -PmKey $PmKey " +
               "-PmSeconds $PmSeconds -WprKey $WprKey -Process `"$Process`" -MinFreeGB $MinFreeGB" +
               $(if ($Gpu) { ' -Gpu' } else { '' }) + $(if ($Pmc) { ' -Pmc' } else { '' }) +
               $(if ($NoWpr) { ' -NoWpr' } else { '' })
    Start-Process powershell -Verb RunAs -ArgumentList $argList
    return
}
# 'Continue', not 'Stop': in Windows PowerShell 5.1 a native program's stderr (wpr -cancel with no session running)
# is an error record even when redirected, and 'Stop' made it fatal at start-up (2026-11-28). WPR calls are judged by
# $LASTEXITCODE; the PowerShell calls that must not fail carry -ErrorAction Stop.
$ErrorActionPreference = 'Continue'
. (Join-Path $PSScriptRoot 'wpr-common.ps1')   # $TraceDir (real path), Get-UniqueTraceName, Get-TraceFreeGB, $wpr
$PresentMon = 'C:\mgspf_tools\pw\presentmon\PresentMon-2.5.1-x64.exe'   # used read-only
$PmDir = Join-Path $CaptureRoot 'pm'
New-Item -ItemType Directory -Force $PmDir -ErrorAction Stop | Out-Null
$PmDir = Get-RealPath $PmDir
$PmSession = 'K2XPCPM'
$wprProfile = (Join-Path $PSScriptRoot 'wpr-jitter.wprp') +
              $(if ($Pmc) { '!JitterPmc' } elseif ($Gpu) { '!JitterGpu' } else { '!Jitter' })

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class K2xCaptureKeys {
    [StructLayout(LayoutKind.Sequential)]
    public struct MSG { public IntPtr hwnd; public uint message; public UIntPtr wParam; public IntPtr lParam;
                        public uint time; public int x; public int y; }
    [DllImport("user32.dll")] public static extern bool RegisterHotKey(IntPtr hwnd, int id, uint mods, uint vk);
    [DllImport("user32.dll")] public static extern bool UnregisterHotKey(IntPtr hwnd, int id);
    [DllImport("user32.dll")] public static extern bool PeekMessage(out MSG msg, IntPtr hwnd, uint min, uint max,
                                                                    uint remove);
}
'@
Add-Type -AssemblyName System.Windows.Forms
$WM_HOTKEY = 0x0312
$MOD_NOREPEAT = 0x4000
$PM_ID = 2
$WPR_ID = 1

function Write-Note([string]$text) { Write-Host ("{0:HH:mm:ss} {1}" -f (Get-Date), $text) }
function Beep-Start { [console]::Beep(880, 200) }
function Beep-Saved { [console]::Beep(660, 150); [console]::Beep(660, 150) }
function Beep-Failed { [console]::Beep(300, 600) }

# A PresentMon name no earlier recording has: <tag>-<yyyyMMdd-HHmmss>[-n].
function Get-UniquePmName([string]$tag) {
    $base = "$tag-$(Get-Date -Format 'yyyyMMdd-HHmmss')"
    $name = $base; $n = 2
    while ((Test-Path (Join-Path $PmDir "$name.csv")) -or (Test-Path (Join-Path $PmDir "$name.times.txt"))) {
        $name = "$base-$n"; $n++
    }
    $name
}

$pm = $null        # the running PresentMon process
$ringPending = $false   # WPR saved during a PresentMon recording: its ring restarts after the recording
$pmName = $null
function Start-Pm {
    $script:pmName = Get-UniquePmName $Tag
    $csv = Join-Path $PmDir "$($script:pmName).csv"
    $times = Join-Path $PmDir "$($script:pmName).times.txt"
    ("start {0:HH:mm:ss.fff}; QPC frequency {1}; QPC at start {2}; process {3}; length {4}" -f (Get-Date),
        [System.Diagnostics.Stopwatch]::Frequency, [System.Diagnostics.Stopwatch]::GetTimestamp(), $Process,
        $(if ($PmSeconds -gt 0) { "$PmSeconds s" } else { 'until F6' })) | Out-File -Encoding utf8 $times
    $pmArgs = @('--process_name', $Process, '--output_file', "`"$csv`"", '--v1_metrics', '--qpc_time',
              '--no_console_stats', '--session_name', $PmSession, '--stop_existing_session')
    if ($PmSeconds -gt 0) { $pmArgs += @('--timed', $PmSeconds, '--terminate_after_timed') }
    $script:pm = Start-Process -FilePath $PresentMon -ArgumentList $pmArgs -WindowStyle Hidden -PassThru -ErrorAction Stop
    Write-Note "PresentMon recording ($(if ($PmSeconds -gt 0) { "$PmSeconds s" } else { 'until F6' })): $csv"
    Beep-Start
}
function Stop-Pm {
    # Ends the other instance's trace session; it then writes its last rows and exits on its own.
    Start-Process -FilePath $PresentMon -ArgumentList @('--terminate_existing_session', '--session_name', $PmSession) `
        -WindowStyle Hidden -Wait | Out-Null
}
function Finish-Pm {
    $csv = Join-Path $PmDir "$pmName.csv"
    $times = Join-Path $PmDir "$pmName.times.txt"
    ("stop {0:HH:mm:ss.fff}; PresentMon exit {1}" -f (Get-Date), $pm.ExitCode) | Out-File -Encoding utf8 -Append $times
    $rows = if (Test-Path $csv) { [Math]::Max(0, (Get-Content $csv | Measure-Object -Line).Lines - 1) } else { 0 }
    if ($rows -gt 0) {
        Write-Note "PresentMon saved $rows presents: $csv"
        Beep-Saved
    } else {
        Write-Note "PresentMon recorded nothing (is $Process running?); exit $($pm.ExitCode)"
        Beep-Failed
    }
    $script:pm = $null
    if ($script:ringPending) {
        $script:ringPending = $false
        Start-Ring
        Write-Note 'WPR ring restarted (it waited for the PresentMon recording)'
    }
    Write-Note "Ready: $PmKey for PresentMon$(if (-not $NoWpr) { ", $WprKey to save WPR" })."
}

function Start-Ring {
    & $wpr -start $wprProfile
    if ($LASTEXITCODE -ne 0) { throw "wpr -start failed ($LASTEXITCODE)" }
}
function Save-Ring {
    Beep-Start
    $name = Get-UniqueTraceName $Tag
    $etl = Join-Path $TraceDir "$name.etl"
    "saved $(Get-Date -Format 'HH:mm:ss.fff') (ring buffer: the trace ends here)" |
        Out-File -Encoding utf8 (Join-Path $TraceDir "$name.times.txt")
    & $wpr -stop $etl "K2XPC $name" -skipPdbGen
    if ($LASTEXITCODE -ne 0) {
        $code = $LASTEXITCODE
        "stop failed ($code)" | Out-File -Encoding utf8 -Append (Join-Path $TraceDir "$name.times.txt")
        & $wpr -cancel *> $null
        Start-Ring
        throw "wpr -stop failed ($code): nothing saved; recording restarted."
    }
    Write-Note "WPR saved $etl"
    $free = Get-TraceFreeGB
    if ($free -lt $MinFreeGB) { throw ("Only {0:N1} GB free on {1}: WPR not restarted." -f $free, $TraceDir.Substring(0, 2)) }
    # Starting the ring stalls the game for a moment (P20 04:47:31: a 23 ms present, uneven frames for ~1 s):
    # during a PresentMon recording it waits for the recording's end.
    if ($pm -and -not $pm.HasExited) {
        $script:ringPending = $true
        Write-Note 'WPR ring restarts when the PresentMon recording ends'
    } else {
        Start-Ring
    }
    Beep-Saved
}

$pmVk = [uint32][System.Windows.Forms.Keys]$PmKey
$wprVk = [uint32][System.Windows.Forms.Keys]$WprKey
if (-not [K2xCaptureKeys]::RegisterHotKey([IntPtr]::Zero, $PM_ID, $MOD_NOREPEAT, $pmVk)) {
    throw "Could not register $PmKey (another program has it): pick another with -PmKey."
}
try {
    if (-not $NoWpr) {
        if (-not [K2xCaptureKeys]::RegisterHotKey([IntPtr]::Zero, $WPR_ID, $MOD_NOREPEAT, $wprVk)) {
            throw "Could not register $WprKey (another program has it): pick another with -WprKey."
        }
        & $wpr -cancel *> $null
        Start-Ring
        Write-Note "WPR recording into its ring buffer ($wprProfile). Traces: $TraceDir"
    }
    Write-Note "PresentMon CSVs: $PmDir"
    Write-Note "Ready: $PmKey for PresentMon$(if (-not $NoWpr) { ", $WprKey to save WPR" }). Ctrl+C here ends the session."
    $msg = New-Object K2xCaptureKeys+MSG
    while ($true) {
        if ($pm -and $pm.HasExited) { Finish-Pm }
        if (-not [K2xCaptureKeys]::PeekMessage([ref]$msg, [IntPtr]::Zero, $WM_HOTKEY, $WM_HOTKEY, 1)) {
            Start-Sleep -Milliseconds 50
            continue
        }
        try {
            $id = [int]$msg.wParam.ToUInt32()   # UIntPtr: [int] cannot convert it in PowerShell 5.1
            if ($id -eq $PM_ID) {
                if ($pm) { Write-Note 'PresentMon: stopping early'; Stop-Pm } else { Start-Pm }
            } elseif ($id -eq $WPR_ID) {
                if ($ringPending) { Write-Note 'WPR: nothing recording yet (the ring restarts after PresentMon)'; continue }
                Save-Ring
                Write-Note "Ready: $PmKey for PresentMon, $WprKey to save WPR."
            }
        } catch {
            Write-Note "Failed: $_"
            Beep-Failed
        }
        # Drop presses made while busy.
        while ([K2xCaptureKeys]::PeekMessage([ref]$msg, [IntPtr]::Zero, $WM_HOTKEY, $WM_HOTKEY, 1)) { }
    }
} finally {
    [K2xCaptureKeys]::UnregisterHotKey([IntPtr]::Zero, $PM_ID) | Out-Null
    [K2xCaptureKeys]::UnregisterHotKey([IntPtr]::Zero, $WPR_ID) | Out-Null
    if ($pm -and -not $pm.HasExited) { Stop-Pm }
    if (-not $NoWpr) { & $wpr -cancel *> $null }
}
