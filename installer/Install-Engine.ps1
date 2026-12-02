param([ValidateSet('Validate','Apply','Rollback','Update','RollbackUpdate','Auto')][string]$Mode='Validate',
      [string]$PackagePath,[Parameter(Mandatory=$true)][string]$GameRoot,[Parameter(Mandatory=$true)][string]$MO2Root,[switch]$NoDesktopShortcut)
$ErrorActionPreference='Stop'
[Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
$OutputEncoding=[Text.UTF8Encoding]::new($false)
if(-not $PackagePath){$PackagePath=$PSScriptRoot}
if($Mode -eq 'Auto') {
    $existingState=Join-Path $GameRoot 'bin-blacksignal/install-state.json'
    $Mode='Apply'
    if(Test-Path -LiteralPath $existingState -PathType Leaf) {
        $current=Get-Content -LiteralPath $existingState -Raw -Encoding UTF8|ConvertFrom-Json
        $incoming=Get-Content -LiteralPath (Join-Path $PackagePath 'package.json') -Raw -Encoding UTF8|ConvertFrom-Json
        if($current.version -ne $incoming.version){$Mode='Update'}
    }
}
if($Mode -in @('Update','RollbackUpdate')) {
    $updater=Join-Path $PackagePath 'Update-Engine.ps1'
    if(-not(Test-Path -LiteralPath $updater -PathType Leaf)){throw 'Update helper missing from package'}
    $updateMode=if($Mode -eq 'Update'){'Apply'}else{'Rollback'}
    & $updater -Mode $updateMode -PackagePath $PackagePath -GameRoot $GameRoot -MO2Root $MO2Root
    Write-Output ("BS_SETUP_SUCCESS launcher="+(Join-Path $GameRoot 'bin-blacksignal/Launch-BlackSignal.cmd'))
    return
}
$game=[IO.Path]::GetFullPath($GameRoot).TrimEnd('\')
$mo2=[IO.Path]::GetFullPath($MO2Root).TrimEnd('\')
if ($game -match '[";|\r\n]' -or $mo2 -match '[";|\r\n]') { throw 'Unsupported quote/delimiter in game or MO2 path' }
$binaryDir=Join-Path $game 'bin-blacksignal'
$dataDir=Join-Path $mo2 'BlackSignalEngine-data'
if ($game -eq $mo2 -or $game.StartsWith($mo2+'\',[StringComparison]::OrdinalIgnoreCase) -or $mo2.StartsWith($game+'\',[StringComparison]::OrdinalIgnoreCase)) { throw 'Game and MO2 roots must be separate, non-nested directories' }
function Assert-NoReparseAncestors([string]$path) {
    $current=[IO.Path]::GetFullPath($path)
    while($current) {
        if((Test-Path -LiteralPath $current) -and ((Get-Item -LiteralPath $current -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw "Redirected installation ancestor rejected: $current"}
        $parent=[IO.Directory]::GetParent($current)
        $current=if($parent){$parent.FullName}else{$null}
    }
}
Assert-NoReparseAncestors $game
Assert-NoReparseAncestors $mo2
function New-DataStagingPath([string]$root) {
    $base=[IO.Path]::GetFullPath($root).TrimEnd('\')
    Assert-NoReparseAncestors $base
    $name='.black-signal-data-staging-'+[guid]::NewGuid().ToString('N')
    $target=[IO.Path]::GetFullPath((Join-Path $base $name))
    if(-not $target.StartsWith($base+'\',[StringComparison]::OrdinalIgnoreCase) -or (Split-Path $target -Parent) -ne $base -or (Split-Path $target -Leaf) -notmatch '^\.black-signal-data-staging-[a-f0-9]{32}$' -or (Test-Path -LiteralPath $target)){throw 'Unsafe or existing data staging target'}
    return $target
}
function Guard-Target([string]$p,[string]$expected) {
    $resolved=[IO.Path]::GetFullPath($p)
    if ($resolved -ne $expected -or -not $resolved.StartsWith($game+'\',[StringComparison]::OrdinalIgnoreCase)) { throw "Unsafe target: $p" }
    if ((Test-Path -LiteralPath $p) -and ((Get-Item -LiteralPath $p).Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Reparse-point target rejected: $p" }
}
function Guard-DataTarget([string]$p,[string]$expected) {
    $resolved=[IO.Path]::GetFullPath($p)
    if ($resolved -ne $expected -or -not $resolved.StartsWith($mo2+'\',[StringComparison]::OrdinalIgnoreCase) -or $resolved.StartsWith($game+'\',[StringComparison]::OrdinalIgnoreCase)) { throw "Unsafe private data target: $p" }
    $relative=$resolved.Substring($mo2.Length+1)
    if ($relative -notmatch '^BlackSignalEngine-data(?:-retired-[0-9]{8}-[0-9]{6}-[a-f0-9]{8})?$') { throw 'Private data must be the fixed MO2 sibling directory, never mods or overwrite' }
    if ((Test-Path -LiteralPath $mo2) -and ((Get-Item -LiteralPath $mo2).Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'MO2 root reparse point rejected for private data' }
    if ((Test-Path -LiteralPath $p) -and ((Get-Item -LiteralPath $p).Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Reparse-point data target rejected: $p" }
}
Guard-Target $binaryDir (Join-Path $game 'bin-blacksignal')
Guard-DataTarget $dataDir (Join-Path $mo2 'BlackSignalEngine-data')
function Refresh-Launchers {
    foreach($name in @('Launch-BlackSignal.ps1','Install-Engine.ps1','Launch-BlackSignal.cmd','BlackSignal.ico')) { $file=Join-Path $binaryDir $name;if((Test-Path -LiteralPath $file) -and ((Get-Item -LiteralPath $file).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Refusing to overwrite redirected launcher/icon'} }
    foreach($pair in @(@('Launch-Engine.ps1','Launch-BlackSignal.ps1'),@('Install-Engine.ps1','Install-Engine.ps1'))) {
        $from=Join-Path $package $pair[0];$to=Join-Path $binaryDir $pair[1]
        if ([IO.Path]::GetFullPath($from) -ne [IO.Path]::GetFullPath($to)) { Copy-Item -LiteralPath $from -Destination $to }
    }
    $cmd="@echo off`r`npowershell.exe -NoProfile -ExecutionPolicy Bypass -File `"%~dp0Launch-BlackSignal.ps1`" -Execute`r`nif errorlevel 1 (`r`n  echo Black Signal launch failed. See the error above.`r`n  pause`r`n  exit /b 1`r`n)`r`n"
    [IO.File]::WriteAllText((Join-Path $binaryDir 'Launch-BlackSignal.cmd'),$cmd,[Text.Encoding]::ASCII)
    Copy-Item -LiteralPath (Join-Path $package 'BlackSignal.ico') -Destination (Join-Path $binaryDir 'BlackSignal.ico')
    if((Get-FileHash -LiteralPath (Join-Path $binaryDir 'BlackSignal.ico')).Hash -ne $manifest.icon_sha256){throw 'Installed icon copy mismatch'}
}
function Copy-PackageNotices([string]$destination) {
    $noticeRoot=Join-Path $package 'third-party-notices'
    if(-not(Test-Path -LiteralPath $noticeRoot -PathType Container)){throw 'Package third-party notices/source offer missing'}
    $items=@(Get-Item -LiteralPath $noticeRoot)+@(Get-ChildItem -LiteralPath $noticeRoot -Recurse -Force)
    foreach($item in $items){if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Redirected package notice entry rejected'}}
    if((Test-Path -LiteralPath $destination) -and ((Get-Item -LiteralPath $destination).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Redirected installed licenses directory rejected'}
    if(Test-Path -LiteralPath $destination){foreach($item in Get-ChildItem -LiteralPath $destination -Recurse -Force){if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Redirected installed license entry rejected'}}}
    foreach($item in $items|Where-Object {-not $_.PSIsContainer}) {
        $relative=$item.FullName.Substring($noticeRoot.Length+1)
        $target=[IO.Path]::GetFullPath((Join-Path $destination $relative))
        if(-not $target.StartsWith([IO.Path]::GetFullPath($destination).TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'License destination escaped installation'}
        if(Test-Path -LiteralPath $target){if((Get-FileHash -LiteralPath $target).Hash -ne (Get-FileHash -LiteralPath $item.FullName).Hash){throw 'Existing license file differs; preserve it and inspect before repair'}}
    }
    foreach($item in $items|Where-Object {-not $_.PSIsContainer}) {
        $target=Join-Path $destination $item.FullName.Substring($noticeRoot.Length+1)
        if(-not(Test-Path -LiteralPath $target)){New-Item -ItemType Directory -Path (Split-Path $target -Parent) -Force|Out-Null;Copy-Item -LiteralPath $item.FullName -Destination $target}
    }
}
function Set-DesktopShortcut {
    if ($NoDesktopShortcut) { return }
    $desktop=[Environment]::GetFolderPath('DesktopDirectory')
    if (-not $desktop -or -not (Test-Path -LiteralPath $desktop)) { Write-Warning 'Desktop unavailable; use Launch-BlackSignal.cmd in the installed directory.';return }
    $link=Join-Path $desktop 'Black Signal Engine.lnk'
    $target=Join-Path $binaryDir 'Launch-BlackSignal.cmd'
    $shell=New-Object -ComObject WScript.Shell
    $shortcut=$null
    try {
        $shortcut=$shell.CreateShortcut($link)
        if ((Test-Path -LiteralPath $link) -and $shortcut.TargetPath -ne $target) { Write-Warning 'Existing desktop shortcut belongs to another target; preserved.';return }
        $shortcut.TargetPath=$target;$shortcut.WorkingDirectory=$binaryDir
        $shortcut.Description='Black Signal experimental engine (MO2)'
        $shortcut.IconLocation=(Join-Path $binaryDir 'BlackSignal.ico')+',0'
        $shortcut.Save()
    } finally { if($shortcut){[void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($shortcut)};[void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($shell) }
}
function Verify-Installed {
    $state=Get-Content -LiteralPath (Join-Path $binaryDir 'install-state.json') -Raw -Encoding UTF8|ConvertFrom-Json
    if ($state.schema -ne 'black-signal-install-v1' -or $state.status -ne 'installed' -or $state.version -ne $manifest.version -or $state.game_root -ne $game -or $state.mo2_root -ne $mo2 -or $state.binary_dir -ne $binaryDir -or $state.appdata_dir -ne $dataDir -or $state.profile -ne 'G.A.M.M.A') { throw 'Existing installation differs. Preserve private data; use its rollback helper to retire it before a new installation.' }
    $installed=Get-Content -LiteralPath (Join-Path $binaryDir 'package.json') -Raw -Encoding UTF8|ConvertFrom-Json
    $installedFiles=@($installed.files)
    if($installed.PSObject.Properties['external_files']){$installedFiles+=@($installed.external_files)}
    if ($installed.schema -ne $manifest.schema -or $installed.version -ne $manifest.version -or $installed.qa_payload -or $installedFiles.Count -ne $expectedFiles.Count) { throw 'Installed package metadata differs; repair requires explicit retirement, never overwrite private data.' }
    foreach($entry in $expectedFiles) {
        $matches=@($installedFiles|Where-Object {$_.name -eq $entry.name -and $_.sha256 -eq $entry.sha256})
        if($matches.Count -ne 1 -or (Get-FileHash -LiteralPath (Join-Path $binaryDir $entry.name)).Hash -ne $entry.sha256){throw 'Installed payload differs or is damaged. Preserve data and retire this installation explicitly before repair.'}
    }
    if (-not(Test-Path -LiteralPath $dataDir -PathType Container) -or -not(Test-Path -LiteralPath (Join-Path $dataDir 'savedgames') -PathType Container)) {throw 'Private data directory missing; refusing automatic recreation.'}
    $installedFs=Join-Path $binaryDir 'fsgame.black-signal.ltx'
    if((Get-FileHash -LiteralPath $installedFs).Hash -ne $state.fsltx_sha256){throw 'Installed fsgame was modified; inspect isolation before repair.'}
    $text=[IO.File]::ReadAllText($installedFs)
    foreach($spec in @(@('app_data_root',$dataDir),@('fs_root',$game))) {
        $matches=[regex]::Matches($text,'(?m)^[\t ]*\$'+$spec[0]+'\$[\t ]*=[^\r\n]*')
        if($matches.Count -ne 1){throw 'Installed filesystem roots are ambiguous'}
        $parts=$matches[0].Value.Split('|')
        if($parts.Count -ne 3 -or $parts[2].Trim().TrimEnd('\') -ne $spec[1]){throw 'Installed filesystem root differs from private target'}
    }
}
if (-not (Test-Path -LiteralPath (Join-Path $game 'AnomalyLauncher.exe'))) { throw 'Not an Anomaly installation' }
if (-not (Test-Path -LiteralPath (Join-Path $mo2 'ModOrganizer.exe'))) { throw 'MO2 not found' }
if ($Mode -ne 'Validate' -and (Get-Process | Where-Object { $_.ProcessName -match '^(Anomaly|BlackSignalDX|BlackSignal_(?:baseline|candidate)|ModOrganizer$|XR_3DA$)' })) { throw 'Close MO2 and game before applying or rolling back' }
if ($Mode -eq 'Rollback') {
    $state=Get-Content -LiteralPath (Join-Path $binaryDir 'install-state.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($state.binary_dir -ne $binaryDir -or $state.appdata_dir -ne $dataDir -or $state.game_root -ne $game) { throw 'Rollback metadata does not match target' }
    $suffix='retired-'+(Get-Date -Format 'yyyyMMdd-HHmmss')+'-'+[guid]::NewGuid().ToString('N').Substring(0,8)
    $retiredBin=Join-Path $game ('bin-blacksignal-'+$suffix);$retiredData=Join-Path $mo2 ('BlackSignalEngine-data-'+$suffix)
    Guard-Target $retiredBin (Join-Path $game ('bin-blacksignal-'+$suffix))
    Guard-DataTarget $retiredData (Join-Path $mo2 ('BlackSignalEngine-data-'+$suffix))
    if (Test-Path -LiteralPath $dataDir) { Move-Item -LiteralPath $dataDir -Destination $retiredData }
    Move-Item -LiteralPath $binaryDir -Destination $retiredBin
    Write-Output "Retired engine: $retiredBin; preserved all private saves: $retiredData. Original engine/profile untouched."
    return
}
$package=[IO.Path]::GetFullPath($PackagePath)
$manifest=Get-Content -LiteralPath (Join-Path $package 'package.json') -Raw -Encoding UTF8 | ConvertFrom-Json
if ($manifest.schema -ne 'black-signal-portable-package-v1' -or $manifest.qa_payload) { throw 'Unexpected package manifest' }
foreach($entry in $manifest.files) {
    if ($entry.name -notmatch '^[A-Za-z0-9_.-]+\.(exe|dll)$') { throw 'Unexpected payload filename' }
    $file=Join-Path $package ('payload\'+$entry.name)
    if ((Get-FileHash -LiteralPath $file).Hash -ne $entry.sha256) { throw "Payload hash mismatch: $file" }
}
if (@($manifest.files|Group-Object name|Where-Object Count -gt 1).Count) { throw 'Duplicate payload filename' }
$externalFiles=@()
if($manifest.PSObject.Properties['external_files']){$externalFiles=@($manifest.external_files)}
foreach($entry in $externalFiles){if($entry.name -ne 'discord_game_sdk.dll' -or $entry.source -ne 'game_bin'){throw 'Unsupported external dependency; only existing game_bin Discord SDK is supported'}}
$expectedFiles=@($manifest.files)+$externalFiles
if(@($expectedFiles|Group-Object name|Where-Object Count -gt 1).Count){throw 'Duplicate combined dependency filename'}
foreach($required in @('BUILD.json','License.txt','Install-Engine.ps1','Launch-Engine.ps1')) { if(-not(Test-Path -LiteralPath (Join-Path $package $required) -PathType Leaf)){throw "Package file missing: $required"} }
$icon=Join-Path $package 'BlackSignal.ico'
if(-not $manifest.PSObject.Properties['icon_sha256'] -or $manifest.icon_sha256 -notmatch '^[a-fA-F0-9]{64}$' -or -not(Test-Path -LiteralPath $icon -PathType Leaf)){throw 'Package icon or its SHA256 metadata is missing'}
if(((Get-Item -LiteralPath $icon).Attributes -band [IO.FileAttributes]::ReparsePoint) -or (Get-FileHash -LiteralPath $icon).Hash -ne $manifest.icon_sha256){throw 'Package icon hash mismatch or redirected icon'}
if(-not(Test-Path -LiteralPath (Join-Path $package 'third-party-notices') -PathType Container)){throw 'Package copyright notices and source offer are missing'}
if (-not ($manifest.files | Where-Object name -eq 'BlackSignalDX11AVX.exe')) { throw 'Executable missing from manifest' }
$profile=Join-Path $mo2 'profiles\G.A.M.M.A'
$modlist=Join-Path $profile 'modlist.txt'
if ((Get-Content -LiteralPath $modlist) -match '^\+Black Signal Engine QA - TEST ONLY$') { throw 'QA overlay is enabled in the ordinary profile' }
$ini=Get-Content -LiteralPath (Join-Path $mo2 'ModOrganizer.ini') -Raw -Encoding UTF8
$configured=[regex]::Match($ini,'(?m)^gamePath=@ByteArray\(([^\r\n]+)\)').Groups[1].Value.Replace('\\','\')
if (-not $configured -or [IO.Path]::GetFullPath($configured).TrimEnd('\') -ne $game) { throw 'MO2 gamePath does not match target' }
if ((Test-Path -LiteralPath $binaryDir) -or (Test-Path -LiteralPath $dataDir)) {
    Verify-Installed
    if ($Mode -eq 'Apply') { Copy-PackageNotices (Join-Path $binaryDir 'licenses');Refresh-Launchers;Verify-Installed;Set-DesktopShortcut;Write-Output "BS_SETUP_SUCCESS launcher=$(Join-Path $binaryDir 'Launch-BlackSignal.cmd')" }
    else {Write-Output 'Existing matching installation verified; no changes.'}
    return
}
foreach($entry in $externalFiles){
    $external=Join-Path $game ('bin\'+$entry.name)
    if(-not(Test-Path -LiteralPath $external -PathType Leaf)){throw "Required existing game dependency missing: $external. Restore it using your original Anomaly/GAMMA distribution; it is not redistributed in this package."}
    if((Get-FileHash -LiteralPath $external).Hash -ne $entry.sha256){throw "Existing game dependency has an unsupported hash: $external. Use the supported original dependency; installation has not started."}
}
$sourceData=Join-Path $game 'appdata'
if (-not (Test-Path -LiteralPath (Join-Path $sourceData 'savedgames'))) { throw 'Original savedgames directory missing' }
$fs=[IO.File]::ReadAllText((Join-Path $game 'fsgame.ltx'))
$appPattern='(?m)^[\t ]*\$app_data_root\$[^\r\n]*'
$rootPattern='(?m)^[\t ]*\$fs_root\$[^\r\n]*(?:\r?\n|$)'
if ([regex]::Matches($fs,$appPattern).Count -ne 1) { throw 'fsgame must contain exactly one app_data_root definition' }
if ([regex]::Matches($fs,$rootPattern).Count -gt 1) { throw 'Duplicate fs_root definitions in fsgame' }
$privateRoot='$app_data_root$ = true | false | '+$dataDir+'\'
$fs=[regex]::Replace($fs,$appPattern,[Text.RegularExpressions.MatchEvaluator]{param($m) $privateRoot})
$fs=[regex]::Replace($fs,$rootPattern,'')
$fs='$fs_root$ = false | false | '+$game+'\'+"`r`n"+$fs
if ([regex]::Matches($fs,$appPattern).Count -ne 1 -or [regex]::Match($fs,$appPattern).Value -cne $privateRoot -or [regex]::Matches($fs,$rootPattern).Count -ne 1) { throw 'Unable to guarantee private fsgame roots' }
[pscustomobject]@{Mode=$Mode;Version=$manifest.version;BinaryTarget=$binaryDir;PrivateAppdata=$dataDir;Profile='G.A.M.M.A';CopiesOriginalSaves=$true;ChangesOriginalFiles=$false} | Format-List
if ($Mode -eq 'Validate') { return }
$staging=Join-Path $game ('.black-signal-staging-'+[guid]::NewGuid().ToString('N'))
if (-not ([IO.Path]::GetFullPath($staging).StartsWith($game+'\',[StringComparison]::OrdinalIgnoreCase))) { throw 'Staging outside game root' }
$stageBin=Join-Path $staging 'bin'
if (-not ([IO.Path]::GetFullPath($stageBin).StartsWith([IO.Path]::GetFullPath($staging)+'\',[StringComparison]::OrdinalIgnoreCase))) { throw 'Binary staging child escapes staging root' }
# Keep each directory rename on its own target volume: game and MO2 may use different drives.
$stageData=New-DataStagingPath $mo2
New-Item -ItemType Directory -Path $stageBin,$stageData | Out-Null
# No catch deletes partial output: failed staging remains inspectable and originals remain untouched.
foreach($entry in $manifest.files) { Copy-Item -LiteralPath (Join-Path $package ('payload\'+$entry.name)) -Destination (Join-Path $stageBin $entry.name) }
foreach($entry in $externalFiles) {
    $target=Join-Path $stageBin $entry.name
    Copy-Item -LiteralPath (Join-Path $game ('bin\'+$entry.name)) -Destination $target
    if((Get-FileHash -LiteralPath $target).Hash -ne $entry.sha256){throw 'External dependency changed while copying; inspect staging before retry'}
}
Copy-PackageNotices (Join-Path $stageBin 'licenses')
Copy-Item -LiteralPath $icon -Destination (Join-Path $stageBin 'BlackSignal.ico')
if((Get-FileHash -LiteralPath (Join-Path $stageBin 'BlackSignal.ico')).Hash -ne $manifest.icon_sha256){throw 'Staged icon copy mismatch'}
Copy-Item -LiteralPath (Join-Path $package 'Launch-Engine.ps1') -Destination (Join-Path $stageBin 'Launch-BlackSignal.ps1')
$cmd=@'
@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Launch-BlackSignal.ps1" -Execute
if errorlevel 1 (
  echo Black Signal launch failed. See the error above.
  pause
  exit /b 1
)
'@
[IO.File]::WriteAllText((Join-Path $stageBin 'Launch-BlackSignal.cmd'),$cmd,[Text.Encoding]::ASCII)
Copy-Item -LiteralPath (Join-Path $package 'Install-Engine.ps1') -Destination (Join-Path $stageBin 'Install-Engine.ps1')
Copy-Item -LiteralPath (Join-Path $package 'package.json') -Destination (Join-Path $stageBin 'package.json')
Copy-Item -LiteralPath (Join-Path $package 'License.txt') -Destination (Join-Path $stageBin 'License.txt')
Copy-Item -LiteralPath (Join-Path $package 'BUILD.json') -Destination (Join-Path $stageBin 'BUILD.json')
if(Test-Path -LiteralPath (Join-Path $package 'VALIDATION.json')){Copy-Item -LiteralPath (Join-Path $package 'VALIDATION.json') -Destination $stageBin}
$seedFiles=@()
foreach($item in Get-ChildItem -LiteralPath $sourceData -Force) {
    if ($item.Name -in @('logs','screenshots','shaders_cache')) { continue }
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Original appdata contains a reparse point; inspect before copying' }
    if ($item.PSIsContainer -and (Get-ChildItem -LiteralPath $item.FullName -Recurse -Force | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint })) { throw 'Nested appdata reparse point rejected' }
    Copy-Item -LiteralPath $item.FullName -Destination (Join-Path $stageData $item.Name) -Recurse
}
foreach($p in Get-ChildItem -LiteralPath $stageData -File -Recurse) {
    $relative=$p.FullName.Substring($stageData.Length+1)
    $origin=Join-Path $sourceData $relative
    $hash=(Get-FileHash -LiteralPath $p.FullName).Hash
    if ((Get-FileHash -LiteralPath $origin).Hash -ne $hash) { throw 'Source changed during seed copy' }
    $seedFiles+=[ordered]@{relative_path=$relative;source_sha256=$hash}
}
$fsPath=Join-Path $stageBin 'fsgame.black-signal.ltx'
[IO.File]::WriteAllText($fsPath,$fs,[Text.UTF8Encoding]::new($false))
New-Item -ItemType Directory -Path (Join-Path $stageBin 'backup') | Out-Null
Copy-Item -LiteralPath $modlist -Destination (Join-Path $stageBin 'backup\modlist.original.txt')
Copy-Item -LiteralPath (Join-Path $mo2 'ModOrganizer.ini') -Destination (Join-Path $stageBin 'backup\ModOrganizer.original.ini')
$state=[ordered]@{schema='black-signal-install-v1';version=$manifest.version;game_root=$game;mo2_root=$mo2;profile='G.A.M.M.A';binary_dir=$binaryDir;appdata_dir=$dataDir;source_appdata=$sourceData;seed_files=$seedFiles;fsltx_sha256=(Get-FileHash -LiteralPath $fsPath).Hash;installed_utc=[DateTime]::UtcNow.ToString('o');normal_exe_sha256=(Get-FileHash -LiteralPath (Join-Path $game 'bin\AnomalyDX11AVX.exe')).Hash;original_modlist_sha256=(Get-FileHash -LiteralPath $modlist).Hash;status='prepared'}
$state | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $stageBin 'install-state.json') -Encoding UTF8
Move-Item -LiteralPath $stageBin -Destination $binaryDir
Move-Item -LiteralPath $stageData -Destination $dataDir
$state.status='installed';$state | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $binaryDir 'install-state.json') -Encoding UTF8
Write-Output "Installed separately. Launch: powershell -File $binaryDir\Launch-BlackSignal.ps1 -Execute. Original saves are never synced back automatically."
Verify-Installed
Set-DesktopShortcut
Write-Output "BS_SETUP_SUCCESS launcher=$(Join-Path $binaryDir 'Launch-BlackSignal.cmd')"
