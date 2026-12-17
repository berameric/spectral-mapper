#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Devices.h"
#include "Settings.h"

enum class Activity { Idle, Busy, Live, Scanning, TimeSeries, WarmingUp, Closed };

// One line of the hardware check.
struct CheckItem {
    enum Status { Ok, Warn, Fail } status;
    std::string name, detail;
};

struct ScanGrid {
    std::vector<double> xs, ys;
    size_t points() const { return xs.size() * ys.size(); }
};
// Inclusive grid from start to end; an end that is not on a step is dropped.
std::vector<double> gridAxis(double start, double end, double step);

// What the UI draws each frame; copied out of the controller under a lock.
struct Snapshot {
    Activity activity = Activity::Idle;
    bool cameraOpen = false, stageOpen = false;
    CameraInfo camera;
    StageInfo stage;
    bool coolerOn = false;
    float tempC = 0;
    TempState tempState = TempState::Off;
    float actualExposureS = 0;
    double stageX = 0, stageY = 0, stageZ = 0;

    std::vector<double> spectrum;   // latest frame, background already subtracted if enabled
    unsigned spectrumGeneration = 0;  // changes whenever `spectrum` changes
    bool hasBackground = false;
    std::vector<double> background;   // stored dark/background frame, raw counts
    unsigned backgroundGeneration = 0;

    ScanGrid grid;
    size_t scanDone = 0;
    std::string scanFolder;
    unsigned scanGeneration = 0;    // changes whenever a new map point arrives

    // Time series: spectra taken so far, spectra asked for, seconds until the next one.
    size_t seriesDone = 0, seriesTotal = 0;
    double seriesNextInS = 0;
    std::string seriesFolder;
    std::string lastFolder;  // folder of the last map or time series

    std::vector<CheckItem> check;   // last hardware check
    DeviceFacts cameraFacts, stageFacts;
    unsigned checkGeneration = 0;
};

// Owns the devices and runs every hardware call on one worker thread,
// so the window never freezes and Stop always works.
class Controller {
public:
    Controller();
    ~Controller();

    Snapshot snapshot();

    void connect(const Settings& s);
    void runHardwareCheck(const Settings& s);
    void setCooler(bool on, float targetC);
    void setExposure(float seconds);
    void setEmGain(int gain);
    void acquireBackground();
    void clearBackground();
    void setSubtractBackground(bool on) { subtract_ = on; }
    void startLive();
    // Also works during live view; a newer target replaces one not yet reached.
    void moveStage(double x, double y);
    void moveFocus(double z);
    void startScan(const Settings& s);
    // s.seriesCount spectra at the current stage position, one every
    // s.seriesIntervalS seconds (0 = back to back). Needs only the CCD.
    void startTimeSeries(const Settings& s);
    void stop() { stop_ = true; }
    // Turns the cooler off, waits until the CCD is warmer than warmC, then
    // releases the CCD and the stage. The program can connect again afterwards.
    void disconnect(float warmC);
    // Same, for program exit: snapshot().activity becomes Closed when done.
    void shutdown(float warmC);
    // Skips the rest of the warm-up wait of disconnect() / shutdown().
    void forceClose();

private:
    void post(std::function<void()> job);
    void run();
    void pollTemperature();
    void pollStage();
    std::pair<std::string, std::string> connectMissing(const Settings& s);
    void releaseAll(float warmC);
    void cameraLost(const std::string& why);
    void stageLost(const std::string& why);
    bool hasPending() const;
    void applyPending();
    std::vector<double> acquireOne();
    void scanJob(Settings s, ScanGrid grid, std::string folder);
    void seriesJob(Settings s, std::string folder);
    void setActivity(Activity a);

    std::unique_ptr<Camera> camera_;
    std::unique_ptr<Stage> stage_;
    int cameraFailures_ = 0, stageFailures_ = 0;  // consecutive failed polls (worker thread only)

    std::mutex mutex_;  // guards snap_ and the pending move target
    Snapshot snap_;

    std::atomic<bool> stop_{false}, subtract_{true}, quit_{false};
    std::atomic<float> pendingExposure_{-1.0f};  // <0: nothing pending
    std::atomic<int> pendingGain_{-1};
    std::atomic<bool> pendingMove_{false}, pendingFocus_{false};
    double pendingX_ = 0, pendingY_ = 0, pendingZ_ = 0;  // guarded by mutex_
    std::mutex queueMutex_;
    std::condition_variable queueCv_;
    std::deque<std::function<void()>> queue_;
    std::thread worker_;
};
