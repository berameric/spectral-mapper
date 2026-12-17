// Developer tool: renders the main window off-screen with simulated hardware
// after a short scan and saves it as a PNG, to review the layout without a display.
// Usage: QT_QPA_PLATFORM=offscreen ui_snapshot out.png [raman|check|series]
// "series" takes a short time series instead of the map and grabs it mid-way.
#include <QApplication>
#include <QDialog>
#include <QAction>
#include <QDir>
#include <QPushButton>
#include <QElapsedTimer>
#include <QStyleFactory>
#include <QThread>

#include "Controller.h"
#include "MainWindow.h"
#include "Settings.h"

static void pump(int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QApplication::processEvents();
        QThread::msleep(10);
    }
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setStyle(QStyleFactory::create("Fusion"));
    QLocale::setDefault(QLocale::c());
    Settings s;
    s.cameraBackend = s.stageBackend = "sim";
    s.exposureS = 0.01f;
    s.settleMs = 1;
    s.x0 = 0, s.x1 = 10, s.dx = 1;
    s.y0 = 0, s.y1 = 8, s.dy = 1;
    s.outputDir = QDir::temp().filePath("ui_snapshot_data").toStdString();
    s.axisRaman = argc > 2 && QString(argv[2]) == "raman";
    bool series = argc > 2 && QString(argv[2]) == "series";
    s.seriesMode = series;
    s.seriesCount = 20;
    s.seriesIntervalS = 0.5;

    Controller c;
    MainWindow w(c, s, QDir::temp().filePath("ui_snapshot.ini"));
    w.resize(1400, 900);
    w.show();
    c.connect(s);
    pump(500);
    c.setCooler(true, -60);
    c.acquireBackground();
    pump(300);
    if (series) {
        c.startTimeSeries(s);
        pump(2200);
    } else {
        c.startScan(s);
        pump(4000);
    }
    w.grab().save(argc > 1 ? argv[1] : "ui.png");

    // "check": press Hardware check and also save the result window.
    if (argc > 2 && QString(argv[2]) == "check") {
        for (auto* a : w.findChildren<QAction*>())
            if (a->text() == "Hardware check") a->trigger();
        pump(2000);
        for (auto* top : QApplication::topLevelWidgets())
            if (auto* d = qobject_cast<QDialog*>(top); d && d->isVisible())
                d->grab().save(QString(argv[1]).replace(".png", "_check.png"));
    }
    c.stop();
    pump(300);
    QDir(QString::fromStdString(s.outputDir)).removeRecursively();
    return 0;
}
