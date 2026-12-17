#pragma once
#include <QMainWindow>

#include "Controller.h"
#include "Settings.h"

class QCheckBox;
class QComboBox;
class QDialog;
class QDoubleSpinBox;
class QFrame;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QStackedWidget;
class QTimer;
class QAction;
class QCustomPlot;
class QCPGraph;
class QCPTextElement;

// The single window. Top: connection status and Connect, then the data
// folder. Left: CCD, piezo stage and the measurement card (Mapping or Time
// series). Right: the spectrum. Connect opens a small window with the stage
// type and port; the hardware check and support report are in the Support menu. All
// hardware work happens in Controller's thread; a timer copies its snapshot
// into the widgets.
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(Controller& c, Settings& s, QString settingsPath);

protected:
    void closeEvent(QCloseEvent* e) override;

private:
    QWidget* buildTopBar();
    void buildConnectDialog();
    QWidget* buildDataFolder();
    QWidget* buildCcd();
    QWidget* buildSpectrometer();
    QWidget* buildStage();
    QWidget* buildMeasure();
    QWidget* buildMappingPage();
    QWidget* buildSeriesPage();
    QWidget* buildPlots();

    void refresh();
    void updatePanels(const Snapshot& snap);
    void updateSpectrum(const Snapshot& snap, bool force);
    void updateEstimates();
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
    QPushButton *connectBtn_, *disconnectBtn_, *supportBtn_;
    QAction* checkAction_;
    QLabel *ccdStatus_, *stageStatus_;
    // Connect window: stage type and port / serial numbers
    QDialog* connectDlg_;
    QComboBox *stageCombo_, *portCombo_;
    QPushButton* refreshPortsBtn_;
    QLabel *portLabel_, *connectHint_;
    // Data folder
    QLineEdit* folderEdit_;
    QPushButton *browseBtn_, *openBtn_;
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
    QLabel *posTitle_, *posX_, *posY_, *posZ_;
    QDoubleSpinBox *gotoX_, *gotoY_, *gotoZ_, *jogStep_, *focusStep_;
    // Measurement: Mapping or Time series, one Start / Stop for both
    QPushButton *modeMap_, *modeSeries_;
    QStackedWidget* modeStack_;
    QWidget *mapPage_, *seriesPage_;
    QDoubleSpinBox *x0_, *x1_, *dx_, *y0_, *y1_, *dy_;
    QSpinBox* settle_;
    QLabel* gridInfo_;
    QSpinBox* seriesCount_;
    QDoubleSpinBox* seriesInterval_;
    QLabel* seriesInfo_;
    QPushButton *startBtn_, *stopBtn_;
    QProgressBar* progress_;
    QLabel* runStatus_;  // "Point k / N" or "Spectrum k / N" while measuring
    // Plot
    QCustomPlot* specPlot_;
    QPushButton *axisNm_, *axisRaman_;  // spectrum x axis mode switch
    QCheckBox* showBg_;
    QCPGraph *specGraph_, *bgGraph_;
    QCPTextElement* specTitle_;
    // Status bar
    QLabel *activityLabel_, *messageLabel_;
    QDialog* errorBox_ = nullptr;
    QLabel* errorLabel_ = nullptr;
    QTimer* refreshTimer_ = nullptr;

    unsigned lastSpectrumGen_ = ~0u, lastBackgroundGen_ = ~0u, lastCheckGen_ = 0;
    bool checkRequested_ = false;  // show the results window when the check finishes
    unsigned long lastLogSeq_ = 0;
    bool closing_ = false;
};
