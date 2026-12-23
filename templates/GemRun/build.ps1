# Builds the game. Inside the engine's folder it is built together with the engine, and anywhere
# else with an installed Pillar SDK.
#   .\build.ps1                  Release
#   .\build.ps1 -Config Debug    Slower, but a debugger can follow every line
#   .\build.ps1 -Run             Starts the game afterwards
param(
    [ValidateSet("Release", "Debug")]
    [string]$Config = "Release",
    [switch]$Run
)

$parent = Join-Path $PSScriptRoot "..\.." # The engine or the SDK, if this folder was not moved
$inEngine = Test-Path "$parent\Pillar\src\Pillar.h"
$sdk = $env:PILLAR_SDK_DIR
if (-not $sdk) { $sdk = $parent }
if (-not $inEngine -and -not (Test-Path "$sdk\lib\cmake\Pillar\PillarConfig.cmake")) {
    Write-Host "No Pillar SDK found. Set PILLAR_SDK_DIR to its folder first:" -ForegroundColor Red
    Write-Host '  $env:PILLAR_SDK_DIR = "C:\path\to\PillarSDK"'
    exit 1
}

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = if (Test-Path $vswhere) { & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath }
    if (-not $vs) {
        Write-Host 'Visual Studio with "Desktop development with C++" is needed.' -ForegroundColor Red
        exit 1
    }
    & "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
}

if ($inEngine) {
    $source = (Resolve-Path $parent).Path
    $build = "$source\build\windows-$($Config.ToLower())" # As with the preset of that name
    $target = Split-Path $PSScriptRoot -Leaf
    $folder = "$source\bin\$Config-x64\$target"
} else {
    $source = $PSScriptRoot
    $build = $folder = "$PSScriptRoot\build\$Config"
    $target = "all"
}
if (-not $inEngine -or -not (Test-Path "$build\build.ninja")) {
    cmake -S $source -B $build -G Ninja "-DCMAKE_BUILD_TYPE=$Config" "-DPILLAR_SDK_DIR=$(Resolve-Path $sdk)"
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
}
cmake --build $build --target $target
if ($LASTEXITCODE) { exit $LASTEXITCODE }

$game = Get-ChildItem $folder -Filter *.exe | Select-Object -First 1
Write-Host "Done: $($game.FullName)" -ForegroundColor Green
if ($Run) { & $game.FullName }
