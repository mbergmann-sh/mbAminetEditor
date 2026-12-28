// SPDX-License-Identifier: GPL-3.0-or-later
#include "PackageValidator.h"

#include "AminetCategories.h"

#include <QRegularExpression>

namespace {

using V = PackageValidator;

// Eindeutige Versionsangaben im Namen: "_1.2", "1_2", "-v12", "ToolV2".
const QRegularExpression &versionInName()
{
    static const QRegularExpression re(QStringLiteral(
        "[0-9][._][0-9]|(?:^|[^A-Za-z])[vV][0-9]|[a-z]V[0-9]"));
    return re;
}

}

PackageValidator::Issues PackageValidator::checkBaseName(const QString &name)
{
    Issues issues;
    const auto add = [&issues](Severity s, const QString &m) {
        issues.append({s, Field::FileName, m});
    };
    if (name.isEmpty()) {
        add(Severity::Error, tr("Please enter an archive name."));
        return issues;
    }
    static const QRegularExpression allowed(QStringLiteral("^[A-Za-z0-9._-]+$"));
    if (!allowed.match(name).hasMatch())
        add(Severity::Error, tr("Only letters, digits, dots, underscores and hyphens are allowed."));
    if (!name.at(0).isLetterOrNumber())
        add(Severity::Error, tr("The name must start with a letter or a digit."));
    if (name.size() > MaxBaseName)
        add(Severity::Error, tr("The name may have at most %1 characters without extension.").arg(MaxBaseName));
    if (name.endsWith(QLatin1String(".lha"), Qt::CaseInsensitive)
        || name.endsWith(QLatin1String(".readme"), Qt::CaseInsensitive))
        add(Severity::Error, tr("Enter the name without extension."));

    static const QRegularExpression digits(QStringLiteral("[0-9]"));
    if (versionInName().match(name).hasMatch())
        add(Severity::Error, tr("The name must not contain a version number. Aminet replaces the old file on updates."));
    else if (digits.match(name).hasMatch())
        add(Severity::Warning, tr("The name contains digits. Make sure they are not a version number."));
    if (name != name.toLower())
        add(Severity::Warning, tr("Lower case is preferred for file names."));
    return issues;
}

PackageValidator::Issues PackageValidator::checkData(const ReadmeData &d)
{
    Issues issues;
    const auto add = [&issues](Severity s, Field f, const QString &m) {
        issues.append({s, f, m});
    };

    // Short: Pflicht, höchstens 40 Zeichen, ohne Versionsnummer.
    const QString shortText = d.shortText.simplified();
    if (shortText.isEmpty())
        add(Severity::Error, Field::Short, tr("\"Short\" is required."));
    if (shortText.size() > MaxShort)
        add(Severity::Error, Field::Short, tr("\"Short\" may have at most %1 characters.").arg(MaxShort));
    static const QRegularExpression explicitVersion(
        QStringLiteral("(?:^|[^A-Za-z0-9])v(?:ersion|er)?[. ]?[0-9]"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression anyVersion(QStringLiteral("[0-9]\\.[0-9]"));
    const QString version = d.version.simplified();
    const bool containsOwnVersion = !version.isEmpty() && version.contains(QLatin1Char('.'))
        && QRegularExpression(QStringLiteral("(?<![0-9.])") + QRegularExpression::escape(version)
                              + QStringLiteral("(?![0-9])")).match(shortText).hasMatch();
    if (explicitVersion.match(shortText).hasMatch() || containsOwnVersion)
        add(Severity::Error, Field::Short, tr("\"Short\" must not contain the version number. Use the \"Version\" field."));
    else if (anyVersion.match(shortText).hasMatch())
        add(Severity::Warning, Field::Short, tr("\"Short\" seems to contain a version number."));

    if (d.author.trimmed().isEmpty())
        add(Severity::Warning, Field::Author, tr("\"Author\" is empty."));

    // Uploader: lesbare E-Mail-Adresse ist Pflicht, der Name dahinter üblich.
    static const QRegularExpression uploaderPattern(
        QStringLiteral("^[^\\s@()<>]+@[^\\s@()<>]+\\.[^\\s@()<>.]+(\\s+\\([^()]+\\))?$"));
    const auto uploader = uploaderPattern.match(d.uploader.simplified());
    if (d.uploader.trimmed().isEmpty())
        add(Severity::Error, Field::Uploader, tr("\"Uploader\" is required."));
    else if (!uploader.hasMatch())
        add(Severity::Error, Field::Uploader, tr("\"Uploader\" must look like: you@example.org (Your Name)"));
    else if (uploader.captured(1).isEmpty())
        add(Severity::Warning, Field::Uploader, tr("\"Uploader\" has no name in parentheses."));

    if (d.type.trimmed().isEmpty())
        add(Severity::Error, Field::Type, tr("\"Type\" is required."));
    else if (!AminetCategories::contains(d.type.trimmed()))
        add(Severity::Error, Field::Type, tr("\"%1\" is not an Aminet category.").arg(d.type.trimmed()));

    if (version.isEmpty())
        add(Severity::Warning, Field::Version, tr("\"Version\" is empty."));

    // Architecture: mehrere Einträge mit Semikolon, Versionen als x.y.z.
    const QString architecture = d.architecture.simplified();
    if (architecture.isEmpty()) {
        add(Severity::Error, Field::Architecture, tr("\"Architecture\" is required."));
    } else if (architecture.contains(QLatin1Char(','))) {
        add(Severity::Error, Field::Architecture, tr("Separate several architectures with semicolons."));
    } else {
        static const QRegularExpression entry(
            QStringLiteral("^([a-z0-9]+(?:-[a-z0-9]+)?)(?:\\s*(?:>=|<=|>|<|=)\\s*([0-9]+(?:\\.[0-9]+)*))?$"));
        const QStringList known = AminetCategories::architectures();
        const QStringList parts = architecture.split(QLatin1Char(';'));
        for (const QString &part : parts) {
            const auto m = entry.match(part.trimmed());
            if (!m.hasMatch())
                add(Severity::Error, Field::Architecture, tr("\"%1\" is not a valid architecture entry.").arg(part.trimmed()));
            else if (!known.contains(m.captured(1)))
                add(Severity::Warning, Field::Architecture, tr("Aminet does not list the architecture \"%1\".").arg(m.captured(1)));
            else if (!m.captured(2).isEmpty() && m.captured(2).count(QLatin1Char('.')) != 2)
                add(Severity::Warning, Field::Architecture, tr("Write the system version as x.y.z, for example 3.2.0."));
        }
    }

    const QString distribution = d.distribution.trimmed();
    if (!distribution.isEmpty() && distribution != QLatin1String("Aminet")
        && distribution != QLatin1String("NoCD"))
        add(Severity::Error, Field::Distribution, tr("\"Distribution\" may only be \"Aminet\" or \"NoCD\"."));

    if (!d.replaces.trimmed().isEmpty()) {
        static const QRegularExpression path(
            QStringLiteral("^[a-z0-9]+/[a-z0-9]+/[A-Za-z0-9._*?\\[\\]+-]+$"));
        const QStringList parts = d.replaces.split(QLatin1Char(';'));
        for (const QString &part : parts) {
            const QString p = part.trimmed();
            if (!path.match(p).hasMatch())
                add(Severity::Error, Field::Replaces,
                    tr("\"Replaces\" needs full paths such as comm/bbs/OldTool.lha, separated by semicolons."));
            else if (!AminetCategories::contains(p.section(QLatin1Char('/'), 0, 1)))
                add(Severity::Warning, Field::Replaces, tr("\"%1\" is not an Aminet category.")
                                                            .arg(p.section(QLatin1Char('/'), 0, 1)));
        }
    }

    if (d.kurz.simplified().size() > MaxShort)
        add(Severity::Error, Field::Kurz, tr("\"Kurz\" may have at most %1 characters.").arg(MaxShort));

    // Keine Headerzeile darf die 78 Zeichen überschreiten.
    const struct { Field field; const char *tag; const QString &value; } lines[] = {
        {Field::Author, "Author", d.author}, {Field::Uploader, "Uploader", d.uploader},
        {Field::Version, "Version", d.version}, {Field::Architecture, "Architecture", d.architecture},
        {Field::Replaces, "Replaces", d.replaces}, {Field::Requires, "Requires", d.requirements},
    };
    for (const auto &line : lines) {
        const QString tag = QLatin1String(line.tag);
        if (ReadmeWriter::headerLine(tag, line.value).size() > ReadmeWriter::MaxLineLength)
            add(Severity::Error, line.field, tr("\"%1\" is too long: a line may have at most %2 characters.")
                                                 .arg(tag).arg(ReadmeWriter::MaxLineLength));
    }

    if (d.description.trimmed().isEmpty())
        add(Severity::Warning, Field::Description, tr("The description is empty."));
    static const QRegularExpression longWord(
        QStringLiteral("\\S{%1,}").arg(ReadmeWriter::MaxLineLength + 1));
    if (longWord.match(d.description).hasMatch())
        add(Severity::Warning, Field::Description,
            tr("A word or link is longer than %1 characters and will be split.").arg(ReadmeWriter::MaxLineLength));
    return issues;
}

bool PackageValidator::hasErrors(const Issues &issues)
{
    for (const Issue &i : issues) {
        if (i.severity == Severity::Error)
            return true;
    }
    return false;
}

QString PackageValidator::suggestBaseName(const QString &directoryName)
{
    QString s = directoryName.toLower();
    s.replace(QStringLiteral("ä"), QLatin1String("ae"));
    s.replace(QStringLiteral("ö"), QLatin1String("oe"));
    s.replace(QStringLiteral("ü"), QLatin1String("ue"));
    s.replace(QStringLiteral("ß"), QLatin1String("ss"));
    // Versionsangabe am Ende entfernen: "tool_v1.2", "tool-1.2.3", "tool 2.0".
    static const QRegularExpression tail(
        QStringLiteral("[ ._-]*(?:v[ ._]?[0-9]+(?:[._][0-9]+)*|[0-9]+(?:[._][0-9]+)+)[a-z]?$"));
    s.remove(tail);
    static const QRegularExpression invalid(QStringLiteral("[^a-z0-9._-]+"));
    s.replace(invalid, QStringLiteral("_"));
    static const QRegularExpression start(QStringLiteral("^[^a-z0-9]+"));
    s.remove(start);
    s.truncate(MaxBaseName);
    static const QRegularExpression end(QStringLiteral("[._-]+$"));
    s.remove(end);
    return s;
}
