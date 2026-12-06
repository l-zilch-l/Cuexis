# Import the Visual Studio x64 developer environment into the current PowerShell process.
# Default selection is VS2026 18.x (vswhere range [18.0,19.0)), matching the hosted Windows MSVC
# lane (MSVC 19.52); set CUEXIS_MSVC_VSWHERE_VERSION='[17.0,18.0)' for VS2022 17.x.
#
# Dot-source this file, then call Import-MsvcEnvironment:
#   . (Join-Path $PSScriptRoot 'msvc-env.ps1')
#   $compiler = Import-MsvcEnvironment
#
# The function keeps the process VCPKG_ROOT and rejects a CUEXIS_VCPKG_ROOT that is not a checkout.
# It returns the resolved cl.exe path.

function Import-MsvcEnvironment {
    $previousVcpkgRoot = $env:VCPKG_ROOT

    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    if (-not (Test-Path -LiteralPath $vswhere)) {
        throw 'vswhere.exe was not found; install Visual Studio with the x64 C++ toolchain.'
    }
    #  Local builds default to the VS2026 18.x toolset matching the hosted Windows MSVC lane
    #  (MSVC 19.52). Set CUEXIS_MSVC_VSWHERE_VERSION to override the vswhere version range, for
    #  example '[17.0,18.0)' for VS2022 17.x.
    $versionRange = if ($env:CUEXIS_MSVC_VSWHERE_VERSION) {
        $env:CUEXIS_MSVC_VSWHERE_VERSION
    } else {
        '[18.0,19.0)'
    }
    $installation = (@(& $vswhere -latest -version $versionRange -products '*' `
                -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
                -property installationPath) -join "`n").Trim()
    if (-not $installation) {
        throw "No Visual Studio installation matching CUEXIS_MSVC_VSWHERE_VERSION='$versionRange' with the x64 C++ toolchain was found; install Visual Studio 2026 18.x (default [18.0,19.0)) or VS2022 17.x with CUEXIS_MSVC_VSWHERE_VERSION='[17.0,18.0)'."
    }

    $devCmd = Join-Path $installation 'Common7/Tools/VsDevCmd.bat'
    if (-not (Test-Path -LiteralPath $devCmd)) {
        throw "VsDevCmd.bat was not found under $installation"
    }
    #  A developer shell may already have a different Visual Studio (for example VS2026) loaded.
    #  Clear the inherited developer-environment variables and Visual Studio PATH entries first;
    #  otherwise VsDevCmd.bat keeps the previous toolset's VCToolsInstallDir/PATH and the pinned
    #  selected compiler would not win. The helper tools must survive that cleanup, so record
    #  where the host resolved them before stripping PATH.
    $hostToolDirs = @{}
    foreach ($tool in @('clang-format', 'ninja', 'cmake')) {
        $command = Get-Command $tool -ErrorAction SilentlyContinue
        if ($command) {
            $hostToolDirs[$tool] = Split-Path -Path $command.Source -Parent
        }
    }
    foreach ($name in @(
            'VSCMD_VER', 'VSCMD_ARG_TGT_ARCH', 'VSCMD_ARG_HOST_ARCH', 'VSINSTALLDIR', 'VCINSTALLDIR',
            'VCToolsInstallDir', 'VCToolsVersion', 'VCToolsRedistDir', 'WindowsSdkDir',
            'WindowsSDKVersion', 'WindowsSdkBinPath', 'UniversalCRTSdkDir', 'UCRTVersion',
            'INCLUDE', 'LIB', 'LIBPATH')) {
        Remove-Item "Env:$name" -ErrorAction SilentlyContinue
    }
    $env:Path = (@($env:Path -split ';') | Where-Object {
            $_ -and $_ -notmatch 'Microsoft Visual Studio|Windows Kits'
        }) -join ';'
    $environment = & $env:ComSpec /d /c "call `"$devCmd`" -no_logo -arch=x64 -host_arch=x64 >nul && set"
    if ($LASTEXITCODE -ne 0) {
        throw "VsDevCmd.bat failed with exit code $LASTEXITCODE"
    }
    foreach ($line in $environment) {
        $separator = $line.IndexOf('=')
        if ($separator -le 0) {
            continue
        }
        [Environment]::SetEnvironmentVariable(
            $line.Substring(0, $separator), $line.Substring($separator + 1), 'Process')
    }

    if ($previousVcpkgRoot) {
        $env:VCPKG_ROOT = $previousVcpkgRoot
    }
    #  Keep vcpkg's package builds on the installation this wrapper selected. When
    #  CUEXIS_MSVC_VSWHERE_VERSION overrides to VS2022, vcpkg otherwise probes the newest Visual
    #  Studio and the resulting Catch2 static libraries carry STL symbols that do not link with
    #  the older compiler. An explicit VCPKG_VISUAL_STUDIO_PATH from the caller wins.
    if (-not $env:VCPKG_VISUAL_STUDIO_PATH) {
        $env:VCPKG_VISUAL_STUDIO_PATH = $installation
    }
    if ($env:CUEXIS_VCPKG_ROOT) {
        $vcpkgToolchain = Join-Path $env:CUEXIS_VCPKG_ROOT 'scripts/buildsystems/vcpkg.cmake'
        if (-not (Test-Path -LiteralPath $vcpkgToolchain)) {
            throw "CUEXIS_VCPKG_ROOT does not look like a vcpkg checkout: $env:CUEXIS_VCPKG_ROOT"
        }
        $env:VCPKG_ROOT = $env:CUEXIS_VCPKG_ROOT
    }

    #  The PATH cleanup above intentionally removes every previous Visual Studio entry, which also
    #  removes clang-format/ninja/cmake when a developer shell provided them. Prefer the pinned
    #  selected installation's own tool directories; fall back to the host-resolved tool directory
    #  only for these three helpers (never to an old MSVC cl/INCLUDE/LIB path).
    $vsToolDirs = @(
        (Join-Path $installation 'VC/Tools/Llvm/x64/bin'),
        (Join-Path $installation 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin'),
        (Join-Path $installation 'Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja'))
    foreach ($tool in @('clang-format', 'ninja', 'cmake')) {
        if (Get-Command $tool -ErrorAction SilentlyContinue) {
            continue
        }
        $toolFile = $tool + '.exe'
        $toolDir = @($vsToolDirs | Where-Object { Test-Path -LiteralPath (Join-Path $_ $toolFile) }) |
            Select-Object -First 1
        if (-not $toolDir -and $hostToolDirs.ContainsKey($tool)) {
            $toolDir = $hostToolDirs[$tool]
        }
        if (-not $toolDir) {
            throw "$tool was not found after the Visual Studio environment cleanup; install it or add it to PATH."
        }
        $env:Path = $toolDir + ';' + $env:Path
    }

    $compiler = Get-Command cl.exe -ErrorAction SilentlyContinue
    if (-not $compiler) {
        throw 'cl.exe is still missing after loading the Visual Studio environment.'
    }
    return $compiler.Source
}
