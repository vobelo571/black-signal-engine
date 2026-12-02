param(
    [Parameter(Mandatory=$true)][string]$EngineExe,
    [Parameter(Mandatory=$true)][string]$OutputZip,
    [string]$SdkDir,
    [ValidatePattern('^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$')][string]$Version='0.5.0-preview.1',
    [ValidatePattern('^v[A-Za-z0-9][A-Za-z0-9._-]{0,63}$')][string]$SourceTag,
    [string]$ValidationReport
)
$ErrorActionPreference='Stop'
if(-not $SourceTag){$SourceTag='v'+$Version}
if($SourceTag -cne ('v'+$Version)){throw 'SourceTag must match v<Version>'}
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
foreach($name in @('Install-Engine.ps1','Launch-Engine.ps1','Update-Engine.ps1')){Require-File (Join-Path $PSScriptRoot $name)}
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
function Read-ReleaseValidation([string]$Path,[string]$ExpectedEngineHash) {
    Require-File $Path
    $r=Get-Content -LiteralPath $Path -Raw -Encoding UTF8|ConvertFrom-Json
    if($r.schema -cne 'black-signal-native-ab-v1' -or $r.status -cne 'PASS' -or $r.native_optimizations_validated -ne $true -or $r.valid_pairs -lt 3 -or $r.valid_pairs -ne $r.pairs -or $r.candidate_exe_sha256 -ine $ExpectedEngineHash -or $r.exe_sha256 -ine $ExpectedEngineHash){throw 'Validation report does not approve this exact binary and at least three native pairs'}
    if(@($r.paired).Count -ne $r.valid_pairs -or @($r.runs).Count -ne (2*$r.valid_pairs) -or @($r.paired|Group-Object pair|Where-Object Count -ne 1).Count){throw 'Validation pair/run counts are inconsistent'}
    $required=@('-bs_ao_compute','-bs_xml_cache')
    $control=@($r.control_flags|Sort-Object -Unique);$treatment=@($r.treatment_flags|Sort-Object -Unique)
    foreach($flag in @($control)+@($treatment)){if($flag -notmatch '^-[a-z0-9_]+$'){throw 'Invalid validation flags'}}
    foreach($flag in $required){if($flag -in $control -or $flag -notin $treatment){throw 'Validation optimization flags mismatch'}}
    if((@($treatment|Where-Object {$_ -notin $required}) -join '|') -cne ($control -join '|') -or '-bs_ao_compare' -in $treatment -or '-bs_script_cache' -in $treatment){throw 'Validation includes different/confounding launch flags'}
    foreach($field in @('xml_enabled_all_treatment','ao_enabled_all_treatment','neither_requested_in_control','no_fallbacks','same_binary_settings_seed_qa_overlay')){if($r.native_evidence.$field -ne $true){throw 'Native validation evidence is incomplete'}}
    if($r.metric -cne 'rendered_engine_cadence_NOT_display_FPS' -or @($r.aggregate).Count -ne 3){throw 'Unexpected validation metric/windows'}
    $aggregate=@()
    foreach($step in 0..2){
        $items=@($r.aggregate|Where-Object step -eq $step)
        if($items.Count -ne 1){throw 'Missing or duplicate validation step'}
        $row=[ordered]@{step=$step}
        foreach($variant in @('baseline','candidate')){
            $metrics=[ordered]@{}
            foreach($key in @('median_run_mean_frame_ms','median_run_median_frame_ms','median_run_p99_frame_ms','median_request_to_ready_ms')){
                $value=$items[0].$variant.$key
                if($key -eq 'median_request_to_ready_ms' -and $step -eq 0){$metrics[$key]=$null;continue}
                if($null -eq $value -or $value -is [string] -or [double]::IsNaN([double]$value) -or [double]::IsInfinity([double]$value) -or [double]$value -le 0){throw 'Invalid validation timing'}
                $metrics[$key]=[double]$value
            }
            $row[$variant]=$metrics
        }
        $aggregate+=$row
    }
    # Whitelist public fields; never package arbitrary paths, log text or user metadata.
    return [ordered]@{schema='black-signal-release-validation-v1';source_schema=$r.schema;source_report_sha256=(Hash $Path);status='PASS';candidate_exe_sha256=$ExpectedEngineHash;valid_pairs=[int]$r.valid_pairs;control_flags=$control;treatment_flags=$treatment;metric=$r.metric;aggregate=$aggregate;limitations=@('Same binary, paired scripted route; not a universal performance guarantee.','Rendered engine cadence is not GPU Present/display FPS.','XML and AO optimizations were tested together; their effects are not separated.','Live AI and shader-cache state can affect timings.')}
}
$engineHash=Hash $exe
$validation=$null
if($ValidationReport){$validation=Read-ReleaseValidation $ValidationReport $engineHash}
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
foreach($name in @('Install-Engine.ps1','Launch-Engine.ps1','Update-Engine.ps1')){Copy-Item -LiteralPath (Join-Path $PSScriptRoot $name) -Destination (Join-Path $stage $name)}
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
    project='Black Signal Engine';version=$Version;installer_release=$Version;native_banner_version='0.4-dev'
    upstream='https://github.com/themrdemonized/xray-monolith';upstream_commit=$upstream
    source_repository='https://github.com/vobelo571/black-signal-engine';source_tag=$SourceTag;source_tag_url=('https://github.com/vobelo571/black-signal-engine/tree/'+$SourceTag)
    configuration='DX11-AVX|x64';toolset='v145';binary_sha256=$engineHash
    experimental=$true;full_transition_speedup_demonstrated=$false;fps_gain_demonstrated=$false
    provenance_note='Caller-supplied prebuilt executable; packager computes its hash and does not attest its source provenance.'
}
if($validation){
    $manifest.native_ab_validated=$true
    $manifest.default_launch_flags=@('-bs_xml_cache','-bs_ao_compute')
    $validationText=($validation|ConvertTo-Json -Depth 10)+"`n"
    Write-Utf8 (Join-Path $stage 'VALIDATION.json') $validationText
    $manifest.validation_report='VALIDATION.json'
    $manifest.validation_report_sha256=Hash (Join-Path $stage 'VALIDATION.json')
    $build.validation_report='VALIDATION.json'
    $build.validation_report_sha256=Hash (Join-Path $stage 'VALIDATION.json')
    $build.validated_pairs=$validation.valid_pairs
    $build.validation_source_report_sha256=$validation.source_report_sha256
}
Write-Utf8 (Join-Path $stage 'package.json') (($manifest | ConvertTo-Json -Depth 8)+"`n")
Write-Utf8 (Join-Path $stage 'BUILD.json') (($build | ConvertTo-Json -Depth 8)+"`n")
$readme=@'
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
Performance results depend on the scene and settings; display FPS is not measured by this package.
'@
$readme+="`r`nRelease: $Version; source tag: $SourceTag. Native measured binary banner: 0.4-dev.`r`n"
if($validation){$readme+="Native XML cache and compatible AO compute are enabled by default after $($validation.valid_pairs) validated same-binary pairs. See VALIDATION.json for measured engine intervals and loading durations; these are not display FPS.`r`n"}
else {$readme+="No validated native comparison report was supplied. Optimization defaults remain off.`r`n"}
Write-Utf8 (Join-Path $stage 'README.txt') $readme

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
