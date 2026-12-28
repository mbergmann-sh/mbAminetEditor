// mbAminetEditor - Tests ohne Oberfläche und ohne Internet
// SPDX-License-Identifier: GPL-3.0-or-later
#include "AminetCategories.h"
#include "AppSettings.h"
#include "FtpUploader.h"
#include "LhaArchive.h"
#include "LhaPacker.h"
#include "PackageValidator.h"
#include "ReadmeWriter.h"

#include <QBuffer>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>

using V = PackageValidator;

// Kleiner FTP-Server auf localhost, der jeden Befehl mitschreibt.
class FakeFtpServer : public QObject
{
    Q_OBJECT
public:
    QStringList commands;
    QHash<QString, QByteArray> stored;
    QByteArray storeReply = "226 Transfer complete";
    bool splitGreeting = false;

    FakeFtpServer()
    {
        m_control.listen(QHostAddress::LocalHost);
        m_data.listen(QHostAddress::LocalHost);
        connect(&m_control, &QTcpServer::newConnection, this, [this] {
            m_client = m_control.nextPendingConnection();
            connect(m_client, &QTcpSocket::readyRead, this, &FakeFtpServer::read);
            m_client->write("220-Welcome\r\n 220 not the end\r\n");
            m_client->write("220 Ready\r\n");
        });
        connect(&m_data, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *d = m_data.nextPendingConnection();
            // m_name erst beim Lesen auswerten: Die Datenverbindung steht vor STOR.
            const auto take = [this, d] { stored[m_name] += d->readAll(); };
            connect(d, &QTcpSocket::readyRead, this, take);
            connect(d, &QTcpSocket::disconnected, this, [this, d, take] {
                take();
                m_client->write(storeReply + "\r\n");
                d->deleteLater();
            });
        });
    }
    quint16 port() const { return m_control.serverPort(); }

private:
    void read()
    {
        while (m_client->canReadLine()) {
            const QString line = QString::fromUtf8(m_client->readLine()).trimmed();
            commands << line;
            const QString c = line.section(QLatin1Char(' '), 0, 0);
            if (c == QLatin1String("USER")) {
                m_client->write("331 Password please\r\n");
            } else if (c == QLatin1String("PASS")) {
                m_client->write("230-Hello\r\n230 Logged in\r\n");
            } else if (c == QLatin1String("PASV")) {
                const int p = m_data.serverPort();
                // Absichtlich falsche Adresse: Der Client muss sie ignorieren.
                m_client->write("227 Entering Passive Mode (10,255,255,1,"
                                + QByteArray::number(p / 256) + ',' + QByteArray::number(p % 256) + ")\r\n");
            } else if (c == QLatin1String("STOR")) {
                m_name = line.mid(5);
                m_client->write("150 Go\r\n");
            } else if (c == QLatin1String("QUIT")) {
                m_client->write("221 Bye\r\n");
            } else {
                m_client->write("200 OK\r\n");
            }
        }
    }
    QTcpServer m_control, m_data;
    QTcpSocket *m_client = nullptr;
    QString m_name;
};

class TestCore : public QObject
{
    Q_OBJECT

    static void writeFile(const QString &path, const QByteArray &data)
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write(data), qint64(data.size()));
    }
    static ReadmeData validData()
    {
        ReadmeData d;
        d.shortText = QStringLiteral("Creates Aminet packages");
        d.author = QStringLiteral("Jane Doe");
        d.uploader = QStringLiteral("jane@example.org (Jane Doe)");
        d.type = QStringLiteral("util/misc");
        d.version = QStringLiteral("1.0");
        d.architecture = QStringLiteral("m68k-amigaos >= 3.2.0; ppc-morphos");
        d.description = QStringLiteral("Hello");
        return d;
    }
    static bool hasIssue(const V::Issues &issues, V::Field f, V::Severity s)
    {
        for (const auto &i : issues)
            if (i.field == f && i.severity == s)
                return true;
        return false;
    }

private slots:
    void baseName_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("error");
        const struct { const char *n; bool e; } rows[] = {
            {"mytool", false}, {"MyTool", false}, {"mp3tool", false}, {"ipv6stack", false},
            {"tool_68020", false}, {"aaaaaaaaaaaaaaaaaaaaaaa", false},
            {"aaaaaaaaaaaaaaaaaaaaaaaa", true}, {"", true}, {"my tool", true},
            {"t\303\266ol", true}, {"tool_1.2", true}, {"tool1_2", true}, {"tool-v12", true},
            {"ToolV2", true}, {"v2tool", true}, {"-tool", true}, {".tool", true}, {"tool.lha", true},
        };
        for (const auto &r : rows)
            QTest::newRow(r.n) << QString::fromUtf8(r.n) << r.e;
    }
    void baseName()
    {
        QFETCH(QString, name);
        QFETCH(bool, error);
        QCOMPARE(V::hasErrors(V::checkBaseName(name)), error);
    }
    void suggestedName()
    {
        QCOMPARE(V::suggestBaseName(QStringLiteral("My Tool v1.2")), QStringLiteral("my_tool"));
        QCOMPARE(V::suggestBaseName(QStringLiteral("Größe_2.0b")), QStringLiteral("groesse"));
        QCOMPARE(V::suggestBaseName(QStringLiteral("Mp3Player")), QStringLiteral("mp3player"));
        QVERIFY(V::suggestBaseName(QString(60, QLatin1Char('x'))).size() == V::MaxBaseName);
    }
    void categories()
    {
        QVERIFY(AminetCategories::contains(QStringLiteral("util/misc")));
        QVERIFY(!AminetCategories::contains(QStringLiteral("util/nope")));
        QSet<QString> unique;
        for (const auto &c : AminetCategories::All)
            unique.insert(QLatin1String(c.path));
        QCOMPARE(unique.size(), qsizetype(std::size(AminetCategories::All)));
    }
    void fields()
    {
        QCOMPARE(V::checkData(validData()).size(), 0);
        const auto expect = [](auto change, V::Field f, V::Severity s) {
            ReadmeData d = validData();
            change(d);
            return hasIssue(V::checkData(d), f, s);
        };
        using F = V::Field;
        using S = V::Severity;
        QVERIFY(expect([](auto &d) { d.shortText = QString(41, QLatin1Char('x')); }, F::Short, S::Error));
        QVERIFY(!expect([](auto &d) { d.shortText = QString(40, QLatin1Char('x')); }, F::Short, S::Error));
        QVERIFY(expect([](auto &d) { d.shortText = QStringLiteral("Tool v1.0"); }, F::Short, S::Error));
        QVERIFY(expect([](auto &d) { d.shortText = QStringLiteral("Tool 1.0"); }, F::Short, S::Error));
        QVERIFY(expect([](auto &d) { d.shortText = QStringLiteral("Tool for OS 3.2"); }, F::Short, S::Warning));
        QVERIFY(!expect([](auto &d) { d.shortText = QStringLiteral("Tool for OS 3.2"); }, F::Short, S::Error));
        QVERIFY(expect([](auto &d) { d.uploader = QStringLiteral("Jane"); }, F::Uploader, S::Error));
        QVERIFY(expect([](auto &d) { d.uploader = QStringLiteral("jane@example.org"); }, F::Uploader, S::Warning));
        QVERIFY(expect([](auto &d) { d.type = QStringLiteral("foo/bar"); }, F::Type, S::Error));
        QVERIFY(expect([](auto &d) { d.architecture.clear(); }, F::Architecture, S::Error));
        QVERIFY(expect([](auto &d) { d.architecture = QStringLiteral("generic, ppc-morphos"); }, F::Architecture, S::Error));
        QVERIFY(expect([](auto &d) { d.architecture = QStringLiteral("m68k-amigaos >= 3.2"); }, F::Architecture, S::Warning));
        QVERIFY(expect([](auto &d) { d.distribution = QStringLiteral("CD"); }, F::Distribution, S::Error));
        QVERIFY(expect([](auto &d) { d.replaces = QStringLiteral("OldTool.lha"); }, F::Replaces, S::Error));
        QVERIFY(!expect([](auto &d) { d.replaces = QStringLiteral("comm/bbs/Old*.lha; util/misc/x.lha"); }, F::Replaces, S::Error));
        QVERIFY(expect([](auto &d) { d.author = QString(70, QLatin1Char('x')); }, F::Author, S::Error));
    }
    void readmeFormat()
    {
        ReadmeData d = validData();
        d.kurz = QStringLiteral("Größere Pakete");
        d.description = QStringLiteral("ABOUT\r\n=====\r\n")
            + QStringLiteral("word ").repeated(40) + QStringLiteral("\n\n  - ")
            + QStringLiteral("item ").repeated(30) + QLatin1Char('\n') + QString(100, QLatin1Char('x'));
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("t.readme"));
        QString error;
        QVERIFY2(ReadmeWriter::write(file, d, &error), qPrintable(error));
        QFile f(file);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray bytes = f.readAll();
        QVERIFY(bytes.startsWith("Short:        Creates Aminet packages\n"));
        QVERIFY(!bytes.contains('\r'));
        QVERIFY(!bytes.contains("Replaces:"));
        QVERIFY(!bytes.contains("Requires:"));
        QVERIFY(!bytes.contains("Distribution:"));
        QVERIFY(bytes.contains("Kurz:         Gr\xF6\xDF" "ere Pakete\n\nABOUT\n=====\n"));
        QVERIFY(bytes.contains("\n    item"));
        QVERIFY(bytes.endsWith("x\n"));
        const auto lines = bytes.split('\n');
        for (const QByteArray &l : lines)
            QVERIFY2(l.size() <= 78, l.constData());
    }
    void wrapKeepsShortLines()
    {
        const QString exact(78, QLatin1Char('a'));
        QCOMPARE(ReadmeWriter::wrap(exact), exact);
        const QString art = QStringLiteral("  /\\_/\\   box\n   |  |");
        QCOMPARE(ReadmeWriter::wrap(art), art);
        QCOMPARE(ReadmeWriter::wrap(exact + QStringLiteral(" b")), exact + QStringLiteral("\nb"));
    }
    void latin1()
    {
        QCOMPARE(ReadmeWriter::firstNonLatin1(QStringLiteral("äöüß©")), -1);
        QCOMPARE(ReadmeWriter::firstNonLatin1(QStringLiteral("ab€")), 2);
        QCOMPARE(ReadmeWriter::toLatin1Compatible(QStringLiteral("„a“ – 5 € … ł č 😀 u\u0308")),
                 QStringLiteral("\"a\" - 5 EUR ... ? c ? ü"));
    }
    void lhaRoundTrip_data()
    {
        QTest::addColumn<QByteArray>("data");
        QByteArray random(200000, Qt::Uninitialized);
        QRandomGenerator g(42);
        for (char &c : random)
            c = char(g.bounded(256));
        QByteArray text;
        while (text.size() < 300000)
            text += "line " + QByteArray::number(g.bounded(5000)) + " of the Amiga text\n";
        // Fibonacci-Häufigkeiten erzwingen einen Baum tiefer als 16 Bit.
        QByteArray skewed;
        int a = 1, b = 1;
        for (int i = 0; i < 20; ++i) {
            for (int j = 0; j < a; ++j)
                skewed.append(char(i * 7));
            const int next = a + b;
            a = b;
            b = next;
        }
        std::shuffle(skewed.begin(), skewed.end(), g);
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("one") << QByteArray("x");
        QTest::newRow("two") << QByteArray("xy");
        QTest::newRow("zeros") << QByteArray(1000000, '\0');
        QTest::newRow("random") << random;
        QTest::newRow("text") << text;
        QTest::newRow("skewed") << skewed;
        QTest::newRow("window edge") << random.left(8192) + random.left(8192) + random.left(8191) + random.left(9000);
    }
    void lhaRoundTrip()
    {
        QFETCH(QByteArray, data);
        if (!data.isEmpty()) {
            bool ok = false;
            QVERIFY(Lha::decompress(Lha::compress(data), data.size(), &ok) == data);
            QVERIFY(ok);
        }
        QBuffer buffer;
        buffer.open(QIODevice::ReadWrite);
        Lha::Writer w(&buffer);
        QVERIFY(w.addFile(QStringLiteral("dir/größe"), data, QDateTime::currentDateTime()));
        QVERIFY(w.finish());
        buffer.seek(0);
        int count = 0;
        QVERIFY(Lha::verify(&buffer, [&](const Lha::Entry &e) {
            ++count;
            return e.path == QStringLiteral("dir/größe") && e.data == data;
        }, nullptr));
        QCOMPARE(count, 1);
        if (data.size() > 100) {   // ein gekipptes Bit muss auffallen
            QByteArray broken = buffer.data();
            broken[broken.size() / 2] = char(broken.at(broken.size() / 2) ^ 0x10);
            QBuffer b(&broken);
            b.open(QIODevice::ReadOnly);
            QString error;
            QVERIFY(!Lha::verify(&b, {}, &error));
            QVERIFY(!error.isEmpty());
        }
    }
    void crc() { QCOMPARE(Lha::crc16("123456789"), quint16(0xBB3D)); }

    void packDirectory()
    {
        QTemporaryDir dir;
        QDir d(dir.path());
        QVERIFY(d.mkpath(QStringLiteral("MyTool/docs")) && d.mkpath(QStringLiteral("MyTool/empty"))
                && d.mkpath(QStringLiteral("out")));
        writeFile(d.filePath(QStringLiteral("MyTool/tool")), QByteArray(5000, 'a'));
        writeFile(d.filePath(QStringLiteral("MyTool/docs/x.guide")), "guide");
        writeFile(d.filePath(QStringLiteral("MyTool/.DS_Store")), "junk");
        writeFile(d.filePath(QStringLiteral("MyTool.info")), "icon");
        writeFile(d.filePath(QStringLiteral("Other.info")), "no");
        const QString archive = d.filePath(QStringLiteral("out/mytool.lha"));
        LhaPacker packer;
        QSignalSpy spy(&packer, &LhaPacker::finished);
        packer.start({d.filePath(QStringLiteral("MyTool")), archive, {}});
        QVERIFY(spy.wait(10000));
        QVERIFY2(spy.at(0).at(0).toBool(), qPrintable(spy.at(0).at(1).toString()));
        QFile f(archive);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QStringList names;
        QVERIFY(Lha::verify(&f, [&](const Lha::Entry &e) { names << e.path; return true; }, nullptr));
        QCOMPARE(names, QStringList({QStringLiteral("MyTool/docs/x.guide"), QStringLiteral("MyTool/empty/"),
                                     QStringLiteral("MyTool/tool"), QStringLiteral("MyTool.info")}));

        // Ohne eigenes Icon kommt das mitgelieferte ins Archiv, nicht auf die Platte.
        f.close();
        QVERIFY(QFile::remove(d.filePath(QStringLiteral("MyTool.info"))));
        const QByteArray icon = LhaPacker::defaultIcon();
        QVERIFY(icon.startsWith("\xE3\x10"));
        QCOMPARE(icon.at(48), '\x02');   // WBDRAWER
        packer.start({d.filePath(QStringLiteral("MyTool")), archive, {}});
        QVERIFY(spy.wait(10000));
        QVERIFY(spy.at(1).at(0).toBool());
        spy.removeLast();
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray packed;
        QVERIFY(Lha::verify(&f, [&](const Lha::Entry &e) {
            if (e.path == QStringLiteral("MyTool.info"))
                packed = e.data;
            return true;
        }, nullptr));
        QVERIFY(packed == icon);
        QVERIFY(!QFile::exists(d.filePath(QStringLiteral("MyTool.info"))));
        f.close();

        // Ausgabe im Quellverzeichnis ist verboten.
        packer.start({d.filePath(QStringLiteral("MyTool")), d.filePath(QStringLiteral("MyTool/a.lha")), {}});
        QVERIFY(spy.wait(5000));
        QVERIFY(!spy.at(1).at(0).toBool());
        QVERIFY(!QFile::exists(d.filePath(QStringLiteral("MyTool/a.lha"))));

        // Fehlendes externes Programm liefert genau eine Meldung.
        packer.start({d.filePath(QStringLiteral("MyTool")), archive, QStringLiteral("/no/such/lha")});
        QVERIFY(spy.wait(5000));
        QCOMPARE(spy.size(), 3);
        QVERIFY(!spy.at(2).at(0).toBool());
        QVERIFY(QFile::exists(archive));
        QVERIFY(!packer.isRunning());
    }
    void password()
    {
        AppSettings s;
        s.uploader = QStringLiteral("jane@example.org (Jane)");
        QCOMPARE(s.effectiveFtpPassword(), QStringLiteral("jane@example.org"));
        s.ftpPassword = QStringLiteral("x");
        QCOMPARE(s.effectiveFtpPassword(), QStringLiteral("x"));
    }
    void ftpUpload()
    {
        QTemporaryDir dir;
        QByteArray archive(3000000, 'z');
        for (int i = 0; i < archive.size(); i += 3)
            archive[i] = char(i / 3);
        const QString a = dir.filePath(QStringLiteral("t.lha")), b = dir.filePath(QStringLiteral("t.readme"));
        writeFile(a, archive);
        writeFile(b, "Short: x\n");
        FakeFtpServer server;
        FtpUploader up;
        QSignalSpy done(&up, &FtpUploader::finished), files(&up, &FtpUploader::fileUploaded);
        QStringList log;
        connect(&up, &FtpUploader::logMessage, this, [&log](const QString &s) { log << s; });
        up.start({QStringLiteral("127.0.0.1"), server.port(), QStringLiteral("anonymous"),
                  QStringLiteral("jane@example.org"), QStringLiteral("/new")}, {a, b});
        QVERIFY(done.wait(20000));
        QVERIFY2(done.at(0).at(0).toBool(), qPrintable(done.at(0).at(1).toString()));
        QCOMPARE(files.size(), 2);
        QCOMPARE(server.commands, QStringList({QStringLiteral("USER anonymous"), QStringLiteral("PASS jane@example.org"),
            QStringLiteral("TYPE I"), QStringLiteral("CWD /new"), QStringLiteral("PASV"), QStringLiteral("STOR t.lha"),
            QStringLiteral("PASV"), QStringLiteral("STOR t.readme"), QStringLiteral("QUIT")}));
        QVERIFY(server.stored.value(QStringLiteral("t.lha")) == archive);
        QCOMPARE(server.stored.value(QStringLiteral("t.readme")), QByteArray("Short: x\n"));
        QVERIFY(!log.join(QLatin1Char('\n')).contains(QStringLiteral("jane@example.org")));
    }
    void ftpErrors()
    {
        QTemporaryDir dir;
        const QString a = dir.filePath(QStringLiteral("t.lha"));
        writeFile(a, "data");
        FakeFtpServer server;
        server.storeReply = "553 File exists";
        FtpUploader up;
        QSignalSpy done(&up, &FtpUploader::finished), files(&up, &FtpUploader::fileUploaded);
        const FtpUploader::Target t{QStringLiteral("127.0.0.1"), server.port(), QStringLiteral("u"),
                                    QStringLiteral("p"), QStringLiteral("/new")};
        up.start(t, {a});
        QVERIFY(done.wait(5000));
        QVERIFY(!done.at(0).at(0).toBool());
        QVERIFY(done.at(0).at(1).toString().contains(QStringLiteral("553 File exists")));
        QCOMPARE(files.size(), 0);

        FtpUploader::Target evil = t;
        evil.directory = QStringLiteral("/new\r\nDELE x");
        up.start(evil, {a});
        QCOMPARE(done.size(), 2);
        QVERIFY(!done.at(1).at(0).toBool());

        QTcpServer silent;          // antwortet nie
        silent.listen(QHostAddress::LocalHost);
        FtpUploader::Target mute = t;
        mute.port = silent.serverPort();
        up.setTimeout(300);
        up.start(mute, {a});
        QVERIFY(done.wait(5000));
        QCOMPARE(done.size(), 3);
        QVERIFY(!up.isRunning());
    }
};

QTEST_GUILESS_MAIN(TestCore)
#include "tst_core.moc"
