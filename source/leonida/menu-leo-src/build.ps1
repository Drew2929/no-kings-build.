$ErrorActionPreference = "Stop"

$cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
if (-not $cmake) {
    $installed = "C:\Program Files\CMake\bin\cmake.exe"
    if (Test-Path -LiteralPath $installed -PathType Leaf) {
        $cmake = $installed
    }
}
if (-not $cmake) {
    throw "CMake is not installed or is not on PATH."
}

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$build = Join-Path $root "build"

& $cmake -S $root -B $build -A x64
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $cmake --build $build --config Release
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$mods = Join-Path $env:LOCALAPPDATA "victory\mods"
Write-Host ("Installed CheatMenuMod.dll into " + (Join-Path $mods "gta6-mod-sdk"))
if (-not (Test-Path -LiteralPath (Join-Path $mods "gta6-mod-sdk.dll") -PathType Leaf)) {
    Write-Warning ("The SDK host is not installed (" + (Join-Path $mods "gta6-mod-sdk.dll") + "): the menu will not load without it. See the README.")
}
