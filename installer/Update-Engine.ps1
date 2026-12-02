param([ValidateSet('Validate','Apply','Rollback')][string]$Mode='Validate',
 [Parameter(Mandatory=$true)][string]$GameRoot,
 [Parameter(Mandatory=$true)][string]$MO2Root,
 [string]$PackagePath)
$ErrorActionPreference='Stop'
[Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
$OutputEncoding=[Text.UTF8Encoding]::new($false)
$game=[IO.Path]::GetFullPath($GameRoot).TrimEnd('\')
$mo2=[IO.Path]::GetFullPath($MO2Root).TrimEnd('\')
$bin=Join-Path $game 'bin-blacksignal'
$data=Join-Path $mo2 'BlackSignalEngine-data'
function Assert-PlainTree([string]$path) {
 $current=[IO.Path]::GetFullPath($path)
 while($current){
  if((Test-Path -LiteralPath $current) -and ((Get-Item -LiteralPath $current -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Redirected ancestor rejected'}
  $parent=[IO.Directory]::GetParent($current);$current=if($parent){$parent.FullName}else{$null}
 }
 if(Test-Path -LiteralPath $path -PathType Container){
  foreach($item in Get-ChildItem -LiteralPath $path -Recurse -Force){if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Redirected tree entry rejected'}}
 }
}
function Assert-Idle {
 if(Get-Process | Where-Object {$_.ProcessName -match '^(Anomaly|BlackSignalDX|BlackSignal_(?:baseline|candidate)|ModOrganizer$|XR_3DA$)'}){throw 'Close MO2 and game before update or rollback'}
}
function Read-Json([string]$path){Get-Content -LiteralPath $path -Raw -Encoding UTF8|ConvertFrom-Json}
function Write-Json($value,[string]$path){$value|ConvertTo-Json -Depth 12|Set-Content -LiteralPath $path -Encoding UTF8}
function Assert-Installed([string]$folder){
 Assert-PlainTree $folder
 $s=Read-Json (Join-Path $folder 'install-state.json')
 if($s.schema -ne 'black-signal-install-v1' -or $s.status -ne 'installed' -or $s.game_root -ne $game -or $s.mo2_root -ne $mo2 -or $s.binary_dir -ne $bin -or $s.appdata_dir -ne $data -or $s.profile -ne 'G.A.M.M.A'){throw 'Installed state/root mismatch'}
 $m=Read-Json (Join-Path $folder 'package.json')
 if($m.schema -ne 'black-signal-portable-package-v1' -or $m.version -ne $s.version -or $m.qa_payload){throw 'Installed package mismatch'}
 $entries=@($m.files);if($m.PSObject.Properties['external_files']){$entries+=@($m.external_files)}
 if(@($entries|Group-Object name|Where-Object Count -gt 1).Count){throw 'Duplicate installed filename'}
 foreach($f in $entries){
  if($f.name -notmatch '^[A-Za-z0-9_.-]+\.(exe|dll)$' -or (Get-FileHash -LiteralPath (Join-Path $folder $f.name)).Hash -ne $f.sha256){throw 'Installed binary hash mismatch'}
 }
 if((Get-FileHash -LiteralPath (Join-Path $folder 'fsgame.black-signal.ltx')).Hash -ne $s.fsltx_sha256){throw 'Installed filesystem configuration changed'}
 $fs=[IO.File]::ReadAllText((Join-Path $folder 'fsgame.black-signal.ltx'))
 foreach($spec in @(@('app_data_root',$data),@('fs_root',$game))){
  $matches=[regex]::Matches($fs,'(?m)^[\t ]*\$'+$spec[0]+'\$[\t ]*=[^\r\n]*')
  if($matches.Count -ne 1){throw 'Ambiguous installed filesystem root'}
  $parts=$matches[0].Value.Split('|')
  if($parts.Count -ne 3 -or $parts[2].Trim().TrimEnd('\') -ne $spec[1]){throw 'Unsafe installed filesystem root'}
 }
 return $s
}
if($game -match '[";|\r\n]' -or $mo2 -match '[";|\r\n]' -or $game -eq $mo2 -or $game.StartsWith($mo2+'\',[StringComparison]::OrdinalIgnoreCase) -or $mo2.StartsWith($game+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Invalid installation roots'}
Assert-PlainTree $bin
# Inspect ancestors only for mutable user data; do not copy, hash, delete or alter saves/cache.
foreach($path in @($mo2,$data)) {
 $current=[IO.Path]::GetFullPath($path)
 while($current){
  if((Test-Path -LiteralPath $current) -and ((Get-Item -LiteralPath $current -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Redirected data ancestor rejected'}
  $parent=[IO.Directory]::GetParent($current);$current=if($parent){$parent.FullName}else{$null}
 }
}
foreach($p in @($game,$mo2,$data)){if(-not(Test-Path -LiteralPath $p -PathType Container) -or ((Get-Item -LiteralPath $p).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Missing or redirected root'}}
if(-not(Test-Path -LiteralPath (Join-Path $game 'AnomalyLauncher.exe')) -or -not(Test-Path -LiteralPath (Join-Path $mo2 'ModOrganizer.exe')) -or -not(Test-Path -LiteralPath (Join-Path $data 'savedgames') -PathType Container)){throw 'Required installation/data missing'}
$oldState=Assert-Installed $bin
$modlist=Join-Path $mo2 'profiles/G.A.M.M.A/modlist.txt'
if((Get-Content -LiteralPath $modlist) -match '^\+Black Signal Engine QA - TEST ONLY$'){throw 'QA overlay is enabled'}
$ini=Get-Content -LiteralPath (Join-Path $mo2 'ModOrganizer.ini') -Raw -Encoding UTF8
$configured=[regex]::Match($ini,'(?m)^gamePath=@ByteArray\(([^\r\n]+)\)').Groups[1].Value.Replace('\\','\')
if(-not $configured -or [IO.Path]::GetFullPath($configured).TrimEnd('\') -ne $game){throw 'MO2 gamePath mismatch'}
if($Mode -ne 'Validate'){Assert-Idle}
if($Mode -eq 'Rollback'){
 $journal=Read-Json (Join-Path $bin 'update-transaction.json')
 $backup=[IO.Path]::GetFullPath($journal.previous_binary_dir)
 if($journal.schema -ne 'black-signal-update-v1' -or $journal.status -ne 'committed' -or $journal.binary_dir -ne $bin -or $journal.appdata_dir -ne $data -or (Split-Path $backup -Parent) -ne $game -or (Split-Path $backup -Leaf) -notmatch '^bin-blacksignal-update-backup-[a-f0-9]{32}$'){throw 'Invalid rollback journal'}
 if((Get-FileHash -LiteralPath (Join-Path $backup 'package.json')).Hash -ne $journal.previous_package_sha256){throw 'Backup package metadata changed'}
 $null=Assert-Installed $backup
 $retired=Join-Path $game ('bin-blacksignal-update-retired-'+[guid]::NewGuid().ToString('N'))
 if(Test-Path -LiteralPath $retired){throw 'Rollback destination exists'}
 Assert-Idle
 Move-Item -LiteralPath $bin -Destination $retired
 try {Move-Item -LiteralPath $backup -Destination $bin}
 catch {Move-Item -LiteralPath $retired -Destination $bin;throw}
 $null=Assert-Installed $bin
 Write-Output "BS_UPDATE_ROLLBACK_SUCCESS preserved_data=$data retired_binary=$retired"
 return
}
if(-not $PackagePath){throw 'PackagePath is required for update validation/apply'}
$package=[IO.Path]::GetFullPath($PackagePath).TrimEnd('\')
if($package -eq $bin -or $package.StartsWith($bin+'\',[StringComparison]::OrdinalIgnoreCase) -or $package -eq $data -or $package.StartsWith($data+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Package must be outside installed binaries and private data'}
Assert-PlainTree $package
$m=Read-Json (Join-Path $package 'package.json')
if($m.schema -ne 'black-signal-portable-package-v1' -or $m.qa_payload -or -not $m.version -or $m.version -eq $oldState.version){throw 'Update requires a different, non-QA package version'}
$entries=@($m.files);$external=@();if($m.PSObject.Properties['external_files']){$external=@($m.external_files);$entries+=$external}
if(@($entries|Group-Object name|Where-Object Count -gt 1).Count -or @($m.files|Where-Object name -eq 'BlackSignalDX11AVX.exe').Count -ne 1){throw 'Invalid update payload list'}
foreach($f in $m.files){if($f.name -notmatch '^[A-Za-z0-9_.-]+\.(exe|dll)$' -or (Get-FileHash -LiteralPath (Join-Path $package ('payload\'+$f.name))).Hash -ne $f.sha256){throw 'Update payload hash mismatch'}}
foreach($f in $external){if($f.name -ne 'discord_game_sdk.dll' -or $f.source -ne 'game_bin' -or (Get-FileHash -LiteralPath (Join-Path $game ('bin\'+$f.name))).Hash -ne $f.sha256){throw 'Unsupported or changed external dependency'}}
foreach($name in @('BUILD.json','License.txt','Install-Engine.ps1','Launch-Engine.ps1','Update-Engine.ps1','BlackSignal.ico')){if(-not(Test-Path -LiteralPath (Join-Path $package $name) -PathType Leaf)){throw "Missing package helper: $name"}}
if((Get-FileHash -LiteralPath (Join-Path $package 'BlackSignal.ico')).Hash -ne $m.icon_sha256 -or -not(Test-Path -LiteralPath (Join-Path $package 'third-party-notices') -PathType Container)){throw 'Invalid icon or missing notices'}
if($m.PSObject.Properties['default_launch_flags']){
 if(-not $m.PSObject.Properties['native_ab_validated'] -or $m.native_ab_validated -ne $true){throw 'Optimized defaults require validated native A/B release'}
 foreach($flag in @($m.default_launch_flags)){if($flag -notin @('-bs_xml_cache','-bs_ao_compute')){throw 'Unsupported default engine flag'}}
}
if($Mode -eq 'Validate'){Write-Output "Update validated: $($oldState.version) -> $($m.version); private data and original backup preserved.";return}
$id=[guid]::NewGuid().ToString('N')
$stage=Join-Path $game ('.black-signal-update-staging-'+$id)
$backup=Join-Path $game ('bin-blacksignal-update-backup-'+$id)
foreach($p in @($stage,$backup)){if((Split-Path $p -Parent) -ne $game -or (Test-Path -LiteralPath $p)){throw 'Unsafe update target'}}
New-Item -ItemType Directory -Path $stage|Out-Null
# Preserve original installation provenance and rollback helpers; replace only packaged binaries/metadata.
Copy-Item -LiteralPath (Join-Path $bin 'backup') -Destination (Join-Path $stage 'backup') -Recurse
Copy-Item -LiteralPath (Join-Path $bin 'fsgame.black-signal.ltx'),(Join-Path $bin 'Launch-BlackSignal.cmd') -Destination $stage
foreach($f in $m.files){Copy-Item -LiteralPath (Join-Path $package ('payload\'+$f.name)) -Destination (Join-Path $stage $f.name)}
foreach($f in $external){Copy-Item -LiteralPath (Join-Path $game ('bin\'+$f.name)) -Destination (Join-Path $stage $f.name)}
foreach($name in @('package.json','BUILD.json','License.txt','Install-Engine.ps1','Update-Engine.ps1','BlackSignal.ico')){Copy-Item -LiteralPath (Join-Path $package $name) -Destination $stage}
Copy-Item -LiteralPath (Join-Path $package 'Launch-Engine.ps1') -Destination (Join-Path $stage 'Launch-BlackSignal.ps1')
if(Test-Path -LiteralPath (Join-Path $package 'VALIDATION.json')){Copy-Item -LiteralPath (Join-Path $package 'VALIDATION.json') -Destination $stage}
Copy-Item -LiteralPath (Join-Path $package 'third-party-notices') -Destination (Join-Path $stage 'licenses') -Recurse
$journal=[ordered]@{schema='black-signal-update-v1';status='prepared';binary_dir=$bin;appdata_dir=$data;previous_binary_dir=$backup;previous_version=$oldState.version;new_version=$m.version;previous_package_sha256=(Get-FileHash -LiteralPath (Join-Path $bin 'package.json')).Hash;created_utc=[DateTime]::UtcNow.ToString('o')}
$oldState.version=$m.version
Write-Json $oldState (Join-Path $stage 'install-state.json')
Write-Json $journal (Join-Path $stage 'update-transaction.json')
$null=Assert-Installed $stage
if((Get-FileHash -LiteralPath (Join-Path $stage 'BlackSignal.ico')).Hash -ne $m.icon_sha256){throw 'Staged icon changed'}
Assert-Idle
Move-Item -LiteralPath $bin -Destination $backup
try {
 Move-Item -LiteralPath $stage -Destination $bin
 $journal.status='committed';Write-Json $journal (Join-Path $bin 'update-transaction.json')
 $null=Assert-Installed $bin
} catch {
 # Preserve failed new binaries for inspection; restore old engine without touching appdata.
 if(Test-Path -LiteralPath $bin){Move-Item -LiteralPath $bin -Destination $stage}
 Move-Item -LiteralPath $backup -Destination $bin
 throw
}
Write-Output "BS_UPDATE_SUCCESS launcher=$(Join-Path $bin 'Launch-BlackSignal.cmd') preserved_data=$data backup=$backup"
