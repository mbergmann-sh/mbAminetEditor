// mbAminetEditor - Prüfregeln für Dateinamen und Headerfelder
// Quellen: wiki.aminet.net/Uploading_instructions, /The_Readme_file, /Guidelines
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ReadmeWriter.h"

#include <QCoreApplication>
#include <QList>

class PackageValidator
{
    Q_DECLARE_TR_FUNCTIONS(PackageValidator)

public:
    enum class Severity { Warning, Error };
    enum class Field {
        FileName, Short, Author, Uploader, Type, Version, Architecture,
        Distribution, Replaces, Requires, Kurz, Description
    };
    struct Issue {
        Severity severity;
        Field field;
        QString message;
    };
    using Issues = QList<Issue>;

    // 30 Zeichen gelten auch für "<name>.readme": 30 - 7 = 23.
    static constexpr int MaxBaseName = 23;
    static constexpr int MaxShort = 40;

    static Issues checkBaseName(const QString &name);
    static Issues checkData(const ReadmeData &data);

    static bool hasErrors(const Issues &issues);

    // Vorschlag für einen erlaubten Namen aus einem Verzeichnisnamen.
    static QString suggestBaseName(const QString &directoryName);
};
