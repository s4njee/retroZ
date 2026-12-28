param(
    [Parameter(Mandatory)][string]$OutDir,
    [switch]$Small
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
    Copy-Item (Join-Path $build '_deps/sdl3-src/LICENSE.txt') (Join-Path $payload 'SDL3-LICENSE.txt')
    Copy-Item (Join-Path $catalog 'core-catalog.ini') $payload
    Copy-Item (Join-Path $catalog 'core-catalog.sig') $payload
    Copy-Item -Recurse $licenses $payload
    if (!$Small) { Copy-Item -Recurse $cores $payload }
    Copy-Item (Join-Path $cores 'fbneo-arcade.txt') $payload
    & (Join-Path $payload 'retroz.exe') --version

    $name = if ($Small) { 'retroZ-windows-x86_64-small.zip' } else { 'retroZ-windows-x86_64.zip' }
    Compress-Archive -Path $payload -DestinationPath (Join-Path $out $name) -Force
} finally {
    Pop-Location
}
