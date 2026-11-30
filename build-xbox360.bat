@echo off
setlocal EnableExtensions EnableDelayedExpansion

rem ============================================================
rem Minecraft LCE - Xbox 360 build helper
rem
rem Requirements:
rem   - Visual Studio 2010 Professional
rem   - Xbox 360 XDK integrated with Visual Studio 2010
rem   - DirectX 9c SDK / other dependencies required by the repo
rem
rem Usage:
rem   build-xbox360.bat
rem   build-xbox360.bat Release
rem   build-xbox360.bat Debug
rem   build-xbox360.bat ContentPackage
rem ============================================================

cd /d "%~dp0"

set "CONFIG=%~1"
if "%CONFIG%"=="" set "CONFIG=Release"

set "PLATFORM=Xbox 360"
set "SOLUTION=%CD%\MinecraftConsoles.sln"
set "STAGE=%CD%\build\xbox360"

echo.
echo ============================================================
echo  Minecraft LCE Xbox 360 Builder
echo ============================================================
echo  Solution : %SOLUTION%
echo  Config   : %CONFIG%
echo  Platform : %PLATFORM%
echo ============================================================
echo.

if not exist "%SOLUTION%" (
    echo [ERROR] MinecraftConsoles.sln was not found.
    echo Run this script from the repository root.
    exit /b 1
)

rem Load the Visual Studio 2010 environment when available.
if defined VS100COMNTOOLS (
    if exist "%VS100COMNTOOLS%vsvars32.bat" (
        call "%VS100COMNTOOLS%vsvars32.bat" >nul
    )
)

rem Find Visual Studio 2010 devenv.com.
set "DEVENV="

if defined VS100COMNTOOLS (
    if exist "%VS100COMNTOOLS%..\IDE\devenv.com" (
        set "DEVENV=%VS100COMNTOOLS%..\IDE\devenv.com"
    )
)

if not defined DEVENV (
    if exist "%ProgramFiles(x86)%\Microsoft Visual Studio 10.0\Common7\IDE\devenv.com" (
        set "DEVENV=%ProgramFiles(x86)%\Microsoft Visual Studio 10.0\Common7\IDE\devenv.com"
    )
)

if not defined DEVENV (
    if exist "%ProgramFiles%\Microsoft Visual Studio 10.0\Common7\IDE\devenv.com" (
        set "DEVENV=%ProgramFiles%\Microsoft Visual Studio 10.0\Common7\IDE\devenv.com"
    )
)

if not defined DEVENV (
    echo [ERROR] Visual Studio 2010 devenv.com was not found.
    echo.
    echo Install Visual Studio 2010 Professional and the Xbox 360 XDK
    echo integration, or set VS100COMNTOOLS before running this file.
    exit /b 2
)

echo [INFO] Visual Studio:
echo        "%DEVENV%"
echo.

if not defined XEDK (
    echo [WARNING] XEDK environment variable is not set.
    echo           The Xbox 360 XDK may not be installed or its environment
    echo           may not be loaded. The build will still be attempted.
    echo.
) else (
    echo [INFO] XDK: %XEDK%
    echo.
)

echo [1/3] Building %CONFIG%^|%PLATFORM%...
"%DEVENV%" "%SOLUTION%" /Build "%CONFIG%|%PLATFORM%"
set "BUILD_RESULT=%ERRORLEVEL%"

if not "%BUILD_RESULT%"=="0" (
    echo.
    echo [ERROR] Visual Studio build failed with exit code %BUILD_RESULT%.
    echo Open MinecraftConsoles.sln in VS2010 and build
    echo "%CONFIG%|%PLATFORM%" to see the full compiler/linker errors.
    exit /b %BUILD_RESULT%
)

echo.
echo [2/3] Looking for the generated XEX...

set "SEARCHDIR=%CD%\Minecraft.Client\bin\Xbox 360\%CONFIG%"
set "XEX="

if exist "%SEARCHDIR%" (
    for /r "%SEARCHDIR%" %%F in (*.xex) do (
        if not defined XEX set "XEX=%%~fF"
    )
)

if not defined XEX (
    echo [ERROR] The build reported success, but no .xex was found under:
    echo         "%SEARCHDIR%"
    exit /b 3
)

echo [INFO] Found:
echo        "!XEX!"
echo.

echo [3/3] Staging bootable output...

if not exist "%STAGE%" mkdir "%STAGE%"

copy /y "!XEX!" "%STAGE%\default.xex" >nul
if errorlevel 1 (
    echo [ERROR] Could not copy the XEX to the staging folder.
    exit /b 4
)

rem Copy common debug/symbol files when present. These are not required to boot.
for %%F in (
    "%SEARCHDIR%\*.pdb"
    "%SEARCHDIR%\*.map"
) do (
    if exist "%%~F" copy /y "%%~F" "%STAGE%\" >nul 2>&1
)

echo.
echo ============================================================
echo  BUILD SUCCESSFUL
echo ============================================================
echo.
echo Boot file:
echo   "%STAGE%\default.xex"
echo.
echo Original XEX:
echo   "!XEX!"
echo.
echo Copy the contents needed by the game plus default.xex to your
echo RGH/JTAG Xbox 360 and launch default.xex from Aurora/XeXMenu.
echo.
exit /b 0
