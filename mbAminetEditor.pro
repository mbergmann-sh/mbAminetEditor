# mbAminetEditor - Aminet-Pakete erstellen, prüfen und hochladen
# Copyright (C) 2026 Michael Bergmann, GPL-3.0-or-later

lessThan(QT_MAJOR_VERSION, 6): error("mbAminetEditor benötigt Qt 6.")

QT       += core gui widgets network
CONFIG   += c++17 lrelease embed_translations
CONFIG   -= debug_and_release

TEMPLATE  = app
TARGET    = mbAminetEditor
VERSION   = 1.2.0
DEFINES  += APP_VERSION=\\\"$$VERSION\\\" QT_NO_CAST_FROM_BYTEARRAY

include(src/core.pri)

SOURCES += \
    src/main.cpp \
    src/MainWindow.cpp \
    src/PreferencesDialog.cpp \
    src/ReadmeEditor.cpp

HEADERS += \
    src/MainWindow.h \
    src/PreferencesDialog.h \
    src/ReadmeEditor.h

RESOURCES    += resources/resources.qrc

# lrelease übersetzt die .ts-Dateien beim Bauen, embed_translations legt die
# .qm-Dateien unter :/i18n im Programm ab.
TRANSLATIONS += \
    translations/mbAminetEditor_de.ts \
    translations/mbAminetEditor_en.ts

win32 {
    RC_ICONS            = resources/mbAminetEditor.ico
    RC_LANG             = 0x0407
    QMAKE_TARGET_COMPANY     = "Michael Bergmann"
    QMAKE_TARGET_PRODUCT     = "mbAminetEditor"
    QMAKE_TARGET_DESCRIPTION = "mbAminetEditor"
    QMAKE_TARGET_COPYRIGHT   = "(C) 2026 Michael Bergmann, GPL-3.0-or-later"

    # Installer: Nach jedem Linken im Release-Modus ruft make das Skript
    # deploy/make_installer.bat auf. Es startet windeployqt und erzeugt mit dem
    # Qt Installer Framework Output/mbAminetEditor-VERSION-ARCHITEKTUR-setup.exe.
    # Das klappt in Qt Creator genauso wie auf der Kommandozeile.
    # Abschalten mit CONFIG+=no_installer, einzeln aufrufen mit "make setup".
    contains(QT_ARCH, x86_64): SETUP_ARCH = win64
    else: contains(QT_ARCH, arm64): SETUP_ARCH = winarm64
    else: SETUP_ARCH = win32

    CONFIG(release, debug|release) {
        SETUP_COMMAND = cmd /c call \
            $$shell_quote($$shell_path($$PWD/deploy/make_installer.bat)) \
            $$shell_quote($$shell_path($$OUT_PWD/$${TARGET}.exe)) \
            $$shell_quote($$shell_path($$[QT_INSTALL_BINS])) \
            $$VERSION $$SETUP_ARCH

        !no_installer: QMAKE_POST_LINK = $$SETUP_COMMAND

        setup.depends  = $(DESTDIR_TARGET)
        setup.commands = $$SETUP_COMMAND
        QMAKE_EXTRA_TARGETS += setup
    } else {
        message("Debug-Build: windeployqt und Installer laufen nur im Release-Build.")
    }
}

macx {
    ICON = resources/mbAminetEditor.icns
    QMAKE_MACOSX_DEPLOYMENT_TARGET = 10.15
    QMAKE_TARGET_BUNDLE_PREFIX = de.mb
    QMAKE_INFO_PLIST = deploy/Info.plist
}

unix:!macx {
    TARGET = mbamineteditor
    isEmpty(PREFIX): PREFIX = /usr/local
    target.path = $$PREFIX/bin
    desktop.files = deploy/mbamineteditor.desktop
    desktop.path = $$PREFIX/share/applications
    icon.files = resources/mbamineteditor.png
    icon.path = $$PREFIX/share/icons/hicolor/256x256/apps
    INSTALLS += target desktop icon
}
