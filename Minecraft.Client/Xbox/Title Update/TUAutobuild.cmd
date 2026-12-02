@echo off
setlocal

set "feature=%~1"
if not defined feature set "feature=false"
if /i "%feature%"=="true" goto feature_ready
if /i "%feature%"=="false" goto feature_ready
>&2 echo Usage: TUAutobuild.cmd [true^|false] ["path\to\clean\default.xex"]
exit /b 1

:feature_ready
set "base=%~f2"
if not defined base set "base=%~dp0TitleUpdate\Released\default.xex"
set "solution=%~dp0..\..\..\MinecraftConsoles.sln"
set "updated=%~dp0..\..\bin\Xbox 360\ContentPackage\default.xex"
set "staging=%~dp0StageTitleUpdate.py"
set "msbuild=%SystemRoot%\Microsoft.NET\Framework\v4.0.30319\MSBuild.exe"

if not exist "%msbuild%" (
    >&2 echo MSBuild 4.0 is missing. Install Visual Studio 2010 and the Xbox 360 XDK.
    exit /b 1
)

python "%staging%" --base "%base%"
if errorlevel 1 exit /b %errorlevel%

if not defined VS100COMNTOOLS goto build
set "vcvars=%VS100COMNTOOLS%..\..\VC\vcvarsall.bat"
if not exist "%vcvars%" goto build
call "%vcvars%" x86
if errorlevel 1 exit /b %errorlevel%

:build
"%msbuild%" "%solution%" /nologo /m /t:Rebuild /p:Configuration=ContentPackage "/p:Platform=Xbox 360" /p:EnableVillagePillage=%feature%
if errorlevel 1 exit /b %errorlevel%

python "%staging%" --base "%base%" --updated "%updated%"
exit /b %errorlevel%
