param(
    [Parameter(Mandatory=$true)][string]$Work,
    [string]$Archive="",
    [string]$Engine=$env:UE59_ENGINE,
    [string]$Sdk=$env:UE_SDKS_ROOT,
    [ValidateRange(1,16)][int]$Jobs=3
)
# Run only with an archive you trust. This script executes the contents of the local source release.
$ErrorActionPreference='Stop'
$src=Split-Path -Parent $PSScriptRoot
if(!$Archive){$Archive="$src\Dist\CloudSpan-Source.zip"}
$Archive=(Resolve-Path -LiteralPath $Archive).Path
$Work=[IO.Path]::GetFullPath($Work)
if (!$Sdk -and (Test-Path "$Work\SDK\HostWin64")){$Sdk="$Work\SDK"}
$sha=(Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash.ToLowerInvariant()
if($sha -ne ((Get-Content -LiteralPath "$Archive.sha256" -First 1) -split ' ')[0]){throw 'Source digest mismatch.'}
$root=Join-Path $Work ("SourceChecks\"+[guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -Path $root -ItemType Directory | Out-Null
Write-Host "CLOUDSPAN_SOURCE_CHECK $root"
Expand-Archive -LiteralPath $Archive -DestinationPath $root
$repo="$root\CloudSpan"
$copy="$root\Run"
$index="$repo\Results\index.html"
$json="$repo\Results\Data\Summary.json"
$oldIndex=(Get-FileHash -LiteralPath $index).Hash
$oldSummary=(Get-FileHash -LiteralPath $json).Hash
foreach ($bad in 'Saved','Binaries','Intermediate','DerivedDataCache','Dist','.work'){
    if(Test-Path -LiteralPath "$repo\$bad"){throw "Unexpected build cache $bad in source."}
}
python -B -X utf8 "$repo\Tools\report.py" *> "$root\Report.log"
if ($LASTEXITCODE -ne 0 -or (Get-FileHash -LiteralPath $index).Hash -ne $oldIndex -or (Get-FileHash -LiteralPath $json).Hash -ne $oldSummary){
    throw "Offline report failed or changed. See $root\Report.log"
}
Write-Host 'Offline report and JSON reproduced byte for byte.'
python -B -X utf8 "$repo\Tools\distribute.py" station --source *> "$root\Station.log"
if ($LASTEXITCODE -ne 0){throw "Station source assembly failed. See $root\Station.log"}
$blueprintArchive="$repo\Dist\CloudSpan-BlueprintStation-Source.zip"
if(!(Test-Path -LiteralPath $blueprintArchive)){throw 'No Blueprint source archive.'}
$env:UE59_ENGINE=$Engine
$env:UE_SDKS_ROOT=$Sdk
foreach ($mode in "Build","Test"){
    $arguments=@('-NoProfile','-File',"$repo\Tools\Lab.ps1",'-Mode',$mode,'-Work',$copy,'-Jobs',$Jobs)
    if ($mode -eq 'Test'){$arguments+=@('-Extra','-SpanTune')}
    pwsh @arguments *> "$root\$mode.log"
    if ($LASTEXITCODE -ne 0){
        Get-Content "$root\$mode.log" -Tail 12
        throw "Fresh $mode failed. Read $root\$mode.log"
    }
    Write-Host "CLOUDSPAN_SOURCE_$mode OK"
}
$tests="$copy\Reports\Test"
$checks=@(Import-Csv -LiteralPath "$tests\Checks.csv")
$prior=@(Import-Csv -LiteralPath "$repo\Results\Data\Checks.csv")
if ($checks.Count -ne 168 -or $checks.Count -ne $prior.Count){throw 'Missing UE checks.'}
for ($i=0;$i -lt $checks.Count;++$i){
    if($checks[$i].pass -ne '1' -or $checks[$i].test -ne $prior[$i].test){throw "Wrong outcome or test order at $i"}
}
$results=[ordered]@{
    source_sha256=$sha
    platform="Win64 Development Editor"
    checks=$checks.Count
    report_sha256=$oldIndex.ToLowerInvariant()
    summary_sha256=$oldSummary.ToLowerInvariant()
    data_sha256=[ordered]@{}
}
foreach($file in 'Route1.csv','Route2.csv','Route3.csv','Route4.csv','Sensitivity3.csv','Sensitivity4.csv'){
    $a=(Get-FileHash -LiteralPath "$repo\Results\Data\$file").Hash
    $b=(Get-FileHash -LiteralPath "$tests\$file").Hash
    if ($a -ne $b){throw "CSV differs after clean UE build. Compare $file in $tests and $repo\Results\Data."}
    $results.data_sha256[$file]=$b.ToLowerInvariant()
    Write-Host "MATCH $file"
}
$results|ConvertTo-Json -Depth 4|Set-Content -LiteralPath "$root\SourceCheck.json" -Encoding utf8
Write-Host "CLOUDSPAN_SOURCE_OK $root\SourceCheck.json"
exit 0
