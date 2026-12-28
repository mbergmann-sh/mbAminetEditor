# mbAminetEditor

[English](README.md) | **Deutsch**

<img src="resources/mbamineteditor.png" alt="Programmsymbol mit Boing Ball" width="96" align="right">

Editor für Pakete im [Aminet](https://aminet.net/), dem Software-Archiv für den
Amiga. Das Programm packt ein Verzeichnis samt `.info`-Datei als `.lha`, schreibt
die passende `.readme`, prüft beides nach den Aminet-Regeln und lädt es per FTP
hoch. Es läuft unter Windows, macOS und Linux, auf Deutsch und Englisch, und ist
mit C++17 und Qt 6 geschrieben.

![Hauptfenster](docs/screenshot-de.png)

Version 1.2.2, © 2026 Michael Bergmann, GPL-3.0-or-later (siehe `LICENSE`).

## Download

Installer für Windows (64 Bit) und Ubuntu 24.04 liegen auf der
[Release-Seite](https://github.com/mbergmann-sh/mbAminetEditor/releases/latest).
Für andere Systeme siehe [Bauen](#bauen).

## Bedienung

1. Unter **Bearbeiten > Voreinstellungen** einmalig Author, Uploader und
   Ausgabeverzeichnis eintragen. Neue Projekte übernehmen diese Werte.
2. Verzeichnis auswählen, Header ausfüllen, Beschreibung schreiben.
3. **Paket erstellen** (Strg+B) erzeugt `.lha` und `.readme`.
4. **Auf Aminet hochladen** (Strg+U) sendet nach einer Rückfrage beide Dateien,
   zuerst das Archiv. Scheitert die zweite, sendet ein neuer Versuch nur diese.

| Taste | Aktion |
|---|---|
| Strg+N | Neues Projekt |
| Strg+B | Paket erstellen |
| Strg+U | Hochladen |
| Strg+T | Vorlage einfügen |
| Strg+, | Voreinstellungen |

Auf dem Mac gilt die Befehlstaste statt Strg.

## Regeln, die das Programm prüft

- Archivname: höchstens 23 Zeichen ohne Endung, weil Aminets Grenze von
  30 Zeichen auch für `<name>.readme` gilt.
- Versionsangaben wie `_1.2` oder `v12` im Namen sind gesperrt, andere Ziffern
  ergeben nur einen Hinweis.
- Pflichtfelder: Short, Uploader, Type und Architecture.
- Distribution: nur `Aminet`, `NoCD` oder keine Angabe.
- Readme: ISO-8859-1, nur LF, höchstens 78 Zeichen pro Zeile. Zeichen außerhalb
  von ISO-8859-1 sind rot markiert; das Programm fragt vor dem Ersetzen.

## LhA

Der eingebaute Packer erzeugt `-lh5-` mit Headern der Stufe 0, wie LhA auf dem
Amiga. Jedes Archiv wird nach dem Packen zur Probe entpackt. Nicht aufgenommen
werden Verknüpfungen sowie `.DS_Store`, `._*`, `Thumbs.db` und `desktop.ini`.

Zum Verzeichnis `Apps/mbChess` gehört das Icon `Apps/mbChess.info`. Es kommt
neben dem Verzeichnis ins Archiv. Fehlt es, legt das Programm ein eigenes
Schubladen-Icon unter diesem Namen ins Archiv; auf der Platte ändert sich
nichts. Ab AmigaOS 3.5 ist es ein farbiges Icon mit Boing Ball, auf
älteren Systemen ein klassisches in vier Farben. Beide erzeugt
`resources/make_drawer_icon.py`.

Alle Dateien erhalten die Amiga-Schutzbits `rwed`. Das Skript-Bit (`s`) setzt
der Packer nicht.

In den Voreinstellungen lässt sich stattdessen ein externes Programm eintragen.
Es muss `lha a <archiv> <dateien>` und `lha t <archiv>` verstehen, wie
[LHa for UNIX](https://github.com/jca02266/lha). Das Debian-Paket `lhasa`
eignet sich nicht, es kann nur entpacken.

## Bauen

Benötigt wird Qt 6.4 oder neuer mit qmake und ein C++17-Compiler. Weitere
Bibliotheken sind nicht nötig.

    git clone https://github.com/mbergmann-sh/mbAminetEditor.git
    cd mbAminetEditor
    mkdir build && cd build
    qmake6 ../mbAminetEditor.pro
    make

Tests, ohne Internet:

    mkdir build-tests && cd build-tests
    qmake6 ../tests/tests.pro && make && ./tst_core

**Stand der Tests:** Gebaut und getestet ist das Programm unter Ubuntu 24.04.
Der Windows-Installer ist unter Windows getestet, auch Deinstallation und
Neuinstallation. Die erzeugten Archive lassen sich unter AmigaOS 3.2.3 mit
`lha.run` aus dem Aminet problemlos entpacken, und die Programme laufen: in
WinUAE, auf einem Pi 400 mit PI4000 und auf einem echten Amiga 500+ mit PiStorm
und FrameThrower. Das Hochladen ist bisher nur mit einem lokalen
FTP-Server getestet. Das macOS-Skript und Debian 13 sind noch nicht erprobt.
Rückmeldungen bitte als
[Issue](https://github.com/mbergmann-sh/mbAminetEditor/issues).

## Installer

Alle Skripte legen ihr Ergebnis in `Output/` ab. Die Versionsnummer steht in
`mbAminetEditor.pro`; für Debian muss `debian/changelog` dazu passen.

### Debian und Ubuntu

    sudo apt install build-essential debhelper qt6-base-dev qt6-tools-dev-tools qt6-l10n-tools
    bash deploy/build_debian.sh

Das Paket trägt den Codenamen des Systems, auf dem es gebaut wurde, zum
Beispiel `mbamineteditor_1.2.2_amd64-trixie.deb`. Bitte auf jedem Zielsystem
einzeln bauen.

### Windows

Über das Qt Maintenance Tool werden gebraucht: Qt 6 (MinGW 64-bit mit der
passenden Toolchain oder Microsoft Visual C++) und unter „Developer and
Designer Tools“ das **Qt Installer Framework**.

**In Qt Creator:** `mbAminetEditor.pro` öffnen, links unten von „Debug“ auf
**„Release“** umschalten und bauen. Nach dem Linken laufen automatisch
`windeployqt` und das Installer Framework. Das Ergebnis liegt im
Projektverzeichnis:

    Output\mbAminetEditor-<Version>-win64-setup.exe

- Debug-Builds erzeugen keinen Installer.
- Beides läuft nur, wenn neu gelinkt wurde. Nach Änderungen allein an Lizenz
  oder Installer-Dateien „Alles neu erstellen“ wählen.
- Fehlt das Installer Framework, steht im Fenster „Probleme“ eine Warnung. Liegt
  es nicht unter `<Qt>\Tools\QtInstallerFramework`, in den Build-Umgebungsvariablen
  `IFW_DIR` setzen. Danach „Alles neu erstellen“.
- `CONFIG+=no_installer` bei den qmake-Argumenten schaltet beides ab.
- Das startfertige Programm samt DLLs liegt zusätzlich im Build-Verzeichnis unter
  `installer-staging\packages\de.mb.amineteditor\data`.

**Auf der Kommandozeile:** in der Eingabeaufforderung „Qt 6.x.x (MinGW ...
64-bit)“ oder mit gesetztem `QT_DIR` in „x64 Native Tools Command Prompt“:

    deploy\build_windows.bat

**Der Installer**

- schlägt `C:\mbAmineteditor` vor,
- installiert nur, wenn die Lizenz bestätigt ist,
- findet eine vorhandene Version und fragt, ob sie zuerst deinstalliert werden
  soll. Bei „Nein“ bricht er ab,
- legt `Uninstall.exe` ab, erreichbar auch über Startmenü und
  Windows-Softwareverwaltung. Sie entfernt nur, was der Installer angelegt hat.
  Eigene Dateien im Verzeichnis und die Voreinstellungen bleiben erhalten.

Der Installer ist nicht signiert, SmartScreen zeigt deshalb beim ersten Start
eine Warnung.

### macOS

    QT_DIR=~/Qt/6.4.3/macos bash deploy/build_macos.sh

Es entstehen ein `.pkg` und ein `.dmg`.

**Qt-Version:** Für macOS 10.15 muss es Qt 6.4 sein, ab Qt 6.5 ist macOS 11
nötig.

**Bauen auf Catalina:** Qt 6.4 verlangt offiziell Xcode 13, das auf Catalina
nicht läuft. Ein Versuch mit Xcode 12.4 lohnt sich, ist aber nicht erprobt.
Sicherer ist es, auf einem neueren Mac mit Qt 6.4.3 zu bauen. Das Ergebnis ist
für macOS 10.15 eingestellt.

**Ohne Apple Developer ID** blockiert Gatekeeper den ersten Start. Dann im
Finder mit gedrückter Ctrl-Taste auf die Datei klicken und „Öffnen“ wählen.
Mit Developer ID lassen sich `SIGN_APP` und `SIGN_INSTALLER` setzen, die
Beglaubigung durch Apple (notarytool) kommt dann noch hinzu.

## Dateien

| Pfad | Inhalt |
|---|---|
| `src/MainWindow.*` | Hauptfenster |
| `src/PreferencesDialog.*`, `src/AppSettings.*` | Voreinstellungen |
| `src/ReadmeEditor.*` | Editor mit Linie bei Spalte 78 |
| `src/ReadmeWriter.*` | Format der `.readme` |
| `src/PackageValidator.*` | Prüfregeln |
| `src/AminetCategories.h` | alle Kategorien, Stand Dezember 2026 |
| `src/LhaArchive.*`, `src/LhaPacker.*` | Packer |
| `src/FtpUploader.*` | FTP-Client |
| `translations/` | Deutsch und Englisch |
| `resources/` | Symbol und das Skript, das es erzeugt |
| `deploy/`, `debian/`, `installer/` | Paketbau |
| `tests/` | automatische Tests |
| `docs/` | Screenshots und Spenden-Knopf |

## Den Autor unterstützen

mbAminetEditor ist freie Software und entsteht in der Freizeit, aus Liebe zum
Amiga. Wenn dir das Programm beim Hochladen ins Aminet Arbeit abnimmt, freue ich
mich sehr über einen kleinen Beitrag. Er hilft dabei, das Programm weiter zu
pflegen. Fehlerberichte, Ideen und ein nettes Wort sind genauso willkommen!

[![Mit PayPal unterstützen](docs/paypal-de.svg)](https://www.paypal.me/michaelbergmann1570)

## Lizenz

GNU General Public License, Version 3 oder neuer, siehe [LICENSE](LICENSE).
