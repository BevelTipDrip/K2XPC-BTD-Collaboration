# Generates, builds and runs the SPU recompiler tests. -Break <instruction> corrupts one hand-derived expectation.
param([string]$Work = "$env:TEMP\kz_spu_tests", [string]$Break = "", [int]$Jobs = 5)
$root = (Resolve-Path "$PSScriptRoot\..\..\..\..").Path
$eboot = (Join-Path $root 'BCES00081\USRDIR\EBOOT.elf').Replace('\', '/')
$data = "$Work\data"
New-Item -ItemType Directory -Force $data | Out-Null
$extra = @(); if ($Break) { $extra = '--break', $Break }
python "$PSScriptRoot\check_model.py"; if ($LASTEXITCODE) { exit 1 }
python "$PSScriptRoot\gen_tests.py" $eboot $data @extra; if ($LASTEXITCODE) { exit 1 }
python "$PSScriptRoot\..\spurecomp.py" $eboot "$data/spu" --steps --no-flow | Select-Object -Last 1; if ($LASTEXITCODE) { exit 1 }
$env:KZ_CMAKE_ARGS = "`"-DKZ_EBOOT=$eboot`" `"-DKZ_TEST_DIR=$($data.Replace('\','/'))`""
& "$PSScriptRoot\..\build.cmd" "$PSScriptRoot" "$Work\build" $Jobs
if ($LASTEXITCODE) { exit 1 }
& "$Work\build\spu_tests.exe"
exit $LASTEXITCODE
