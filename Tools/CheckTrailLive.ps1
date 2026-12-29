param(
    [Parameter(Mandatory=$true)][string]$Work,
    [string]$Windows="",
    [int[]]$Rates=@(75,90,120,144,165,240)
)
# Exercise the ordinary player path through EnhancedInput in a Development game.
# The fixed number of frames per second controls simulated time, not render throughput.
$ErrorActionPreference="Stop"
$Work=[IO.Path]::GetFullPath($Work)
if(!$Windows){$Windows="$Work\Pack\Windows"}
$binary=(Resolve-Path -LiteralPath "$Windows\CloudSpan\Binaries\Win64\CloudSpan.exe").Path
$out="$Work\Reports\TrailLive"
New-Item -ItemType Directory -Path $out -Force | Out-Null
function Get-QueuedInput([int]$Ticks,[string]$Text) {
    return ('DEFER '*$Ticks)+$Text
}
$all=@()
foreach($hz in $Rates) {
    if ($hz -lt 30 -or $hz -gt 240) {throw "Use 30..240 Hz to keep the console queue within the Windows command line limit."}
    foreach($mode in "run","assist","braced"){
        $commands=@()
        $key=if($mode -eq "assist"){"G"}elseif($mode -eq "braced"){"One"}else{""}
        if ($key) {
            $commands+=Get-QueuedInput 5 "Input.+key $key"
            $commands+=Get-QueuedInput 8 "Input.-key $key"
        }
        $commands+=Get-QueuedInput 12 'Input.+key D'
        $finish=12+[int]($hz*4.8)
        $commands+=Get-QueuedInput $finish 'getall CapsuleComponent RelativeLocation'
        $commands+=Get-QueuedInput $finish 'getall SpanWalkway bBroken'
        $tag="$mode-$hz"
        if ($hz -eq 90) { $commands+=Get-QueuedInput $finish "shot filename=$out/$tag.png -nosuffix" }
        $log="$out\$tag.log"
        $flags=@('-NoSplash','-windowed','-NoScreenMessages','-RenderOffscreen',"-abslog=$log",'-unattended','-nosound',
            '-NoCrashDialog','-d3d11','-ResX=1280','-ResY=720','-ForceRes','-benchmark',"-fps=$hz",
            '-benchmarkseconds=5.5','-SpanFresh','-SpanTrail',('-ExecCmds='+($commands -join ', ')))
        $start=[System.Diagnostics.ProcessStartInfo]::new()
        $start.FileName=$binary
        $start.WorkingDirectory=Split-Path -Parent $binary
        $start.UseShellExecute=$false
        $start.WindowStyle=[System.Diagnostics.ProcessWindowStyle]::Hidden
        foreach($arg in $flags){$start.ArgumentList.Add($arg)}
        $p=[System.Diagnostics.Process]::Start($start)
        $p.WaitForExit()
        $status=$p.ExitCode
        $p.Dispose()
        $text=[IO.File]::ReadAllText($log)
        $location=[regex]::Match($text,'PersistentLevel\.Character_\d+\.CollisionCylinder\.RelativeLocation = \(X=([-0-9.]+),Y=([-0-9.]+),Z=([-0-9.]+)\)')
        $state=[regex]::Match($text,'PersistentLevel\.BP_(Frail|Post)Bridge_C_\d+\.bBroken = (True|False)')
        if ($status -ne 0 -or !$location.Success -or !$state.Success -or $text -match 'Log[^: ]+: Error:|Fatal error:|Command not recognized') {
            throw "Game trace failed. Read $log"
        }
        $x=[double]::Parse($location.Groups[1].Value,[Globalization.CultureInfo]::InvariantCulture)
        $z=[double]::Parse($location.Groups[3].Value,[Globalization.CultureInfo]::InvariantCulture)
        $broken=$state.Groups[2].Value -eq 'True'
        $weak=$state.Groups[1].Value -eq 'Frail'
        $goal=($x -gt 976 -and $z -gt 91 -and $z -lt 94)
        $fall=($x -lt 976 -and $z -lt -56)
        if($weak -ne ($mode -ne 'braced') -or $broken -ne ($mode -eq 'run') -or ($broken -and !$fall) -or (!$broken -and !$goal)){
            throw "Unexpected outcome $tag, x=$x z=$z broken=$broken weak=$weak. Read $log"
        }
        $all+=[pscustomobject]@{hz=$hz;trial=$mode;sample=$finish;x_cm=$x;z_cm=$z;broken=[int]$broken;at_goal=[int]$goal;passed=1}
        Write-Host "LIVE_OK $tag X=$x Z=$z broken=$broken"
    }
}
$all|Export-Csv -LiteralPath "$out\LiveRates.csv" -Encoding utf8 -NoTypeInformation
Write-Host "LIVE_PASS $($all.Count)"
exit 0
