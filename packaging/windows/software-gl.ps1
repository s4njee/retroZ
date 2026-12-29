[CmdletBinding()]
param([string]$OutputDirectory = 'build/windows-software-gl')

$ErrorActionPreference = 'Stop'
$output = (New-Item -ItemType Directory -Force $OutputDirectory).FullName
$version = '26.2.8'
$name = "mesa3d-$version-release-msvc.7z"
$archive = Join-Path $output $name
# Asset digest published with the mesa-dist-win release.
$expected = 'e4d6da116961fc5ab94c0b94ec3717a2f1c6fb93571d39f7544a20bb56c13c53'
if (!(Test-Path -LiteralPath $archive -PathType Leaf) -or
    (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $expected) {
    $download = Join-Path $output "$name.$([guid]::NewGuid()).download"
    try {
        $url = "https://github.com/pal1000/mesa-dist-win/releases/download/$version/$name"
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
& tar.exe -xf $archive -C $output 'x64/opengl32.dll' 'x64/libgallium_wgl.dll'
if ($LASTEXITCODE -ne 0) { throw "Could not extract the Windows software OpenGL driver." }
Write-Output (Join-Path $output 'x64')
