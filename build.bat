@echo off
rem Build Pilotwings Recomp: recompile the ROM to C, then compile with clang-cl + Ninja.
rem usage: build.bat [path\to\Pilotwings (USA).sfc] [Release|Debug] [targets...]
setlocal
cd /d "%~dp0" || exit /b 1
set "ROM=%~1"
if "%ROM%"=="" if exist rom_path.txt set /p ROM=<rom_path.txt
if "%ROM%"=="" set "ROM=..\Pilotwings (USA).sfc"
if not exist "%ROM%" (echo ROM not found: "%ROM%" & exit /b 1)
>rom_path.txt echo %ROM%
set "CONFIG=%~2"
if "%CONFIG%"=="" set "CONFIG=Release"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if "%VSDIR%"=="" (echo Visual Studio C++ build tools not found & exit /b 1)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "PATH=%ProgramFiles%\LLVM\bin;%VSDIR%\VC\Tools\Llvm\x64\bin;%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"

set "BUILD=build\%CONFIG%"
rem entry points discovered while playing (written by the game next to Pilotwings.exe) are folded
rem into config\entries.txt, so every rebuild recompiles more of the game
python -I tools\recomp.py "%ROM%" gen --entries config\entries.txt --entries "%BUILD%\entries_found.txt" --save-entries config\entries.txt --overrides config\imm_overrides.txt || exit /b 1
if exist "%BUILD%\entries_found.txt" del "%BUILD%\entries_found.txt"
if not exist "%BUILD%\build.ninja" cmake -S . -B "%BUILD%" -G Ninja -DCMAKE_BUILD_TYPE=%CONFIG% -DCMAKE_C_COMPILER=clang-cl || exit /b 1
shift
shift
set "TARGETS="
:collect
if "%~1"=="" goto build
set "TARGETS=%TARGETS% %1"
shift
goto collect
:build
ninja -C "%BUILD%" %TARGETS% || exit /b 1
echo BUILD OK
