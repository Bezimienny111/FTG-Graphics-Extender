param(
    [string]$SteamExe,
    [string]$GogExe,
    [string]$VulkanInclude = "$env:VULKAN_SDK\Include",
    [switch]$BuildOnly
)

$ErrorActionPreference = 'Stop'

if (!(Test-Path -LiteralPath (Join-Path $VulkanInclude 'vulkan/vulkan.hpp'))) {
    throw 'Install Vulkan SDK or pass -VulkanInclude pointing to the Vulkan-Headers include directory.'
}
$VulkanInclude = (Resolve-Path -LiteralPath $VulkanInclude).Path
$repo = Split-Path -Parent $PSScriptRoot
$assets = Join-Path $repo 'packaging/graphics'
$output = Join-Path $repo 'build/graphics-beta17'
$sources = @(
    'ddraw_proxy.cpp'
    'ExtendedFeatures/renderer.cpp'
    'ExtendedFeatures/InterfaceScale/graphics_install.cpp'
    'ExtendedFeatures/InterfaceScale/input.cpp'
    'ExtendedFeatures/InterfaceScale/ui_hooks.cpp'
) | ForEach-Object { Join-Path $repo $_ }

$package = Join-Path $output 'Universal'
$objects = Join-Path $output 'Universal-objects'
$check = Join-Path $output 'Check'
$null = New-Item -ItemType Directory -Force -Path $package, $objects, $check
$dll = Join-Path $package 'ddraw.dll'
$restart = Join-Path $package 'FTGRestart.exe'
$executable = Join-Path $check 'graphics-check.exe'
$profiles = @{}
if ($SteamExe) { $profiles['Steam'] = (Resolve-Path -LiteralPath $SteamExe).Path }
if ($GogExe) { $profiles['GOG'] = (Resolve-Path -LiteralPath $GogExe).Path }
if (!$BuildOnly -and $profiles.Count -lt 2) { Write-Warning 'Pass both -SteamExe and -GogExe to verify both game builds.' }

Push-Location $objects
try {
    $compiler = Join-Path (Split-Path (Split-Path $VulkanInclude)) 'package/dist/node-devel/glslang.js'
    if (!(Test-Path -LiteralPath $compiler)) { $compiler = '@webgpu/glslang' }
    & node.exe (Join-Path $PSScriptRoot 'CompileMapShader.cjs') $compiler
    if ($LASTEXITCODE -ne 0) { throw 'Vulkan map shader build failed' }
    $shader = Join-Path $repo 'ExtendedFeatures/renderer.hlsl'
    foreach ($stage in @('vs_4_0', 'ps_4_0')) {
        $entry = if ($stage -eq 'vs_4_0') { 'Vertex' } else { 'Pixel' }
        & fxc.exe /nologo /T $stage /E $entry /Vn "ftg$entry" /Fh "ftg$entry.h" $shader
        if ($LASTEXITCODE -ne 0) { throw "Graphics shader build failed for $entry" }
    }
    $definition = Join-Path $repo 'ddraw_proxy.def'
    $importLibrary = Join-Path $objects 'ddraw.lib'
    & cl.exe /nologo "/I$objects" "/external:I$VulkanInclude" /external:W0 /bigobj /std:c++17 /EHsc /O2 /MT /LD /Gy /Gw /W4 /WX @sources /link user32.lib /MACHINE:X86 /OPT:REF "/DEF:$definition" "/IMPLIB:$importLibrary" "/OUT:$dll"
    if ($LASTEXITCODE -ne 0) { throw 'Graphics build failed' }
    $helper = Join-Path $repo 'ExtendedFeatures/FTGRestart.cpp'
    & cl.exe /nologo /std:c++17 /EHsc /O2 /MT /W4 /WX $helper /link user32.lib /MACHINE:X86 /SUBSYSTEM:WINDOWS "/OUT:$restart"
    if ($LASTEXITCODE -ne 0) { throw 'FTG restart helper build failed' }
} finally {
    Pop-Location
}

if (!$BuildOnly) {
    Push-Location $check
    try {
        & cl.exe /nologo "/I$objects" "/external:I$VulkanInclude" /external:W0 /bigobj /std:c++17 /EHsc /O2 /MT /Gy /Gw /W4 /WX /DFTG_WINDOW_PROXY_TEST @sources /link user32.lib /MACHINE:X86 /OPT:REF "/OUT:$executable"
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
}

$ini = Join-Path $package 'FTGWindow.ini'
$readme = Join-Path $package 'README.txt'
Copy-Item -LiteralPath (Join-Path $assets 'FTGWindow.ini') -Destination $ini -Force
Copy-Item -LiteralPath (Join-Path $assets 'README.txt') -Destination $readme -Force
$license = Join-Path $repo 'LICENSE'
$notes = Join-Path $assets 'RELEASE.md'
$archive = Join-Path $output 'FTG-Graphics-Extender-1.0.0-beta.17.zip'
Compress-Archive -LiteralPath $dll, $restart, $ini, $readme, $license, $notes -DestinationPath $archive -Force
$digest = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
[IO.File]::WriteAllText("$archive.sha256", "$digest  $(Split-Path -Leaf $archive)`n", [Text.Encoding]::ASCII)
Get-Item -LiteralPath $archive, "$archive.sha256"
