param(
    [string]$Work="",
    [string]$Edge="",
    [switch]$Screenshots
)
$ErrorActionPreference="Stop"
$src=Split-Path -Parent $PSScriptRoot
if (!$Work){$Work="$src\.work"}
if (!$Edge){
    $x86=[Environment]::GetFolderPath("ProgramFilesX86")
    $Edge=@("$x86\Microsoft\Edge\Application\msedge.exe","$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe") |
      Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
}
if (!$Edge) {throw "Use -Edge to specify the local browser."}
$dest=Join-Path ([IO.Path]::GetFullPath($Work)) 'WebQA'
python -B -X utf8 "$PSScriptRoot\prepare_report_checks.py" "$dest"
if($LASTEXITCODE -ne 0){throw 'Source review failed.'}
function Test-ReportPage([string]$Page, [int]$Width=1366, [int]$Height=1200){
    $url=([Uri](Resolve-Path -LiteralPath "$dest\ReportCheck\$Page.html").Path).AbsoluteUri
    $options=@('--headless=new','--disable-gpu','--no-first-run','--no-default-browser-check','--disable-background-networking','--disable-sync','--disable-extensions','--hide-scrollbars','--force-device-scale-factor=1','--virtual-time-budget=5500','--run-all-compositor-stages-before-draw',"--user-data-dir=$dest\Isolated","--window-size=$Width,$Height")
    if ($Page -eq "validate"){$options+='--dump-dom'}
    else{$options+="--screenshot=$dest\$Page.png"}
    $options+=$url
    $start=[System.Diagnostics.ProcessStartInfo]::new()
    $start.FileName=$Edge
    $start.UseShellExecute=$false
    $start.CreateNoWindow=$true
    $start.WindowStyle=[System.Diagnostics.ProcessWindowStyle]::Hidden
    $start.RedirectStandardOutput=$true
    $start.RedirectStandardError=$true
    foreach($arg in $options){$start.ArgumentList.Add($arg)}
    $browser=[System.Diagnostics.Process]::Start($start)
    $stdout=$browser.StandardOutput.ReadToEndAsync()
    $stderr=$browser.StandardError.ReadToEndAsync()
    $browser.WaitForExit()
    $raw=$stdout.GetAwaiter().GetResult()
    $diagnosis=$stderr.GetAwaiter().GetResult()
    $status=$browser.ExitCode
    $browser.Dispose()
    if($status -ne 0){throw "Cannot load $Page in Edge. $diagnosis"}
    if ($Page -ne "validate") {
        if(!(Test-Path -LiteralPath "$dest\$Page.png")){throw "Missing screenshot: $Page"}
        Write-Host "Saved $Page.png"
        return
    }
    $match=[regex]::Match($raw,'<pre id="probe">(.*?)</pre>')
    if (!$match.Success -or !$match.Groups[1].Value) {throw "No output from the test frames. $diagnosis"}
    $rows=[Net.WebUtility]::HtmlDecode($match.Groups[1].Value) | ConvertFrom-Json
    $rows | Select-Object width,ok,positions,variants,error | Format-Table
    if ($rows.Count -ne 5 -or ($rows|Where-Object { !$_.ok -or $_.positions -ne 1348 -or $_.variants -ne 480 })) {throw "UI validation failed."}
    Write-Host "CLOUDSPAN_REPORT_OK"
}
Test-ReportPage 'validate'
if($Screenshots){
    Test-ReportPage 'phone' 515 1440
    Test-ReportPage 'phone2' 515 1440
    Test-ReportPage 'phone4' 515 1450
    Test-ReportPage 'tablet' 736 1380
    Test-ReportPage 'pass4' 1280 840
    Test-ReportPage 'lower' 1200 1530
    Test-ReportPage 'inspect' 1210 1200
    Test-ReportPage 'station' 1290 860
    Test-ReportPage 'stationphone' 515 1030
}
