#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QLocale>
#include <QStyleFactory>

#include "Controller.h"
#include "Log.h"
#include "MainWindow.h"
#include "Settings.h"

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setStyle(QStyleFactory::create("Fusion"));
    app.setWindowIcon(QIcon(":/app_icon.png"));
    // Decimal point everywhere, whatever the PC's language: matches the data files.
    QLocale::setDefault(QLocale::c());

    // Settings and log live next to the exe so the whole program is one folder.
    QDir dir(QCoreApplication::applicationDirPath());
    QString settingsPath = dir.filePath("mapping.ini");
    Log::open(dir.filePath("mapping_log.txt").toStdString());

    Settings settings;
    if (!settings.load(settingsPath.toStdString())) settings.save(settingsPath.toStdString());
    if (QDir::isRelativePath(QString::fromStdString(settings.outputDir)))
        settings.outputDir = dir.filePath(QString::fromStdString(settings.outputDir)).toStdString();
    Log::info("Spectral Mapper started. Settings: " + settingsPath.toStdString());

    Controller controller;
    MainWindow window(controller, settings, settingsPath);
    window.show();
    return app.exec();
}
