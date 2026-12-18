param(
    [string]$SteamExe,
    [string]$GogExe
)

$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
$assets = Join-Path $repo 'packaging/graphics'
$output = Join-Path $repo 'build/graphics-release'
$sources = @(
    'ddraw_proxy.cpp'
    'ExtendedFeatures/InterfaceScale/graphics_install.cpp'
    'ExtendedFeatures/InterfaceScale/input.cpp'
    'ExtendedFeatures/InterfaceScale/ui_hooks.cpp'
) | ForEach-Object { Join-Path $repo $_ }

$package = Join-Path $output 'Universal'
$objects = Join-Path $output 'Universal-objects'
$check = Join-Path $output 'Check'
$null = New-Item -ItemType Directory -Force -Path $package, $objects, $check
$dll = Join-Path $package 'ddraw.dll'
$executable = Join-Path $check 'graphics-check.exe'
$profiles = @{}
if ($SteamExe) { $profiles['Steam'] = (Resolve-Path -LiteralPath $SteamExe).Path }
if ($GogExe) { $profiles['GOG'] = (Resolve-Path -LiteralPath $GogExe).Path }
if ($profiles.Count -lt 2) { Write-Warning 'Pass both -SteamExe and -GogExe to verify both game builds.' }

Push-Location $objects
try {
    $definition = Join-Path $repo 'ddraw_proxy.def'
    $importLibrary = Join-Path $objects 'ddraw.lib'
    & cl.exe /nologo /std:c++17 /EHsc /O2 /MT /LD /Gy /Gw /W4 /WX @sources /link user32.lib /MACHINE:X86 /OPT:REF "/DEF:$definition" "/IMPLIB:$importLibrary" "/OUT:$dll"
    if ($LASTEXITCODE -ne 0) { throw 'Graphics build failed' }
} finally {
    Pop-Location
}

Push-Location $check
try {
    & cl.exe /nologo /std:c++17 /EHsc /O2 /MT /Gy /Gw /W4 /WX /DFTG_WINDOW_PROXY_TEST @sources /link user32.lib /MACHINE:X86 /OPT:REF "/OUT:$executable"
    if ($LASTEXITCODE -ne 0) { throw 'Graphics test build failed' }
    Copy-Item -LiteralPath $dll -Destination $check -Force
    & $executable
    if ($LASTEXITCODE -ne 0) { throw 'Graphics self-test failed' }
    foreach ($edition in $profiles.Keys) {
        $profilePath = $profiles[$edition]
        & $executable $profilePath $edition
        if ($LASTEXITCODE -ne 0) { throw "Graphics profile mismatch for $profilePath" }
    }
} finally {
    Pop-Location
}

$ini = Join-Path $package 'FTGWindow.ini'
$readme = Join-Path $package 'README.txt'
Copy-Item -LiteralPath (Join-Path $assets 'FTGWindow.ini') -Destination $ini -Force
Copy-Item -LiteralPath (Join-Path $assets 'README.txt') -Destination $readme -Force
$archive = Join-Path $output 'FTG-Graphics-Extender-1.0.0-beta.1.zip'
Compress-Archive -LiteralPath $dll, $ini, $readme -DestinationPath $archive -Force
Get-Item -LiteralPath $archive
