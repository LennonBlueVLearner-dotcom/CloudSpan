param(
    [ValidateSet("Build","GameBuild","Play","Material","Foley","Test","Shots","Mobile","Movie","Package","PackTest","PackShots","PackMovie","PackPlay","Bench","PackBench","InputTest","PackInputTest","Perf","PackPerf","WalkTest","PackWalkTest","TrailTest","PackTrailTest","TrailMovie","PackTrailMovie")]
    [string]$Mode="Play",
    [string]$Engine=$env:UE59_ENGINE,
    [string]$Work="",
    [string]$Sdk=$env:UE_SDKS_ROOT,
    [int]$Width=1600,[int]$Height=900,
    [int]$Jobs=3,
    [switch]$NoSync,
    [string]$Extra=""
)
$ErrorActionPreference="Stop"
$src=Split-Path -Parent $PSScriptRoot
$lab=$src
if (!$Engine) {
    $Engine=@("$HOME\Epic Games\UE_5.9\Engine","$env:ProgramFiles\Epic Games\UE_5.9\Engine") |
        Where-Object { Test-Path "$_\Binaries\Win64\UnrealEditor-Cmd.exe" } | Select-Object -First 1
}
$packed=$Mode.StartsWith("Pack") -and $Mode -ne "Package"
if (!$Engine -and !$packed){throw "Use -Engine pointing to UE_5.9\Engine."}
if (!$Work){ $Work="$src\.work" }
else {
    $Work=[IO.Path]::GetFullPath($Work)
    $lab=Join-Path $Work "Lab"
    if (!$packed -and !$NoSync) {
        New-Item -ItemType Directory -Path $lab -Force | Out-Null
        foreach($dir in "Config","Source","Plugins","Content","Tools","Foley") {
            if (!(Test-Path -LiteralPath "$src\$dir")){ continue }
            & robocopy "$src\$dir" "$lab\$dir" /E /XD Binaries Intermediate Saved __pycache__ /R:1 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
            if ($LASTEXITCODE -ge 8){throw "File copy failed for $dir."}
            # Recover from interrupted copies even when size and timestamp match.
            $from=Join-Path $src $dir
            foreach ($item in (Get-ChildItem -LiteralPath $from -Recurse -File)) {
                $relative=[IO.Path]::GetRelativePath($from,$item.FullName)
                if ($relative -match '(^|[\\/])(Binaries|Intermediate|Saved|__pycache__)[\\/]'){continue}
                $to=Join-Path "$lab\$dir" $relative
                $hash=(Get-FileHash -LiteralPath $item.FullName).Hash
                if (!(Test-Path -LiteralPath $to) -or (Get-FileHash -LiteralPath $to).Hash -ne $hash) {
                    Copy-Item -LiteralPath $item.FullName -Destination $to -Force
                    if ((Get-FileHash -LiteralPath $to).Hash -ne $hash){throw "Incomplete copy of $relative"}
                }
            }
        }
        Copy-Item -LiteralPath "$src\CloudSpan.uproject" -Destination "$lab\CloudSpan.uproject" -Force
    }
}
$proj="$lab\CloudSpan.uproject"
if (!$Sdk -and (Test-Path "$Work\SDK\HostWin64")){$Sdk="$Work\SDK"}
if ($Sdk){$env:UE_SDKS_ROOT=$Sdk}
New-Item -ItemType Directory -Path "$Work\Temp","$Work\DDC","$Work\Reports" -Force | Out-Null
$env:TEMP="$Work\Temp"
$env:TMP=$env:TEMP
$env:UE_LocalDataCachePath="$Work\DDC"
[Environment]::SetEnvironmentVariable("UE-LocalDataCachePath","$Work\DDC")
function Build-SpanTarget([string]$target){
    & "$Engine\Build\BatchFiles\Build.bat" $target Win64 Development "-Project=$proj" "-Log=$Work\UBT-$target.log" -WaitMutex -NoUBA -NoUBALocal -NoHotReload -NoHotReloadFromIDE -NoXGE "-MaxParallelActions=$Jobs"
    if ($LASTEXITCODE -ne 0){throw "UnrealBuildTool failed for $target. See $Work\UBT-$target.log"}
}
if ($Mode -eq "Build"){Build-SpanTarget "CloudSpanEditor";exit 0}
if ($Mode -eq "GameBuild"){Build-SpanTarget "CloudSpan";exit 0}
if ($Mode -eq "Package"){
    # Wait for other UE projects through UBT's top-level mutex. UAT nested -Target switches do not cover it.
    Build-SpanTarget "CloudSpanEditor"
    Build-SpanTarget "CloudSpan"
    & "$Engine\Build\BatchFiles\RunUAT.bat" -WaitForUATMutex BuildCookRun "-project=$proj" -platform=Win64 -clientconfig=Development -skipbuild -skipbuildeditor -cook -stage -pak -package -map=/Engine/Maps/Entry -archive "-archivedirectory=$Work\Pack" -nop4 -unattended -utf8output -nodebuginfo '-additionalcookeroptions=-NoZenAutoLaunch -DDC=(Local)'
    exit $LASTEXITCODE
}
$exe="$Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$flags=@($proj,'-DDC=(Local)',"-LocalDataCachePath=$Work\DDC",'-NoZenAutoLaunch','-NoLiveCoding','-NoP4','-NoAssetRegistryCache','-NoSaveLayout','-NoEpicPortal','-NoSteam')
if ($packed) {
    $exe="$Work\Pack\Windows\CloudSpan\Binaries\Win64\CloudSpan.exe"
    $flags=@()
}
$log="$Work\$Mode.log"
$flags+=@('-d3d11','-NoSplash','-NoAnalytics','-NoCrashDialog',"-abslog=$log")
if ($Mode -eq "Foley"){
    $flags=@($flags | Where-Object {$_ -ne '-d3d11'})
    & $exe @flags -run=pythonscript "-script=$lab\Tools\foley.py" -NullRHI -unattended -NoSound -CoreLimit=6
    if ($LASTEXITCODE -ne 0 -or !(Select-String -LiteralPath $log -SimpleMatch 'CLOUDSPAN_FOLEY_OK' -Quiet)){throw "Check $log"}
    if ($src -ne $lab){
        New-Item -ItemType Directory -Path "$src\Content\CloudSpan" -Force | Out-Null
        Copy-Item -Path "$lab\Content\CloudSpan\S_*.uasset" -Destination "$src\Content\CloudSpan\" -Force
    }
    exit 0
}
if ($Mode -eq "Material"){
    & $exe @flags -run=pythonscript "-script=$lab\Tools\material.py" -AllowCommandletRendering -RenderOffscreen -unattended -NoSound -CoreLimit=8
    if ($LASTEXITCODE -ne 0 -or !(Select-String -LiteralPath $log -SimpleMatch 'CLOUDSPAN_MATERIAL_OK' -Quiet)){throw "Check $log"}
    if ($src -ne $lab){
        New-Item -ItemType Directory -Path "$src\Content\CloudSpan" -Force | Out-Null
        Copy-Item -Path "$lab\Content\CloudSpan\M_Gouache*.uasset" -Destination "$src\Content\CloudSpan\" -Force
    }
    exit 0
}
$flags+=@('-game','-windowed','-ForceRes',"-ResX=$Width","-ResY=$Height",'-NoScreenMessages','-NoVSync')
if ($Extra){$flags+=@($Extra.Split(" ",[StringSplitOptions]::RemoveEmptyEntries))}
if ($Mode -like '*Play'){
    & $exe @flags
    exit $LASTEXITCODE
}
$kind=$Mode -replace '^Pack',''
if ($kind -eq 'Mobile'){$flags+='-FeatureLevelES31'; $kind='Shots'}
if ($kind -eq 'Perf'){$flags+='-ExecCmds=t.MaxFPS 0'}
if ($kind -in 'Test','Bench','WalkTest'){$flags=@($flags | Where-Object {$_ -ne '-d3d11'})+@('-NullRHI')}
$rate=if($kind -eq 'Movie'){30}else{60}
$flags+=@('-unattended','-RenderOffscreen','-NoSound','-benchmark',"-fps=$rate","-SpanRun=$kind","-SpanOut=$Work\Reports\$Mode")
# The packaged executable uses the Windows GUI subsystem. Explicitly wait for it and read its exit code.
$launch=[System.Diagnostics.ProcessStartInfo]::new()
$launch.FileName=$exe
$launch.WorkingDirectory=Split-Path -Parent $exe
$launch.UseShellExecute=$false
$launch.CreateNoWindow=$true
$launch.WindowStyle=[System.Diagnostics.ProcessWindowStyle]::Hidden
foreach ($arg in $flags){$launch.ArgumentList.Add($arg)}
$child=[System.Diagnostics.Process]::Start($launch)
try {$child.WaitForExit();$status=$child.ExitCode} finally {$child.Dispose()}
if ($status -ne 0 -or !(Select-String -LiteralPath $log -SimpleMatch 'CLOUDSPAN_PASS' -Quiet)){throw "Run failed. See $log"}
Select-String -LiteralPath $log -Pattern 'CLOUDSPAN_' | ForEach-Object { $_.Line }
