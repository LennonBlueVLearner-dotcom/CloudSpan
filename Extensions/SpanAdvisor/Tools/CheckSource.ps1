param(
    [Parameter(Mandatory=$true)][string]$Work,
    [string]$Archive="",
    [string]$Engine=$env:UE59_ENGINE,
    [int]$Jobs=2,
    [switch]$RepeatDense
)
$ErrorActionPreference="Stop"
$Work=[IO.Path]::GetFullPath($Work)
$homeDir=Join-Path $Work 'Advisor'
if(!$Archive){$Archive=Join-Path $PSScriptRoot '../../../Dist/CloudSpan-Advisor-Source.zip'}
$archiveFile=(Resolve-Path -LiteralPath $Archive).Path
$sha=(Get-FileHash -LiteralPath $archiveFile).Hash.ToLowerInvariant()
if($sha -ne ((Get-Content -LiteralPath "$archiveFile.sha256" -First 1) -split ' ')[0]){throw 'Source archive digest mismatch.'}
$check=Join-Path $homeDir ('SourceTests\'+[guid]::NewGuid().ToString('N').Substring(0,8))
Expand-Archive -LiteralPath $archiveFile -DestinationPath $check
$project=Join-Path $check 'CloudSpan-Advisor'
Write-Host "SOURCE_TEST $check"
if(Test-Path -LiteralPath "$project\Binaries"){throw 'Unexpected Binaries directory'}
if(Test-Path -LiteralPath "$project\Intermediate"){throw 'Unexpected Intermediate directory'}
$sourceFiles=0
foreach($part in 'Config','Content','Source','Plugins','Foley'){
    foreach($file in (Get-ChildItem -LiteralPath "$project\$part" -Recurse -File)){
        $rel=[IO.Path]::GetRelativePath($project,$file.FullName)
        $inputFile=Join-Path "$homeDir\Edition" $rel
        $actual=Join-Path "$homeDir\Lab" $rel
        $shaEntry=(Get-FileHash -LiteralPath $file.FullName).Hash
        if($shaEntry -ne (Get-FileHash -LiteralPath $inputFile).Hash){throw "Changed source input $rel"}
        if($shaEntry -ne (Get-FileHash -LiteralPath $actual).Hash){
            # A first cook may append AndroidFileServerEditor local settings. Only compare
            # the original section prefix in that case, and never redistribute the local block.
            if($rel -ne 'Config\DefaultEngine.ini'){throw "Changed build input $rel"}
            $block='[/Script/AndroidFileServerEditor.AndroidFileServerRuntimeSettings]'
            $compiled=[IO.File]::ReadAllText($actual).Replace([string][char]13,'')
            $clean=[IO.File]::ReadAllText($file.FullName).Replace([string][char]13,'').TrimEnd()
            if(!$compiled.Contains($block) -or $clean.Contains($block) -or
               $compiled.Substring(0,$compiled.IndexOf($block)).TrimEnd() -cne $clean -or
               $compiled.Substring($compiled.IndexOf($block)+$block.Length) -match '(?m)^\['){throw 'Unexpected engine config drift'}
        }
        ++$sourceFiles
    }
}
$env:UE_SDKS_ROOT=if(Test-Path -LiteralPath "$Work\SDK\HostWin64"){"$Work\SDK"}else{$env:UE_SDKS_ROOT}
foreach ($mode in 'Build','AdvisorAudit'){
    & "$project\Tools\Lab.ps1" -Mode $mode -Jobs $Jobs -Engine $Engine *> "$check\$mode.log"
    if($LASTEXITCODE){Get-Content -LiteralPath "$check\$mode.log" -Tail 14;throw "Check $check"}
    Get-Content -LiteralPath "$check\$mode.log" -Tail 3
}
$report="$project\.work\Reports\AdvisorAudit"
foreach($name in 'Advice.csv','Audit.txt'){
    if ((Get-FileHash -LiteralPath "$report\$name").Hash -ne (Get-FileHash -LiteralPath "$project\Results\$name").Hash){throw "Result mismatch $name"}
}
$proof=[ordered]@{source_sha256=$sha;matching_source_files=$sourceFiles;record=(Get-Content "$report\Audit.txt" -Tail 1);advice_sha256=(Get-FileHash "$report\Advice.csv").Hash;dense=$false}
if($RepeatDense){
    & python -B -X utf8 "$project\Tools\validate.py" --jobs $Jobs --input "$report\Advice.csv" --out $report *> "$check\Dense.log"
    if($LASTEXITCODE){Get-Content "$check\Dense.log" -Tail 6;throw 'Independent validation failed'}
    & python -B -X utf8 "$project\Tools\check_locks.py" --data $report
    if($LASTEXITCODE){throw 'Independent material locks failed'}
    foreach($name in 'Refined.csv','Independent.json','MaterialLocks.json'){
        if((Get-FileHash -LiteralPath "$report\$name").Hash -ne (Get-FileHash -LiteralPath "$project\Results\$name").Hash){throw "Independent result mismatch $name"}
    }
    $proof.dense=$true
}
$proof | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath "$check\SourceCheck.json" -Encoding utf8
Get-Content "$check\SourceCheck.json"
