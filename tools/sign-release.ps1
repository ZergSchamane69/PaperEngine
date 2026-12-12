[CmdletBinding(DefaultParameterSetName = 'Certificate')]
param(
    [Parameter(Mandatory)][string[]]$Files,
    [Parameter(Mandatory)][uri]$TimestampUrl,
    [Parameter(Mandatory)][string]$Publisher,
    [Parameter(Mandatory, ParameterSetName = 'Certificate')]
    [ValidatePattern('^[0-9a-fA-F]{40}$')][string]$CertificateThumbprint,
    [Parameter(Mandatory, ParameterSetName = 'ArtifactSigning')][string]$SigningDlib,
    [Parameter(Mandatory, ParameterSetName = 'ArtifactSigning')][string]$SigningMetadata,
    [string]$SignToolPath
)
$ErrorActionPreference = 'Stop'
if (!$TimestampUrl.IsAbsoluteUri -or $TimestampUrl.Scheme -notin 'https', 'http') {
    throw 'Use the signing provider RFC 3161 timestamp URL.'
}
if ([string]::IsNullOrWhiteSpace($Publisher)) { throw 'Expected certificate publisher is required.' }

if (!$SignToolPath) {
    $sdk = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits/10/bin'
    $tool = Get-ChildItem -LiteralPath $sdk -Directory |
        Where-Object { $_.Name -match '^10\.\d+\.\d+\.\d+$' } |
        Sort-Object { [version]$_.Name } -Descending |
        ForEach-Object { Join-Path $_.FullName 'x64/signtool.exe' } |
        Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } |
        Select-Object -First 1
    if (!$tool) { throw 'Windows SDK x64 SignTool was not found. Pass -SignToolPath.' }
    $SignToolPath = $tool
}
$tool = (Get-Item -LiteralPath $SignToolPath).FullName
$selector = if ($PSCmdlet.ParameterSetName -eq 'Certificate') {
    @('/s','My','/sha1',$CertificateThumbprint)
} else {
    @('/dlib',(Get-Item -LiteralPath $SigningDlib).FullName,
      '/dmdf',(Get-Item -LiteralPath $SigningMetadata).FullName)
}

$targets = foreach ($file in $Files) {
    $target = Get-Item -LiteralPath $file
    if ($target.PSIsContainer -or $target.Extension -notin '.exe', '.msi', '.msix') {
        throw "Unexpected Authenticode input: $file"
    }
    $target.FullName
}
foreach ($file in $targets) {
    & $tool sign /v /fd SHA256 /tr $TimestampUrl.AbsoluteUri /td SHA256 @selector $file
    if ($LASTEXITCODE -ne 0) { throw "SignTool signing or timestamping failed: $file" }
    & $tool verify /pa /all /v /tw $file
    if ($LASTEXITCODE -ne 0) { throw "SignTool verification failed: $file" }
    $result = Get-AuthenticodeSignature -LiteralPath $file
    if ($result.Status -ne 'Valid' -or !$result.TimeStamperCertificate) {
        throw "A valid signature with timestamp is required: $file"
    }
    $signer = $result.SignerCertificate
    $name = $signer.GetNameInfo([Security.Cryptography.X509Certificates.X509NameType]::SimpleName,$false)
    if ($name -cne $Publisher -or ($CertificateThumbprint -and $signer.Thumbprint -ne $CertificateThumbprint)) {
        throw "Unexpected signer for $file"
    }
}
