[CmdletBinding()]
param(
    [string]$OutputDirectory = 'build/windows-software-gl',
    [ValidateSet('x64', 'arm64')][string]$Architecture = 'x64'
)

$ErrorActionPreference = 'Stop'
$output = (New-Item -ItemType Directory -Force $OutputDirectory).FullName
if ($Architecture -eq 'arm64') {
    # ApiTrace publishes a single WGL DLL with a statically linked runtime and LLVM.
    $name = 'mesa-llvmpipe-arm64-26.3.1.7z'
    $url = "https://github.com/apitrace/build-mesa/releases/download/26.3.1-1/$name"
    $expected = '103a59b009cd2ec808cacadbeff6a0facde5235ec0f5162abe9ffb1a9bfb6539'
} else {
    $version = '26.2.8'
    $name = "mesa3d-$version-release-msvc.7z"
    $url = "https://github.com/pal1000/mesa-dist-win/releases/download/$version/$name"
    $expected = 'e4d6da116961fc5ab94c0b94ec3717a2f1c6fb93571d39f7544a20bb56c13c53'
}
$archive = Join-Path $output $name
# Check the asset digest published with the upstream release before extracting.
if (!(Test-Path -LiteralPath $archive -PathType Leaf) -or
    (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $expected) {
    $download = Join-Path $output "$name.$([guid]::NewGuid()).download"
    try {
        Invoke-WebRequest -UseBasicParsing -TimeoutSec 120 -OutFile $download -Uri $url
        if ((Get-FileHash -LiteralPath $download -Algorithm SHA256).Hash -ne $expected) {
            throw "The $name download failed its SHA-256 check."
        }
        Move-Item -LiteralPath $download -Destination $archive -Force
    } finally {
        if (Test-Path -LiteralPath $download -PathType Leaf) {
            Remove-Item -LiteralPath $download
        }
    }
}

# Keep the test driver outside the package and install only the WGL libraries it needs.
$driver = Join-Path $output $Architecture
if ($Architecture -eq 'arm64') {
    New-Item -ItemType Directory -Force -Path $driver | Out-Null
    & tar.exe -xf $archive -C $driver 'opengl32.dll'
} else {
    & tar.exe -xf $archive -C $output 'x64/opengl32.dll' 'x64/libgallium_wgl.dll'
}
if ($LASTEXITCODE -ne 0) { throw "Could not extract the Windows software OpenGL driver." }
Write-Output $driver
