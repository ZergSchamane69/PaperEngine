param(
    [Parameter(Mandatory)][string]$Exe,
    [ValidateSet('directwrite','directxtk')][string]$Renderer = 'directwrite',
    [ValidateSet('sample','desktop','paused','desktop-paused','covered','fullscreen','reload')][string]$Scene = 'sample',
    [ValidateRange(1,1000)][int]$Fps = 30,
    [ValidateRange(5,600)][int]$Seconds = 20,
    [string]$PresentMon,
    [string]$Config,
    [switch]$ProfileAnimation,
    [ValidateRange(2,60)][int]$Warmup = 2,
    [switch]$BoardPower,
    [switch]$SampleCpu,
    [switch]$ShowDesktop
)
$ErrorActionPreference = 'Stop'
if (-not ('PaperEngineCpuProbe' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class PaperEngineCpuProbe {
    [DllImport("kernel32", SetLastError=true)]
    public static extern bool QueryProcessCycleTime(IntPtr process, out ulong cycles);
    [DllImport("kernel32", SetLastError=true)]
    public static extern bool QueryThreadCycleTime(IntPtr thread, out ulong cycles);
    [DllImport("user32", CharSet=CharSet.Unicode)]
    public static extern IntPtr FindWindow(string name, string title);
    [DllImport("user32")]
    public static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
    [DllImport("kernel32", SetLastError=true)]
    public static extern IntPtr OpenThread(uint access, bool inherit, uint tid);
    [DllImport("kernel32")]
    public static extern bool CloseHandle(IntPtr handle);
}
'@
}
if (Get-Process PaperEngine -ErrorAction SilentlyContinue) { throw 'Close the existing instance before the benchmark.' }
$exePath = (Resolve-Path -LiteralPath $Exe).Path
$pausedScene = $Scene -in 'paused','desktop-paused'
$wallpaper = $Scene -in 'desktop','desktop-paused','covered','fullscreen','reload'
if ($ShowDesktop -and !$wallpaper) { throw 'ShowDesktop requires a wallpaper scene.' }
$label = if ($ShowDesktop -and $Scene -eq 'desktop') { 'desktop-visible' } else { $Scene }
$dir = Join-Path (Split-Path $exePath) ('metrics-' + $label + '-' + $Renderer + '-' + $Fps + '-' + (Get-Date -Format HHmmssfff))
[void](New-Item -ItemType Directory -Path $dir)
$log = Join-Path $dir 'app.log'
$argsApp = "--fps $Fps --renderer $Renderer --seconds $($Seconds + 90) --log `"$log`""
if (!$wallpaper) { $argsApp += ' --sample-1080' }
if ($Config) { $argsApp += ' --config "' + (Resolve-Path -LiteralPath $Config).Path + '"' }
if ($ProfileAnimation) { $argsApp += ' --profile-animation' }
$app = Start-Process -WindowStyle Hidden -PassThru -FilePath $exePath -ArgumentList $argsApp
function Control($flag) {
    if ($app.HasExited) { throw "Measured process exited ($($app.ExitCode))" }
    $c = Start-Process -PassThru -WindowStyle Hidden $exePath -ArgumentList $flag
    if (!$c.WaitForExit(5000)) { throw "$flag timed out" }
    if ($c.ExitCode) { throw "$flag failed" }
}
function Sample {
    $count = @(Select-String -LiteralPath $log ' sample frames=').Count
    Control '--stats'
    $limit = [datetime]::UtcNow.AddSeconds(4)
    do {
        $hits = @(Select-String -LiteralPath $log ' sample frames=')
        if ($hits.Count -gt $count) { return $hits[-1].Line }
        Start-Sleep -Milliseconds 20
    } while ([datetime]::UtcNow -lt $limit)
    throw 'App statistics unavailable'
}
function Release-Cover {
    if ($coverApp -and !$coverApp.HasExited) {
        [IO.File]::WriteAllText((Join-Path $dir 'cover.stop'),'stop')
        if (!$coverApp.WaitForExit(3000)) { throw 'Test cover did not close' }
    }
}
function Counters {
    $id = $app.Id
    try {
        $gpu = @(Get-CimInstance Win32_PerfRawData_GPUPerformanceCounters_GPUEngine -Filter "Name LIKE 'pid_${id}_%'")
        $threads = @(Get-CimInstance Win32_PerfRawData_PerfProc_Thread -Filter "IDProcess=$id")
        $systemCpu = Get-CimInstance Win32_PerfFormattedData_Counters_ProcessorInformation -Filter "Name='_Total'"
        return @{ gpu=$gpu; threads=$threads; systemCpu=$systemCpu }
    } catch { Write-Warning $_; return @{gpu=@(); threads=@()} }
}
try {
    $limit = [datetime]::UtcNow.AddSeconds(12)
    do {
        if ($app.HasExited -or [datetime]::UtcNow -gt $limit) { throw 'Renderer did not start' }
        Start-Sleep -Milliseconds 100
    } until ((Test-Path $log) -and (Select-String -Path $log -Pattern 'ready mode='))
    if ($wallpaper -and !(Select-String -Path $log -Pattern 'ready mode=wallpaper')) { throw 'Wallpaper fell back to preview' }
    if ($ShowDesktop) {
        $helper = Join-Path $PSScriptRoot '..\tests\desktop\expose_desktop.py'
        $exposeApp = Start-Process -WindowStyle Hidden -PassThru (Get-Command python.exe).Source -ArgumentList "-B `"$helper`" $($app.Id) `"$dir`" $($Seconds+$Warmup+65)" -RedirectStandardError (Join-Path $dir 'expose.err')
        $limit = [datetime]::UtcNow.AddSeconds(5)
        while (!(Test-Path "$dir\expose.ready")) {
            if ($exposeApp.HasExited -or [datetime]::UtcNow -gt $limit) { throw "Could not expose desktop; see $dir" }
            Start-Sleep -Milliseconds 50
        }
    }
    if ($pausedScene) { Control '--pause' }
    Start-Sleep -Seconds $Warmup
    $coverApp = $null
    if ($Scene -in 'covered','fullscreen') {
        $helper = Join-Path $PSScriptRoot '..\tests\desktop\cover_windows.py'
        $coverApp = Start-Process -WindowStyle Hidden -PassThru (Get-Command python.exe).Source -ArgumentList "-B `"$helper`" $($app.Id) $Scene `"$dir`" $($Seconds+20)" -RedirectStandardError (Join-Path $dir 'cover.err')
        $limit = [datetime]::UtcNow.AddSeconds(5)
        while (!(Test-Path "$dir\cover.ready")) {
            if ($coverApp.HasExited -or [datetime]::UtcNow -gt $limit) { throw "Cover failed to start; see $dir" }
            Start-Sleep -Milliseconds 50
        }
        if ($Scene -eq 'covered') {
            $limit = [datetime]::UtcNow.AddSeconds(4)
            while (!(Select-String -Path $log 'state=paused')) {
                if ($coverApp.HasExited -or [datetime]::UtcNow -gt $limit) { throw "Desktop coverage not detected; see $dir" }
                Start-Sleep -Milliseconds 100
            }
        } else { Start-Sleep -Milliseconds 1300 }
    }
    $before = Counters
    $ownerId = [uint32]0
    $controllerId = [PaperEngineCpuProbe]::GetWindowThreadProcessId(
        [PaperEngineCpuProbe]::FindWindow('PaperEngine.Spanning.Controller','PaperEngine Controller'),[ref]$ownerId)
    if ($ownerId -ne $app.Id) { throw 'Controller process mismatch' }
    $controller = [PaperEngineCpuProbe]::OpenThread(0x0800,$false,$controllerId)
    function CpuPoint {
        $p = [uint64]0
        $t = [uint64]0
        if (![PaperEngineCpuProbe]::QueryProcessCycleTime($app.Handle,[ref]$p) -or
            ![PaperEngineCpuProbe]::QueryThreadCycleTime($controller,[ref]$t)) { throw 'CPU cycles unavailable' }
        $ct = $app.Threads | Where-Object Id -eq $controllerId
        return @{ process=$p; controller=$t; threadSeconds=$ct.TotalProcessorTime.TotalSeconds;
            kernel=$app.PrivilegedProcessorTime.TotalSeconds; user=$app.UserProcessorTime.TotalSeconds }
    }
    $null = Sample
    if ($SampleCpu) {
        $helper = Join-Path $PSScriptRoot '..\tests\desktop\cpu_sampling.py'
        $cpuSampler = Start-Process -WindowStyle Hidden -PassThru (Get-Command python.exe).Source -ArgumentList "-B `"$helper`" $($app.Id) `"$dir/cpu.csv`" --seconds $($Seconds-1)" -RedirectStandardError "$dir/cpu.err"
    }
    $pm = $null
    if ($PresentMon) {
        $capture = Join-Path $dir 'presents.csv'
        $pm = Start-Process -PassThru -WindowStyle Hidden -FilePath $PresentMon -ArgumentList "--process_id $($app.Id) --session_name PaperEngine$($app.Id) --output_file `"$capture`" --timed $Seconds --terminate_after_timed --no_console_stats" -RedirectStandardError (Join-Path $dir 'presentmon.err') -RedirectStandardOutput (Join-Path $dir 'presentmon.out')
    }
    $app.Refresh()
    $cpu0 = $app.TotalProcessorTime.TotalSeconds
    $cycles0 = CpuPoint
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $watts = @()
    $reloads = 0
    if ($BoardPower -or $Scene -eq 'reload') {
        if ($BoardPower) { $smi = (Get-Command nvidia-smi.exe).Source }
        do {
            if ($Scene -eq 'reload' -and $reloads -lt 8) { Control '--reload'; ++$reloads }
            if ($BoardPower) {
                $raw = & $smi --id=0 --query-gpu=power.draw --format=csv,noheader,nounits
                $value = 0.0
                if ([double]::TryParse([string]$raw,[Globalization.NumberStyles]::Float,
                        [Globalization.CultureInfo]::InvariantCulture,[ref]$value)) { $watts += $value }
            }
            Start-Sleep -Milliseconds 950
        } while ($timer.Elapsed.TotalSeconds -lt $Seconds)
    } else { Start-Sleep -Seconds $Seconds }
    $app.Refresh()
    $cpu = $app.TotalProcessorTime.TotalSeconds - $cpu0
    $elapsed = $timer.Elapsed.TotalSeconds
    $cycles1 = CpuPoint
    $ws = $app.WorkingSet64
    $private = $app.PrivateMemorySize64
    $windowStats = Sample
    if ($cpuSampler -and (!$cpuSampler.WaitForExit(3000) -or $cpuSampler.ExitCode)) { throw "CPU sampler failed; see $dir" }
    $after = Counters
    Release-Cover
    $resumed = $null
    if ($pausedScene -or $Scene -eq 'covered') {
        if ($pausedScene) { Control '--resume' }
        Start-Sleep -Milliseconds 1500
        $resumed = Sample
        if ($windowStats -notmatch 'frames=0 presents=0 ' -or $resumed -notmatch 'presents=[1-9]') {
            throw 'Pause/resume verification failed'
        }
    }
    $engines = foreach ($engine in $after.gpu) {
        $old = $before.gpu | Where-Object Name -eq $engine.Name | Select-Object -First 1
        if ($old -and $engine.Timestamp_Sys100NS -gt $old.Timestamp_Sys100NS) {
            [pscustomobject]@{name=$engine.Name; pct=100.0*([double]$engine.RunningTime-[double]$old.RunningTime)/([double]$engine.Timestamp_Sys100NS-[double]$old.Timestamp_Sys100NS)}
        }
    }
    $busiest = $engines | Sort-Object pct -Descending | Select-Object -First 1
    $switches = $null
    if ($before.threads.Count -and $after.threads.Count) {
        $switches = 0.0
        foreach ($thread in $after.threads) {
            $old = $before.threads | Where-Object IDThread -eq $thread.IDThread | Select-Object -First 1
            if ($old -and $thread.Timestamp_Sys100NS -gt $old.Timestamp_Sys100NS) {
                $switches += 1e7*([double]$thread.ContextSwitchesPersec-[double]$old.ContextSwitchesPersec)/([double]$thread.Timestamp_Sys100NS-[double]$old.Timestamp_Sys100NS)
            }
        }
    }
    Control '--stop'
    if (!$app.WaitForExit(5000) -or $app.ExitCode) { throw 'Unclean app exit' }
    if ($pm -and (!$pm.WaitForExit(8000) -or $pm.ExitCode -ne 0)) { throw "PresentMon failed; see $dir" }
    $etw = $null
    if ($pm) {
        $events = @(if (Test-Path $capture) { Import-Csv -LiteralPath $capture })
        $displayed = @($events | Where-Object { $_.MsUntilDisplayed -match '^[0-9]' })
        $gputimes = @($events | Where-Object { $_.MsGPUBusy -match '^[0-9]' } |
                      ForEach-Object { [double]$_.MsGPUBusy })
        $chains = @($events | Group-Object SwapChainAddress)
        $etw = [ordered]@{presentEvents=$events.Count; withDisplayTime=$displayed.Count;
            swapchains=$chains.Count; swapchainEventCounts=@($chains | ForEach-Object Count);
            gpuBusyMsPerPresent=($gputimes | Measure-Object -Average).Average}
    }
    $result = [ordered]@{etw=$etw; scene=$label; renderer=$Renderer; fps=$Fps; seconds=$elapsed; warmup=$Warmup;
        processCycles=$cycles1.process-$cycles0.process; controllerCycles=$cycles1.controller-$cycles0.controller;
        controllerSeconds=$cycles1.threadSeconds-$cycles0.threadSeconds; kernelSeconds=$cycles1.kernel-$cycles0.kernel;
        userSeconds=$cycles1.user-$cycles0.user; measurementDirectory=$dir;
        systemPerformancePctEndpoints=@($before.systemCpu.PercentProcessorPerformance,$after.systemCpu.PercentProcessorPerformance);
        config=$Config; profileAnimation=[bool]$ProfileAnimation; cpuSeconds=$cpu;
        windowStats=$windowStats; resumeStats=$resumed; reloadRequests=$reloads;
        exeSHA256=(Get-FileHash -LiteralPath $exePath).Hash;
        cpuMachinePct=100*$cpu/$elapsed/[Environment]::ProcessorCount; workingSetBytes=$ws; privateBytes=$private;
        busiestGpuEngine=$busiest; persistentThreadContextSwitchesPerSecond=$switches;
        boardPowerSamples=$watts.Count; meanBoardWatts=($watts | Measure-Object -Average).Average;
        presentMonExit=$(if ($pm -and $pm.HasExited) {$pm.ExitCode}); summary=(Get-Content $log -Tail 1)}
    $result | ConvertTo-Json -Depth 3 | Set-Content (Join-Path $dir 'result.json') -Encoding utf8
    $result | ConvertTo-Json -Depth 3
} finally {
    if ($controller) { [void][PaperEngineCpuProbe]::CloseHandle($controller) }
    Release-Cover
    if ($exposeApp -and !$exposeApp.HasExited) {
        [IO.File]::WriteAllText((Join-Path $dir 'expose.stop'),'stop')
        if (!$exposeApp.WaitForExit(3000)) { Write-Warning 'Desktop exposure helper is still finishing' }
    }
    if (!$app.HasExited) { Control '--stop'; [void]$app.WaitForExit(5000) }
}
