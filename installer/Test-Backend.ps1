Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
$root=Join-Path $env:TEMP ('Black Signal fixture '+[guid]::NewGuid().ToString('N'))
$game=Join-Path $root 'Fake Game';$mo2=Join-Path $root 'Fake MO2';$pkg=Join-Path $root 'Package'
foreach($path in @($game,$mo2,$pkg)){if(-not [IO.Path]::GetFullPath($path).StartsWith([IO.Path]::GetFullPath($root)+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Fixture setup path escaped unique root'}}
foreach($p in @('payload')){New-Item -ItemType Directory -Path (Join-Path $pkg $p) -Force|Out-Null}
New-Item -ItemType Directory -Path (Join-Path $game 'bin'),(Join-Path $game 'appdata/savedgames'),(Join-Path $mo2 'profiles/G.A.M.M.A') -Force|Out-Null
function WriteFile($path,$value){[IO.File]::WriteAllText($path,$value)}
function Assert($ok,$msg){if(-not $ok){throw "ASSERT: $msg"};Write-Output "PASS $msg"}
function Reject($block,$msg,$expected=''){$failed=$false;try{&$block|Out-Null}catch{if($expected -and -not $_.Exception.Message.Contains($expected)){throw};$failed=$true;Write-Output $_.Exception.Message};Assert $failed $msg}
$fixtureProcesses=@([pscustomobject]@{ProcessName='BlackSignal-Setup'})
function Get-Process {$fixtureProcesses}
function Start-Process {throw 'Fixture forbids all process launches'}
function InvokeFixture {
    param([Parameter(Mandatory=$true)][ValidateSet('Validate','Apply','Rollback','Launch')][string]$Mode,
          [Parameter(Mandatory=$true)][string]$GameRoot,
          [Parameter(Mandatory=$true)][string]$MO2Root,
          [Parameter(Mandatory=$true)][string]$PackagePath,[switch]$NoDesktopShortcut)
    $safeRoot=[IO.Path]::GetFullPath($script:root).TrimEnd('\')+'\'
    $tempRoot=[IO.Path]::GetFullPath($env:TEMP).TrimEnd('\')+'\'
    if(-not $safeRoot.StartsWith($tempRoot,[StringComparison]::OrdinalIgnoreCase) -or (Split-Path $script:root -Leaf) -notmatch '^Black Signal fixture [a-f0-9]{32}$'){throw 'Invalid unique fixture root'}
    foreach($path in @($GameRoot,$MO2Root,$PackagePath)) {
        if(-not [IO.Path]::IsPathRooted($path) -or -not [IO.Path]::GetFullPath($path).StartsWith($safeRoot,[StringComparison]::OrdinalIgnoreCase)){throw "OUTSIDE FIXTURE: $path"}
    }
    # This is the ONLY backend/launcher invocation site. Never use automatic $args.
    if($Mode -eq 'Launch') {
        & (Join-Path $GameRoot 'bin-blacksignal/Launch-BlackSignal.ps1')
    } else {
        & (Join-Path $PackagePath 'Install-Engine.ps1') -Mode $Mode -GameRoot $GameRoot -MO2Root $MO2Root -PackagePath $PackagePath -NoDesktopShortcut
    }
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Install-Engine.ps1'),(Join-Path $PSScriptRoot 'Launch-Engine.ps1') -Destination $pkg
# Extract the production path helper only; this does not execute the backend.
$parseTokens=$null;$parseErrors=$null
$backendAst=[Management.Automation.Language.Parser]::ParseFile((Join-Path $pkg 'Install-Engine.ps1'),[ref]$parseTokens,[ref]$parseErrors)
if($parseErrors.Count){throw 'Backend parse failed'}
foreach($functionName in @('Assert-NoReparseAncestors','New-DataStagingPath')) {
    $definition=$backendAst.Find({param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq $functionName},$true)
    Invoke-Expression $definition.Extent.Text
}
$stagingCandidate=New-DataStagingPath $mo2
Assert ((Split-Path $stagingCandidate -Parent) -eq $mo2) 'production data staging helper targets MO2 volume directly'
Assert (-not $stagingCandidate.StartsWith($game+'\',[StringComparison]::OrdinalIgnoreCase)) 'data staging is outside game root'
Assert ((Split-Path $stagingCandidate -Leaf) -match '^\.black-signal-data-staging-[a-f0-9]{32}$') 'data staging uses a fresh GUID name'
Assert (-not(Test-Path -LiteralPath $stagingCandidate)) 'path helper does not create data'
WriteFile (Join-Path $pkg 'payload/BlackSignalDX11AVX.exe') 'candidate'
WriteFile (Join-Path $pkg 'payload/fake.dll') 'dll'
WriteFile (Join-Path $pkg 'BUILD.json') '{}';WriteFile (Join-Path $pkg 'License.txt') 'fixture'
New-Item -ItemType Directory -Path (Join-Path $pkg 'third-party-notices')|Out-Null
WriteFile (Join-Path $pkg 'third-party-notices/OpenAL-source-fixture.txt') 'notice/source fixture'
$files=@(Get-ChildItem (Join-Path $pkg 'payload') -File|ForEach-Object {@{name=$_.Name;sha256=(Get-FileHash $_.FullName).Hash;bytes=$_.Length}})
$manifest=@{schema='black-signal-portable-package-v1';version='fixture';qa_payload=$false;files=$files}
$manifest|ConvertTo-Json -Depth 5|Set-Content (Join-Path $pkg 'package.json')
WriteFile (Join-Path $game 'AnomalyLauncher.exe') 'originalLauncher'
WriteFile (Join-Path $game 'bin/AnomalyDX11AVX.exe') 'originalExe'
WriteFile (Join-Path $game 'appdata/savedgames/save.scop') 'originalSave'
WriteFile (Join-Path $game 'appdata/user.ltx') 'originalSettings'
WriteFile (Join-Path $game 'fsgame.ltx') ('$fs_root$ = false | false | wrong\'+"`r`n"+'  $app_data_root$ = true | false | $fs_root$ | appdata\'+"`r`n"+'$game_saves$ = true | false | $app_data_root$ | savedgames\')
WriteFile (Join-Path $mo2 'ModOrganizer.exe') 'fake'
WriteFile (Join-Path $mo2 'ModOrganizer.ini') ('gamePath=@ByteArray('+$game.Replace('\','\\')+')')
$mods=Join-Path $mo2 'profiles/G.A.M.M.A/modlist.txt';WriteFile $mods '+ordinary'
$originals=@{};Get-ChildItem $game,$mo2 -Recurse -File|ForEach-Object {$originals[$_.FullName]=(Get-FileHash $_.FullName).Hash}
$install=Join-Path $pkg 'Install-Engine.ps1';$fixtureOptions=@{PackagePath=$pkg;GameRoot=$game;MO2Root=$mo2;NoDesktopShortcut=$true}
WriteFile (Join-Path $pkg 'fixture.icon') 'fake-icon-bytes'
$manifest.icon_sha256=(Get-FileHash (Join-Path $pkg 'fixture.icon')).Hash
$manifest|ConvertTo-Json -Depth 5|Set-Content (Join-Path $pkg 'package.json')
Reject {InvokeFixture @fixtureOptions -Mode Apply} 'missing package icon rejected before writes' 'Package icon or its SHA256 metadata is missing'
WriteFile (Join-Path $pkg 'BlackSignal.ico') 'corrupt-icon'
Reject {InvokeFixture @fixtureOptions -Mode Apply} 'corrupt package icon rejected before writes' 'Package icon hash mismatch'
Assert (-not(Test-Path (Join-Path $game 'bin-blacksignal')) -and -not(Test-Path (Join-Path $mo2 'BlackSignalEngine-data'))) 'icon failure leaves no binary or data target'
Copy-Item -LiteralPath (Join-Path $pkg 'fixture.icon') -Destination (Join-Path $pkg 'BlackSignal.ico')
$sha=[Security.Cryptography.SHA256]::Create()
try{$externalHash=([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes('externalDiscord')))).Replace('-','')}finally{$sha.Dispose()}
$manifest.external_files=@(@{name='discord_game_sdk.dll';sha256=$externalHash;bytes=15;source='game_bin'})
$manifest|ConvertTo-Json -Depth 5|Set-Content (Join-Path $pkg 'package.json')
Reject {InvokeFixture @fixtureOptions -Mode Apply} 'missing external dependency rejected before writes'
Assert (-not(Test-Path (Join-Path $game 'bin-blacksignal'))) 'missing external dependency leaves no installation'
WriteFile (Join-Path $game 'bin/discord_game_sdk.dll') 'wrong'
Reject {InvokeFixture @fixtureOptions -Mode Apply} 'wrong external dependency rejected before writes'
WriteFile (Join-Path $game 'bin/discord_game_sdk.dll') 'externalDiscord'
$originals[(Join-Path $game 'bin/discord_game_sdk.dll')]=$externalHash
InvokeFixture @fixtureOptions -Mode Validate|Out-Null
$bin=Join-Path $game 'bin-blacksignal';$data=Join-Path $mo2 'BlackSignalEngine-data'
Assert (-not(Test-Path $bin)) 'Validate is read-only'
$fixtureProcesses=@([pscustomobject]@{ProcessName='BlackSignalDX11AVX'})
Reject {InvokeFixture @fixtureOptions -Mode Apply} 'actual running engine blocks Apply' 'Close MO2 and game'
Assert (-not(Test-Path $bin) -and -not(Test-Path $data)) 'busy engine rejected before installation writes'
$fixtureProcesses=@([pscustomobject]@{ProcessName='BlackSignal-Setup'})
$output=InvokeFixture @fixtureOptions -Mode Apply
Assert ([bool]($output -match '^BS_SETUP_SUCCESS launcher=')) 'verified fresh Apply emits GUI success marker'
Write-Output 'PASS running BlackSignal-Setup does not block Apply'
Assert ((Get-Content (Join-Path $data 'savedgames/save.scop') -Raw) -eq 'originalSave') 'original saves copied outside game root'
Assert ((Get-FileHash (Join-Path $bin 'BlackSignal.ico')).Hash -eq $manifest.icon_sha256) 'fresh install copies verified icon'
Assert ((Get-FileHash (Join-Path $bin 'discord_game_sdk.dll')).Hash -eq $externalHash) 'external dependency copied from existing game'
Assert ((Get-Content (Join-Path $bin 'licenses/OpenAL-source-fixture.txt') -Raw) -eq 'notice/source fixture') 'copyright notice/source copied'
WriteFile (Join-Path $data 'savedgames/new.scop') 'newSave'
WriteFile (Join-Path $data 'user.ltx') 'privateChanges'
$stateBefore=(Get-FileHash (Join-Path $bin 'install-state.json')).Hash
# An older package may have listed the same dependency among bundled files.
$oldManifest=@{schema=$manifest.schema;version=$manifest.version;qa_payload=$false;files=@($manifest.files)+@($manifest.external_files)}
$oldManifest|ConvertTo-Json -Depth 5|Set-Content (Join-Path $bin 'package.json')
WriteFile (Join-Path $bin 'licenses/user-note.txt') 'preserveMe'
WriteFile (Join-Path $bin 'BlackSignal.ico') 'old-owned-icon'
InvokeFixture @fixtureOptions -Mode Apply|Out-Null
Assert ((Get-FileHash (Join-Path $bin 'BlackSignal.ico')).Hash -eq $manifest.icon_sha256) 'matching existing install refreshes verified owned icon'
Assert ((Get-Content (Join-Path $bin 'licenses/user-note.txt') -Raw) -eq 'preserveMe') 'existing unrelated license files preserved'
Assert ((Get-Content (Join-Path $data 'user.ltx') -Raw) -eq 'privateChanges') 'second Apply preserves private settings'
Assert ((Get-Content (Join-Path $data 'savedgames/new.scop') -Raw) -eq 'newSave') 'second Apply preserves new saves'
Assert ((Get-FileHash (Join-Path $bin 'install-state.json')).Hash -eq $stateBefore) 'second Apply preserves install metadata'
$launch=Join-Path $bin 'Launch-BlackSignal.ps1'
$result=(InvokeFixture @fixtureOptions -Mode Launch|Out-String)
Assert ($result.Contains('-fsltx fsgame.black-signal.ltx')) 'spaces supported by relative fsltx argument'
Write-Output 'PASS running BlackSignal-Setup does not block launcher validation'
$fixtureProcesses=@([pscustomobject]@{ProcessName='BlackSignalDX11AVX'})
Reject {InvokeFixture @fixtureOptions -Mode Launch} 'actual running engine blocks launcher' 'Close existing MO2/game'
$fixtureProcesses=@([pscustomobject]@{ProcessName='BlackSignal-Setup'})
WriteFile $mods '+Black Signal Engine QA - TEST ONLY'
Reject {InvokeFixture @fixtureOptions -Mode Launch} 'launcher rejects QA'
Reject {InvokeFixture @fixtureOptions -Mode Apply} 'repeat Apply rejects QA'
WriteFile $mods '+ordinary'
WriteFile (Join-Path $bin 'fake.dll') 'corrupt'
Reject {InvokeFixture @fixtureOptions -Mode Apply} 'damaged existing install not overwritten'
Reject {InvokeFixture @fixtureOptions -Mode Launch} 'launcher rejects binary damage'
WriteFile (Join-Path $bin 'fake.dll') 'dll'
$manifest.version='other';$manifest|ConvertTo-Json -Depth 5|Set-Content (Join-Path $pkg 'package.json')
Reject {InvokeFixture @fixtureOptions -Mode Apply} 'different version requires explicit retirement'
$manifest.version='fixture';$manifest|ConvertTo-Json -Depth 5|Set-Content (Join-Path $pkg 'package.json')
WriteFile (Join-Path $pkg 'payload/fake.dll') 'corrupt'
Reject {InvokeFixture @fixtureOptions -Mode Validate} 'package digest mismatch rejected'
WriteFile (Join-Path $pkg 'payload/fake.dll') 'dll'
$statePath=Join-Path $bin 'install-state.json';$state=Get-Content $statePath -Raw|ConvertFrom-Json;$state.appdata_dir=Join-Path $mo2 'overwrite'
$state|ConvertTo-Json -Depth 6|Set-Content $statePath
Reject {InvokeFixture @fixtureOptions -Mode Rollback} 'rollback metadata outside target rejected'
$state.appdata_dir=$data;$state|ConvertTo-Json -Depth 6|Set-Content $statePath
InvokeFixture @fixtureOptions -Mode Rollback|Out-Null
$retired=Get-ChildItem $mo2 -Directory -Filter 'BlackSignalEngine-data-retired-*'
Assert ((Get-Content (Join-Path $retired.FullName 'savedgames/new.scop') -Raw) -eq 'newSave') 'rollback retains private saves outside game root'
foreach($path in $originals.Keys){Assert ((Get-FileHash $path).Hash -eq $originals[$path]) ('original preserved: '+$path.Substring($root.Length))}
Reject {InvokeFixture -Mode Validate -PackagePath $pkg -GameRoot $game -MO2Root (Join-Path $game 'MO2')} 'nested MO2 root rejected'
Reject {InvokeFixture -Mode Validate -PackagePath $pkg -GameRoot (Join-Path $mo2 'Game') -MO2Root $mo2} 'nested game root rejected'
Reject {InvokeFixture -Mode Validate -PackagePath $pkg -GameRoot $game -MO2Root $game} 'equal roots rejected'
Write-Output "FIXTURE=$root"
