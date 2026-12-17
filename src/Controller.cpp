#include "Controller.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>

#include "Log.h"
#include "SpectrumFile.h"

namespace fs = std::filesystem;
using namespace std::chrono_literals;

// Fixed-point text for messages, e.g. num(10.5) == "10.500".
static std::string num(double v, int decimals = 3) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.*f", decimals, v);
    return buf;
}

// "<outputDir>/<prefix><date>_<time>", e.g. data/map_20261217_140234.
static std::string stampedFolder(const std::string& outputDir, const char* prefix) {
    std::time_t t = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y%m%d_%H%M%S", std::localtime(&t));
    return (fs::path(outputDir) / (prefix + std::string(stamp))).string();
}

// Creates the folder, adding _#2, _#3 ... so two measurements never share one.
static std::string createFolder(std::string folder) {
    for (int n = 2; fs::exists(folder); ++n)
        folder = folder.substr(0, folder.find("_#")) + "_#" + std::to_string(n);
    fs::create_directories(folder);
    return folder;
}

// Local wall-clock time with milliseconds, e.g. "2026-12-17 14:02:34.125".
static std::string wallClock() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    int ms = int(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000);
    char buf[48];
    size_t n = std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    std::snprintf(buf + n, sizeof buf - n, ".%03d", ms);
    return buf;
}

std::vector<double> gridAxis(double start, double end, double step) {
    std::vector<double> v;
    if (step <= 0) return {start};
    int n = int(std::floor((end - start) / step + 1e-9)) + 1;
    // start + i * step can land a hair past `end` (0.3 + 197 * 0.1 = 20.000000000000004),
    // which would put the last point outside the stage travel.
    for (int i = 0; i < std::max(n, 1); ++i) v.push_back(end >= start ? std::min(start + i * step, end) : start);
    return v;
}

Controller::Controller() : worker_([this] { run(); }) {}

Controller::~Controller() {
    quit_ = true;
    stop_ = true;
    queueCv_.notify_all();
    worker_.join();
}

Snapshot Controller::snapshot() {
    std::lock_guard<std::mutex> lock(mutex_);
    return snap_;
}

void Controller::post(std::function<void()> job) {
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        queue_.push_back(std::move(job));
    }
    queueCv_.notify_one();
}

void Controller::setActivity(Activity a) {
    std::lock_guard<std::mutex> lock(mutex_);
    snap_.activity = a;
}

void Controller::run() {
    auto nextTemp = std::chrono::steady_clock::now();
    auto nextStage = nextTemp;
    while (!quit_) {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            queueCv_.wait_until(lock, std::min(nextTemp, nextStage),
                                [this] { return quit_ || !queue_.empty() || hasPending(); });
            if (quit_) break;
            if (!queue_.empty()) {
                job = std::move(queue_.front());
                queue_.pop_front();
            }
        }
        if (job) {
            stop_ = false;
            try {
                job();
            } catch (const Aborted&) {
                Log::info("Stopped.");
            } catch (const std::exception& e) {
                Log::error(e.what());
            }
            stop_ = false;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (snap_.activity != Activity::Closed) snap_.activity = Activity::Idle;
            }
        }
        try {
            stop_ = false;
            applyPending();
        } catch (const std::exception& e) {
            Log::error(e.what());
        }
        auto now = std::chrono::steady_clock::now();
        if (now >= nextTemp) {
            pollTemperature();
            nextTemp = now + 1s;
        }
        if (now >= nextStage) {
            pollStage();
            nextStage = now + 500ms;
        }
    }
    // Program exit without a proper shutdown: still release the hardware.
    try {
        if (camera_) camera_->close();
    } catch (...) {
    }
    try {
        if (stage_) stage_->close();
    } catch (...) {
    }
}

// Background polls. One failed read can be a glitch; several in a row mean
// the device is gone (cable, power), so it is released and shown as
// disconnected with a single clear message instead of a warning every second.
constexpr int kFailuresBeforeLost = 3;

void Controller::pollTemperature() {
    if (!camera_) return;
    try {
        TempState st;
        float t = camera_->readTemp(st);
        cameraFailures_ = 0;
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.tempC = t;
        snap_.tempState = st;
    } catch (const std::exception& e) {
        if (++cameraFailures_ == 1) Log::warn(std::string("CCD: ") + e.what());
        if (cameraFailures_ >= kFailuresBeforeLost) cameraLost(e.what());
    }
}

void Controller::pollStage() {
    if (!stage_) return;
    try {
        double x, y, z;
        stage_->readPosition(x, y, z);
        stageFailures_ = 0;
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.stageX = x;
        snap_.stageY = y;
        snap_.stageZ = z;
    } catch (const std::exception& e) {
        if (++stageFailures_ == 1) Log::warn(std::string("Piezo stage: ") + e.what());
        if (stageFailures_ >= kFailuresBeforeLost) stageLost(e.what());
    }
}

void Controller::cameraLost(const std::string& why) {
    Log::error("Lost connection to the CCD (" + why +
               "). Check the USB cable and that the CCD is powered, then press Connect.");
    try {
        camera_->close();
    } catch (...) {
    }
    camera_.reset();
    cameraFailures_ = 0;
    std::lock_guard<std::mutex> lock(mutex_);
    snap_.cameraOpen = false;
    snap_.coolerOn = false;
    snap_.tempState = TempState::Off;
}

void Controller::stageLost(const std::string& why) {
    Log::error("Lost connection to the piezo controller (" + why +
               "). Check the USB cable and that the controller is switched on, then press Connect.");
    try {
        stage_->close();
    } catch (...) {
    }
    stage_.reset();
    stageFailures_ = 0;
    std::lock_guard<std::mutex> lock(mutex_);
    snap_.stageOpen = false;
}

// Connects whatever is not connected yet; a device that is already connected
// is left alone (never restarted while the CCD is cold).
void Controller::connect(const Settings& s) {
    post([this, s] {
        setActivity(Activity::Busy);
        connectMissing(s);
    });
}

// Returns the error text for each device that failed to connect ("" = fine).
std::pair<std::string, std::string> Controller::connectMissing(const Settings& s) {
    std::string camErr, stageErr;
    if (!camera_) try {
        auto cam = s.cameraBackend == "andor" ? makeAndorCamera(s) : makeSimCamera();
        CameraInfo info = cam->open();
        float exp = cam->setExposure(s.exposureS);
        if (info.hasEM) cam->setEmGain(std::clamp(s.emGain, info.emGainMin, std::min(info.emGainMax, s.emGainLimit)));
        camera_ = std::move(cam);
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.cameraOpen = true;
        snap_.camera = info;
        snap_.actualExposureS = exp;
        Log::info("CCD connected: " + info.model + ", " + std::to_string(info.pixels) + " px" +
                  (info.hasEM ? ", EMCCD" : ""));
    } catch (const std::exception& e) {
        camErr = e.what();
        Log::error(std::string("CCD: ") + e.what());
    }

    if (!stage_) try {
        auto st = s.stageBackend == "kpc101"   ? makeKinesisStage(s, false)
                  : s.stageBackend == "bpc303" ? makeKinesisStage(s, true)
                  : s.stageBackend == "sim"    ? makeSimStage(s)
                                               : makeMdt693bStage(s);
        StageInfo info = st->open();
        stage_ = std::move(st);
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.stageOpen = true;
        snap_.stage = info;
        Log::info("Piezo stage connected: " + info.model);
    } catch (const std::exception& e) {
        stageErr = e.what();
        Log::error(std::string("Piezo stage: ") + e.what());
    }
    return {camErr, stageErr};
}

// Step-by-step check of both devices for the operator and for the support
// report. Connects what is missing, takes one short test frame and moves the
// stage 0.5 um in X and back. Every step is recorded, failures do not stop it.
void Controller::runHardwareCheck(const Settings& s) {
    post([this, s] {
        setActivity(Activity::Busy);
        std::vector<CheckItem> items;
        auto add = [&](CheckItem::Status st, const std::string& name, const std::string& detail) {
            items.push_back({st, name, detail});
        };
        auto [camErr, stageErr] = connectMissing(s);
        DeviceFacts camFacts, stageFacts;

        // CCD
        if (!camera_) {
            add(CheckItem::Fail, "CCD connection", camErr.empty() ? "not connected" : camErr);
        } else {
            CameraInfo ci = snapshot().camera;
            add(CheckItem::Ok, "CCD connection",
                ci.model + ", " + std::to_string(ci.pixels) + " px" + (ci.hasEM ? ", EM amplifier" : ""));
            try {
                TempState st;
                float t = camera_->readTemp(st);
                add(CheckItem::Ok, "CCD temperature", std::to_string(int(std::lround(t))) + " C");
            } catch (const std::exception& e) {
                add(CheckItem::Fail, "CCD temperature", e.what());
            }
            try {
                camera_->setExposure(0.1f);
                std::vector<double> frame = camera_->acquire(stop_);
                camera_->setExposure(s.exposureS);
                auto [lo, hi] = std::minmax_element(frame.begin(), frame.end());
                std::string stats = std::to_string(frame.size()) + " px, counts " + std::to_string(long(*lo)) +
                                    " .. " + std::to_string(long(*hi));
                if (int(frame.size()) != ci.pixels)
                    add(CheckItem::Fail, "CCD test frame (0.1 s)", "wrong length: " + stats);
                else if (*hi == *lo)
                    add(CheckItem::Warn, "CCD test frame (0.1 s)",
                        stats + ". All pixels equal: shutter closed or no signal?");
                else if (*hi >= 65000)
                    add(CheckItem::Warn, "CCD test frame (0.1 s)", stats + ". Saturated: too much light?");
                else
                    add(CheckItem::Ok, "CCD test frame (0.1 s)", stats);
                std::lock_guard<std::mutex> lock(mutex_);
                snap_.spectrum = frame;
                ++snap_.spectrumGeneration;
            } catch (const std::exception& e) {
                add(CheckItem::Fail, "CCD test frame (0.1 s)", e.what());
            }
            try {
                camFacts = camera_->describe();
            } catch (const std::exception& e) {
                camFacts = {{"error", e.what()}};
            }
        }

        // Piezo stage
        if (!stage_) {
            add(CheckItem::Fail, "Piezo stage connection", stageErr.empty() ? "not connected" : stageErr);
        } else {
            StageInfo si = snapshot().stage;
            add(CheckItem::Ok, "Piezo stage connection", si.model);
            try {
                double x, y, z;
                stage_->readPosition(x, y, z);
                add(CheckItem::Ok, "Piezo stage position", "X " + num(x) + ", Y " + num(y) + ", Z " + num(z) + " um");
                double target = x + 0.5 <= si.travelUm ? x + 0.5 : x - 0.5;
                stage_->moveTo(target, y, stop_);
                double x2, y2, z2;
                stage_->readPosition(x2, y2, z2);
                stage_->moveTo(x, y, stop_);
                std::string d = "moved X to " + num(target) + " um, read back " + num(x2) + " um";
                if (std::fabs(x2 - target) < 0.05) add(CheckItem::Ok, "Piezo stage move test (0.5 um)", d);
                else add(CheckItem::Fail, "Piezo stage move test (0.5 um)", d + ". The stage did not follow.");
                pollStage();
            } catch (const std::exception& e) {
                add(CheckItem::Fail, "Piezo stage move test (0.5 um)", e.what());
            }
            try {
                stageFacts = stage_->describe();
            } catch (const std::exception& e) {
                stageFacts = {{"error", e.what()}};
            }
        }

        int bad = 0, warn = 0;
        for (const auto& i : items) bad += i.status == CheckItem::Fail, warn += i.status == CheckItem::Warn;
        Log::info("Hardware check: " + std::to_string(items.size() - bad - warn) + " ok, " + std::to_string(warn) +
                  " warnings, " + std::to_string(bad) + " failed");
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.check = std::move(items);
        snap_.cameraFacts = std::move(camFacts);
        snap_.stageFacts = std::move(stageFacts);
        ++snap_.checkGeneration;
    });
}

void Controller::setCooler(bool on, float targetC) {
    post([this, on, targetC] {
        if (!camera_) throw DeviceError("Camera is not connected");
        camera_->setTargetTemp(int(std::lround(targetC)));
        camera_->setCooler(on);
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.coolerOn = on;
        Log::info(on ? "Cooler on, target " + std::to_string(int(targetC)) + " C" : "Cooler off");
    });
}

// Exposure and gain are applied between frames, so they also take effect
// while live view or a scan is running.
void Controller::setExposure(float seconds) {
    pendingExposure_ = seconds;
    queueCv_.notify_one();
}

void Controller::setEmGain(int gain) {
    pendingGain_ = gain;
    queueCv_.notify_one();
}

bool Controller::hasPending() const {
    return pendingExposure_ > 0 || pendingGain_ >= 0 || pendingMove_ || pendingFocus_;
}

void Controller::applyPending() {
    if (pendingFocus_.exchange(false) && stage_) {
        double z;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            z = pendingZ_;
        }
        stage_->moveZ(z, stop_);
        pollStage();
    }
    if (pendingMove_.exchange(false) && stage_) {
        double x, y;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            x = pendingX_;
            y = pendingY_;
        }
        stage_->moveTo(x, y, stop_);
        pollStage();
    }
    if (!camera_) return;
    float exp = pendingExposure_.exchange(-1.0f);
    if (exp > 0) {
        float actual = camera_->setExposure(exp);
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.actualExposureS = actual;
    }
    int gain = pendingGain_.exchange(-1);
    if (gain >= 0) camera_->setEmGain(gain);
}

std::vector<double> Controller::acquireOne() {
    if (!camera_) throw DeviceError("Camera is not connected");
    applyPending();
    std::vector<double> s = camera_->acquire(stop_);
    std::lock_guard<std::mutex> lock(mutex_);
    const auto& bg = snap_.background;
    if (subtract_ && bg.size() == s.size())
        for (size_t i = 0; i < s.size(); ++i) s[i] -= bg[i];
    snap_.spectrum = s;
    ++snap_.spectrumGeneration;
    return s;
}

void Controller::acquireBackground() {
    post([this] {
        setActivity(Activity::Busy);
        if (!camera_) throw DeviceError("Camera is not connected");
        Log::info("Acquiring background (laser should be blocked)...");
        camera_->setBackgroundMode(true);
        std::vector<double> bg;
        try {
            bg = camera_->acquire(stop_);
        } catch (...) {
            camera_->setBackgroundMode(false);
            throw;
        }
        camera_->setBackgroundMode(false);
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.background = bg;
        snap_.hasBackground = true;
        ++snap_.backgroundGeneration;
        Log::info("Background stored.");
    });
}

void Controller::clearBackground() {
    post([this] {
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.background.clear();
        snap_.hasBackground = false;
        ++snap_.backgroundGeneration;
    });
}

void Controller::startLive() {
    post([this] {
        setActivity(Activity::Live);
        while (!stop_) {
            acquireOne();  // also applies pending stage moves, exposure and gain
            pollTemperature();
            pollStage();
        }
    });
}

void Controller::moveStage(double x, double y) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        // A map owns the stage; a time series must stay on its point.
        if (snap_.activity == Activity::Scanning || snap_.activity == Activity::TimeSeries) return;
        pendingX_ = x;
        pendingY_ = y;
    }
    pendingMove_ = true;
    queueCv_.notify_one();
}

void Controller::moveFocus(double z) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (snap_.activity == Activity::Scanning || snap_.activity == Activity::TimeSeries) return;
        pendingZ_ = z;
    }
    pendingFocus_ = true;
    queueCv_.notify_one();
}

void Controller::startScan(const Settings& s) {
    ScanGrid grid{gridAxis(s.x0, s.x1, s.dx), gridAxis(s.y0, s.y1, s.dy)};
    // Every scan gets its own timestamped folder so nothing is overwritten.
    std::string folder = stampedFolder(s.outputDir, "map_");
    post([this, s, grid, folder] { scanJob(s, grid, folder); });
}

void Controller::scanJob(Settings s, ScanGrid grid, std::string folder) {
    if (!camera_) throw DeviceError("Camera is not connected");
    if (!stage_) throw DeviceError("Stage is not connected");
    auto outOfRange = [&](const std::vector<double>& axis) {
        for (double v : axis)
            if (v < 0 || v > snap_.stage.travelUm) return true;
        return false;
    };
    if (outOfRange(grid.xs) || outOfRange(grid.ys))
        throw DeviceError("Scan range must be inside 0.." + std::to_string(snap_.stage.travelUm) + " um");
    stage_->setSettleMs(s.settleMs);  // the window may have changed it since Connect

    folder = createFolder(folder);
    {
        std::ofstream info(fs::path(folder) / "scan_info.txt");
        info << "camera = " << snap_.camera.model << "\nexposure_s = " << snap_.actualExposureS
             << "\ncamera_temp_c = " << snap_.tempC << "\nbackground_subtracted = " << (subtract_ && snap_.hasBackground)
             << "\ncenter_nm = " << s.centerNm << "\nspan_nm = " << s.spanNm << "\nlaser_nm = " << s.laserNm
             << "\nx = " << s.x0 << " .. " << s.x1 << " step " << s.dx << " um"
             << "\ny = " << s.y0 << " .. " << s.y1 << " step " << s.dy << " um"
             << "\nz = " << snap_.stageZ << " um (fixed during the map)"
             << "\nstage = " << snap_.stage.model << "\n";
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.activity = Activity::Scanning;
        snap_.grid = grid;
        snap_.scanDone = 0;
        snap_.scanFolder = folder;
        snap_.lastFolder = folder;
        ++snap_.scanGeneration;
    }
    if (snap_.tempState != TempState::Stabilized && snap_.camera.model != "Simulated camera")
        Log::warn("Camera temperature is not stabilized yet.");
    Log::info("Scan started: " + std::to_string(grid.points()) + " points -> " + folder);

    SpectralAxis axis;
    size_t done = 0;
    // Every stop says how far the map got and where the measured points are.
    auto where = [&] {
        return "Map stopped at point " + std::to_string(done) + " of " + std::to_string(grid.points()) +
               ". The " + std::to_string(done) + " measured points are saved in " + folder;
    };
    try {
        for (size_t iy = 0; iy < grid.ys.size(); ++iy) {
            for (size_t ix = 0; ix < grid.xs.size(); ++ix) {
                if (stop_) throw Aborted();
                double x = grid.xs[ix], y = grid.ys[iy];
                stage_->moveTo(x, y, stop_);
                std::vector<double> spec = acquireOne();
                if (axis.wavelengthNm.size() != spec.size())
                    axis = makeAxis(int(spec.size()), s.centerNm, s.spanNm, s.laserNm);
                std::string file = (fs::path(folder) / spectrumFileName(x, y)).string();
                if (!writeSpectrumFile(file, axis, spec))
                    throw DeviceError("Cannot write " + file + ". Is the disk full or the folder read-only?");

                std::lock_guard<std::mutex> lock(mutex_);
                snap_.stageX = x;
                snap_.stageY = y;
                snap_.scanDone = ++done;
                ++snap_.scanGeneration;
            }
            pollTemperature();
            if (!camera_) throw DeviceError("CCD disconnected");
        }
    } catch (const Aborted&) {
        Log::info(where());
        throw;
    } catch (const std::exception& e) {
        throw DeviceError(std::string(e.what()) + ". " + where());
    }
    Log::info("Scan finished: " + folder);
}

void Controller::startTimeSeries(const Settings& s) {
    std::string folder = stampedFolder(s.outputDir, "series_");
    post([this, s, folder] { seriesJob(s, folder); });
}

// Spectra at a fixed point. Each one is written as t0001.txt ... in the
// LabVIEW format, and times.csv gets a row as soon as it is saved, so a
// stopped series keeps everything measured so far. The interval is start to
// start; when a spectrum takes longer than the interval they run back to back.
void Controller::seriesJob(Settings s, std::string folder) {
    if (!camera_) throw DeviceError("Camera is not connected");
    const int n = std::max(1, s.seriesCount);
    const double interval = std::max(0.0, s.seriesIntervalS);
    folder = createFolder(folder);
    {
        std::ofstream info(fs::path(folder) / "series_info.txt");
        info << "camera = " << snap_.camera.model << "\nexposure_s = " << snap_.actualExposureS
             << "\nem_gain = " << (snap_.camera.hasEM ? std::to_string(s.emGain) : "n/a")
             << "\ncamera_temp_c = " << snap_.tempC << "\nbackground_subtracted = " << (subtract_ && snap_.hasBackground)
             << "\ncenter_nm = " << s.centerNm << "\nspan_nm = " << s.spanNm << "\nlaser_nm = " << s.laserNm
             << "\nspectra = " << n << "\ninterval_s = " << interval << " (start to start, 0 = back to back)";
        if (stage_)
            info << "\nstage = " << snap_.stage.model << " at x " << snap_.stageX << ", y " << snap_.stageY
                 << ", z " << snap_.stageZ << " um";
        else
            info << "\nstage = not connected";
        info << "\n";
    }
    std::string timesPath = (fs::path(folder) / "times.csv").string();
    std::ofstream times(timesPath);
    if (!times) throw DeviceError("Cannot write " + timesPath + ". Is the disk full or the folder read-only?");
    times << "index,file,time,elapsed_s,ccd_temp_c\n";

    {
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.activity = Activity::TimeSeries;
        snap_.seriesTotal = size_t(n);
        snap_.seriesDone = 0;
        snap_.seriesNextInS = 0;
        snap_.seriesFolder = folder;
        snap_.lastFolder = folder;
    }
    if (snap_.tempState != TempState::Stabilized && snap_.camera.model != "Simulated camera")
        Log::warn("Camera temperature is not stabilized yet.");
    Log::info("Time series started: " + std::to_string(n) + " spectra, " +
              (interval > 0 ? "every " + num(interval) + " s" : std::string("back to back")) + " -> " + folder);

    SpectralAxis axis;
    int done = 0;
    const int digits = std::max(4, int(std::to_string(n).size()));
    auto where = [&] {
        return "Time series stopped at spectrum " + std::to_string(done) + " of " + std::to_string(n) + ". The " +
               std::to_string(done) + " measured spectra are saved in " + folder;
    };
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    auto nextTemp = t0;
    bool warnedLate = false;
    try {
        for (int i = 0; i < n; ++i) {
            // Wait for this spectrum's start time, keeping the temperature read-out alive.
            auto due = t0 + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(i * interval));
            for (auto now = Clock::now(); now < due; now = Clock::now()) {
                if (stop_) throw Aborted();
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    snap_.seriesNextInS = std::chrono::duration<double>(due - now).count();
                }
                if (now >= nextTemp) {
                    pollTemperature();
                    nextTemp = now + 1s;
                }
                std::this_thread::sleep_for(std::min<Clock::duration>(due - now, 20ms));
            }
            if (stop_) throw Aborted();
            auto start = Clock::now();
            if (interval > 0 && !warnedLate && start - due > 100ms) {
                warnedLate = true;
                Log::warn("One spectrum takes longer than the " + num(interval) +
                          " s interval (exposure + readout); the spectra are taken back to back.");
            }
            {
                std::lock_guard<std::mutex> lock(mutex_);
                snap_.seriesNextInS = 0;
            }
            std::string stamp = wallClock();
            double elapsed = std::chrono::duration<double>(start - t0).count();
            std::vector<double> spec = acquireOne();
            if (axis.wavelengthNm.size() != spec.size())
                axis = makeAxis(int(spec.size()), s.centerNm, s.spanNm, s.laserNm);
            char name[32];
            std::snprintf(name, sizeof name, "t%0*d.txt", digits, i + 1);
            std::string file = (fs::path(folder) / name).string();
            if (!writeSpectrumFile(file, axis, spec))
                throw DeviceError("Cannot write " + file + ". Is the disk full or the folder read-only?");
            pollTemperature();
            float temp;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                temp = snap_.tempC;
                snap_.seriesDone = size_t(++done);
            }
            times << i + 1 << ',' << name << ',' << stamp << ',' << num(elapsed) << ',' << num(temp, 1) << '\n';
            times.flush();
            if (!times) throw DeviceError("Cannot write " + timesPath + ". Is the disk full or the folder read-only?");
            if (!camera_) throw DeviceError("CCD disconnected");
        }
    } catch (const Aborted&) {
        Log::info(where());
        throw;
    } catch (const std::exception& e) {
        throw DeviceError(std::string(e.what()) + ". " + where());
    }
    Log::info("Time series finished: " + folder);
}

// Release both devices immediately without blocking on CCD warmup.
void Controller::releaseAll(float) {
    if (camera_) {
        try {
            camera_->setCooler(false);
        } catch (const std::exception& e) {
            Log::warn(std::string("CCD: ") + e.what());
        } catch (...) {
        }
        try {
            camera_->close();
        } catch (const std::exception& e) {
            Log::warn(std::string("CCD: ") + e.what());
        } catch (...) {
        }
        camera_.reset();
    }
    if (stage_) {
        try {
            stage_->close();
        } catch (const std::exception& e) {
            Log::warn(std::string("Piezo stage: ") + e.what());
        } catch (...) {
        }
        stage_.reset();
    }
    cameraFailures_ = stageFailures_ = 0;
    std::lock_guard<std::mutex> lock(mutex_);
    snap_.cameraOpen = snap_.stageOpen = false;
    snap_.coolerOn = false;
    snap_.tempState = TempState::Off;
}

void Controller::disconnect(float warmC) {
    stop_ = true;  // ends live view
    post([this, warmC] {
        releaseAll(warmC);
        Log::info("Disconnected.");
    });
}

void Controller::shutdown(float warmC) {
    stop_ = true;
    post([this, warmC] {
        releaseAll(warmC);
        Log::info("Hardware closed.");
        setActivity(Activity::Closed);
    });
}

void Controller::forceClose() {
    Log::warn("Closed without waiting for the CCD to warm up.");
    stop_ = true;
}
