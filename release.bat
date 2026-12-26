@echo off
setlocal EnableExtensions
title Harvest Moon AWL Recomp - Release
cd /d "%~dp0"
rem Builds and packs both releases into out\release. The one for Windows holds no game code: HMAWL.exe compiles it
rem from the player's own disc image on the first start, with the compiler folder. The APK does hold it.

for /f "tokens=2" %%v in ('findstr /r /c:"versionName " android\app\build.gradle') do set "VER=%%~v"
set "OUT=out\build\release"
set "PC=HMAWL-PC-v%VER%"
set "STAGE=out\release\%PC%"
set "APK=out\release\HMAWL-v%VER%.apk"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
for /d %%v in ("%VSDIR%\VC\Redist\MSVC\1*") do for /d %%c in ("%%v\x64\Microsoft.VC*.CRT") do set "VCRUNTIME=%%c"
if not exist "%VCRUNTIME%\vcruntime140.dll" (echo [ERROR] Visual C++ runtime not found in Visual Studio. & exit /b 1)
set "D3DCOMPILER=%ProgramFiles(x86)%\Windows Kits\10\Redist\D3D\x64\d3dcompiler_47.dll"
if not exist "%D3DCOMPILER%" (echo [ERROR] d3dcompiler_47.dll not found in the Windows SDK. & exit /b 1)

call "%~dp0build_pc.bat" --no-pause || exit /b 1
call "%~dp0build_android.bat" --no-pause || exit /b 1

if exist "%STAGE%" rd /s /q "%STAGE%"
mkdir "%STAGE%\assets" || exit /b 1
for %%f in ("%OUT%\HMAWL.exe" "%OUT%\av*.dll" "%OUT%\sw*.dll" "%OUT%\FFmpeg-LICENSE.txt" README.md STATUS.md LICENSE sdk\THIRD_PARTY.txt "%D3DCOMPILER%" "%VCRUNTIME%\msvcp140.dll" "%VCRUNTIME%\vcruntime140.dll" "%VCRUNTIME%\vcruntime140_1.dll") do copy /y "%%~f" "%STAGE%\" >nul || (echo [ERROR] %%~f not copied. & exit /b 1)
robocopy "%OUT%\compiler" "%STAGE%\compiler" /e /xd work /njh /njs /ndl /nfl >nul
if errorlevel 8 (echo [ERROR] The compiler folder was not copied. & exit /b 1)
for %%f in (msvcp140 vcruntime140 vcruntime140_1) do copy /y "%VCRUNTIME%\%%f.dll" "%STAGE%\compiler\" >nul || (echo [ERROR] %%f.dll not copied. & exit /b 1)
echo Put your NTSC-U disc image (.iso or .chd) of the game in this folder.> "%STAGE%\assets\put-your-disc-image-here.txt"

if exist "out\release\%PC%.zip" del "out\release\%PC%.zip"
"%SystemRoot%\System32\tar.exe" -a -c -f "out\release\%PC%.zip" -C out\release "%PC%" || exit /b 1
copy /y android\app\build\outputs\apk\release\app-release.apk "%APK%" >nul || exit /b 1
echo.
for %%f in ("out\release\%PC%.zip" "%APK%") do echo   %%~f  %%~zf bytes
exit /b 0
