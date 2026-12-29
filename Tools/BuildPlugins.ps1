param(
    [string]$Engine=$env:UE59_ENGINE,
    [string]$Work="",
    [string]$Sdk=$env:UE_SDKS_ROOT,
    [ValidateSet("All","TwinLatch","SpanStress","SpanWalkway")][string]$Part="All",
    [switch]$Strict
)
# Every run gets a new, isolated output directory. RunUAT BuildPlugin clears its output before building.
$ErrorActionPreference="Stop"
$src=Split-Path -Parent $PSScriptRoot
if (!$Engine) {
    $Engine=@("$HOME\Epic Games\UE_5.9\Engine","$env:ProgramFiles\Epic Games\UE_5.9\Engine") |
        Where-Object { Test-Path "$_\Build\BatchFiles\RunUAT.bat" } | Select-Object -First 1
}
if (!$Engine){throw "Use -Engine pointing to UE_5.9\Engine."}
if (!$Work){$Work="$src\.work"}
$Work=[IO.Path]::GetFullPath($Work)
if (!$Sdk -and (Test-Path "$Work\SDK\HostWin64")){$Sdk="$Work\SDK"}
if ($Sdk){$env:UE_SDKS_ROOT=$Sdk}
$batch=Join-Path $Work ("Kits\"+[DateTime]::Now.ToString('yyyyMMdd-HHmmss')+"-"+[Guid]::NewGuid().ToString("N").Substring(0,6))
$env:TEMP="$Work\Temp"
$env:TMP=$env:TEMP
New-Item -ItemType Directory -Path $env:TEMP,"$batch\Input","$batch\Plugins" -Force | Out-Null
$names=@('TwinLatch','SpanStress','SpanWalkway')
foreach ($name in $names) {
    & robocopy "$src\Plugins\$name" "$batch\Input\$name" /E /XD Binaries Intermediate Saved __pycache__ /R:1 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8){throw "Copy failed. $name"}
}
Write-Host "CLOUDSPAN_KIT_ROOT $batch"
foreach ($name in $names){
    if ($Part -ne 'All' -and $Part -ne $name){continue}
    $dest="$batch\Plugins\$name"
    if (Test-Path -LiteralPath $dest){throw "Output must be new. $dest"}
    $options=@('-WaitForUATMutex','BuildPlugin',"-Plugin=$batch\Input\$name\$name.uplugin",
        "-Package=$dest",'-HostPlatforms=Win64','-TargetPlatforms=Win64','-Unattended','-NoP4','-utf8output')
    if ($Strict){$options+='-StrictIncludes'}
    if ($name -eq "SpanWalkway") {
        $options+=@("-Dependencies=$batch\Input\TwinLatch\TwinLatch.uplugin","-Dependencies=$batch\Input\SpanStress\SpanStress.uplugin")
    }
    # BuildPlugin does not forward -WaitMutex to UBT. Queue behind active engine builds when applicable.
    for ($attempt=1;$attempt -le 4;$attempt++){
        $running=Get-CimInstance -ClassName Win32_Process -Filter "Name='dotnet.exe'" -ErrorAction SilentlyContinue |
            Where-Object { $_.CommandLine -match 'UnrealBuildTool\.dll' }
        foreach ($job in $running) {
            Write-Host "Waiting for the current UnrealBuildTool process before building $name."
            Wait-Process -Id $job.ProcessId -ErrorAction SilentlyContinue
        }
        $record=Join-Path $batch "$name-$attempt.log"
        & "$Engine\Build\BatchFiles\RunUAT.bat" @options 2>&1 | Tee-Object -FilePath $record
        $status=$LASTEXITCODE
        if ($status -eq 0 -or !(Select-String -LiteralPath $record -SimpleMatch 'Failed (ConflictingInstance)' -Quiet)){break}
    }
    if ($status -ne 0 -or !(Test-Path -LiteralPath "$dest\Binaries\Win64\UnrealEditor-$name.dll")){
        throw "Build failed for $name."
    }
    # BuildPlugin resets this optional key. A project plugin enabled implicitly is also
    # counted in UBT's default set. Opt-in lets content-only hosts request a new game target.
    $file=Join-Path $dest "$name.uplugin"
    $descriptor=Get-Content -LiteralPath $file -Raw | ConvertFrom-Json -AsHashtable
    $descriptor['EnabledByDefault']=$false
    $descriptor | ConvertTo-Json -Depth 24 | Set-Content -LiteralPath $file -Encoding utf8
    Copy-Item -LiteralPath "$src\Plugins\$name\README.md" -Destination "$dest\README.md" -Force
    Write-Host "CLOUDSPAN_KIT_BUILT $name"
}
exit 0
