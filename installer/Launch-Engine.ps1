param([switch]$Execute,[switch]$ScriptCache,[switch]$LoadProfile)
$ErrorActionPreference='Stop'
[Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
$OutputEncoding=[Text.UTF8Encoding]::new($false)
$state=Get-Content -LiteralPath (Join-Path $PSScriptRoot 'install-state.json') -Raw -Encoding UTF8 | ConvertFrom-Json
if ($state.status -ne 'installed' -or [IO.Path]::GetFullPath($PSScriptRoot) -ne $state.binary_dir) { throw 'Installation state/path mismatch' }
if ($state.schema -ne 'black-signal-install-v1' -or $state.profile -ne 'G.A.M.M.A' -or $state.appdata_dir -ne (Join-Path $state.mo2_root 'BlackSignalEngine-data') -or $state.binary_dir -ne (Join-Path $state.game_root 'bin-blacksignal')) { throw 'Unexpected installation roots/profile' }
if ($state.appdata_dir.StartsWith($state.game_root+'\',[StringComparison]::OrdinalIgnoreCase)) { throw 'Private data must be outside game root' }
foreach($directory in @($PSScriptRoot,$state.appdata_dir,$state.mo2_root)) { if (-not(Test-Path -LiteralPath $directory -PathType Container) -or ((Get-Item -LiteralPath $directory).Attributes -band [IO.FileAttributes]::ReparsePoint)) {throw 'Missing or redirected installation directory'} }
$package=Get-Content -LiteralPath (Join-Path $PSScriptRoot 'package.json') -Raw -Encoding UTF8 | ConvertFrom-Json
if($package.schema -ne 'black-signal-portable-package-v1' -or $package.qa_payload -or $package.version -ne $state.version -or @($package.files|Where-Object name -eq 'BlackSignalDX11AVX.exe').Count -ne 1){throw 'Invalid installed package manifest'}
$runtimeFiles=@($package.files)
if($package.PSObject.Properties['external_files']){$runtimeFiles+=@($package.external_files)}
if(@($runtimeFiles|Group-Object name|Where-Object Count -gt 1).Count){throw 'Duplicate runtime dependency filename'}
foreach($file in $runtimeFiles) {
    if ($file.name -notmatch '^[A-Za-z0-9_.-]+\.(exe|dll)$') { throw 'Unexpected payload filename' }
    if ((Get-FileHash -LiteralPath (Join-Path $PSScriptRoot $file.name)).Hash -ne $file.sha256) { throw 'Installed binary or DLL changed' }
}
$fs=Join-Path $PSScriptRoot 'fsgame.black-signal.ltx'
if ((Get-FileHash -LiteralPath $fs).Hash -ne $state.fsltx_sha256) { throw 'Writable appdata isolation configuration changed' }
$modlist=Join-Path $state.mo2_root ('profiles\'+$state.profile+'\modlist.txt')
if ((Get-Content -LiteralPath $modlist) -match '^\+Black Signal Engine QA - TEST ONLY$') { throw 'QA overlay must not be enabled in the play profile' }
$ini=Get-Content -LiteralPath (Join-Path $state.mo2_root 'ModOrganizer.ini') -Raw -Encoding UTF8
$configured=[regex]::Match($ini,'(?m)^gamePath=@ByteArray\(([^\r\n]+)\)').Groups[1].Value.Replace('\\','\')
if (-not $configured -or [IO.Path]::GetFullPath($configured).TrimEnd('\') -ne $state.game_root) { throw 'MO2 now targets a different game; inspect configuration before launch' }
if (Get-Process | Where-Object { $_.ProcessName -match '^(Anomaly|BlackSignalDX|BlackSignal_(?:baseline|candidate)|ModOrganizer$|XR_3DA$)' }) { throw 'Close existing MO2/game before standalone launch' }
$flags='-fsltx fsgame.black-signal.ltx'
if ($package.PSObject.Properties['default_launch_flags']) {
    if (-not $package.PSObject.Properties['native_ab_validated'] -or $package.native_ab_validated -ne $true) { throw 'Optimized defaults require a validated release manifest' }
    foreach($flag in @($package.default_launch_flags)) {
        if($flag -notin @('-bs_xml_cache','-bs_ao_compute')) { throw 'Unsupported default engine flag' }
        $flags+=' '+$flag
    }
}
if ($ScriptCache) { $flags+=' -bs_script_cache' }
if ($LoadProfile) { $flags+=' -bs_load_profile' }
$exe=Join-Path $PSScriptRoot 'BlackSignalDX11AVX.exe'
$arguments='-p "'+$state.profile+'" run -c "'+$PSScriptRoot+'" -a "'+$flags+'" "'+$exe+'"'
[pscustomobject]@{Profile=$state.profile;Exe=$exe;PrivateSaves=(Join-Path $state.appdata_dir 'savedgames');Arguments=$arguments;Execute=[bool]$Execute} | Format-List
if ($Execute) { Start-Process -FilePath (Join-Path $state.mo2_root 'ModOrganizer.exe') -ArgumentList $arguments -WorkingDirectory $state.mo2_root -WindowStyle Hidden }
