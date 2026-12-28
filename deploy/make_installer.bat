@echo off
rem Erzeugt aus der fertigen mbAminetEditor.exe den Windows-Installer.
rem Wird von mbAminetEditor.pro nach jedem Release-Build aufgerufen, auch aus
rem Qt Creator. Von Hand:
rem   deploy\make_installer.bat EXE QT-BIN-VERZEICHNIS VERSION ARCHITEKTUR
rem
rem Ergebnis: Output\mbAminetEditor-VERSION-ARCHITEKTUR-setup.exe
rem
rem Das Qt Installer Framework wird in dieser Reihenfolge gesucht:
rem   1. Umgebungsvariable IFW_DIR
rem   2. Tools\QtInstallerFramework neben dem verwendeten Qt
rem   3. C:\Qt\Tools\QtInstallerFramework
rem Fehlt es, gibt es eine Warnung, und nur der Installer entfaellt.
setlocal EnableExtensions DisableDelayedExpansion
set "MISSING="

if "%~4"=="" (
    echo Aufruf: make_installer.bat EXE QT-BIN-VERZEICHNIS VERSION ARCHITEKTUR
    exit /b 1
)
set "EXE=%~f1"
set "QTBIN=%~f2"
set "VERSION=%~3"
set "ARCH=%~4"
set "BUILD=%~dp1"
for %%i in ("%~dp0..") do set "ROOT=%%~fi"

set "STAGE=%BUILD%installer-staging"
set "META=%STAGE%\packages\de.mb.amineteditor\meta"
set "DATA=%STAGE%\packages\de.mb.amineteditor\data"
set "OUTPUT=%ROOT%\Output"
set "SETUP=%OUTPUT%\mbAminetEditor-%VERSION%-%ARCH%-setup.exe"

rem Meldungen stehen absichtlich nie in Klammerbloecken: Ein Pfad mit ")" wuerde
rem den Block vorzeitig beenden.
if not exist "%EXE%" call :fail "%EXE% fehlt." & exit /b 1
if not exist "%QTBIN%\windeployqt.exe" call :fail "windeployqt.exe fehlt in %QTBIN%." & exit /b 1

rem --- Vorlagen in ein frisches Verzeichnis kopieren
rem RemoveTargetDir steht in config.xml auf false: Der Uninstaller entfernt nur,
rem was der Installer angelegt hat, eigene Dateien im Verzeichnis bleiben.
if exist "%STAGE%" rmdir /s /q "%STAGE%"
mkdir "%STAGE%\config"
mkdir "%META%"
mkdir "%DATA%"
if not exist "%DATA%\." call :fail "%STAGE% laesst sich nicht anlegen." & exit /b 1
call :fill "%ROOT%\installer\config\config.xml" "%STAGE%\config\config.xml"
call :fill "%ROOT%\installer\packages\de.mb.amineteditor\meta\package.xml" "%META%\package.xml"
copy /y "%ROOT%\installer\config\controlscript.qs" "%STAGE%\config\" >nul
copy /y "%ROOT%\resources\mbAminetEditor.ico" "%STAGE%\config\" >nul
copy /y "%ROOT%\installer\packages\de.mb.amineteditor\meta\installscript.qs" "%META%\" >nul
copy /y "%ROOT%\LICENSE" "%META%\LICENSE.txt" >nul
for %%f in ("%STAGE%\config\config.xml" "%STAGE%\config\controlscript.qs" "%STAGE%\config\mbAminetEditor.ico" "%META%\package.xml" "%META%\installscript.qs" "%META%\LICENSE.txt") do if not exist %%f set "MISSING=%%~f"
if defined MISSING call :fail "%MISSING% wurde nicht angelegt." & exit /b 1

rem --- Programm und Bibliotheken
copy /y "%EXE%" "%DATA%\" >nul
if not exist "%DATA%\mbAminetEditor.exe" call :fail "%EXE% liess sich nicht kopieren." & exit /b 1

rem Bei Visual C++ kommen die Laufzeit-DLLs direkt neben das Programm. Sind sie
rem nicht auffindbar, legt windeployqt stattdessen vc_redist bei.
set "RUNTIME=--compiler-runtime"
if defined VCToolsRedistDir call :copy_vcruntime

echo windeployqt: Qt-Bibliotheken werden zusammengestellt ...
set "PATH=%QTBIN%;%PATH%"
rem Ohne --release: Damit findet windeployqt bei MinGW das Plattform-Plugin nicht.
"%QTBIN%\windeployqt.exe" --verbose 0 %RUNTIME% --translations de,en --no-system-d3d-compiler --no-opengl-sw "%DATA%\mbAminetEditor.exe"
if errorlevel 1 call :fail "windeployqt ist fehlgeschlagen." & exit /b 1
rem Neuere Qt-Versionen legen diese DirectX-Compiler bei, Widgets brauchen sie nicht.
if exist "%DATA%\dxcompiler.dll" del "%DATA%\dxcompiler.dll"
if exist "%DATA%\dxil.dll" del "%DATA%\dxil.dll"

rem --- Qt Installer Framework suchen, die zuletzt gefundene Version gewinnt
set "CREATOR="
call :search_ifw "C:\Qt\Tools\QtInstallerFramework"
call :search_ifw "%QTBIN%\..\..\..\Tools\QtInstallerFramework"
if defined IFW_DIR call :check_ifw "%IFW_DIR%"
if not defined CREATOR goto no_ifw

rem --- Installer erzeugen
if not exist "%OUTPUT%" mkdir "%OUTPUT%"
if exist "%SETUP%" del /q "%SETUP%"
if exist "%SETUP%" call :fail "%SETUP% laesst sich nicht ersetzen. Laeuft der Installer noch?" & exit /b 1
echo binarycreator: Installer wird erzeugt ...
"%CREATOR%" --offline-only -c "%STAGE%\config\config.xml" -p "%STAGE%\packages" "%SETUP%"
if errorlevel 1 call :fail "binarycreator ist fehlgeschlagen." & exit /b 1
if not exist "%SETUP%" call :fail "binarycreator hat keine Datei erzeugt." & exit /b 1
echo Installer fertig: %SETUP%
exit /b 0

:no_ifw
echo.
echo %~f0:1:1: warning: Kein Installer erzeugt, das Qt Installer Framework fehlt. Bitte im Qt Maintenance Tool unter Developer and Designer Tools nachinstallieren oder IFW_DIR setzen.
echo Das startfertige Programm liegt in "%DATA%"
if defined REQUIRE_INSTALLER exit /b 1
exit /b 0


rem --- Unterprogramme

rem Dieses Format zeigt Qt Creator im Fenster "Probleme" an.
:fail
echo %~f0:1:1: error: %~1
exit /b 1

:search_ifw
if not exist "%~1\." exit /b 0
pushd "%~1"
for /d %%d in (*) do call :check_ifw "%%~fd"
popd
exit /b 0

:check_ifw
if exist "%~1\bin\binarycreator.exe" set "CREATOR=%~1\bin\binarycreator.exe"
exit /b 0

rem Kopiert eine Vorlage und ersetzt @VERSION@ und @ARCH@. Die Vorlagen duerfen
rem nur ASCII und keine Ausrufezeichen enthalten, also auch keine Kommentare.
:fill
setlocal EnableDelayedExpansion
for /f "usebackq delims=" %%l in ("%~1") do (
    set "LINE=%%l"
    set "LINE=!LINE:@VERSION@=%VERSION%!"
    set "LINE=!LINE:@ARCH@=%ARCH%!"
    >>"%~2" echo !LINE!
)
endlocal
exit /b 0

:copy_vcruntime
set "VCARCH=x64"
if "%ARCH%"=="win32" set "VCARCH=x86"
if "%ARCH%"=="winarm64" set "VCARCH=arm64"
if not exist "%VCToolsRedistDir%\%VCARCH%\." exit /b 0
pushd "%VCToolsRedistDir%\%VCARCH%"
for /d %%d in (Microsoft.VC*.CRT) do copy /y "%%~fd\*.dll" "%DATA%\" >nul
popd
if exist "%DATA%\vcruntime140.dll" set "RUNTIME=--no-compiler-runtime"
exit /b 0
