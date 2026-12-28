// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreferencesDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

PreferencesDialog::PreferencesDialog(const AppSettings &s, QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Preferences"));

    const auto withButton = [this](QLineEdit *edit, const QString &accessibleName) {
        auto *button = new QPushButton(QStringLiteral("..."), this);
        button->setFixedWidth(button->fontMetrics().horizontalAdvance(QStringLiteral("...")) + 24);
        button->setAccessibleName(accessibleName);
        button->setToolTip(accessibleName);
        button->setAutoDefault(false);
        auto *row = new QHBoxLayout;
        row->addWidget(edit);
        row->addWidget(button);
        return std::make_pair(row, button);
    };

    // Allgemein
    auto *general = new QGroupBox(tr("General"), this);
    auto *generalForm = new QFormLayout(general);
    m_language = new QComboBox(general);
    m_language->addItem(tr("System language"), QString());
    m_language->addItem(QStringLiteral("Deutsch"), QStringLiteral("de"));
    m_language->addItem(QStringLiteral("English"), QStringLiteral("en"));
    m_language->setCurrentIndex(std::max(0, m_language->findData(s.language)));
    m_author = new QLineEdit(s.author, general);
    m_uploader = new QLineEdit(s.uploader, general);
    m_uploader->setPlaceholderText(tr("you@example.org (Your Name)"));
    generalForm->addRow(tr("&Language:"), m_language);
    generalForm->addRow(tr("Default &author:"), m_author);
    generalForm->addRow(tr("Default &uploader:"), m_uploader);

    // Verzeichnisse und Packer
    auto *files = new QGroupBox(tr("Files"), this);
    auto *filesForm = new QFormLayout(files);
    m_outputDirectory = new QLineEdit(QDir::toNativeSeparators(s.outputDirectory), files);
    const auto output = withButton(m_outputDirectory, tr("Choose output directory"));
    m_lhaTool = new QLineEdit(QDir::toNativeSeparators(s.lhaTool), files);
    m_lhaTool->setPlaceholderText(tr("empty = built-in packer"));
    const auto tool = withButton(m_lhaTool, tr("Choose LhA program"));
    generalForm->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    filesForm->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    auto *outputLabel = new QLabel(tr("&Output directory:"), files);
    outputLabel->setBuddy(m_outputDirectory);
    auto *toolLabel = new QLabel(tr("External L&hA program:"), files);
    toolLabel->setBuddy(m_lhaTool);
    filesForm->addRow(outputLabel, output.first);
    filesForm->addRow(toolLabel, tool.first);
    connect(output.second, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Choose output directory"),
                                                            m_outputDirectory->text());
        if (!d.isEmpty())
            m_outputDirectory->setText(QDir::toNativeSeparators(d));
    });
    connect(tool.second, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getOpenFileName(this, tr("Choose LhA program"), m_lhaTool->text());
        if (!f.isEmpty())
            m_lhaTool->setText(QDir::toNativeSeparators(f));
    });

    // FTP
    auto *ftp = new QGroupBox(tr("FTP upload"), this);
    auto *ftpForm = new QFormLayout(ftp);
    ftpForm->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    m_server = new QLineEdit(s.ftpServer, ftp);
    m_port = new QSpinBox(ftp);
    m_port->setRange(1, 65535);
    m_port->setValue(s.ftpPort);
    m_user = new QLineEdit(s.ftpUser, ftp);
    m_password = new QLineEdit(s.ftpPassword, ftp);
    m_password->setEchoMode(QLineEdit::PasswordEchoOnEdit);
    m_password->setPlaceholderText(tr("empty = e-mail address of the uploader"));
    m_directory = new QLineEdit(s.ftpDirectory, ftp);
    auto *mode = new QLabel(tr("Binary (TYPE I), fixed so that archives stay intact"), ftp);
    ftpForm->addRow(tr("&Server:"), m_server);
    ftpForm->addRow(tr("P&ort:"), m_port);
    ftpForm->addRow(tr("User &name:"), m_user);
    ftpForm->addRow(tr("&Password:"), m_password);
    ftpForm->addRow(tr("Target &directory:"), m_directory);
    ftpForm->addRow(tr("Transfer mode:"), mode);
    auto *hint = new QLabel(tr("FTP is not encrypted, and the password is stored as plain text. "
                               "Do not enter a password that you use elsewhere."), ftp);
    hint->setWordWrap(true);
    ftpForm->addRow(hint);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &PreferencesDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &PreferencesDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(general);
    layout->addWidget(files);
    layout->addWidget(ftp);
    layout->addWidget(buttons);
    resize(620, sizeHint().height());
}

AppSettings PreferencesDialog::settings() const
{
    AppSettings s;
    s.language = m_language->currentData().toString();
    s.author = m_author->text().simplified();
    s.uploader = m_uploader->text().simplified();
    s.outputDirectory = QDir::fromNativeSeparators(m_outputDirectory->text().trimmed());
    s.lhaTool = QDir::fromNativeSeparators(m_lhaTool->text().trimmed());
    s.ftpServer = m_server->text().trimmed();
    s.ftpPort = quint16(m_port->value());
    s.ftpUser = m_user->text().trimmed();
    s.ftpPassword = m_password->text();
    s.ftpDirectory = m_directory->text().trimmed();
    return s;
}

void PreferencesDialog::accept()
{
    const AppSettings s = settings();
    if (!s.lhaTool.isEmpty() && !QFileInfo(s.lhaTool).isExecutable()) {
        QMessageBox::warning(this, windowTitle(),
                             tr("The LhA program was not found or cannot be executed. "
                                "Leave the field empty to use the built-in packer."));
        m_lhaTool->setFocus();
        return;
    }
    QDialog::accept();
}
