param(
    [Parameter(Mandatory=$true)][string]$PayloadZip,
    [string]$OutputExe
)
$ErrorActionPreference='Stop'
if(-not $OutputExe){$OutputExe=Join-Path $PSScriptRoot 'build/BlackSignal-Setup-0.4.exe'}
$csc=Join-Path $env:WINDIR 'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
if(-not (Test-Path -LiteralPath $csc -PathType Leaf)){throw 'Installed .NET Framework 4.x csc.exe was not found. No downloads are attempted.'}
$payload=(Resolve-Path -LiteralPath $PayloadZip).Path
if(-not (Test-Path -LiteralPath $payload -PathType Leaf)){throw 'Payload ZIP is not a file'}
$destination=[IO.Path]::GetFullPath($OutputExe)
if($destination -eq $payload){throw 'Output cannot replace the payload'}
$buildDir=Split-Path -Parent $destination
$null=New-Item -ItemType Directory -Path $buildDir -Force
$hash=(Get-FileHash -LiteralPath $payload -Algorithm SHA256).Hash.ToLowerInvariant()
$generated=Join-Path $buildDir 'BuildInfo.cs'
$utf8=New-Object Text.UTF8Encoding($true)
[IO.File]::WriteAllText($generated,('namespace BlackSignalSetup { internal static class BuildInfo { internal const string PayloadSha256 = "'+$hash+'"; } }'),$utf8)
$manifest=Join-Path $buildDir 'Setup.manifest'
$manifestText=@'
<?xml version="1.0" encoding="utf-8"?>
<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">
  <assemblyIdentity version="0.4.0.0" name="BlackSignal.Setup"/>
  <trustInfo xmlns="urn:schemas-microsoft-com:asm.v3"><security><requestedPrivileges><requestedExecutionLevel level="asInvoker" uiAccess="false"/></requestedPrivileges></security></trustInfo>
  <compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1"><application><supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"/></application></compatibility>
</assembly>
'@
[IO.File]::WriteAllText($manifest,$manifestText,$utf8)
$brandIcon=Join-Path $PSScriptRoot 'branding/BlackSignal.ico'
if(-not (Test-Path -LiteralPath $brandIcon -PathType Leaf)){throw 'Branding icon is missing; generate branding first'}
$framework=Split-Path -Parent $csc
$lines=@('/nologo','/target:winexe','/platform:x64','/optimize+','/warn:4','/warnaserror+','/codepage:65001','/utf8output',('/out:"'+$destination+'"'),('/win32manifest:"'+$manifest+'"'),('/resource:"'+$payload+'",BlackSignal.Payload.zip'))
$lines+=('/win32icon:"'+$brandIcon+'"')
$lines+=('/resource:"'+$brandIcon+'",BlackSignal.Icon.ico')
foreach($reference in @('System.dll','System.Core.dll','System.Drawing.dll','System.Windows.Forms.dll','System.IO.Compression.dll','System.IO.Compression.FileSystem.dll')){
    $lines+=('/reference:"'+(Join-Path $framework $reference)+'"')
}
$lines+=('"'+(Join-Path $PSScriptRoot 'Setup.cs')+'"')
$lines+=('"'+$generated+'"')
$response=Join-Path $buildDir 'Setup.rsp'
[IO.File]::WriteAllLines($response,$lines,$utf8)
& $csc ('@'+$response)
if($LASTEXITCODE -ne 0){throw "C# compiler failed with exit $LASTEXITCODE"}
[pscustomobject]@{OutputExe=$destination;PayloadSha256=$hash;ExeSha256=(Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash;Resource='BlackSignal.Payload.zip';Runtime='.NET Framework 4.8, Windows 10/11 x64';Installed=$false} | ConvertTo-Json
