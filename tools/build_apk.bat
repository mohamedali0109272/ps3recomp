@echo off
REM Full chain: unencrypted PS3 ISO or ELF  ->  ps3recomp (C++20)  ->  Android NDK/Gradle  ->  APK
REM
REM Usage:
REM   tools\build_apk.bat <input.iso|input.elf> [iso_entry_path] [output.apk]
REM
REM Requirements:
REM   - cmake 3.22+ and Visual Studio 2019/2022 with the "Desktop development with C++" workload
REM   - ANDROID_HOME (or ANDROID_SDK_ROOT) pointing at an Android SDK
REM   - Android NDK under %ANDROID_HOME%\ndk (or set ANDROID_NDK_HOME)
REM   - gradle on PATH, or android\gradlew.bat
REM   - JAVA_HOME pointing at a JDK (Android Studio's jbr folder works)
REM
REM Output: out\ps3recomp.apk (debug-signed, sideloadable) unless a path is given.

setlocal EnableExtensions

set "ROOT=%~dp0.."
for %%I in ("%ROOT%") do set "ROOT=%%~fI"

set "INPUT=%~1"
set "ISO_ENTRY=%~2"
set "OUT_APK=%~3"

REM Default JAVA_HOME to the JDK bundled with Android Studio if nothing is set.
if not defined JAVA_HOME if exist "%ProgramFiles%\Android\Android Studio\jbr\bin\java.exe" set "JAVA_HOME=%ProgramFiles%\Android\Android Studio\jbr"
if defined JAVA_HOME set "PATH=%JAVA_HOME%\bin;%PATH%"

if "%INPUT%"=="" goto :usage
if not exist "%INPUT%" (
    echo error: input not found: %INPUT%
    exit /b 1
)
for %%I in ("%INPUT%") do set "INPUT=%%~fI"

if "%OUT_APK%"=="" set "OUT_APK=%ROOT%\out\ps3recomp.apk"

REM Reject PKG files; they are encrypted and not supported.
if /i "%~x1"==".pkg" (
    echo error: PKG files are not supported. Extract the unencrypted ISO or ELF first.
    exit /b 1
)
if /i not "%~x1"==".iso" if /i not "%~x1"==".elf" (
    echo warning: unknown extension, treating as ELF
)

REM Fail fast on missing tools, before spending time on the host build.
where cmake >nul 2>&1 || (echo error: cmake not found in PATH & exit /b 1)

REM Default to the standard Android Studio SDK location if nothing is set.
if "%ANDROID_HOME%"=="" if "%ANDROID_SDK_ROOT%"=="" if exist "%LOCALAPPDATA%\Android\Sdk\" set "ANDROID_HOME=%LOCALAPPDATA%\Android\Sdk"

set "SDK=%ANDROID_HOME%"
if "%SDK%"=="" set "SDK=%ANDROID_SDK_ROOT%"
if "%SDK%"=="" (
    echo error: set ANDROID_HOME to your Android SDK directory
    exit /b 1
)
if not exist "%SDK%\" (
    echo error: Android SDK directory not found: %SDK%
    exit /b 1
)

set "NDK=%ANDROID_NDK_HOME%"
if "%NDK%"=="" (
    REM Picks the last NDK folder by name, which is the newest for usual version numbers.
    for /d %%D in ("%SDK%\ndk\*") do set "NDK=%%~fD"
)
if "%NDK%"=="" (
    echo error: Android NDK not found ^(install it or set ANDROID_NDK_HOME^)
    exit /b 1
)

if exist "%ROOT%\android\gradlew.bat" (
    set "GRADLE=%ROOT%\android\gradlew.bat"
) else (
    where gradle >nul 2>&1 || (echo error: gradle not found in PATH ^(or add android\gradlew.bat^) & exit /b 1)
    set "GRADLE=gradle"
)

REM Find the Visual Studio C++ toolchain so CMake doesn't fall back to nmake.
set "VSYEAR="
set "VSGEN="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq delims=" %%Y in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property catalog_productLineVersion`) do set "VSYEAR=%%Y"
)
if "%VSYEAR%"=="2022" set "VSGEN=Visual Studio 17 2022"
if "%VSYEAR%"=="2019" set "VSGEN=Visual Studio 16 2019"
if defined VSGEN (
    echo ==^> Using CMake generator: %VSGEN%
    set GENARGS=-G "%VSGEN%" -A x64
) else (
    echo warning: Visual Studio C++ tools not detected; using CMake's default generator
    set "GENARGS="
)

set "WORK=%TEMP%\ps3recomp_%RANDOM%%RANDOM%"
mkdir "%WORK%" || (echo error: could not create %WORK% & exit /b 1)

REM 1. Build the host recompiler.
set "BUILD=%ROOT%\build-win"
echo ==^> Building host recompiler
REM Start clean so a cache from a different generator cannot block the configure.
if exist "%BUILD%" rmdir /s /q "%BUILD%"
cmake -S "%ROOT%" -B "%BUILD%" %GENARGS% -DPS3RECOMP_BUILD_TESTS=OFF
if errorlevel 1 goto :fail
cmake --build "%BUILD%" --config Release --target ps3recomp
if errorlevel 1 goto :fail

set "RECOMP=%BUILD%\Release\ps3recomp.exe"
if not exist "%RECOMP%" set "RECOMP=%BUILD%\ps3recomp.exe"
if not exist "%RECOMP%" (
    echo error: ps3recomp.exe not found after build
    goto :fail
)

REM 2. Lift the ELF (or the ELF inside the ISO) to C++.
echo ==^> Recompiling %~nx1
if "%ISO_ENTRY%"=="" (
    "%RECOMP%" "%INPUT%" "%WORK%\recompiled.cpp"
) else (
    "%RECOMP%" "%INPUT%" "%WORK%\recompiled.cpp" "%ISO_ENTRY%"
)
if errorlevel 1 goto :fail

findstr /C:"void entry_main(" "%WORK%\recompiled.cpp" >nul
if errorlevel 1 echo warning: no entry_main found; the app will launch with an empty runtime

REM 3. Drop the generated code into the Android project (replacing any previous build).
set "GEN_DIR=%ROOT%\android\app\src\main\cpp\generated"
if exist "%GEN_DIR%" rmdir /s /q "%GEN_DIR%"
mkdir "%GEN_DIR%"
copy /y "%WORK%\recompiled.cpp" "%GEN_DIR%\recompiled.cpp" >nul
if errorlevel 1 goto :fail

REM 4. Build the APK with Gradle + NDK.
echo ==^> Building APK ^(arm64-v8a^)
set "ANDROID_HOME=%SDK%"
set "ANDROID_NDK_HOME=%NDK%"
pushd "%ROOT%\android"
call "%GRADLE%" --no-daemon :app:assembleDebug
set "GRADLE_RESULT=%ERRORLEVEL%"
popd
if not "%GRADLE_RESULT%"=="0" goto :fail

set "BUILT=%ROOT%\android\app\build\outputs\apk\debug\app-debug.apk"
if not exist "%BUILT%" (
    echo error: Gradle finished but no APK at %BUILT%
    goto :fail
)

for %%I in ("%OUT_APK%") do if not exist "%%~dpI" mkdir "%%~dpI"
copy /y "%BUILT%" "%OUT_APK%" >nul
if errorlevel 1 goto :fail

rmdir /s /q "%WORK%" 2>nul
echo ==^> Done: %OUT_APK%
exit /b 0

:usage
echo usage: %~nx0 ^<input.iso^|input.elf^> [iso_entry_path] [output.apk]
exit /b 1

:fail
rmdir /s /q "%WORK%" 2>nul
echo build failed.
exit /b 1
