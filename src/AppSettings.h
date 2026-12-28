// mbAminetEditor - persistente Voreinstellungen
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

struct AppSettings
{
    QString language;          // "" = Systemsprache, sonst "de" oder "en"
    QString author;
    QString uploader;          // Format: name@example.org (Name)
    QString outputDirectory;
    QString lhaTool;           // leer = eingebauter Packer

    QString ftpServer = QStringLiteral("main.aminet.net");
    quint16 ftpPort = 21;
    QString ftpUser = QStringLiteral("anonymous");
    QString ftpPassword;       // leer = E-Mail-Adresse des Uploaders
    QString ftpDirectory = QStringLiteral("/new");

    static AppSettings load();
    void save() const;

    // Das tatsächlich zu sendende Passwort.
    QString effectiveFtpPassword() const;

    // Liefert die E-Mail-Adresse aus "name@example.org (Name)".
    static QString emailFromUploader(const QString &uploader);
};
