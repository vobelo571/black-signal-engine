param(
    [Parameter(Mandatory=$true)][string]$EngineExe,
    [Parameter(Mandatory=$true)][string]$OutputZip,
    [string]$SdkDir,
    [ValidatePattern('^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$')][string]$Version='0.4-dev'
)
$ErrorActionPreference='Stop'
if(-not $SdkDir){$SdkDir=Join-Path $PSScriptRoot '../sdk/binaries'}
Set-StrictMode -Version Latest

function Assert-NoReparse([string]$Path) {
    $current=[IO.Path]::GetFullPath($Path)
    while($current) {
        if((Test-Path -LiteralPath $current) -and ((Get-Item -LiteralPath $current -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Redirected path rejected: $current"
        }
        $parent=[IO.Directory]::GetParent($current)
        $current=if($parent){$parent.FullName}else{$null}
    }
}
function Require-File([string]$Path) {
    Assert-NoReparse $Path
    if(-not(Test-Path -LiteralPath $Path -PathType Leaf)){throw "Required file missing: $Path"}
}
function Hash([string]$Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash }
function Write-Utf8([string]$Path,[string]$Text) {
    if(Test-Path -LiteralPath $Path){throw "Refusing to overwrite: $Path"}
    [IO.File]::WriteAllText($Path,$Text,[Text.UTF8Encoding]::new($false))
}

$exe=[IO.Path]::GetFullPath($EngineExe)
$sdk=[IO.Path]::GetFullPath($SdkDir)
$zip=[IO.Path]::GetFullPath($OutputZip)
if([IO.Path]::GetExtension($zip) -ine '.zip'){throw 'OutputZip must end with .zip'}
Assert-NoReparse $zip
if(Test-Path -LiteralPath $zip){throw 'OutputZip already exists; choose a new output file'}
$outputParent=Split-Path $zip -Parent
if(-not(Test-Path -LiteralPath $outputParent -PathType Container)){throw 'OutputZip parent directory must already exist'}
Require-File $exe
if([IO.Path]::GetExtension($exe) -ine '.exe'){throw 'EngineExe must be a prebuilt engine .exe'}
$sourceRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$license=Join-Path $sourceRoot 'License.txt'
$notices=Join-Path $PSScriptRoot 'third-party-notices'
Require-File $license
$icon=Join-Path $PSScriptRoot 'branding/BlackSignal.ico'
Require-File $icon
foreach($name in @('Install-Engine.ps1','Launch-Engine.ps1')){Require-File (Join-Path $PSScriptRoot $name)}
Assert-NoReparse $notices
if(-not(Test-Path -LiteralPath $notices -PathType Container)){throw 'Installer third-party-notices directory missing'}
$noticeItems=@(Get-ChildItem -LiteralPath $notices -Recurse -Force)
foreach($item in $noticeItems){if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Redirected notice entry rejected'}}
foreach($name in @('ICU-65.1-LICENSE.txt','TBB-2020.0-LICENSE.txt','OpenAL-Soft-1.19.1-COPYING.txt','openal-soft-1.19.1-source.tar.bz2','OPENAL-SOURCE.txt','upstream/INDEX.json')){
    Require-File (Join-Path $notices $name)
}
if((Hash (Join-Path $notices 'openal-soft-1.19.1-source.tar.bz2')) -ne '5C2F87FF5188B95E0DC4769719A9D89CE435B8322B4478B95DD4B427FE84B2E9'){
    throw 'OpenAL corresponding-source archive hash differs'
}
$dependencies=[ordered]@{
    'icudt65.dll'='40CBF615B25A4275FBEA640BC05AEF8086385E2794AFE3C57AAED9077481CA1B'
    'icuuc65.dll'='0E3BFA71EEC8D4419AB15E828D222B98046A8310E5BB85141571493318016DBB'
    'soft_oal.dll'='14256D3228DFA3AF57011C723DA1768575E013D126C5EF5C428ECAEE1079E836'
    'tbb.dll'='325F009B65CB1AF24FB0A31753712989EE6E836B9BA0F5185FDA3EAAD0AB5A5F'
}
foreach($entry in $dependencies.GetEnumerator()) {
    $path=Join-Path $sdk $entry.Key
    Require-File $path
    if((Hash $path) -ne $entry.Value){throw "SDK dependency does not match the reviewed build: $($entry.Key)"}
}
$engineHash=Hash $exe
$upstream='707ca7680f38ef7aba11b311946ccd39de1f797a'
$stage=Join-Path $outputParent ('.black-signal-payload-'+[guid]::NewGuid().ToString('N'))
if(Test-Path -LiteralPath $stage){throw 'Unexpected staging collision'}
New-Item -ItemType Directory -Path $stage | Out-Null
# Staging is deliberately kept, including on failure. Never delete caller paths.
Write-Output "Staging retained at: $stage"
$payload=Join-Path $stage 'payload'
New-Item -ItemType Directory -Path $payload | Out-Null
Copy-Item -LiteralPath $exe -Destination (Join-Path $payload 'BlackSignalDX11AVX.exe')
if((Hash (Join-Path $payload 'BlackSignalDX11AVX.exe')) -ne $engineHash){throw 'Engine changed while copying'}
foreach($entry in $dependencies.GetEnumerator()) {
    $target=Join-Path $payload $entry.Key
    Copy-Item -LiteralPath (Join-Path $sdk $entry.Key) -Destination $target
    if((Hash $target) -ne $entry.Value){throw 'Dependency changed while copying'}
}
foreach($name in @('Install-Engine.ps1','Launch-Engine.ps1')){Copy-Item -LiteralPath (Join-Path $PSScriptRoot $name) -Destination (Join-Path $stage $name)}
Copy-Item -LiteralPath $license -Destination (Join-Path $stage 'License.txt')
Copy-Item -LiteralPath $icon -Destination (Join-Path $stage 'BlackSignal.ico')
foreach($item in $noticeItems | Where-Object {-not $_.PSIsContainer}) {
    $relative=$item.FullName.Substring($notices.Length+1)
    $target=Join-Path (Join-Path $stage 'third-party-notices') $relative
    New-Item -ItemType Directory -Path (Split-Path $target -Parent) -Force | Out-Null
    Copy-Item -LiteralPath $item.FullName -Destination $target
}
$files=@(Get-ChildItem -LiteralPath $payload -File | Sort-Object Name | ForEach-Object {
    [ordered]@{name=$_.Name;sha256=(Hash $_.FullName);bytes=$_.Length}
})
$manifest=[ordered]@{
    schema='black-signal-portable-package-v1';version=$Version;upstream_commit=$upstream;experimental=$true
    files=$files;qa_payload=$false;icon_sha256=(Hash $icon)
    external_files=@([ordered]@{name='discord_game_sdk.dll';sha256='FCF6A965FA6E85D816FD0D128619DD62F0FD11B0F2F2169A8C861EF60F336E67';bytes=3876152;source='game_bin'})
}
$build=[ordered]@{
    project='Black Signal Engine';version=$Version;installer_release='0.4.0-preview.1'
    upstream='https://github.com/themrdemonized/xray-monolith';upstream_commit=$upstream
    source_repository='https://github.com/vobelo571/black-signal-engine';source_tag='v0.4.0-preview.1'
    configuration='DX11-AVX|x64';toolset='v145';binary_sha256=$engineHash
    experimental=$true;full_transition_speedup_demonstrated=$false;fps_gain_demonstrated=$false
    provenance_note='Caller-supplied prebuilt executable; packager computes its hash and does not attest its source provenance.'
}
Write-Utf8 (Join-Path $stage 'package.json') (($manifest | ConvertTo-Json -Depth 8)+"`n")
Write-Utf8 (Join-Path $stage 'BUILD.json') (($build | ConvertTo-Json -Depth 8)+"`n")
Write-Utf8 (Join-Path $stage 'README.txt') @'
Black Signal Engine experimental package. Requires existing Anomaly/G.A.M.M.A.
Windows 10/11 x64, AVX CPU, DX11. The native engine installer leaves current
foliage/shaders untouched. No game assets, saves or QA scripts are included.
Discord Game SDK is not bundled/downloaded: installation copies the exact
hash-matched DLL from the existing game's bin directory.
Validate before applying:
  powershell -File .\Install-Engine.ps1 -GameRoot <game-folder> -MO2Root <mo2-folder>
Apply explicitly with -Mode Apply. Normal engine and original saves are preserved.
Read License.txt and third-party-notices. No commercial use under upstream license.
OpenAL corresponding source is supplied inside third-party-notices.
No full transition speedup or FPS gain has been demonstrated for version 0.4.
'@

Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
# CreateNew rejects races with a newly appearing output. Stable ordering/timestamps
# keep archive metadata independent of local paths and the staging directory name.
$stream=[IO.File]::Open($zip,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
$archive=$null
try {
    $archive=[IO.Compression.ZipArchive]::new($stream,[IO.Compression.ZipArchiveMode]::Create,$true)
    foreach($file in Get-ChildItem -LiteralPath $stage -Recurse -File | Sort-Object FullName) {
        $relative=$file.FullName.Substring($stage.Length+1).Replace('\','/')
        $entry=$archive.CreateEntry($relative,[IO.Compression.CompressionLevel]::Optimal)
        $entry.LastWriteTime=[DateTimeOffset]::new(1980,1,1,0,0,0,[TimeSpan]::Zero)
        $input=[IO.File]::OpenRead($file.FullName)
        $output=$entry.Open()
        try {$input.CopyTo($output)} finally {$output.Dispose();$input.Dispose()}
    }
} finally {
    if($archive){$archive.Dispose()}
    $stream.Dispose()
}
[ordered]@{output_zip=$zip;sha256=(Hash $zip);staging_directory=$stage;engine_sha256=$engineHash;packaged_binaries=$files.Count} | ConvertTo-Json
