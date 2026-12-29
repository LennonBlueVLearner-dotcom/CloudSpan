param(
    [string]$Mode="Build",
    [Parameter(Mandatory=$true)][string]$Work,
    [string]$Base="",
    [string]$Engine=$env:UE59_ENGINE,
    [string]$Sdk=$env:UE_SDKS_ROOT,
    [int]$Jobs=3,
    [int]$Width=1600,[int]$Height=900,
    [string]$Extra=""
)
$ErrorActionPreference="Stop"
$Work=[IO.Path]::GetFullPath($Work)
$homeDir=Join-Path $Work "Advisor"
$edition=Join-Path $homeDir "Edition"
$params=@("-B","-X","utf8","$PSScriptRoot/stage.py","--out",$edition)
if ($Base) { $params+=@("--base",$Base) }
& python @params
if ($LASTEXITCODE) { throw "Staging failed." }
if ($Mode -eq "Stage") {exit 0}
if (!$Sdk -and (Test-Path "$Work/SDK/HostWin64")) {$Sdk="$Work/SDK"}
& "$edition/Tools/Lab.ps1" -Mode $Mode -Work $homeDir -Jobs $Jobs -Engine $Engine -Sdk $Sdk -Width $Width -Height $Height -Extra $Extra
exit $LASTEXITCODE
