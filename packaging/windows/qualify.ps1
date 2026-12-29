[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Archive,
    [Parameter(Mandatory)][string]$Game,
    [Parameter(Mandatory)][string]$MesenCore,
    [Parameter(Mandatory)][ValidatePattern('^[1-9][0-9]*$')][string]$PackageRun,
    [Parameter(Mandatory)][ValidatePattern('^[0-9a-fA-F]{40}$')][string]$SourceCommit,
    [Parameter(Mandatory)][ValidateScript({ $_ -gt 0 -and ![double]::IsInfinity($_) })][double]$RefreshHz,
    [Parameter(Mandatory)][ValidateNotNullOrEmpty()][string]$Controller,
    [Parameter(Mandatory)][string]$OutputFile
)

$ErrorActionPreference = 'Stop'

function Assert-Offline {
    $connected = [Net.NetworkInformation.NetworkInterface]::GetAllNetworkInterfaces() |
        Where-Object { $_.OperationalStatus -eq 'Up' -and $_.NetworkInterfaceType -ne 'Loopback' }
    if ($connected) { throw 'Disconnect the network on the clean test machine before continuing.' }
}

function Read-Result([string]$Question, [string[]]$Choices = @('passed', 'failed')) {
    do {
        $answer = (Read-Host "$Question ($($Choices -join '/'))").Trim().ToLowerInvariant()
    } until ($answer -in $Choices)
    return $answer
}

$zip = Get-Item -LiteralPath $Archive
$rom = Get-Item -LiteralPath $Game
$mesen = Get-Item -LiteralPath $MesenCore
$recordPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputFile)
if (Test-Path -LiteralPath $recordPath) { throw 'Choose a new qualification record file.' }
if ($zip.PSIsContainer -or $rom.PSIsContainer -or [string]::IsNullOrWhiteSpace($Controller)) {
    throw 'Supply the candidate ZIP, the local 2048 ROM and the Xbox controller model used for the test.'
}
if ($mesen.PSIsContainer -or $mesen.Name -ne 'mesen_libretro.dll') {
    throw 'Supply the separately downloaded Windows x64 mesen_libretro.dll used by the Package run.'
}
$candidate = [regex]::Match($zip.Name, '^retroZ-([0-9]+\.[0-9]+\.[0-9]+(?:-rc\.[0-9]+)?)-windows-x64\.zip$')
if (!$candidate.Success) { throw 'Use the versioned Windows ZIP from the Package run.' }
$version = $candidate.Groups[1].Value
$digest = (Get-FileHash -LiteralPath $zip.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
$checksum = Get-Content -LiteralPath "$($zip.FullName).sha256" -Raw
if ($checksum.TrimEnd("`r", "`n") -cne "$digest  $($zip.Name)") {
    throw 'The ZIP checksum does not identify this exact candidate.'
}

$os = Get-CimInstance Win32_OperatingSystem
$build = [int]$os.BuildNumber
$processors = @(Get-CimInstance Win32_Processor)
if ($os.ProductType -ne 1 -or $os.Version -notlike '10.0.*' -or $build -lt 10240 -or
    ![Environment]::Is64BitOperatingSystem -or 9 -notin $processors.Architecture) {
    throw 'Use a clean Windows 10 or 11 x64 workstation.'
}
$windows = if ($build -ge 22000) { 11 } else { 10 }
$tokenGroups = & (Join-Path $env:SystemRoot 'System32/whoami.exe') /groups /fo csv /nh
if ($LASTEXITCODE -ne 0 -or !$tokenGroups) { throw 'Could not check the Windows account groups.' }
# The CSV includes the Administrators SID in an administrator's filtered UAC token.
if ($tokenGroups -match '"S-1-5-32-544"') {
    throw 'Sign in with a standard Windows user account for the test.'
}
Assert-Offline
$profile = Join-Path ([Environment]::GetFolderPath('ApplicationData')) 'retroZ/retroZ'
if (Test-Path -LiteralPath $profile) {
    throw 'This user already has a retroZ profile. Use a clean test machine or restore its clean snapshot.'
}
$graphics = @(Get-CimInstance Win32_VideoController |
    Where-Object { $_.Name -and $_.DriverVersion } |
    ForEach-Object { @{ gpu = $_.Name; driver = $_.DriverVersion } })
if (!$graphics.Count) { throw 'Windows did not report a GPU and driver for the test.' }
if ((Read-Result 'Confirm this test starts on a clean Windows installation without build tools') -ne 'passed') {
    throw 'Qualification requires a clean installation.'
}

$work = (New-Item -ItemType Directory (Join-Path ([IO.Path]::GetTempPath()) "retroZ qualification $([guid]::NewGuid())")).FullName
$install = Join-Path $work 'retroZ package'
$gameDigest = (Get-FileHash -LiteralPath $rom.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
Expand-Archive -LiteralPath $zip.FullName -DestinationPath $install
if ((Get-FileHash -LiteralPath $zip.FullName -Algorithm SHA256).Hash -ne $digest) {
    throw 'The ZIP changed during extraction.'
}
$exe = Join-Path $install 'retroz.exe'
$reported = & $exe --version
if ($LASTEXITCODE -ne 0 -or "$reported".Trim() -cne "retroZ $version") {
    throw 'The extracted executable did not report the candidate version.'
}
$coreDir = (New-Item -ItemType Directory -Path (Join-Path $profile 'cores') -Force).FullName
$core = Join-Path $coreDir 'mesen_libretro.dll'
Copy-Item -LiteralPath $mesen.FullName -Destination $core
$coreDigest = (Get-FileHash -LiteralPath $core -Algorithm SHA256).Hash.ToLowerInvariant()
$previousPreference = $ErrorActionPreference
try {
    # Windows PowerShell wraps retroZ's stderr logs as error records.
    $ErrorActionPreference = 'Continue'
    $launchLog = & $exe --data-dir (Join-Path $work 'CLI profile') --core $core `
        --frames 120 --hash --verbose $rom.FullName 2>&1 |
        ForEach-Object { $_.ToString() }
    $launchExit = $LASTEXITCODE
} finally {
    $ErrorActionPreference = $previousPreference
}
$launchLog | Set-Content -LiteralPath (Join-Path $work 'command-line-game.log') -Encoding utf8
if ($launchExit -ne 0 -or 'frames: 120' -notin $launchLog -or
    !($launchLog | Select-String -SimpleMatch "($core)")) {
    throw "The command-line game check failed. See $work."
}

Write-Host "Open retroZ Launcher.exe in Explorer under $install."
Write-Host "Add the folder containing $($rom.FullName) to the library and open 2048."
$checks = [ordered]@{
    launcher = Read-Result 'The Explorer launcher opened retroZ and the library opened the game'
    first_move = Read-Result 'Enter started 2048 and the arrow keys moved a tile'
    pause_resume = Read-Result 'Escape paused 2048 and play resumed on the same board'
    controller = Read-Result "Completed the start, move, pause and resume sequence with $Controller alone"
    save_reload = Read-Result 'F2 saved the board and F4 restored it after closing and reopening retroZ'
    upgrade = Read-Result 'A copied profile from the previous Windows release upgraded and reopened its save' @('passed', 'failed', 'unavailable')
}
if ($checks.upgrade -eq 'unavailable') {
    $note = (Read-Host 'Record why a previous Windows release was unavailable').Trim()
    if (!$note) { throw 'Record the reason the upgrade could not be tested.' }
    $checks['upgrade_note'] = $note
}
Assert-Offline
if ((Get-FileHash -LiteralPath $rom.FullName -Algorithm SHA256).Hash -ne $gameDigest) {
    throw 'The game file changed during the test.'
}
if ((Get-FileHash -LiteralPath $core -Algorithm SHA256).Hash -ne $coreDigest) {
    throw 'The installed Mesen DLL changed during the test.'
}

[ordered]@{
    tag = "v$version"
    package_run = $PackageRun
    source_commit = $SourceCommit.ToLowerInvariant()
    zip_sha256 = $digest
    windows = $windows
    edition = $os.Caption.Trim()
    build = $build
    architecture = 'x64'
    standard_user = $true
    offline = $true
    clean_install = $true
    graphics = $graphics
    refresh_hz = $RefreshHz
    controller = $Controller.Trim()
    game = $rom.Name
    game_sha256 = $gameDigest
    mesen_sha256 = $coreDigest
    recorded_utc = [DateTimeOffset]::UtcNow.ToString('o')
    checks = $checks
} | ConvertTo-Json -Depth 5 | Out-File -LiteralPath $recordPath -Encoding utf8 -NoClobber
Write-Host "Wrote $recordPath. The extracted package and command-line log are under $work."
if ('failed' -in $checks.Values) { exit 1 }
