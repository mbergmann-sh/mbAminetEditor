// mbAminetEditor - Hauptfenster
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "AppSettings.h"
#include "FtpUploader.h"
#include "LhaPacker.h"
#include "PackageValidator.h"
#include "ReadmeWriter.h"

#include <QMainWindow>
#include <QTranslator>

class QAction;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class ReadmeEditor;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    enum class Task { None, Packing, Uploading };

    void buildUi();
    void buildMenus();
    void retranslateUi();
    void applyLanguage();

    void newProject();
    void chooseSource();
    void chooseOutput();
    void sourceChanged();
    void insertTemplate();
    void showPreferences();
    void showAbout();
    void createPackage();
    void uploadPackage();
    void cancelTask();

    void validate();
    void updateActions();
    void invalidatePackage();
    void setTask(Task task);
    void log(const QString &text);
    void setProgress(int percent);
    void packingFinished(bool success, const QString &error);
    void uploadFinished(bool success, const QString &error);
    bool resolveNonLatin1();
    bool confirmDiscard(const QString &question);
    void focusField(PackageValidator::Field field);

    ReadmeData readmeData() const;
    QString baseName() const;
    QString outputFile(const QString &extension) const;
    QList<QLineEdit *> textFields() const;

    AppSettings m_settings;
    QTranslator m_translator;
    QTranslator m_qtTranslator;
    LhaPacker m_packer;
    FtpUploader m_uploader;

    Task m_task = Task::None;
    bool m_modified = false;
    ReadmeData m_pendingReadme;
    QString m_pendingArchive;
    QString m_pendingReadmeFile;
    QStringList m_packageFiles;      // fertiges Paket: Archiv und Readme
    QStringList m_remainingFiles;    // davon noch nicht hochgeladen
    PackageValidator::Issues m_issues;

    QGroupBox *m_filesGroup, *m_headerGroup, *m_textGroup, *m_actionGroup;
    QLabel *m_sourceLabel, *m_infoLabel, *m_outputLabel, *m_nameLabel, *m_nameStatus;
    QLabel *m_shortLabel, *m_shortCount, *m_kurzLabel, *m_kurzCount, *m_authorLabel, *m_uploaderLabel;
    QLabel *m_typeLabel, *m_typeInfo, *m_versionLabel, *m_archLabel, *m_distLabel;
    QLabel *m_replacesLabel, *m_requiresLabel, *m_issueLabel;
    QLineEdit *m_source, *m_output, *m_name, *m_short, *m_kurz, *m_author, *m_uploaderEdit;
    QLineEdit *m_version, *m_replaces, *m_requires;
    QComboBox *m_type, *m_arch, *m_dist;
    QPushButton *m_sourceButton, *m_outputButton, *m_templateButton;
    QPushButton *m_createButton, *m_uploadButton, *m_cancelButton;
    ReadmeEditor *m_text;
    QProgressBar *m_progress;
    QPlainTextEdit *m_log;

    QMenu *m_fileMenu, *m_editMenu, *m_helpMenu;
    QAction *m_newAction, *m_createAction, *m_uploadAction, *m_quitAction;
    QAction *m_templateAction, *m_preferencesAction, *m_aboutAction, *m_aboutQtAction;
};
