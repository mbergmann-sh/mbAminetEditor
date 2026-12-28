// SPDX-License-Identifier: GPL-3.0-or-later
#include "FtpUploader.h"

#include <QFileInfo>
#include <QHostAddress>
#include <QRegularExpression>

namespace {
constexpr qint64 ChunkSize = 16 * 1024;
constexpr qsizetype MaxReplyBytes = 64 * 1024;
}

FtpUploader::FtpUploader(QObject *parent) : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(60000);
    connect(&m_timer, &QTimer::timeout, this, [this] { fail(tr("The server does not respond.")); });

    connect(&m_control, &QTcpSocket::readyRead, this, &FtpUploader::onControlReadyRead);
    connect(&m_control, &QTcpSocket::disconnected, this, [this] {
        if (m_state == State::Quit)
            finish(true, {});
        else
            fail(tr("The server closed the connection."));
    });
    connect(&m_control, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError e) {
        if (e == QAbstractSocket::RemoteHostClosedError)
            return;   // behandelt disconnected()
        if (m_state == State::Quit)
            finish(true, {});
        else
            fail(m_control.errorString());
    });

    connect(&m_data, &QTcpSocket::connected, this, [this] {
        m_dataConnected = true;
        pumpData();
    });
    connect(&m_data, &QTcpSocket::bytesWritten, this, &FtpUploader::onDataBytesWritten);
    connect(&m_data, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        // Nach dem letzten Byte entscheidet die Antwort auf dem Steuerkanal.
        if (!m_dataClosed)
            fail(tr("Data connection: %1").arg(m_data.errorString()));
    });
}

void FtpUploader::start(const Target &target, const QStringList &files)
{
    if (isRunning())
        return;
    m_target = target;
    m_files = files;
    m_index = 0;
    m_buffer.clear();
    m_multilineCode = 0;
    m_totalBytes = 0;
    m_finishedBytes = 0;
    m_state = State::Greeting;

    // Zeilenumbrüche in Zugangsdaten könnten fremde FTP-Befehle einschleusen.
    static const QRegularExpression control(QStringLiteral("[\\x00-\\x1F]"));
    for (const QString &s : {target.host, target.user, target.password, target.directory}) {
        if (s.contains(control))
            return fail(tr("The FTP settings contain invalid characters."));
    }
    for (const QString &f : files) {
        const QFileInfo info(f);
        if (!info.isFile() || !info.isReadable())
            return fail(tr("File not found: %1").arg(f));
        m_totalBytes += info.size();
    }
    emit progress(0);
    emit logMessage(tr("Connecting to %1:%2 ...").arg(target.host).arg(target.port));
    m_timer.start();
    m_control.connectToHost(target.host, target.port);
}

void FtpUploader::cancel()
{
    if (isRunning())
        fail(tr("Canceled."));
}

void FtpUploader::send(const QString &command, const QString &logAs)
{
    emit logMessage(QLatin1String("> ") + (logAs.isEmpty() ? command : logAs));
    m_control.write(command.toUtf8() + "\r\n");
    m_timer.start();
}

void FtpUploader::onControlReadyRead()
{
    m_buffer += m_control.readAll();
    if (m_buffer.size() > MaxReplyBytes)
        return fail(tr("Unexpected reply from the server."));
    qsizetype end;
    while (m_state != State::Idle && (end = m_buffer.indexOf('\n')) >= 0) {
        QByteArray line = m_buffer.left(end);
        // Nur hinten kürzen: Ein Leerzeichen am Anfang kennzeichnet Folgezeilen.
        while (line.endsWith('\r') || line.endsWith(' '))
            line.chop(1);
        m_buffer.remove(0, end + 1);
        if (line.isEmpty())
            continue;
        const QString text = QString::fromUtf8(line);
        emit logMessage(QLatin1String("< ") + text);

        bool isNumber = false;
        const int code = line.left(3).toInt(&isNumber);
        const bool last = isNumber && code >= 100 && (line.size() == 3 || line.at(3) == ' ');
        if (m_multilineCode) {
            // Mehrzeilige Antwort endet mit demselben Code und Leerzeichen.
            if (!last || code != m_multilineCode)
                continue;
            m_multilineCode = 0;
        } else if (isNumber && line.size() > 3 && line.at(3) == '-') {
            m_multilineCode = code;
            continue;
        } else if (!last) {
            return fail(tr("Unexpected reply from the server."));
        }
        m_timer.start();
        handleReply(code, text);
    }
}

void FtpUploader::handleReply(int code, const QString &text)
{
    const int kind = code / 100;
    const auto rejected = [&] { fail(tr("The server refused the request: %1").arg(text)); };

    switch (m_state) {
    case State::Greeting:
        if (kind == 1)
            return;               // 120: Server bald bereit
        if (kind != 2)
            return rejected();
        m_state = State::User;
        return send(QLatin1String("USER ") + m_target.user);
    case State::User:
        if (kind == 2)
            return login();       // kein Passwort nötig
        if (code != 331)
            return rejected();
        m_state = State::Password;
        return send(QLatin1String("PASS ") + m_target.password, QStringLiteral("PASS ********"));
    case State::Password:
        if (kind != 2)
            return rejected();
        return login();
    case State::Type:
        if (kind != 2)
            return rejected();
        if (m_target.directory.isEmpty())
            return nextFile();
        m_state = State::Directory;
        return send(QLatin1String("CWD ") + m_target.directory);
    case State::Directory:
        if (kind != 2)
            return rejected();
        return nextFile();
    case State::Passive: {
        quint16 port = 0;
        if (code == 227) {
            static const QRegularExpression pasv(
                QStringLiteral("(\\d+),(\\d+),(\\d+),(\\d+),(\\d+),(\\d+)"));
            const auto m = pasv.match(text.mid(4));
            if (m.hasMatch() && m.captured(5).toInt() < 256 && m.captured(6).toInt() < 256)
                port = quint16(m.captured(5).toInt() * 256 + m.captured(6).toInt());
        } else if (code == 229) {
            static const QRegularExpression epsv(QStringLiteral("\\(\\|\\|\\|(\\d+)\\|\\)"));
            port = epsv.match(text).captured(1).toUShort();
        }
        if (port == 0)
            return rejected();
        return openDataConnection(port);
    }
    case State::Store:
    case State::Transfer:
        if (kind == 1) {
            m_state = State::Transfer;
            m_storeAccepted = true;
            return pumpData();
        }
        if (kind != 2 || !m_storeAccepted)
            return rejected();
        m_transferConfirmed = true;
        return finishDataIfDone();
    case State::Quit:
        m_control.disconnectFromHost();
        return;
    case State::Idle:
        return;
    }
}

void FtpUploader::login()
{
    // Immer binär, sonst wären Archive nach der Übertragung unbrauchbar.
    m_state = State::Type;
    send(QStringLiteral("TYPE I"));
}

void FtpUploader::nextFile()
{
    if (m_index >= m_files.size()) {
        m_state = State::Quit;
        return send(QStringLiteral("QUIT"));
    }
    m_file.setFileName(m_files.at(m_index));
    if (!m_file.open(QIODevice::ReadOnly))
        return fail(tr("Cannot read %1: %2").arg(m_file.fileName(), m_file.errorString()));
    m_queued = 0;
    m_dataConnected = m_storeAccepted = m_dataClosed = m_transferConfirmed = false;
    m_state = State::Passive;
    const bool ipv6 = m_control.peerAddress().protocol() == QAbstractSocket::IPv6Protocol;
    send(ipv6 ? QStringLiteral("EPSV") : QStringLiteral("PASV"));
}

void FtpUploader::openDataConnection(quint16 port)
{
    // Bewusst die Adresse des Steuerkanals statt der aus der PASV-Antwort:
    // Letztere ist hinter NAT oft falsch und ließe sich missbrauchen.
    m_data.abort();
    m_data.connectToHost(m_control.peerAddress(), port);
    m_state = State::Store;
    send(QLatin1String("STOR ") + QFileInfo(m_file).fileName());
}

void FtpUploader::pumpData()
{
    if (!m_dataConnected || !m_storeAccepted || m_dataClosed)
        return;
    while (m_data.bytesToWrite() < ChunkSize && !m_file.atEnd()) {
        const QByteArray chunk = m_file.read(ChunkSize);
        if (chunk.isEmpty())
            return fail(tr("Cannot read %1: %2").arg(m_file.fileName(), m_file.errorString()));
        m_queued += chunk.size();
        m_data.write(chunk);
    }
    if (m_file.atEnd() && m_data.bytesToWrite() == 0) {
        m_dataClosed = true;
        m_data.disconnectFromHost();   // Dateiende im Stream-Modus
        finishDataIfDone();
    }
}

void FtpUploader::onDataBytesWritten()
{
    m_timer.start();
    if (m_totalBytes > 0)
        emit progress(int((m_finishedBytes + m_queued - m_data.bytesToWrite()) * 100 / m_totalBytes));
    pumpData();
}

void FtpUploader::finishDataIfDone()
{
    if (!m_transferConfirmed)
        return;
    if (!m_dataClosed)
        return fail(tr("The server ended the transfer too early."));
    const QString file = m_file.fileName();
    m_finishedBytes += m_file.size();
    m_file.close();
    ++m_index;
    emit fileUploaded(file);
    nextFile();
}

void FtpUploader::fail(const QString &error)
{
    if (m_state == State::Quit)
        finish(true, {});      // alle Dateien sind bereits bestätigt
    else if (m_state != State::Idle)
        finish(false, error);
}

void FtpUploader::finish(bool success, const QString &error)
{
    if (m_state == State::Idle)
        return;
    m_state = State::Idle;     // zuerst, damit abort() nichts erneut auslöst
    m_timer.stop();
    m_dataClosed = true;
    m_data.abort();
    m_control.abort();
    m_file.close();
    if (success)
        emit progress(100);
    emit finished(success, error);
}
