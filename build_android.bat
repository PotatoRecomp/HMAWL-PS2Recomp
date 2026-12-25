@echo off
setlocal EnableExtensions
title Harvest Moon AWL Recomp - Build Android
cd /d "%~dp0"

set "NO_PAUSE=0"
if /i "%~1"=="--no-pause" set "NO_PAUSE=1"
if defined CI set "NO_PAUSE=1"
if /i "%~1"=="-h" goto :usage
if /i "%~1"=="--help" goto :usage
goto :start

:usage
echo Usage: build_android.bat [--no-pause]
echo Run build.bat first: it makes the recompiled game code in generated\.
exit /b 0

:start
if not exist "generated\game\ee_func_mapping.cpp" (
    echo [ERROR] No recompiled game code in generated\game. Run build.bat first.
    goto :fail
)

echo [1/2] Checking JDK, Android SDK, and Gradle...
if not defined JAVA_HOME (
    for /d %%D in ("%ProgramFiles%\Eclipse Adoptium\jdk-21*" "%ProgramFiles%\Eclipse Adoptium\jdk-17*" "%ProgramFiles%\Java\jdk-21*" "%ProgramFiles%\Java\jdk-17*" "D:\DevTools\jdk-21*" "%ProgramFiles%\Android\Android Studio\jbr") do (
        if not defined JAVA_HOME if exist "%%~D\bin\java.exe" set "JAVA_HOME=%%~D"
    )
)
if not exist "%JAVA_HOME%\bin\java.exe" (
    echo [ERROR] JDK 17 or 21 not found. Install it or set JAVA_HOME.
    goto :fail
)
if not defined ANDROID_HOME if defined ANDROID_SDK_ROOT set "ANDROID_HOME=%ANDROID_SDK_ROOT%"
if not defined ANDROID_HOME if exist "%LOCALAPPDATA%\Android\Sdk" set "ANDROID_HOME=%LOCALAPPDATA%\Android\Sdk"
if not defined ANDROID_HOME (
    echo [ERROR] Android SDK not found. Set ANDROID_HOME.
    goto :fail
)
set "GRADLE_CMD="
if exist "D:\DevTools\gradle-8.14.3\bin\gradle.bat" set "GRADLE_CMD=D:\DevTools\gradle-8.14.3\bin\gradle.bat"
if not defined GRADLE_CMD (
    for /f "delims=" %%G in ('where gradle 2^>nul') do if not defined GRADLE_CMD set "GRADLE_CMD=%%G"
)
if not defined GRADLE_CMD (
    echo [ERROR] Gradle 8.14 or newer not found in PATH.
    goto :fail
)
echo       JAVA_HOME    = %JAVA_HOME%
echo       ANDROID_HOME = %ANDROID_HOME%
echo       GRADLE       = %GRADLE_CMD%

echo [2/2] Building the APK...
pushd android
call "%GRADLE_CMD%" --no-daemon assembleRelease
set "RC=%ERRORLEVEL%"
popd
if not "%RC%"=="0" goto :fail

set "APK=%CD%\android\app\build\outputs\apk\release\app-release.apk"
if not exist "%APK%" (
    echo [ERROR] No APK: "%APK%"
    goto :fail
)
echo.
echo   Build succeeded: %APK%
if "%NO_PAUSE%"=="0" pause
exit /b 0

:fail
echo.
echo   [FAILED] Android build did not complete.
if "%NO_PAUSE%"=="0" pause
exit /b 1
