@echo off
rem Builds nuts_bolts.exe with the CMake presets.
rem
rem   build.bat              Release game executable
rem   build.bat debug        Debug game executable
rem   build.bat all          every target (game, tests, tools, bench)
rem   build.bat clean        delete the build folder of the chosen config first
rem   build.bat run          start the game after a successful build
rem   build.bat sln          only generate NutsBolts.sln for an IDE, without compiling
rem
rem Options can be combined in any order, e.g. "build.bat debug all run".

setlocal EnableExtensions
cd /d "%~dp0"

set "CONFIG=Release"
set "PRESET=windows-msvc-release"
set "TARGET=--target nuts_bolts"
set "CLEAN="
set "RUN="
set "SLN="

:args
if "%~1"=="" goto args_done
if /i "%~1"=="release" set "CONFIG=Release"& set "PRESET=windows-msvc-release"& goto next_arg
if /i "%~1"=="debug" set "CONFIG=Debug"& set "PRESET=windows-msvc-debug"& goto next_arg
if /i "%~1"=="all" set "TARGET="& goto next_arg
if /i "%~1"=="clean" set "CLEAN=1"& goto next_arg
if /i "%~1"=="run" set "RUN=1"& goto next_arg
if /i "%~1"=="sln" set "SLN=1"& goto next_arg
echo Unknown option: %~1
echo Usage: build.bat [release^|debug] [all] [clean] [run] [sln]
exit /b 2
:next_arg
shift
goto args
:args_done

rem Find cmake: PATH first, then the copy that ships with Visual Studio 2022.
rem (No parenthesised blocks here: %ProgramFiles(x86)% contains a ")".)
set "CMAKE="
for /f "delims=" %%i in ('where cmake 2^>nul') do if not defined CMAKE set "CMAKE=%%i"
if defined CMAKE goto have_cmake
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_cmake
set "VSDIR="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR goto no_cmake
set "CMAKE=%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if exist "%CMAKE%" goto have_cmake

:no_cmake
echo CMake not found. Install Visual Studio 2022 or its Build Tools with
echo "Desktop development with C++", or install CMake 3.28+ and add it to PATH.
exit /b 1

:have_cmake
echo Using "%CMAKE%"

set "BUILD_DIR=build\%PRESET%"
if not defined CLEAN goto configure
if not exist "%BUILD_DIR%" goto configure
echo Deleting %BUILD_DIR%
rmdir /s /q "%BUILD_DIR%" || exit /b 1

:configure
rem Configure only when the build folder has never been generated, or to refresh the solution.
if defined SLN goto generate
if exist "%BUILD_DIR%\CMakeCache.txt" goto build
:generate
echo Configuring %PRESET% (the first run downloads SDL3, Box2D and the other dependencies)...
"%CMAKE%" --preset %PRESET% || goto failed
if not defined SLN goto build
echo.
echo Solution ready: %CD%\%BUILD_DIR%\NutsBolts.sln
exit /b 0

:build
echo Building %CONFIG%...
"%CMAKE%" --build --preset %PRESET% %TARGET% || goto failed

set "EXE=%BUILD_DIR%\game\%CONFIG%\nuts_bolts.exe"
echo.
echo Build succeeded: %EXE%
if defined RUN start "" "%EXE%"
exit /b 0

:failed
echo.
echo Build failed.
exit /b 1
