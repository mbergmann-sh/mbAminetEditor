// SPDX-License-Identifier: GPL-3.0-or-later
#include "ReadmeWriter.h"

#include <QHash>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringList>

namespace {

constexpr int HeaderColumn = 14;

QString expandTabs(const QString &line)
{
    QString out;
    for (const QChar c : line) {
        if (c == QLatin1Char('\t'))
            out += QString(8 - out.size() % 8, QLatin1Char(' '));
        else
            out += c;
    }
    return out;
}

void trimRight(QString &line)
{
    while (!line.isEmpty() && line.back().isSpace() && line.back() != QChar(0xA0))
        line.chop(1);
}

QStringList wrapLine(QString line, int width)
{
    static const QRegularExpression indentPattern(QStringLiteral("^( *(?:[-*+o] +)?)"));
    int indent = int(indentPattern.match(line).capturedLength(1));
    if (indent > width / 2)
        indent = 0;

    QStringList result;
    while (line.size() > width) {
        // Umbruch am letzten Leerzeichen, das noch passt.
        int cut = int(line.lastIndexOf(QLatin1Char(' '), width));
        QString head;
        if (cut > indent) {
            head = line.left(cut);
            line = line.mid(cut + 1);
        } else {
            head = line.left(width);   // überlanges Wort hart trennen
            line = line.mid(width);
        }
        trimRight(head);
        result << head;
        int skip = 0;
        while (skip < line.size() && line.at(skip) == QLatin1Char(' '))
            ++skip;
        line = line.mid(skip);
        if (line.isEmpty())
            return result;
        line.prepend(QString(indent, QLatin1Char(' ')));
    }
    result << line;
    return result;
}

}

QString ReadmeWriter::headerLine(const QString &tag, const QString &value)
{
    return (tag + QLatin1Char(':')).leftJustified(HeaderColumn) + value.simplified();
}

QString ReadmeWriter::wrap(const QString &text, int width)
{
    QString normalized = text;
    normalized.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    normalized.replace(QChar(0x2028), QLatin1Char('\n'));
    normalized.replace(QChar(0x2029), QLatin1Char('\n'));

    QStringList out;
    const QStringList lines = normalized.split(QLatin1Char('\n'));
    for (const QString &source : lines) {
        QString line = expandTabs(source);
        trimRight(line);
        out << wrapLine(line, width);
    }
    return out.join(QLatin1Char('\n'));
}

QString ReadmeWriter::build(const ReadmeData &d)
{
    QString out;
    const auto add = [&out](const char *tag, const QString &value) {
        if (!value.trimmed().isEmpty())
            out += headerLine(QLatin1String(tag), value) + QLatin1Char('\n');
    };
    // "Short" muss die erste Zeile sein.
    add("Short", d.shortText);
    add("Author", d.author);
    add("Uploader", d.uploader);
    add("Type", d.type);
    add("Version", d.version);
    add("Architecture", d.architecture);
    add("Distribution", d.distribution);
    add("Replaces", d.replaces);
    add("Requires", d.requirements);
    add("Kurz", d.kurz);

    QString body = wrap(d.description);
    while (body.startsWith(QLatin1Char('\n')))
        body.remove(0, 1);
    while (body.endsWith(QLatin1Char('\n')))
        body.chop(1);
    if (!body.isEmpty())
        out += QLatin1Char('\n') + body + QLatin1Char('\n');
    return out;
}

int ReadmeWriter::firstNonLatin1(const QString &text, int from)
{
    for (int i = from; i < text.size(); ++i) {
        const ushort u = text.at(i).unicode();
        // 0x80-0x9F sind in ISO-8859-1 Steuerzeichen.
        if (u > 0xFF || (u >= 0x80 && u <= 0x9F))
            return i;
    }
    return -1;
}

QString ReadmeWriter::toLatin1Compatible(const QString &text)
{
    static const QHash<ushort, QString> map = {
        {0x2018, QStringLiteral("'")}, {0x2019, QStringLiteral("'")},
        {0x201A, QStringLiteral("'")}, {0x2039, QStringLiteral("'")},
        {0x203A, QStringLiteral("'")}, {0x201C, QStringLiteral("\"")},
        {0x201D, QStringLiteral("\"")}, {0x201E, QStringLiteral("\"")},
        {0x2010, QStringLiteral("-")}, {0x2011, QStringLiteral("-")},
        {0x2012, QStringLiteral("-")}, {0x2013, QStringLiteral("-")},
        {0x2014, QStringLiteral("--")}, {0x2022, QStringLiteral("*")},
        {0x2026, QStringLiteral("...")}, {0x20AC, QStringLiteral("EUR")},
        {0x2122, QStringLiteral("(TM)")}, {0x2192, QStringLiteral("->")},
        {0x2190, QStringLiteral("<-")}, {0x2264, QStringLiteral("<=")},
        {0x2265, QStringLiteral(">=")}, {0x1E9E, QStringLiteral("SS")},
        {0x0152, QStringLiteral("OE")}, {0x0153, QStringLiteral("oe")},
        {0x202F, QStringLiteral(" ")}, {0x2009, QStringLiteral(" ")},
        {0x200B, QString()}, {0xFEFF, QString()},
    };
    // NFC fasst "a" + Umlautpunkte zusammen, wie sie macOS gern liefert.
    const QString composed = text.normalized(QString::NormalizationForm_C);
    QString out;
    for (int i = 0; i < composed.size(); ++i) {
        const QChar c = composed.at(i);
        if (firstNonLatin1(QString(c)) < 0) {
            out += c;
            continue;
        }
        const auto it = map.constFind(c.unicode());
        if (it != map.constEnd()) {
            out += *it;
            continue;
        }
        // Ersatzpaare (Emoji usw.) ergeben nur ein Fragezeichen.
        if (c.isHighSurrogate() && i + 1 < composed.size() && composed.at(i + 1).isLowSurrogate()) {
            ++i;
            out += QLatin1Char('?');
            continue;
        }
        // Akzentbuchstaben außerhalb von Latin-1 auf den Grundbuchstaben kürzen.
        const QString base = c.decomposition();
        out += (!base.isEmpty() && firstNonLatin1(base.left(1)) < 0) ? base.left(1)
                                                                     : QStringLiteral("?");
    }
    return out;
}

bool ReadmeWriter::write(const QString &fileName, const ReadmeData &data, QString *error)
{
    // Ohne QIODevice::Text: Windows darf aus "\n" kein "\r\n" machen.
    QSaveFile file(fileName);
    const QByteArray bytes = build(data).toLatin1();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}
