@echo off
rem Pilotwings Recomp - release build (run by Builder.exe, or by hand).
rem usage: build_game.bat "path\to\Pilotwings (USA).sfc" "output folder"
rem Prints "[n/6] step" lines and "ERROR: ..." on failure (Builder.exe shows both).
setlocal
cd /d "%~dp0" || exit /b 1
set "ROM=%~1"
set "OUT=%~2"
if "%OUT%"=="" set "OUT=%~dp0Pilotwings"
set "BUILD=build\Release"

echo [1/6] Checking the ROM
if "%ROM%"=="" (echo ERROR: No ROM given. Choose your "Pilotwings (USA).sfc" file. & exit /b 1)
if not exist "%ROM%" (echo ERROR: ROM not found: "%ROM%" & exit /b 1)

echo [2/6] Looking for Python and the C++ build tools
set "PY="
python -c "import sys; sys.exit(0 if sys.version_info >= (3, 8) else 1)" >nul 2>&1 && set "PY=python"
if not defined PY py -3 -c "import sys; sys.exit(0 if sys.version_info >= (3, 8) else 1)" >nul 2>&1 && set "PY=py -3"
if not defined PY (echo ERROR: Python 3.8 or newer was not found. Install it from python.org and tick "Add python.exe to PATH". & exit /b 1)
echo Python: %PY%
%PY% -I -c "import hashlib,sys; h=hashlib.sha1(open(sys.argv[1],'rb').read()); d=open(sys.argv[1],'rb').read(); h2=hashlib.sha1(d[512:]).hexdigest() if len(d)%%32768==512 else ''; sys.exit(0 if 'fe941ba251acf329f028a1603a43562db2c75e51' in (h.hexdigest(), h2) else 1)" "%ROM%"
if errorlevel 1 (echo ERROR: This is not the Pilotwings USA ROM ^(SHA-1 fe941ba251acf329f028a1603a43562db2c75e51^). Other versions or hacked ROMs are not supported. & exit /b 1)
echo ROM OK: Pilotwings (USA)

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSDIR="
if exist "%VSWHERE%" for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (echo ERROR: Visual Studio 2022 Build Tools with "Desktop development with C++" were not found. See README.md. & exit /b 1)
echo Visual Studio: %VSDIR%
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul || (echo ERROR: Could not set up the Visual Studio x64 tools. & exit /b 1)
set "PATH=%VSDIR%\VC\Tools\Llvm\x64\bin;%ProgramFiles%\LLVM\bin;%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
where clang-cl >nul 2>&1 || (echo ERROR: clang-cl was not found. In the Visual Studio Installer, add "C++ Clang tools for Windows" to Desktop development with C++. & exit /b 1)
where cmake >nul 2>&1 || (echo ERROR: CMake was not found. In the Visual Studio Installer, add "C++ CMake tools for Windows". & exit /b 1)
where ninja >nul 2>&1 || (echo ERROR: Ninja was not found. In the Visual Studio Installer, add "C++ CMake tools for Windows". & exit /b 1)

echo [3/6] Recompiling the game code to C
set "FOUND="
if exist "%BUILD%\entries_found.txt" set FOUND=%FOUND% --entries "%BUILD%\entries_found.txt"
if exist "%OUT%\entries_found.txt" set FOUND=%FOUND% --entries "%OUT%\entries_found.txt"
%PY% -I tools\recomp.py "%ROM%" gen --entries config\entries.txt %FOUND% --save-entries config\entries.txt --overrides config\imm_overrides.txt
if errorlevel 1 (echo ERROR: Recompiling the ROM failed. & exit /b 1)
if exist "%BUILD%\entries_found.txt" del "%BUILD%\entries_found.txt"
if exist "%OUT%\entries_found.txt" del "%OUT%\entries_found.txt"

echo [4/6] Configuring the build
if not exist "%BUILD%\build.ninja" (
  cmake -S . -B "%BUILD%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl
  if errorlevel 1 (echo ERROR: CMake could not configure the build. & exit /b 1)
)

echo [5/6] Compiling Pilotwings.exe
ninja -C "%BUILD%" Pilotwings
if errorlevel 1 (echo ERROR: Compiling failed. See the log above. & exit /b 1)

echo [6/6] Copying the game to "%OUT%"
if not exist "%OUT%" mkdir "%OUT%" || (echo ERROR: Could not create "%OUT%". & exit /b 1)
copy /y "%BUILD%\Pilotwings.exe" "%OUT%\" >nul || (echo ERROR: Could not copy Pilotwings.exe to "%OUT%". Is the game still running? & exit /b 1)
copy /y "%BUILD%\SDL2.dll" "%OUT%\" >nul || (echo ERROR: Could not copy SDL2.dll. & exit /b 1)
rem the box, cartridge and manual for Settings > Extras
if exist "extras\box_front.jpg" xcopy /e /i /y /q "extras" "%OUT%\extras" >nul
rem remember the ROM so the game finds it on first start
if not exist "%OUT%\pilotwings.ini" (
  for %%r in ("%ROM%") do (>"%OUT%\pilotwings.ini" echo [game]& >>"%OUT%\pilotwings.ini" echo rom = %%~fr)
)
echo BUILD OK
exit /b 0
