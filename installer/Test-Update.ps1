# Reuse the guarded GUID fixture lifecycle; stop before its uninstall test.
$ErrorActionPreference='Stop'
$fixtureSource=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'Test-Backend.ps1'))
$marker='$statePath=Join-Path $bin'
$offset=$fixtureSource.IndexOf($marker)
if($offset -lt 0){throw 'Fixture boundary missing'}
$fixtureSource=$fixtureSource.Substring(0,$offset).Replace('$PSScriptRoot',("'"+$PSScriptRoot.Replace("'","''")+"'"))
Invoke-Expression $fixtureSource
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Update-Engine.ps1') -Destination $pkg
function InvokeUpdate([string]$mode,[switch]$ViaInstaller){
 $safe=[IO.Path]::GetFullPath($root).TrimEnd('\')+'\'
 if((Split-Path $root -Leaf) -notmatch '^Black Signal fixture [a-f0-9]{32}$' -or -not $safe.StartsWith([IO.Path]::GetFullPath($env:TEMP).TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Invalid fixture root'}
 foreach($p in @($game,$mo2,$pkg)){if(-not [IO.Path]::GetFullPath($p).StartsWith($safe,[StringComparison]::OrdinalIgnoreCase)){throw 'OUTSIDE FIXTURE'}}
 if($ViaInstaller){
  $operation=if($mode -eq 'Rollback'){'RollbackUpdate'}else{'Auto'}
  & (Join-Path $pkg 'Install-Engine.ps1') -Mode $operation -GameRoot $game -MO2Root $mo2 -PackagePath $pkg -NoDesktopShortcut
 } else {
 & (Join-Path $pkg 'Update-Engine.ps1') -Mode $mode -GameRoot $game -MO2Root $mo2 -PackagePath $pkg
 }
}
$beforeData=@{};Get-ChildItem -LiteralPath $data -File -Recurse|ForEach-Object {$beforeData[$_.FullName]=(Get-FileHash -LiteralPath $_.FullName).Hash}
$beforeBackup=(Get-FileHash -LiteralPath (Join-Path $bin 'backup/modlist.original.txt')).Hash
$beforeExe=(Get-FileHash -LiteralPath (Join-Path $bin 'BlackSignalDX11AVX.exe')).Hash
$manifest.version='optimized-fixture'
$manifest.default_launch_flags=@('-bs_xml_cache','-bs_ao_compute')
$manifest.native_ab_validated=$false
WriteFile (Join-Path $pkg 'payload/BlackSignalDX11AVX.exe') 'optimizedCandidate'
$manifest.files=@(Get-ChildItem (Join-Path $pkg 'payload') -File|ForEach-Object {@{name=$_.Name;sha256=(Get-FileHash $_.FullName).Hash;bytes=$_.Length}})
$manifest|ConvertTo-Json -Depth 6|Set-Content (Join-Path $pkg 'package.json')
Reject {InvokeUpdate Validate} 'unvalidated optimized defaults rejected'
$manifest.native_ab_validated=$true
$manifest|ConvertTo-Json -Depth 6|Set-Content (Join-Path $pkg 'package.json')
InvokeUpdate Validate|Out-Null
Assert ((Get-FileHash (Join-Path $bin 'BlackSignalDX11AVX.exe')).Hash -eq $beforeExe) 'update Validate preserves current binary'
$fixtureProcesses=@([pscustomobject]@{ProcessName='BlackSignalDX11AVX'})
Reject {InvokeUpdate Apply} 'update blocks running game'
$fixtureProcesses=@()
WriteFile (Join-Path $pkg 'payload/fake.dll') 'corrupt'
Reject {InvokeUpdate Apply} 'update rejects corrupted payload'
WriteFile (Join-Path $pkg 'payload/fake.dll') 'dll'
$global:bsFixtureFailSwap=$true
function Move-Item {
 param([string]$LiteralPath,[string]$Destination)
 if($global:bsFixtureFailSwap -and (Split-Path $LiteralPath -Leaf) -like '.black-signal-update-staging-*' -and $Destination -eq $bin){$global:bsFixtureFailSwap=$false;throw 'Injected rename failure'}
 Microsoft.PowerShell.Management\Move-Item -LiteralPath $LiteralPath -Destination $Destination
}
Reject {InvokeUpdate Apply} 'failed commit restores old engine' 'Injected rename failure'
Assert ((Get-FileHash (Join-Path $bin 'BlackSignalDX11AVX.exe')).Hash -eq $beforeExe) 'old binary restored after commit failure'
$output=InvokeUpdate Apply -ViaInstaller
Assert ([bool]($output -match '^BS_UPDATE_SUCCESS')) 'transaction update succeeds'
Assert ((Get-FileHash (Join-Path $bin 'BlackSignalDX11AVX.exe')).Hash -ne $beforeExe) 'new executable installed'
Assert ((Get-FileHash (Join-Path $bin 'backup/modlist.original.txt')).Hash -eq $beforeBackup) 'original profile backup retained'
foreach($p in $beforeData.Keys){Assert ((Get-FileHash -LiteralPath $p).Hash -eq $beforeData[$p]) 'private data unchanged by update'}
$result=(InvokeFixture @fixtureOptions -Mode Launch|Out-String)
Assert ($result.Contains('-bs_xml_cache') -and $result.Contains('-bs_ao_compute')) 'validated new launcher enables exact optimized flags'
WriteFile (Join-Path $data 'savedgames/after-update.scop') 'newerProgress'
$j=Get-Content (Join-Path $bin 'update-transaction.json') -Raw|ConvertFrom-Json
$realBackup=$j.previous_binary_dir
$j.previous_binary_dir=$game;$j|ConvertTo-Json -Depth 6|Set-Content (Join-Path $bin 'update-transaction.json')
Reject {InvokeUpdate Rollback} 'rollback rejects path outside dedicated backup'
$j.previous_binary_dir=$realBackup;$j|ConvertTo-Json -Depth 6|Set-Content (Join-Path $bin 'update-transaction.json')
InvokeUpdate Rollback -ViaInstaller|Out-Null
Assert ((Get-FileHash (Join-Path $bin 'BlackSignalDX11AVX.exe')).Hash -eq $beforeExe) 'rollback restores previous executable'
Assert ((Get-Content (Join-Path $data 'savedgames/after-update.scop') -Raw) -eq 'newerProgress') 'rollback retains progress made after update'
foreach($p in $beforeData.Keys){Assert ((Get-FileHash -LiteralPath $p).Hash -eq $beforeData[$p]) 'private data unchanged by rollback'}
foreach($p in $originals.Keys){Assert ((Get-FileHash -LiteralPath $p).Hash -eq $originals[$p]) 'original game/profile preserved'}
Write-Output "UPDATE_FIXTURE=$root"
