# Programmlogik ohne Oberfläche; wird auch von tests/tests.pro verwendet.
INCLUDEPATH += $$PWD

# Quelltexte sind UTF-8, auch für den Microsoft-Compiler.
msvc: QMAKE_CXXFLAGS += /utf-8

# Schubladen-Icon für Verzeichnisse ohne eigene .info-Datei
RESOURCES += $$PWD/../resources/core.qrc

SOURCES += \
    $$PWD/AppSettings.cpp \
    $$PWD/FtpUploader.cpp \
    $$PWD/LhaArchive.cpp \
    $$PWD/LhaPacker.cpp \
    $$PWD/PackageValidator.cpp \
    $$PWD/ReadmeWriter.cpp

HEADERS += \
    $$PWD/AminetCategories.h \
    $$PWD/AppSettings.h \
    $$PWD/FtpUploader.h \
    $$PWD/LhaArchive.h \
    $$PWD/LhaPacker.h \
    $$PWD/PackageValidator.h \
    $$PWD/ReadmeWriter.h
