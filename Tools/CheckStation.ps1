param(
    [string]$Archive="",
    [string]$Work="",
    [string]$Engine=$env:UE59_ENGINE,
    [string]$Sdk=$env:UE_SDKS_ROOT,
    [string]$Repeat="",
    [switch]$SourcePlugins
)
# Unpack exactly the end-user template. No editor automation plugins or project source are mounted in the game.
$ErrorActionPreference="Stop"
$src=Split-Path -Parent $PSScriptRoot
if (!$Work){$Work="$src\.work"}
$Work=[IO.Path]::GetFullPath($Work)
if (!$Archive -and $SourcePlugins){$Archive="$src\Dist\CloudSpan-BlueprintStation-Source.zip"}
if (!$Archive){$Archive="$src\Dist\CloudSpan-BlueprintStation-UE59-Win64.zip"}
if (!$Engine) {
    $Engine=@("$HOME\Epic Games\UE_5.9\Engine","$env:ProgramFiles\Epic Games\UE_5.9\Engine") |
        Where-Object { Test-Path "$_\Binaries\Win64\UnrealEditor-Cmd.exe" } | Select-Object -First 1
}
if (!$Sdk -and (Test-Path -LiteralPath "$Work\SDK\HostWin64")){$Sdk="$Work\SDK"}
if ($Sdk){$env:UE_SDKS_ROOT=$Sdk}
$env:TEMP="$Work\Temp"
$env:TMP=$env:TEMP
[Environment]::SetEnvironmentVariable("UE-LocalDataCachePath","$Work\DDC")
New-Item -ItemType Directory -Path "$Work\DDC","$Work\Temp" -Force|Out-Null
$Archive=(Resolve-Path -LiteralPath $Archive).Path
$sha= (Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash.ToLower()
if($sha -ne ((Get-Content -LiteralPath "$Archive.sha256" -First 1) -split ' ')[0]){throw 'Digest mismatch.'}
if ($Repeat){
    $stage=(Resolve-Path -LiteralPath $Repeat).Path
    if((Get-Content -LiteralPath "$stage\Archive.txt" -First 1) -ne $sha){throw 'Check the archive used to build this station.'}
} else {
    if (!$Engine){throw 'Set -Engine to the UE_5.9\Engine directory.'}
    $stage=Join-Path $Work ('StationChecks\'+[guid]::NewGuid().ToString('N').Substring(0,9))
    New-Item -Path $stage -ItemType Directory|Out-Null
    Set-Content -LiteralPath "$stage\Archive.txt" -Value $sha
    Expand-Archive -LiteralPath $Archive -DestinationPath $stage
}
Write-Host "STATION_CHECK_ROOT $stage"
$proj="$stage\SpanStation\SpanStation.uproject"
$root="$stage\SpanStation"
$project=Get-Content -LiteralPath $proj -Raw|ConvertFrom-Json
if($project.Modules -or (Test-Path "$root\Source") -or (Test-Path "$root\Tools")) {throw "Expected content-only project."}
foreach ($name in "TwinLatch","SpanStress","SpanWalkway") {
    if(!$Repeat -and $SourcePlugins -and ((Test-Path "$root\Plugins\$name\Binaries") -or (Test-Path "$root\Plugins\$name\Intermediate"))){throw "Source project contains a precompiled plugin: $name"}
    $desc=Get-Content -LiteralPath "$root\Plugins\$name\$name.uplugin" -Raw|ConvertFrom-Json
    if ($desc.EnabledByDefault -ne $false -or [bool]$desc.Installed -eq [bool]$SourcePlugins -or $name -notin ($project.Plugins|Where-Object Enabled).Name){throw "Opt-in missing: $name"}
}
if (!$Repeat) {
    & "$Engine\Build\BatchFiles\RunUAT.bat" -WaitForUATMutex BuildCookRun "-project=$proj" -platform=Win64 -clientconfig=Development -build -cook -stage -pak -package -map=/Game/SpanStation/L_Inspection -archive "-archivedirectory=$stage\Pack" -nop4 -unattended -utf8output -nodebuginfo '-additionalcookeroptions=-NoZenAutoLaunch -DDC=(Local)' '-ubtargs=-WaitMutex -NoUBA -NoUBALocal -NoXGE -MaxParallelActions=3' *> "$stage\Build.log"
    if($LASTEXITCODE -ne 0){Get-Content "$stage\Build.log" -Tail 9;throw "See $stage\Build.log"}
}
$windows="$stage\Pack\Windows"
if(!(Test-Path "$root\Intermediate\Source\SpanStation.Target.cs") -or !(Test-Path "$windows\SpanStation\Binaries\Win64\SpanStation.exe")){throw 'Missing automatically generated game target.'}

# DEFER queues each command for a later tick of the game. EnhancedInput applies the same real keys as in PIE.
# There are no test switches, debug actors or automation scripts in the project.
$actions=@()
function Add-StationCommand([int]$Frame, [string]$Command) {
    $script:actions+=('DEFER '*$Frame)+$Command
}
Add-StationCommand 3 'getall SpanWalkway bReady'
Add-StationCommand 3 'getall BP_LoadCart_C CharacterMovement'
Add-StationCommand 5 'Input.+key C'
Add-StationCommand 25 'Input.+key T'
Add-StationCommand 28 'Input.-key T'
Add-StationCommand 46 'Input.+key Y'
Add-StationCommand 49 'Input.-key Y'
Add-StationCommand 65 'Input.+key R'
Add-StationCommand 68 'Input.-key R'
Add-StationCommand 88 'Input.-key C'
$names=@("Empty","Cargo","Unload","Rebuilt")
$ticks=@(20,40,60,83)
for($i=0;$i -lt 4;++$i){
    $tick=$ticks[$i]
    Add-StationCommand $tick 'getall SpanWalkway LastReport'
    if ($i -gt 0) { Add-StationCommand $tick 'getall SpanWalkway bBroken' }
    if ($i -eq 1) { Add-StationCommand $tick 'getall SpanWalkway LastFailure' }
    Add-StationCommand $tick 'getall InstancedStaticMeshComponent PerInstanceSMData'
    Add-StationCommand $tick "shot filename=$stage/$($names[$i]).png -nosuffix"
}
Add-StationCommand 92 'quit'
$log="$stage\StationGameplay.log"
$flags=@('-NoSplash','-windowed','-NoScreenMessages','-RenderOffscreen',('-abslog="'+$log+'"'),'-unattended','-nosound','-NoCrashDialog','-d3d11','-ResX=1600','-ResY=900','-ForceRes','-benchmark','-fps=60','-benchmarkseconds=3',('-ExecCmds="'+($actions -join ', ')+'"'))
$p=Start-Process -FilePath "$windows\SpanStation.exe" -WorkingDirectory $windows -WindowStyle Hidden -PassThru -Wait -ArgumentList $flags
if ($p.ExitCode -ne 0){throw "Launch failed. Read $log"}
$text=[IO.File]::ReadAllText($log)
foreach($pic in $names){if (!(Test-Path -LiteralPath "$stage/$pic.png")){throw "Screenshot failed. Read $log"}}
# Absence of optional Windows profiling SDKs is normal on a standalone game machine.
$diagnostic=$text -replace "(?m)^LogWindows: Failed to load '(aqProf|VtuneApi|VtuneApi32e|WinPixGpuCapturer)[.]dll' [(]GetLastError=126[)]\r?$",""
if ($diagnostic -match 'Could not find Glyph Index|Failed to compile Material /Game/|Log[^: ]+: Error:|Fatal error:|Failed to load|Missing Dependency|StationForge|Command not recognized'){throw "Unexpected errors or dependencies. Read $log"}
if (!$text.Contains("Game class is 'BP_StationMode_C'") -or $text -notmatch 'BP_LoadCart_C_\d+\.CharacterMovement = '){throw "Blueprint classes not active. See $log"}
$stats=[ordered]@{
    archive_sha256=$sha
    configuration="Win64 Development"
    plugin_source_build=[bool]$SourcePlugins
    map="/Game/SpanStation/L_Inspection"
    generated_target=$true
    project_modules=$false
    game_mode="BP_StationMode"
    pawn="BP_LoadCart"
    inputs=@("rest","T","Y","R")
    sample_frames=$ticks
    images=$names
    instances=[ordered]@{}
}
foreach ($name in "BP_PostBridge","BP_FrailBridge") {
    $key="PersistentLevel\."+$name+"_C_\d+"
    if (!($text -match ($key+'\.bReady = True'))){throw "$name not ready"}
    $reports=[regex]::Matches($text,$key+'\.LastReport = \(bValid=True,[^\r\n]*?PeakRatio=([0-9.]+)')
    $breaks=[regex]::Matches($text,$key+'\.bBroken = (False|True)')
    if ($reports.Count -ne 4 -or $breaks.Count -ne 3){throw "$name incomplete telemetry. Read $log"}
    $ratios=@($reports|ForEach-Object {[double]::Parse($_.Groups[1].Value,[Globalization.CultureInfo]::InvariantCulture)})
    $states=@($breaks|ForEach-Object {$_.Groups[1].Value -eq 'True'})
    $weak=$name -eq "BP_FrailBridge"
    $wanted=if($weak){@(.916555,1.059766,1.059766,.916555)}else{@(.066818,.086633,.066818,.066818)}
    for($i=0;$i -lt 4;++$i) {
        if([math]::Abs($ratios[$i]-$wanted[$i]) -gt .000002) {throw "Unexpected reading at $name step $i. See $log"}
    }
    if ($states[0] -ne $weak -or $states[1] -ne $weak -or $states[2]){throw "Unexpected break flags: $name"}
    $views=[regex]::Matches($text,$key+'\.Deck\.PerInstanceSMData =((?:\r?\n\[[^\]\r\n]+\]\[ *\d+\][ \t]+\d+: \(Transform=[^\r\n]*)*)')
    $instances=@($views|ForEach-Object {[regex]::Matches($_.Groups[1].Value,'\(Transform=').Count})
    $expectedDecks=if($weak){'4,0,0,4'}else{'4,4,4,4'}
    if(($instances -join ',') -ne $expectedDecks){throw "Unexpected deck count $name $instances. Read $log"}
    if($weak){
        $failure=[regex]::Match($text,$key+'\.LastFailure = \(BasedOnRevision=\d+,bComplete=True,Error="",Breaks=(.+?),DroppedLoadIndices=\(0\),Remaining=')
        $parts=[regex]::Matches($failure.Groups[1].Value,'\(ID=(\d+),Wave=(\d+),Reason=(\w+)(?:,Ratio=([0-9.]+),Alpha=([0-9.]+))?\)')
        if($parts.Count -ne 4){throw "Expected four failed members. Read $log"}
        $sequence=@($parts|ForEach-Object {($_.Groups[1].Value+'/'+$_.Groups[2].Value+'/'+$_.Groups[3].Value)})
        if (($sequence -join ',') -ne '0/1/Bending,3/2/Bending,1/3/Detached,2/3/Detached'){throw "Unexpected break sequence $sequence"}
        $stats['failure_waves']=@($parts|ForEach-Object {
            $hit=[ordered]@{member=[int]$_.Groups[1].Value;wave=[int]$_.Groups[2].Value;cause=$_.Groups[3].Value}
            if($_.Groups[4].Success){
                $hit['ratio']=[double]::Parse($_.Groups[4].Value,[Globalization.CultureInfo]::InvariantCulture)
                $hit['alpha']=[double]::Parse($_.Groups[5].Value,[Globalization.CultureInfo]::InvariantCulture)
            }
            $hit
        })
        Write-Host "STATION_COOKED failure $sequence"
    }
    $stats.instances[$name]=[ordered]@{ratios=$ratios; broken_after_input=$states; deck_instances=$instances}
    Write-Host "STATION_COOKED $name $ratios"
}
$stats|ConvertTo-Json -Depth 12 |Set-Content -LiteralPath "$stage\StationCooked.json" -Encoding utf8
Write-Host "STATION_COOKED_OK $stage\StationCooked.json"
exit 0
