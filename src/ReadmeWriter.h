// mbAminetEditor - Erzeugung der .readme-Datei
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QString>

struct ReadmeData
{
    QString shortText;
    QString author;
    QString uploader;
    QString type;
    QString version;
    QString architecture;
    QString distribution;
    QString replaces;
    QString requirements;
    QString kurz;
    QString description;
};

namespace ReadmeWriter {

constexpr int MaxLineLength = 78;

// Vollständiger Text: Header, Leerzeile, umbrochene Beschreibung; nur "\n".
QString build(const ReadmeData &data);

// Eine Headerzeile, z. B. "Short:        Text".
QString headerLine(const QString &tag, const QString &value);

// Bricht nur Zeilen um, die länger als width sind. Einrückungen und
// Aufzählungszeichen ("- ", "* ") werden für Folgezeilen übernommen.
QString wrap(const QString &text, int width = MaxLineLength);

// Erstes Zeichen ab Position from, das Latin-1 nicht darstellen kann, sonst -1.
int firstNonLatin1(const QString &text, int from = 0);

// Ersetzt typografische Zeichen durch ASCII, alles Übrige durch "?".
QString toLatin1Compatible(const QString &text);

// Schreibt die Datei binär in ISO-8859-1 mit LF als Zeilenende.
bool write(const QString &fileName, const ReadmeData &data, QString *error);

}
