// mbAminetEditor - Voreinstellungen
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "AppSettings.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

class PreferencesDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PreferencesDialog(const AppSettings &settings, QWidget *parent = nullptr);

    AppSettings settings() const;

    void accept() override;

private:
    QComboBox *m_language;
    QLineEdit *m_author;
    QLineEdit *m_uploader;
    QLineEdit *m_outputDirectory;
    QLineEdit *m_lhaTool;
    QLineEdit *m_server;
    QSpinBox *m_port;
    QLineEdit *m_user;
    QLineEdit *m_password;
    QLineEdit *m_directory;
};
