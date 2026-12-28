# mbAminetEditor

**English** | [Deutsch](README.de.md)

<img src="resources/mbamineteditor.png" alt="Application icon with a Boing Ball" width="96" align="right">

An editor for packages on [Aminet](https://aminet.net/), the Amiga software
archive. It packs a directory and its `.info` file as `.lha`, writes the matching
`.readme`, checks both against the Aminet rules and uploads them by FTP. It runs
on Windows, macOS and Linux, in English and German, and is written in C++17 with
Qt 6.

![Main window](docs/screenshot-en.png)

Version 1.2.2, © 2026 Michael Bergmann, GPL-3.0-or-later (see `LICENSE`).

## Download

Installers for Windows (64-bit) and Ubuntu 24.04 are on the
[releases page](https://github.com/mbergmann-sh/mbAminetEditor/releases/latest).
For other systems, see [Building](#building).

## Usage

1. Enter author, uploader and output directory once under **Edit >
   Preferences**. New projects start with these values.
2. Choose a directory, fill in the header and write the description.
3. **Create package** (Ctrl+B) produces the `.lha` and the `.readme`.
4. **Upload to Aminet** (Ctrl+U) asks for confirmation and sends both files, the
   archive first. If the second one fails, a new attempt sends only that file.

| Key | Action |
|---|---|
| Ctrl+N | New project |
| Ctrl+B | Create package |
| Ctrl+U | Upload |
| Ctrl+T | Insert template |
| Ctrl+, | Preferences |

On a Mac, use the Command key instead of Ctrl.

## Rules the program checks

- Archive name: at most 23 characters without the extension, because Aminet's
  limit of 30 characters also applies to `<name>.readme`.
- Version numbers in the name, such as `_1.2` or `v12`, are rejected. Other
  digits only give a hint.
- Required fields: Short, Uploader, Type and Architecture.
- Distribution: only `Aminet`, `NoCD` or not specified.
- Readme: ISO-8859-1, LF only, at most 78 characters per line. Characters outside
  ISO-8859-1 are marked in red; the program asks before replacing them.

## LhA

The built-in packer writes `-lh5-` with level 0 headers, like LhA on the Amiga.
Every archive is unpacked once as a test after packing. Links as well as
`.DS_Store`, `._*`, `Thumbs.db` and `desktop.ini` are left out.

The directory `Apps/mbChess` belongs to the icon `Apps/mbChess.info`. The icon is
stored next to the directory in the archive. If it is missing, the program adds
its own drawer icon under that name to the archive; nothing changes on disk.
On AmigaOS 3.5 and newer it is a color icon with a Boing Ball, on older systems a
classic four-color icon. `resources/make_drawer_icon.py` generates both.

All files get the Amiga protection bits `rwed`. The packer does not set the
script bit (`s`).

An external program can be set in the preferences instead. It must understand
`lha a <archive> <files>` and `lha t <archive>`, as
[LHa for UNIX](https://github.com/jca02266/lha) does. The Debian package `lhasa`
is not suitable because it can only unpack.

## Building

You need Qt 6.4 or newer with qmake and a C++17 compiler. No other libraries are
required.

    git clone https://github.com/mbergmann-sh/mbAminetEditor.git
    cd mbAminetEditor
    mkdir build && cd build
    qmake6 ../mbAminetEditor.pro
    make

Tests, no internet needed:

    mkdir build-tests && cd build-tests
    qmake6 ../tests/tests.pro && make && ./tst_core

**Test status:** The program is built and tested on Ubuntu 24.04. The Windows
installer has been tested on Windows, including uninstalling and reinstalling.
Archives made with it unpack without problems on AmigaOS 3.2.3 with `lha.run`
from Aminet, and the unpacked programs run: in WinUAE, on a Pi 400 with PI4000
and on a real Amiga 500+ with PiStorm and FrameThrower. Uploading has
only been tested against a local FTP server so far. The macOS script and Debian 13
are still untested. Please report your experience as an
[issue](https://github.com/mbergmann-sh/mbAminetEditor/issues).

## Installers

All scripts put their result in `Output/`. The version number is set in
`mbAminetEditor.pro`; for Debian, `debian/changelog` must match it.

### Debian and Ubuntu

    sudo apt install build-essential debhelper qt6-base-dev qt6-tools-dev-tools qt6-l10n-tools
    bash deploy/build_debian.sh

The package name contains the codename of the system it was built on, for example
`mbamineteditor_1.2.2_amd64-trixie.deb`. Build it separately on each target
system.

### Windows

Install these with the Qt Maintenance Tool: Qt 6 (MinGW 64-bit with its toolchain,
or Microsoft Visual C++) and, under "Developer and Designer Tools", the **Qt
Installer Framework**.

**In Qt Creator:** open `mbAminetEditor.pro`, switch from "Debug" to **"Release"**
at the bottom left and build. After linking, `windeployqt` and the Installer
Framework run automatically. The result is in the project directory:

    Output\mbAminetEditor-<version>-win64-setup.exe

- Debug builds do not create an installer.
- Both steps only run when the program was linked again. After changing only the
  license or installer files, choose "Rebuild".
- If the Installer Framework is missing, a warning appears in the "Issues" pane.
  If it is not in `<Qt>\Tools\QtInstallerFramework`, set `IFW_DIR` in the build
  environment. Then choose "Rebuild".
- `CONFIG+=no_installer` in the qmake arguments turns both steps off.
- The ready-to-run program with its DLLs is also in the build directory under
  `installer-staging\packages\de.mb.amineteditor\data`.

**On the command line:** in the "Qt 6.x.x (MinGW ... 64-bit)" prompt, or in "x64
Native Tools Command Prompt" with `QT_DIR` set:

    deploy\build_windows.bat

**The installer**

- suggests `C:\mbAmineteditor`,
- only installs after the license has been accepted,
- finds an existing version and asks whether to uninstall it first. Choosing "No"
  cancels the installation,
- adds `Uninstall.exe`, also available from the Start menu and the Windows app
  settings. It only removes what the installer created. Your own files in that
  directory and the preferences are kept.

The installer is not signed, so SmartScreen shows a warning on first start.

### macOS

    QT_DIR=~/Qt/6.4.3/macos bash deploy/build_macos.sh

This creates a `.pkg` and a `.dmg`.

**Qt version:** macOS 10.15 needs Qt 6.4; Qt 6.5 and newer require macOS 11.

**Building on Catalina:** Qt 6.4 officially requires Xcode 13, which does not run
on Catalina. Xcode 12.4 may work but is untested. Building on a newer Mac with
Qt 6.4.3 is safer. The result targets macOS 10.15.

**Without an Apple Developer ID**, Gatekeeper blocks the first start. In Finder,
Control-click the file and choose "Open". With a Developer ID you can set
`SIGN_APP` and `SIGN_INSTALLER`; notarization by Apple (notarytool) is then an
additional step.

## Files

| Path | Contents |
|---|---|
| `src/MainWindow.*` | main window |
| `src/PreferencesDialog.*`, `src/AppSettings.*` | preferences |
| `src/ReadmeEditor.*` | editor with a line at column 78 |
| `src/ReadmeWriter.*` | `.readme` format |
| `src/PackageValidator.*` | validation rules |
| `src/AminetCategories.h` | all categories, as of December 2026 |
| `src/LhaArchive.*`, `src/LhaPacker.*` | packer |
| `src/FtpUploader.*` | FTP client |
| `translations/` | German and English |
| `resources/` | icon and the script that generates it |
| `deploy/`, `debian/`, `installer/` | packaging |
| `tests/` | automated tests |
| `docs/` | screenshots and donation button |

## Support the author

mbAminetEditor is free software, written in spare time out of love for the Amiga.
If it saves you some work with your Aminet uploads, a small contribution would be
a lovely way to say thank you. It helps to keep the program maintained. Bug
reports, ideas and a friendly word are just as welcome!

[![Donate with PayPal](docs/paypal-en.svg)](https://www.paypal.me/michaelbergmann1570)

## License

GNU General Public License, version 3 or later, see [LICENSE](LICENSE).
