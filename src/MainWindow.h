#pragma once
#include <QMainWindow>

#include "Controller.h"
#include "Settings.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFrame;
class QLabel;
class QLineEdit;
class QMessageBox;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QCustomPlot;
class QCPGraph;
class QCPTextElement;

// The single window. Top: device choice and Connect. Left: CCD,
// piezo stage and mapping cards. Right: the spectrum (large) and the stored
// background below it. All hardware work happens in Controller's thread; a timer
// copies its snapshot into the widgets.
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(Controller& c, Settings& s, QString settingsPath);

protected:
    void closeEvent(QCloseEvent* e) override;

private:
    QWidget* buildTopBar();
    QWidget* buildCcd();
    QWidget* buildSpectrometer();
    QWidget* buildStage();
    QWidget* buildMapping();
    QWidget* buildPlots();

    void refresh();
    void updatePanels(const Snapshot& snap);
    void updateSpectrum(const Snapshot& snap, bool force);
    void updateGridInfo();
    void showMessages();
    void showCheckResults(const Snapshot& snap);
    void saveSupportReport();
    QString buildReport(const Snapshot& snap);
    void saveSettings();
    bool isKinesis() const;
    void refreshStageTargets(bool typeChanged);
    void storeStageTarget();

    Controller& ctl_;
    Settings& s_;
    QString settingsPath_;

    // Top bar
    QComboBox *stageCombo_, *portCombo_;
    QPushButton *connectBtn_, *disconnectBtn_, *refreshPortsBtn_, *checkBtn_, *reportBtn_;
    QLabel* portLabel_;
    QLabel *ccdStatus_, *stageStatus_;
    // CCD
    QFrame* ccdCard_;
    QLabel *tempPill_, *emLabel_;
    QSpinBox *targetTemp_, *emGain_;
    QPushButton *coolerBtn_, *bgBtn_, *bgClearBtn_, *liveBtn_;
    QDoubleSpinBox* exposure_;
    QCheckBox* subtract_;
    // Spectrometer
    QDoubleSpinBox *lowerEdge_, *center_, *upperEdge_, *laser_;
    // Piezo stage
    QFrame* stageCard_;
    QLabel *posX_, *posY_, *posZ_;
    QDoubleSpinBox *gotoX_, *gotoY_, *gotoZ_, *jogStep_, *focusStep_;
    // Mapping
    QFrame* mapCard_;
    QDoubleSpinBox *x0_, *x1_, *dx_, *y0_, *y1_, *dy_;
    QSpinBox* settle_;
    QLabel* gridInfo_;
    QLineEdit* folderEdit_;
    QPushButton *browseBtn_, *openBtn_, *startBtn_, *stopBtn_;
    QProgressBar* progress_;
    QLabel* mapStatus_;  // "Point k / N · X, Y" while mapping
    // Plots
    QCustomPlot *specPlot_, *bgPlot_;
    QPushButton *axisNm_, *axisRaman_;  // spectrum x axis mode switch
    QCPGraph *specGraph_, *bgGraph_;
    QCPTextElement* specTitle_;
    // Status bar
    QLabel *activityLabel_, *messageLabel_;
    QMessageBox* errorBox_ = nullptr;
    QMessageBox* warmBox_ = nullptr;  // shown while the CCD warms up before a disconnect

    unsigned lastSpectrumGen_ = ~0u, lastBackgroundGen_ = ~0u, lastCheckGen_ = 0;
    bool checkRequested_ = false;  // show the results window when the check finishes
    unsigned long lastLogSeq_ = 0;
    bool closing_ = false;
};
