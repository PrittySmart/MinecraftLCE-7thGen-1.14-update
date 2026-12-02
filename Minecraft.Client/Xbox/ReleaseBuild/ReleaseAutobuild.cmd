@echo off
setlocal

set "feature=%~1"
if not defined feature set "feature=false"
if /i "%feature%"=="true" goto feature_ready
if /i "%feature%"=="false" goto feature_ready
>&2 echo Usage: ReleaseAutobuild.cmd [true^|false]
exit /b 1

:feature_ready
for %%I in ("%~dp0..\..\..") do set "sourceRoot=%%~fI"
set "msbuild=%SystemRoot%\Microsoft.NET\Framework\v4.0.30319\MSBuild.exe"
set "xex=%sourceRoot%\Minecraft.Client\bin\Xbox 360\Release\Minecraft.Client.xex"

if not exist "%msbuild%" (
    >&2 echo MSBuild 4.0 is missing. Install Visual Studio 2010 and the Xbox 360 XDK.
    exit /b 1
)

if not defined VS100COMNTOOLS goto build
set "vcvars=%VS100COMNTOOLS%..\..\VC\vcvarsall.bat"
if not exist "%vcvars%" goto build
call "%vcvars%" x86
if errorlevel 1 exit /b %errorlevel%

:build
"%msbuild%" "%sourceRoot%\MinecraftConsoles.sln" /nologo /m /t:Rebuild /p:Configuration=Release "/p:Platform=Xbox 360" /p:EnableVillagePillage=%feature%
if errorlevel 1 exit /b %errorlevel%

if not exist "%xex%" (
    >&2 echo MSBuild finished but the expected development XEX is missing.
    >&2 echo "%xex%"
    exit /b 1
)

echo Built "%xex%"
exit /b 0
