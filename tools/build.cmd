@echo off
setlocal
cd /d "%~dp0.."
set "tree=build\windows-release"
set "compare=OFF"
set "portable=OFF"
set "tests=ON"
if /i "%~1"=="portable" (
  set "tree=build\windows-portable"
  set "portable=ON"
  set "tests=OFF"
)
if /i "%~1"=="compare" (
  set "tree=build\windows-compare"
  set "compare=ON"
)
set "paperVS="
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath`) do set "paperVS=%%i"
if not defined paperVS exit /b 1
if not exist "build\tmp" mkdir "build\tmp"
set "TEMP=%CD%\build\tmp"
set "TMP=%TEMP%"
call "%paperVS%\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
set "PATH=%paperVS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%paperVS%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
cmake -S . -B "%tree%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DPAPER_COMPARE_TK=%compare% -DPAPER_PORTABLE=%portable% -DBUILD_TESTING=%tests% || exit /b 1
cmake --build "%tree%" --parallel 5 || exit /b 1
if "%tests%"=="OFF" exit /b 0
ctest --test-dir "%tree%" --output-on-failure
