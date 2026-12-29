param(
    [Parameter(Mandatory=$true)][string]$Stage,
    [string]$Engine=$env:UE59_ENGINE,
    [string]$Sdk=$env:UE_SDKS_ROOT,
    [int]$Jobs=3,
    [switch]$ReuseBuild,
    [switch]$Distribute
)
# Run on a successful CheckSource.ps1 stage. It must still contain its validated UE editor build.
$ErrorActionPreference='Stop'
$Stage=(Resolve-Path -LiteralPath $Stage).Path
$Work=Split-Path -Parent (Split-Path -Parent $Stage)
$lab="$Stage\Run\Lab"
$src="$Stage\CloudSpan"
$proj="$lab\CloudSpan.uproject"
$review=Get-Content -LiteralPath "$Stage\SourceCheck.json" -Raw|ConvertFrom-Json
if ($review.checks -ne 168 -or !(Test-Path -LiteralPath $proj) -or !(Test-Path -LiteralPath "$lab\Binaries\Win64\UnrealEditor-CloudSpan.dll")){throw "Run CheckSource.ps1 first. Use its CLOUDSPAN_SOURCE_CHECK directory."}
if (!$Engine) {
    $Engine=@("$HOME\Epic Games\UE_5.9\Engine","$env:ProgramFiles\Epic Games\UE_5.9\Engine") |
        Where-Object { Test-Path "$_\Binaries\Win64\UnrealEditor-Cmd.exe" } | Select-Object -First 1
}
if (!$Sdk -and (Test-Path "$Work\SDK\HostWin64")){$Sdk="$Work\SDK"}
if ($Sdk){$env:UE_SDKS_ROOT=$Sdk}
$env:TEMP="$Work\Temp"
$env:TMP=$env:TEMP
New-Item -Path "$Work\Temp","$Work\DDC" -ItemType Directory -Force|Out-Null
[Environment]::SetEnvironmentVariable("UE-LocalDataCachePath","$Work\DDC")
if(!$ReuseBuild){
    if (!$Engine){throw 'Set -Engine to the UE_5.9\Engine directory.'}
    & "$Engine\Build\BatchFiles\Build.bat" CloudSpan Win64 Shipping "-Project=$proj" "-Log=$Stage\ShippingUBT.log" -WaitMutex -NoUBA -NoUBALocal -NoHotReload -NoHotReloadFromIDE -NoXGE "-MaxParallelActions=$Jobs" *> "$Stage\ShippingBuild.log"
    if ($LASTEXITCODE -ne 0){Get-Content "$Stage\ShippingBuild.log" -Tail 12;throw "See $Stage\ShippingBuild.log"}
    & "$Engine\Build\BatchFiles\RunUAT.bat" -WaitForUATMutex BuildCookRun "-project=$proj" -platform=Win64 -clientconfig=Shipping -skipbuild -skipbuildeditor -cook -stage -pak -package -map=/Engine/Maps/Entry -archive "-archivedirectory=$Stage\Shipping" -nop4 -unattended -utf8output -nodebuginfo '-additionalcookeroptions=-NoZenAutoLaunch -DDC=(Local)' *> "$Stage\ShippingCook.log"
    if ($LASTEXITCODE -ne 0){Get-Content "$Stage\ShippingCook.log" -Tail 10;throw "See $Stage\ShippingCook.log"}
}
$windows="$Stage\Shipping\Windows"
if($Distribute){
    $dest="$Work\Release\Shipping"
    python -B -X utf8 "$src\Tools\distribute.py" game --windows $windows --out $dest --unpack
    if ($LASTEXITCODE -ne 0){throw "Choose a fresh destination. See $dest"}
    $windows="$dest\CloudSpan-Win64"
}
$bin="$windows\CloudSpan\Binaries\Win64"
$exe="$bin\CloudSpan-Win64-Shipping.exe"
$out="$Stage\ShippingRuns\"+[guid]::NewGuid().ToString('N').Substring(0,8)
New-Item -ItemType Directory -Path $out | Out-Null
$summary=[ordered]@{
    source_sha256=$review.source_sha256
    configuration='Win64 Shipping'
    exe_sha256=(Get-FileHash -LiteralPath $exe).Hash.ToLowerInvariant()
    simulation='-UseFixedTimeStep, UE 5.9 default 1/30 s'
    checks=[ordered]@{}
    identical=@()
}
if($Distribute){$summary['archive_sha256']=(Get-FileHash -LiteralPath "$dest\CloudSpan-Win64.zip").Hash.ToLowerInvariant()}
function Compare-SpanRecord([string]$Folder,[string]$Name){
    if((Get-FileHash -LiteralPath "$Folder\$Name").Hash -ne (Get-FileHash -LiteralPath "$src\Results\Data\$Name").Hash){
        throw "Shipping and Development differ for $Name"
    }
    $summary.identical+=$Name
}
# Shipping omits the Development -benchmark/-fps switches and ordinary runtime logs.
# Recorded input uses fixed frame numbers. Check the event files even when the exit code is zero.
foreach($mode in 'Test','InputTest','WalkTest','TrailTest','Shots'){
    $trial="$out\$mode"
    $flags=@('-UseFixedTimeStep','-SpanFresh',"-SpanRun=$mode","-SpanOut=$trial",'-unattended','-RenderOffscreen','-NoCrashDialog','-NoSound','-NoSplash','-NoSteam','-NoScreenMessages','-NoVSync','-windowed','-d3d11','-ResX=1600','-ResY=900','-ForceRes')
    if($mode -eq 'Test'){$flags+='-SpanTune'}
    $start=[System.Diagnostics.ProcessStartInfo]::new()
    $start.FileName=$exe
    $start.WorkingDirectory=$bin
    $start.UseShellExecute=$false
    $start.WindowStyle=[System.Diagnostics.ProcessWindowStyle]::Hidden
    foreach($arg in $flags){$start.ArgumentList.Add($arg)}
    $p=[System.Diagnostics.Process]::Start($start)
    try{$p.WaitForExit();$code=$p.ExitCode}finally{$p.Dispose()}
    if($code -ne 0){throw "Shipping $mode ended with code $code. See $trial"}
    $expected=@{Test=168;InputTest=162;WalkTest=26;TrailTest=6;Shots=3}
    if($mode -in 'Test','WalkTest'){
        $file=if($mode -eq 'Test'){'Checks.csv'}else{'WalkChecks.csv'}
        $checks=@(Import-Csv -LiteralPath "$trial\$file")
        $bad=@($checks|Where-Object pass -ne '1')
    }else{
        $checks=@(Get-Content -LiteralPath "$trial\Events.csv"|Where-Object {$_ -match '^\d+,check,'})
        $bad=@($checks|Where-Object {$_ -notmatch ',1$'})
    }
    if($checks.Count -ne $expected[$mode] -or $bad.Count){$bad|Select-Object -First 5; throw "Shipping $mode failed. See $trial"}
    $summary.checks[$mode]=$checks.Count
    switch($mode){
        'Test' {foreach($name in 'Route1.csv','Route2.csv','Route3.csv','Route4.csv','Sensitivity3.csv','Sensitivity4.csv'){Compare-SpanRecord $trial $name}}
        'InputTest' {foreach($name in 'Joints.csv','Designs.csv','Crossings.csv'){Compare-SpanRecord $trial $name}}
        'WalkTest' {if(@(Import-Csv -LiteralPath "$trial\CollisionTrace.csv").Count -ne 280){throw 'Truncated walker trace'}}
        'TrailTest' {
            $trail=@(Import-Csv -LiteralPath "$trial\Trail.csv")
            if($trail.Count -ne 856){throw 'Truncated trial trace'}
            foreach($kind in 'run','assist','braced'){
                $last=$trail | Where-Object run -eq $kind | Select-Object -Last 1
                if([int]$last.lost -ne [int]($kind -eq 'run') -or [int]$last.won -ne [int]($kind -ne 'run') -or [int]$last.jumps -ne (2*[int]($kind -eq 'assist'))){
                    throw "Wrong Shipping trial $kind"
                }
            }
        }
        'Shots' {
            $shots=@(Get-ChildItem -LiteralPath $trial -File -Filter '*.png')
            if ($shots.Count -ne 16 -or ($shots|Where-Object Length -lt 2048)){throw 'Missing Shipping captures'}
            $summary['pngs']=$shots.Count
        }
    }
    Write-Host "SHIPPING_PASS $mode $($checks.Count)"
}
$summary|ConvertTo-Json -Depth 5|Set-Content -LiteralPath "$Stage\ShippingReview.json" -Encoding utf8
Write-Host "SHIPPING_VERIFIED $Stage\ShippingReview.json"
exit 0
