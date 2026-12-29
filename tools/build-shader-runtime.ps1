[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$OutputDirectory,
    [string]$Cache = 'build/librashader'
)

$ErrorActionPreference = 'Stop'
$version = '0.12.0'
$expectedHash = '4bf8cf2489d00848dcabbf2163204093776082da4217d5a5db45e4cbf335cedf'
$cacheDir = (New-Item -ItemType Directory -Force $Cache).FullName
$out = (New-Item -ItemType Directory -Force $OutputDirectory).FullName
$archive = Join-Path $cacheDir "librashader-$version.tar.gz"
$uri = "https://codeload.github.com/SnowflakePowered/librashader/tar.gz/refs/tags/librashader-v$version"
if (!(Test-Path -LiteralPath $archive) -or (Get-FileHash -LiteralPath $archive).Hash -ne $expectedHash) {
    $download = "$archive.download"
    Invoke-WebRequest -UseBasicParsing -Uri $uri -OutFile $download
    if ((Get-FileHash -LiteralPath $download).Hash -ne $expectedHash) {
        throw "Unexpected SHA-256 for $uri"
    }
    Move-Item -LiteralPath $download -Destination $archive -Force
}
tar.exe -xf $archive -C $cacheDir
if ($LASTEXITCODE -ne 0) { throw 'Could not extract librashader source.' }

$source = Join-Path $cacheDir "librashader-librashader-v$version"
$target = 'x86_64-pc-windows-msvc'
$targetDir = Join-Path $cacheDir 'target'
cargo build --manifest-path (Join-Path $source 'Cargo.toml') --target $target --target-dir $targetDir `
    --locked --release -p librashader-capi --no-default-features --features runtime-opengl
if ($LASTEXITCODE -ne 0) { throw 'Could not build librashader.' }
Copy-Item -LiteralPath (Join-Path $targetDir "$target/release/librashader_capi.dll") `
    -Destination (Join-Path $out 'librashader.dll')
Copy-Item -LiteralPath (Join-Path $source 'LICENSE.md') -Destination (Join-Path $out 'LICENSE.md')
