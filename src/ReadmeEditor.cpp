// SPDX-License-Identifier: GPL-3.0-or-later
#include "ReadmeEditor.h"

#include "ReadmeWriter.h"

#include <QEvent>
#include <QFontDatabase>
#include <QPainter>
#include <QTextBlock>

ReadmeEditor::ReadmeEditor(QWidget *parent) : QPlainTextEdit(parent)
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setStyleHint(QFont::Monospace);
    setFont(font);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setTabStopDistance(8 * columnWidth());
    setTabChangesFocus(true);   // Tab wechselt wie in MUI das Feld
    connect(this, &QPlainTextEdit::textChanged, this, &ReadmeEditor::updateMarks);
}

qreal ReadmeEditor::columnWidth() const
{
    // Über viele Zeichen gemittelt, damit sich Rundungen nicht aufsummieren.
    return QFontMetricsF(font()).horizontalAdvance(QString(100, QLatin1Char('0'))) / 100.0;
}

void ReadmeEditor::changeEvent(QEvent *event)
{
    QPlainTextEdit::changeEvent(event);
    if (event->type() == QEvent::FontChange)
        setTabStopDistance(8 * columnWidth());
}

void ReadmeEditor::paintEvent(QPaintEvent *event)
{
    {
        const qreal x = contentOffset().x() + document()->documentMargin()
            + ReadmeWriter::MaxLineLength * columnWidth();
        QPainter painter(viewport());
        QColor shade = palette().color(QPalette::Text);
        shade.setAlpha(14);
        painter.fillRect(QRectF(x, 0, viewport()->width() - x, viewport()->height()), shade);
        shade.setAlpha(110);
        painter.setPen(QPen(shade, 1));
        painter.drawLine(QPointF(x, 0), QPointF(x, viewport()->height()));
    }
    QPlainTextEdit::paintEvent(event);
}

void ReadmeEditor::updateMarks()
{
    QList<QTextEdit::ExtraSelection> marks;
    const QString text = toPlainText();
    int at = -1;
    while (marks.size() < 200 && (at = ReadmeWriter::firstNonLatin1(text, at + 1)) >= 0) {
        QTextEdit::ExtraSelection mark;
        mark.cursor = QTextCursor(document());
        mark.cursor.setPosition(at);
        mark.cursor.setPosition(at + 1, QTextCursor::KeepAnchor);
        mark.format.setBackground(QColor(0xE0, 0x40, 0x30));
        mark.format.setForeground(Qt::white);
        marks << mark;
    }
    setExtraSelections(marks);
}
