// mbAminetEditor - eingebauter LhA-Packer (Verfahren -lh5-)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Geschrieben werden Header der Stufe 0 mit "\" als Verzeichnistrenner, so wie
// es auch LhA 1.22 auf dem Amiga tut. Pfadnamen liegen in ISO-8859-1 vor.
#pragma once

#include <QByteArray>
#include <QCoreApplication>
#include <QDateTime>
#include <QIODevice>

#include <functional>

namespace Lha {

// Liefert false, wenn abgebrochen werden soll.
using Progress = std::function<bool(qint64 bytesDone)>;

// Packt mit -lh5-. Das Ergebnis ist leer, wenn progress abgebrochen hat.
QByteArray compress(const QByteArray &data, const Progress &progress = {});

// Gegenstück zu compress(). ok wird false, wenn der Datenstrom defekt ist.
QByteArray decompress(const QByteArray &packed, qsizetype originalSize, bool *ok,
                      const Progress &progress = {});

quint16 crc16(const QByteArray &data);

class Writer
{
    Q_DECLARE_TR_FUNCTIONS(LhaWriter)

public:
    // Ein Stufe-0-Header fasst höchstens 255 Bytes, davon 22 fest.
    static constexpr int MaxPathBytes = 233;

    explicit Writer(QIODevice *device) : m_device(device) {}

    // path verwendet "/" als Trenner.
    bool addFile(const QString &path, const QByteArray &data, const QDateTime &modified,
                 const Progress &progress = {});
    bool addDirectory(const QString &path, const QDateTime &modified);
    bool finish();

    bool canceled() const { return m_canceled; }
    QString error() const { return m_error; }

private:
    bool writeEntry(const char *method, const QString &path, const QByteArray &packed,
                    qint64 originalSize, quint16 crc, const QDateTime &modified);

    QIODevice *m_device;
    QString m_error;
    bool m_canceled = false;
};

struct Entry
{
    QString path;
    QByteArray method;
    qint64 originalSize = 0;
    QByteArray data;       // entpackter Inhalt
};

// Liest ein mit Writer erzeugtes Archiv und prüft Header, Daten und CRC.
bool verify(QIODevice *device, const std::function<bool(const Entry &)> &visitor, QString *error);

}
