param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release",
    [switch]$SkipDeploy,
    [string]$QtRoot = "D:\Programming\Qt\6.11.2\msvc2022_64",
    [switch]$CleanBuild
)

$ErrorActionPreference = "Stop"

$projectRoot = Split-Path -Parent $PSScriptRoot
$qtInstallRoot = Split-Path -Parent (Split-Path -Parent $QtRoot)
$cmake = Join-Path $qtInstallRoot "Tools\CMake_64\bin\cmake.exe"
$ninja = Join-Path $qtInstallRoot "Tools\Ninja\ninja.exe"
$qtConfig = Join-Path $QtRoot "lib\cmake\Qt6\Qt6Config.cmake"
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"

foreach ($required in @($cmake, $ninja, $qtConfig, $vswhere)) {
    if (-not (Test-Path -LiteralPath $required)) {
        throw "Missing build dependency: $required"
    }
}

$vcvars = & $vswhere `
    -latest `
    -products * `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
    -find "VC\Auxiliary\Build\vcvars64.bat"
if (-not $vcvars) {
    throw "MSVC x64 tools were not found."
}

$preset = if ($Configuration -eq "Debug") { "qt-debug" } else { "qt-release" }
# CMake detects the localized /showIncludes prefix during configuration.
# With a GBK console it can decode MSVC's UTF-8 output twice, leaving Ninja
# unable to recognize any header dependencies on later incremental builds.
$originalCodePage = (chcp.com) -replace '\D', ''
$command = 'call "{0}" >nul && chcp.com 65001 >nul && set VSLANG=1033&& set "QT_ROOT={1}" && "{2}" --preset {3} --fresh -DCMAKE_CXX_FLAGS_DEBUG="/Z7 /Ob0 /Od /RTC1" && "{2}" --build --preset {3}' -f $vcvars, $QtRoot, $cmake, $preset
if ($CleanBuild) { $command += ' --clean-first' }

Push-Location -LiteralPath $projectRoot
try {
    cmd.exe /d /s /c $command
    if ($LASTEXITCODE -ne 0) {
        throw "Qt build failed with exit code $LASTEXITCODE"
    }

    # A stale object with zero recorded includes can link successfully even
    # after its class layout changes. Check a representative allocation site
    # with the same Ninja binary CMake used (the VS and Qt versions may differ).
    $buildDir = "build\$preset"
    $generator = Select-String -LiteralPath "$buildDir\CMakeCache.txt" -Pattern '^CMAKE_MAKE_PROGRAM:[^=]+=(.+)$'
    $configuredNinja = $generator.Matches[0].Groups[1].Value
    $deps = & $configuredNinja -C $buildDir -t deps 'cpp/CMakeFiles/eve_viola_cpp_ui.dir/src/ui/main_window.cpp.obj'
    if ($LASTEXITCODE -ne 0 -or !($deps -match '[/\\]window_color_logic_runtime\.h$')) {
        throw "Ninja did not record the main window runtime header. Rebuild with -CleanBuild and check the MSVC /showIncludes language. See docs/qt-msvc-build-troubleshooting.md."
    }
} finally {
    if ($originalCodePage) { chcp.com $originalCodePage | Out-Null }
    Pop-Location
}

Write-Host "Built build\$preset\cpp\EVE-Viola.exe"

if (-not $SkipDeploy -and $Configuration -eq "Release") {
    & (Join-Path $PSScriptRoot "deploy_qt.ps1") -QtRoot $QtRoot
}
