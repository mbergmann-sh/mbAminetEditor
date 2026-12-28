// mbAminetEditor - packt ein Verzeichnis samt .info-Datei
// Fehlt die .info-Datei, kommt ein mitgeliefertes Schubladen-Icon ins Archiv.
// Das Quellverzeichnis bleibt dabei unverändert.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTemporaryDir>
#include <QThread>

#include <atomic>
#include <memory>

class LhaPacker : public QObject
{
    Q_OBJECT

public:
    struct Job {
        QString sourceDirectory;
        QString archiveFile;
        QString externalTool;    // leer = eingebauter Packer
    };

    explicit LhaPacker(QObject *parent = nullptr);
    ~LhaPacker() override;

    // Pfad der zugehörigen Icon-Datei neben dem Verzeichnis oder leer.
    // Groß- und Kleinschreibung der Endung spielt wie auf dem Amiga keine Rolle.
    static QString findInfoFile(const QString &sourceDirectory);

    // Inhalt des mitgelieferten Schubladen-Icons.
    static QByteArray defaultIcon();

    void start(const Job &job);
    void cancel();
    bool isRunning() const;

signals:
    void progress(int percent);
    void logMessage(const QString &text);
    void finished(bool success, const QString &error);

private:
    void runBuiltIn(const Job &job);
    void runExternal(const Job &job);
    void addDefaultIconExternal();
    void testExternal();
    void finishExternal(bool success, const QString &error);

    QThread *m_thread = nullptr;
    QProcess *m_process = nullptr;
    Job m_job;
    QString m_temporaryArchive;
    std::unique_ptr<QTemporaryDir> m_iconDirectory;
    std::atomic_bool m_cancel{false};
};
