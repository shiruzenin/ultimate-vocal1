@echo off
setlocal EnableExtensions EnableDelayedExpansion
title ULTIMATE VOCAL - Compilation Windows (VST3 64 bits)
cd /d "%~dp0"

echo ================================================================
echo    ULTIMATE VOCAL - Melodic Edition : compilation VST3 Windows
echo ================================================================
echo.

rem ---------------------------------------------------------------- outils
where cmake >nul 2>nul
if errorlevel 1 goto :nocmake
where git >nul 2>nul
if errorlevel 1 goto :nogit

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto :novs
set "VSPATH="
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
if not defined VSPATH goto :novs
echo [OK] CMake, Git et Visual Studio C++ trouves
echo      !VSPATH!
echo.

rem ---------------------------------------------------------------- build
echo [1/4] Configuration du projet (la 1re fois, JUCE 8 est telecharge : 2 a 5 min)...
cmake -S . -B build -A x64 -DUV_BUILD_TESTS=ON
if errorlevel 1 goto :fail

echo.
echo [2/4] Compilation Release : plugin VST3 + application Standalone + tests...
cmake --build build --config Release --parallel --target UltimateVocal_VST3 UltimateVocal_Standalone uv_dsp_tests uv_samplerate_tests
if errorlevel 1 goto :fail

echo.
echo [3/4] Tests audio de chaque module...
set "TESTS=OK"
"build\Release\uv_dsp_tests.exe"
if errorlevel 1 set "TESTS=ECHEC"
"build\Release\uv_samplerate_tests.exe"
if errorlevel 1 set "TESTS=ECHEC"

echo.
echo [4/4] Copie du resultat dans le dossier dist\ ...
if exist dist rmdir /s /q dist
mkdir dist
xcopy /e /i /y "build\UltimateVocal_artefacts\Release\VST3\Ultimate Vocal.vst3" "dist\Ultimate Vocal.vst3" >nul
if exist "build\UltimateVocal_artefacts\Release\Standalone\Ultimate Vocal.exe" copy /y "build\UltimateVocal_artefacts\Release\Standalone\Ultimate Vocal.exe" "dist\" >nul
xcopy /e /i /y "Presets" "dist\Presets" >nul

echo.
echo ================================================================
echo   TERMINE  -  tests : !TESTS!
echo   Plugin   :  dist\Ultimate Vocal.vst3
echo   Ensuite  :  double-cliquez sur install_reaper.bat
echo ================================================================
pause
exit /b 0

rem ---------------------------------------------------------------- erreurs
:nocmake
echo [!] CMake est introuvable.
echo     Installez-le depuis https://cmake.org/download/  (cochez "Add CMake to the PATH")
echo     puis relancez ce script.
pause
exit /b 1

:nogit
echo [!] Git est introuvable (necessaire pour telecharger JUCE).
echo     Installez-le depuis https://git-scm.com/download/win puis relancez ce script.
pause
exit /b 1

:novs
echo [!] Le compilateur C++ de Visual Studio est introuvable.
echo     Installez "Build Tools for Visual Studio 2022" (gratuit) :
echo     https://visualstudio.microsoft.com/fr/downloads/  (rubrique Outils pour Visual Studio)
echo     et cochez la charge de travail "Developpement Desktop en C++".
pause
exit /b 1

:fail
echo.
echo [!] La compilation a echoue. Copiez les messages ci-dessus pour obtenir de l'aide.
pause
exit /b 1
