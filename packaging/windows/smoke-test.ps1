param(
    [Parameter(Mandatory)][string]$Archive,
    [string]$TestCore,
    [switch]$Small,
    [switch]$Shaders,
    [switch]$Signed
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$repo = Resolve-Path (Join-Path $PSScriptRoot '../..')
$work = New-Item -ItemType Directory (Join-Path ([IO.Path]::GetTempPath()) ('retroz smoke ' + [Guid]::NewGuid()))

function Confirm-StaticRuntime([string]$Binary) {
    $dependencies = (& dumpbin /NOLOGO /DEPENDENTS $Binary) -join "`n"
    if ($dependencies -match '(?i)\b(?:msvcp|msvcr|vcruntime|concrt)\d+[a-z0-9_]*\.dll\b') {
        throw "Requires a separate Visual C++ runtime: $Binary"
    }
}

try {
    Expand-Archive -LiteralPath $Archive -DestinationPath $work.FullName
    $app = Join-Path $work.FullName 'retroZ'
    $exe = Join-Path $app 'retroz.exe'
    if (!(Test-Path (Join-Path $app 'portable.txt') -PathType Leaf)) {
        throw 'The portable ZIP is missing the portable mode marker.'
    }
    $audit = @()
    if ($Small) { $audit += '--core-free' }
    python (Join-Path $repo 'tools/audit-package.py') $app @audit
    Confirm-StaticRuntime $exe
    if ($Signed -and (Get-AuthenticodeSignature $exe).Status -ne 'Valid') {
        throw 'The unpacked executable failed Authenticode verification.'
    }
    $version = & $exe --version
    if ($version -notmatch '^retroZ \d+\.\d+\.\d+') { throw "Invalid version: $version" }

    $runArgs = @('--headless', '--frames', '120', '--hash', '--verbose')
    if ($Small) {
        if (!$TestCore -or !(Test-Path $TestCore -PathType Leaf)) {
            throw 'A core-free smoke test requires the test core from this build.'
        }
        $runArgs += @('--core', (Resolve-Path $TestCore).Path, (Join-Path $repo 'tests/data/sample.rztest'))
    } else {
        $roms = Join-Path $work.FullName 'test-roms'
        python (Join-Path $repo 'tools/make-test-roms.py') $roms
        $runArgs += Join-Path $roms 'loop.sfc'
    }
    $result = (& $exe @runArgs) -join "`n"
    if ($result -notmatch 'frame-hash: [0-9a-f]+' -or $result -notmatch '(?m)^frames: 120\s*$') {
        throw "The unpacked application did not finish the test cartridge: $result"
    }
    if (!(Test-Path (Join-Path $app 'retroz-data/retroz.log') -PathType Leaf)) {
        throw 'The unpacked application did not write its log beside the portable executable.'
    }

    if ($Shaders) {
        $shader = Join-Path $app 'librashader.dll'
        Confirm-StaticRuntime $shader
        $runtime = [Runtime.InteropServices.NativeLibrary]::Load($shader)
        try {
            [void][Runtime.InteropServices.NativeLibrary]::GetExport($runtime, 'libra_instance_abi_version')
            [void][Runtime.InteropServices.NativeLibrary]::GetExport($runtime, 'libra_gl_filter_chain_create')
        } finally {
            [Runtime.InteropServices.NativeLibrary]::Free($runtime)
        }
        if (!(Get-ChildItem (Join-Path $app 'shaders') -Recurse -Filter '*.slangp' -File)) {
            throw 'The unpacked application is missing its starter shader presets.'
        }
    }
    Write-Output "Windows package smoke test passed: $version"
} finally {
    Remove-Item -LiteralPath $work.FullName -Force -Recurse
}
