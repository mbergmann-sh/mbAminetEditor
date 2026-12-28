// SPDX-License-Identifier: GPL-3.0-or-later
#include "LhaPacker.h"

#include "LhaArchive.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryFile>

#include <algorithm>

namespace {

struct Item
{
    QString path;       // relativ, mit "/"
    QFileInfo info;
};

// Dateien, die nur Windows oder macOS anlegen, gehören nicht ins Archiv.
bool isSystemFile(const QString &name)
{
    return name == QLatin1String(".DS_Store") || name.startsWith(QLatin1String("._"))
        || name.compare(QLatin1String("Thumbs.db"), Qt::CaseInsensitive) == 0
        || name.compare(QLatin1String("desktop.ini"), Qt::CaseInsensitive) == 0;
}

QString nativePath(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

}

LhaPacker::LhaPacker(QObject *parent) : QObject(parent) {}

LhaPacker::~LhaPacker()
{
    m_cancel = true;
    if (m_thread)
        m_thread->wait();
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(3000);
        QFile::remove(m_temporaryArchive);
    }
}

QString LhaPacker::findInfoFile(const QString &sourceDirectory)
{
    const QFileInfo source(QDir(sourceDirectory).absolutePath());
    if (source.fileName().isEmpty())
        return {};
    const QString wanted = source.fileName() + QLatin1String(".info");
    const QFileInfoList files = source.dir().entryInfoList(QDir::Files | QDir::Hidden);
    QString found;
    for (const QFileInfo &f : files) {
        if (f.fileName() == wanted)
            return f.absoluteFilePath();
        if (f.fileName().compare(wanted, Qt::CaseInsensitive) == 0)
            found = f.absoluteFilePath();
    }
    return found;
}

QByteArray LhaPacker::defaultIcon()
{
    QFile file(QStringLiteral(":/amiga/drawer.info"));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool LhaPacker::isRunning() const
{
    return m_thread || m_process;
}

void LhaPacker::start(const Job &job)
{
    if (isRunning())
        return;
    m_cancel = false;
    m_job = job;
    m_job.sourceDirectory = QDir(job.sourceDirectory).absolutePath();

    const QFileInfo source(m_job.sourceDirectory);
    QString problem;
    if (!source.isDir() || source.fileName().isEmpty()) {
        problem = tr("Please choose an existing directory (not a whole drive).");
    } else {
        // Das Archiv darf nicht in dem Verzeichnis entstehen, das gepackt wird.
        const QString inside = QFileInfo(m_job.sourceDirectory).canonicalFilePath() + QLatin1Char('/');
        const QString target = QFileInfo(m_job.archiveFile).absoluteDir().canonicalPath() + QLatin1Char('/');
        if (target.startsWith(inside, Qt::CaseInsensitive))
            problem = tr("The output directory must not be inside the directory to be packed.");
    }
    if (!problem.isEmpty()) {
        QMetaObject::invokeMethod(this, [this, problem] { emit finished(false, problem); },
                                  Qt::QueuedConnection);
        return;
    }
    if (m_job.externalTool.isEmpty())
        runBuiltIn(m_job);
    else
        runExternal(m_job);
}

void LhaPacker::cancel()
{
    m_cancel = true;
    if (m_process)
        m_process->kill();
}

void LhaPacker::runBuiltIn(const Job &job)
{
    struct Result { bool success = false; QString error; };
    auto result = std::make_shared<Result>();

    m_thread = QThread::create([this, job, result] {
        const auto fail = [&](const QString &text) { result->error = text; };
        const QFileInfo source(job.sourceDirectory);
        const QDir parent = source.dir();
        QList<Item> items;
        qint64 totalBytes = 0;

        const auto addFile = [&](const QFileInfo &info) {
            items.append({parent.relativeFilePath(info.absoluteFilePath()), info});
            totalBytes += info.size();
        };
        QDirIterator it(job.sourceDirectory,
                        QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            const QFileInfo info = it.fileInfo();
            const QString relative = parent.relativeFilePath(info.absoluteFilePath());
            if (info.isSymLink()) {
                emit logMessage(tr("Skipped link: %1").arg(relative));
            } else if (isSystemFile(info.fileName())) {
                emit logMessage(tr("Skipped system file: %1").arg(relative));
            } else if (info.isDir()) {
                if (QDir(info.absoluteFilePath()).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System
                                                          | QDir::NoDotAndDotDot))
                    items.append({relative, info});
            } else if (info.isFile()) {
                addFile(info);
            }
        }
        if (items.isEmpty())
            return fail(tr("The directory is empty."));
        std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.path < b.path; });
        const QString infoFile = findInfoFile(job.sourceDirectory);
        if (!infoFile.isEmpty())
            addFile(QFileInfo(infoFile));

        // Erst in eine temporäre Datei packen: Ein altes Archiv bleibt erhalten,
        // bis das neue vollständig und geprüft ist.
        QTemporaryFile file(job.archiveFile + QLatin1String(".XXXXXX"));
        if (!file.open())
            return fail(tr("Cannot write %1: %2").arg(nativePath(job.archiveFile), file.errorString()));
        Lha::Writer writer(&file);
        qint64 done = 0;
        int lastPercent = -1;
        for (const Item &item : std::as_const(items)) {
            if (item.info.isDir()) {
                if (!writer.addDirectory(item.path, item.info.lastModified()))
                    return fail(writer.error());
                continue;
            }
            if (item.info.fileName().size() > 30)
                emit logMessage(tr("Note: \"%1\" is longer than 30 characters. Older Amiga file systems will shorten it.")
                                    .arg(item.info.fileName()));
            if (item.info.size() > 0x7FFFFFFF)
                return fail(tr("The file \"%1\" is too large for an LhA archive.").arg(item.path));
            QFile input(item.info.absoluteFilePath());
            if (!input.open(QIODevice::ReadOnly))
                return fail(tr("Cannot read %1: %2").arg(nativePath(input.fileName()), input.errorString()));
            const QByteArray data = input.readAll();
            if (input.error() != QFileDevice::NoError)
                return fail(tr("Cannot read %1: %2").arg(nativePath(input.fileName()), input.errorString()));
            const auto report = [&](qint64 bytes) {
                const int percent = int((done + bytes) * 95 / std::max<qint64>(totalBytes, 1));
                if (percent != lastPercent) {
                    lastPercent = percent;
                    emit progress(std::min(percent, 95));
                }
                return !m_cancel.load();
            };
            if (m_cancel || !writer.addFile(item.path, data, item.info.lastModified(), report))
                return fail(m_cancel ? tr("Canceled.") : writer.error());
            done += data.size();
            emit logMessage(tr("Added: %1").arg(item.path));
        }
        qsizetype expected = items.size();
        if (infoFile.isEmpty()) {
            const QString name = source.fileName() + QLatin1String(".info");
            if (!writer.addFile(name, defaultIcon(), QDateTime::currentDateTime()))
                return fail(writer.error());
            ++expected;
            emit logMessage(tr("Added: %1 (built-in drawer icon)").arg(name));
        }
        if (!writer.finish())
            return fail(writer.error());

        // Gegenprobe: alles wieder entpacken und die Prüfsummen vergleichen.
        if (!file.flush() || !file.seek(0))
            return fail(file.errorString());
        QString error;
        qsizetype count = 0;
        if (!Lha::verify(&file, [&](const Lha::Entry &) { ++count; return !m_cancel.load(); }, &error))
            return fail(m_cancel ? tr("Canceled.") : error);
        if (count != expected)
            return fail(tr("The archive check failed."));
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
        file.close();
        if (QFileInfo::exists(job.archiveFile) && !QFile::remove(job.archiveFile))
            return fail(tr("Cannot replace %1.").arg(nativePath(job.archiveFile)));
        if (!file.rename(job.archiveFile))
            return fail(tr("Cannot write %1: %2").arg(nativePath(job.archiveFile), file.errorString()));
        file.setAutoRemove(false);
        result->success = true;
        emit progress(100);
    });
    connect(m_thread, &QThread::finished, this, [this, result] {
        m_thread->deleteLater();
        m_thread = nullptr;
        emit finished(result->success, result->error);
    });
    m_thread->start();
}

void LhaPacker::runExternal(const Job &job)
{
    // Relative Pfade im Archiv entstehen durch das Arbeitsverzeichnis.
    const QFileInfo source(job.sourceDirectory);
    const QFileInfo target(job.archiveFile);
    m_temporaryArchive = target.absoluteDir().filePath(QLatin1String("~") + target.completeBaseName()
                                                       + QLatin1String("-tmp.lha"));
    QFile::remove(m_temporaryArchive);

    QStringList names{source.fileName()};
    const QString infoFile = findInfoFile(job.sourceDirectory);
    if (!infoFile.isEmpty())
        names << QFileInfo(infoFile).fileName();
    if (source.fileName().startsWith(QLatin1Char('-'))) {
        QMetaObject::invokeMethod(this, [this] {
            emit finished(false, tr("The external packer cannot process names that start with \"-\"."));
        }, Qt::QueuedConnection);
        return;
    }

    m_process = new QProcess(this);
    m_process->setWorkingDirectory(source.absolutePath());
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyRead, this, [this] {
        const QString text = QString::fromLocal8Bit(m_process->readAll()).trimmed();
        if (!text.isEmpty())
            emit logMessage(text);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            finishExternal(false, tr("Cannot start the external packer: %1").arg(m_process->errorString()));
    });
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (m_cancel)
            finishExternal(false, tr("Canceled."));
        else if (status != QProcess::NormalExit || code != 0)
            finishExternal(false, tr("The external packer failed with code %1.").arg(code));
        else if (!QFileInfo::exists(m_temporaryArchive))
            finishExternal(false, tr("The external packer did not create an archive."));
        else if (findInfoFile(m_job.sourceDirectory).isEmpty())
            addDefaultIconExternal();
        else
            testExternal();
    });
    emit progress(-1);
    const QStringList arguments = QStringList{QStringLiteral("a"), nativePath(m_temporaryArchive)} + names;
    emit logMessage(nativePath(job.externalTool) + QLatin1Char(' ') + arguments.join(QLatin1Char(' ')));
    m_process->start(job.externalTool, arguments);
}

void LhaPacker::addDefaultIconExternal()
{
    // Das Icon entsteht in einem temporären Verzeichnis und wird von dort in
    // einem zweiten Aufruf an das Archiv angehängt.
    const QString name = QFileInfo(m_job.sourceDirectory).fileName() + QLatin1String(".info");
    m_iconDirectory = std::make_unique<QTemporaryDir>();
    QFile icon(m_iconDirectory->filePath(name));
    const QByteArray data = defaultIcon();
    if (!m_iconDirectory->isValid() || !icon.open(QIODevice::WriteOnly) || icon.write(data) != data.size())
        return finishExternal(false, tr("Cannot write %1: %2").arg(nativePath(icon.fileName()), icon.errorString()));
    icon.close();

    m_process->disconnect(this);
    m_process->deleteLater();
    m_process = new QProcess(this);
    m_process->setWorkingDirectory(m_iconDirectory->path());
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            finishExternal(false, tr("Cannot start the external packer: %1").arg(m_process->errorString()));
    });
    connect(m_process, &QProcess::finished, this, [this, name](int code, QProcess::ExitStatus status) {
        if (m_cancel)
            return finishExternal(false, tr("Canceled."));
        if (status != QProcess::NormalExit || code != 0)
            return finishExternal(false, tr("The external packer failed with code %1.").arg(code));
        emit logMessage(tr("Added: %1 (built-in drawer icon)").arg(name));
        testExternal();
    });
    m_process->start(m_job.externalTool, {QStringLiteral("a"), nativePath(m_temporaryArchive), name});
}

void LhaPacker::testExternal()
{
    m_process->disconnect(this);
    m_process->deleteLater();
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            finishExternal(false, m_process->errorString());
    });
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (m_cancel)
            return finishExternal(false, tr("Canceled."));
        if (status != QProcess::NormalExit || code != 0)
            return finishExternal(false, tr("The archive check failed."));
        // Altes Archiv erst jetzt ersetzen.
        if (QFileInfo::exists(m_job.archiveFile) && !QFile::remove(m_job.archiveFile))
            return finishExternal(false, tr("Cannot replace %1.").arg(nativePath(m_job.archiveFile)));
        if (!QFile::rename(m_temporaryArchive, m_job.archiveFile))
            return finishExternal(false, tr("Cannot replace %1.").arg(nativePath(m_job.archiveFile)));
        finishExternal(true, {});
    });
    m_process->start(m_job.externalTool, {QStringLiteral("t"), nativePath(m_temporaryArchive)});
}

void LhaPacker::finishExternal(bool success, const QString &error)
{
    if (!success)
        QFile::remove(m_temporaryArchive);
    m_iconDirectory.reset();
    m_process->disconnect(this);
    m_process->deleteLater();
    m_process = nullptr;
    if (success)
        emit progress(100);
    emit finished(success, error);
}
