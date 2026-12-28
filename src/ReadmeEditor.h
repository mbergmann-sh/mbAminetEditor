// mbAminetEditor - Texteditor mit Hilfslinie bei Spalte 78
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QPlainTextEdit>

class ReadmeEditor : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit ReadmeEditor(QWidget *parent = nullptr);

    // Hebt Zeichen hervor, die sich nicht in Latin-1 speichern lassen.
    void updateMarks();

protected:
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    qreal columnWidth() const;
};
