param([Parameter(Mandatory)][string]$Exe)
$ErrorActionPreference = 'Stop'
# Never send commands to a session owned by a previous launch.
if (Get-Process PaperEngine -ErrorAction SilentlyContinue) { throw 'Close the existing PaperEngine instance before testing.' }
$dir = Split-Path $Exe
$log = Join-Path $dir ("lifecycle-" + [guid]::NewGuid() + ".log")
function Run-Control($command) {
    $p = Start-Process -WindowStyle Hidden -PassThru -Wait $Exe -ArgumentList $command
    if ($p.ExitCode -ne 0) { throw "Control $command exited $($p.ExitCode)" }
}
function Wait-Log($pattern,$count=1) {
    $limit = [datetime]::UtcNow.AddSeconds(8)
    do {
        if (Test-Path -LiteralPath $log) {
            $hits = @(Select-String -LiteralPath $log -Pattern $pattern)
            if ($hits.Count -ge $count) { return $hits[-1].Line }
        }
        if ($app.HasExited) { throw "Process exited early with $($app.ExitCode)" }
        Start-Sleep -Milliseconds 80
    } while ([datetime]::UtcNow -lt $limit)
    throw "Timed out waiting for $pattern"
}
$bad = Start-Process -PassThru -WindowStyle Hidden -Wait $Exe -ArgumentList '--fps 1001'
if ($bad.ExitCode -ne 1) { throw 'Invalid FPS accepted' }
$app = Start-Process -WindowStyle Hidden -PassThru $Exe -ArgumentList "--preview --fps 144 --seconds 25 --log `"$log`""
try {
    Wait-Log 'ready mode=preview' | Out-Null
    $second = Start-Process -WindowStyle Hidden -PassThru -Wait $Exe -ArgumentList '--preview --seconds 1'
    if ($second.ExitCode -ne 3) { throw 'Duplicate instance accepted' }
    Run-Control '--pause'
    $paused = Wait-Log 'state=paused frames=(\d+)'
    Start-Sleep -Milliseconds 450
    Run-Control '--resume'
    $resumed = Wait-Log 'state=running frames=(\d+)'
    if (($paused -replace '.*frames=(\d+).*','$1') -ne ($resumed -replace '.*frames=(\d+).*','$1')) { throw 'Frame advanced during pause' }
    Run-Control '--reload'
    Wait-Log 'ready mode=preview' 2 | Out-Null
    Run-Control '--stop'
    if (!$app.WaitForExit(5000) -or $app.ExitCode -ne 0) { throw 'Unclean exit' }
    $summary = Get-Content -LiteralPath $log -Tail 1
    if ($summary -notmatch 'shutdown frames=[1-9]') { throw "Missing completed frame: $summary" }
    $again = Start-Process -PassThru -WindowStyle Hidden -Wait $Exe -ArgumentList "--preview --seconds 1 --log `"$log`""
    if ($again.ExitCode -ne 0) { throw 'Restart failed' }
} finally {
    if (!$app.HasExited) { Run-Control '--stop'; [void]$app.WaitForExit(5000) }
}
