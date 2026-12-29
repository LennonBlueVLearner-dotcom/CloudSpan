param(
    [Parameter(Mandatory=$true)][string]$Work,
    [int[]]$Rates=@(20,24,30,45,50,60,70)
)
$ErrorActionPreference="Stop"
$Work=[IO.Path]::GetFullPath($Work)
$play="$Work\Pack\Windows\CloudSpan\Binaries\Win64"
$dest="$Work\Reports\CharacterRates"
New-Item -Path $dest -ItemType Directory -Force | Out-Null
$all=@()
foreach ($rate in $Rates) {
    if ($rate -lt 15 -or $rate -gt 70){throw "The 290-frame input window in TrailTest is intended for 15 to 70 Hz."}
    $log="$dest\Trail-$rate.log"
    $args0=@('-windowed','-NoSplash','-NoScreenMessages','-RenderOffscreen',"-abslog=$log",'-unattended','-nosound',
      '-NoCrashDialog','-d3d11','-ResX=960','-ResY=540','-ForceRes','-benchmark',"-fps=$rate",'-SpanRun=TrailTest',"-SpanOut=$dest\$rate")
    $start=[System.Diagnostics.ProcessStartInfo]::new()
    $start.FileName="$play\CloudSpan.exe"
    $start.WorkingDirectory=$play
    $start.UseShellExecute=$false
    $start.WindowStyle=[System.Diagnostics.ProcessWindowStyle]::Hidden
    foreach($arg in $args0){$start.ArgumentList.Add($arg)}
    $p=[System.Diagnostics.Process]::Start($start)
    $p.WaitForExit()
    $status=$p.ExitCode
    $p.Dispose()
    if ($status -ne 0 -or !(Select-String -LiteralPath $log -SimpleMatch 'CLOUDSPAN_PASS TrailTest' -Quiet)){
        throw "Failed UE test at $rate Hz. See $log"
    }
    $rows=Import-Csv -LiteralPath "$dest\$rate\Trail.csv"
    if ($rows.Count -ne 856) {throw "Capture error at $rate Hz."}
    foreach ($kind in "run","assist","braced"){
        $part=@($rows|Where-Object run -eq $kind)
        $last=$part|Where-Object { $_.won -eq 1 -or $_.lost -eq 1 }|Select-Object -First 1
        $expectWin=[int]($kind -ne "run")
        $expectJumps=if($kind -eq 'assist'){2}else{0}
        if(!$last -or [int]$last.won -ne $expectWin -or [int]$last.lost -eq $expectWin -or [int]$last.jumps -ne $expectJumps){
            throw "Unexpected trial outcome: $kind at $rate Hz. See $log"
        }
        $max=($part|ForEach-Object {[double]$_.ratio}|Measure-Object -Maximum).Maximum
        $all+=[pscustomobject]@{hz=$rate;trial=$kind;first=[int]$part[0].frame;stop=[int]$last.frame;x_cm=$last.x_cm;peak=$max;jumps=$last.jumps;won=$last.won;lost=$last.lost;passed=([int]($status -eq 0))}
    }
    Write-Host "UE $rate Hz -> $status"
}
$all|Export-Csv -LiteralPath "$dest\CharacterRates.csv" -Encoding utf8 -NoTypeInformation
$all|Format-Table
if($all|Where-Object passed -eq 0){exit 1}
exit 0
