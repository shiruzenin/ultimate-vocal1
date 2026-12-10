@echo off
setlocal EnableExtensions
title ULTIMATE VOCAL - Installation pour REAPER
cd /d "%~dp0"

set "SRC=dist\Ultimate Vocal.vst3"
if not exist "%SRC%" set "SRC=build\UltimateVocal_artefacts\Release\VST3\Ultimate Vocal.vst3"
if not exist "%SRC%" set "SRC=Ultimate Vocal.vst3"
if not exist "%SRC%" (
    echo [!] Plugin introuvable. Lancez d'abord build_windows.bat
    pause
    exit /b 1
)

rem Dossier VST3 utilisateur : scanne par REAPER par defaut, pas besoin d'etre administrateur
set "DEST=%LOCALAPPDATA%\Programs\Common\VST3"
if not exist "%DEST%" mkdir "%DEST%"
if exist "%DEST%\Ultimate Vocal.vst3" rmdir /s /q "%DEST%\Ultimate Vocal.vst3"
xcopy /e /i /y "%SRC%" "%DEST%\Ultimate Vocal.vst3" >nul
if errorlevel 1 (
    echo [!] La copie a echoue.
    pause
    exit /b 1
)

rem Dossier des presets utilisateur (le meme que celui du bouton SAVE du plugin)
for /f "usebackq delims=" %%d in (`powershell -NoProfile -Command "[Environment]::GetFolderPath('MyDocuments')"`) do set "DOCS=%%d"
if defined DOCS if not exist "%DOCS%\Ultimate Vocal\Presets" mkdir "%DOCS%\Ultimate Vocal\Presets"

echo.
echo ================================================================
echo   Ultimate Vocal est installe :
echo   %DEST%\Ultimate Vocal.vst3
echo.
echo   Dans REAPER : Options ^> Preferences ^> Plug-ins ^> VST
echo                 puis "Re-scan"  (ou redemarrez REAPER)
echo   Presets utilisateur : %DOCS%\Ultimate Vocal\Presets
echo ================================================================
pause
