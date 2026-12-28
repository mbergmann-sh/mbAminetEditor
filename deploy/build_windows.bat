@echo off
rem Baut mbAminetEditor auf der Kommandozeile. windeployqt und der Installer
rem laufen dabei automatisch mit (siehe make_installer.bat), genau wie bei
rem einem Release-Build in Qt Creator.
rem Ergebnis: Output\mbAminetEditor-VERSION-ARCHITEKTUR-setup.exe
rem
rem Aufruf aus der Eingabeaufforderung "Qt 6.x.x (MinGW ... 64-bit)" oder
rem aus "x64 Native Tools Command Prompt" mit gesetztem QT_DIR, z. B.:
rem   set QT_DIR=C:\Qt\6.8.3\msvc2022_64
rem   deploy\build_windows.bat
setlocal EnableExtensions DisableDelayedExpansion

for %%i in ("%~dp0..") do set "ROOT=%%~fi"
if defined QT_DIR set "PATH=%QT_DIR%\bin;%PATH%"

where qmake >nul 2>nul
if errorlevel 1 (
    echo qmake wurde nicht gefunden. Bitte QT_DIR setzen.
    exit /b 1
)

set "BUILD=%ROOT%\build-windows"
if exist "%BUILD%" rmdir /s /q "%BUILD%"
mkdir "%BUILD%"
if not exist "%BUILD%\." exit /b 1
cd /d "%BUILD%"
rem Ohne Qt Installer Framework soll dieses Skript mit einem Fehler enden.
set "REQUIRE_INSTALLER=1"
qmake "%ROOT%\mbAminetEditor.pro" CONFIG+=release
if errorlevel 1 exit /b 1

set "SPEC="
for /f "delims=" %%s in ('qmake -query QMAKE_XSPEC') do set "SPEC=%%s"
if "%SPEC:msvc=%"=="%SPEC%" (
    mingw32-make -j%NUMBER_OF_PROCESSORS%
) else (
    nmake
)
if errorlevel 1 exit /b 1
exit /b 0
