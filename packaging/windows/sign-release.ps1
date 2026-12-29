[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Archive,
    [Parameter(Mandatory)][string]$OutputDirectory
)

$ErrorActionPreference = 'Stop'
$source = (Get-Item -LiteralPath $Archive).FullName
$archiveName = [IO.Path]::GetFileName($source)
if ($archiveName -cnotmatch '^retroZ-[0-9]+\.[0-9]+\.[0-9]+-windows-x64\.zip$') {
    throw 'Signing expects a stable Windows x64 ZIP.'
}
$digest = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash.ToLowerInvariant()
if ((Get-Content -LiteralPath "$source.sha256" -Raw).TrimEnd() -cne "$digest  $archiveName") {
    throw 'The unsigned ZIP differs from its build checksum.'
}
if (!$env:WINDOWS_SIGNING_PFX -or !$env:WINDOWS_SIGNING_PASSWORD) {
    throw 'A stable Windows ZIP requires the release signing credentials.'
}

$sdk = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits/10/bin'
$signtool = Get-ChildItem -LiteralPath $sdk -Filter signtool.exe -Recurse -File |
    Where-Object { $_.Directory.Name -eq 'x64' -and $_.Directory.Parent.Name -match '^\d+\.\d+\.\d+\.\d+$' } |
    Sort-Object { [version]$_.Directory.Parent.Name } -Descending | Select-Object -First 1
if (!$signtool) { throw 'Install the Windows SDK with the x64 SignTool.' }

$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
$signedArchive = Join-Path $output $archiveName
if (Test-Path -LiteralPath $signedArchive) { throw 'Use an output directory without an existing release ZIP.' }
$stage = Join-Path ([IO.Path]::GetTempPath()) ('retroz-sign-stage-' + [guid]::NewGuid())
Expand-Archive -LiteralPath $source -DestinationPath $stage
$binaries = @('retroz.exe', 'retroZ Launcher.exe' | ForEach-Object {
    (Get-Item -LiteralPath (Join-Path $stage $_)).FullName
})

$store = 'Cert:\CurrentUser\My'
$existing = @(Get-ChildItem -LiteralPath $store | ForEach-Object Thumbprint)
$pfx = Join-Path ([IO.Path]::GetTempPath()) ('retroz-signing-' + [guid]::NewGuid() + '.pfx')
$imported = @()
try {
    $password = ConvertTo-SecureString $env:WINDOWS_SIGNING_PASSWORD -AsPlainText -Force
    $bytes = [Convert]::FromBase64String($env:WINDOWS_SIGNING_PFX)
    Remove-Item Env:WINDOWS_SIGNING_PFX, Env:WINDOWS_SIGNING_PASSWORD
    try {
        [IO.File]::WriteAllBytes($pfx, $bytes)
        $imported = @(Import-PfxCertificate -FilePath $pfx -Password $password -CertStoreLocation $store)
    } finally {
        [Array]::Clear($bytes, 0, $bytes.Length)
        if (Test-Path -LiteralPath $pfx) { Remove-Item -LiteralPath $pfx -Force }
    }

    $signers = @($imported | Where-Object HasPrivateKey)
    if ($signers.Count -ne 1) { throw 'The release PFX must contain exactly one signing key.' }
    $thumbprint = $signers[0].Thumbprint
    & $signtool.FullName sign /sha1 $thumbprint /s My /fd SHA256 `
        /tr http://timestamp.digicert.com /td SHA256 @binaries
    if ($LASTEXITCODE -ne 0) { throw 'Signing or timestamping the Windows executables failed.' }
    & $signtool.FullName verify /pa /tw @binaries
    if ($LASTEXITCODE -ne 0) { throw 'The timestamped Windows signatures did not verify.' }
} finally {
    foreach ($cert in $imported) {
        if ($cert.Thumbprint -in $existing) { continue }
        $certPath = Join-Path $store $cert.Thumbprint
        if ($cert.HasPrivateKey) { Remove-Item -LiteralPath $certPath -DeleteKey }
        else { Remove-Item -LiteralPath $certPath }
    }
}

New-Item -ItemType Directory -Force -Path $output | Out-Null
# Name the entries: File Explorer can't extract a ZIP whose paths start with "./", as "." makes.
$entries = @(Get-ChildItem -LiteralPath $stage -Force | ForEach-Object Name)
& tar.exe -a -cf $signedArchive -C $stage @entries
if ($LASTEXITCODE -ne 0) { throw 'Could not archive the signed Windows executables.' }
$digest = (Get-FileHash -LiteralPath $signedArchive -Algorithm SHA256).Hash.ToLowerInvariant()
Set-Content -LiteralPath "$signedArchive.sha256" -Value "$digest  $archiveName" -Encoding ascii
Write-Output $signedArchive
