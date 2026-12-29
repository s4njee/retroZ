param(
    [Parameter(Mandatory)][string]$OutDir,
    [switch]$Small,
    [string]$AssetName,
    [switch]$Sign,
    [switch]$Installer,
    [switch]$SkipShaderRuntime
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$repo = Resolve-Path (Join-Path $PSScriptRoot '../..')
$out = (New-Item -ItemType Directory -Force $OutDir).FullName
$stage = (New-Item -ItemType Directory (Join-Path $out ('stage-' + [Guid]::NewGuid().ToString('N')))).FullName
$build = Join-Path $out 'build'
$catalog = Join-Path $stage 'catalog'
$cores = Join-Path $stage 'cores'
$licenses = Join-Path $stage 'core-licenses'
$payload = (New-Item -ItemType Directory (Join-Path $stage 'retroZ')).FullName

Push-Location $repo
try {
    python tools/fetch-cores.py --platform windows-x86_64 --out $cores --licenses $licenses --catalog $catalog
    cmake --preset windows-release -B $build -DRETROZ_FETCH_SDL3=ON -DRETROZ_WARNINGS_AS_ERRORS=ON `
        -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded "-DRETROZ_CORE_CATALOG_KEY=$catalog/public.der"
    cmake --build $build
    ctest --test-dir $build --output-on-failure

    Copy-Item (Join-Path $build 'retroz.exe') $payload
    $sdlDll = Join-Path $build 'SDL3.dll'
    if (Test-Path $sdlDll) { Copy-Item $sdlDll $payload }
    Copy-Item LICENSE $payload
    $sdlSource = Join-Path $build '_deps/sdl3-src'
    Copy-Item (Join-Path $sdlSource 'LICENSE.txt') (Join-Path $payload 'SDL3-LICENSE.txt')
    $notices = @{
        'miniz-LICENSE.txt' = 'third_party/miniz/LICENSE'
        'libchdr-LICENSE.txt' = 'third_party/libchdr/LICENSE.txt'
        'lzma-LICENSE.txt' = 'third_party/libchdr/deps/lzma/LICENSE'
        'zlib-LICENSE.txt' = 'third_party/libchdr/deps/zlib/LICENSE'
        'zstd-LICENSE.txt' = 'third_party/libchdr/deps/zstd/LICENSE'
        'pugixml-LICENSE.txt' = 'third_party/pugixml/LICENSE.md'
        'snes_ntsc-LICENSE.txt' = 'third_party/snes-ntsc/COPYING.LGPL-2.1'
        'stb-LICENSE.txt' = 'third_party/stb/LICENSE'
        'IBM-Plex-Sans-OFL.txt' = 'assets/fonts/plex-sans/LICENSE.txt'
        'Inter-OFL.txt' = 'assets/fonts/xcalibur-inter/LICENSE.txt'
        'ZSNES-PROVENANCE.md' = 'assets/zsnes/PROVENANCE.md'
    }
    foreach ($notice in $notices.GetEnumerator()) {
        Copy-Item $notice.Value (Join-Path $payload $notice.Key)
    }
    Copy-Item (Join-Path $catalog 'core-catalog.ini') $payload
    Copy-Item (Join-Path $catalog 'core-catalog.sig') $payload
    Copy-Item -Recurse $licenses $payload
    if (!$Small) { Copy-Item -Recurse $cores $payload }
    Copy-Item (Join-Path $cores 'fbneo-arcade.txt') $payload
    New-Item -ItemType File (Join-Path $payload 'portable.txt') | Out-Null
    Copy-Item -Recurse shaders/presets (Join-Path $payload 'shaders')
    if (!$SkipShaderRuntime) {
        $bash = Join-Path $env:ProgramFiles 'Git/bin/bash.exe'
        $cl = (Get-Command cl.exe -ErrorAction Stop).Source
        $msvcLinker = Join-Path (Split-Path $cl) 'link.exe'
        $previousLinker = $env:CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_LINKER
        try {
            # Git Bash puts its own link.exe on PATH before the developer shell's linker.
            $env:CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_LINKER = $msvcLinker
            & $bash tools/build-shader-runtime.sh $payload (Join-Path $out 'shader-build')
        } finally {
            $env:CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_LINKER = $previousLinker
        }
        Copy-Item third_party/librashader/LICENSE.MPL-2.0 (Join-Path $payload 'librashader-MPL-2.0.txt')
        Copy-Item third_party/librashader/README.md (Join-Path $payload 'librashader-source.md')
    }
    $auditArgs = @('--layout', 'windows', '--sdl-source', $sdlSource)
    if ($Small) { $auditArgs += '--core-free' }
    python tools/audit-package.py $payload @auditArgs
    $exe = Join-Path $payload 'retroz.exe'
    $signScript = Join-Path $PSScriptRoot 'sign.ps1'
    if ($Sign) { & $signScript $exe }
    $versionText = & $exe --version
    if ($versionText -match '^retroZ (\d+\.\d+\.\d+)') {
        $version = $Matches[1]
    } else {
        throw "Invalid version: $versionText"
    }

    $name = if ($AssetName) { $AssetName } elseif ($Small) { 'retroZ-windows-x86_64-small.zip' } else { 'retroZ-windows-x86_64.zip' }
    $archive = Join-Path $stage $name
    Compress-Archive -Path $payload -DestinationPath $archive
    $smoke = @{ Archive = $archive; TestCore = (Join-Path $build 'tests/cores/retroz_testcore.dll') }
    if ($Small) { $smoke.Small = $true }
    if (!$SkipShaderRuntime) { $smoke.Shaders = $true }
    if ($Sign) { $smoke.Signed = $true }
    & packaging/windows/smoke-test.ps1 @smoke
    if ($Installer) {
        $uninstall = Join-Path $stage 'uninstall-files.nsh'
        $remove = @(Get-ChildItem $payload -Recurse -File | Where-Object Name -ne 'portable.txt' | ForEach-Object {
            $relative = [IO.Path]::GetRelativePath($payload, $_.FullName).Replace('$', '$$')
            'Delete "$INSTDIR\' + $relative + '"'
        })
        $remove += Get-ChildItem $payload -Recurse -Directory | Sort-Object { $_.FullName.Length } -Descending | ForEach-Object {
            $relative = [IO.Path]::GetRelativePath($payload, $_.FullName).Replace('$', '$$')
            'RMDir "$INSTDIR\' + $relative + '"'
        }
        $remove | Set-Content $uninstall -Encoding utf8BOM

        $setup = Join-Path $stage ([IO.Path]::GetFileNameWithoutExtension($name) + '-setup.exe')
        $compiler = Join-Path ${env:ProgramFiles(x86)} 'NSIS/makensis.exe'
        if (!(Test-Path $compiler)) { $compiler = (Get-Command makensis.exe -ErrorAction Stop).Source }
        $definitions = @("/DVERSION=$version", "/DOUTPUT_FILE=$setup", "/DPAYLOAD_DIR=$payload", "/DUNINSTALL_FILES=$uninstall")
        if ($Sign) {
            $signCommand = '"' + (Join-Path $PSHOME 'pwsh.exe') + '" -NoProfile -NonInteractive -File "' + $signScript + '"'
            $definitions += "/DSIGN_COMMAND=$signCommand"
        }
        & $compiler /WX @definitions (Join-Path $PSScriptRoot 'retroz.nsi')
        if ($Sign) { & $signScript $setup }
        Move-Item -Force $setup $out
    }
    Move-Item -Force $archive (Join-Path $out $name)
} finally {
    Pop-Location
}
