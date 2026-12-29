param(
    [Parameter(Mandatory=$true)][string]$Work,
    [Parameter(Mandatory=$true)][string]$Archive,
    [string]$Engine=$env:UE59_ENGINE
)
$ErrorActionPreference="Stop"
if(!$Engine) {
    $Engine=@("$HOME\Epic Games\UE_5.9\Engine","$env:ProgramFiles\Epic Games\UE_5.9\Engine") |
        Where-Object { Test-Path "$_\Binaries\Win64\UnrealEditor-Cmd.exe" } | Select-Object -First 1
}
if(!$Engine) {throw 'Provide -Engine UE_5.9\Engine'}
$Work=[IO.Path]::GetFullPath($Work)
$kit=(Resolve-Path -LiteralPath $Archive).Path
$sha=(Get-FileHash -LiteralPath $kit).Hash.ToLowerInvariant()
if($sha -ne ((Get-Content -LiteralPath "$kit.sha256" -First 1) -split ' ')[0]){throw 'Kit digest mismatch.'}
$lab=Join-Path $Work ('Advisor\HostTests\'+[guid]::NewGuid().ToString('N').Substring(0,8))
Expand-Archive -LiteralPath $kit -DestinationPath $lab
$env:TEMP="$Work\Advisor\Temp";$env:TMP=$env:TEMP
New-Item -ItemType Directory -Force -Path $env:TEMP,"$lab\Content","$lab\Config","$Work\Advisor\DDC"|Out-Null
[Environment]::SetEnvironmentVariable('UE-LocalDataCachePath',"$Work\Advisor\DDC")
$project="$lab\Demo.uproject"
$manifest=[ordered]@{FileVersion=3;EngineAssociation='5.9';Plugins=@(
    @{Name='SpanStress';Enabled=$true},@{Name='SpanAdvisor';Enabled=$true},
    @{Name='PythonScriptPlugin';Enabled=$true;TargetAllowList=@('Editor')})}
$manifest|ConvertTo-Json -Depth 8|Set-Content -LiteralPath $project -Encoding utf8
$before=@{}
foreach ($p in 'SpanStress','SpanAdvisor'){
    $before[$p]=(Get-FileHash -LiteralPath "$lab\Plugins\$p\Binaries\Win64\UnrealEditor-$p.dll").Hash
}
Copy-Item -LiteralPath "$PSScriptRoot\check_kit.py" -Destination $lab
Write-Host "EDITOR_STAGE $lab"
$flags=@($project,'-NoRecompile','-NoCompile','-NoLiveCoding','-DDC=(Local)',"-LocalDataCachePath=$Work\Advisor\DDC",'-NoZenAutoLaunch','-NoP4','-NoAssetRegistryCache','-NoSaveLayout','-NoEpicPortal','-NoSplash','-NoSteam','-NoAnalytics','-NoCrashDialog','-NoSound','-unattended','-CoreLimit=4','-NullRHI','-run=pythonscript',"-script=$lab\check_kit.py","-abslog=$lab\Kit.log")
& "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe" @flags *> "$lab\Exec.log"
if($LASTEXITCODE -ne 0 -or !(Select-String -LiteralPath "$lab\Kit.log" -SimpleMatch 'SPANADVISOR_KIT_PASS' -Quiet)){
    Select-String -LiteralPath "$lab\Kit.log" -Pattern 'LogPython: Error|Error: |RuntimeError|Fatal error'|ForEach-Object Line|Select-Object -Last 14
    throw "Verify $lab\Kit.log"
}
foreach($p in $before.Keys){
    if((Get-FileHash -LiteralPath "$lab\Plugins\$p\Binaries\Win64\UnrealEditor-$p.dll").Hash -ne $before[$p]){throw "Changed $p"}
}
if(Test-Path -LiteralPath "$lab\Binaries"){throw 'Unexpected game binary'}
[ordered]@{archive_sha256=$sha;plugins_sha256=$before;project_binaries=$false;probe=(Select-String -LiteralPath "$lab\Kit.log" -SimpleMatch 'SPANADVISOR_KIT_PASS' | Select-Object -Last 1).Line} | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath "$lab\Host.json" -Encoding utf8
Get-Content "$lab\Host.json"
