# No engine build, launch or package creation. Explicit GUID temp fixture only.
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
$fixture=Join-Path $env:TEMP ('BlackSignal-validation-'+[guid]::NewGuid().ToString('N'))
if((Split-Path $fixture -Parent) -ne [IO.Path]::GetFullPath($env:TEMP).TrimEnd('\') -or (Test-Path -LiteralPath $fixture)){throw 'Invalid fixture root'}
New-Item -ItemType Directory -Path $fixture|Out-Null
$tokens=$null;$errors=$null
$ast=[Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot 'New-SetupPayload.ps1'),[ref]$tokens,[ref]$errors)
if($errors.Count){throw 'Packager parse failed'}
foreach($name in @('Assert-NoReparse','Require-File','Hash','Read-ReleaseValidation')){
 $fn=$ast.Find({param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq $name},$true)
 if(-not $fn){throw 'Required validation function missing'}
 Invoke-Expression $fn.Extent.Text
}
function Reject($block){$failed=$false;try{&$block|Out-Null}catch{$failed=$true};if(-not $failed){throw 'Expected report rejection'}}
$hash='A'*64
$aggregate=@(0..2|ForEach-Object {$step=$_;$metrics=@{median_run_mean_frame_ms=12.0;median_run_median_frame_ms=11.0;median_run_p99_frame_ms=19.0;median_request_to_ready_ms=$(if($step){17000.0}else{$null})};@{step=$step;baseline=$metrics;candidate=$metrics}})
$r=@{schema='black-signal-native-ab-v1';status='PASS';native_optimizations_validated=$true;pairs=3;valid_pairs=3;candidate_exe_sha256=$hash;exe_sha256=$hash;control_flags=@('-bs_frame_profile');treatment_flags=@('-bs_frame_profile','-bs_ao_compute','-bs_xml_cache');native_evidence=@{xml_enabled_all_treatment=$true;ao_enabled_all_treatment=$true;neither_requested_in_control=$true;no_fallbacks=$true;same_binary_settings_seed_qa_overlay=$true};metric='rendered_engine_cadence_NOT_display_FPS';aggregate=$aggregate;paired=@(@{pair=1},@{pair=2},@{pair=3});runs=@(1,2,3,4,5,6);private_unexpected='must-not-be-exported'}
$path=Join-Path $fixture 'report.json'
function SaveReport{$r|ConvertTo-Json -Depth 12|Set-Content -LiteralPath $path -Encoding UTF8}
SaveReport
$public=Read-ReleaseValidation $path $hash
if($public.valid_pairs -ne 3 -or ($public|ConvertTo-Json -Depth 12).Contains('must-not-be-exported')){throw 'Sanitization/valid report failed'}
Reject {Read-ReleaseValidation $path ('B'*64)}
$r.valid_pairs=2;SaveReport;Reject {Read-ReleaseValidation $path $hash};$r.valid_pairs=3
$r.status='FAILED';SaveReport;Reject {Read-ReleaseValidation $path $hash};$r.status='PASS'
$r.native_evidence.no_fallbacks=$false;SaveReport;Reject {Read-ReleaseValidation $path $hash};$r.native_evidence.no_fallbacks=$true
$r.treatment_flags+=@('-bs_ao_compare');SaveReport;Reject {Read-ReleaseValidation $path $hash};$r.treatment_flags=@('-bs_frame_profile','-bs_ao_compute','-bs_xml_cache')
$r.paired=@(@{pair=1},@{pair=1},@{pair=3});SaveReport;Reject {Read-ReleaseValidation $path $hash}
Write-Output "PASS validation report gate; retained fixture: $fixture"
