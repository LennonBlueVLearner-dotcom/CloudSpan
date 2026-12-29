param(
    [Parameter(Mandatory=$true)][string]$Work,
    [string]$Release="",
    [switch]$SkipLaunch,
    [switch]$LaunchOnly
)
$ErrorActionPreference="Stop"
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot "../../.."))
$homeDir=Join-Path ([IO.Path]::GetFullPath($Work)) "Advisor"
if(!$Release){$Release="$homeDir\Release"}
$archive="$Release\CloudSpan-Advisor-Win64.zip"
$hash=(Get-FileHash -LiteralPath $archive).Hash.ToLowerInvariant()
if ($hash -ne ((Get-Content -LiteralPath "$archive.sha256" -First 1) -split ' ')[0]) {throw "Archive digest mismatch"}
$game="$Release\CloudSpan-Advisor"
$bin="$game\CloudSpan\Binaries\Win64"
$exe="$bin\CloudSpan.exe"
$out=Join-Path $homeDir ("Replays\"+[guid]::NewGuid().ToString("N").Substring(0,8))
New-Item -ItemType Directory -Path $out | Out-Null
Write-Host "CHECK_DIR $out"
$summary=[ordered]@{
    archive_sha256=$hash
    configuration='Win64 Development'
    exe_sha256=(Get-FileHash -LiteralPath $exe).Hash.ToLowerInvariant()
    checks=[ordered]@{}
    identical=@()
    launch=@()
}
function Invoke-SpanReplay([string]$Name,[string[]]$Flags){
    $start=[System.Diagnostics.ProcessStartInfo]::new()
    $start.FileName=$exe
    $start.WorkingDirectory=$bin
    $start.UseShellExecute=$false
    $start.WindowStyle=[System.Diagnostics.ProcessWindowStyle]::Hidden
    $start.CreateNoWindow=$true
    foreach($arg in $Flags+@('-SpanFresh','-d3d11','-RenderOffscreen','-unattended','-NoSound','-NoCrashDialog','-NoSteam','-NoScreenMessages','-NoVSync','-NoSplash','-benchmark','-fps=60','-ForceRes',"-abslog=$out\$Name.log")){
        $start.ArgumentList.Add($arg)
    }
    $p=[System.Diagnostics.Process]::Start($start)
    try{$p.WaitForExit();$code=$p.ExitCode}finally{$p.Dispose()}
    $log=[IO.File]::ReadAllText("$out\$Name.log")
    if($code -ne 0 -or $log -match "CLOUDSPAN_FAIL|CLOUDSPAN_ACTION_FAIL|Fatal error:|Could not find Glyph Index|Failed to compile Material /Game/|Command not recognized|LogTemp: Error:"){
        throw "$Name in $out failed with $code"
    }
    return $log
}
function Compare-SpanCsv([string]$Current,[string]$Expected){
    if((Get-FileHash -LiteralPath $Current).Hash -ne (Get-FileHash -LiteralPath $Expected).Hash){throw "Differences in $Current"}
    $summary.identical+=([IO.Path]::GetFileName($Expected))
}
if(!$LaunchOnly){
    foreach($mode in 'AdvisorAudit','AdvisorTest','Test','InputTest','WalkTest','TrailTest'){
        $trial="$out\$mode"
        $flags=@("-SpanRun=$mode","-SpanOut=$trial",'-windowed','-ResX=1600','-ResY=900')
        if($mode -eq 'Test'){$flags+='-SpanTune'}
        $log=Invoke-SpanReplay $mode $flags
        if(!$log.Contains("CLOUDSPAN_PASS $mode")){throw "Missing completion message in $mode"}
        $expected=@{Test=168;InputTest=162;WalkTest=26;TrailTest=6;AdvisorAudit=128;AdvisorTest=40}
        if($mode -eq 'AdvisorAudit'){
            $checks=@(Get-Content -LiteralPath "$trial\Audit.txt"|Where-Object {$_ -match '^(PASS|FAIL)'})
            $bad=@($checks|Where-Object {$_ -notmatch '^PASS'})
            $ref=@(Import-Csv -LiteralPath "$PSScriptRoot\..\Results\Advice.csv")
            $live=@(Import-Csv -LiteralPath "$trial\Advice.csv")
            $maxDelta=0.0
            $changed=0
            if($live.Count -ne 928 -or $ref.Count -ne 928){throw 'Missing deck schedules'}
            $cols=@('stage','reference','mask','cost','budget','within','pass','critical','case','choices','rank')
            for($index=0;$index -lt $live.Count;++$index){
                foreach($k in $cols){
                    if($ref[$index].$k -cne $live[$index].$k){throw "Changed decision in row $index field $k"}
                }
                $delta=[Math]::Abs([double]$ref[$index].peak-[double]$live[$index].peak)
                if(![double]::IsFinite($delta) -or $delta -gt 1e-11){throw "Peak diverged at $index"}
                $maxDelta=[Math]::Max($delta,$maxDelta)
                if($delta -ne 0){++$changed}
            }
            $summary.advice=[ordered]@{rows=$live.Count;discrete_columns=$cols.Count;peak_differences=$changed;maximum_peak_delta=$maxDelta}
            if(!(Select-String -LiteralPath "$trial\Audit.txt" -SimpleMatch 'failures=0 masks=928' -Quiet)){throw 'Incomplete material search'}
        }elseif($mode -in 'Test','WalkTest'){
            $file=if($mode -eq 'Test'){'Checks.csv'}else{'WalkChecks.csv'}
            $checks=@(Import-Csv -LiteralPath "$trial\$file")
            $bad=@($checks|Where-Object pass -ne '1')
        }else{
            $checks=@(Get-Content -LiteralPath "$trial\Events.csv"|Where-Object {$_ -match '^\d+,check,'})
            $bad=@($checks|Where-Object {$_ -notmatch ',1$'})
        }
        if($checks.Count -ne $expected[$mode] -or $bad.Count){$bad | Select-Object -First 2;throw "$mode has $($checks.Count) results, $($bad.Count) failures"}
        $summary.checks[$mode]=$checks.Count
        switch($mode){
            'AdvisorTest' {
                if(@(Get-ChildItem -LiteralPath $trial -Filter '*.png' | Where-Object Length -gt 4096).Count -ne 10){throw "Missing screen"}
                if(!$log.Contains('CLOUDSPAN_DELIVERY stage=4 actual=0.99630046 forecast=0.99630046 spent=130')){throw 'Delivery mismatch'}
            }
            'Test' {foreach($name in 'Route1.csv','Route2.csv','Route3.csv','Route4.csv','Sensitivity3.csv','Sensitivity4.csv'){Compare-SpanCsv "$trial\$name" "$root\Results\Data\$name"}}
            'InputTest' {foreach($name in 'Joints.csv','Designs.csv','Crossings.csv'){Compare-SpanCsv "$trial\$name" "$root\Results\Data\$name"}}
            'WalkTest' {if(@(Import-Csv -LiteralPath "$trial\CollisionTrace.csv").Count -ne 280){throw 'Truncated walker trace'}}
            'TrailTest' {if(@(Import-Csv -LiteralPath "$trial\Trail.csv").Count -ne 856){throw 'Truncated trial trace'}}
        }
        Write-Host "PASS $mode $($checks.Count)"
    }
}
if(!$SkipLaunch){
    foreach($name in 'Advisor','Compare'){
        $launcher=Get-Content -LiteralPath "$game\$name.cmd" -Raw
        if($launcher -notmatch '(?i)CloudSpan.exe" (.+)'){throw 'Bad launcher'}
        $flags=@($Matches[1].Trim().Split(' ',[StringSplitOptions]::RemoveEmptyEntries))
        $shot=("$out\$name.png").Replace('\','/')
        $flags+=@('-benchmarkseconds=15',('-ExecCmds='+('DEFER '*820)+"shot filename=$shot -nosuffix"))
        $log=Invoke-SpanReplay $name $flags
        if(!$log.Contains('CLOUDSPAN_READY stage=4') -or !(Test-Path -LiteralPath $shot)){throw "Missing expected scene for $name"}
        $summary.launch+=$name
        Write-Host "PASS $name"
    }
}
$summary|ConvertTo-Json -Depth 6|Set-Content -LiteralPath "$out\GameCheck.json" -Encoding utf8
Get-Content "$out\GameCheck.json"
