// mbAminetEditor - Programmstart
// Copyright (C) 2026 Michael Bergmann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "MainWindow.h"

#include <QApplication>
#include <QIcon>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("mb"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("mb.de"));
    QCoreApplication::setApplicationName(QStringLiteral("mbAminetEditor"));
    QCoreApplication::setApplicationVersion(QStringLiteral(APP_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("mbamineteditor"));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/mbamineteditor.png")));

    MainWindow window;
    window.show();
    return app.exec();
}
