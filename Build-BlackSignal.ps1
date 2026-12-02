param([int]$Jobs = 2)
$ErrorActionPreference = 'Stop'
if ($Jobs -lt 1 -or $Jobs -gt 16) { throw 'Jobs must be between 1 and 16' }
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$installation = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $installation) { throw 'Visual Studio C++ tools were not found' }
$builder = Join-Path $installation 'MSBuild/Current/Bin/amd64/MSBuild.exe'
$logDir = Join-Path $PSScriptRoot '_build/black-signal'
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
# Keep upstream release optimization/LTCG settings without a development override.
& $builder (Join-Path $PSScriptRoot 'src/engine-vs2026.sln') /t:xrEngine /nr:false "/m:$Jobs" /p:Configuration=DX11-AVX /p:Platform=x64 /p:PlatformToolset=v145 /v:quiet /clp:ErrorsOnly /nologo /fl "/flp:logfile=$logDir/build.log;verbosity=minimal"
if ($LASTEXITCODE) { throw "Build failed. See $logDir/build.log" }
Get-ChildItem (Join-Path $PSScriptRoot '_build') -Recurse -Filter AnomalyDX11AVX.exe | Select-Object FullName,Length
