[CmdletBinding(DefaultParameterSetName = 'Unsigned')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Certificate')]
    [ValidatePattern('^[0-9a-fA-F]{40}$')][string]$CertificateThumbprint,
    [Parameter(Mandatory, ParameterSetName = 'ArtifactSigning')][string]$SigningDlib,
    [Parameter(Mandatory, ParameterSetName = 'ArtifactSigning')][string]$SigningMetadata,
    [Parameter(Mandatory, ParameterSetName = 'Certificate')]
    [Parameter(Mandatory, ParameterSetName = 'ArtifactSigning')][uri]$TimestampUrl,
    [Parameter(Mandatory, ParameterSetName = 'Certificate')]
    [Parameter(Mandatory, ParameterSetName = 'ArtifactSigning')][string]$Publisher,
    [Parameter(ParameterSetName = 'Certificate')]
    [Parameter(ParameterSetName = 'ArtifactSigning')][string]$SignToolPath,
    [string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'build/windows-portable'
$dist = if ($OutputDirectory) { $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory) }
        else { Join-Path $root 'dist' }
$signed = $PSCmdlet.ParameterSetName -ne 'Unsigned'
$suffix = if ($signed) { '' } else { '-Unsigned' }
if ($signed -and ([string]::IsNullOrWhiteSpace($Publisher) -or !$TimestampUrl.IsAbsoluteUri -or
                  $TimestampUrl.Scheme -notin 'https', 'http')) {
    throw 'A publisher name and an RFC 3161 timestamp URL are required.'
}

$priorPublisher = $env:PAPER_RELEASE_PUBLISHER
try {
    $env:PAPER_RELEASE_PUBLISHER = $Publisher
    & "$PSScriptRoot/build.cmd" portable
    if ($LASTEXITCODE -ne 0) { throw 'Portable Release build failed.' }
} finally { $env:PAPER_RELEASE_PUBLISHER = $priorPublisher }

$version = (Get-Content -LiteralPath (Join-Path $build 'paper-version.txt') -Raw).Trim()
if ($version -notmatch '^\d+\.\d+\.\d+(?:\.\d+)?$') { throw 'Invalid CMake project version.' }
$destination = Join-Path $dist "PaperEngine-v${version}-Portable-Windows-x64$suffix.zip"
if ($signed -and ((Test-Path -LiteralPath $destination) -or (Test-Path -LiteralPath "$destination.sha256"))) {
    throw 'A release with this name already exists. Choose a new version or an empty -OutputDirectory.'
}

Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
[void][IO.Directory]::CreateDirectory($dist)
$temporary = Join-Path $dist ([guid]::NewGuid().ToString() + '.tmp')

$files = [ordered]@{
    'PaperEngine.Manager.exe' = Join-Path $build 'PaperEngine.Manager.exe'
    'PaperEngine.exe' = Join-Path $build 'PaperEngine.exe'
    'paperengine.json' = Join-Path $build 'paperengine.json'
    'segel.json' = Join-Path $build 'segel.json'
    'DirectXMath-LICENSE.txt' = Join-Path $build 'DirectXMath-LICENSE.txt'
    'SGP4-NOTICE.txt' = Join-Path $build 'SGP4-NOTICE.txt'
    'ERFA-LICENSE.txt' = Join-Path $build 'ERFA-LICENSE.txt'
    'horizons-v1.bin' = Join-Path $build 'horizons-v1.bin'
    'README.txt' = Join-Path $root 'docs/distribution/README.Portable.txt'
}

$stage = Join-Path $build ([guid]::NewGuid().ToString())
[void][IO.Directory]::CreateDirectory($stage)
try {
    foreach ($entry in $files.GetEnumerator()) {
        Copy-Item -LiteralPath $entry.Value -Destination (Join-Path $stage $entry.Key)
    }
    $binaries = @('PaperEngine.Manager.exe','PaperEngine.exe' | ForEach-Object { Join-Path $stage $_ })
    foreach ($file in $binaries) {
        $binary = Get-Item -LiteralPath $file
        if ($binary.VersionInfo.ProductName -ne 'PaperEngine' -or
            $binary.VersionInfo.OriginalFilename -cne $binary.Name -or
            $binary.VersionInfo.FileVersion -cne $version -or
            $binary.VersionInfo.ProductVersion -cne $version) {
            throw "Missing or inconsistent version resource: $file"
        }
        if ($signed -and $binary.VersionInfo.CompanyName -cne $Publisher) {
            throw "Release publisher does not match the version resource: $file"
        }
    }
    if ($signed) {
        $sign = @{Files=$binaries; TimestampUrl=$TimestampUrl; Publisher=$Publisher; SignToolPath=$SignToolPath}
        if ($CertificateThumbprint) { $sign.CertificateThumbprint = $CertificateThumbprint }
        else {
            $sign.SigningDlib = $SigningDlib
            $sign.SigningMetadata = $SigningMetadata
        }
        & "$PSScriptRoot/sign-release.ps1" @sign
    } else {
        foreach ($file in $binaries) {
            if ((Get-AuthenticodeSignature -LiteralPath $file).Status -ne 'NotSigned') {
                throw "Unsigned package requires an unsigned local build: $file"
            }
        }
    }
    $archive = [IO.Compression.ZipFile]::Open($temporary, [IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($name in $files.Keys) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $archive, (Join-Path $stage $name), $name, [IO.Compression.CompressionLevel]::Optimal)
        }
    } finally { $archive.Dispose() }
    Move-Item -LiteralPath $temporary -Destination $destination -Force:(!$signed)
    $hash = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $([IO.Path]::GetFileName($destination))" | Set-Content -LiteralPath "$destination.sha256" -Encoding ascii
    Get-Item -LiteralPath $destination
} finally {
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary }
    foreach ($name in $files.Keys) {
        $file = Join-Path $stage $name
        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
    }
    [IO.Directory]::Delete($stage)
}
