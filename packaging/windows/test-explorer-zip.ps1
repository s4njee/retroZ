# Extracts a ZIP with the Windows shell, the extractor behind File Explorer's "Extract All",
# and checks that every file arrives. Explorer rejects archives that other tools accept.
param(
    [Parameter(Mandatory)][string]$Archive,
    [int]$TimeoutSeconds = 120
)

$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $Archive).Path
Add-Type -AssemblyName System.IO.Compression.FileSystem
$expected = @{}
$zip = [IO.Compression.ZipFile]::OpenRead($source)
try {
    foreach ($entry in $zip.Entries) {
        if ($entry.Name) {
            $name = $entry.FullName.Replace('\', '/') -replace '^(\./)+', ''
            $expected[$name] = $entry.Length
        }
    }
} finally { $zip.Dispose() }
if (!$expected.Count) { throw 'The ZIP contains no files.' }

$target = Join-Path ([IO.Path]::GetTempPath()) ('retroz-explorer-' + [guid]::NewGuid())
New-Item -ItemType Directory $target | Out-Null
try {
    $shell = New-Object -ComObject Shell.Application
    $folder = $shell.NameSpace([object]$source)
    if (!$folder) { throw 'File Explorer cannot open the ZIP.' }
    # 4: no progress window, 16: yes to all, 1024: no error windows.
    $shell.NameSpace([object]$target).CopyHere($folder.Items(), 4 + 16 + 1024)

    # CopyHere can return before the files are written.
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    do {
        $wrong = @($expected.Keys | Where-Object {
            $file = Get-Item -LiteralPath (Join-Path $target $_) -ErrorAction SilentlyContinue
            !$file -or $file.Length -ne $expected[$_]
        })
        if (!$wrong.Count) { break }
        Start-Sleep -Milliseconds 500
    } while ((Get-Date) -lt $deadline)
    if ($wrong.Count) {
        throw "File Explorer did not extract $($wrong.Count) of $($expected.Count) files, such as $($wrong[0])."
    }
    Write-Output "Passed explorer-extract: File Explorer extracted all $($expected.Count) files"
} finally {
    Remove-Item -LiteralPath $target -Recurse -Force -ErrorAction SilentlyContinue
}
