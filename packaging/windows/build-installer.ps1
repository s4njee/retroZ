[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Archive,
    [string]$OutputDirectory = 'out/windows',
    [string]$Compiler = 'ISCC.exe'
)

$ErrorActionPreference = 'Stop'
$zip = Get-Item -LiteralPath $Archive
if ($zip.Name -cnotmatch '^retroZ-([0-9]+\.[0-9]+\.[0-9]+(?:-rc\.[0-9]+)?)-windows-x64\.zip$') {
    throw 'Use a tagged Windows ZIP produced by packaging/windows/package.ps1.'
}
$version = $Matches[1]
$checksum = (Get-Content -LiteralPath "$($zip.FullName).sha256" -Raw).Trim()
$expected = '^(?<hash>[0-9a-fA-F]{64})  ' + [Regex]::Escape($zip.Name) + '$'
if ($checksum -cnotmatch $expected) { throw "Invalid checksum file for $($zip.Name)." }
$archiveHash = (Get-FileHash -LiteralPath $zip.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
if ($archiveHash -ne $Matches.hash) { throw "SHA-256 mismatch for $($zip.Name)." }

$iscc = (Get-Command $Compiler -CommandType Application).Source
$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
$temp = (Resolve-Path -LiteralPath ([IO.Path]::GetTempPath())).Path
$stage = (New-Item -ItemType Directory -Path (Join-Path $temp "retroz-installer-$([guid]::NewGuid())")).FullName
try {
    $payload = Join-Path $stage 'payload'
    Expand-Archive -LiteralPath $zip.FullName -DestinationPath $payload
    foreach ($relative in 'retroz.exe', 'retroZ Launcher.exe', 'README-WINDOWS.md', 'licenses/retroZ.txt') {
        if (!(Test-Path -LiteralPath (Join-Path $payload $relative) -PathType Leaf)) {
            throw "The Windows ZIP is missing $relative."
        }
    }
    foreach ($relative in 'cores', 'portable.txt', 'retroz.cfg', 'data') {
        if (Test-Path -LiteralPath (Join-Path $payload $relative)) {
            throw "Unexpected $relative in the tagged Windows ZIP."
        }
    }
    $resource = (Get-Item -LiteralPath (Join-Path $payload 'retroz.exe')).VersionInfo
    if ($resource.ProductName -cne 'retroZ' -or $resource.ProductVersion -cne $version) {
        throw 'The executable version does not match the tagged ZIP filename.'
    }
    $fileVersion = "$($resource.FileMajorPart).$($resource.FileMinorPart).$($resource.FileBuildPart).$($resource.FilePrivatePart)"
    $name = $zip.BaseName + '-setup'
    Write-Host "Building from $($zip.Name), SHA-256 $archiveHash"
    & $iscc "/DPayload=$payload" "/DDisplayVersion=$version" "/DResourceVersion=$fileVersion" `
        "/O$stage" "/F$name" (Join-Path $PSScriptRoot 'retroz.iss')
    if ($LASTEXITCODE -ne 0) { throw "Inno Setup exited with code $LASTEXITCODE." }

    $installer = Join-Path $stage "$name.exe"
    $hash = (Get-FileHash -LiteralPath $installer -Algorithm SHA256).Hash.ToLowerInvariant()
    Set-Content -LiteralPath "$installer.sha256" -Value "$hash  $name.exe" -Encoding ascii
    New-Item -ItemType Directory -Force -Path $output | Out-Null
    Move-Item -LiteralPath $installer, "$installer.sha256" -Destination $output -Force
    Write-Output (Join-Path $output "$name.exe")
} finally {
    if ((Split-Path -Parent $stage) -eq $temp) {
        Remove-Item -LiteralPath $stage -Recurse -Force
    }
}
