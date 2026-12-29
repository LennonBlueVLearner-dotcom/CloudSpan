param(
    [Parameter(Mandatory=$true)][string]$Plugins,
    [string]$Engine=$env:UE59_ENGINE,
    [string]$Work="",
    [string]$Sdk=$env:UE_SDKS_ROOT,
    [string]$Examples="",
    [switch]$CookHost,
    [switch]$CreateExamples,
    [switch]$CompileMaterials,
    [switch]$LooseEditor
)
# Smoke test the public API in a new, Blueprint-only project with no CloudSpan game module.
$ErrorActionPreference="Stop"
$src=Split-Path -Parent $PSScriptRoot
if (!$Work){$Work="$src\.work"}
$Work=[IO.Path]::GetFullPath($Work)
$Plugins=(Resolve-Path -LiteralPath $Plugins).Path
if (!$Engine){
    $Engine=@("$HOME\Epic Games\UE_5.9\Engine","$env:ProgramFiles\Epic Games\UE_5.9\Engine") |
        Where-Object { Test-Path "$_\Binaries\Win64\UnrealEditor-Cmd.exe" } | Select-Object -First 1
}
if (!$Engine){throw "Use -Engine pointing to UE_5.9\Engine."}
if (!$Sdk -and (Test-Path "$Work\SDK\HostWin64")){$Sdk="$Work\SDK"}
if ($Sdk){$env:UE_SDKS_ROOT=$Sdk}
$env:TEMP="$Work\Temp"
$env:TMP=$env:TEMP
[Environment]::SetEnvironmentVariable("UE-LocalDataCachePath","$Work\DDC")
$lab=Join-Path $Work ("BlueprintChecks\"+[DateTime]::Now.ToString('yyyyMMdd-HHmmss')+"-"+[Guid]::NewGuid().ToString("N").Substring(0,6))
New-Item -ItemType Directory -Path "$lab\Config","$lab\Plugins","$lab\Content","$lab\Tools","$lab\Reports","$Work\DDC","$Work\Temp" -Force | Out-Null
Write-Host "CLOUDSPAN_EMPTY_PROJECT $lab"
$pluginNames=@("TwinLatch","SpanStress","SpanWalkway")
foreach ($key in $pluginNames) {
    if (!(Test-Path -LiteralPath "$Plugins\$key\Binaries\Win64\UnrealEditor-$key.dll")){throw "Missing prebuilt plugin $key."}
    $flags=@('/E','/XD','Saved','.vs','__pycache__')
    if ($LooseEditor){$flags+='Intermediate'}
    & robocopy "$Plugins\$key" "$lab\Plugins\$key" @flags /XF *.pdb /R:1 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8){throw "Copy failed for $key"}
}
$project=[ordered]@{FileVersion=3;EngineAssociation="5.9";Plugins=@(
    @{Name="PythonScriptPlugin";Enabled=$true;TargetAllowList=@("Editor")},
    @{Name="TwinLatch";Enabled=$true},
    @{Name="SpanStress";Enabled=$true},
    @{Name="SpanWalkway";Enabled=$true}
)}
$project | ConvertTo-Json -Depth 8|Set-Content "$lab\WalkwayProbe.uproject" -Encoding utf8
Get-Content "$src\Config\DefaultEngine.ini" | Where-Object {$_ -notlike 'GlobalDefaultGameMode=*'} | Set-Content "$lab\Config\DefaultEngine.ini" -Encoding utf8
Copy-Item -LiteralPath "$src\Config\DefaultInput.ini" -Destination "$lab\Config\DefaultInput.ini"
Copy-Item -LiteralPath "$src\Tools\check_plugins.py" -Destination "$lab\Tools\check_plugins.py"
if (!$CreateExamples) {
    if (!$Examples){$Examples="$src\Content\CloudSpanExamples"}
    if (!(Test-Path "$Examples\BP_PostBridge.uasset")){throw "The example Blueprints are missing. Use -CreateExamples first."}
    Copy-Item -LiteralPath $Examples -Destination "$lab\Content\CloudSpanExamples" -Recurse
}
$exe="$Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
function Invoke-SpanProbe([string]$Step) {
    $args0=@("$lab\WalkwayProbe.uproject",'-DDC=(Local)',"-LocalDataCachePath=$Work\DDC",'-NoZenAutoLaunch','-NoLiveCoding','-NoP4','-NoAssetRegistryCache','-NoSaveLayout','-NoEpicPortal','-NoSplash','-NoSteam','-NoAnalytics','-NoCrashDialog','-NullRHI','-NoSound','-unattended','-CoreLimit=5','-run=pythonscript',"-script=$lab\Tools\check_plugins.py","-abslog=$lab\$Step.log")
    if ($Step -eq 'Create'){
        $args0+='-MakeSpanExamples'
        if ($CompileMaterials) {
            $args0=@($args0 | Where-Object { $_ -ne '-NullRHI' })
            $args0+=@('-CompileSpanMaterials','-d3d11','-AllowCommandletRendering','-RenderOffscreen')
        }
    }
    & $exe @args0
    if ($LASTEXITCODE -ne 0 -or !(Select-String -LiteralPath "$lab\$Step.log" -SimpleMatch 'CLOUDSPAN_PROBE_OK' -Quiet)){throw "Read $lab\$Step.log"}
    Select-String -LiteralPath "$lab\$Step.log" -SimpleMatch 'CLOUDSPAN_PROBE_'|ForEach-Object {$_.Line}
}
if ($CreateExamples){Invoke-SpanProbe 'Create'}
Invoke-SpanProbe 'Reopen'
if ($CreateExamples) {
    New-Item -ItemType Directory -Path "$src\Content\CloudSpanExamples" -Force|Out-Null
    Copy-Item "$lab\Content\CloudSpanExamples\*.uasset" -Destination "$src\Content\CloudSpanExamples\" -Force
}
Write-Host "CLOUDSPAN_PROBE_RESULT $lab\Reports\PluginCheck.json"
if ($CookHost) {
    # Use the same asset files in a map under the disposable project. No project Source directory.
    Copy-Item -LiteralPath "$src\Tools\check_host.py" -Destination "$lab\Tools\check_host.py"
    & $exe "$lab\WalkwayProbe.uproject" '-DDC=(Local)' "-LocalDataCachePath=$Work\DDC" -NoZenAutoLaunch -NoLiveCoding -NoP4 -NoAssetRegistryCache -NoSaveLayout -NoEpicPortal -NoSplash -NoSteam -NoAnalytics -NoCrashDialog -NullRHI -NoSound -unattended -CoreLimit=5 -run=pythonscript "-script=$lab\Tools\check_host.py" "-abslog=$lab\MakeHost.log" *> "$lab\HostCmd.log"
    if($LASTEXITCODE -ne 0 -or !(Select-String -LiteralPath "$lab\MakeHost.log" -SimpleMatch "CLOUDSPAN_STANDALONE_MAP_OK" -Quiet)){throw "Cannot make standalone map. See $lab\MakeHost.log"}
    $ini="$lab\Config\DefaultEngine.ini"
    $txt=[IO.File]::ReadAllText($ini).Replace('/Engine/Maps/Entry','/Game/QA_Standalone')
    [IO.File]::WriteAllText($ini,$txt)
    Set-Content -LiteralPath "$lab\Config\DefaultGame.ini" -Encoding utf8 -Value "[/Script/UnrealEd.ProjectPackagingSettings]","bUseZenStore=False","bUseIoStore=True","bIncludeCrashReporter=False","bSkipEditorContent=True","bCompressed=True"
    # A new content-only host needs both the automatically generated game and editor targets.
    Write-Host "CLOUDSPAN_BUILD_HOST $lab"
    & "$Engine\Build\BatchFiles\RunUAT.bat" -WaitForUATMutex BuildCookRun "-project=$lab\WalkwayProbe.uproject" -platform=Win64 -clientconfig=Development -build -cook -stage -pak -package -map=/Game/QA_Standalone -archive "-archivedirectory=$lab\Pack" -nop4 -unattended -utf8output -nodebuginfo '-additionalcookeroptions=-NoZenAutoLaunch -DDC=(Local)' '-ubtargs=-WaitMutex -NoUBA -NoUBALocal -NoXGE -MaxParallelActions=3' *> "$lab\BuildHost.log"
    if($LASTEXITCODE -ne 0){Get-Content "$lab\BuildHost.log" -Tail 10;throw "Check $lab\BuildHost.log"}
    $dest="$lab\Pack\Windows"
    if (!(Test-Path -LiteralPath "$dest\WalkwayProbe\Binaries\Win64\WalkwayProbe.exe")){throw "Expected the hybrid project binary, not the generic engine executable."}
    $log="$lab\HostGameplay.log"
    $run=Start-Process -FilePath "$dest\WalkwayProbe.exe" -WorkingDirectory $dest -WindowStyle Hidden -ArgumentList @('-windowed','-NoSplash','-NoScreenMessages', '-RenderOffscreen',('-abslog="'+$log+'"'),'-unattended','-nosound','-NoCrashDialog','-d3d11','-ResX=1280','-ResY=720','-ForceRes','-benchmark','-fps=60','-benchmarkseconds=3','-ExecCmds="getall SpanWalkway bReady, getall SpanWalkway bBraces, getall SpanWalkway LastReport, quit"') -Wait -PassThru
    if($run.ExitCode -ne 0){throw "Check $log"}
    $gameLog=[IO.File]::ReadAllText($log)
    if ($gameLog -match 'Log[^: ]+: Error:|Fatal error:'){throw "Unexpected errors in $log"}
    $bp=Get-Content "$lab\Reports\PluginCheck.json" -Raw | ConvertFrom-Json -AsHashtable
    $stats=[ordered]@{
        engine=$bp.engine
        configuration="Win64 Development"
        map="/Game/QA_Standalone"
        source_directory=(Test-Path -LiteralPath "$lab\Source")
        generated_target=(Test-Path -LiteralPath "$lab\Intermediate\Source\WalkwayProbe.Target.cs")
        game_binary="WalkwayProbe.exe"
        plugins=[ordered]@{}
        instances=[ordered]@{}
    }
    if ($stats.source_directory -or !$stats.generated_target){throw 'Expected a Blueprint host with an automatically generated target.'}
    foreach ($name in $pluginNames){
        $plugin=Get-Content -LiteralPath "$lab\Plugins\$name\$name.uplugin" -Raw | ConvertFrom-Json
        if ($plugin.EnabledByDefault -ne $false -or !$gameLog.Contains("Mounting Project plugin $name")){throw "Plugin opt-in check failed: $name"}
        $stats.plugins[$name]=$plugin.VersionName
    }
    foreach ($name in 'BP_PostBridge','BP_FrailBridge'){
        $instance="PersistentLevel\."+$name+"_C_\d+"
        $ready=$gameLog -match ($instance+'\.bReady = True')
        $braced=if($name -eq "BP_PostBridge"){"True"}else{"False"}
        if (!$ready -or !($gameLog -match ($instance+'\.bBraces = '+$braced))){throw "State not restored for $name"}
        $report=[regex]::Match($gameLog,$instance+'\.LastReport = \(bValid=True,bSafe=True,[^\r\n]*?PeakRatio=([0-9.]+)')
        if(!$report.Success){throw "Missing report for $name"}
        $ratio=[double]::Parse($report.Groups[1].Value,[Globalization.CultureInfo]::InvariantCulture)
        if ([Math]::Abs($ratio-$bp.measurements[$name].rest_ratio) -gt .000001){throw "Self-weight differs: $name"}
        $stats.instances[$name]=@{ready=$true;braces=($braced -eq "True");rest_ratio=$ratio}
        Write-Host "CLOUDSPAN_HOST_INSTANCE $name ready, braces=$braced rest=$ratio"
    }
    $stats | ConvertTo-Json -Depth 8 |Set-Content "$lab\Reports\CookedHost.json" -Encoding utf8
    Write-Host "CLOUDSPAN_COOKED_HOST_OK $lab\Reports\CookedHost.json"
}
exit 0
