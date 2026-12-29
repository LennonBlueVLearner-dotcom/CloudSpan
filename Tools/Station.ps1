param(
    [ValidateSet("Build","Create","PlayTest")][string]$Mode="Build",
    [string]$Engine=$env:UE59_ENGINE,
    [string]$Sdk=$env:UE_SDKS_ROOT,
    [string]$Work="",
    [string]$Lab="",
    [int]$Width=1600,
    [int]$Height=900
)
# Generate a content-only training station. No editor tooling is included in the playable project.
$ErrorActionPreference="Stop"
$src=Split-Path -Parent $PSScriptRoot
if (!$Engine) {
    $Engine=@("$HOME\Epic Games\UE_5.9\Engine","$env:ProgramFiles\Epic Games\UE_5.9\Engine") |
        Where-Object { Test-Path "$_\Binaries\Win64\UnrealEditor-Cmd.exe" } | Select-Object -First 1
}
if (!$Engine){throw 'Set -Engine to the UE_5.9\Engine directory.'}
if (!$Work){$Work="$src\.work"}
$Work=[IO.Path]::GetFullPath($Work)
if (!$Lab){$Lab=Join-Path $Work "StationLab"}
$Lab=[IO.Path]::GetFullPath($Lab)
if (!$Sdk -and (Test-Path -LiteralPath "$Work\SDK\HostWin64")){$Sdk="$Work\SDK"}
if ($Sdk){$env:UE_SDKS_ROOT=$Sdk}
$env:TEMP="$Work\Temp"
$env:TMP="$Work\Temp"
[Environment]::SetEnvironmentVariable("UE-LocalDataCachePath","$Work\DDC")
New-Item -ItemType Directory -Path "$Lab","$Work\DDC","$Work\Temp" -Force | Out-Null
$proj="$Lab\StationForge.uproject"
$cmd="$Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$log="$Lab\$Mode.log"
function Copy-StationTree([string]$Source,[string]$Target) {
    & robocopy $Source $Target /E /XD Binaries Intermediate Saved __pycache__ /R:1 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
    if($LASTEXITCODE -ge 8){throw "Copy failed. $Source"}
}
if ($Mode -eq "Build") {
    if ((Test-Path -LiteralPath "$Lab\Content") -and !(Test-Path -LiteralPath $proj)) {throw 'Use an empty directory for the generator.'}
    Copy-StationTree "$src\Tools\StationForge" $Lab
    foreach ($key in "TwinLatch","SpanStress","SpanWalkway"){
        Copy-StationTree "$src\Plugins\$key" "$Lab\Plugins\$key"
    }
    Copy-StationTree "$src\Content\CloudSpanExamples" "$Lab\Content\CloudSpanExamples"
    & "$Engine\Build\BatchFiles\Build.bat" StationForgeEditor Win64 Development "-Project=$proj" "-Log=$log" -WaitMutex -NoUBA -NoUBALocal -NoHotReload -NoHotReloadFromIDE -NoXGE -MaxParallelActions=3
    exit $LASTEXITCODE
}
$activeFile=Join-Path $Lab 'Active.txt'
if ($Mode -eq "Create") {
    $trial=Join-Path $Lab ('Drafts\'+[Guid]::NewGuid().ToString('N').Substring(0,8))
    New-Item -ItemType Directory -Path $trial | Out-Null
    Copy-Item -LiteralPath $proj -Destination "$trial\StationForge.uproject"
    Copy-StationTree "$Lab\Config" "$trial\Config"
    Copy-StationTree "$Lab\Content\CloudSpanExamples" "$trial\Content\CloudSpanExamples"
    foreach ($path in 'Binaries\Win64','Plugins\TwinLatch','Plugins\SpanStress','Plugins\SpanWalkway') {
        & robocopy "$Lab\$path" "$trial\$path" /E /XD Intermediate Saved /XF *.pdb *.target /R:1 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
        if($LASTEXITCODE -ge 8) {throw "Copy failed $path"}
    }
    Copy-Item -LiteralPath "$src\Tools\StationForge\make_station.py" -Destination "$trial\make_station.py"
} else {
    $trial=(Get-Content -LiteralPath $activeFile -Raw).Trim()
    if (!(Test-Path -LiteralPath "$trial\StationForge.uproject")){throw "Run -Mode Create first."}
}
$proj="$trial\StationForge.uproject"
Write-Host "STATION_DRAFT $trial"
$flags=@($proj,'-DDC=(Local)',"-LocalDataCachePath=$Work\DDC",'-NoZenAutoLaunch','-NoLiveCoding','-NoP4','-NoAssetRegistryCache','-NoSaveLayout','-NoEpicPortal','-NoSplash','-NoSteam','-NoAnalytics','-NoCrashDialog','-NoSound','-unattended','-CoreLimit=6',"-abslog=$log")
if ($Mode -eq "Create") {
    $draw=@("-AllowCommandletRendering","-RenderOffscreen","-d3d11")
    & $cmd @flags -run=pythonscript "-script=$trial\make_station.py" @draw
    if ($LASTEXITCODE -ne 0 -or !(Select-String -LiteralPath $log -SimpleMatch "STATION_CREATED_OK" -Quiet)){throw "Read $log"}
    if (Select-String -LiteralPath $log -Pattern "Failed to compile Material /Game/|Log[^: ]+: Error:|STATION_FAIL" -Quiet){throw "Check material and asset compiler errors in $log"}
    Set-Content -LiteralPath $activeFile -Value $trial -Encoding utf8
    exit 0
}
if ($Mode -eq "PlayTest") {
    & $cmd @flags /Game/SpanStation/L_Inspection -game -windowed -d3d11 -NoVSync -ForceRes "-ResX=$Width" "-ResY=$Height" -NoScreenMessages -RenderOffscreen -benchmark -fps=60 -benchmarkseconds=15 -StationCheck "-StationOut=$trial\Reports"
    if ($LASTEXITCODE -ne 0 -or !(Select-String -LiteralPath $log -SimpleMatch "STATION_PASS" -Quiet)){throw "Read $log"}
    if (Select-String -LiteralPath $log -Pattern "Failed to compile Material /Game/|Could not find Glyph Index|Log[^: ]+: Error:|STATION_FAIL" -Quiet){throw "Check rendering and asset errors in $log"}
    Select-String -LiteralPath $log -SimpleMatch 'STATION_' |ForEach-Object Line
    exit 0
}
throw 'Invalid mode.'
