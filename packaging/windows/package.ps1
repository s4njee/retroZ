param(
    [Parameter(Mandatory)][string]$OutDir,
    [switch]$Small,
    [string]$AssetName,
    [switch]$Sign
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
    cmake --preset windows-release -B $build -DRETROZ_FETCH_SDL3=ON -DRETROZ_WARNINGS_AS_ERRORS=ON "-DRETROZ_CORE_CATALOG_KEY=$catalog/public.der"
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
    $auditArgs = @('--layout', 'windows', '--sdl-source', $sdlSource)
    if ($Small) { $auditArgs += '--core-free' }
    python tools/audit-package.py $payload @auditArgs
    $exe = Join-Path $payload 'retroz.exe'
    if ($Sign) {
        if (!$env:WINDOWS_SIGNING_PFX -or !$env:WINDOWS_SIGNING_PASSWORD) {
            throw 'The tag release requires Windows signing credentials.'
        }
        $pfx = Join-Path $stage 'signing.pfx'
        try {
            [IO.File]::WriteAllBytes($pfx, [Convert]::FromBase64String($env:WINDOWS_SIGNING_PFX))
            $sdk = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits/10/bin'
            $signtool = Get-ChildItem $sdk -Filter signtool.exe -Recurse |
                Where-Object { $_.Directory.Name -eq 'x64' } | Sort-Object FullName -Descending |
                Select-Object -First 1
            if (!$signtool) { throw 'Windows SDK signtool.exe is required.' }
            & $signtool.FullName sign /f $pfx /p $env:WINDOWS_SIGNING_PASSWORD /fd SHA256 `
                /tr https://timestamp.digicert.com /td SHA256 $exe
            & $signtool.FullName verify /pa $exe
        } finally {
            Remove-Item $pfx -Force -ErrorAction SilentlyContinue
        }
    }
    & $exe --version

    $name = if ($AssetName) { $AssetName } elseif ($Small) { 'retroZ-windows-x86_64-small.zip' } else { 'retroZ-windows-x86_64.zip' }
    Compress-Archive -Path $payload -DestinationPath (Join-Path $out $name) -Force
} finally {
    Pop-Location
}
