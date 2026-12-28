// SPDX-License-Identifier: GPL-3.0-or-later
#include "MainWindow.h"

#include "AminetCategories.h"
#include "PreferencesDialog.h"
#include "ReadmeEditor.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QCompleter>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLibraryInfo>
#include <QLineEdit>
#include <QLocale>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QVBoxLayout>

namespace {

// Kleines Statuszeichen, das nicht allein auf Farbe setzt.
QString statusHtml(PackageValidator::Severity severity, const QString &text)
{
    const bool error = severity == PackageValidator::Severity::Error;
    return QStringLiteral("<span style=\"color:%1\">%2</span> %3")
        .arg(error ? QStringLiteral("#d03020") : QStringLiteral("#b07000"),
             error ? QStringLiteral("\u2716") : QStringLiteral("\u26A0"), text.toHtmlEscaped());
}

}

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    m_settings = AppSettings::load();
    buildUi();
    buildMenus();
    applyLanguage();
    retranslateUi();

    connect(&m_packer, &LhaPacker::logMessage, this, &MainWindow::log);
    connect(&m_packer, &LhaPacker::progress, this, &MainWindow::setProgress);
    connect(&m_packer, &LhaPacker::finished, this, &MainWindow::packingFinished);
    connect(&m_uploader, &FtpUploader::logMessage, this, &MainWindow::log);
    connect(&m_uploader, &FtpUploader::progress, this, &MainWindow::setProgress);
    connect(&m_uploader, &FtpUploader::fileUploaded, this, [this](const QString &file) {
        m_remainingFiles.removeAll(file);
        log(tr("Uploaded: %1").arg(QFileInfo(file).fileName()));
    });
    connect(&m_uploader, &FtpUploader::finished, this, &MainWindow::uploadFinished);

    newProject();
    const QByteArray geometry = QSettings().value(QStringLiteral("window/geometry")).toByteArray();
    if (geometry.isEmpty() || !restoreGeometry(geometry))
        resize(900, 780);
}

// ---------------------------------------------------------------- Aufbau

void MainWindow::buildUi()
{
    auto *central = new QWidget(this);
    auto *root = new QVBoxLayout(central);

    const auto label = [](QWidget *parent, QWidget *buddy) {
        auto *l = new QLabel(parent);
        l->setBuddy(buddy);
        l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        return l;
    };

    // Dateien
    m_filesGroup = new QGroupBox(central);
    auto *files = new QGridLayout(m_filesGroup);
    m_source = new QLineEdit(m_filesGroup);
    m_sourceButton = new QPushButton(m_filesGroup);
    m_infoLabel = new QLabel(m_filesGroup);
    m_name = new QLineEdit(m_filesGroup);
    m_name->setValidator(new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("[A-Za-z0-9._-]{0,%1}").arg(PackageValidator::MaxBaseName)), m_name));
    m_nameStatus = new QLabel(m_filesGroup);
    m_nameStatus->setTextFormat(Qt::RichText);
    m_nameStatus->setWordWrap(true);
    m_output = new QLineEdit(m_filesGroup);
    m_outputButton = new QPushButton(m_filesGroup);
    m_sourceLabel = label(m_filesGroup, m_source);
    m_nameLabel = label(m_filesGroup, m_name);
    m_outputLabel = label(m_filesGroup, m_output);
    files->addWidget(m_sourceLabel, 0, 0);
    files->addWidget(m_source, 0, 1, 1, 2);
    files->addWidget(m_sourceButton, 0, 3);
    files->addWidget(m_infoLabel, 1, 1, 1, 3);
    files->addWidget(m_nameLabel, 2, 0);
    files->addWidget(m_name, 2, 1);
    files->addWidget(m_nameStatus, 2, 2, 1, 2);
    files->addWidget(m_outputLabel, 3, 0);
    files->addWidget(m_output, 3, 1, 1, 2);
    files->addWidget(m_outputButton, 3, 3);
    files->setColumnStretch(1, 2);
    files->setColumnStretch(2, 3);

    // Header: links Beschreibung und Personen, rechts Einordnung
    m_headerGroup = new QGroupBox(central);
    auto *header = new QGridLayout(m_headerGroup);
    const auto withCounter = [this](QLineEdit *edit, QLabel *counter) {
        auto *row = new QHBoxLayout;
        row->addWidget(edit);
        row->addWidget(counter);
        counter->setMinimumWidth(fontMetrics().horizontalAdvance(QStringLiteral("40/40")));
        counter->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        return row;
    };
    m_short = new QLineEdit(m_headerGroup);
    m_short->setMaxLength(PackageValidator::MaxShort);
    m_shortCount = new QLabel(m_headerGroup);
    m_kurz = new QLineEdit(m_headerGroup);
    m_kurz->setMaxLength(PackageValidator::MaxShort);
    m_kurzCount = new QLabel(m_headerGroup);
    m_author = new QLineEdit(m_headerGroup);
    m_uploaderEdit = new QLineEdit(m_headerGroup);
    m_type = new QComboBox(m_headerGroup);
    m_type->setEditable(true);
    m_type->setInsertPolicy(QComboBox::NoInsert);
    for (const auto &c : AminetCategories::All) {
        m_type->addItem(QLatin1String(c.path));
        m_type->setItemData(m_type->count() - 1, QLatin1String(c.description), Qt::ToolTipRole);
    }
    // Tippen filtert die Liste, auch nach dem Teil hinter dem Schrägstrich.
    m_type->completer()->setCompletionMode(QCompleter::PopupCompletion);
    m_type->completer()->setFilterMode(Qt::MatchContains);
    m_typeInfo = new QLabel(m_headerGroup);
    m_version = new QLineEdit(m_headerGroup);
    m_arch = new QComboBox(m_headerGroup);
    m_arch->setEditable(true);
    m_arch->setInsertPolicy(QComboBox::NoInsert);
    QStringList architectures = AminetCategories::architectures();
    architectures.insert(1, QStringLiteral("m68k-amigaos >= 3.2.0"));
    m_arch->addItems(architectures);
    m_dist = new QComboBox(m_headerGroup);
    m_dist->addItem(QString(), QString());
    m_dist->addItem(QStringLiteral("Aminet"), QStringLiteral("Aminet"));
    m_dist->addItem(QStringLiteral("NoCD"), QStringLiteral("NoCD"));
    m_replaces = new QLineEdit(m_headerGroup);
    m_replaces->setPlaceholderText(QStringLiteral("comm/bbs/OldTool.lha"));
    m_requires = new QLineEdit(m_headerGroup);

    m_shortLabel = label(m_headerGroup, m_short);
    m_kurzLabel = label(m_headerGroup, m_kurz);
    m_authorLabel = label(m_headerGroup, m_author);
    m_uploaderLabel = label(m_headerGroup, m_uploaderEdit);
    m_typeLabel = label(m_headerGroup, m_type);
    m_versionLabel = label(m_headerGroup, m_version);
    m_archLabel = label(m_headerGroup, m_arch);
    m_distLabel = label(m_headerGroup, m_dist);
    m_replacesLabel = label(m_headerGroup, m_replaces);
    m_requiresLabel = label(m_headerGroup, m_requires);

    header->addWidget(m_shortLabel, 0, 0);
    header->addLayout(withCounter(m_short, m_shortCount), 0, 1);
    header->addWidget(m_kurzLabel, 1, 0);
    header->addLayout(withCounter(m_kurz, m_kurzCount), 1, 1);
    header->addWidget(m_authorLabel, 2, 0);
    header->addWidget(m_author, 2, 1);
    header->addWidget(m_uploaderLabel, 3, 0);
    header->addWidget(m_uploaderEdit, 3, 1);
    header->addWidget(m_replacesLabel, 4, 0);
    header->addWidget(m_replaces, 4, 1);

    header->addWidget(m_typeLabel, 0, 2);
    header->addWidget(m_type, 0, 3);
    header->addWidget(m_typeInfo, 1, 3);
    header->addWidget(m_versionLabel, 2, 2);
    header->addWidget(m_version, 2, 3);
    header->addWidget(m_archLabel, 3, 2);
    header->addWidget(m_arch, 3, 3);
    header->addWidget(m_requiresLabel, 4, 2);
    header->addWidget(m_requires, 4, 3);
    header->addWidget(m_distLabel, 5, 2);
    header->addWidget(m_dist, 5, 3);
    header->setColumnStretch(1, 3);
    header->setColumnStretch(3, 2);

    // Beschreibung
    m_textGroup = new QGroupBox(central);
    auto *text = new QVBoxLayout(m_textGroup);
    m_text = new ReadmeEditor(m_textGroup);
    m_text->setMinimumHeight(120);
    m_templateButton = new QPushButton(m_textGroup);
    auto *textRow = new QHBoxLayout;
    textRow->addWidget(m_templateButton);
    textRow->addStretch();
    text->addWidget(m_text);
    text->addLayout(textRow);

    // Aktionen
    m_actionGroup = new QGroupBox(central);
    auto *actions = new QVBoxLayout(m_actionGroup);
    m_issueLabel = new QLabel(m_actionGroup);
    m_issueLabel->setTextFormat(Qt::RichText);
    m_issueLabel->setWordWrap(true);
    m_createButton = new QPushButton(m_actionGroup);
    m_uploadButton = new QPushButton(m_actionGroup);
    m_cancelButton = new QPushButton(m_actionGroup);
    m_progress = new QProgressBar(m_actionGroup);
    m_progress->setRange(0, 100);
    m_log = new QPlainTextEdit(m_actionGroup);
    m_log->setReadOnly(true);
    m_log->setTabChangesFocus(true);
    m_log->setMaximumBlockCount(5000);
    m_log->setMinimumHeight(60);
    auto *buttonRow = new QHBoxLayout;
    buttonRow->addWidget(m_createButton);
    buttonRow->addWidget(m_uploadButton);
    buttonRow->addWidget(m_progress, 1);
    buttonRow->addWidget(m_cancelButton);
    actions->addWidget(m_issueLabel);
    actions->addLayout(buttonRow);
    actions->addWidget(m_log);

    auto *splitter = new QSplitter(Qt::Vertical, central);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(m_textGroup);
    splitter->addWidget(m_actionGroup);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);

    root->addWidget(m_filesGroup);
    root->addWidget(m_headerGroup);
    root->addWidget(splitter, 1);
    setCentralWidget(central);

    // Verknüpfungen
    connect(m_sourceButton, &QPushButton::clicked, this, &MainWindow::chooseSource);
    connect(m_outputButton, &QPushButton::clicked, this, &MainWindow::chooseOutput);
    connect(m_source, &QLineEdit::editingFinished, this, &MainWindow::sourceChanged);
    connect(m_templateButton, &QPushButton::clicked, this, &MainWindow::insertTemplate);
    connect(m_createButton, &QPushButton::clicked, this, &MainWindow::createPackage);
    connect(m_uploadButton, &QPushButton::clicked, this, &MainWindow::uploadPackage);
    connect(m_cancelButton, &QPushButton::clicked, this, &MainWindow::cancelTask);
    const QList<QLineEdit *> edits = textFields();
    for (QLineEdit *e : edits)
        connect(e, &QLineEdit::textChanged, this, &MainWindow::invalidatePackage);
    connect(m_type, &QComboBox::currentTextChanged, this, &MainWindow::invalidatePackage);
    connect(m_arch, &QComboBox::currentTextChanged, this, &MainWindow::invalidatePackage);
    connect(m_dist, &QComboBox::currentIndexChanged, this, &MainWindow::invalidatePackage);
    connect(m_text, &QPlainTextEdit::textChanged, this, &MainWindow::invalidatePackage);
}

void MainWindow::buildMenus()
{
    m_fileMenu = menuBar()->addMenu(QString());
    m_newAction = m_fileMenu->addAction(QString(), this, [this] {
        if (confirmDiscard(tr("Discard the current entries and start a new project?")))
            newProject();
    });
    m_newAction->setShortcut(QKeySequence::New);
    m_fileMenu->addSeparator();
    m_createAction = m_fileMenu->addAction(QString(), this, &MainWindow::createPackage);
    m_createAction->setShortcut(Qt::CTRL | Qt::Key_B);
    m_uploadAction = m_fileMenu->addAction(QString(), this, &MainWindow::uploadPackage);
    m_uploadAction->setShortcut(Qt::CTRL | Qt::Key_U);
    m_fileMenu->addSeparator();
    m_quitAction = m_fileMenu->addAction(QString(), this, &QWidget::close);
    m_quitAction->setShortcut(Qt::CTRL | Qt::Key_Q);
    m_quitAction->setMenuRole(QAction::QuitRole);

    m_editMenu = menuBar()->addMenu(QString());
    m_templateAction = m_editMenu->addAction(QString(), this, &MainWindow::insertTemplate);
    m_templateAction->setShortcut(Qt::CTRL | Qt::Key_T);
    m_editMenu->addSeparator();
    m_preferencesAction = m_editMenu->addAction(QString(), this, &MainWindow::showPreferences);
    m_preferencesAction->setShortcut(Qt::CTRL | Qt::Key_Comma);
    m_preferencesAction->setMenuRole(QAction::PreferencesRole);

    m_helpMenu = menuBar()->addMenu(QString());
    m_aboutAction = m_helpMenu->addAction(QString(), this, &MainWindow::showAbout);
    m_aboutAction->setMenuRole(QAction::AboutRole);
    m_aboutQtAction = m_helpMenu->addAction(QString(), qApp, &QApplication::aboutQt);
    m_aboutQtAction->setMenuRole(QAction::AboutQtRole);
}

void MainWindow::retranslateUi()
{
    setWindowTitle(QStringLiteral("mbAminetEditor"));
    m_filesGroup->setTitle(tr("Files"));
    m_sourceLabel->setText(tr("&Directory to pack:"));
    m_sourceButton->setText(tr("Choose..."));
    m_sourceButton->setAccessibleName(tr("Choose directory to pack"));
    m_nameLabel->setText(tr("Archive &name:"));
    m_name->setToolTip(tr("Name without extension, at most %1 characters. \".lha\" and \".readme\" are added.")
                           .arg(PackageValidator::MaxBaseName));
    m_outputLabel->setText(tr("&Output directory:"));
    m_outputButton->setText(tr("Choose..."));
    m_outputButton->setAccessibleName(tr("Choose output directory"));

    m_headerGroup->setTitle(tr("Readme header"));
    m_shortLabel->setText(tr("&Short:"));
    m_short->setPlaceholderText(tr("in English, without version number"));
    m_kurzLabel->setText(tr("&Kurz:"));
    m_kurz->setPlaceholderText(tr("optional, in German"));
    m_authorLabel->setText(tr("&Author:"));
    m_uploaderLabel->setText(tr("U&ploader:"));
    m_uploaderEdit->setPlaceholderText(tr("you@example.org (Your Name)"));
    m_typeLabel->setText(tr("&Type:"));
    m_type->lineEdit()->setPlaceholderText(tr("type to search, e.g. wb"));
    m_versionLabel->setText(tr("&Version:"));
    m_archLabel->setText(tr("A&rchitecture:"));
    m_arch->setToolTip(tr("Separate several entries with semicolons, system versions as x.y.z"));
    m_distLabel->setText(tr("D&istribution:"));
    m_dist->setItemText(0, tr("(not specified)"));
    m_dist->setToolTip(tr("Aminet: only on Aminet and its media. NoCD: not on CD."));
    m_replacesLabel->setText(tr("Rep&laces:"));
    m_replaces->setToolTip(tr("Optional. Full paths of the packages to be replaced, separated by semicolons"));
    m_requiresLabel->setText(tr("Re&quires:"));
    m_requires->setPlaceholderText(tr("optional"));

    m_textGroup->setTitle(tr("Description"));
    m_templateButton->setText(tr("Insert te&mplate"));
    m_actionGroup->setTitle(tr("Package and upload"));
    m_createButton->setText(tr("&Create package"));
    m_uploadButton->setText(tr("&Upload to Aminet"));
    m_cancelButton->setText(tr("Cancel"));

    m_fileMenu->setTitle(tr("&File"));
    m_newAction->setText(tr("&New project"));
    m_createAction->setText(tr("&Create package"));
    m_uploadAction->setText(tr("&Upload to Aminet..."));
    m_quitAction->setText(tr("&Quit"));
    m_editMenu->setTitle(tr("&Edit"));
    m_templateAction->setText(tr("Insert &template"));
    m_preferencesAction->setText(tr("&Preferences..."));
    m_helpMenu->setTitle(tr("&Help"));
    m_aboutAction->setText(tr("&About mbAminetEditor"));
    m_aboutQtAction->setText(tr("About &Qt"));
    validate();
}

void MainWindow::applyLanguage()
{
    const QString language = m_settings.language.isEmpty()
        ? (QLocale::system().language() == QLocale::German ? QStringLiteral("de") : QStringLiteral("en"))
        : m_settings.language;
    qApp->removeTranslator(&m_qtTranslator);
    qApp->removeTranslator(&m_translator);

    // Texte aus Qt selbst, etwa die Schaltflächen in Dialogen.
    const QStringList directories = {
        QCoreApplication::applicationDirPath() + QStringLiteral("/translations"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/../Resources/translations"),
        QLibraryInfo::path(QLibraryInfo::TranslationsPath),
    };
    for (const QString &d : directories) {
        // windeployqt legt die Texte als qt_de.qm ab, Qt selbst als qtbase_de.qm.
        if (m_qtTranslator.load(QStringLiteral("qtbase_") + language, d)
            || m_qtTranslator.load(QStringLiteral("qt_") + language, d)) {
            qApp->installTranslator(&m_qtTranslator);
            break;
        }
    }
    if (m_translator.load(QStringLiteral(":/i18n/mbAminetEditor_") + language + QStringLiteral(".qm")))
        qApp->installTranslator(&m_translator);
}

void MainWindow::changeEvent(QEvent *event)
{
    // Kommt auch während des Aufbaus an, bevor alle Menüs bestehen.
    if (event->type() == QEvent::LanguageChange && centralWidget() && isVisible())
        retranslateUi();
    QMainWindow::changeEvent(event);
}

// ---------------------------------------------------------------- Eingaben

QList<QLineEdit *> MainWindow::textFields() const
{
    return {m_source, m_output, m_name, m_short, m_kurz, m_author, m_uploaderEdit,
            m_version, m_replaces, m_requires};
}

void MainWindow::newProject()
{
    const QList<QLineEdit *> edits = textFields();
    for (QLineEdit *e : edits)
        e->clear();
    m_author->setText(m_settings.author);
    m_uploaderEdit->setText(m_settings.uploader);
    m_output->setText(QDir::toNativeSeparators(m_settings.outputDirectory));
    m_type->setCurrentIndex(-1);
    m_type->clearEditText();
    m_arch->setCurrentIndex(0);
    m_dist->setCurrentIndex(0);
    m_text->clear();
    m_log->clear();
    m_progress->setValue(0);
    m_packageFiles.clear();
    m_remainingFiles.clear();
    m_modified = false;
    validate();
    m_source->setFocus();
}

void MainWindow::chooseSource()
{
    const QString start = m_source->text().isEmpty() ? QDir::homePath() : m_source->text();
    const QString d = QFileDialog::getExistingDirectory(this, tr("Choose directory to pack"), start);
    if (d.isEmpty())
        return;
    m_source->setText(QDir::toNativeSeparators(d));
    sourceChanged();
}

void MainWindow::chooseOutput()
{
    const QString d = QFileDialog::getExistingDirectory(this, tr("Choose output directory"), m_output->text());
    if (!d.isEmpty())
        m_output->setText(QDir::toNativeSeparators(d));
}

void MainWindow::sourceChanged()
{
    const QString path = QDir::fromNativeSeparators(m_source->text().trimmed());
    if (m_name->text().isEmpty() && !path.isEmpty() && QFileInfo(path).isDir())
        m_name->setText(PackageValidator::suggestBaseName(QFileInfo(QDir(path).absolutePath()).fileName()));
    validate();
}

void MainWindow::insertTemplate()
{
    m_text->insertPlainText(QStringLiteral(
        "ABOUT\n=====\n\n\n"
        "FEATURES\n========\n\n- \n\n"
        "REQUIREMENTS\n============\n\n- \n\n"
        "INSTALLATION\n============\n\n"));
    m_text->setFocus();
}

ReadmeData MainWindow::readmeData() const
{
    ReadmeData d;
    d.shortText = m_short->text();
    d.author = m_author->text();
    d.uploader = m_uploaderEdit->text();
    d.type = m_type->currentText().trimmed();
    d.version = m_version->text();
    d.architecture = m_arch->currentText();
    d.distribution = m_dist->currentData().toString();
    d.replaces = m_replaces->text();
    d.requirements = m_requires->text();
    d.kurz = m_kurz->text();
    d.description = m_text->toPlainText();
    return d;
}

QString MainWindow::baseName() const
{
    return m_name->text();
}

QString MainWindow::outputFile(const QString &extension) const
{
    const QDir dir(QDir::fromNativeSeparators(m_output->text().trimmed()));
    return QDir::cleanPath(dir.absoluteFilePath(baseName() + extension));
}

void MainWindow::invalidatePackage()
{
    // Nach einer Änderung passt das erzeugte Paket nicht mehr zu den Eingaben.
    m_modified = true;
    m_packageFiles.clear();
    m_remainingFiles.clear();
    validate();
}

// ---------------------------------------------------------------- Prüfung

void MainWindow::validate()
{
    using Severity = PackageValidator::Severity;
    const ReadmeData data = readmeData();
    const auto nameIssues = PackageValidator::checkBaseName(baseName());
    const auto dataIssues = PackageValidator::checkData(data);
    m_issues = nameIssues + dataIssues;

    // Dateiname: wichtigste Meldung direkt neben dem Feld.
    QString nameText;
    if (baseName().isEmpty()) {
        nameText = tr("at most %1 characters, without extension").arg(PackageValidator::MaxBaseName);
    } else if (nameIssues.isEmpty()) {
        nameText = tr("OK: %1").arg(baseName() + QStringLiteral(".lha / .readme"));
    } else {
        nameText = statusHtml(nameIssues.first().severity, nameIssues.first().message);
        for (const auto &i : nameIssues) {
            if (i.severity == Severity::Error) {
                nameText = statusHtml(i.severity, i.message);
                break;
            }
        }
    }
    m_nameStatus->setText(nameText);

    m_shortCount->setText(QStringLiteral("%1/%2").arg(m_short->text().size()).arg(PackageValidator::MaxShort));
    m_kurzCount->setText(QStringLiteral("%1/%2").arg(m_kurz->text().size()).arg(PackageValidator::MaxShort));

    QString category;
    for (const auto &c : AminetCategories::All) {
        if (data.type == QLatin1String(c.path))
            category = QLatin1String(c.description);
    }
    m_typeInfo->setText(category);

    // Icon-Datei neben dem Verzeichnis
    const QString source = QDir::fromNativeSeparators(m_source->text().trimmed());
    if (source.isEmpty() || !QFileInfo(source).isDir()) {
        m_infoLabel->setText(source.isEmpty() ? tr("The icon of the directory is packed as well.")
                                              : tr("This directory does not exist."));
    } else {
        const QString info = LhaPacker::findInfoFile(source);
        m_infoLabel->setText(info.isEmpty() ? tr("No icon found. A drawer icon will be added as %1.")
                                                  .arg(QFileInfo(QDir(source).absolutePath()).fileName()
                                                       + QStringLiteral(".info"))
                                            : tr("Will be added: %1").arg(QFileInfo(info).fileName()));
    }

    // Übersicht: erster Fehler und die Zahl der übrigen Meldungen.
    int errors = 0, warnings = 0;
    const PackageValidator::Issue *first = nullptr;
    for (const auto &i : std::as_const(m_issues)) {
        ++(i.severity == Severity::Error ? errors : warnings);
        if (!first || (first->severity != Severity::Error && i.severity == Severity::Error))
            first = &i;
    }
    if (!first) {
        m_issueLabel->setText(tr("All entries are complete."));
    } else {
        QString text = statusHtml(first->severity, first->message);
        if (errors + warnings > 1)
            text += QLatin1Char(' ') + tr("(errors: %1, notes: %2)").arg(errors).arg(warnings).toHtmlEscaped();
        m_issueLabel->setText(text);
    }
    QStringList all;
    for (const auto &i : std::as_const(m_issues))
        all << i.message;
    m_issueLabel->setToolTip(all.join(QLatin1Char('\n')));
    updateActions();
}

void MainWindow::updateActions()
{
    const bool idle = m_task == Task::None;
    m_createButton->setEnabled(idle);
    m_createAction->setEnabled(idle);
    m_uploadButton->setEnabled(idle && !m_remainingFiles.isEmpty());
    m_uploadAction->setEnabled(idle && !m_remainingFiles.isEmpty());
    m_cancelButton->setEnabled(!idle);
}

void MainWindow::setTask(Task task)
{
    m_task = task;
    const bool idle = task == Task::None;
    m_filesGroup->setEnabled(idle);
    m_headerGroup->setEnabled(idle);
    m_textGroup->setEnabled(idle);
    m_newAction->setEnabled(idle);
    m_templateAction->setEnabled(idle);
    m_preferencesAction->setEnabled(idle);
    updateActions();
}

void MainWindow::log(const QString &text)
{
    m_log->appendPlainText(text);
    m_log->verticalScrollBar()->setValue(m_log->verticalScrollBar()->maximum());
}

void MainWindow::setProgress(int percent)
{
    // Ein externer Packer meldet keinen Fortschritt: laufender Balken.
    m_progress->setRange(0, percent < 0 ? 0 : 100);
    m_progress->setValue(std::max(0, percent));
}

void MainWindow::focusField(PackageValidator::Field field)
{
    using F = PackageValidator::Field;
    QWidget *w = nullptr;
    switch (field) {
    case F::FileName: w = m_name; break;
    case F::Short: w = m_short; break;
    case F::Author: w = m_author; break;
    case F::Uploader: w = m_uploaderEdit; break;
    case F::Type: w = m_type; break;
    case F::Version: w = m_version; break;
    case F::Architecture: w = m_arch; break;
    case F::Distribution: w = m_dist; break;
    case F::Replaces: w = m_replaces; break;
    case F::Requires: w = m_requires; break;
    case F::Kurz: w = m_kurz; break;
    case F::Description: w = m_text; break;
    }
    w->setFocus();
}

bool MainWindow::resolveNonLatin1()
{
    QList<QLineEdit *> edits = {m_short, m_kurz, m_author, m_uploaderEdit, m_version, m_replaces, m_requires};
    const auto bad = [](const QString &s) { return ReadmeWriter::firstNonLatin1(s) >= 0; };
    bool found = bad(m_text->toPlainText()) || bad(m_arch->currentText());
    QWidget *where = m_text;
    for (QLineEdit *e : std::as_const(edits)) {
        if (bad(e->text())) {
            found = true;
            where = e;
        }
    }
    if (!found)
        return true;

    QMessageBox box(QMessageBox::Question, tr("Unsupported characters"),
        tr("The text contains characters that do not exist in ISO-8859-1 and cannot be shown on the Amiga."),
        QMessageBox::NoButton, this);
    box.setInformativeText(tr("They can be replaced by similar characters, for example a long dash by \"-\". "
                              "Characters without a counterpart become \"?\"."));
    QPushButton *replace = box.addButton(tr("&Replace"), QMessageBox::AcceptRole);
    QPushButton *edit = box.addButton(tr("&Edit myself"), QMessageBox::RejectRole);
    box.setDefaultButton(edit);
    box.setEscapeButton(edit);
    box.exec();
    if (box.clickedButton() != replace) {
        where->setFocus();
        return false;
    }
    for (QLineEdit *e : std::as_const(edits)) {
        if (bad(e->text()))
            e->setText(ReadmeWriter::toLatin1Compatible(e->text()));
    }
    if (bad(m_arch->currentText()))
        m_arch->setEditText(ReadmeWriter::toLatin1Compatible(m_arch->currentText()));
    if (bad(m_text->toPlainText())) {
        // Über den Cursor, damit Rückgängig möglich bleibt.
        const QString fixed = ReadmeWriter::toLatin1Compatible(m_text->toPlainText());
        QTextCursor cursor(m_text->document());
        cursor.select(QTextCursor::Document);
        cursor.insertText(fixed);
    }
    return true;
}

// ---------------------------------------------------------------- Paket

void MainWindow::createPackage()
{
    if (m_task != Task::None)
        return;
    const QString source = QDir::fromNativeSeparators(m_source->text().trimmed());
    if (source.isEmpty() || !QFileInfo(source).isDir()) {
        QMessageBox::warning(this, tr("Create package"), tr("Please choose the directory to pack."));
        m_source->setFocus();
        return;
    }
    // Großbuchstaben sind erlaubt, Kleinschreibung ist bei Aminet üblich.
    if (baseName() != baseName().toLower()) {
        const auto answer = QMessageBox::question(this, tr("Create package"),
            tr("Lower case is preferred for file names. Change \"%1\" to \"%2\"?")
                .arg(baseName(), baseName().toLower()),
            QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::Yes);
        if (answer == QMessageBox::Cancel)
            return;
        if (answer == QMessageBox::Yes)
            m_name->setText(baseName().toLower());
    }
    if (!resolveNonLatin1())
        return;
    validate();
    if (PackageValidator::hasErrors(m_issues)) {
        QStringList messages;
        const PackageValidator::Issue *first = nullptr;
        for (const auto &i : std::as_const(m_issues)) {
            if (i.severity != PackageValidator::Severity::Error)
                continue;
            if (!first)
                first = &i;
            messages << QStringLiteral("\u2022 ") + i.message;
        }
        QMessageBox::warning(this, tr("Create package"),
                             tr("Please correct these entries first:") + QStringLiteral("\n\n")
                                 + messages.join(QLatin1Char('\n')));
        focusField(first->field);
        return;
    }

    const QString output = QDir::fromNativeSeparators(m_output->text().trimmed());
    if (output.isEmpty()) {
        QMessageBox::warning(this, tr("Create package"), tr("Please choose an output directory."));
        m_output->setFocus();
        return;
    }
    if (!QDir().mkpath(output)) {
        QMessageBox::warning(this, tr("Create package"),
                             tr("The output directory cannot be created: %1").arg(QDir::toNativeSeparators(output)));
        return;
    }
    m_pendingArchive = outputFile(QStringLiteral(".lha"));
    m_pendingReadmeFile = outputFile(QStringLiteral(".readme"));
    QStringList existing;
    for (const QString &f : {m_pendingArchive, m_pendingReadmeFile}) {
        if (QFileInfo::exists(f))
            existing << QDir::toNativeSeparators(f);
    }
    if (!existing.isEmpty()
        && QMessageBox::question(this, tr("Create package"),
                                 tr("These files already exist. Overwrite them?") + QStringLiteral("\n\n")
                                     + existing.join(QLatin1Char('\n')))
            != QMessageBox::Yes)
        return;

    m_pendingReadme = readmeData();
    m_packageFiles.clear();
    m_remainingFiles.clear();
    m_log->clear();
    setProgress(0);
    log(tr("Packing %1 ...").arg(m_source->text()));
    setTask(Task::Packing);
    m_packer.start({source, m_pendingArchive, m_settings.lhaTool});
}

void MainWindow::packingFinished(bool success, const QString &error)
{
    QString problem = error;
    if (success && !ReadmeWriter::write(m_pendingReadmeFile, m_pendingReadme, &problem)) {
        problem = tr("The readme file could not be written: %1").arg(problem);
        success = false;
    }
    setTask(Task::None);
    if (!success) {
        setProgress(0);
        log(tr("Failed: %1").arg(problem));
        QMessageBox::warning(this, tr("Create package"), problem);
        return;
    }
    m_packageFiles = {m_pendingArchive, m_pendingReadmeFile};
    m_remainingFiles = m_packageFiles;
    for (const QString &f : std::as_const(m_packageFiles))
        log(tr("Created: %1 (%2 bytes)").arg(QDir::toNativeSeparators(f)).arg(QFileInfo(f).size()));
    m_modified = false;
    updateActions();
    m_uploadButton->setFocus();
}

// ---------------------------------------------------------------- Upload

void MainWindow::uploadPackage()
{
    if (m_task != Task::None || m_remainingFiles.isEmpty())
        return;
    AppSettings effective = m_settings;
    if (effective.ftpPassword.isEmpty())
        effective.ftpPassword = AppSettings::emailFromUploader(m_pendingReadme.uploader.simplified());
    if (effective.ftpServer.isEmpty() || effective.ftpUser.isEmpty()) {
        QMessageBox::warning(this, tr("Upload"), tr("Please complete the FTP settings in the preferences."));
        return;
    }
    QStringList names;
    for (const QString &f : std::as_const(m_remainingFiles))
        names << QStringLiteral("\u2022 ") + QFileInfo(f).fileName();
    QMessageBox box(QMessageBox::Question, tr("Upload"),
                    tr("Upload these files to %1, directory %2?").arg(effective.ftpServer, effective.ftpDirectory)
                        + QStringLiteral("\n\n") + names.join(QLatin1Char('\n')),
                    QMessageBox::NoButton, this);
    QPushButton *go = box.addButton(tr("&Upload"), QMessageBox::AcceptRole);
    QPushButton *no = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(no);
    box.exec();
    if (box.clickedButton() != go)
        return;

    setProgress(0);
    setTask(Task::Uploading);
    m_uploader.start({effective.ftpServer, effective.ftpPort, effective.ftpUser, effective.ftpPassword,
                      effective.ftpDirectory}, m_remainingFiles);
}

void MainWindow::uploadFinished(bool success, const QString &error)
{
    setTask(Task::None);
    if (success) {
        log(tr("Upload complete."));
        QMessageBox::information(this, tr("Upload"),
            tr("Archive and readme file have been uploaded. The Aminet moderators check new uploads before they appear."));
        return;
    }
    setProgress(0);
    log(tr("Failed: %1").arg(error));
    QString text = error;
    if (m_remainingFiles.size() < m_packageFiles.size()) {
        QStringList names;
        for (const QString &f : std::as_const(m_remainingFiles))
            names << QFileInfo(f).fileName();
        text += QStringLiteral("\n\n")
            + tr("Still missing: %1. Upload again to send only this file.").arg(names.join(QStringLiteral(", ")));
    }
    QMessageBox::warning(this, tr("Upload"), text);
}

void MainWindow::cancelTask()
{
    if (m_task == Task::Packing)
        m_packer.cancel();
    else if (m_task == Task::Uploading)
        m_uploader.cancel();
}

// ---------------------------------------------------------------- Dialoge

void MainWindow::showPreferences()
{
    PreferencesDialog dialog(m_settings, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const AppSettings old = m_settings;
    m_settings = dialog.settings();
    m_settings.save();
    // Felder übernehmen, die noch leer sind oder dem alten Vorgabewert entsprechen.
    const auto update = [](QLineEdit *edit, const QString &before, const QString &after) {
        if (before != after && (edit->text().isEmpty() || edit->text() == before))
            edit->setText(after);
    };
    const bool wasModified = m_modified;
    update(m_author, old.author, m_settings.author);
    update(m_uploaderEdit, old.uploader, m_settings.uploader);
    update(m_output, QDir::toNativeSeparators(old.outputDirectory),
           QDir::toNativeSeparators(m_settings.outputDirectory));
    m_modified = wasModified;
    if (old.language != m_settings.language) {
        applyLanguage();
        retranslateUi();
    }
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, tr("About mbAminetEditor"),
        QStringLiteral("<h3>mbAminetEditor %1</h3>").arg(QStringLiteral(APP_VERSION))
            + QStringLiteral("<p>") + tr("Creates, checks and uploads packages for Aminet.")
            + QStringLiteral("</p><p>\u00A9 2026 Michael Bergmann<br>")
            + tr("Free software under the GNU General Public License, version 3 or later, without any warranty.")
            + QStringLiteral("</p>"));
}

bool MainWindow::confirmDiscard(const QString &question)
{
    return !m_modified
        || QMessageBox::question(this, QStringLiteral("mbAminetEditor"), question,
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_task != Task::None) {
        if (QMessageBox::question(this, QStringLiteral("mbAminetEditor"),
                                  tr("An operation is still running. Cancel it and quit?"),
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        // Ohne Rückmeldung an das Fenster beenden, das gerade schließt.
        m_packer.disconnect(this);
        m_uploader.disconnect(this);
        cancelTask();
    } else if (!confirmDiscard(tr("Your entries have not been turned into a package yet. Quit anyway?"))) {
        event->ignore();
        return;
    }
    QSettings().setValue(QStringLiteral("window/geometry"), saveGeometry());
    event->accept();
}
