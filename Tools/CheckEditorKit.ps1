param(
    [Parameter(Mandatory=$true)][string]$Work,
    [string]$Archive="",
    [string]$Engine=$env:UE59_ENGINE
)
# Launch the actual content-only kit without building any of its native modules.
$ErrorActionPreference='Stop'
$Work=[IO.Path]::GetFullPath($Work)
if (!$Engine) {
    $Engine=@("$HOME\Epic Games\UE_5.9\Engine","$env:ProgramFiles\Epic Games\UE_5.9\Engine") |
        Where-Object { Test-Path "$_\Binaries\Win64\UnrealEditor-Cmd.exe" } | Select-Object -First 1
}
if (!$Engine) {throw 'Set -Engine to the UE_5.9\Engine directory.'}
$editor="$Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
if(!$Archive){$Archive=(Split-Path -Parent $PSScriptRoot)+"\Dist\CloudSpan-BlueprintStation-UE59-Win64.zip"}
$pack=(Resolve-Path -LiteralPath $Archive).Path
$sha=(Get-FileHash -LiteralPath $pack).Hash.ToLowerInvariant()
if($sha -ne ((Get-Content -LiteralPath "$pack.sha256" -First 1) -split ' ')[0]){throw 'Kit digest mismatch.'}
$stage=Join-Path $Work ('EditorChecks\'+[guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path "$Work\Temp","$Work\DDC" -Force|Out-Null
$env:TEMP="$Work\Temp"
$env:TMP=$env:TEMP
[Environment]::SetEnvironmentVariable('UE-LocalDataCachePath',"$Work\DDC")
Expand-Archive -LiteralPath $pack -DestinationPath $stage
Write-Host "EDITOR_STAGE $stage"
$folder="$stage\SpanStation"
$flags=@("$folder\SpanStation.uproject",'-NoRecompile','-NoCompile','-NoLiveCoding','-DDC=(Local)',"-LocalDataCachePath=$Work\DDC",'-NoZenAutoLaunch','-NoP4','-NoAssetRegistryCache','-NoSaveLayout','-NoEpicPortal','-NoSplash','-NoSteam','-NoAnalytics','-NoCrashDialog','-NoSound','-unattended','-CoreLimit=4')
$before=@{}
foreach ($p in 'TwinLatch','SpanStress','SpanWalkway'){
    $path="$folder\Plugins\$p\Binaries\Win64\UnrealEditor-$p.dll"
    $before[$p]=(Get-FileHash -LiteralPath $path).Hash
}
& $editor @flags -run=CompileAllBlueprints -ProjectOnly -NullRHI "-abslog=$stage\CompileBP.log" *> "$stage\RunBP.log"
if($LASTEXITCODE -ne 0){ Get-Content "$stage\RunBP.log" -Tail 7;throw "CompileAllBlueprints failed"}
$compile=[IO.File]::ReadAllText("$stage\CompileBP.log")
if(!$compile.Contains('Compiling Completed with 0 errors and 0 warnings and 0 blueprints that failed to load.')){throw "Check $stage\CompileBP.log"}
$classes=@('BP_LoadCart','BP_StationMode','BP_StationHUD','BP_PostBridge','BP_FrailBridge')
foreach ($class in $classes){
    if (!$compile.Contains("/$class.$class")){throw "Blueprint not compiled: $class"}
}
$commands=@(
    ('DEFER '*9)+'getall SpanWalkway bReady'
    ('DEFER '*12)+'Input.+key C'
    ('DEFER '*31)+'Input.+key T'
    ('DEFER '*34)+'Input.-key T'
    ('DEFER '*49)+'getall SpanWalkway bBroken'
    ('DEFER '*52)+"shot filename=$stage/Installed.png -nosuffix"
    ('DEFER '*58)+'quit'
)
& $editor @flags -game -windowed -d3d11 -RenderOffscreen -NoVSync -ForceRes -ResX=1280 -ResY=720 -NoScreenMessages -benchmark -fps=60 -benchmarkseconds=2 "-abslog=$stage\EditorPlay.log" ("-ExecCmds="+($commands -join ', ')) *> "$stage\Play.log"
if($LASTEXITCODE -ne 0){Get-Content "$stage\Play.log" -Tail 7;throw 'Game start failed'}
$text=[IO.File]::ReadAllText("$stage\EditorPlay.log")
if($text -notmatch 'BP_PostBridge_C_\d+.bReady = True' -or $text -notmatch 'BP_FrailBridge_C_\d+.bReady = True' -or $text -notmatch 'BP_FrailBridge_C_\d+.bBroken = True' -or $text -notmatch 'BP_PostBridge_C_\d+.bBroken = False' -or $text -match 'Log[^: ]+: Error:|Fatal error:|Could not find Glyph Index|Failed to compile Material /Game/|StationForge|Command not recognized'){throw 'Check EditorPlay.log'}
if(!(Test-Path -LiteralPath "$stage\Installed.png")){throw 'Missing screenshot'}
foreach($p in $before.Keys){
    $path="$folder\Plugins\$p\Binaries\Win64\UnrealEditor-$p.dll"
    if((Get-FileHash -LiteralPath $path).Hash -ne $before[$p]){throw "Changed $p"}
}
if(Test-Path -LiteralPath "$folder\Binaries"){throw 'Expected to run without project binaries'}
$proof=[ordered]@{
    archive_sha256=$sha
    plugins_sha256=$before
    compiled_blueprints=$classes
    errors=0
    warnings=0
    host_binaries=$false
    post_bridge_intact=$true
    frail_bridge_broken=$true
}
$proof|ConvertTo-Json -Depth 3|Set-Content -LiteralPath "$stage\EditorKit.json" -Encoding utf8
Write-Host 'STATION_EDITOR_REOPEN_PASS 3 untouched plugin binaries. No native host build.'
exit 0
