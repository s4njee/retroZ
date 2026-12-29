[CmdletBinding()]
param(
    [string]$OutputDirectory = 'out/windows',
    [string]$ArchiveName,
    [string]$CoreCache = 'build/windows-cores-cache',
    [string]$ShaderRuntime,
    [string]$ReleaseTag
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
$cache = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($CoreCache)
if ($ShaderRuntime) { $ShaderRuntime = (Resolve-Path -LiteralPath $ShaderRuntime).Path }
if ($ReleaseTag) {
    if ($ReleaseTag -cnotmatch '^v[0-9]+\.[0-9]+\.[0-9]+(-rc\.[0-9]+)?$') {
        throw 'Use vX.Y.Z or vX.Y.Z-rc.N for ReleaseTag.'
    }
    $taggedName = "retroZ-$($ReleaseTag.Substring(1))-windows-x64.zip"
    if ($ArchiveName -and $ArchiveName -cne $taggedName) {
        throw "ArchiveName for $ReleaseTag must be $taggedName."
    }
    $ArchiveName = $taggedName
} elseif (!$ArchiveName) {
    $ArchiveName = 'retroZ-windows-x64.zip'
} elseif ($ArchiveName -match '^retroZ-[0-9]+\.[0-9]+\.[0-9]+(-rc\.[0-9]+)?-windows-x64\.zip$') {
    throw 'Pass ReleaseTag to build a versioned Windows ZIP.'
}
if ($ArchiveName -notmatch '^retroZ-[a-zA-Z0-9._-]+\.zip$') {
    throw 'Use a retroZ-*.zip filename for ArchiveName.'
}

function Invoke-PackageCommand([string]$Command, [string[]]$Arguments) {
    & $Command @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Command exited with code $LASTEXITCODE" }
}

function Stage-Dependencies([string]$Stage, [string]$Build) {
    if (!$env:VCToolsRedistDir) { throw 'Run from an x64 Visual Studio developer shell.' }
    $redist = Join-Path $env:VCToolsRedistDir 'x64'
    $available = @{}
    foreach ($dll in Get-ChildItem -LiteralPath $redist -Recurse -File -Filter '*.dll') {
        $available[$dll.Name] = $dll.FullName
    }
    $sdl = Join-Path $Build 'SDL3.dll'
    if (Test-Path -LiteralPath $sdl -PathType Leaf) { $available['SDL3.dll'] = $sdl }

    $system = Join-Path $env:SystemRoot 'System32'
    $pending = [System.Collections.Generic.Queue[string]]::new()
    foreach ($file in Get-ChildItem -LiteralPath $Stage -Recurse -File | Sort-Object FullName) {
        if ($file.Extension -in '.exe', '.dll') { $pending.Enqueue($file.FullName) }
    }
    $report = [System.Collections.Generic.List[string]]::new()
    while ($pending.Count) {
        $binary = $pending.Dequeue()
        $relative = $binary.Substring($Stage.Length + 1)
        $headers = @(Invoke-PackageCommand dumpbin.exe @('/nologo', '/headers', '/dependents', $binary))
        if (!($headers -match '^\s+8664 machine\b')) { throw "$relative is not a Windows x64 binary." }
        $report.Add($relative)
        $imports = $headers | Where-Object { $_ -match '^\s+[^\s]+\.dll\s*$' } |
            ForEach-Object { $_.Trim().ToLowerInvariant() } | Sort-Object -Unique
        foreach ($dll in $imports) {
            $rootCopy = Join-Path $Stage $dll
            $nearCopy = Join-Path ([IO.Path]::GetDirectoryName($binary)) $dll
            if (Test-Path -LiteralPath $nearCopy -PathType Leaf) {
                $resolution = $nearCopy.Substring($Stage.Length + 1)
            } elseif (Test-Path -LiteralPath $rootCopy -PathType Leaf) {
                $resolution = $dll
            } elseif ($available.ContainsKey($dll)) {
                Copy-Item -LiteralPath $available[$dll] -Destination $rootCopy
                $pending.Enqueue($rootCopy)
                $resolution = $dll
            } elseif ($dll -match '^(api|ext)-ms-win-') {
                $resolution = 'Windows API set'
            } elseif ($dll -notmatch '^(msvcr\d|msvcp|vcruntime|vccorlib|concrt|vcomp|vcamp|ucrtbased|sdl3\.)' -and
                    (Test-Path -LiteralPath (Join-Path $system $dll) -PathType Leaf)) {
                $resolution = 'Windows System32'
            } else {
                throw "$relative imports $dll, which is missing from the package and allowed Windows runtime."
            }
            $report.Add("  $dll -> $resolution")
        }
    }
    $report | Set-Content -LiteralPath (Join-Path $Build 'Testing/Temporary/WindowsImports.log') -Encoding utf8
}

$originalPath = $env:Path
$originalShaderTestDirectory = $env:RETROZ_TEST_LIBRASHADER_DIR
$originalShots = $env:RETROZ_SHOTS
Push-Location -LiteralPath $repo
try {
    $default7Zip = Join-Path $env:ProgramFiles '7-Zip'
    if (Test-Path (Join-Path $default7Zip '7z.exe')) { $env:Path += ";$default7Zip" }
    if (!(Get-Command openssl.exe -ErrorAction SilentlyContinue)) {
        $env:Path += ";$(Join-Path $env:ProgramFiles 'Git/usr/bin')" # signs the core download list
    }

    # The program checks the core download list with the key of the list built beside it.
    $coreFiles = (New-Item -ItemType Directory "build/windows-core-files-$([guid]::NewGuid())").FullName
    $catalog = Join-Path $coreFiles 'catalog'
    Invoke-PackageCommand python @('tools/fetch-cores.py', '--platform', 'windows-x86_64',
        '--cache', $cache, '--out', (Join-Path $coreFiles 'cores'),
        '--licenses', (Join-Path $coreFiles 'licenses'), '--catalog', $catalog)
    Invoke-PackageCommand cmake @('--preset', 'windows-release', '-DRETROZ_FETCH_SDL3=ON',
        '-DRETROZ_WARNINGS_AS_ERRORS=ON', "-DRETROZ_RELEASE_TAG=$ReleaseTag",
        "-DRETROZ_CORE_CATALOG_KEY=$((Join-Path $catalog 'public.der').Replace('\', '/'))")
    Invoke-PackageCommand cmake @('--build', '--preset', 'windows-release')
    $build = (Resolve-Path 'build/windows-release').Path
    if (!$env:RETROZ_SHOTS) {
        $shots = New-Item -ItemType Directory -Force (Join-Path $build 'Testing/Temporary/library-shots')
        $env:RETROZ_SHOTS = $shots.FullName
    }
    if ($ShaderRuntime) {
        $env:RETROZ_TEST_LIBRASHADER_DIR = Join-Path $build 'shader-check'
        $shaderDir = New-Item -ItemType Directory -Force (Join-Path $env:RETROZ_TEST_LIBRASHADER_DIR 'shaders')
        Copy-Item -LiteralPath $ShaderRuntime -Destination (Join-Path $shaderDir.FullName 'librashader.dll')
    }
    Invoke-PackageCommand ctest @('--preset', 'windows-release', '--output-junit',
        (Join-Path $build 'Testing/Temporary/windows-ctest.xml'))

    $stage = (New-Item -ItemType Directory "build/windows-stage-$([guid]::NewGuid())").FullName
    $licenses = (New-Item -ItemType Directory (Join-Path $stage 'licenses')).FullName
    Copy-Item -LiteralPath (Join-Path $build 'retroz.exe'), (Join-Path $build 'retroZ Launcher.exe'), `
        'README-WINDOWS.md' -Destination $stage
    Copy-Item -LiteralPath (Join-Path $build 'shaders') -Destination $stage -Recurse
    Copy-Item -LiteralPath 'LICENSE' -Destination (Join-Path $licenses 'retroZ.txt')
    Copy-Item -LiteralPath 'assets/zsnes/PROVENANCE.md' -Destination (Join-Path $licenses 'ZSNES-PROVENANCE.md')
    $thirdParty = (New-Item -ItemType Directory (Join-Path $licenses 'third-party')).FullName
    $notices = @{
        'Sources.md' = 'third_party/README.md'
        'SDL3.txt' = (Join-Path $build '_deps/sdl3-src/LICENSE.txt')
        'miniz.txt' = 'third_party/miniz/LICENSE'
        'libchdr.txt' = 'third_party/libchdr/LICENSE.txt'
        'lzma.txt' = 'third_party/libchdr/deps/lzma/LICENSE'
        'zlib.txt' = 'third_party/libchdr/deps/zlib/LICENSE'
        'zstd.txt' = 'third_party/libchdr/deps/zstd/LICENSE'
        'pugixml.txt' = 'third_party/pugixml/LICENSE.md'
        'snes_ntsc.txt' = 'third_party/snes-ntsc/COPYING.LGPL-2.1'
        'stb.txt' = 'third_party/stb/LICENSE'
        'IBM-Plex-Sans-OFL.txt' = 'assets/fonts/plex-sans/LICENSE.txt'
        'Inter-OFL.txt' = 'assets/fonts/xcalibur-inter/LICENSE.txt'
        'librashader-header.h' = 'third_party/librashader/librashader.h'
    }
    foreach ($notice in $notices.GetEnumerator()) {
        Copy-Item -LiteralPath $notice.Value -Destination (Join-Path $thirdParty $notice.Key)
    }
    if ($ShaderRuntime) {
        Copy-Item -LiteralPath $ShaderRuntime -Destination (Join-Path $stage 'librashader.dll')
        Copy-Item -LiteralPath 'third_party/librashader/LICENSE.MPL-2.0' `
            -Destination (Join-Path $thirdParty 'librashader-MPL-2.0.txt')
        Copy-Item -LiteralPath 'third_party/librashader/README.md' `
            -Destination (Join-Path $thirdParty 'librashader-source.md')
    }

    Copy-Item -LiteralPath (Join-Path $catalog 'core-catalog.ini'), (Join-Path $catalog 'core-catalog.sig'), `
        (Join-Path $coreFiles 'cores/fbneo-arcade.txt') -Destination $stage
    Copy-Item -LiteralPath (Join-Path $coreFiles 'licenses') -Destination (Join-Path $licenses 'cores') -Recurse
    $audit = @('tools/audit-package.py', $stage, '--layout', 'windows',
        '--sdl-source', (Join-Path $build '_deps/sdl3-src'))
    if ($ReleaseTag) {
        $audit += '--core-free'
    } else {
        Copy-Item -LiteralPath (Join-Path $coreFiles 'cores') -Destination $stage -Recurse
    }

    Stage-Dependencies $stage $build
    Invoke-PackageCommand python $audit

    New-Item -ItemType Directory -Force $output | Out-Null
    $zip = Join-Path $output $ArchiveName
    # Name the entries: File Explorer can't extract a ZIP whose paths start with "./", as "." makes.
    $entries = @(Get-ChildItem -LiteralPath $stage -Force | ForEach-Object Name)
    Invoke-PackageCommand tar.exe (@('-a', '-cf', $zip, '-C', $stage) + $entries)
    $hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
    Set-Content -LiteralPath "$zip.sha256" -Value "$hash  $ArchiveName" -Encoding ascii
    $symbols = Join-Path $output ([IO.Path]::GetFileNameWithoutExtension($ArchiveName) + '.pdb')
    Copy-Item -LiteralPath (Join-Path $build 'retroz.pdb') -Destination $symbols -Force
    Write-Output "$zip"
} finally {
    Pop-Location
    $env:Path = $originalPath
    $env:RETROZ_TEST_LIBRASHADER_DIR = $originalShaderTestDirectory
    $env:RETROZ_SHOTS = $originalShots
}
