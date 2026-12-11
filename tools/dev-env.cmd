@echo off
rem Call this file from cmd.exe to initialize the current shell for AstroSony.
rem Set ASTROSONY_QT_ROOT to override automatic Qt kit discovery.
set "_astro_vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%_astro_vswhere%" (
    echo Visual Studio Installer's vswhere.exe was not found. Install Visual Studio 2022 with the C++ desktop workload.
    exit /b 1
)
set "_astro_vs="
for /f "usebackq delims=" %%I in (`powershell.exe -NoProfile -Command "& '%_astro_vswhere%' -latest -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath"`) do set "_astro_vs=%%I"
if not defined _astro_vs (
    echo Visual Studio 2022 with the x64 C++ tools was not found.
    exit /b 1
)
call "%_astro_vs%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1

rem Visual Studio's bundled CMake supplies both cmake and ctest when they are
rem not already available. No installation path is stored in project files.
where cmake >nul 2>&1
if errorlevel 1 set "PATH=%_astro_vs%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%PATH%"
where cmake >nul 2>&1
if errorlevel 1 (
    echo CMake was not found. Install CMake or the Visual Studio CMake tools component.
    exit /b 1
)
where ctest >nul 2>&1
if errorlevel 1 (
    echo CTest was not found. Install a complete CMake distribution.
    exit /b 1
)

if not defined ASTROSONY_QT_ROOT for /f "usebackq delims=" %%I in (`powershell.exe -NoProfile -Command "$root = Join-Path $env:SystemDrive 'Qt'; if (Test-Path -LiteralPath $root) { Get-ChildItem -LiteralPath $root -Directory | Where-Object { $_.Name -match '^6\.' } | Sort-Object { try { [version]$_.Name } catch { [version]'0.0' } } -Descending | ForEach-Object { $kit = Join-Path $_.FullName 'msvc2022_64'; if (Test-Path -LiteralPath (Join-Path $kit 'lib\cmake\Qt6\Qt6Config.cmake')) { $kit } } | Select-Object -First 1 }"`) do set "ASTROSONY_QT_ROOT=%%I"
if not exist "%ASTROSONY_QT_ROOT%\lib\cmake\Qt6\Qt6Config.cmake" (
    echo Qt MSVC 2022 x64 was not found. Set ASTROSONY_QT_ROOT to its kit directory and call this script again.
    exit /b 1
)
set "CMAKE_PREFIX_PATH=%ASTROSONY_QT_ROOT%;%CMAKE_PREFIX_PATH%"
set "PATH=%ASTROSONY_QT_ROOT%\bin;%PATH%"
echo AstroSony development environment ready.
echo Visual Studio: %_astro_vs%
echo Qt: %ASTROSONY_QT_ROOT%
echo Configure: cmake -S . -B build -G "Visual Studio 17 2022" -A x64
echo Build:     cmake --build build --config Debug
echo Test:      ctest --test-dir build -C Debug --output-on-failure
set "_astro_vswhere="
set "_astro_vs="
exit /b 0
