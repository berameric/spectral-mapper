#include "MainWindow.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTextStream>
#include <QDesktopServices>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

#include "Log.h"
#include "SerialPort.h"
#include "SpectrumFile.h"
#include "qcustomplot.h"

namespace {
constexpr int kLeftWidth = 380;
constexpr int kLabelWidth = 76;

// Dark theme. Standard controls (combo boxes, spin boxes, check boxes) are
// drawn by Qt's Fusion style with a dark palette, so they keep their normal
// look; the style sheet only adds cards, labels and the coloured action buttons.
QPalette darkPalette() {
    QPalette p;
    const QColor window(0x1b, 0x1e, 0x23), base(0x24, 0x28, 0x2f), button(0x2b, 0x30, 0x38),
        text(0xe6, 0xe8, 0xeb), dim(0x6b, 0x72, 0x80), accent(0x3b, 0x82, 0xf6);
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, button);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, button);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::ToolTipBase, base);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, dim);
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, accent);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, dim);
    p.setColor(QPalette::Disabled, QPalette::Base, window);
    p.setColor(QPalette::Disabled, QPalette::Button, window);
    return p;
}

const char* kTheme = R"(
QWidget#root { background: #16191d; }
QFrame#card, QFrame#topBar { background: #1f2329; border: 1px solid #2f343c; border-radius: 8px; }
QLabel#cardTitle { color: #9aa4b2; font-size: 11px; font-weight: 600; letter-spacing: 1px; }
QLabel#hint { color: #8b95a3; font-size: 11px; }
QLabel#axisName { color: #8b95a3; font-size: 11px; font-weight: 600; }
QLabel#readout { font-family: Menlo, Consolas, monospace; font-size: 14px; font-weight: 600;
                 color: #e6e8eb; background: #16191d; border: 1px solid #2f343c; border-radius: 5px; padding: 3px 6px; }
QLabel#pill { border-radius: 9px; padding: 2px 9px; font-size: 11px; font-weight: 600; }

QPushButton:checked { background: #3b82f6; color: #ffffff; border: 1px solid #3b82f6; border-radius: 4px; padding: 4px 10px; }
QPushButton#seg { background: #2b3038; color: #c3c9d1; border: 1px solid #3a404a; padding: 4px 12px; border-radius: 0; }
QPushButton#seg:checked { background: #3b82f6; color: #ffffff; border-color: #3b82f6; font-weight: 600; }
QPushButton#segLeft { background: #2b3038; color: #c3c9d1; border: 1px solid #3a404a; padding: 4px 12px;
                      border-top-left-radius: 5px; border-bottom-left-radius: 5px; }
QPushButton#segLeft:checked { background: #3b82f6; color: #ffffff; border-color: #3b82f6; font-weight: 600; }
QPushButton#segRight { background: #2b3038; color: #c3c9d1; border: 1px solid #3a404a; padding: 4px 12px;
                       border-top-right-radius: 5px; border-bottom-right-radius: 5px; }
QPushButton#segRight:checked { background: #3b82f6; color: #ffffff; border-color: #3b82f6; font-weight: 600; }
QPushButton#primary { background: #3b82f6; color: #ffffff; border: none; border-radius: 5px; padding: 5px 12px; font-weight: 600; }
QPushButton#primary:hover { background: #2f6fde; }
QPushButton#primary:disabled { background: #2a3a55; color: #7b8aa3; }
QPushButton#start { background: #22a05a; color: #ffffff; border: none; border-radius: 5px; font-weight: 600; font-size: 14px; }
QPushButton#start:hover { background: #1c8a4d; }
QPushButton#start:disabled { background: #1f3a2a; color: #6f8f7c; }
QPushButton#stop { background: #d64545; color: #ffffff; border: none; border-radius: 5px; font-weight: 600; font-size: 14px; }
QPushButton#stop:hover { background: #bf3a3a; }

QProgressBar { background: #2b3038; border: none; border-radius: 4px; max-height: 8px; }
QProgressBar::chunk { background: #3b82f6; border-radius: 4px; }
QStatusBar { background: #1b1e23; border-top: 1px solid #2f343c; }
)";

const char* kPillOff = "background:#2f343c; color:#9aa4b2;";
const char* kPillBusy = "background:#4a3b12; color:#f5c451;";
const char* kPillOk = "background:#173b27; color:#5fd38d;";

QDoubleSpinBox* spin(double lo, double hi, int decimals, double value, const QString& suffix = {}) {
    auto* s = new QDoubleSpinBox;
    s->setRange(lo, hi);
    s->setDecimals(decimals);
    s->setValue(value);
    s->setSuffix(suffix);
    s->setKeyboardTracking(false);  // emit valueChanged on Enter / focus-out, not per keystroke
    s->setAlignment(Qt::AlignRight);
    s->setButtonSymbols(QAbstractSpinBox::NoButtons);
    return s;
}

QSpinBox* ispin(int lo, int hi, int value, const QString& suffix = {}) {
    auto* s = new QSpinBox;
    s->setRange(lo, hi);
    s->setValue(value);
    s->setSuffix(suffix);
    s->setKeyboardTracking(false);
    s->setAlignment(Qt::AlignRight);
    s->setButtonSymbols(QAbstractSpinBox::NoButtons);
    return s;
}

QLabel* named(const QString& text, const char* objectName) {
    auto* l = new QLabel(text);
    l->setObjectName(objectName);
    return l;
}

// Field label in the left column of a card; fixed width so all cards line up.
QLabel* fieldLabel(const QString& text) {
    auto* l = new QLabel(text);
    l->setFixedWidth(kLabelWidth);
    return l;
}

QPushButton* button(const QString& text, const char* objectName = nullptr) {
    auto* b = new QPushButton(text);
    if (objectName) b->setObjectName(objectName);
    return b;
}

QPushButton* padButton(const QString& text, const QString& tip) {
    auto* b = button(text, "pad");
    b->setFixedSize(30, 26);
    b->setToolTip(tip);
    b->setAutoRepeat(true);  // hold the button to keep moving
    b->setAutoRepeatDelay(400);
    b->setAutoRepeatInterval(300);
    return b;
}

// White rounded card: small uppercase title (with an optional widget on the
// right of the title row) and a grid for the content.
QFrame* card(const QString& title, QGridLayout*& grid, QWidget* titleRight = nullptr) {
    auto* f = new QFrame;
    f->setObjectName("card");
    auto* v = new QVBoxLayout(f);
    v->setContentsMargins(12, 10, 12, 12);
    v->setSpacing(8);
    auto* head = new QHBoxLayout;
    head->addWidget(named(title.toUpper(), "cardTitle"));
    head->addStretch();
    if (titleRight) head->addWidget(titleRight);
    v->addLayout(head);
    grid = new QGridLayout;
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(6);
    v->addLayout(grid);
    return f;
}

QString activityText(Activity a) {
    switch (a) {
        case Activity::Idle: return "Ready";
        case Activity::Busy: return "Working…";
        case Activity::Live: return "Live";
        case Activity::Scanning: return "Mapping";
        case Activity::TimeSeries: return "Time series";
        case Activity::WarmingUp: return "Warming up CCD";
        case Activity::Closed: return "Closed";
    }
    return {};
}

// Black instrument-style plot, like the LabVIEW graphs.
QCustomPlot* makePlot(QCPTextElement*& title, const QString& titleText) {
    const QColor fg(210, 210, 210), grid(60, 75, 60), subGrid(30, 38, 30);
    auto* p = new QCustomPlot;
    p->setBackground(QColor(20, 20, 20));
    p->axisRect()->setBackground(Qt::black);
    p->plotLayout()->insertRow(0);
    title = new QCPTextElement(p, titleText, QFont("Sans", 10, QFont::Bold));
    title->setTextColor(fg);
    p->plotLayout()->addElement(0, 0, title);
    for (QCPAxis* a : {p->xAxis, p->yAxis}) {
        a->setBasePen(QPen(fg));
        a->setTickPen(QPen(fg));
        a->setSubTickPen(QPen(fg));
        a->setTickLabelColor(fg);
        a->setLabelColor(fg);
        a->grid()->setPen(QPen(grid, 1, Qt::DotLine));
        a->grid()->setSubGridPen(QPen(subGrid, 1, Qt::DotLine));
        a->grid()->setSubGridVisible(true);
        a->grid()->setZeroLinePen(Qt::NoPen);
    }
    return p;
}

}

MainWindow::MainWindow(Controller& c, Settings& s, QString settingsPath)
    : ctl_(c), s_(s), settingsPath_(std::move(settingsPath)) {
    setWindowTitle(QString("Spectral Mapper %1").arg(APP_VERSION));
    qApp->setPalette(darkPalette());
    setStyleSheet(kTheme);

    auto* left = new QWidget;
    left->setFixedWidth(kLeftWidth);
    auto* ll = new QVBoxLayout(left);
    ll->setContentsMargins(0, 0, 0, 0);
    ll->setSpacing(8);
    ll->addWidget(buildCcd());
    ll->addWidget(buildStage());
    ll->addWidget(buildMeasure());
    ll->addStretch();

    auto* body = new QHBoxLayout;
    body->setSpacing(8);
    body->addWidget(left);
    body->addWidget(buildPlots(), 1);

    auto* root = new QWidget;
    root->setObjectName("root");
    auto* rl = new QVBoxLayout(root);
    rl->setContentsMargins(8, 8, 8, 8);
    rl->setSpacing(8);
    rl->addWidget(buildTopBar());
    rl->addWidget(buildDataFolder());
    rl->addLayout(body, 1);
    setCentralWidget(root);

    activityLabel_ = new QLabel;
    activityLabel_->setMinimumWidth(110);
    activityLabel_->setStyleSheet("font-weight:600; padding-left:6px;");
    messageLabel_ = new QLabel;
    statusBar()->addWidget(activityLabel_);
    statusBar()->addWidget(messageLabel_, 1);

    refreshTimer_ = new QTimer(this);
    connect(refreshTimer_, &QTimer::timeout, this, &MainWindow::refresh);
    refreshTimer_->start(100);
    resize(1400, 900);
}

// What is connected, Connect / Disconnect, and the Support menu on the right.
QWidget* MainWindow::buildTopBar() {
    auto* bar = new QFrame;
    bar->setObjectName("topBar");
    auto* f = new QHBoxLayout(bar);
    f->setContentsMargins(12, 8, 12, 8);
    buildConnectDialog();
    connectBtn_ = button("Connect…", "primary");
    connectBtn_->setFixedWidth(100);
    connectBtn_->setToolTip("Choose the piezo stage and its port, then connect");
    disconnectBtn_ = button("Disconnect");
    disconnectBtn_->setFixedWidth(100);
    disconnectBtn_->setToolTip("Release the CCD and the piezo stage");
    supportBtn_ = button("Support");
    auto* menu = new QMenu(supportBtn_);
    checkAction_ = menu->addAction("Hardware check");
    checkAction_->setToolTip("Tests the CCD and the piezo stage step by step (takes a 0.1 s frame and "
                             "moves the stage 0.5 µm in X and back)");
    QAction* reportAction = menu->addAction("Save support report…");
    menu->setToolTipsVisible(true);
    supportBtn_->setMenu(menu);
    ccdStatus_ = new QLabel;
    stageStatus_ = new QLabel;

    f->addWidget(ccdStatus_);
    f->addSpacing(8);
    f->addWidget(stageStatus_);
    f->addSpacing(14);
    f->addWidget(connectBtn_);
    f->addWidget(disconnectBtn_);
    f->addStretch();
    f->addWidget(supportBtn_);

    connect(connectBtn_, &QPushButton::clicked, this, [this] {
        if (!ctl_.snapshot().stageOpen) refreshStageTargets(false);  // finds a cable plugged in since
        connectDlg_->show();
        connectDlg_->raise();
    });
    connect(checkAction_, &QAction::triggered, this, [this] {
        s_.cameraBackend = "andor";
        storeStageTarget();
        saveSettings();
        checkRequested_ = true;
        ctl_.runHardwareCheck(s_);
    });
    connect(reportAction, &QAction::triggered, this, &MainWindow::saveSupportReport);
    connect(disconnectBtn_, &QPushButton::clicked, this, [this] {
        saveSettings();
        ctl_.disconnect(s_.shutdownWarmTempC);
    });
    return bar;
}

// Opened by Connect: the piezo stage type and its port (MDT693B) or serial
// numbers (Kinesis), with Connect at the bottom. The choice is remembered,
// so next time Connect in this window is all it takes.
void MainWindow::buildConnectDialog() {
    connectDlg_ = new QDialog(this);
    connectDlg_->setWindowTitle("Connect");
    connectDlg_->setMinimumWidth(460);
    stageCombo_ = new QComboBox;
    stageCombo_->addItem("MDT693B (open loop)", "mdt693b");
    stageCombo_->addItem("KPC101 x3 (closed loop)", "kpc101");
    stageCombo_->addItem("BPC303 (closed loop)", "bpc303");
    stageCombo_->setCurrentIndex(std::max(0, stageCombo_->findData(QString::fromStdString(s_.stageBackend))));
    // MDT693B: serial port. Kinesis controllers: serial number(s), "auto" finds them.
    // The list holds what is found on this PC and stays editable.
    portLabel_ = named("PORT", "axisName");
    portCombo_ = new QComboBox;
    portCombo_->setEditable(true);
    portCombo_->setMinimumWidth(150);
    refreshPortsBtn_ = button("Refresh");
    connect(refreshPortsBtn_, &QPushButton::clicked, this, [this] {
        refreshStageTargets(false);
        Log::info("Found: " + std::to_string(portCombo_->count() - (isKinesis() ? 1 : 0)) + " " +
                  (isKinesis() ? "controller(s)" : "serial port(s)"));
    });
    connect(stageCombo_, &QComboBox::currentIndexChanged, this, [this] { refreshStageTargets(true); });
    refreshStageTargets(true);
    connectHint_ = named("", "hint");
    connectHint_->setWordWrap(true);

    auto* form = new QGridLayout;
    form->setHorizontalSpacing(8);
    form->setVerticalSpacing(8);
    form->addWidget(named("CCD", "axisName"), 0, 0);
    form->addWidget(new QLabel("Andor (USB)"), 0, 1, 1, 2);
    form->addWidget(named("PIEZO STAGE", "axisName"), 1, 0);
    form->addWidget(stageCombo_, 1, 1, 1, 2);
    form->addWidget(portLabel_, 2, 0);
    form->addWidget(portCombo_, 2, 1);
    form->addWidget(refreshPortsBtn_, 2, 2);
    form->setColumnStretch(1, 1);
    auto* cancel = button("Cancel");
    auto* go = button("Connect", "primary");
    go->setDefault(true);
    auto* buttons = new QHBoxLayout;
    buttons->addStretch();
    buttons->addWidget(cancel);
    buttons->addWidget(go);
    auto* v = new QVBoxLayout(connectDlg_);
    v->addLayout(form);
    v->addWidget(connectHint_);
    v->addSpacing(8);
    v->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, connectDlg_, &QDialog::reject);
    connect(go, &QPushButton::clicked, this, [this] {
        s_.cameraBackend = "andor";
        storeStageTarget();
        saveSettings();
        ctl_.connect(s_);
        connectDlg_->accept();
    });
    connect(connectDlg_, &QDialog::finished, this, [this] {
        storeStageTarget();
        saveSettings();
    });
}

bool MainWindow::isKinesis() const {
    QString t = stageCombo_->currentData().toString();
    return t == "kpc101" || t == "bpc303";
}

// Fills the PORT / SERIAL list for the chosen stage type. With `typeChanged`
// the saved value for that type is restored instead of keeping the text.
void MainWindow::refreshStageTargets(bool typeChanged) {
    bool kinesis = isKinesis(), bpc = stageCombo_->currentData().toString() == "bpc303";
    QString current = portCombo_->currentText().trimmed();
    if (typeChanged || current.isEmpty())
        current = QString::fromStdString(kinesis ? s_.stageSerials : s_.stagePort);
    portCombo_->clear();
    if (kinesis) {
        portLabel_->setText(bpc ? "SERIAL" : "SERIALS X,Y,Z");
        portCombo_->setToolTip(bpc ? "Serial number of the BPC303, or auto"
                                   : "Serial numbers of the three KPC101 K-Cubes in the order X,Y,Z, or auto. "
                                     "Each serial number is on the K-Cube's label.");
        portCombo_->addItem("auto");
        auto sns = listKinesisSerials(bpc);
        if (!bpc && sns.size() >= 2) {
            QStringList all;
            for (const auto& sn : sns) all << QString::fromStdString(sn);
            portCombo_->addItem(all.join(","));
        }
        for (const auto& sn : sns) portCombo_->addItem(QString::fromStdString(sn));
        if (current.isEmpty()) current = "auto";
    } else {
        portLabel_->setText("PORT");
        portCombo_->setToolTip("Serial port of the piezo controller. Refresh looks for ports again "
                               "(e.g. after plugging in the USB cable).");
        for (const auto& p : SerialPort::listPorts()) portCombo_->addItem(QString::fromStdString(p));
    }
    refreshPortsBtn_->setToolTip(kinesis ? "Look for Thorlabs controllers again" : "Look for serial ports again");
    portCombo_->setCurrentText(current);
}

void MainWindow::storeStageTarget() {
    s_.stageBackend = stageCombo_->currentData().toString().toStdString();
    std::string v = portCombo_->currentText().trimmed().toStdString();
    (isKinesis() ? s_.stageSerials : s_.stagePort) = v.empty() && isKinesis() ? "auto" : v;
}

// Where maps and time series are saved, in full view: every measurement gets
// its own new folder inside it.
QWidget* MainWindow::buildDataFolder() {
    auto* bar = new QFrame;
    bar->setObjectName("topBar");
    auto* h = new QHBoxLayout(bar);
    h->setContentsMargins(12, 4, 12, 4);
    h->setSpacing(6);
    folderEdit_ = new QLineEdit(QDir::toNativeSeparators(QString::fromStdString(s_.outputDir)));
    folderEdit_->setToolTip("Each map is saved in a new map_<date>_<time> folder and each time series in a "
                            "new series_<date>_<time> folder inside this folder.");
    browseBtn_ = button("Browse…");
    openBtn_ = button("Open");
    openBtn_->setToolTip("Open the folder of the last measurement");
    h->addWidget(named("DATA FOLDER", "axisName"));
    h->addWidget(folderEdit_, 1);
    h->addWidget(browseBtn_);
    h->addWidget(openBtn_);

    connect(folderEdit_, &QLineEdit::editingFinished, this,
            [this] { s_.outputDir = folderEdit_->text().trimmed().toStdString(); });
    connect(browseBtn_, &QPushButton::clicked, this, [this] {
        QString d = QFileDialog::getExistingDirectory(this, "Save measurements in", folderEdit_->text());
        if (d.isEmpty()) return;
        folderEdit_->setText(QDir::toNativeSeparators(d));
        s_.outputDir = d.toStdString();
        saveSettings();
    });
    connect(openBtn_, &QPushButton::clicked, this, [this] {
        std::string last = ctl_.snapshot().lastFolder;
        QString dir = QString::fromStdString(last.empty() ? s_.outputDir : last);
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });
    return bar;
}

QWidget* MainWindow::buildCcd() {
    tempPill_ = named("not connected", "pill");
    tempPill_->setStyleSheet(kPillOff);
    QGridLayout* g;
    ccdCard_ = card("CCD", g, tempPill_);

    targetTemp_ = ispin(-100, 20, int(s_.targetTempC), " °C");
    coolerBtn_ = button("Cooler");
    coolerBtn_->setCheckable(true);
    coolerBtn_->setToolTip("Switch the CCD cooler on or off");
    g->addWidget(fieldLabel("Set temp."), 0, 0);
    g->addWidget(targetTemp_, 0, 1);
    g->addWidget(coolerBtn_, 0, 2);

    exposure_ = spin(0.001, 600, 3, s_.exposureS, " s");
    emLabel_ = new QLabel("EM gain");
    emGain_ = ispin(0, 1000, s_.emGain);
    auto* expRow = new QHBoxLayout;
    expRow->addWidget(exposure_, 1);
    expRow->addSpacing(6);
    expRow->addWidget(emLabel_);
    expRow->addWidget(emGain_, 1);
    g->addWidget(fieldLabel("Exposure"), 1, 0);
    g->addLayout(expRow, 1, 1, 1, 2);

    bgBtn_ = button("Take");
    bgBtn_->setToolTip("Take a background frame. Block the laser first.");
    bgClearBtn_ = button("Clear");
    auto* bgRow = new QHBoxLayout;
    bgRow->addWidget(bgBtn_);
    bgRow->addWidget(bgClearBtn_);
    g->addWidget(fieldLabel("Background"), 2, 0);
    g->addLayout(bgRow, 2, 1, 1, 2);
    subtract_ = new QCheckBox("Subtract from spectra");
    subtract_->setChecked(true);
    g->addWidget(subtract_, 3, 1, 1, 2);

    liveBtn_ = button("Live");
    liveBtn_->setCheckable(true);
    liveBtn_->setMinimumHeight(30);
    liveBtn_->setToolTip("Continuous acquisition. Press again to stop.");
    g->addWidget(liveBtn_, 4, 0, 1, 3);
    g->setColumnStretch(1, 1);
    g->setColumnStretch(2, 1);

    connect(coolerBtn_, &QPushButton::clicked, this, [this](bool on) {
        s_.targetTempC = float(targetTemp_->value());
        ctl_.setCooler(on, s_.targetTempC);
    });
    connect(targetTemp_, &QSpinBox::valueChanged, this, [this](int v) {
        s_.targetTempC = float(v);
        if (coolerBtn_->isChecked()) ctl_.setCooler(true, s_.targetTempC);  // retarget while cooling
    });
    connect(exposure_, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        s_.exposureS = float(v);
        ctl_.setExposure(s_.exposureS);
        updateEstimates();
    });
    connect(emGain_, &QSpinBox::valueChanged, this, [this](int v) {
        s_.emGain = v;
        ctl_.setEmGain(v);
    });
    connect(bgBtn_, &QPushButton::clicked, this, [this] { ctl_.acquireBackground(); });
    connect(bgClearBtn_, &QPushButton::clicked, this, [this] { ctl_.clearBackground(); });
    connect(subtract_, &QCheckBox::toggled, this, [this](bool on) { ctl_.setSubtractBackground(on); });
    connect(liveBtn_, &QPushButton::clicked, this, [this](bool on) {
        if (on) ctl_.startLive();
        else ctl_.stop();
    });
    return ccdCard_;
}

// One thin row above the spectrum: the wavelength range that falls on the CCD
// (Lower edge / Center / Upper edge, as in the LabVIEW program), the laser
// wavelength, and whether the spectrum is shown in nm or Raman shift.
// Pixels are spread linearly from the lower to the upper edge. Changing the
// center shifts both edges; changing an edge moves the center.
QWidget* MainWindow::buildSpectrometer() {
    auto* bar = new QFrame;
    bar->setObjectName("topBar");
    auto* h = new QHBoxLayout(bar);
    h->setContentsMargins(12, 4, 12, 4);
    h->setSpacing(6);
    lowerEdge_ = spin(100, 2000, 3, s_.centerNm - s_.spanNm / 2, " nm");
    center_ = spin(100, 2000, 3, s_.centerNm, " nm");
    upperEdge_ = spin(100, 2000, 3, s_.centerNm + s_.spanNm / 2, " nm");
    laser_ = spin(100, 2000, 3, s_.laserNm, " nm");
    for (auto* s : {lowerEdge_, center_, upperEdge_, laser_}) s->setFixedWidth(96);
    h->addWidget(named("CCD RANGE", "axisName"));
    h->addWidget(new QLabel("Lower"));
    h->addWidget(lowerEdge_);
    h->addWidget(new QLabel("Center"));
    h->addWidget(center_);
    h->addWidget(new QLabel("Upper"));
    h->addWidget(upperEdge_);
    h->addSpacing(14);
    h->addWidget(new QLabel("Laser"));
    h->addWidget(laser_);
    h->addSpacing(14);
    // Two-button switch: the selected mode is filled blue.
    axisNm_ = button("nm", "segLeft");
    axisNm_->setToolTip("Show the spectrum against wavelength");
    axisRaman_ = button("Raman cm⁻¹", "segRight");
    axisRaman_->setToolTip("Show the spectrum against Raman shift from the laser line");
    auto* modes = new QButtonGroup(bar);
    for (auto* b : {axisNm_, axisRaman_}) {
        b->setCheckable(true);
        modes->addButton(b);
    }
    modes->setExclusive(true);
    (s_.axisRaman ? axisRaman_ : axisNm_)->setChecked(true);
    auto* seg = new QHBoxLayout;
    seg->setSpacing(0);
    seg->addWidget(axisNm_);
    seg->addWidget(axisRaman_);
    h->addLayout(seg);
    h->addSpacing(14);
    showBg_ = new QCheckBox("Background");
    showBg_->setChecked(s_.showBackground);
    showBg_->setToolTip("Also draw the stored background (raw counts, green)");
    h->addWidget(showBg_);
    h->addStretch();
    connect(showBg_, &QCheckBox::toggled, this, [this](bool on) {
        s_.showBackground = on;
        updateSpectrum(ctl_.snapshot(), true);
    });
    connect(axisRaman_, &QPushButton::toggled, this, [this](bool raman) {
        s_.axisRaman = raman;
        updateSpectrum(ctl_.snapshot(), true);
    });
    QFrame* c = bar;

    auto apply = [this] {
        s_.laserNm = laser_->value();
        QSignalBlocker b1(lowerEdge_), b2(center_), b3(upperEdge_);
        lowerEdge_->setValue(s_.centerNm - s_.spanNm / 2);
        center_->setValue(s_.centerNm);
        upperEdge_->setValue(s_.centerNm + s_.spanNm / 2);
        updateSpectrum(ctl_.snapshot(), true);
    };
    connect(center_, &QDoubleSpinBox::valueChanged, this, [this, apply](double v) {
        s_.centerNm = v;
        apply();
    });
    auto edgesChanged = [this, apply] {
        double lo = lowerEdge_->value(), hi = upperEdge_->value();
        if (hi > lo) {  // otherwise restore the previous edges
            s_.centerNm = (lo + hi) / 2;
            s_.spanNm = hi - lo;
        }
        apply();
    };
    connect(lowerEdge_, &QDoubleSpinBox::valueChanged, this, edgesChanged);
    connect(upperEdge_, &QDoubleSpinBox::valueChanged, this, edgesChanged);
    connect(laser_, &QDoubleSpinBox::valueChanged, this, apply);
    return c;
}

QWidget* MainWindow::buildStage() {
    QGridLayout* g;
    stageCard_ = card("Piezo Stage", g);

    // Live position readout. On an open-loop stage it is the commanded
    // position: nothing measures where the stage really is.
    posTitle_ = named("POSITION µm", "axisName");
    g->addWidget(posTitle_, 0, 0, 1, 3);
    auto readout = [](QLabel*& value) {
        value = named("–", "readout");
        value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        return value;
    };
    auto* pos = new QHBoxLayout;
    pos->addWidget(readout(posX_));
    pos->addWidget(readout(posY_));
    pos->addWidget(readout(posZ_));
    g->addLayout(pos, 1, 0, 1, 3);

    // Go to: only the axes that change are moved.
    gotoX_ = spin(0, s_.travelUm, 3, 0);
    gotoY_ = spin(0, s_.travelUm, 3, 0);
    gotoZ_ = spin(0, s_.travelUm, 3, 0);
    auto* goBtn = button("Go to", "primary");
    auto* goRow = new QHBoxLayout;
    goRow->addWidget(gotoX_);
    goRow->addWidget(gotoY_);
    goRow->addWidget(gotoZ_);
    goRow->addWidget(goBtn);
    g->addWidget(named("GO TO µm", "axisName"), 2, 0, 1, 3);
    g->addLayout(goRow, 3, 0, 1, 3);

    // Jog: XY cross pad, Z column, step sizes. Works during live view too.
    jogStep_ = spin(0.001, s_.travelUm, 3, 1.0, " µm");
    focusStep_ = spin(0.001, s_.travelUm, 3, 0.1, " µm");
    auto jog = [this](double ddx, double ddy) {
        Snapshot snap = ctl_.snapshot();
        double t = snap.stage.travelUm;
        ctl_.moveStage(std::clamp(snap.stageX + ddx * jogStep_->value(), 0.0, t),
                       std::clamp(snap.stageY + ddy * jogStep_->value(), 0.0, t));
    };
    auto focus = [this](double dir) {
        Snapshot snap = ctl_.snapshot();
        ctl_.moveFocus(std::clamp(snap.stageZ + dir * focusStep_->value(), 0.0, snap.stage.travelUm));
    };
    auto* up = padButton("▲", "Y +");
    auto* down = padButton("▼", "Y −");
    auto* leftB = padButton("◀", "X −");
    auto* rightB = padButton("▶", "X +");
    auto* zUp = padButton("+", "Z + (focus)");
    auto* zDown = padButton("−", "Z − (focus)");
    connect(up, &QPushButton::clicked, this, [jog] { jog(0, +1); });
    connect(down, &QPushButton::clicked, this, [jog] { jog(0, -1); });
    connect(leftB, &QPushButton::clicked, this, [jog] { jog(-1, 0); });
    connect(rightB, &QPushButton::clicked, this, [jog] { jog(+1, 0); });
    connect(zUp, &QPushButton::clicked, this, [focus] { focus(+1); });
    connect(zDown, &QPushButton::clicked, this, [focus] { focus(-1); });

    auto* pad = new QGridLayout;
    pad->setSpacing(3);
    pad->addWidget(up, 0, 1);
    pad->addWidget(leftB, 1, 0);
    pad->addWidget(named("XY", "axisName"), 1, 1, Qt::AlignCenter);
    pad->addWidget(rightB, 1, 2);
    pad->addWidget(down, 2, 1);
    pad->addWidget(zUp, 0, 4);
    pad->addWidget(named("Z", "axisName"), 1, 4, Qt::AlignCenter);
    pad->addWidget(zDown, 2, 4);
    pad->setColumnMinimumWidth(3, 10);

    auto* steps = new QGridLayout;
    steps->setVerticalSpacing(6);
    steps->addWidget(named("XY STEP", "axisName"), 0, 0);
    steps->addWidget(jogStep_, 1, 0);
    steps->addWidget(named("Z STEP", "axisName"), 2, 0);
    steps->addWidget(focusStep_, 3, 0);

    auto* jogRow = new QHBoxLayout;
    jogRow->addLayout(pad);
    jogRow->addSpacing(16);
    jogRow->addLayout(steps, 1);
    g->addLayout(jogRow, 4, 0, 1, 3);

    connect(goBtn, &QPushButton::clicked, this, [this] {
        Snapshot snap = ctl_.snapshot();
        if (gotoX_->value() != snap.stageX || gotoY_->value() != snap.stageY)
            ctl_.moveStage(gotoX_->value(), gotoY_->value());
        if (gotoZ_->value() != snap.stageZ) ctl_.moveFocus(gotoZ_->value());
    });
    gotoX_->setPrefix("X ");
    gotoY_->setPrefix("Y ");
    gotoZ_->setPrefix("Z ");
    return stageCard_;
}

// Mapping or Time series, chosen with the switch in the title. Both share
// one Start / STOP, progress bar and status line.
QWidget* MainWindow::buildMeasure() {
    modeMap_ = button("Mapping", "segLeft");
    modeSeries_ = button("Time series", "segRight");
    auto* modes = new QButtonGroup(this);
    auto* seg = new QWidget;
    auto* sl = new QHBoxLayout(seg);
    sl->setContentsMargins(0, 0, 0, 0);
    sl->setSpacing(0);
    for (auto* b : {modeMap_, modeSeries_}) {
        b->setCheckable(true);
        modes->addButton(b);
        sl->addWidget(b);
    }
    modes->setExclusive(true);
    QGridLayout* g;
    QFrame* c = card("Measure", g, seg);

    mapPage_ = buildMappingPage();
    seriesPage_ = buildSeriesPage();
    modeStack_ = new QStackedWidget;
    modeStack_->addWidget(mapPage_);
    modeStack_->addWidget(seriesPage_);
    g->addWidget(modeStack_, 0, 0);

    startBtn_ = button("Start", "start");
    startBtn_->setMinimumHeight(38);
    stopBtn_ = button("STOP", "stop");
    stopBtn_->setMinimumHeight(38);
    progress_ = new QProgressBar;
    progress_->setTextVisible(false);
    runStatus_ = named("", "hint");
    g->addWidget(startBtn_, 1, 0);
    g->addWidget(stopBtn_, 2, 0);
    g->addWidget(progress_, 3, 0);
    g->addWidget(runStatus_, 4, 0);

    auto showMode = [this](bool series) {
        s_.seriesMode = series;
        modeStack_->setCurrentWidget(series ? seriesPage_ : mapPage_);
        startBtn_->setText(series ? "Start time series" : "Start mapping");
    };
    (s_.seriesMode ? modeSeries_ : modeMap_)->setChecked(true);
    showMode(s_.seriesMode);
    connect(modeSeries_, &QPushButton::toggled, this, showMode);

    connect(startBtn_, &QPushButton::clicked, this, [this] {
        s_.outputDir = folderEdit_->text().trimmed().toStdString();
        if (s_.seriesMode) {
            saveSettings();
            ctl_.startTimeSeries(s_);
            return;
        }
        if (s_.x1 < s_.x0 || s_.y1 < s_.y0) {
            QMessageBox::warning(this, "Mapping", "Final must be larger than Initial.");
            return;
        }
        saveSettings();
        ctl_.startScan(s_);
    });
    connect(stopBtn_, &QPushButton::clicked, this, [this] { ctl_.stop(); });
    updateEstimates();
    return c;
}

QWidget* MainWindow::buildMappingPage() {
    auto* page = new QWidget;
    auto* g = new QGridLayout(page);
    g->setContentsMargins(0, 0, 0, 0);
    g->setHorizontalSpacing(6);
    g->setVerticalSpacing(6);
    x0_ = spin(0, s_.travelUm, 3, s_.x0);
    x1_ = spin(0, s_.travelUm, 3, s_.x1);
    dx_ = spin(0.001, s_.travelUm, 3, s_.dx);
    y0_ = spin(0, s_.travelUm, 3, s_.y0);
    y1_ = spin(0, s_.travelUm, 3, s_.y1);
    dy_ = spin(0.001, s_.travelUm, 3, s_.dy);
    const char* heads[] = {"INITIAL µm", "FINAL µm", "STEP µm"};
    for (int i = 0; i < 3; ++i) g->addWidget(named(heads[i], "axisName"), 0, i + 1, Qt::AlignCenter);
    g->addWidget(named("X", "axisName"), 1, 0);
    g->addWidget(x0_, 1, 1);
    g->addWidget(x1_, 1, 2);
    g->addWidget(dx_, 1, 3);
    g->addWidget(named("Y", "axisName"), 2, 0);
    g->addWidget(y0_, 2, 1);
    g->addWidget(y1_, 2, 2);
    g->addWidget(dy_, 2, 3);

    gridInfo_ = named("", "hint");
    settle_ = ispin(0, 10000, s_.settleMs, " ms");
    settle_->setFixedWidth(80);
    settle_->setToolTip("Wait after each stage move before the exposure starts.");
    auto* infoRow = new QHBoxLayout;
    infoRow->addWidget(gridInfo_, 1);
    infoRow->addWidget(new QLabel("Settle"));
    infoRow->addWidget(settle_);
    g->addLayout(infoRow, 3, 0, 1, 4);
    for (int col = 1; col <= 3; ++col) g->setColumnStretch(col, 1);

    auto gridChanged = [this] {
        s_.x0 = x0_->value(), s_.x1 = x1_->value(), s_.dx = dx_->value();
        s_.y0 = y0_->value(), s_.y1 = y1_->value(), s_.dy = dy_->value();
        s_.settleMs = settle_->value();
        updateEstimates();
    };
    for (auto* sb : {x0_, x1_, dx_, y0_, y1_, dy_}) connect(sb, &QDoubleSpinBox::valueChanged, this, gridChanged);
    connect(settle_, &QSpinBox::valueChanged, this, gridChanged);
    return page;
}

// Spectra at the current stage position; the stage does not move.
QWidget* MainWindow::buildSeriesPage() {
    auto* page = new QWidget;
    auto* g = new QGridLayout(page);
    g->setContentsMargins(0, 0, 0, 0);
    g->setHorizontalSpacing(6);
    g->setVerticalSpacing(6);
    seriesCount_ = ispin(1, 1000000, s_.seriesCount);
    seriesCount_->setToolTip("Number of spectra to take");
    seriesInterval_ = spin(0, 86400, 3, s_.seriesIntervalS, " s");
    seriesInterval_->setToolTip("Time from the start of one spectrum to the start of the next. "
                                "0 takes them back to back, as fast as the CCD allows.");
    g->addWidget(fieldLabel("Spectra"), 0, 0);
    g->addWidget(seriesCount_, 0, 1);
    g->addWidget(fieldLabel("Interval"), 1, 0);
    g->addWidget(seriesInterval_, 1, 1);
    g->addWidget(named("0 = back to back", "hint"), 1, 2);
    seriesInfo_ = named("", "hint");
    g->addWidget(seriesInfo_, 2, 0, 1, 3);
    g->setColumnStretch(1, 1);
    g->setColumnStretch(2, 1);

    connect(seriesCount_, &QSpinBox::valueChanged, this, [this](int v) {
        s_.seriesCount = v;
        updateEstimates();
    });
    connect(seriesInterval_, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        s_.seriesIntervalS = v;
        updateEstimates();
    });
    return page;
}

// The spectrum (nm or Raman shift), with the stored background on the same
// axes when "Background" is ticked.
QWidget* MainWindow::buildPlots() {
    specPlot_ = makePlot(specTitle_, "Spectrum");
    specPlot_->yAxis->setLabel("Counts");
    bgGraph_ = specPlot_->addGraph();
    bgGraph_->setPen(QPen(QColor(120, 220, 120), 1.0));
    specGraph_ = specPlot_->addGraph();  // added last so it is drawn on top
    specGraph_->setPen(QPen(QColor(255, 220, 60), 1.3));
    specPlot_->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);
    specPlot_->setToolTip("Drag to pan, mouse wheel to zoom, double-click to rescale.");
    connect(specPlot_, &QCustomPlot::mouseDoubleClick, this, [this] { updateSpectrum(ctl_.snapshot(), true); });

    auto* area = new QWidget;
    auto* l = new QVBoxLayout(area);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(6);
    l->addWidget(buildSpectrometer());
    l->addWidget(specPlot_, 1);
    return area;
}

static QString duration(double s) {
    if (s < 90) return QString("%1 s").arg(s, 0, 'f', s < 10 ? 1 : 0);
    if (s < 2 * 3600) return QString("%1 min").arg(s / 60, 0, 'f', 1);
    return QString("%1 h").arg(s / 3600, 0, 'f', 1);
}

void MainWindow::updateEstimates() {
    size_t nx = gridAxis(s_.x0, s_.x1, s_.dx).size(), ny = gridAxis(s_.y0, s_.y1, s_.dy).size();
    double minutes = double(nx * ny) * (s_.exposureS + s_.settleMs / 1000.0) / 60.0;
    gridInfo_->setText(QString("%1 × %2 = %3 points · ~%4 min")
                           .arg(nx).arg(ny).arg(nx * ny).arg(minutes, 0, 'f', 1));
    // A spectrum starts every interval, or right after the previous one if that takes longer.
    double total = (s_.seriesCount - 1) * std::max(s_.seriesIntervalS, double(s_.exposureS)) + s_.exposureS;
    seriesInfo_->setText(QString("~%1 in total · the stage does not move").arg(duration(total)));
}

void MainWindow::refresh() {
    Snapshot snap = ctl_.snapshot();
    if (closing_ && snap.activity == Activity::Closed) {
        if (refreshTimer_) refreshTimer_->stop();
        close();
        return;
    }
    updatePanels(snap);
    updateSpectrum(snap, false);
    showMessages();
    if (snap.checkGeneration != lastCheckGen_) {
        lastCheckGen_ = snap.checkGeneration;
        if (checkRequested_) showCheckResults(snap);
        checkRequested_ = false;
    }
}

void MainWindow::updatePanels(const Snapshot& snap) {
    bool idle = snap.activity == Activity::Idle && !closing_;
    bool live = snap.activity == Activity::Live, scanning = snap.activity == Activity::Scanning;
    bool series = snap.activity == Activity::TimeSeries, measuring = scanning || series;

    activityLabel_->setText(activityText(snap.activity));
    auto status = [](QLabel* l, bool ok, const QString& text) {
        l->setText(text);
        l->setObjectName("pill");
        l->setStyleSheet(ok ? kPillOk : kPillOff);
    };
    status(ccdStatus_, snap.cameraOpen,
           snap.cameraOpen ? "● " + QString::fromStdString(snap.camera.model) : "○ CCD not connected");
    // Not connected: say what Connect will use (chosen in the Connect window).
    QString target = stageCombo_->currentText();
    if (!isKinesis() && !portCombo_->currentText().isEmpty()) target += " on " + portCombo_->currentText();
    status(stageStatus_, snap.stageOpen,
           snap.stageOpen ? "● " + QString::fromStdString(snap.stage.model) : "○ " + target + " · not connected");
    // A connected device keeps its selection; Connect adds what is missing.
    bool editable = idle && !snap.stageOpen;
    stageCombo_->setEnabled(editable);
    portCombo_->setEnabled(editable);
    refreshPortsBtn_->setEnabled(editable);
    connectHint_->setText(snap.stageOpen ? "The stage is already connected; disconnect it to change these."
                                         : "Only devices that are not connected yet are connected. "
                                           "The choice is remembered for next time.");
    connectBtn_->setEnabled(idle && (!snap.cameraOpen || !snap.stageOpen));
    disconnectBtn_->setEnabled(!closing_ && (snap.cameraOpen || snap.stageOpen) &&
                               (snap.activity == Activity::Idle || live));
    checkAction_->setEnabled(idle);
    disconnectBtn_->setToolTip(scanning ? "Stop the map first"
                               : series ? "Stop the time series first"
                                        : "Release the CCD and the piezo stage");

    // CCD
    for (QWidget* w : ccdCard_->findChildren<QWidget*>())
        if (w != tempPill_) w->setEnabled(snap.cameraOpen && !closing_);
    if (snap.cameraOpen) {
        const char* state = snap.tempState == TempState::Stabilized ? "Stable"
                            : snap.tempState == TempState::Off      ? "Cooler off"
                            : snap.tempState == TempState::Drift    ? "Drifting"
                                                                     : "Cooling";
        tempPill_->setText(QString("%1 °C · %2").arg(snap.tempC, 0, 'f', 1).arg(state));
        tempPill_->setStyleSheet(snap.tempState == TempState::Stabilized ? kPillOk
                                 : snap.tempState == TempState::Off      ? kPillOff
                                                                          : kPillBusy);
        targetTemp_->setRange(snap.camera.tempMinC, snap.camera.tempMaxC);
        coolerBtn_->setChecked(snap.coolerOn);
        coolerBtn_->setText(snap.coolerOn ? "Cooler on" : "Cooler off");
        exposure_->setToolTip(QString("The CCD uses %1 s").arg(snap.actualExposureS, 0, 'f', 3));
    } else {
        tempPill_->setText("not connected");
        tempPill_->setStyleSheet(kPillOff);
    }
    emLabel_->setVisible(snap.camera.hasEM);
    emGain_->setVisible(snap.camera.hasEM);
    if (snap.camera.hasEM) emGain_->setRange(snap.camera.emGainMin, std::min(snap.camera.emGainMax, s_.emGainLimit));
    if (snap.cameraOpen) {
        bgBtn_->setEnabled(idle);
        bgClearBtn_->setEnabled(snap.hasBackground && !measuring);
        subtract_->setEnabled(!series);
        liveBtn_->setEnabled(idle || live);
        // Every spectrum of a time series is taken with the same settings.
        exposure_->setEnabled(!series);
        emGain_->setEnabled(!series);
    }
    liveBtn_->setChecked(live);
    liveBtn_->setText(live ? "Live  ■  stop" : "Live");

    // Piezo stage: manual moves when idle or live, never while measuring.
    bool canMove = snap.stageOpen && !closing_ && (snap.activity == Activity::Idle || live);
    for (QWidget* w : stageCard_->findChildren<QWidget*>()) w->setEnabled(canMove || w->objectName() == "readout");
    auto fmt = [&](const char* axis, double v) {
        return QString(axis) + "  " + (snap.stageOpen ? QString::number(v, 'f', 3) : QString("–"));
    };
    posX_->setText(fmt("X", snap.stageX));
    posY_->setText(fmt("Y", snap.stageY));
    posZ_->setText(fmt("Z", snap.stageZ));
    bool openLoop = snap.stageOpen && !snap.stage.closedLoop;
    posTitle_->setText(openLoop ? "SET POSITION µm · open loop, not measured" : "POSITION µm");
    posTitle_->setToolTip(openLoop ? "The MDT693B has no position sensor: this is where the stage was sent. "
                                     "Hysteresis and creep can leave it somewhat off."
                                   : "Position measured by the stage's strain gauges.");

    // Measurement
    modeMap_->setEnabled(!measuring);
    modeSeries_->setEnabled(!measuring);
    for (QWidget* w : {mapPage_, seriesPage_, (QWidget*)folderEdit_, (QWidget*)browseBtn_}) w->setEnabled(!measuring);
    startBtn_->setVisible(!measuring);
    startBtn_->setEnabled(idle && snap.cameraOpen && (s_.seriesMode || snap.stageOpen));
    startBtn_->setToolTip(!snap.cameraOpen                     ? "Connect the CCD first"
                          : !s_.seriesMode && !snap.stageOpen ? "Connect the piezo stage first"
                                                              : "");
    stopBtn_->setVisible(measuring);
    progress_->setVisible(measuring);
    runStatus_->setVisible(measuring);
    if (scanning) {
        progress_->setMaximum(int(std::max<size_t>(snap.grid.points(), 1)));
        progress_->setValue(int(snap.scanDone));
        runStatus_->setText(QString("Point %1 / %2  ·  X %3, Y %4 µm")
                                .arg(snap.scanDone).arg(snap.grid.points())
                                .arg(snap.stageX, 0, 'f', 3).arg(snap.stageY, 0, 'f', 3));
    } else if (series) {
        progress_->setMaximum(int(std::max<size_t>(snap.seriesTotal, 1)));
        progress_->setValue(int(snap.seriesDone));
        QString text = QString("Spectrum %1 / %2").arg(snap.seriesDone).arg(snap.seriesTotal);
        if (snap.seriesNextInS >= 1) text += QString("  ·  next in %1").arg(duration(snap.seriesNextInS));
        runStatus_->setText(text);
    }
}

void MainWindow::updateSpectrum(const Snapshot& snap, bool force) {
    if (force || snap.spectrumGeneration != lastSpectrumGen_) {
        lastSpectrumGen_ = snap.spectrumGeneration;
        SpectralAxis ax = makeAxis(int(snap.spectrum.size()), s_.centerNm, s_.spanNm, s_.laserNm);
        const auto& axis = s_.axisRaman ? ax.ramanCm1 : ax.wavelengthNm;
        specPlot_->xAxis->setLabel(s_.axisRaman ? "Raman shift (cm⁻¹)" : "Wavelength (nm)");
        specGraph_->setData(QVector<double>(axis.begin(), axis.end()),
                            QVector<double>(snap.spectrum.begin(), snap.spectrum.end()), true);
        specPlot_->rescaleAxes();
        specPlot_->replot(QCustomPlot::rpQueuedReplot);
    }
    if (force || snap.backgroundGeneration != lastBackgroundGen_) {
        lastBackgroundGen_ = snap.backgroundGeneration;
        if (s_.showBackground && !snap.background.empty()) {
            SpectralAxis ax = makeAxis(int(snap.background.size()), s_.centerNm, s_.spanNm, s_.laserNm);
            const auto& axis = s_.axisRaman ? ax.ramanCm1 : ax.wavelengthNm;
            bgGraph_->setData(QVector<double>(axis.begin(), axis.end()),
                              QVector<double>(snap.background.begin(), snap.background.end()), true);
        } else {
            bgGraph_->data()->clear();
        }
        specPlot_->rescaleAxes();
        specPlot_->replot(QCustomPlot::rpQueuedReplot);
    }
}

// Last log line in the status bar; errors also pop up once in a small window.
void MainWindow::showMessages() {
    for (const auto& l : Log::recent()) {
        if (l.seq <= lastLogSeq_) continue;
        lastLogSeq_ = l.seq;
        QString text = QString::fromStdString(l.text).section("  ", 2);  // drop the timestamp and level
        messageLabel_->setText(text);
        messageLabel_->setStyleSheet(l.level == Log::Level::Error  ? "color:#ff6b6b;"
                                     : l.level == Log::Level::Warn ? "color:#f5c451;"
                                                                   : "color:#9aa4b2;");
        if (l.level == Log::Level::Error && !closing_) {
            if (!errorBox_) {
                errorBox_ = new QDialog(this);
                errorBox_->setWindowTitle("Spectral Mapper");
                errorBox_->setModal(false);
                errorBox_->setMinimumWidth(420);
                auto* v = new QVBoxLayout(errorBox_);
                errorLabel_ = new QLabel;
                errorLabel_->setWordWrap(true);
                errorLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
                v->addWidget(errorLabel_);
                v->addSpacing(8);
                auto* buttons = new QHBoxLayout;
                auto* rep = button("Save support report…");
                auto* ok = button("OK", "primary");
                buttons->addStretch();
                buttons->addWidget(rep);
                buttons->addWidget(ok);
                v->addLayout(buttons);
                connect(rep, &QPushButton::clicked, this, &MainWindow::saveSupportReport);
                connect(ok, &QPushButton::clicked, errorBox_, &QDialog::hide);
            }
            errorLabel_->setText(text);
            errorBox_->show();
            errorBox_->raise();
        }
    }
}

// Result window of the hardware check: one row per step, then what to do.
void MainWindow::showCheckResults(const Snapshot& snap) {
    auto* dlg = new QDialog(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle("Hardware check");
    dlg->setMinimumWidth(620);
    auto* v = new QVBoxLayout(dlg);
    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(8);
    int fails = 0, row = 0;
    for (const auto& item : snap.check) {
        const char* text = item.status == CheckItem::Ok ? "OK" : item.status == CheckItem::Warn ? "WARN" : "FAIL";
        auto* pill = named(text, "pill");
        pill->setAlignment(Qt::AlignCenter);
        pill->setFixedWidth(52);
        pill->setStyleSheet(item.status == CheckItem::Ok     ? kPillOk
                            : item.status == CheckItem::Warn ? kPillBusy
                                                             : "background:#4a1c1c; color:#ff8a8a;");
        auto* name = new QLabel(QString::fromStdString(item.name));
        name->setStyleSheet("font-weight:600;");
        auto* detail = named(QString::fromStdString(item.detail), "hint");
        detail->setWordWrap(true);
        detail->setTextInteractionFlags(Qt::TextSelectableByMouse);
        grid->addWidget(pill, row, 0, Qt::AlignTop);
        grid->addWidget(name, row, 1, Qt::AlignTop);
        grid->addWidget(detail, row, 2);
        ++row;
        fails += item.status != CheckItem::Ok;
    }
    grid->setColumnStretch(2, 1);
    v->addLayout(grid);

    QString advice = fails == 0 ? "Everything works."
                                : "Something needs attention. The messages above say what failed; the "
                                  "troubleshooting guide lists what to do. If it cannot be fixed on site, "
                                  "save a support report and send it";
    if (fails && !s_.supportContact.empty()) advice += " to " + QString::fromStdString(s_.supportContact);
    if (fails) advice += ".";
    auto* adv = new QLabel(advice);
    adv->setWordWrap(true);
    v->addSpacing(8);
    v->addWidget(adv);

    auto* buttons = new QHBoxLayout;
    auto* save = button("Save support report…", fails ? "primary" : nullptr);
    auto* close = button("Close");
    buttons->addStretch();
    buttons->addWidget(save);
    buttons->addWidget(close);
    v->addLayout(buttons);
    connect(save, &QPushButton::clicked, this, &MainWindow::saveSupportReport);
    connect(close, &QPushButton::clicked, dlg, &QDialog::close);
    dlg->show();
}

// Everything needed to diagnose a problem without access to the lab, as one
// plain-text file: versions, settings, hardware check, device facts including
// raw serial traffic, serial ports, and the end of the log file.
QString MainWindow::buildReport(const Snapshot& snap) {
    QString r;
    QTextStream out(&r);
    auto section = [&](const QString& title) { out << "\n==== " << title << " ====\n"; };
    out << "Spectral Mapper support report\n"
        << "Program version : " << APP_VERSION << "\n"
        << "Created         : " << QDateTime::currentDateTime().toString(Qt::ISODate) << "\n"
        << "Computer        : " << QSysInfo::prettyProductName() << " (" << QSysInfo::currentCpuArchitecture()
        << "), Qt " << qVersion() << "\n";

    section("Status");
    out << "Activity        : " << activityText(snap.activity) << "\n"
        << "CCD             : " << (snap.cameraOpen ? QString::fromStdString(snap.camera.model) : "not connected") << "\n"
        << "CCD temperature : " << snap.tempC << " C, cooler " << (snap.coolerOn ? "on" : "off") << "\n"
        << "Piezo stage     : " << (snap.stageOpen ? QString::fromStdString(snap.stage.model) : "not connected") << "\n"
        << "Stage position  : X " << snap.stageX << "  Y " << snap.stageY << "  Z " << snap.stageZ << " um\n"
        << "Last map        : " << QString::fromStdString(snap.scanFolder) << " (" << snap.scanDone << " of "
        << snap.grid.points() << " points)\n";

    section("Hardware check");
    if (snap.check.empty()) out << "(not run in this session; press Hardware check, then save the report again)\n";
    for (const auto& i : snap.check)
        out << (i.status == CheckItem::Ok ? "OK   " : i.status == CheckItem::Warn ? "WARN " : "FAIL ")
            << QString::fromStdString(i.name) << ": " << QString::fromStdString(i.detail) << "\n";

    auto facts = [&](const DeviceFacts& f) {
        if (f.empty()) out << "(no data; run Hardware check)\n";
        for (const auto& [k, val] : f) out << QString::fromStdString(k) << " = " << QString::fromStdString(val) << "\n";
    };
    section("CCD details");
    facts(snap.cameraFacts);
    section("Piezo stage details");
    facts(snap.stageFacts);

    section("Serial ports on this computer");
    for (const auto& p : SerialPort::listPorts()) out << QString::fromStdString(p) << "\n";

    section("Settings (mapping.ini)");
    QFile ini(settingsPath_);
    if (ini.open(QIODevice::ReadOnly | QIODevice::Text)) out << ini.readAll();

    section("Log (last 1000 lines of mapping_log.txt)");
    QFile log(QFileInfo(settingsPath_).dir().filePath("mapping_log.txt"));
    if (log.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QStringList lines = QString::fromUtf8(log.readAll()).split('\n');
        out << lines.mid(std::max<qsizetype>(0, lines.size() - 1000)).join('\n');
    }
    return r;
}

void MainWindow::saveSupportReport() {
    QString name = QString("SpectralMapper-report-%1.txt").arg(QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss"));
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    QString path = QFileDialog::getSaveFileName(this, "Save support report", QDir(dir).filePath(name),
                                                "Text files (*.txt)");
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text) || f.write(buildReport(ctl_.snapshot()).toUtf8()) < 0) {
        QMessageBox::warning(this, "Support report", "Could not write " + path);
        return;
    }
    f.close();
    Log::info("Support report saved: " + path.toStdString());
    QString to = s_.supportContact.empty() ? QString("the person who maintains this program")
                                           : QString::fromStdString(s_.supportContact);
    QMessageBox::information(this, "Support report",
                             QString("The report was saved as\n%1\n\nPlease e-mail this file to %2.")
                                 .arg(QDir::toNativeSeparators(path), to));
}

void MainWindow::saveSettings() {
    if (!s_.save(settingsPath_.toStdString())) Log::warn("Could not save settings to " + settingsPath_.toStdString());
}

void MainWindow::closeEvent(QCloseEvent* e) {
    if (ctl_.snapshot().activity == Activity::Closed) {
        if (refreshTimer_) refreshTimer_->stop();
        e->accept();
        return;
    }
    e->ignore();
    if (closing_) return;
    closing_ = true;
    if (errorBox_) errorBox_->hide();
    saveSettings();
    ctl_.shutdown(s_.shutdownWarmTempC);
}
