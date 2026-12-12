param(
    [Parameter(Mandatory)][string]$PresentMon,
    [Parameter(Mandatory)][string]$Destination,
    [string]$Fixtures = 'build',
    [string]$Baseline = 'build/release-020/PaperEngine.exe',
    [string]$Candidate = 'build/release-021/PaperEngine.exe',
    [string]$Legacy = 'build/release/PaperEngine.exe'
)
$ErrorActionPreference = 'Stop'
$null = New-Item -ItemType Directory -Force -Path $Destination
$builds = @{ A=$Baseline; B=$Candidate; L=$Legacy }
$hashes = @{}
foreach ($version in $builds.Keys) {
    $hashes[$version] = (Get-FileHash -LiteralPath $builds[$version]).Hash
}
# Five counterbalanced A/B pairs for dense playback and the disputed 60-FPS CPU figures.
# Include the archived v0.1.1 wave in the latter blocks. Other scenarios get three pairs.
foreach ($case in 'dense-60','desktop-60','sample-60','cap-60','desktop-30','sample-30',
                  'torus-30','torus-60','paused-30','covered-30') {
    $kind,$hz = $case -split '-'
    $legacyWave = $case -in 'desktop-60','sample-60'
    $critical = $legacyWave -or $kind -eq 'dense'
    $pairs = if ($critical) { 5 } else { 3 }
    $seconds = if ($critical) { 30 } elseif ($kind -eq 'covered') { 8 } else { 15 }
    $scene = if ($kind -in 'sample','paused','covered') { $kind } else { 'desktop' }
    foreach ($i in 1..$pairs) {
        $order = if ($i%2) { 'A','B' } else { 'B','A' }
        if ($legacyWave) {
            # Rotate the legacy comparison to avoid always measuring it cold or last.
            if ($i%3 -eq 1) { $order = @('L')+$order }
            elseif ($i%3 -eq 2) { $order = @($order[0],'L',$order[1]) }
            else { $order += 'L' }
        }
        foreach ($version in $order) {
            $file = Join-Path $Destination "$case-$i-$version.json"
            if (Test-Path $file) {
                $prior = Get-Content -Raw -LiteralPath $file | ConvertFrom-Json
                if ($prior.exeSHA256 -ne $hashes[$version] -or $prior.warmup -ne 5 -or
                    $prior.fps -ne [int]$hz -or $prior.seconds -lt $seconds-.1) {
                    throw "Existing measurement differs from this run: $file"
                }
                continue
            }
            $parameters = @{ Exe=$builds[$version]; Scene=$scene; Fps=[int]$hz; Seconds=$seconds;
                Warmup=5; PresentMon=$PresentMon; ShowDesktop=$scene -in 'desktop','covered' }
            if ($kind -in 'dense','cap','torus') { $parameters.Config = Join-Path $Fixtures "020-$kind.json" }
            for ($attempt=1; $attempt -le 3; $attempt++) {
                $raw = & "$PSScriptRoot/measure.ps1" @parameters
                $row = $raw | ConvertFrom-Json
                $counts = $row.etw.swapchainEventCounts
                $range = $counts | Measure-Object -Minimum -Maximum
                $valid = switch ($scene) {
                    'desktop' { $counts.Count -eq 3 -and $range.Minimum -ge .97*$range.Maximum }
                    'sample' { $row.etw.presentEvents -gt 0 -and $row.etw.swapchains -eq 1 }
                    default { $row.etw.presentEvents -eq 0 }
                }
                if ($valid) {
                    $raw | Set-Content -LiteralPath "$file.tmp" -Encoding utf8
                    Move-Item -LiteralPath "$file.tmp" -Destination $file
                    Write-Output "$case pair $i build $version complete"
                    break
                }
                $raw | Set-Content -LiteralPath "$file.excluded-$attempt" -Encoding utf8
                if ($attempt -eq 3) { throw "Inconsistent exposure in $case ($version), see $file.excluded-*" }
            }
        }
    }
}
