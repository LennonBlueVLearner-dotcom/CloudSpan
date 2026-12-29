param(
    [Parameter(Mandatory=$true)][string]$Work,
    [string]$Windows=""
)
# Use the ordinary Development executable in a separate process per lane.
$ErrorActionPreference='Stop'
$Work=[IO.Path]::GetFullPath($Work)
if(!$Windows){$Windows="$Work\Release\SpanStation-Win64"}
$Windows=(Resolve-Path -LiteralPath $Windows).Path
$out=Join-Path $Work 'Reports\StationDrive'
New-Item -ItemType Directory -Force -Path $out|Out-Null
$all=@()
function Add-ProbeKey([int]$Tick,[string]$Command){
    $script:queue+=('DEFER '*$Tick)+$Command
}
foreach ($lane in 'A','B'){
    $queue=@()
    if ($lane -eq 'A'){
        Add-ProbeKey 12 'Input.+key D'
        Add-ProbeKey 102 'getall SpanWalkway GroundedCharacters'
        Add-ProbeKey 121 'Input.+key SpaceBar'
        Add-ProbeKey 126 'Input.-key SpaceBar'
        Add-ProbeKey 139 'getall SpanWalkway GroundedCharacters'
        Add-ProbeKey 139 'getall CapsuleComponent RelativeLocation'
        Add-ProbeKey 193 'getall SpanWalkway GroundedCharacters'
        Add-ProbeKey 344 'Input.-key D'
        Add-ProbeKey 361 'getall CapsuleComponent RelativeLocation'
        Add-ProbeKey 361 'getall SpanWalkway bBroken'
        $samples=@(139,361)
        $states=@('airborne','delivered')
    }else{
        Add-ProbeKey 10 'Input.+key W'
        Add-ProbeKey 98 'Input.-key W'
        Add-ProbeKey 110 'Input.+key D'
        Add-ProbeKey 301 'Input.-key D'
        Add-ProbeKey 312 'getall SpanWalkway bBroken'
        Add-ProbeKey 312 'getall CapsuleComponent RelativeLocation'
        Add-ProbeKey 322 'Input.+key R'
        Add-ProbeKey 326 'Input.-key R'
        Add-ProbeKey 348 'getall SpanWalkway bBroken'
        Add-ProbeKey 348 'getall CapsuleComponent RelativeLocation'
        $samples=@(312,348)
        $states=@('fell','reset')
    }
    $log="$out\$lane.log"
    $flags=@('-NoSplash','-windowed','-NoScreenMessages','-RenderOffscreen',"-abslog=$log",'-unattended','-nosound',
        '-NoCrashDialog','-d3d11','-ResX=1280','-ResY=720','-ForceRes','-benchmark','-fps=60',
        '-benchmarkseconds=6.5',('-ExecCmds='+($queue -join ', ')))
    $start=[System.Diagnostics.ProcessStartInfo]::new()
    $start.FileName="$Windows\SpanStation.exe"
    $start.WorkingDirectory=$Windows
    $start.UseShellExecute=$false
    $start.WindowStyle=[System.Diagnostics.ProcessWindowStyle]::Hidden
    foreach($arg in $flags){$start.ArgumentList.Add($arg)}
    $p=[System.Diagnostics.Process]::Start($start)
    $p.WaitForExit()
    $status=$p.ExitCode
    $p.Dispose()
    $text=[IO.File]::ReadAllText($log)
    if ($status -ne 0 -or $text -match 'Log[^: ]+: Error:|Fatal error:|Command not recognized|Could not find Glyph Index|Failed to compile Material /Game/|StationForge'){
        throw "Game or asset error. Read $log"
    }
    $pos=[regex]::Matches($text,'PersistentLevel\.BP_LoadCart_C_\d+\.[^. \r\n]+\.RelativeLocation = \(X=([-0-9.]+),Y=([-0-9.]+),Z=([-0-9.]+)\)')
    if($pos.Count -ne 2){throw "Missing cart observations. Read $log"}
    if($lane -eq 'A'){
        $contact=[regex]::Matches($text,'PersistentLevel\.BP_PostBridge_C_\d+\.GroundedCharacters = (\d+)')
        $counts= @($contact |ForEach-Object {$_.Groups[1].Value})
        if(($counts -join ',') -ne "1,0,1" -or $text -notmatch 'PersistentLevel\.BP_PostBridge_C_\d+\.bBroken = False'){
            throw "Jump, contact or landing failed. Read $log"
        }
        Write-Host "STATION_DRIVE contact $counts"
    }else{
        $failures=[regex]::Matches($text,'PersistentLevel\.BP_FrailBridge_C_\d+\.bBroken = (True|False)')
        $bits=@($failures|ForEach-Object {$_.Groups[1].Value})
        if(($bits -join ',') -ne "True,False"){throw "Break or repair failed. Read $log"}
        Write-Host "STATION_DRIVE broken $bits"
    }
    for($i=0;$i -lt 2;++$i){
        $x=[double]::Parse($pos[$i].Groups[1].Value,[Globalization.CultureInfo]::InvariantCulture)
        $y=[double]::Parse($pos[$i].Groups[2].Value,[Globalization.CultureInfo]::InvariantCulture)
        $z=[double]::Parse($pos[$i].Groups[3].Value,[Globalization.CultureInfo]::InvariantCulture)
        $what=$states[$i]
        $ok=switch ($what) {
            'airborne' { [math]::Abs($x) -lt 800 -and $z -gt 130 -and $y -gt 200 }
            'delivered' { $x -gt 1200 -and $y -gt 200 -and [math]::Abs($z-92) -lt 5 }
            'fell' { $z -lt -500 -and $y -lt -200 }
            'reset' { [math]::Abs($x+1240) -lt 1 -and [math]::Abs($y-335) -lt 1 -and [math]::Abs($z-92) -lt 4 }
        }
        if(!$ok){throw "Unexpected $what ($x, $y, $z). See $log"}
        $all+=[pscustomobject]@{lane=$lane;frame=$samples[$i];state=$what;x_cm=$x;y_cm=$y;z_cm=$z;passed=1}
        Write-Host "STATION_DRIVE $what ($x, $y, $z)"
    }
}
$all |Export-Csv -LiteralPath "$out\StationDrive.csv" -Encoding utf8
Write-Host "STATION_DRIVE_OK"
exit 0
