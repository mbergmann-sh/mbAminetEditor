// SPDX-License-Identifier: GPL-3.0-or-later
#include "AppSettings.h"

#include <QSettings>
#include <QStandardPaths>

AppSettings AppSettings::load()
{
    const QSettings s;
    AppSettings a;
    a.language = s.value(QStringLiteral("user/language")).toString();
    a.author = s.value(QStringLiteral("user/author")).toString();
    a.uploader = s.value(QStringLiteral("user/uploader")).toString();
    a.outputDirectory = s.value(QStringLiteral("user/outputDirectory"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString();
    a.lhaTool = s.value(QStringLiteral("user/lhaTool")).toString();
    a.ftpServer = s.value(QStringLiteral("ftp/server"), a.ftpServer).toString();
    a.ftpPort = quint16(s.value(QStringLiteral("ftp/port"), a.ftpPort).toUInt());
    a.ftpUser = s.value(QStringLiteral("ftp/user"), a.ftpUser).toString();
    a.ftpPassword = s.value(QStringLiteral("ftp/password")).toString();
    a.ftpDirectory = s.value(QStringLiteral("ftp/directory"), a.ftpDirectory).toString();
    return a;
}

void AppSettings::save() const
{
    QSettings s;
    s.setValue(QStringLiteral("user/language"), language);
    s.setValue(QStringLiteral("user/author"), author);
    s.setValue(QStringLiteral("user/uploader"), uploader);
    s.setValue(QStringLiteral("user/outputDirectory"), outputDirectory);
    s.setValue(QStringLiteral("user/lhaTool"), lhaTool);
    s.setValue(QStringLiteral("ftp/server"), ftpServer);
    s.setValue(QStringLiteral("ftp/port"), ftpPort);
    s.setValue(QStringLiteral("ftp/user"), ftpUser);
    s.setValue(QStringLiteral("ftp/password"), ftpPassword);
    s.setValue(QStringLiteral("ftp/directory"), ftpDirectory);
}

QString AppSettings::effectiveFtpPassword() const
{
    return ftpPassword.isEmpty() ? emailFromUploader(uploader) : ftpPassword;
}

QString AppSettings::emailFromUploader(const QString &uploader)
{
    const QString address = uploader.section(QLatin1Char('('), 0, 0).trimmed();
    return address.contains(QLatin1Char('@')) ? address : QString();
}
