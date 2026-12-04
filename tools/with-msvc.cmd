@echo off
rem Load the Visual Studio x64 developer environment, then run the command unchanged.
rem
rem Usage:
rem   tools\with-msvc.cmd
rem   tools\with-msvc.cmd cmake --preset debug --fresh
rem   tools\with-msvc.cmd cmake -S . -B out\build\scratch -G Ninja -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%/scripts/buildsystems/vcpkg.cmake
rem
rem Unlike the PowerShell entry point, this launcher passes the command line through cmd.exe, so
rem arguments that contain a drive letter after '=' survive unchanged.
rem
rem Local builds default to the VS2026 18.x toolset matching the hosted Windows MSVC lane
rem (MSVC 19.52). Set CUEXIS_MSVC_VSWHERE_VERSION to override the vswhere version range
rem (default [18.0,19.0)); use [17.0,18.0) for VS2022 17.x.
setlocal EnableDelayedExpansion
set "CUEXIS_SAVED_VCPKG_ROOT=%VCPKG_ROOT%"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "!VSWHERE!" (
    echo with-msvc: vswhere.exe was not found 1>&2
    exit /b 1
)
set "VSVERSION=!CUEXIS_MSVC_VSWHERE_VERSION!"
if not defined VSVERSION set "VSVERSION=[18.0,19.0)"
set "VSINSTALL="
rem  Delayed expansion keeps the bracketed version range and the "(x86)" Program Files path out of
rem  the for /f parenthesis parse; PowerShell only forwards the vswhere query.
for /f "usebackq delims=" %%i in (`powershell -NoProfile -ExecutionPolicy Bypass -Command "& '!VSWHERE!' -latest -version '!VSVERSION!' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath"`) do set "VSINSTALL=%%i"
if not defined VSINSTALL (
    echo with-msvc: no Visual Studio installation matching CUEXIS_MSVC_VSWHERE_VERSION=!VSVERSION! with the x64 C++ toolchain was found; install Visual Studio 2026 18.x (default range) or set CUEXIS_MSVC_VSWHERE_VERSION 1>&2
    exit /b 1
)
rem  Clear an inherited developer shell (for example VS2026) so VsDevCmd.bat configures the
rem  pinned installation instead of keeping the previous toolset's paths. Record where the host
rem  resolved the helper tools first; the PATH cleanup below also removes their directories.
set "PRIOR_CLANGFORMAT="
set "PRIOR_NINJA="
set "PRIOR_CMAKE="
for /f "delims=" %%i in ('where clang-format 2^>nul') do if not defined PRIOR_CLANGFORMAT set "PRIOR_CLANGFORMAT=%%~dpi"
for /f "delims=" %%i in ('where ninja 2^>nul') do if not defined PRIOR_NINJA set "PRIOR_NINJA=%%~dpi"
for /f "delims=" %%i in ('where cmake 2^>nul') do if not defined PRIOR_CMAKE set "PRIOR_CMAKE=%%~dpi"
for %%v in (VSCMD_VER VSCMD_ARG_TGT_ARCH VSCMD_ARG_HOST_ARCH VSINSTALLDIR VCINSTALLDIR VCToolsInstallDir VCToolsVersion VCToolsRedistDir WindowsSdkDir WindowsSDKVersion WindowsSdkBinPath UniversalCRTSdkDir UCRTVersion INCLUDE LIB LIBPATH) do set "%%v="
set "CLEANPATH="
for %%p in ("!PATH:;=" "!") do (
    echo %%~p | findstr /i /c:"Microsoft Visual Studio" /c:"Windows Kits" >nul
    if errorlevel 1 set "CLEANPATH=!CLEANPATH!;%%~p"
)
if defined CLEANPATH set "PATH=!CLEANPATH:~1!"
call "%VSINSTALL%\Common7\Tools\VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64 >nul
if errorlevel 1 (
    echo with-msvc: VsDevCmd.bat failed with exit code %errorlevel% 1>&2
    exit /b 1
)
rem  Prefer the selected installation's own helper tools, else restore the host-resolved
rem  directory for that helper only (never an old MSVC cl/INCLUDE/LIB path).
where clang-format >nul 2>nul
if errorlevel 1 (
    if exist "!VSINSTALL!\VC\Tools\Llvm\x64\bin\clang-format.exe" (
        set "PATH=!VSINSTALL!\VC\Tools\Llvm\x64\bin;!PATH!"
    ) else if defined PRIOR_CLANGFORMAT (
        set "PATH=!PRIOR_CLANGFORMAT!;!PATH!"
    ) else (
        echo with-msvc: clang-format was not found after Visual Studio environment cleanup 1>&2
        exit /b 1
    )
)
where ninja >nul 2>nul
if errorlevel 1 (
    if exist "!VSINSTALL!\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe" (
        set "PATH=!VSINSTALL!\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;!PATH!"
    ) else if defined PRIOR_NINJA (
        set "PATH=!PRIOR_NINJA!;!PATH!"
    ) else (
        echo with-msvc: ninja was not found after Visual Studio environment cleanup 1>&2
        exit /b 1
    )
)
where cmake >nul 2>nul
if errorlevel 1 (
    if exist "!VSINSTALL!\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" (
        set "PATH=!VSINSTALL!\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;!PATH!"
    ) else if defined PRIOR_CMAKE (
        set "PATH=!PRIOR_CMAKE!;!PATH!"
    ) else (
        echo with-msvc: cmake was not found after Visual Studio environment cleanup 1>&2
        exit /b 1
    )
)
rem  Keep vcpkg package builds on the same toolset; an explicit caller value wins.
if not defined VCPKG_VISUAL_STUDIO_PATH set "VCPKG_VISUAL_STUDIO_PATH=%VSINSTALL%"
if defined CUEXIS_SAVED_VCPKG_ROOT set "VCPKG_ROOT=%CUEXIS_SAVED_VCPKG_ROOT%"
if "%~1"=="" (
    where cl.exe
    echo VCPKG_ROOT=%VCPKG_ROOT%
    exit /b 0
)
%*
exit /b %errorlevel%
