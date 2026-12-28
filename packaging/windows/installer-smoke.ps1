param([Parameter(Mandatory)][string]$Installer)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$install = Join-Path ([IO.Path]::GetTempPath()) ('retroz installer smoke ' + [Guid]::NewGuid())
$exe = Join-Path $install 'retroz.exe'
$uninstall = Join-Path $install 'Uninstall.exe'
$playerFile = Join-Path $install 'player-file.txt'

function Invoke-Installer([string]$Executable, [string]$Arguments) {
    $process = Start-Process -FilePath $Executable -ArgumentList $Arguments -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw "$Executable exited with status $($process.ExitCode)" }
}

try {
    Invoke-Installer (Resolve-Path $Installer).Path "/S /D=$install"
    $version = & $exe --version
    if ($version -notmatch '^retroZ \d+\.\d+\.\d+') { throw "Invalid installed version: $version" }
    if (Test-Path (Join-Path $install 'portable.txt')) { throw 'The installer selected portable mode.' }
    $association = Get-Item 'HKCU:\Software\Classes\.sfc\OpenWithProgids'
    if ('retroZ.Game' -notin $association.GetValueNames()) { throw 'The installer did not register SNES files.' }
    Set-Content $playerFile 'This file belongs to the player.'
    Invoke-Installer $uninstall '/S'
    if ((Test-Path $exe) -or !(Test-Path $playerFile)) { throw 'The uninstaller changed the wrong files.' }
    $association = Get-Item 'HKCU:\Software\Classes\.sfc\OpenWithProgids' -ErrorAction SilentlyContinue
    if ($association -and 'retroZ.Game' -in $association.GetValueNames()) {
        throw 'The uninstaller left the file association behind.'
    }
    Write-Output "Windows installer smoke test passed: $version"
} finally {
    if (Test-Path $uninstall) { Invoke-Installer $uninstall '/S' }
    if (Test-Path $install) { Remove-Item -LiteralPath $install -Recurse -Force }
}
