// mbAminetEditor - schlanker FTP-Client für den Upload (RFC 959, RFC 2428)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Qt 6 liefert kein FTP mehr mit, deshalb steuert diese Klasse den Ablauf
// selbst: USER, PASS, TYPE I, CWD, dann je Datei PASV/EPSV und STOR, am Ende QUIT.
#pragma once

#include <QFile>
#include <QObject>
#include <QStringList>
#include <QTcpSocket>
#include <QTimer>

class FtpUploader : public QObject
{
    Q_OBJECT

public:
    struct Target {
        QString host;
        quint16 port = 21;
        QString user;
        QString password;
        QString directory;
    };

    explicit FtpUploader(QObject *parent = nullptr);

    void start(const Target &target, const QStringList &files);
    void cancel();
    bool isRunning() const { return m_state != State::Idle; }
    void setTimeout(int milliseconds) { m_timer.setInterval(milliseconds); }

signals:
    void progress(int percent);
    void logMessage(const QString &text);
    void fileUploaded(const QString &file);
    void finished(bool success, const QString &error);

private:
    enum class State { Idle, Greeting, User, Password, Type, Directory, Passive, Store, Transfer, Quit };

    void onControlReadyRead();
    void handleReply(int code, const QString &text);
    void send(const QString &command, const QString &logAs = QString());
    void login();
    void nextFile();
    void openDataConnection(quint16 port);
    void pumpData();
    void onDataBytesWritten();
    void finishDataIfDone();
    void fail(const QString &error);
    void finish(bool success, const QString &error);

    QTcpSocket m_control;
    QTcpSocket m_data;
    QTimer m_timer;
    QFile m_file;
    State m_state = State::Idle;
    Target m_target;
    QStringList m_files;
    int m_index = 0;
    QByteArray m_buffer;
    int m_multilineCode = 0;
    qint64 m_totalBytes = 0;
    qint64 m_finishedBytes = 0;
    qint64 m_queued = 0;
    bool m_dataConnected = false;
    bool m_storeAccepted = false;
    bool m_dataClosed = false;
    bool m_transferConfirmed = false;
};
