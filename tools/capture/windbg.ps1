# Attaches WinDbg to the running K2XPC (K2XPC.exe, the package; kz2.exe, the development build) with windbg-k2xpc.txt
# (symbols, first-chance access violations ignored, a break where the runtime reports a fatal error), then lets it run.
# It never starts or stops the game. From MediEvil's research/tools/windbg.ps1 (copied and adapted 2026-12-22);
# not run on K2XPC yet.
# K2XPC's exe is linked with -DEBUG, so its PDB is made with every build (CMakeLists.txt); the package copies only the
# exe (tools/package/make_package.sh), so the PDB is found through the path the exe records, i.e. the build folder
# must still hold it [inferred].
#   powershell -ExecutionPolicy Bypass -File "<workspace>\kb\tools\capture\windbg.ps1" [-Cdb]
#   -Cdb   console debugger (cdb.exe) in this window instead of the WinDbg GUI
param([switch]$Cdb)
$Debuggers = 'C:\Program Files (x86)\Windows Kits\10\Debuggers\x64'
$Script = Join-Path $PSScriptRoot 'windbg-k2xpc.txt'
$game = Get-Process K2XPC, kz2 -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $game) { throw 'K2XPC.exe or kz2.exe is not running.' }
$pdb = [IO.Path]::ChangeExtension($game.Path, '.pdb')
if (-not (Test-Path $pdb)) {
    Write-Warning "No $pdb beside the running exe: the debugger looks where the build put it (the build folder)."
} elseif ((Get-Item $pdb).LastWriteTime -lt (Get-Item $game.Path).LastWriteTime.AddMinutes(-1)) {
    Write-Warning "$pdb is older than the running exe: it may not match."
}
$root = if ($env:K2X_CAPTURES) { $env:K2X_CAPTURES } else { [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\captures')) }
$symbols = Join-Path $root 'symbols'
New-Item -ItemType Directory -Force $symbols | Out-Null
$exe = if ($Cdb) { 'cdb.exe' } else { 'windbg.exe' }
$module = $game.ProcessName
Write-Host "Attaching $exe to $module.exe (pid $($game.Id))"
& (Join-Path $Debuggers $exe) -p $game.Id -y "srv*$symbols*https://msdl.microsoft.com/download/symbols;$(Split-Path $game.Path)" -c "`$`$>a< `"$Script`" $module; g"
